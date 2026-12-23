-- base/lib/lichen/lua/queue_v1.lua
-- Lichen P2P Protocol: Blind Encrypted Distributed Job Queue (queue/v1)
--
-- Encrypted task queue for AI agents and distributed Shimu workers. The task
-- and result payloads are hex AEAD ciphertexts from the clients. A lease has a
-- time limit, so a task goes back to the queue when its worker stops. Each
-- change goes to the store before the reply. `common_v1.lua` is the prelude.
--
-- Paid call protocol (on_l2call):
--   ping                                 -> liveness + program key prefix
--   stat                                 -> JSON telemetry
--   put  <space_tag> <task_id> <hex_ct>  -> add an encrypted task
--   take <space_tag> [lease_sec]         -> lease the oldest available task
--   done <space_tag> <task_id> <token> <hex_ct> -> complete a leased task
--   get  <space_tag> <task_id>           -> task state and encrypted result
--   list <space_tag>                     -> task summaries (<=52 KiB)

local MAX_SPACES          = 64
local MAX_TASKS_PER_SPACE = 64
local MAX_SPACE_BYTES     = 1024 * 1024
local MAX_CACHE_BYTES     = 2 * 1024 * 1024
local MAX_PAYLOAD_LEN     = 32768
local MAX_REPLY_BYTES     = 52000
local TASK_OVERHEAD       = 256

local db = open_store("queue")
local lease_seq = 0
stats.puts, stats.takes, stats.dones = 0, 0, 0

local function task_key(tag, id)
  return "q:" .. tag .. ":" .. id
end

local function task_bytes(t)
  return #t.data + #t.result + TASK_OVERHEAD
end

local function task_value(t)
  return string.format("%s|%d|%s|%s|%d|%s|%s|%s",
    t.state, t.ts, t.author, t.worker, t.lease_until, t.token, t.data, t.result)
end

local function parse_task(id, value)
  local f = split(value, "|", 8)
  if #f ~= 8 or not is_digits(f[2]) or not is_digits(f[5]) then return nil end
  return {
    id = id, state = f[1], ts = tonumber(f[2]), author = f[3], worker = f[4],
    lease_until = tonumber(f[5]), token = f[6], data = f[7], result = f[8],
  }
end

