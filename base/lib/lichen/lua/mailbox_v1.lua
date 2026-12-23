-- base/lib/lichen/lua/mailbox_v1.lua
-- Lichen P2P Protocol: Async Signed/E2E Encrypted Dead-Drop Parcel (mailbox/v1)
--
-- The key of a box is the 64-hex public key of its recipient. The CES server
-- signs `info.payer`, so only the recipient can read or delete its messages.
-- A sender pays for each message and has 16 unread messages at most in a box,
-- so one sender cannot fill the box. `common_v1.lua` is the prelude.
--
-- Paid call protocol (on_l2call):
--   ping                         -> liveness + program key prefix
--   stat                         -> JSON telemetry
--   send <to_hex64> <hex_data>   -> store an envelope, returns {ok,id,ts,persisted}
--   list [after_id]              -> read the inbox of the caller (<=52 KiB, paged)
--   ack <up_to_id>               -> delete the messages with id <= up_to_id
--   ack ids <id1,id2,...>        -> delete only the messages in the list
--
-- An id increases and is never used again (`next_id`). Thus an ack that comes
-- after a sleep cannot delete a newer message.

local MAX_BOXES        = 128
local MAX_MSGS_PER_BOX = 64
local MAX_PER_SENDER   = 16
local MAX_BOX_BYTES    = 1024 * 1024
local MAX_CACHE_BYTES  = 2 * 1024 * 1024
local MAX_PAYLOAD_LEN  = 32768
local MAX_REPLY_BYTES  = 52000
local MSG_OVERHEAD     = 128
local MAX_ACK_IDS      = 256

local db = open_store("mbox")
stats.sent = 0

local function msg_key(addr, id)
  return string.format("m:%s:%08d", addr, id)
end

