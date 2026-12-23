-- blogdir.lua - Code-pinned shared CES server blog directory & thermal front page (blogdir/v2)
-- Cryptographically authenticated by info.payer for author records; open irreversible fuel burn
-- for story heat (Newton's Law of Cooling + burn/day + permanent historical fuel burned).
-- Zero Lua regex patterns (plain finds and byte scans only).

local MAX_MEMO_BYTES   = 16384
local MAX_ENTRIES      = 128
local MAX_STORIES      = 256
local MAX_SCAN_BYTES   = 262144
local MIN_REGISTER_VAL = 300000
local MIN_BURN_VAL     = 1000000
local WRITE_FEE_KB     = 13500
local RENT_BYTE_DAY    = 1500
local SECS_PER_DAY     = 86400
local HEAT_HALF_LIFE_S = 86400
local LN2              = 0.6931471805599453
local HEAT_FLOOR_RAW   = 1000
local BLOG_PREFIX      = "pub:b:"
local STORY_PREFIX     = "pub:s:"

local VALID_ACCENTS = {
  vermilion = true, amber = true, cobalt = true, forest = true, plum = true,
}

local function to_hex(bin)
  if type(bin) ~= "string" then return "" end
  local out = {}
  for i = 1, #bin do out[i] = string.format("%02x", bin:byte(i)) end
  return table.concat(out)
end

local function is_hex64(s)
  if type(s) ~= "string" or #s ~= 64 then return false end
  for i = 1, 64 do
    local b = s:byte(i)
    if not ((b >= 48 and b <= 57) or (b >= 97 and b <= 102) or (b >= 65 and b <= 70)) then
      return false
    end
  end
  return true
end

local function now_s()
  local us = (ces and ces.now) and ces.now() or 0
  return math.floor(us / 1000000)
end

local PROG_ID = to_hex((ces and ces.program_pubkey) and ces.program_pubkey() or ""):sub(1, 16)

local function trim(s)
  if type(s) ~= "string" then return "" end
  local i, j = 1, #s
  while i <= j do
    local b = s:byte(i)
    if b == 32 or b == 9 or b == 10 or b == 13 then i = i + 1 else break end
  end
  while j >= i do
    local b = s:byte(j)
    if b == 32 or b == 9 or b == 10 or b == 13 then j = j - 1 else break end
  end
  if i > j then return "" end
  return s:sub(i, j)
end

local function sanitize_line(s, max_len)
  if type(s) ~= "string" then return "" end
  local out, prev_sp, tot = {}, false, 0
  for i = 1, #s do
    local b = s:byte(i)
    if b == 9 or b == 10 or b == 13 or b == 32 then
      if tot > 0 and not prev_sp then
        out[#out + 1] = " "
        tot = tot + 1
        prev_sp = true
      end
    elseif b >= 32 and b ~= 127 then
      out[#out + 1] = string.char(b)
      tot = tot + 1
      prev_sp = false
    end
    if max_len and tot >= max_len then break end
  end
  return trim(table.concat(out))
end

local function sanitize_handle(s)
  if type(s) ~= "string" then return "" end
  local t = trim(s):lower()
  if t:sub(1, 1) == "@" then t = t:sub(2) end
  local out, n = {}, math.min(#t, 32)
  for i = 1, n do
    local b = t:byte(i)
    if (b >= 48 and b <= 57) or (b >= 97 and b <= 122) or b == 45 or b == 95 then
      out[#out + 1] = string.char(b)
    end
  end
  return table.concat(out)
end

local function valid_slug(s)
  if type(s) ~= "string" then return false end
  local n = #s
  if n < 1 or n > 64 then return false end
  if s == "t" or s == "api" or s == "assets" or s == "health" then return false end
  for i = 1, n do
    local b = s:byte(i)
    if not ((b >= 48 and b <= 57) or (b >= 97 and b <= 122) or b == 45) then
      return false
    end
  end
  return true
end

local function sanitize_tags(raw)
  local tags = {}
  if type(raw) == "table" then
    for i = 1, math.min(6, #raw) do
      local tg = sanitize_line(tostring(raw[i] or ""), 24):lower()
      if #tg > 0 then tags[#tags + 1] = tg end
    end
  end
  return tags
end

-- Newton's Law of Cooling: H(t) = H0 * 2^(-(now - heat_ts) / HEAT_HALF_LIFE_S)
local function cool_heat(heat, heat_ts, now)
  local h = tonumber(heat) or 0
  if h <= 0 then return 0 end
  local ts = tonumber(heat_ts) or 0
  local dt = (ts > 0 and now > ts) and (now - ts) or 0
  if dt > 0 then
    h = h * math.exp(-dt * LN2 / HEAT_HALF_LIFE_S)
  end
  if h < HEAT_FLOOR_RAW then return 0 end
  return math.floor(h)
end

local function compute_burn_per_day(burned_total, published_s, now)
  local tot = tonumber(burned_total) or 0
  if tot <= 0 then return 0 end
  local pub = tonumber(published_s) or 0
  local age_days = 1.0
  if pub > 0 and now > pub then
    local d = (now - pub) / SECS_PER_DAY
    if d > 1.0 then age_days = d end
  end
  return math.floor(tot / age_days)
end

local function enrich_story_metrics(rec, now)
  local temp = cool_heat(rec.heat, rec.heat_ts, now)
  local burned = math.max(0, math.floor(tonumber(rec.burned_total) or 0))
  local pub = math.max(0, math.floor(tonumber(rec.published_s) or 0))
  local bpd = compute_burn_per_day(burned, pub, now)
  return {
    owner        = rec.owner,
    slug         = rec.slug,
    title        = rec.title or rec.slug,
    summary      = rec.summary or "",
    tags         = rec.tags or {},
    published_s  = pub,
    reading_min  = math.max(1, math.floor(tonumber(rec.reading_min) or 1)),
    price_raw    = math.max(0, math.floor(tonumber(rec.price_raw) or 0)),
    handle       = rec.handle or "",
    author       = rec.author or "",
    blog_title   = rec.blog_title or "",
    accent       = rec.accent or "amber",
    verified     = rec.verified ~= false,
    temp         = temp,
    burned_total = burned,
    burn_per_day = bpd,
    burn_count   = math.max(0, math.floor(tonumber(rec.burn_count) or 0)),
    heat_ts      = math.max(0, math.floor(tonumber(rec.heat_ts) or 0)),
    updated_s    = math.max(0, math.floor(tonumber(rec.updated_s) or 0)),
  }
end

-- Bounded zero-regex JSON encoder & decoder
local ESC = { ['"'] = '\\"', ['\\'] = '\\\\', ['\b'] = '\\b', ['\f'] = '\\f', ['\n'] = '\\n', ['\r'] = '\\r', ['\t'] = '\\t' }
for b = 0, 31 do
  local c = string.char(b)
  if not ESC[c] then ESC[c] = string.format('\\u%04x', b) end
end

local function json_str(s)
  local out = { '"' }
  for i = 1, #s do
    local c = s:sub(i, i)
    out[#out + 1] = ESC[c] or c
  end
  out[#out + 1] = '"'
  return table.concat(out)
end

local function is_array(t)
  local n, mx = 0, 0
  for k in pairs(t) do
    if type(k) ~= "number" or k < 1 or k ~= math.floor(k) then return false end
    n = n + 1
    if k > mx then mx = k end
  end
  return n == mx
end

local function json_encode(v, depth)
  depth = depth or 0
  if depth > 12 then return "null" end
  local ty = type(v)
  if ty == "nil" then return "null"
  elseif ty == "boolean" then return v and "true" or "false"
  elseif ty == "number" then
    if v ~= v or v == math.huge or v == -math.huge then return "0" end
    return string.format("%.0f", math.floor(v))
  elseif ty == "string" then return json_str(v)
  elseif ty == "table" then
    if is_array(v) then
      local p = {}
      for i = 1, #v do p[i] = json_encode(v[i], depth + 1) end
      return "[" .. table.concat(p, ",") .. "]"
    else
      local p = {}
      for k, val in pairs(v) do
        p[#p + 1] = json_str(tostring(k)) .. ":" .. json_encode(val, depth + 1)
      end
      return "{" .. table.concat(p, ",") .. "}"
    end
  end
  return "null"
end

local SIMPLE_ESC = { [34] = '"', [92] = '\\', [47] = '/', [98] = '\b', [102] = '\f', [110] = '\n', [114] = '\r', [116] = '\t' }

local function json_decode(str)
  if type(str) ~= "string" or #str == 0 or #str > MAX_MEMO_BYTES then return nil end
  local pos, len, items = 1, #str, 0
  local function skip_ws()
    while pos <= len do
      local b = str:byte(pos)
      if b == 32 or b == 9 or b == 10 or b == 13 then pos = pos + 1 else return end
    end
  end
  local parse_val
  local function parse_str()
    pos = pos + 1
    local out = {}
    while pos <= len do
      local b = str:byte(pos)
      if b == 34 then pos = pos + 1; return table.concat(out)
      elseif b == 92 then
        pos = pos + 1
        if pos > len then return nil end
        local eb = str:byte(pos)
        if SIMPLE_ESC[eb] then out[#out + 1] = SIMPLE_ESC[eb]; pos = pos + 1
        elseif eb == 117 and pos + 4 <= len then
          local hex = str:sub(pos + 1, pos + 4)
          local cp = tonumber(hex, 16)
          if not cp then return nil end
          if cp < 128 then out[#out + 1] = string.char(cp) else out[#out + 1] = "?" end
          pos = pos + 5
        else return nil end
      elseif b < 32 then return nil
      else out[#out + 1] = string.char(b); pos = pos + 1 end
    end
    return nil
  end
  local function parse_num()
    local st = pos
    if str:byte(pos) == 45 then pos = pos + 1 end
    while pos <= len do
      local b = str:byte(pos)
      if (b >= 48 and b <= 57) or b == 46 or b == 101 or b == 69 or b == 43 or b == 45 then pos = pos + 1 else break end
    end
    return tonumber(str:sub(st, pos - 1))
  end
  local function parse_arr(d)
    if d > 8 then return nil end
    pos = pos + 1; skip_ws()
    local arr = {}
    if str:byte(pos) == 93 then pos = pos + 1; return arr end
    while pos <= len do
      items = items + 1; if items > 1024 then return nil end
      local v = parse_val(d + 1); if v == nil then return nil end
      arr[#arr + 1] = v; skip_ws()
      local b = str:byte(pos)
      if b == 93 then pos = pos + 1; return arr
      elseif b == 44 then pos = pos + 1; skip_ws()
      else return nil end
    end
    return nil
  end
  local function parse_obj(d)
    if d > 8 then return nil end
    pos = pos + 1; skip_ws()
    local obj = {}
    if str:byte(pos) == 125 then pos = pos + 1; return obj end
    while pos <= len do
      if str:byte(pos) ~= 34 then return nil end
      local k = parse_str(); if not k then return nil end
      skip_ws(); if str:byte(pos) ~= 58 then return nil end
      pos = pos + 1; skip_ws()
      items = items + 1; if items > 1024 then return nil end
      local v = parse_val(d + 1); if v == nil then return nil end
      obj[k] = v; skip_ws()
      local b = str:byte(pos)
      if b == 125 then pos = pos + 1; return obj
      elseif b == 44 then pos = pos + 1; skip_ws()
      else return nil end
    end
    return nil
  end
  parse_val = function(d)
    skip_ws()
    if pos > len then return nil end
    local b = str:byte(pos)
    if b == 34 then return parse_str()
    elseif b == 123 then return parse_obj(d)
    elseif b == 91 then return parse_arr(d)
    elseif b == 116 and str:sub(pos, pos + 3) == "true" then pos = pos + 4; return true
    elseif b == 102 and str:sub(pos, pos + 4) == "false" then pos = pos + 5; return false
    elseif b == 110 and str:sub(pos, pos + 3) == "null" then pos = pos + 4; return false
    elseif b == 45 or (b >= 48 and b <= 57) then return parse_num()
    end
    return nil
  end
  local v = parse_val(0)
  if v == nil then return nil end
  skip_ws()
  if pos <= len then return nil end
  return v
end

local function kv_store()
  if ces and ces.kv then return ces.kv end
  return nil
end

-- Deferred KV deposits so l2call payments (settled on l2Reply) commit cleanly into KV storage rent!
local pending_deposits = {}
local draining = false

local function queue_deposit(key, amount)
  local a = math.floor(tonumber(amount) or 0)
  if a <= 0 or type(key) ~= "string" or #key == 0 then return end
  pending_deposits[key] = (pending_deposits[key] or 0) + a
end

local function drain_pending()
  if draining then return end
  local kv = kv_store()
  if not kv or not kv.deposit then return end
  draining = true
  local keys = {}
  for k in pairs(pending_deposits) do keys[#keys + 1] = k end
  for i = 1, #keys do
    local k = keys[i]
    local amt = pending_deposits[k] or 0
    if amt > 0 then
      local ok, err = kv:deposit(k, amt)
      if ok then
        pending_deposits[k] = nil
      elseif tostring(err) == "not_found" then
        pending_deposits[k] = nil
      end
    else
      pending_deposits[k] = nil
    end
  end
  draining = false
end

local function kv_put_safe(kv, key, payload, target_dep)
  local dep = math.max(0, math.floor(tonumber(target_dep) or 0))
  local ok, err = kv:put(key, payload, dep)
  if ok then return true, dep, false end
  -- Fallback: put with 0 extra deposit if l2call payment hasn't settled yet, queue deposit for post-reply drain!
  local ok2, err2 = kv:put(key, payload, 0)
  if ok2 then
    if dep > 0 then queue_deposit(key, dep) end
    return true, 0, (dep > 0)
  end
  return false, err2 or err, false
end

local function scan_blogs()
  local kv = kv_store()
  if not kv then return {} end
  local entries = {}
  local cursor, hi = BLOG_PREFIX, "pub:b;"
  for _ = 1, 8 do
    local batch, nxt = kv:range(cursor, hi, MAX_SCAN_BYTES)
    if type(batch) ~= "table" or #batch == 0 then break end
    for i = 1, #batch do
      local e = batch[i]
      if type(e) == "table" and type(e.key) == "string" and e.key:sub(1, #BLOG_PREFIX) == BLOG_PREFIX then
        local rec = json_decode(e.value)
        if type(rec) == "table" and type(rec.owner) == "string" and #rec.owner == 64 then
          entries[#entries + 1] = rec
        end
      end
    end
    if type(nxt) ~= "string" or #nxt == 0 or nxt <= cursor or nxt >= hi then break end
    cursor = nxt
  end
  table.sort(entries, function(a, b)
    local ua, ub = tonumber(a.updated_s) or 0, tonumber(b.updated_s) or 0
    if ua ~= ub then return ua > ub end
    return tostring(a.owner or "") < tostring(b.owner or "")
  end)
  if #entries > MAX_ENTRIES then
    local cut = {}
    for i = 1, MAX_ENTRIES do cut[i] = entries[i] end
    entries = cut
  end
  return entries
end

local function scan_stories(now)
  local kv = kv_store()
  if not kv then return {} end
  local stories = {}
  local cursor, hi = STORY_PREFIX, "pub:s;"
  for _ = 1, 12 do
    local batch, nxt = kv:range(cursor, hi, MAX_SCAN_BYTES)
    if type(batch) ~= "table" or #batch == 0 then break end
    for i = 1, #batch do
      local e = batch[i]
      if type(e) == "table" and type(e.key) == "string" and e.key:sub(1, #STORY_PREFIX) == STORY_PREFIX then
        local rec = json_decode(e.value)
        if type(rec) == "table" and is_hex64(rec.owner) and valid_slug(rec.slug) and rec.verified ~= false then
          stories[#stories + 1] = enrich_story_metrics(rec, now)
        end
      end
    end
    if type(nxt) ~= "string" or #nxt == 0 or nxt <= cursor or nxt >= hi then break end
    cursor = nxt
  end
  table.sort(stories, function(a, b)
    if a.temp ~= b.temp then return a.temp > b.temp end
    if a.published_s ~= b.published_s then return a.published_s > b.published_s end
    return tostring(a.slug or "") < tostring(b.slug or "")
  end)
  if #stories > MAX_STORIES then
    local cut = {}
    for i = 1, MAX_STORIES do cut[i] = stories[i] end
    stories = cut
  end
  return stories
end

local function split_first(s)
  local sp = s:find(" ", 1, true)
  if not sp then return s, "" end
  return s:sub(1, sp - 1), trim(s:sub(sp + 1))
end

local function count_owner_stories(kv, owner)
  local pfx = STORY_PREFIX .. owner .. ":"
  local hi  = STORY_PREFIX .. owner .. ";"
  local existing = {}
  local count = 0
  local cursor = pfx
  local pages = 0
  while pages < 4 and count < 64 do
    pages = pages + 1
    local rows, nxt = kv:range(cursor, hi, 262144)
    if type(rows) ~= "table" or #rows == 0 then break end
    for i = 1, #rows do
      local k = rows[i] and rows[i].key
      if type(k) == "string" and k:sub(1, #pfx) == pfx and not existing[k] then
        existing[k] = true
        count = count + 1
      end
    end
    if type(nxt) ~= "string" or #nxt == 0 or nxt <= cursor or nxt >= hi then break end
    cursor = nxt
  end
  return count, existing
end

local MAX_STORIES_PER_OWNER = 40

local function build_author_story(kv, owner, blog_meta, item, now)
  if type(item) ~= "table" or not valid_slug(item.slug) then return nil, nil end
  local slug = item.slug
  local key = STORY_PREFIX .. owner .. ":" .. slug
  local prev = nil
  local raw_prev = kv:get(key)
  if type(raw_prev) == "string" and #raw_prev > 0 then
    prev = json_decode(raw_prev)
  end
  local title = sanitize_line(item.title or slug, 160)
  if #title == 0 then title = slug end
  local summary = sanitize_line(item.summary or "", 240)
  local pub = math.max(0, math.floor(tonumber(item.published_s) or 0))
  if pub == 0 and type(prev) == "table" and tonumber(prev.published_s) then
    pub = math.max(0, math.floor(tonumber(prev.published_s)))
  end
  if pub == 0 then pub = now end
  local rec = {
    owner        = owner,
    slug         = slug,
    title        = title,
    summary      = summary,
    tags         = sanitize_tags(item.tags),
    published_s  = pub,
    reading_min  = math.max(1, math.min(999, math.floor(tonumber(item.reading_min) or 1))),
    price_raw    = math.max(0, math.floor(tonumber(item.price_raw) or 0)),
    handle       = blog_meta.handle or "",
    author       = blog_meta.author or "",
    blog_title   = blog_meta.title or "",
    accent       = blog_meta.accent or "amber",
    verified     = true,
    -- Preserve thermal history across edits & re-announcements!
    heat         = (type(prev) == "table" and tonumber(prev.heat)) or 0,
    heat_ts      = (type(prev) == "table" and tonumber(prev.heat_ts)) or 0,
    burned_total = (type(prev) == "table" and tonumber(prev.burned_total)) or 0,
    burn_count   = (type(prev) == "table" and tonumber(prev.burn_count)) or 0,
    updated_s    = now,
  }
  local payload = json_encode(rec)
  if #payload > 1800 then return nil, nil end
  return key, payload
end

local function handle_register(rest, info)
  local payer = type(info) == "table" and info.payer or nil
  local paid  = type(info) == "table" and tonumber(info.value) or 0
  if type(payer) ~= "string" or #payer ~= 32 then
    return json_encode({ ok = false, error = "payer_required" })
  end
  if paid < MIN_REGISTER_VAL then
    return json_encode({ ok = false, error = "min_fee_required", min_value = MIN_REGISTER_VAL })
  end
  local dec = json_decode(rest)
  if type(dec) ~= "table" then
    return json_encode({ ok = false, error = "invalid_json" })
  end
  local now = now_s()
  local owner = to_hex(payer)
  local title = sanitize_line(dec.title or "", 120)
  if #title == 0 then title = "Untitled Blog" end
  local subtitle = sanitize_line(dec.subtitle or "", 200)
  local author = sanitize_line(dec.author or "", 64)
  local handle = sanitize_handle(dec.handle or "")
  local acc_raw = trim(tostring(dec.accent or "amber")):lower()
  local accent = VALID_ACCENTS[acc_raw] and acc_raw or "amber"
  local posts = math.max(0, math.min(10000, math.floor(tonumber(dec.posts) or 0)))
  local latest_slug = valid_slug(dec.latest_slug) and dec.latest_slug or ""
  local latest_title = sanitize_line(dec.latest_title or "", 160)
  local latest_summary = sanitize_line(dec.latest_summary or "", 220)
  local latest_pub = math.max(0, math.floor(tonumber(dec.latest_published_s) or 0))
  local tags = sanitize_tags(dec.latest_tags)
  local rec = {
    owner = owner,
    handle = handle,
    author = author,
    title = title,
    subtitle = subtitle,
    accent = accent,
    posts = posts,
    latest_slug = latest_slug,
    latest_title = latest_title,
    latest_summary = latest_summary,
    latest_tags = tags,
    latest_published_s = latest_pub,
    updated_s = now,
  }
  local payload = json_encode(rec)
  if #payload > 1536 then
    return json_encode({ ok = false, error = "entry_too_large" })
  end
  local kv = kv_store()
  if not kv then return json_encode({ ok = false, error = "no_kv" }) end
  local key = BLOG_PREFIX .. owner

  -- Prepare all candidate story records first to enforce per-owner cap and full write-fee accounting
  local blog_meta = { handle = handle, author = author, title = title, accent = accent }
  local cand_items = {}
  if type(dec.story_items) == "table" and #dec.story_items > 0 then
    local n_items = math.min(20, #dec.story_items)
    for i = 1, n_items do cand_items[#cand_items + 1] = dec.story_items[i] end
  elseif #latest_slug > 0 then
    cand_items[1] = {
      slug = latest_slug, title = latest_title, summary = latest_summary,
      tags = tags, published_s = latest_pub,
      reading_min = dec.latest_reading_min or 1,
      price_raw = dec.latest_price_raw or 0,
    }
  end

  local cur_cnt, cur_map = count_owner_stories(kv, owner)
  local prepared = {}
  local total_wcost = math.ceil(#payload / 1024) * WRITE_FEE_KB
  for i = 1, #cand_items do
    local sk, sp = build_author_story(kv, owner, blog_meta, cand_items[i], now)
    if sk and sp then
      if cur_map[sk] or cur_cnt < MAX_STORIES_PER_OWNER then
        if not cur_map[sk] then
          cur_map[sk] = true
          cur_cnt = cur_cnt + 1
        end
        local sw = math.ceil(#sp / 1024) * WRITE_FEE_KB
        -- Only include additional stories while paid covers all cumulative write fees
        if paid >= (total_wcost + sw) then
          total_wcost = total_wcost + sw
          prepared[#prepared + 1] = { key = sk, payload = sp }
        end
      end
    end
  end
  if paid < total_wcost then
    return json_encode({ ok = false, error = "min_fee_required", min_value = total_wcost })
  end

  local net = math.max(0, paid - total_wcost)
  local dep = (#prepared > 0) and math.floor(net * 0.45) or math.floor(net * 0.80)
  local ok, err = kv_put_safe(kv, key, payload, dep)
  if not ok then
    return json_encode({ ok = false, error = "kv_put_failed:" .. tostring(err) })
  end
  local synced = 0
  if #prepared > 0 then
    local dep_each = math.floor(math.max(0, net - dep) * 0.7 / #prepared)
    for i = 1, #prepared do
      if kv_put_safe(kv, prepared[i].key, prepared[i].payload, dep_each) then
        synced = synced + 1
      end
    end
  end
  return json_encode({ ok = true, owner = owner, updated_s = rec.updated_s, synced_stories = synced, entry = rec })
end

local function handle_burn(rest, info)
  local payer = type(info) == "table" and info.payer or nil
  local paid  = type(info) == "table" and math.floor(tonumber(info.value) or 0) or 0
  if type(payer) ~= "string" or #payer ~= 32 then
    return json_encode({ ok = false, error = "payer_required" })
  end
  if paid < MIN_BURN_VAL then
    return json_encode({ ok = false, error = "min_burn_required", min_value = MIN_BURN_VAL })
  end
  local dec = json_decode(rest)
  if type(dec) ~= "table" then
    return json_encode({ ok = false, error = "invalid_json" })
  end
  local owner = trim(tostring(dec.owner or "")):lower()
  local slug  = trim(tostring(dec.slug or "")):lower()
  if not is_hex64(owner) then
    return json_encode({ ok = false, error = "invalid_owner" })
  end
  if not valid_slug(slug) then
    return json_encode({ ok = false, error = "invalid_slug" })
  end
  local kv = kv_store()
  if not kv then return json_encode({ ok = false, error = "no_kv" }) end
  local now = now_s()
  local key = STORY_PREFIX .. owner .. ":" .. slug
  local rec = nil
  local raw_prev = kv:get(key)
  if type(raw_prev) == "string" and #raw_prev > 0 then
    rec = json_decode(raw_prev)
  end
  if type(rec) ~= "table" then
    -- Only the story owner may create a brand-new thermal story record; blocks impersonation & eclipse DoS!
    if to_hex(payer) ~= owner then
      return json_encode({ ok = false, error = "story_not_registered" })
    end
    local bmeta = {}
    local raw_b = kv:get(BLOG_PREFIX .. owner)
    if type(raw_b) == "string" and #raw_b > 0 then
      local bd = json_decode(raw_b)
      if type(bd) == "table" then bmeta = bd end
    end
    local title = sanitize_line(dec.title or slug, 160)
    if #title == 0 then title = slug end
    local acc_raw = trim(tostring(bmeta.accent or dec.accent or "amber")):lower()
    local accent = VALID_ACCENTS[acc_raw] and acc_raw or "amber"
    local pub = math.max(0, math.floor(tonumber(dec.published_s) or 0))
    if pub == 0 then pub = now end
    rec = {
      owner        = owner,
      slug         = slug,
      title        = title,
      summary      = sanitize_line(dec.summary or "", 240),
      tags         = sanitize_tags(dec.tags),
      published_s  = pub,
      reading_min  = math.max(1, math.min(999, math.floor(tonumber(dec.reading_min) or 1))),
      price_raw    = math.max(0, math.floor(tonumber(dec.price_raw) or 0)),
      handle       = bmeta.handle or sanitize_handle(dec.handle or ""),
      author       = bmeta.author or sanitize_line(dec.author or "", 64),
      blog_title   = bmeta.title or sanitize_line(dec.blog_title or "", 120),
      accent       = accent,
      verified     = true,
      heat         = 0,
      heat_ts      = 0,
      burned_total = 0,
      burn_count   = 0,
      updated_s    = now,
    }
  end
  local cur_heat = cool_heat(rec.heat, rec.heat_ts, now)
  rec.heat = cur_heat + paid
  rec.heat_ts = now
  rec.burned_total = (tonumber(rec.burned_total) or 0) + paid
  rec.burn_count = (tonumber(rec.burn_count) or 0) + 1
  rec.updated_s = now
  local payload = json_encode(rec)
  if #payload > 1800 then
    return json_encode({ ok = false, error = "entry_too_large" })
  end
  -- Irreversibly commit portion of burned fuel into blogdir KV rent so hot stories stay indexed long-term!
  local rent_dep = math.floor(paid * 0.50)
  local ok, err = kv_put_safe(kv, key, payload, rent_dep)
  if not ok then
    return json_encode({ ok = false, error = "kv_put_failed:" .. tostring(err) })
  end
  local enriched = enrich_story_metrics(rec, now)
  return json_encode({
    ok           = true,
    owner        = owner,
    slug         = slug,
    added        = paid,
    temp         = enriched.temp,
    burn_per_day = enriched.burn_per_day,
    burned_total = enriched.burned_total,
    burn_count   = enriched.burn_count,
    story        = enriched,
  })
end

local function handle_remove_story(rest, info)
  local payer = type(info) == "table" and info.payer or nil
  if type(payer) ~= "string" or #payer ~= 32 then
    return json_encode({ ok = false, error = "payer_required" })
  end
  local slug = trim(rest):lower()
  if not valid_slug(slug) then
    return json_encode({ ok = false, error = "invalid_slug" })
  end
  local kv = kv_store()
  if not kv then return json_encode({ ok = false, error = "no_kv" }) end
  local owner = to_hex(payer)
  kv:erase(STORY_PREFIX .. owner .. ":" .. slug)
  return json_encode({ ok = true, removed = true, owner = owner, slug = slug })
end

local function handle_story_stat(rest)
  local owner, slug = split_first(trim(rest))
  owner = owner:lower()
  slug = slug:lower()
  if not is_hex64(owner) or not valid_slug(slug) then
    return json_encode({ ok = false, error = "invalid_target" })
  end
  local kv = kv_store()
  if not kv then return json_encode({ ok = false, error = "no_kv" }) end
  local now = now_s()
  local raw = kv:get(STORY_PREFIX .. owner .. ":" .. slug)
  if type(raw) ~= "string" or #raw == 0 then
    return json_encode({ ok = true, found = false, temp = 0, burn_per_day = 0, burned_total = 0, burn_count = 0 })
  end
  local rec = json_decode(raw)
  if type(rec) ~= "table" then
    return json_encode({ ok = true, found = false, temp = 0, burn_per_day = 0, burned_total = 0, burn_count = 0 })
  end
  local enriched = enrich_story_metrics(rec, now)
  return json_encode({
    ok           = true,
    found        = true,
    temp         = enriched.temp,
    burn_per_day = enriched.burn_per_day,
    burned_total = enriched.burned_total,
    burn_count   = enriched.burn_count,
    story        = enriched,
  })
end

local function handle_unlist(info)
  local payer = type(info) == "table" and info.payer or nil
  if type(payer) ~= "string" or #payer ~= 32 then
    return json_encode({ ok = false, error = "payer_required" })
  end
  local kv = kv_store()
  if not kv then return json_encode({ ok = false, error = "no_kv" }) end
  local owner = to_hex(payer)
  kv:erase(BLOG_PREFIX .. owner)
  return json_encode({ ok = true, unlisted = true, owner = owner })
end

function on_l2call(memo, info)
  drain_pending()
  if type(memo) ~= "string" or #memo == 0 or #memo > MAX_MEMO_BYTES then
    return json_encode({ ok = false, error = "bad_memo" })
  end
  local cmd, rest = split_first(trim(memo))
  if cmd == "ping" then
    return "ok blogdir/v2 " .. PROG_ID
  elseif cmd == "list" then
    local now = now_s()
    local all_blogs = scan_blogs()
    local all_stories = scan_stories(now)
    local off_s, lim_s = 0, #all_stories
    if #rest > 0 then
      local q = json_decode(rest)
      if type(q) == "table" then
        off_s = math.max(0, math.floor(tonumber(q.offset) or 0))
        if tonumber(q.limit) then lim_s = math.max(1, math.min(MAX_STORIES, math.floor(tonumber(q.limit)))) end
      end
    end
    -- Strictly pack serialized JSON under 54 KiB (below broker 60 KiB / 64 KiB cap) so list never breaks at scale!
    local MAX_LIST_BYTES = 54000
    local used = 180
    local out_stories = {}
    local out_blogs = {}
    local truncated = false
    for i = off_s + 1, math.min(#all_stories, off_s + lim_s) do
      local enc = json_encode(all_stories[i])
      if #out_stories > 0 and used + #enc + 1 > math.floor(MAX_LIST_BYTES * 0.65) then
        truncated = true
        break
      end
      out_stories[#out_stories + 1] = all_stories[i]
      used = used + #enc + 1
    end
    for i = 1, #all_blogs do
      local enc = json_encode(all_blogs[i])
      if used + #enc + 1 > MAX_LIST_BYTES then
        truncated = true
        break
      end
      out_blogs[#out_blogs + 1] = all_blogs[i]
      used = used + #enc + 1
    end
    return json_encode({
      ok            = true,
      now_s         = now,
      half_life_s   = HEAT_HALF_LIFE_S,
      total_blogs   = #all_blogs,
      total_stories = #all_stories,
      truncated     = truncated,
      blogs         = out_blogs,
      stories       = out_stories,
    })
  elseif cmd == "stat" then
    local now = now_s()
    local bs = scan_blogs()
    local ss = scan_stories(now)
    return json_encode({ ok = true, name = "blogdir", version = "2.0.0", entries = #bs, stories = #ss, half_life_s = HEAT_HALF_LIFE_S })
  elseif cmd == "register" then
    return handle_register(rest, info)
  elseif cmd == "burn" then
    return handle_burn(rest, info)
  elseif cmd == "story" then
    return handle_story_stat(rest)
  elseif cmd == "remove_story" then
    return handle_remove_story(rest, info)
  elseif cmd == "unlist" then
    return handle_unlist(info)
  end
  return json_encode({ ok = false, error = "unknown_cmd" })
end

function on_sleep()
  drain_pending()
end

if ces and ces.every then
  ces.every(150, drain_pending)
end

ces.run()
