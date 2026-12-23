-- base/lib/lichen/lua/beam_v1.lua
-- Lichen P2P Protocol: Blind Rendezvous & Framed Relay (pipe / beam/v1)
--
-- The relay sees only hashed room tags and opaque AEAD frames. Limits for each
-- key and an idle timer keep one peer from the use of all the relay capacity.
-- A relay has no state after its connections close, and CES does not hibernate
-- a program with an open connection. Thus there is no `on_sleep` here.
-- `common_v1.lua` is the prelude.
--
-- Dial protocol (first line):
--   JOIN <tag_hex> [ROOM]    -> join a room, reply JOINED <n>, relay MSG lines
--   GET / HTTP/1.1           -> status page for a browser (cesweb /service/...)
--   GET /stat HTTP/1.1       -> JSON telemetry
--
-- Paid call protocol (on_l2call):
--   ping                     -> liveness + program key prefix
--   stat                     -> JSON telemetry

local MAX_ROOMS          = 256
local MAX_CONNS          = 240          -- the micro tier host stops at 256
local MAX_CONNS_PER_KEY  = 8
local MAX_ROOMS_PER_KEY  = 8
local MAX_LINE_LEN       = 65536
local MAX_BUF_LEN        = 73728
local MAX_TOTAL_BUF      = 2 * 1024 * 1024
local MAX_HEAD_LEN       = 2000
local MAX_LINES          = 1024         -- complete lines in one data event
local IDLE_TIMEOUT_US    = 120 * 1000000

stats.conns_active, stats.bytes_relayed, stats.idle_reaped, stats.pages = 0, 0, 0, 0

local rooms = {}       -- rooms[tag] = { owner_key = ..., conns = { [conn.id] = conn } }
local conn_state = {}  -- conn_state[conn.id] = { mode, tag, buf, conn, key, last_us }
local key_conns = {}   -- key_conns[key] = active connection count
local key_rooms = {}   -- key_rooms[key] = active rooms created by key
local buffered  = 0    -- bytes in all the `buf` fields

-- A write gives `nil, err` when the send queue of the host is full.
local function safe_write(c, data)
  if not c or not data or #data == 0 then return false end
  local ok, sent = pcall(function() return c:write(data) end)
  return ok and sent == true
end

local function set_buf(st, data)
  buffered = buffered - #st.buf + #data
  st.buf = data
end

-- Give the line of `buf` at `pos` and the position after it, or nil when the
-- line is not complete.
local function line_at(buf, pos)
  local nl = buf:find("\n", pos, true)
  if not nl then return nil end
  local last = (nl > pos and buf:byte(nl - 1) == 13) and nl - 2 or nl - 1
  return buf:sub(pos, last), nl + 1
end

local function dec_counter(tbl, k)
  if not k then return end
  local v = (tbl[k] or 1) - 1
  if v <= 0 then tbl[k] = nil else tbl[k] = v end
end

local function transfer_room_owner(r, departing_key)
  if r.owner_key ~= departing_key then return end
  dec_counter(key_rooms, r.owner_key)
  r.owner_key = nil
  for cid, _ in pairs(r.conns) do
    local pst = conn_state[cid]
    if pst and pst.key then
      r.owner_key = pst.key
      key_rooms[pst.key] = (key_rooms[pst.key] or 0) + 1
      break
    end
  end
end

local function leave_room(conn, st)
  local r = rooms[st.tag]
  if not r or not r.conns then return end
  r.conns[conn.id] = nil
  if count_keys(r.conns) == 0 then
    rooms[st.tag] = nil
    dec_counter(key_rooms, r.owner_key)
    return
  end
  transfer_room_owner(r, st.key)
  local msg = "PEER_LEAVE " .. st.key .. "\n"
  for _, pc in pairs(r.conns) do safe_write(pc, msg) end
end

local function cleanup_conn(conn)
  if not conn then return end
  local st = conn_state[conn.id]
  if not st then return end
  conn_state[conn.id] = nil
  set_buf(st, "")
  stats.conns_active = math.max(0, stats.conns_active - 1)
  dec_counter(key_conns, st.key)
  if st.mode == "room" and st.tag then
    leave_room(conn, st)
  end
end