local function add_task(sp, t)
  sp.order[#sp.order + 1] = t.id
  sp.tasks[t.id] = t
  sp.bytes = sp.bytes + task_bytes(t)
end

-- Remove the oldest completed task only (never evict unfinished pending/leased tasks).
-- `keep` is the id of a task that stays. Returns nil if no completed task can be dropped.
local function drop_one_task(sp, keep)
  for i, id in ipairs(sp.order) do
    if id ~= keep and sp.tasks[id].state == "done" then
      table.remove(sp.order, i)
      sp.bytes = sp.bytes - task_bytes(sp.tasks[id])
      sp.tasks[id] = nil
      return id
    end
  end
  return nil
end

local function can_make_room(sp, add_bytes)
  local cnt, bytes = #sp.order, sp.bytes
  if cnt < MAX_TASKS_PER_SPACE and (cnt == 0 or bytes + add_bytes <= MAX_SPACE_BYTES) then
    return true
  end
  for _, id in ipairs(sp.order) do
    if sp.tasks[id].state == "done" then
      cnt = cnt - 1
      bytes = bytes - task_bytes(sp.tasks[id])
      if cnt < MAX_TASKS_PER_SPACE and (cnt == 0 or bytes + add_bytes <= MAX_SPACE_BYTES) then
        return true
      end
    end
  end
  return false
end

local function new_space()
  return { order = {}, tasks = {}, bytes = 0 }
end

local function load_space(tag)
  if not db then return nil, false end
  local prefix, sp = "q:" .. tag .. ":", new_space()
  local ok = store_scan(db, prefix, function(key, value)
    local t = parse_task(key:sub(#prefix + 1), value)
    if t then add_task(sp, t) end
  end)
  if not ok then return nil, true end
  if #sp.order == 0 then return nil, false end
  table.sort(sp.order, function(a, b)
    local x, y = sp.tasks[a], sp.tasks[b]
    if x.ts ~= y.ts then return x.ts < y.ts end
    return a < b
  end)
  return sp, false
end

local spaces = new_cache(load_space, MAX_SPACES, MAX_CACHE_BYTES)

local function live_state(t, now)
  if t.state == "leased" and now >= t.lease_until then return "pending" end
  return t.state
end

-- Erase the stored cells of the tasks in `ids`.
local function erase_tasks(sp, tag, ids)
  spaces.pin(sp, function()
    for _, id in ipairs(ids) do store_erase(db, task_key(tag, id)) end
  end)
end

-- Write a task and give `"true"` or `"false"` for the `persisted` field.
local function persist(sp, tag, t, val)
  -- Another call can drop the task while this call waits for the store.
  if sp.tasks[t.id] ~= t then return "false" end
  local ok = spaces.pin(sp, function()
    local value = task_value(t)
    return store_put(db, task_key(tag, t.id), value, cell_deposit(val, #value))
  end)
  return ok and "true" or "false"
end

local function handle_put(caller, tag, id, data, val)
  if not is_name(tag, 4, 128) or not is_name(id, 1, 64) or not is_hex(data, MAX_PAYLOAD_LEN) then
    return '{"ok":false,"err":"bad_args"}'
  end
  if val < min_value(#data) then return low_value_reply(#data) end
  local sp, failed = spaces.get(tag, new_space)
  if failed then return '{"ok":false,"err":"db_error"}' end
  if sp.tasks[id] then return '{"ok":false,"err":"task_exists"}' end
  local t = {
    id = id, state = "pending", ts = now_sec(), author = caller, worker = "",
    lease_until = 0, token = "", data = data, result = "",
  }
  if not can_make_room(sp, task_bytes(t)) then
    return '{"ok":false,"err":"queue_full"}'
  end
  -- Change the space before the store calls, because each store call yields.
  local dropped = {}
  while #sp.order >= MAX_TASKS_PER_SPACE
        or (#sp.order > 0 and sp.bytes + task_bytes(t) > MAX_SPACE_BYTES) do
    local d = drop_one_task(sp, nil)
    if not d then break end
    dropped[#dropped + 1] = d
  end
  add_task(sp, t)
  stats.puts = stats.puts + 1
  erase_tasks(sp, tag, dropped)
  local persisted = persist(sp, tag, t, val)
  spaces.evict(tag)
  return string.format('{"ok":true,"id":"%s","state":"pending","ts":%d,"persisted":%s}',
    id, t.ts, persisted)
end

local function handle_take(caller, tag, lease_s, val)
  if not is_name(tag, 4, 128) or not is_digits(lease_s) then
    return '{"ok":false,"err":"bad_args"}'
  end
  if val < min_value(0) then return low_value_reply(0) end
  stats.takes = stats.takes + 1
  local sp, failed = spaces.get(tag, nil)
  if failed then return '{"ok":false,"err":"db_error"}' end
  local now = now_sec()
  for _, id in ipairs(sp and sp.order or {}) do
    local t = sp.tasks[id]
    if live_state(t, now) == "pending" then
      if val < min_value(#t.data) then return low_value_reply(#t.data) end
      lease_seq = lease_seq + 1
      t.state, t.worker = "leased", caller
      t.lease_until = now + math.max(5, math.min(3600, tonumber(lease_s)))
      t.token = string.format("%s_%d_%d", PROG_ID:sub(1, 8), now, lease_seq)
      -- Another call can change the task during the store write.
      local reply = string.format(
        '{"ok":true,"empty":false,"id":"%s","author":"%s","ts":%d,"lease_token":"%s","lease_until":%d,"data":"%s","persisted":',
        t.id, t.author, t.ts, t.token, t.lease_until, t.data)
      return reply .. persist(sp, tag, t, val) .. "}"
    end
  end
  return '{"ok":true,"empty":true}'
end

local function handle_done(caller, tag, id, token, result, val)
  if not is_name(tag, 4, 128) or not is_name(id, 1, 64) or not is_hex(result, MAX_PAYLOAD_LEN) then
    return '{"ok":false,"err":"bad_args"}'
  end
  if val < min_value(#result) then return low_value_reply(#result) end
  local sp, failed = spaces.get(tag, nil)
  if failed then return '{"ok":false,"err":"db_error"}' end
  local t = sp and sp.tasks[id]
  if not t then return '{"ok":false,"err":"not_found"}' end
  if t.state ~= "leased" then return '{"ok":false,"err":"not_leased"}' end
  if t.worker ~= caller or t.token ~= token then return '{"ok":false,"err":"bad_lease"}' end
  if now_sec() >= t.lease_until then
    t.state, t.worker, t.token, t.lease_until = "pending", "", "", 0
    return '{"ok":false,"err":"lease_expired"}'
  end
  -- `get` does not return the input of a completed task, so do not keep it.
  sp.bytes = sp.bytes - task_bytes(t)
  t.state, t.result, t.data = "done", result, ""
  sp.bytes = sp.bytes + task_bytes(t)
  -- A result can be larger than its input, so evict older completed tasks if over byte limit.
  local dropped = {}
  while #sp.order > 1 and sp.bytes > MAX_SPACE_BYTES do
    local d = drop_one_task(sp, id)
    if not d then break end
    dropped[#dropped + 1] = d
  end
  stats.dones = stats.dones + 1
  erase_tasks(sp, tag, dropped)
  local persisted = persist(sp, tag, t, val)
  spaces.evict(tag)
  return string.format('{"ok":true,"id":"%s","state":"done","ts":%d,"persisted":%s}',
    id, now_sec(), persisted)
end

local function handle_get(tag, id)
  if not is_name(tag, 4, 128) or not is_name(id, 1, 64) then
    return '{"ok":false,"err":"bad_args"}'
  end
  local sp, failed = spaces.get(tag, nil)
  if failed then return '{"ok":false,"err":"db_error"}' end
  local t = sp and sp.tasks[id]
  if not t then return '{"ok":false,"err":"not_found"}' end
  return string.format(
    '{"ok":true,"id":"%s","state":"%s","author":"%s","worker":"%s","ts":%d,"lease_until":%d,"data":"%s","result":"%s"}',
    t.id, live_state(t, now_sec()), t.author, t.worker, t.ts, t.lease_until, t.data, t.result)
end

local function handle_list(tag)
  if not is_name(tag, 4, 128) then return '{"ok":false,"err":"bad_args"}' end
  local sp, failed = spaces.get(tag, nil)
  if failed then return '{"ok":false,"err":"db_error"}' end
  local items, used, now = {}, 64, now_sec()
  for _, id in ipairs(sp and sp.order or {}) do
    local t = sp.tasks[id]
    local it = string.format('{"id":"%s","state":"%s","author":"%s","worker":"%s","ts":%d}',
      t.id, live_state(t, now), t.author, t.worker, t.ts)
    if #items > 0 and used + #it + 1 > MAX_REPLY_BYTES then break end
    items[#items + 1] = it
    used = used + #it + 1
  end
  return string.format('{"ok":true,"tasks":[%s]}', table.concat(items, ","))
end

local function dispatch(memo, info)
  if memo == "ping" then return "ok shimu/queue/v1 " .. PROG_ID end
  if memo == "stat" then
    local n = 0
    for _, sp in pairs(spaces.items) do n = n + #sp.order end
    return stat_json("queue", db, {
      string.format('"spaces":%d', count_keys(spaces.items)),
      string.format('"tasks":%d', n),
      string.format('"puts":%d', stats.puts),
      string.format('"takes":%d', stats.takes),
      string.format('"dones":%d', stats.dones),
    })
  end
  local caller, val, w = tohex(info.payer), info.value or 0, words(memo)
  local cmd, n = w[1], #w
  if cmd == "put" and n == 4 then return handle_put(caller, w[2], w[3], w[4], val) end
  if cmd == "take" and (n == 2 or n == 3) then return handle_take(caller, w[2], w[3] or "60", val) end
  if cmd == "done" and n == 5 then return handle_done(caller, w[2], w[3], w[4], w[5], val) end
  if cmd == "get" and n == 3 then return handle_get(w[2], w[3]) end
  if cmd == "list" and n == 2 then return handle_list(w[2]) end
  return '{"ok":false,"err":"unknown_cmd","cmds":["ping","stat","put","take","done","get","list"]}'
end

function on_l2call(memo, info)
  stats.calls = stats.calls + 1
  return serve_call(memo, function() return dispatch(memo, info) end)
end

function on_sleep()
  store_flush(db)
end

ces.run()
