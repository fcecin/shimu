-- base/lib/lichen/lua/common_v1.lua
-- Shared prelude of the Lichen P2P Lua protocol workers.
--
-- `lichen/protocol-spec` puts this text before the source of each protocol worker, so
-- one SHA-256 covers both parts. The names here are locals of the full program.
--
-- An organelle runs in one of two hosts:
--   * a Compute Service (`ces.self().is_service`), with its state in `ces.kv`
--   * a flat file from `compute launch`, with its state in a separate kv file
--
-- The micro tier of a Compute Service sets these limits:
--   * There is no `coroutine` global, no loader and no UDP.
--   * A pattern with two or more repetitions fails on a long string. The limit
--     is 200 bytes for three repetitions. Thus this code splits with plain
--     finds and checks each field with one character class.
--   * A slice of 50 ms of CPU time without a store call stops the program for
--     all its users. Thus the work for one memo or one connection event has a
--     limit.
--   * The program has 8 MiB of memory. Thus the cache, the open calls and the
--     store reads have limits in bytes or in number.
--   * The host can stop a program at any time without `on_sleep`. Thus each
--     write goes to the store before the reply.

local function tohex(s)
  local out = {}
  for i = 1, #(s or "") do out[i] = string.format("%02x", s:byte(i)) end
  return table.concat(out)
end

local PROG_ID  = tohex(ces.program_pubkey()):sub(1, 16)
local START_US = ces.now()

local function now_sec()
  return math.floor(ces.now() / 1000000)
end

local function count_keys(t)
  local n = 0
  for _ in pairs(t) do n = n + 1 end
  return n
end

