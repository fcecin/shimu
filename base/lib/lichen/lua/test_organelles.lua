-- base/lib/lichen/lua/test_organelles.lua
-- Offline test of one Lichen Lua protocol worker in a small model of the CES micro tier.
--
-- Usage: <lua> test_organelles.lua <beam|room|mailbox|queue> <full source file>
-- `test_lichen.shimu` runs it when the machine has a Lua interpreter.
--
-- The model has the parts that can break an organelle:
--   * the limits of the shared worker on patterns, with no `coroutine`
--   * a store that gives `nil, err` when a call fails
--   * a stop at any time, after which only the store stays
--   * store calls that yield, so many calls are open together (`burst`)
--   * a count of the string operations, for the CPU time of one event

local kind, path = arg[1], arg[2]
local file = assert(io.open(path, "rb"))
local source = file:read("*a")
file:close()

local passed, failed = 0, 0
local function check(label, got, want)
  if got == want then
    passed = passed + 1
  else
    failed = failed + 1
    io.stderr:write(string.format("FAIL [%s %s]: got=[%s] want=[%s]\n",
      kind, label, tostring(got), tostring(want)))
  end
end

-- ---- Pattern limits (lua_check_pattern_args in cesluaworkerd) ----

local SUBJECT_LIMIT = { [0] = 262144, 65536, 2000, 200, 64, 36, 24, 20 }

local function count_quantifiers(pat)
  local n, i, item = 0, 1, false
  while i <= #pat do
    local c = pat:sub(i, i)
    if c == "%" and pat:sub(i + 1, i + 1) == "b" then
      n, i, item = n + 1, i + 4, false
    elseif c == "%" then
      i, item = i + 2, true
    elseif c == "[" then
      i = i + 1
      if pat:sub(i, i) == "^" then i = i + 1 end
      if pat:sub(i, i) == "]" then i = i + 1 end
      while i <= #pat and pat:sub(i, i) ~= "]" do
        i = i + (pat:sub(i, i) == "%" and 2 or 1)
      end
      i, item = i + 1, true
    elseif c == "(" or c == ")" then
      i, item = i + 1, false
    else
      if item and (c == "*" or c == "+" or c == "-") then
        n, item = n + 1, false
      else
        item = true
      end
      i = i + 1
    end
  end
  return n
end

local function guard(s, pat, plain, unanchored)
  if plain then return end
  local q = count_quantifiers(pat)
  if unanchored or pat:sub(1, 1) ~= "^" then q = q + 1 end
  if #s > (SUBJECT_LIMIT[q] or 0) then
    error("string pattern subject too large for quantifier count: " .. pat, 0)
  end
end

-- `cost` counts the calls of `find` and `sub`, and the bytes that `sub` copies.
local cost = { ops = 0, copied = 0 }

local raw = { find = string.find, match = string.match, gmatch = string.gmatch, gsub = string.gsub, sub = string.sub }
local function limit_patterns()
  string.find = function(s, p, i, plain)
    cost.ops = cost.ops + 1
    guard(s, p, plain, false); return raw.find(s, p, i, plain)
  end
  string.sub = function(s, i, j)
    local out = raw.sub(s, i, j)
    cost.ops, cost.copied = cost.ops + 1, cost.copied + #out
    return out
  end
  string.match = function(s, p, i) guard(s, p, false, false); return raw.match(s, p, i) end
  string.gmatch = function(s, p) guard(s, p, false, true); return raw.gmatch(s, p) end
  string.gsub = function(s, p, r, n) guard(s, p, false, true); return raw.gsub(s, p, r, n) end
end
local function free_patterns()
  for name, fn in pairs(raw) do string[name] = fn end
end

-- ---- Host model ----

local clock_us = 1700000000 * 1000000
local host = { cells = {}, fail = nil, puts = {}, service = true, yields = false, reads = 0, max_reads = 0 }

-- Another call can run during a store call of a burst.
local function yield()
  if host.yields then coroutine.yield() end
end