-- Host does not echo on_close for program-initiated conn:close(); always clean up first.
local function close_and_cleanup(conn)
  cleanup_conn(conn)
  if conn then pcall(function() conn:close() end) end
end

-- Close idle connections, so idle peers cannot use all the connections.
ces.every(15000, function()
  local cutoff = ces.now() - IDLE_TIMEOUT_US
  local stale = {}
  for _, st in pairs(conn_state) do
    if (st.last_us or 0) < cutoff then
      stale[#stale + 1] = st.conn
    end
  end
  for _, c in ipairs(stale) do
    stats.idle_reaped = stats.idle_reaped + 1
    safe_write(c, "ERR idle_timeout\n")
    close_and_cleanup(c)
  end
end)

-- Send frames to the other peers of the room. Close a peer that cannot take
-- them, because a silent gap damages the stream of that peer.
local function relay(conn, st, frames)
  local r = rooms[st.tag]
  if not r or frames == "" then return end
  local now, stuck = ces.now(), {}
  for id, pc in pairs(r.conns) do
    if id ~= conn.id then
      if safe_write(pc, frames) then
        stats.bytes_relayed = stats.bytes_relayed + #frames
        local pst = conn_state[id]
        if pst then pst.last_us = now end
      else
        stuck[#stuck + 1] = pc
      end
    end
  end
  for _, pc in ipairs(stuck) do close_and_cleanup(pc) end
end

-- Relay the complete lines of the buffer in one write for each peer. A copy of
-- the buffer or a write for each line is too slow for many short lines.
local function flush_room_buf(conn, st)
  local buf, pos, n, out, err = st.buf, 1, 0, {}, nil
  local head = "MSG " .. st.key .. " "
  while not err do
    local line, after = line_at(buf, pos)
    if not line then break end
    n = n + 1
    if n > MAX_LINES then
      err = "too_many_lines"
    elseif #line > MAX_LINE_LEN then
      err = "frame_too_large"
    else
      if line ~= "" then out[#out + 1] = head .. line .. "\n" end
      pos = after
    end
  end
  set_buf(st, buf:sub(pos))
  relay(conn, st, table.concat(out))
  -- Examine the incomplete line only after the complete lines are gone.
  if not err and (#st.buf > MAX_BUF_LEN or buffered > MAX_TOTAL_BUF) then err = "frame_too_large" end
  if err then
    safe_write(conn, "ERR " .. err .. "\n")
    close_and_cleanup(conn)
  end
end

local function handle_join(conn, st, tag)
  if not is_name(tag, 4, 128) then
    safe_write(conn, "ERR bad_join\n")
    close_and_cleanup(conn)
    return
  end
  local r = rooms[tag]
  if not r then
    if count_keys(rooms) >= MAX_ROOMS then
      safe_write(conn, "ERR rooms_full\n")
      close_and_cleanup(conn)
      return
    end
    if (key_rooms[st.key] or 0) >= MAX_ROOMS_PER_KEY then
      safe_write(conn, "ERR key_rooms_limit\n")
      close_and_cleanup(conn)
      return
    end
    r = { owner_key = st.key, conns = {} }
    rooms[tag] = r
    key_rooms[st.key] = (key_rooms[st.key] or 0) + 1
  end
  st.tag = tag
  st.mode = "room"
  r.conns[conn.id] = conn
  safe_write(conn, "JOINED " .. tostring(count_keys(r.conns)) .. "\n")
  local note = "PEER_JOIN " .. st.key .. "\n"
  for id, pc in pairs(r.conns) do
    if id ~= conn.id then safe_write(pc, note) end
  end
  flush_room_buf(conn, st)
end

local function beam_stat()
  return stat_json("beam", false, {
    string.format('"conns":%d', stats.conns_active),
    string.format('"rooms":%d', count_keys(rooms)),
    string.format('"bytes":%d', stats.bytes_relayed),
    string.format('"idle_reaped":%d', stats.idle_reaped),
    string.format('"pages":%d', stats.pages),
  })
end

-- ---- Status page for a browser ----

local PAGE = [[<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Shimu Beam relay</title>
<style>
:root{color-scheme:light dark}
body{font:16px/1.5 system-ui,sans-serif;max-width:40rem;margin:3rem auto;padding:0 1rem}
code,pre{font-family:ui-monospace,monospace}
pre{padding:.8rem 1rem;border:1px solid;border-radius:6px;overflow-x:auto}
td{padding:.15rem 1.2rem .15rem 0}
</style></head><body>
<h1>Shimu Beam relay</h1>
<p>This relay connects two computers that cannot reach each other directly.
It moves files and chat lines that only the two computers can decrypt.</p>
<table>
<tr><td>Open connections</td><td>%d</td></tr>
<tr><td>Open rooms</td><td>%d</td></tr>
<tr><td>Bytes relayed since start</td><td>%d</td></tr>
<tr><td>Program key</td><td><code>%s</code></td></tr>
</table>
<h2>Send a file</h2>
<pre>shimu -x lichen pipe new
shimu -x lichen pipe INVITE send photo.jpg</pre>
<p>Run this on the other computer:</p>
<pre>shimu -x lichen pipe INVITE recv -o photo.jpg</pre>
<p>Telemetry: <a href="stat">stat</a></p>
</body></html>
]]

local REASONS = { [200] = "OK", [404] = "Not Found", [405] = "Method Not Allowed" }

local function http_reply(method, target)
  local status, ctype, body = 200, "text/html; charset=utf-8", nil
  local path = target:match("^[^?]*")
  if method ~= "GET" and method ~= "HEAD" then
    status, ctype, body = 405, "text/plain", "method not allowed\n"
  elseif path == "/" then
    -- The browser itself uses one connection
    body = string.format(PAGE, stats.conns_active - 1, count_keys(rooms), stats.bytes_relayed, PROG_ID)
  elseif path == "/stat" then
    ctype, body = "application/json", beam_stat()
  else
    status, ctype, body = 404, "text/plain", "not found\n"
  end
  return string.format(
    "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %d\r\n" ..
    "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'\r\n" ..
    "X-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n%s",
    status, REASONS[status], ctype, #body, method == "HEAD" and "" or body)
end

-- The first line of a connection selects the protocol.
local function handle_first_line(conn, st, line)
  local w = words(line)
  if #w == 3 and (w[3] == "HTTP/1.1" or w[3] == "HTTP/1.0") then
    stats.pages = stats.pages + 1
    safe_write(conn, http_reply(w[1], w[2]))
    close_and_cleanup(conn)
  else
    handle_join(conn, st, w[1] == "JOIN" and w[2] or nil)
  end
end

ces.conn.set_listener({
  on_open = function(conn)
    local key = tohex(conn.pubkey):sub(1, 12)
    if stats.conns_active >= MAX_CONNS or (key_conns[key] or 0) >= MAX_CONNS_PER_KEY then
      safe_write(conn, "ERR server_busy\n")
      pcall(function() conn:close() end)
      return
    end
    stats.conns_active = stats.conns_active + 1
    key_conns[key] = (key_conns[key] or 0) + 1
    conn_state[conn.id] = {
      mode = "init",
      tag = nil,
      buf = "",
      conn = conn,
      key = key,
      last_us = ces.now(),
    }
  end,
  on_data = function(conn, data)
    local st = conn_state[conn.id]
    if not st or not data or #data == 0 then return end
    st.last_us = ces.now()
    set_buf(st, st.buf .. data)
    if st.mode == "room" then
      flush_room_buf(conn, st)
    elseif st.buf:byte(1) == 0 then
      close_and_cleanup(conn)  -- a WebSocket frame of cesweb, which has no use here
    elseif #st.buf > MAX_HEAD_LEN and not st.buf:sub(1, MAX_HEAD_LEN):find("\n", 1, true) then
      safe_write(conn, "ERR header_too_large\n")
      close_and_cleanup(conn)
    else
      local line, after = line_at(st.buf, 1)
      if line then
        set_buf(st, st.buf:sub(after))
        handle_first_line(conn, st, line)
      end
    end
  end,
  on_close = function(conn)
    cleanup_conn(conn)
  end,
})

function on_l2call(memo, _)
  stats.calls = stats.calls + 1
  if memo == "ping" then return "ok shimu/beam/v1 " .. PROG_ID end
  if memo == "stat" then return beam_stat() end
  return '{"ok":false,"err":"unknown_cmd","cmds":["ping","stat"]}'
end

ces.run()