-- Split `s` at `sep` with plain finds. Empty fields stay in the result. Gives
-- an empty list for more than `max` fields, so a long input costs no time.
local function split(s, sep, max)
  local out, pos = {}, 1
  while true do
    local at = s:find(sep, pos, true)
    if not at then break end
    if #out + 1 >= max then return {} end
    out[#out + 1] = s:sub(pos, at - 1)
    pos = at + #sep
  end
  out[#out + 1] = s:sub(pos)
  return out
end

local MAX_MEMO_FIELDS = 16

-- Split a call memo into its words. A memo with too many fields has no words.
local function words(memo)
  local out = {}
  for _, w in ipairs(split(memo, " ", MAX_MEMO_FIELDS)) do
    if w ~= "" then out[#out + 1] = w end
  end
  return out
end

local function is_name(s, lo, hi)
  return s ~= nil and #s >= lo and #s <= hi and not s:find("[^%w_%-]")
end

local function is_digits(s)
  return s ~= nil and #s > 0 and #s <= 15 and not s:find("[^%d]")
end

-- True for a string of 1 to `max` hex digits with an even length.
local function is_hex(s, max)
  return s ~= nil and #s > 0 and #s <= max and #s % 2 == 0 and not s:find("[^%x]")
end

local function is_service()
  if not (ces.self and ces.kv) then return false end
  local me = ces.self()
  return me ~= nil and me.is_service == true
end

-- ---- Persistent store ----
--
-- A store call gives `nil, err` when it fails. It does not raise an error.

local store_stats = { errors = 0 }

-- Open `ces.kv` of a service, or the kv file of a flat program.
local function open_store(kind)
  if is_service() then return ces.kv end
  local path = "/p/shimu/kv/" .. kind .. "_" .. PROG_ID .. ".kv"
  local h = ces.store(path)
  if h and (ces.file_stat(path) or h:create()) then return h end
  store_stats.errors = store_stats.errors + 1
  return nil
end

-- Writes that failed. `on_sleep` tries them again. A value of `false` is an
-- erase.
local MAX_PENDING = 64
local pending, pending_n = {}, 0

local function set_pending(key, item)
  if pending[key] == nil then
    if item == nil or pending_n >= MAX_PENDING then return end
    pending_n = pending_n + 1
  elseif item == nil then
    pending_n = pending_n - 1
  end
  pending[key] = item
end

local function store_put(db, key, value, deposit)
  if not db then return false end
  local ok = db:put(key, value, deposit)
  if not ok then store_stats.errors = store_stats.errors + 1 end
  set_pending(key, (not ok) and { value = value, deposit = deposit } or nil)
  return ok == true
end

local function store_erase(db, key)
  if not db then return false end
  local ok = db:erase(key)
  if not ok then store_stats.errors = store_stats.errors + 1 end
  if ok then set_pending(key, nil) else set_pending(key, false) end
  return ok == true
end

local function store_flush(db)
  local keys = {}
  for key in pairs(pending) do keys[#keys + 1] = key end
  for _, key in ipairs(keys) do
    local item = pending[key]
    if item then
      store_put(db, key, item.value, item.deposit)
    elseif item == false then
      store_erase(db, key)
    end
  end
end

-- Call `fn(key, value)` for each cell whose key starts with `prefix`.
-- Gives false when a read fails. An incomplete read must not look like an
-- empty store, because the next write then uses an id again.
local function store_scan(db, prefix, fn)
  local lo, hi = prefix, prefix .. "\255"
  for _ = 1, 64 do
    local batch, next_lo = db:range(lo, hi, 262144)
    if not batch then
      store_stats.errors = store_stats.errors + 1
      return false
    end
    for _, e in ipairs(batch) do
      if e.key:sub(1, #prefix) == prefix then fn(e.key, e.value) end
    end
    if not next_lo or next_lo == "" or next_lo == lo or next_lo == hi then return true end
    lo = next_lo
  end
  store_stats.errors = store_stats.errors + 1
  return false
end

-- ---- Price of a write ----

local MIN_WRITE_VALUE = 200000  -- raw credits for each paid write
local WRITE_FEE_KB    = 13500   -- default `fee_file_write` of a CES server

local function write_cost(bytes)
  return math.ceil(bytes / 1024) * WRITE_FEE_KB
end

-- The caller pays the write fee of its payload. Without this, a large payload
-- with the minimum value takes credits from the wallet of the program.
local function min_value(bytes)
  return MIN_WRITE_VALUE + write_cost(bytes)
end

-- Half of the net value pays the rent of the cell. The other half stays in the
-- wallet of the program and pays the compute time.
local function cell_deposit(value, bytes)
  return math.max(0, math.floor((value - write_cost(bytes)) / 2))
end

local function low_value_reply(bytes)
  return string.format('{"ok":false,"err":"min_fee_required","min_value":%d}', min_value(bytes))
end

-- ---- Open calls ----
--
-- A store call yields, so many calls can be open together. Each open call keeps
-- its memo, its payload and its stored value in memory. A call above the limit
-- waits, because its caller has paid. The program refuses it only when too many
-- calls wait.

local MAX_OPEN_BYTES = 512 * 1024
local MAX_WAIT_BYTES = 1536 * 1024
local POLL_MS        = 5
local WAIT_LIMIT_US  = 5 * 1000000
local open_bytes, wait_bytes = 0, 0

-- Run `fn`, and then `cleanup` also after an error.
local function finally(fn, cleanup)
  local ok, a, b = pcall(fn)
  cleanup()
  if not ok then error(a, 0) end
  return a, b
end

-- Wait while `cond()` is true. Gives false after the time limit.
local function wait_while(cond)
  local start = ces.now()
  while cond() do
    if ces.now() - start > WAIT_LIMIT_US then return false end
    ces.sleep(POLL_MS)
  end
  return true
end

-- Give true when a memo of `size` bytes can start.
local function wait_for_room(size)
  local function is_full() return open_bytes > 0 and open_bytes + size > MAX_OPEN_BYTES end
  if not is_full() then return true end
  if wait_bytes + size > MAX_WAIT_BYTES then return false end
  wait_bytes = wait_bytes + size
  return (finally(function() return wait_while(is_full) end,
                  function() wait_bytes = wait_bytes - size end))
end

-- Run the handler `fn` of a call.
local function serve_call(memo, fn)
  if not wait_for_room(#memo) then return '{"ok":false,"err":"busy"}' end
  open_bytes = open_bytes + #memo
  return (finally(fn, function() open_bytes = open_bytes - #memo end))
end

-- ---- Byte-bounded cache over the store ----
--
-- `load(tag)` gives the stored item or nil, and then true when the read failed.
-- Each item has `bytes`. An item with `inflight > 0` has an open store write.
--
-- One store read runs at a time. A read holds up to 1 MiB two times, so some
-- reads together use all the memory. It also prevents an old copy in the cache,
-- because no other call can load, change and evict the same tag during a read.

local function new_cache(load, max_items, max_bytes)
  local items, reading = {}, false

  local function evict(except)
    while true do
      local n, bytes, old_tag, old_us = 0, 0, nil, math.huge
      for tag, it in pairs(items) do
        n, bytes = n + 1, bytes + it.bytes
        if tag ~= except and it.inflight == 0 and it.last_us < old_us then
          old_tag, old_us = tag, it.last_us
        end
      end
      if (n <= max_items and bytes <= max_bytes) or not old_tag then return end
      items[old_tag] = nil
    end
  end

  local cache = { items = items, evict = evict }

  -- Give the item of `tag`, then true when the store read failed. `create`
  -- makes an empty item for a tag that has no data.
  function cache.get(tag, create)
    if not wait_while(function() return reading and not items[tag] end) then return nil, true end
    local it = items[tag]
    if not it then
      reading = true
      local loaded, failed = finally(function() return load(tag) end, function() reading = false end)
      if failed then return nil, true end
      if not loaded and not create then return nil, false end
      it = loaded or create()
      it.inflight = 0
      items[tag] = it
      evict(tag)
    end
    it.last_us = ces.now()
    return it, false
  end

  -- Run `fn` while the item stays in the cache.
  function cache.pin(it, fn)
    it.inflight = it.inflight + 1
    return (finally(fn, function() it.inflight = it.inflight - 1 end))
  end

  return cache
end

-- The next id after `last`. It follows the clock, so the ids increase also
-- after a sleep that found no stored cell.
local function next_id(last)
  return math.max(last + 1, now_sec())
end

local stats = { calls = 0, errors = 0 }

ces.on_error(function(_)
  stats.errors = stats.errors + 1
end)

-- `fields` is a list of `"name":value` JSON texts of the organelle. `db` is
-- `false` for an organelle without a store, and `nil` for a store that failed.
local function stat_json(kind, db, fields)
  local acct = ces.account_read(ces.program_pubkey())
  if db ~= false then
    fields[#fields + 1] = string.format('"db_ok":%s,"kv_errors":%d,"pending":%d',
      db and "true" or "false", store_stats.errors, pending_n)
  end
  return string.format(
    '{"service":"%s","version":1,"prog":"%s","is_service":%s,"uptime_s":%d,%s,"calls":%d,"errors":%d,"balance":%d}',
    kind, PROG_ID, is_service() and "true" or "false",
    math.floor((ces.now() - START_US) / 1000000), table.concat(fields, ","),
    stats.calls, stats.errors, (acct and acct.balance) or 0)
end