local function store()
  local s = {}
  function s:put(k, v, dep)
    yield()
    if host.fail == "put" or host.fail == "all" then return nil, 2 end
    host.cells[k] = v
    host.puts[#host.puts + 1] = { key = k, value = v, deposit = dep }
    return true, dep, #v
  end
  function s:erase(k)
    yield()
    if host.fail == "erase" or host.fail == "all" then return nil, 2 end
    host.cells[k] = nil
    return true
  end
  function s:range(lo, hi, max)
    host.reads = host.reads + 1
    host.max_reads = math.max(host.max_reads, host.reads)
    yield()
    host.reads = host.reads - 1
    if host.fail == "range" or host.fail == "all" then return nil, 255 end
    local keys, out, used = {}, {}, 0
    for k in pairs(host.cells) do
      if k >= lo and k < hi then keys[#keys + 1] = k end
    end
    table.sort(keys)
    for _, k in ipairs(keys) do
      local size = #k + #host.cells[k]
      if #out > 0 and used + size > max then return out, k end
      out[#out + 1] = { key = k, value = host.cells[k] }
      used = used + size
    end
    return out, hi
  end
  function s:create() return true end
  return s
end

local program
local function start()
  program = {}
  local ces = {
    program_pubkey = function() return string.rep("\171", 32) end,
    now = function() return clock_us end,
    self = function() return { is_service = host.service, path = "/p/x" } end,
    account_read = function() return { balance = 5 } end,
    on_error = function() end,
    every = function(_, fn) program.tick = fn end,
    sleep = function(ms) clock_us = clock_us + ms * 1000; coroutine.yield() end,
    run = function() end,
    store = function() program.legacy = true; return store() end,
    file_stat = function() return nil, 22 end,
    conn = { set_listener = function(l) program.listener = l end },
  }
  if host.service then ces.kv = store() end
  local env = {
    ces = ces, string = string, table = table, math = math, pairs = pairs, ipairs = ipairs,
    tostring = tostring, tonumber = tonumber, type = type, pcall = pcall, error = error,
  }
  local chunk
  if setfenv then
    chunk = assert(loadstring(source, "=organelle"))
    setfenv(chunk, env)
  else
    chunk = assert(load(source, "=organelle", "t", env))
  end
  chunk()
  program.env = env
end

-- A stop without `on_sleep`, and then a cold wake.
local function restart() start() end

local ALICE, BOB = string.rep("\1", 32), string.rep("\2", 32)
local function hex(s) return (raw.gsub(s, ".", function(c) return string.format("%02x", c:byte()) end)) end

local function call(memo, payer, value)
  limit_patterns()
  local ok, reply = pcall(program.env.on_l2call, memo, { payer = payer or ALICE, value = value or 0 })
  free_patterns()
  if not ok then return "ERROR " .. tostring(reply) end
  return reply
end
-- Run many calls together, and change to the next call at each store call or
-- sleep. Each item of `calls` has `memo`, `payer` and `value`. Gives the replies.
local function burst(calls)
  local cos, replies, left = {}, {}, #calls
  for i, c in ipairs(calls) do
    cos[i] = coroutine.create(function()
      return program.env.on_l2call(c.memo, { payer = c.payer or ALICE, value = c.value or 0 })
    end)
  end
  host.yields, host.max_reads = true, 0
  limit_patterns()
  while left > 0 do
    for i, co in ipairs(cos) do
      if not replies[i] then
        local ok, reply = coroutine.resume(co)
        if not ok then reply = "ERROR " .. tostring(reply) end
        if coroutine.status(co) == "dead" then replies[i], left = reply, left - 1 end
      end
    end
  end
  free_patterns()
  host.yields = false
  return replies
end

-- Give the cost of `fn`.
local function measure(fn)
  cost.ops, cost.copied = 0, 0
  fn()
  return cost.ops, cost.copied
end

local function has(s, part) return raw.find(s, part, 1, true) ~= nil end
local function field(s, name) return raw.match(s, '"' .. name .. '":"?([^",}%]]*)') end
local function count(s, part)
  local n = 0
  for _ in raw.gmatch(s, part) do n = n + 1 end
  return n
end

local TAG, PAID = string.rep("a", 32), 2000000
local SMALL, LARGE = string.rep("ab", 300), string.rep("cd", 16384)

local function count_replies(replies, part)
  local n = 0
  for _, r in ipairs(replies) do if has(r, part) then n = n + 1 end end
  return n
end

-- A memo with value 0 must not use the CPU slice of the program.
local function check_memo_cost()
  for name, memo in pairs({
    spaces = string.rep(" ", 65536), words = string.rep("a ", 32768), ids = "ack ids " .. string.rep("1,", 32000),
    list = "list " .. TAG .. string.rep(" ", 65000), sync = "sync " .. TAG .. string.rep(" ", 65000),
  }) do
    local ops = measure(function() call(memo) end)
    check("a 64 KiB memo is cheap: " .. name, ops < 2000, true)
  end
end

-- ---- Tests ----

local tests = {}

function tests.room()
  check("ping", call("ping"), "ok shimu/room/v1 abababababababab")
  local r1 = call("post " .. TAG .. " " .. LARGE, ALICE, PAID)
  check("a 32 KiB post is stored", has(r1, '"ok":true') and has(r1, '"persisted":true'), true)
  local r2 = call("post " .. TAG .. " " .. SMALL, BOB, PAID)
  check("seq increases in the same second", tonumber(field(r2, "seq")) > tonumber(field(r1, "seq")), true)
  restart()
  local s1 = call("sync " .. TAG .. " 0")
  check("a stop keeps all events", count(s1, '"author"'), 2)
  check("the author is the payer", has(s1, hex(BOB)), true)
  check("since filters", count(call("sync " .. TAG .. " " .. field(r1, "seq")), '"author"'), 1)
  check("a low value fails", has(call("post " .. TAG .. " " .. SMALL, ALICE, 1000), "min_fee_required"), true)
  check("a large payload costs more", has(call("post " .. TAG .. " " .. LARGE, ALICE, 200000), "min_fee_required"), true)
  check("odd hex fails", has(call("post " .. TAG .. " abc", ALICE, PAID), "bad_args"), true)
  check("a short tag fails", has(call("post ab abcd", ALICE, PAID), "bad_args"), true)
  check("an unknown command", has(call("nope"), "unknown_cmd"), true)
  check("more spaces between the words", has(call("post  " .. TAG .. "   " .. SMALL, BOB, PAID), '"ok":true'), true)
  check_memo_cost()
  -- all cells expire during a sleep
  host.cells = {}
  clock_us = clock_us + 3600 * 1000000
  restart()
  local r3 = call("post " .. TAG .. " " .. SMALL, ALICE, PAID)
  check("seq increases after all cells expired", tonumber(field(r3, "seq")) > tonumber(field(r2, "seq")), true)
  -- a read error must not look like an empty room
  host.fail = "range"; restart()
  check("a read error is an error", has(call("post " .. TAG .. " " .. SMALL, ALICE, PAID), "db_error"), true)
  host.fail = "put"
  local other = string.rep("b", 32)
  host.fail = nil; call("sync " .. other); host.fail = "put"
  local r4 = call("post " .. other .. " " .. SMALL, ALICE, PAID)
  check("a failed write is not persisted", has(r4, '"persisted":false'), true)
  host.fail = nil
  program.env.on_sleep()
  restart()
  check("on_sleep writes it again", count(call("sync " .. other), '"author"'), 1)
  -- ring and memory limits
  for _ = 1, 40 do call("post " .. TAG .. " " .. LARGE, ALICE, PAID) end
  local bytes = 0
  for _, v in pairs(host.cells) do bytes = bytes + #v end
  check("a room stays below its byte limit", bytes < 1200 * 1024, true)
  for i = 1, 200 do call(string.format("post %s%04d abcd", string.rep("c", 28), i), ALICE, PAID) end
  check("the cache has a limit", tonumber(field(call("stat"), "rooms")) <= 65, true)
  local last = host.puts[#host.puts]
  check("each cell has a rent deposit", last.deposit > 0 and last.deposit < PAID, true)
  -- paging
  local page, seen, since = nil, 0, 0
  repeat
    page = call("sync " .. TAG .. " " .. since)
    check("a page is below the reply limit", #page <= 66000, true)
    seen = seen + count(page, '"author"')
    since = field(page, "seq")
  until not has(page, '"more":true')
  check("paging gives all events", seen, count(table.concat((function()
    local ks = {}
    for k in pairs(host.cells) do if has(k, "r:" .. TAG) then ks[#ks + 1] = k .. "\n" end end
    return ks
  end)()), "\n"))
  -- many calls together
  local calls, tags = {}, {}
  for i = 1, 12 do tags[i] = string.format("%s%04d", string.rep("d", 28), i) end
  for i = 1, 60 do calls[i] = { memo = "post " .. tags[i % 12 + 1] .. " " .. LARGE, value = PAID } end
  local replies = burst(calls)
  check("60 large posts together are all stored", count_replies(replies, '"persisted":true'), 60)
  local seqs, dup = {}, false
  for i, r in ipairs(replies) do
    local id = tags[i % 12 + 1] .. field(r, "seq")
    dup, seqs[id] = dup or seqs[id] ~= nil, true
  end
  check("each post of a burst has its own seq", dup, false)
  restart()
  calls = {}
  for i = 1, 36 do calls[i] = { memo = "sync " .. tags[i % 12 + 1] } end
  replies = burst(calls)
  check("cold reads together all answer", count_replies(replies, '"author"'), 36)
  check("one store read runs at a time", host.max_reads, 1)
  calls = {}
  for i = 1, 200 do calls[i] = { memo = "post " .. tags[1] .. " " .. LARGE, value = PAID } end
  replies = burst(calls)
  check("too many calls give busy, not an error",
    count_replies(replies, '"ok":true') + count_replies(replies, '"err":"busy"'), 200)
  check("a call works after the burst", has(call("post " .. TAG .. " " .. SMALL, ALICE, PAID), '"persisted":true'), true)
  host.fail = "range"; restart()
  check("read errors in a burst", count_replies(burst({ { memo = "sync " .. TAG }, { memo = "sync " .. TAG } }), "db_error"), 2)
  host.fail = nil
  check("a read error does not block the next read", has(call("sync " .. TAG), '"ok":true'), true)
end

function tests.mailbox()
  local a, b = hex(ALICE), hex(BOB)
  check("ping", call("ping"), "ok shimu/mailbox/v1 abababababababab")
  local m1 = call("send " .. b .. " " .. LARGE, ALICE, PAID)
  local m2 = call("send " .. b:upper() .. " " .. SMALL, ALICE, PAID)
  check("send stores", has(m1, '"persisted":true') and has(m2, '"persisted":true'), true)
  restart()
  local l = call("list", BOB)
  check("a stop keeps the messages", count(l, '"from"'), 2)
  check("only the recipient reads", count(call("list", ALICE), '"from"'), 0)
  check("the sender is the payer", has(l, a), true)
  check("ack of one id", has(call("ack ids " .. field(m1, "id"), BOB), '"deleted":1,"remaining":1'), true)
  restart()
  check("a deleted message stays deleted", count(call("list", BOB), '"from"'), 1)
  call("ack " .. field(m2, "id"), BOB)
  check("the store is empty after ack", next(host.cells), nil)
  clock_us = clock_us + 300 * 1000000
  restart()
  local m3 = call("send " .. b .. " " .. SMALL, ALICE, PAID)
  check("an id is not used again", tonumber(field(m3, "id")) > tonumber(field(m2, "id")), true)
  check("a late ack keeps the new message", has(call("ack " .. field(m2, "id"), BOB), '"remaining":1'), true)
  -- a failed erase must not bring a message back
  host.fail = "erase"
  call("ack " .. field(m3, "id"), BOB)
  host.fail = nil
  program.env.on_sleep()
  restart()
  check("on_sleep erases again", count(call("list", BOB), '"from"'), 0)
  for _ = 1, 16 do call("send " .. b .. " abcd", ALICE, PAID) end
  check("the quota of one sender", has(call("send " .. b .. " abcd", ALICE, PAID), "sender_quota_full"), true)
  check("another sender can send", has(call("send " .. b .. " abcd", BOB, PAID), '"ok":true'), true)
  check("a low value fails", has(call("send " .. b .. " abcd", BOB, 10), "min_fee_required"), true)
  check("a wrong key fails", has(call("send abcd abcd", BOB, PAID), "bad_args"), true)
  check_memo_cost()
  local many = {}
  for i = 1, 300 do many[i] = tostring(i) end
  check("too many ids fail", has(call("ack ids " .. table.concat(many, ","), BOB), "bad_args"), true)
  check("128 ids are correct", has(call("ack ids " .. table.concat(many, ",", 1, 128), BOB), '"deleted":0'), true)
  host.fail = "range"; restart()
  check("a read error is an error", has(call("list", BOB), "db_error"), true)
end

function tests.queue()
  check("ping", call("ping"), "ok shimu/queue/v1 abababababababab")
  check("put", has(call("put " .. TAG .. " t1 " .. LARGE, ALICE, PAID), '"persisted":true'), true)
  check("a task id is unique", has(call("put " .. TAG .. " t1 abcd", ALICE, PAID), "task_exists"), true)
  restart()
  local t = call("take " .. TAG .. " 60", BOB, PAID)
  check("take after a stop", field(t, "id"), "t1")
  check("take gives the data", has(t, LARGE), true)
  local token = field(t, "lease_token")
  restart()
  check("a lease stays after a stop", has(call("take " .. TAG, ALICE, PAID), '"empty":true'), true)
  check("only the worker completes", has(call("done " .. TAG .. " t1 " .. token .. " abcd", ALICE, PAID), "bad_lease"), true)
  check("done", has(call("done " .. TAG .. " t1 " .. token .. " " .. SMALL, BOB, PAID), '"state":"done"'), true)
  restart()
  local g = call("get " .. TAG .. " t1")
  check("the result stays after a stop", field(g, "result"), SMALL)
  check("the input of a completed task is gone", field(g, "data"), "")
  call("put " .. TAG .. " t2 abcd", ALICE, PAID)
  local t2 = call("take " .. TAG .. " 5", BOB, PAID)
  clock_us = clock_us + 10 * 1000000
  check("an expired lease goes back", has(call("list " .. TAG), '"id":"t2","state":"pending"'), true)
  check("a late done fails", has(call("done " .. TAG .. " t2 " .. field(t2, "lease_token") .. " ab", BOB, PAID), "lease_expired"), true)
  check("a low value fails", has(call("take " .. TAG, BOB, 5), "min_fee_required"), true)
  check("a missing task", has(call("get " .. TAG .. " nope"), "not_found"), true)
  local full_hits = 0
  for i = 1, 70 do
    local rp = call("put " .. TAG .. " n" .. i .. " " .. LARGE, ALICE, PAID)
    if has(rp, '"err":"queue_full"') then full_hits = full_hits + 1 end
  end
  check("full queue rejects excess puts with queue_full instead of dropping pending tasks", full_hits > 0, true)
  check("oldest pending task t2 was NOT evicted when queue filled", field(call("get " .. TAG .. " t2"), "state"), "pending")
  local bytes = 0
  for _, v in pairs(host.cells) do bytes = bytes + #v end
  check("a space stays below its byte limit", bytes < 1200 * 1024, true)
  -- completing a task makes room for one new put (evicting only the done task)
  local tk_fill = call("take " .. TAG .. " 60", BOB, PAID)
  local tid_fill = field(tk_fill, "id")
  check("complete one task in full space", has(call("done " .. TAG .. " " .. tid_fill .. " " .. field(tk_fill, "lease_token") .. " ab", BOB, PAID), '"state":"done"'), true)
  check("put succeeds once a done task can be evicted", has(call("put " .. TAG .. " after_done abcd", ALICE, PAID), '"ok":true'), true)
  check_memo_cost()
  -- small inputs with large results
  local grow = string.rep("e", 32)
  for i = 1, 40 do call("put " .. grow .. " g" .. i .. " ab", ALICE, PAID) end
  local last
  for _ = 1, 40 do
    local g2 = call("take " .. grow .. " 3600", BOB, PAID)
    last = field(g2, "id")
    call("done " .. grow .. " " .. last .. " " .. field(g2, "lease_token") .. " " .. LARGE, BOB, PAID)
  end
  bytes = 0
  for k, v in pairs(host.cells) do if has(k, grow) then bytes = bytes + #v end end
  check("results stay below the byte limit", bytes < 1100 * 1024, true)
  check("the last result stays", field(call("get " .. grow .. " " .. last), "result"), LARGE)
  -- a take of the same task from two workers
  local one = string.rep("9", 32)
  call("put " .. one .. " only ab", ALICE, PAID)
  local both = burst({ { memo = "take " .. one, payer = ALICE, value = PAID }, { memo = "take " .. one, payer = BOB, value = PAID } })
  check("one worker gets a task", count_replies(both, '"id":"only"') .. count_replies(both, '"empty":true'), "11")
  host.fail = "range"; restart()
  check("a read error is an error", has(call("put " .. TAG .. " z1 abcd", ALICE, PAID), "db_error"), true)
end

function tests.beam()
  local function conn(id, key)
    local c = { id = id, pubkey = key or ALICE, out = "" }
    function c:write(d) if self.full then return nil, "tx_backpressure" end; self.out = self.out .. d; return true end
    function c:close() self.closed = true end
    return c
  end
  local function open(id, first, key)
    local c = conn(id, key)
    program.listener.on_open(c)
    limit_patterns()
    if first then program.listener.on_data(c, first) end
    free_patterns()
    return c
  end
  local function data(c, d) limit_patterns(); program.listener.on_data(c, d); free_patterns() end
  check("ping", call("ping"), "ok shimu/beam/v1 abababababababab")
  local page = open(1, "GET / HTTP/1.1\r\nHost: x\r\n\r\n")
  check("the page is HTTP 200", raw.match(page.out, "^HTTP/1.1 (%d+)"), "200")
  local head, body = raw.match(page.out, "^(.-)\r\n\r\n(.*)$")
  check("Content-Length is correct", tonumber(raw.match(head, "Content%-Length: (%d+)")), #body)
  check("the page closes", page.closed, true)
  check("HEAD has no body", raw.match(open(2, "HEAD / HTTP/1.1\r\n\r\n").out, "\r\n\r\n(.*)$"), "")
  check("the page does not count itself", has(page.out, "<td>Open connections</td><td>0</td>"), true)
  local st = open(3, "GET /stat?x=1 HTTP/1.1\r\n\r\n").out
  check("stat is JSON", has(st, '"service":"beam"') and has(st, '"errors":0'), true)
  check("a relay has no store fields", has(st, "db_ok"), false)
  check("an unknown page is 404", has(open(4, "GET /x HTTP/1.1\r\n\r\n").out, "404"), true)
  check("POST is 405", has(open(5, "POST / HTTP/1.1\r\n\r\n").out, "405"), true)
  check("a WebSocket frame closes", open(6, "\0\0\0\5GET /").closed, true)
  check("a bad join", open(7, "JOIN x\n").out, "ERR bad_join\n")
  check("a long header closes", open(8, string.rep("A", 3000)).out, "ERR header_too_large\n")
  local a = open(10, "JOIN " .. TAG .. " ROOM\n", ALICE)
  local b = open(11, "JOIN " .. TAG .. " ROOM\n", BOB)
  check("the first peer joins", raw.match(a.out, "^[^\n]*"), "JOINED 1")
  check("the second peer joins", b.out, "JOINED 2\n")
  a.out = ""
  data(b, "CHUNK 0 " .. LARGE:sub(1, 20000)); data(b, LARGE:sub(20001) .. "\r\nDONE x\n")
  check("a split line arrives complete", a.out,
    "MSG 020202020202 CHUNK 0 " .. LARGE .. "\nMSG 020202020202 DONE x\n")
  -- many short lines in one event
  local c = open(12, "JOIN " .. string.rep("7", 32) .. "\n", ALICE)
  local d = open(13, "JOIN " .. string.rep("7", 32) .. "\n", BOB)
  c.out = ""
  local ops, copied = measure(function() data(d, string.rep("ab\n", 1000)) end)
  check("1000 lines arrive in order", c.out, string.rep("MSG 020202020202 ab\n", 1000))
  check("the work for each line is small", ops < 4000 and copied < 20000, true)
  ops, copied = measure(function() data(d, string.rep("\n", 65536)) end)
  check("a flood of lines is cheap", ops < 4000 and copied < 200000, true)
  check("a flood of lines closes the sender", d.closed, true)
  check("the sender learns the reason", has(d.out, "ERR too_many_lines\n"), true)
  check("the other peer stays", c.closed, nil)
  data(c, "x\ny")
  check("an incomplete line stays in the buffer", c.closed, nil)
  data(c, string.rep("z", 80000))
  check("a line above the limit closes", has(c.out, "ERR frame_too_large\n") and c.closed, true)
  a.full = true
  data(b, "CHUNK 1 ab\n")
  check("a peer that cannot take data closes", a.closed, true)
  check("the other peer learns it", has(b.out, "PEER_LEAVE 010101010101"), true)
  clock_us = clock_us + 200 * 1000000
  program.tick()
  check("an idle connection closes", b.closed, true)
  check("no connection stays", has(call("stat"), '"conns":0,"rooms":0'), true)
end

start()
tests[kind]()

if kind ~= "beam" then
  -- the legacy host has no `ces.kv`
  host.service, host.cells, host.fail = false, {}, nil
  start()
  check("a flat program opens its own kv file", program.legacy, true)
  check("a flat program has a store", has(call("stat"), '"db_ok":true'), true)
end

print(string.format("%s PASSED=%d FAILED=%d", kind, passed, failed))
os.exit(failed == 0 and 0 or 1)
