-- base/lib/lichen/lua/room_v1.lua
-- Lichen P2P Protocol: Blind Collaborative Event Room (room/v1)
--
-- Encrypted event log for collaborative apps, with 128 events for each room.
-- The payloads are hex AEAD ciphertexts from the clients. This program never
-- gets a plaintext secret. Each event goes to the store before the reply, so a
-- room stays complete after a sleep. `common_v1.lua` is the prelude.
--
-- Paid call protocol (on_l2call):
--   ping                         -> liveness + program key prefix
--   stat                         -> JSON telemetry
--   post <room_tag> <hex_ct>     -> append an event, returns {ok,seq,ts,persisted}
--   sync <room_tag> [since_seq]  -> returns {ok,seq,more,events:[...]} (<=52 KiB)
--
-- `seq` increases, but it is not consecutive (`next_id`).

local MAX_EVENTS_PER_ROOM = 128
local MAX_ROOM_BYTES      = 1024 * 1024
local MAX_ROOMS           = 64
local MAX_CACHE_BYTES     = 2 * 1024 * 1024
local MAX_PAYLOAD_LEN     = 32768
local MAX_REPLY_BYTES     = 52000
local EVENT_OVERHEAD      = 128

local db = open_store("room")
stats.posts, stats.syncs = 0, 0

local function event_key(tag, seq)
  return string.format("r:%s:%08d", tag, seq)
end

local function add_event(r, ev)
  r.events[#r.events + 1] = ev
  r.seq = ev.seq
  r.bytes = r.bytes + #ev.data + EVENT_OVERHEAD
end

-- Remove the oldest events that are above the limits of a room.
local function trim(r)
  local dropped = {}
  while #r.events > MAX_EVENTS_PER_ROOM or (r.bytes > MAX_ROOM_BYTES and #r.events > 1) do
    local ev = table.remove(r.events, 1)
    r.bytes = r.bytes - #ev.data - EVENT_OVERHEAD
    dropped[#dropped + 1] = ev
  end
  return dropped
end

local function new_room()
  return { seq = 0, events = {}, bytes = 0 }
end

local function load_room(tag)
  if not db then return nil, false end
  local prefix, found = "r:" .. tag .. ":", {}
  local ok = store_scan(db, prefix, function(key, value)
    local seq, f = key:sub(#prefix + 1), split(value, ":", 3)
    if #f == 3 and is_digits(seq) and is_digits(f[1]) and is_hex(f[3], MAX_PAYLOAD_LEN) then
      found[#found + 1] = { seq = tonumber(seq), ts = tonumber(f[1]), author = f[2], data = f[3] }
    end
  end)
  if not ok then return nil, true end
  if #found == 0 then return nil, false end
  table.sort(found, function(a, b) return a.seq < b.seq end)
  local r = new_room()
  for _, ev in ipairs(found) do add_event(r, ev) end
  trim(r)
  return r, false
end

local rooms = new_cache(load_room, MAX_ROOMS, MAX_CACHE_BYTES)

local function handle_post(tag, data, info)
  if not is_name(tag, 4, 128) or not is_hex(data, MAX_PAYLOAD_LEN) then
    return '{"ok":false,"err":"bad_args"}'
  end
  local val = info.value or 0
  if val < min_value(#data) then return low_value_reply(#data) end
  local r, failed = rooms.get(tag, new_room)
  if failed then return '{"ok":false,"err":"db_error"}' end
  local ev = { seq = next_id(r.seq), ts = now_sec(), author = tohex(info.payer), data = data }
  -- Change the room before the store calls, because each store call yields.
  add_event(r, ev)
  local dropped = trim(r)
  stats.posts = stats.posts + 1
  local persisted = rooms.pin(r, function()
    for _, old in ipairs(dropped) do store_erase(db, event_key(tag, old.seq)) end
    local value = string.format("%d:%s:%s", ev.ts, ev.author, ev.data)
    return store_put(db, event_key(tag, ev.seq), value, cell_deposit(val, #value))
  end)
  rooms.evict(tag)
  return string.format('{"ok":true,"seq":%d,"ts":%d,"persisted":%s}',
    ev.seq, ev.ts, persisted and "true" or "false")
end

local function handle_sync(tag, since_s)
  if not is_name(tag, 4, 128) or not is_digits(since_s) then
    return '{"ok":false,"err":"bad_args"}'
  end
  stats.syncs = stats.syncs + 1
  local since = tonumber(since_s)
  local r, failed = rooms.get(tag, nil)
  if failed then return '{"ok":false,"err":"db_error"}' end
  if not r then return '{"ok":true,"seq":0,"more":false,"events":[]}' end
  local out, used, more, last_sent = {}, 64, false, since
  for _, ev in ipairs(r.events) do
    if ev.seq > since then
      local ej = string.format('{"seq":%d,"ts":%d,"author":"%s","data":"%s"}',
        ev.seq, ev.ts, ev.author, ev.data)
      if #out > 0 and used + #ej + 1 > MAX_REPLY_BYTES then
        more = true
        break
      end
      out[#out + 1] = ej
      used = used + #ej + 1
      last_sent = ev.seq
    end
  end
  return string.format('{"ok":true,"seq":%d,"more":%s,"events":[%s]}',
    more and last_sent or r.seq, more and "true" or "false", table.concat(out, ","))
end

local function dispatch(memo, info)
  if memo == "ping" then return "ok shimu/room/v1 " .. PROG_ID end
  if memo == "stat" then
    return stat_json("room", db, {
      string.format('"rooms":%d', count_keys(rooms.items)),
      string.format('"posts":%d', stats.posts),
      string.format('"syncs":%d', stats.syncs),
    })
  end
  local w = words(memo)
  if w[1] == "post" and #w == 3 then return handle_post(w[2], w[3], info) end
  if w[1] == "sync" and (#w == 2 or #w == 3) then return handle_sync(w[2], w[3] or "0") end
  return '{"ok":false,"err":"unknown_cmd","cmds":["ping","stat","post","sync"]}'
end

function on_l2call(memo, info)
  stats.calls = stats.calls + 1
  return serve_call(memo, function() return dispatch(memo, info) end)
end

function on_sleep()
  store_flush(db)
end

ces.run()