local function add_msg(box, m)
  box.msgs[#box.msgs + 1] = m
  box.last_id = math.max(box.last_id, m.id)
  box.bytes = box.bytes + #m.data + MSG_OVERHEAD
end

local function new_box()
  return { last_id = 0, msgs = {}, bytes = 0 }
end

local function load_box(addr)
  if not db then return nil, false end
  local prefix, found = "m:" .. addr .. ":", {}
  local ok = store_scan(db, prefix, function(key, value)
    local id, f = key:sub(#prefix + 1), split(value, ":", 3)
    if #f == 3 and is_digits(id) and is_digits(f[1]) and is_hex(f[3], MAX_PAYLOAD_LEN) then
      found[#found + 1] = { id = tonumber(id), ts = tonumber(f[1]), from = f[2], data = f[3] }
    end
  end)
  if not ok then return nil, true end
  if #found == 0 then return nil, false end
  table.sort(found, function(a, b) return a.id < b.id end)
  local box = new_box()
  for _, m in ipairs(found) do add_msg(box, m) end
  return box, false
end

local boxes = new_cache(load_box, MAX_BOXES, MAX_CACHE_BYTES)

local function handle_send(caller, to, data, info)
  to = to:lower()
  if #to ~= 64 or not is_hex(to, 64) or not is_hex(data, MAX_PAYLOAD_LEN) then
    return '{"ok":false,"err":"bad_args"}'
  end
  local val = info.value or 0
  if val < min_value(#data) then return low_value_reply(#data) end
  local box, failed = boxes.get(to, new_box)
  if failed then return '{"ok":false,"err":"db_error"}' end
  local from_n = 0
  for _, m in ipairs(box.msgs) do
    if m.from == caller then from_n = from_n + 1 end
  end
  if from_n >= MAX_PER_SENDER then return '{"ok":false,"err":"sender_quota_full"}' end
  if #box.msgs >= MAX_MSGS_PER_BOX or box.bytes + #data > MAX_BOX_BYTES then
    return '{"ok":false,"err":"inbox_full"}'
  end
  local m = { id = next_id(box.last_id), from = caller, ts = now_sec(), data = data }
  -- Change the box before the store call, because the store call yields.
  add_msg(box, m)
  stats.sent = stats.sent + 1
  local persisted = boxes.pin(box, function()
    local value = string.format("%d:%s:%s", m.ts, m.from, m.data)
    return store_put(db, msg_key(to, m.id), value, cell_deposit(val, #value))
  end)
  boxes.evict(to)
  return string.format('{"ok":true,"id":%d,"ts":%d,"persisted":%s}',
    m.id, m.ts, persisted and "true" or "false")
end

local function handle_list(caller, after_s)
  if not is_digits(after_s) then return '{"ok":false,"err":"bad_args"}' end
  local after = tonumber(after_s)
  local box, failed = boxes.get(caller, nil)
  if failed then return '{"ok":false,"err":"db_error"}' end
  local out, used, more = {}, 128, false
  for _, m in ipairs(box and box.msgs or {}) do
    if m.id > after then
      local mj = string.format('{"id":%d,"from":"%s","ts":%d,"data":"%s"}',
        m.id, m.from, m.ts, m.data)
      if #out > 0 and used + #mj + 1 > MAX_REPLY_BYTES then
        more = true
        break
      end
      out[#out + 1] = mj
      used = used + #mj + 1
    end
  end
  return string.format('{"ok":true,"owner":"%s","more":%s,"msgs":[%s]}',
    caller, more and "true" or "false", table.concat(out, ","))
end

local function ack_where(caller, pred)
  local box, failed = boxes.get(caller, nil)
  if failed then return '{"ok":false,"err":"db_error"}' end
  if not box then return '{"ok":true,"deleted":0,"remaining":0}' end
  local keep, gone, bytes = {}, {}, 0
  for _, m in ipairs(box.msgs) do
    if pred(m) then
      gone[#gone + 1] = m.id
    else
      keep[#keep + 1] = m
      bytes = bytes + #m.data + MSG_OVERHEAD
    end
  end
  -- Change the box before the store calls, because each store call yields.
  box.msgs, box.bytes = keep, bytes
  boxes.pin(box, function()
    for _, id in ipairs(gone) do store_erase(db, msg_key(caller, id)) end
  end)
  return string.format('{"ok":true,"deleted":%d,"remaining":%d}', #gone, #keep)
end

local function handle_ack_ids(caller, list_s)
  local want, ids = {}, split(list_s, ",", MAX_ACK_IDS)
  if #ids == 0 then return '{"ok":false,"err":"bad_args"}' end
  for _, id in ipairs(ids) do
    if is_digits(id) then want[tonumber(id)] = true end
  end
  return ack_where(caller, function(m) return want[m.id] == true end)
end

local function dispatch(memo, info)
  if memo == "ping" then return "ok shimu/mailbox/v1 " .. PROG_ID end
  if memo == "stat" then
    local n = 0
    for _, box in pairs(boxes.items) do n = n + #box.msgs end
    return stat_json("mailbox", db, {
      string.format('"boxes":%d', count_keys(boxes.items)),
      string.format('"msgs":%d', n),
      string.format('"sent":%d', stats.sent),
    })
  end
  local caller, w = tohex(info.payer), words(memo)
  if w[1] == "send" and #w == 3 then return handle_send(caller, w[2], w[3], info) end
  if w[1] == "list" and #w <= 2 then return handle_list(caller, w[2] or "0") end
  if w[1] == "ack" and #w == 3 and w[2] == "ids" then return handle_ack_ids(caller, w[3]) end
  if w[1] == "ack" and #w == 2 and is_digits(w[2]) then
    local upto = tonumber(w[2])
    return ack_where(caller, function(m) return m.id <= upto end)
  end
  return '{"ok":false,"err":"unknown_cmd","cmds":["ping","stat","send","list","ack"]}'
end

function on_l2call(memo, info)
  stats.calls = stats.calls + 1
  return serve_call(memo, function() return dispatch(memo, info) end)
end

function on_sleep()
  store_flush(db)
end

ces.run()
