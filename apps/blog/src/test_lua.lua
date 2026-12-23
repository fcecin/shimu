local src_dir = (debug.getinfo(1, "S").source or ""):match("^@?(.*)[/\\][^/\\]+$") or "."

local function make_ces(owner_bin, prog_bin)
  local kv_data = {}
  local kv_bal = {}
  local prog_wallet = 25000000
  local transfers = {}
  local cur_s = 1798000000
  local kv = {}
  local listener = nil
  function kv:get(k) return kv_data[k] end
  function kv:put(k, v, dep)
    local d = dep or 0
    if d > prog_wallet then return nil, 3 end
    prog_wallet = prog_wallet - d
    kv_data[k] = v
    kv_bal[k] = (kv_bal[k] or 0) + d
    return true, d
  end
  function kv:erase(k) kv_data[k] = nil; kv_bal[k] = nil; return true end
  function kv:stat(k)
    if not kv_data[k] then return { exists = false } end
    local bal = kv_bal[k] or 500000
    local stored = #k + 16 + #kv_data[k]
    local ttl_s = math.floor(bal * 86400 / (stored * 1500))
    if ttl_s < 172800 then ttl_s = 172800 end
    return { exists = true, size = #kv_data[k], ttl_s = ttl_s, balance = bal }
  end
  function kv:keys()
    local ks = {}; for k in pairs(kv_data) do ks[#ks+1] = k end; table.sort(ks); return ks
  end
  function kv:range(lo, hi, maxb)
    local ks = kv:keys(); local out = {}
    for _, k in ipairs(ks) do
      if k >= lo and (hi == "" or k < hi) then
        out[#out+1] = { key = k, value = kv_data[k] }
      end
    end
    return out, ""
  end
  function kv:deposit(k, amt)
    if not kv_data[k] then return nil, "not_found" end
    local a = amt or 0
    if a > prog_wallet then return nil, 3 end
    prog_wallet = prog_wallet - a
    kv_bal[k] = (kv_bal[k] or 0) + a
    return kv_bal[k]
  end
  local function settle(amt) prog_wallet = prog_wallet + amt end
  local function advance_s(ds) cur_s = cur_s + ds end
  local env = {
    now = function() return cur_s * 1000000 end,
    owner_pubkey = function() return owner_bin end,
    program_pubkey = function() return prog_bin end,
    self = function() return { is_service = true, path = "/h/test/blog" } end,
    kv = kv,
    account_read = function(k)
      if k == prog_bin then return { balance = prog_wallet } end
      return { balance = 0 }
    end,
    transfer = function(to, amt)
      if amt > prog_wallet then return nil, 3 end
      prog_wallet = prog_wallet - amt
      transfers[#transfers + 1] = { to = to, amount = amt }
      return true, prog_wallet
    end,
    conn = { set_listener = function(l) listener = l end },
    every = function() return 1 end,
    sleep = function() end,
    run = function() end,
  }
  local function http_req(method, path, host)
    assert(listener, "no HTTP listener registered")
    local chunks = {}
    local c = { id = path, closed = false }
    function c:write(s) chunks[#chunks + 1] = s; return true end
    function c:close() self.closed = true end
    listener.on_open(c)
    listener.on_data(c, method .. " " .. path .. " HTTP/1.1\r\nHost: " .. (host or "ces.pubcom.org") .. "\r\nConnection: close\r\n\r\n")
    return table.concat(chunks)
  end
  local function http_get(path, host) return http_req("GET", path, host) end
  return env, http_get, settle, advance_s, transfers, kv_data, kv_bal, http_req
end

local OWNER = string.rep("\xaa", 32)
local ALICE = string.rep("\xbb", 32)
local BOB   = string.rep("\xdd", 32)
local PROG  = string.rep("\xcc", 32)

-- Test 1: server.lua (free post, comments, keep, pay-per-read lock/unlock + ces.transfer, direct tip)
local env1, http_get, settle1, advance1, transfers1, kv_data1, kv_bal1, http_req1 = make_ces(OWNER, PROG)
_G.ces = env1
dofile(src_dir .. "/server.lua")
assert(on_l2call("ping", {}):find("ok blog/v1", 1, true), "ping failed")
local init_r = on_l2call('init {"title":"Alice Notes","author":"Alice","author_handle":"alice","theme_accent":"amber"}', { payer = OWNER })
assert(init_r:find('"ok":true', 1, true), "init failed: " .. init_r)
local pub_r = on_l2call('publish {"slug":"hello-world","title":"Hello World","body_md":"Line one.\\nLine two.\\n-- Sig.\\n\\nMix **bold**, *italic*, ***both***, _under_, snake_case_var.\\n\\n> Quote one\\n> Quote two\\n\\n- Top A\\n  - Nested A1\\n- Top B\\n\\n3. Third\\n4. Fourth\\n\\n| Col A | Col B |\\n| --- | --- |\\n| 1 | **2** |","tags":["ces","web"]}', { payer = OWNER, value = 25000000 })
assert(pub_r:find('"ok":true', 1, true) and pub_r:find('"pending":true', 1, true), "publish failed: " .. pub_r)
settle1(25000000)

-- Free post HTTP checks (/<slug>, no /p/ fallback, reserved slug rejected)
local post_http = http_get("/hello-world")
assert(post_http:find("200 OK", 1, true), "post HTTP not 200")
assert(post_http:find('href="./assets/style.css', 1, true), "post CSS path mismatch")
assert(post_http:find("Alive until ", 1, true), "post horizon missing")
local old_p_http = http_get("/p/hello-world")
assert(old_p_http:find("404 Not Found", 1, true), "old /p/ should 404")
local bad_slug_r = on_l2call('publish {"slug":"assets","title":"Bad","body_md":"hi"}', { payer = OWNER })
assert(bad_slug_r:find('"invalid_slug"', 1, true), "reserved slug assets must be rejected")

-- Test 1c: Pay-per-read story (strict private body, HTTP teaser only, unlock + 90% ces.transfer to owner!)
local paid_pub = on_l2call('publish {"slug":"secret-essay","title":"Secret Essay","price_raw":50000000,"body_md":"Free teaser paragraph.\\n\\n<!-- more -->\\n\\nULTRA_SECRET_PAID_BODY_XYZ"}', { payer = OWNER, value = 20000000 })
assert(paid_pub:find('"ok":true', 1, true), "paid publish failed: " .. paid_pub)
settle1(20000000)

-- Public HTTP MUST show preview & paywall card and NEVER leak secret body!
local paid_http = http_get("/secret-essay")
assert(paid_http:find("200 OK", 1, true), "paid HTTP not 200")
assert(paid_http:find("Free teaser paragraph.", 1, true), "paid HTTP missing teaser")
assert(paid_http:find("Pay-per-view on CES", 1, true) and paid_http:find("50M raw", 1, true), "paid HTTP missing paywall card")
assert(not paid_http:find("ULTRA_SECRET_PAID_BODY_XYZ", 1, true), "SECURITY LEAK: paid body appeared in public HTTP!")
local list_r = on_l2call("list", { payer = ALICE })
assert(not list_r:find("ULTRA_SECRET_PAID_BODY_XYZ", 1, true), "SECURITY LEAK: paid body leaked in list summary!")
assert(not list_r:find("<!-- more -->", 1, true), "list summary included raw <!-- more --> marker!")
local wbal = env1.account_read(PROG).balance
assert(wbal >= 8000000, "service wallet dropped below 8M keep floor: " .. tostring(wbal))

-- Unpaid l2call get from Alice MUST be locked and NEVER leak secret body!
local alice_locked = on_l2call("get secret-essay", { payer = ALICE })
assert(alice_locked:find('"locked":true', 1, true) and alice_locked:find('"price_raw":50000000', 1, true), "alice should see locked: " .. alice_locked)
assert(not alice_locked:find("ULTRA_SECRET_PAID_BODY_XYZ", 1, true), "SECURITY LEAK: paid body leaked to unpaid Alice!")

-- Owner ALWAYS sees full unlocked body!
local owner_get = on_l2call("get secret-essay", { payer = OWNER })
assert(owner_get:find('"locked":false', 1, true) and owner_get:find("ULTRA_SECRET_PAID_BODY_XYZ", 1, true), "owner should see full paid body")

-- Insufficient payment rejected!
local underpay = on_l2call("unlock secret-essay", { payer = ALICE, value = 10000000 })
assert(underpay:find('"insufficient_payment"', 1, true), "underpay should fail: " .. underpay)

-- Alice pays 50M to unlock -> gets full body immediately + 90% queued for ces.transfer to owner!
local unlocked_r = on_l2call("unlock secret-essay", { payer = ALICE, value = 50000000 })
assert(unlocked_r:find('"ok":true', 1, true) and unlocked_r:find('"locked":false', 1, true) and unlocked_r:find("ULTRA_SECRET_PAID_BODY_XYZ", 1, true), "unlock failed: " .. unlocked_r)
settle1(50000000)
-- Trigger drain via free get -> verifies permanent receipt AND outbound ces.transfer to OWNER!
local alice_reget = on_l2call("get secret-essay", { payer = ALICE })
assert(alice_reget:find('"locked":false', 1, true) and alice_reget:find('"unlocked":true', 1, true) and alice_reget:find("ULTRA_SECRET_PAID_BODY_XYZ", 1, true), "alice receipt reget failed: " .. alice_reget)
assert(#transfers1 == 1 and transfers1[1].to == OWNER and transfers1[1].amount >= 40000000, "author ces.transfer did not execute! count=" .. #transfers1)
-- Bob STILL locked!
local bob_locked = on_l2call("get secret-essay", { payer = BOB })
assert(bob_locked:find('"locked":true', 1, true) and not bob_locked:find("ULTRA_SECRET_PAID_BODY_XYZ", 1, true), "bob should remain locked")

-- Test 1d: Direct author tip -> ces.transfer to OWNER + O(1) economic gauges!
local tip_r = on_l2call("tip hello-world", { payer = BOB, value = 10000000 })
assert(tip_r:find('"ok":true', 1, true) and tip_r:find('"author_payout":9900000', 1, true), "tip failed: " .. tip_r)
settle1(10000000)
local stat_r = on_l2call("stat", {})
assert(#transfers1 == 2 and transfers1[2].to == OWNER and transfers1[2].amount == 9900000, "tip transfer did not execute!")
assert(stat_r:find('"version":"1.0.0"', 1, true), "version should be 1.0.0: " .. stat_r)
assert(stat_r:find('"unlock_count":1', 1, true) and stat_r:find('"unlock_earned":50000000', 1, true), "unlock gauge mismatch: " .. stat_r)
assert(stat_r:find('"tip_count":1', 1, true) and stat_r:find('"tip_earned":10000000', 1, true), "tip gauge mismatch: " .. stat_r)
assert(stat_r:find('"total_earned":60000000', 1, true) and stat_r:find('"earn_temp":60000000', 1, true), "earn_temp mismatch: " .. stat_r)

-- Test 1e: Rich rendering features (OG tags, cover_url, favicon.svg, footnotes, figcaption filter, heading anchors + auto-TOC, pinned, unlisted, static page, pagination)
local fav_http = http_get("/favicon.svg")
assert(fav_http:find("200 OK", 1, true) and fav_http:find("image/svg+xml", 1, true) and fav_http:find(">A</text>", 1, true), "favicon failed: " .. fav_http)

local rich_md = "Intro with note[^1] and second[^note2].\\n\\n## First Section\\n\\n![Sunset over hills](https://ces.pubcom.org/@alice/files/sunset.jpg)\\n\\n![IMG_1234.JPG](https://ces.pubcom.org/@alice/files/IMG_1234.JPG)\\n\\n## Second Section\\n\\n```lua\\nprint(42)\\n```\\n\\n### Third Subsection\\n\\nDone.\\n\\n[^1]: Footnote **one** text.\\n[^note2]: Second footnote."
local rich_pub = on_l2call('publish {"slug":"rich-guide","title":"Rich Guide","summary":"Deep dive summary","cover_url":"https://ces.pubcom.org/@alice/files/cover.jpg","pinned":true,"body_md":"' .. rich_md .. '","tags":["guide"]}', { payer = OWNER })
assert(rich_pub:find('"ok":true', 1, true), "rich publish failed: " .. rich_pub)

local rich_http = http_get("/rich-guide")
assert(rich_http:find('property="og:type" content="article"', 1, true), "missing og:type")
assert(rich_http:find('property="og:image" content="https://ces.pubcom.org/@alice/files/cover.jpg"', 1, true), "missing og:image")
assert(rich_http:find('name="twitter:card" content="summary_large_image"', 1, true), "missing twitter:card")
assert(rich_http:find('rel="icon" type="image/svg+xml" href="./favicon.svg"', 1, true), "missing favicon link")
assert(rich_http:find('class="story-cover"', 1, true), "missing story-cover")
assert(rich_http:find('class="toc-box"', 1, true) and rich_http:find('href="#sec-first-section"', 1, true), "missing auto-TOC")
assert(rich_http:find('id="sec-second-section"', 1, true) and rich_http:find('class="h-anchor"', 1, true), "missing heading anchor")
assert(rich_http:find('<figcaption>Sunset over hills</figcaption>', 1, true), "missing real figcaption")
assert(not rich_http:find('<figcaption>IMG_1234.JPG</figcaption>', 1, true), "raw filename should not render figcaption")
assert(rich_http:find('id="fnref-1"', 1, true) and rich_http:find('id="fn-1"', 1, true) and rich_http:find('<strong>one</strong>', 1, true), "missing footnotes")

-- Unlisted post: accessible directly, hidden from index, feed.xml, public list/api/posts, and prev/next!
local unl_pub = on_l2call('publish {"slug":"private-draft","title":"Unlisted Secret","unlisted":true,"body_md":"Only by exact link."}', { payer = OWNER })
assert(unl_pub:find('"ok":true', 1, true), "unlisted publish failed")
assert(http_get("/private-draft"):find("Only by exact link.", 1, true), "unlisted direct URL should work")
assert(not http_get("/"):find("Unlisted Secret", 1, true), "unlisted leaked into index!")
assert(not http_get("/feed.xml"):find("Unlisted Secret", 1, true), "unlisted leaked into feed.xml!")
assert(not on_l2call("list", { payer = ALICE }):find("private-draft", 1, true), "unlisted leaked to non-owner list!")
assert(on_l2call("list", { payer = OWNER }):find("private-draft", 1, true), "owner should still see unlisted in list!")

-- Static page (/about): linked in top nav, excluded from article feed/Atom/prev-next!
local pg_pub = on_l2call('publish {"slug":"about","title":"About","is_page":true,"body_md":"Hi, I am Alice."}', { payer = OWNER })
assert(pg_pub:find('"ok":true', 1, true), "page publish failed")
local idx_http = http_get("/")
assert(idx_http:find('href="./about">About</a>', 1, true), "static page missing from top nav!")
assert(not idx_http:find('<h2><a href="./about"', 1, true), "static page should not appear in article list!")
assert(not http_get("/feed.xml"):find("about", 1, true), "static page should not appear in Atom feed!")
local about_http = http_get("/about")
assert(about_http:find("Hi, I am Alice.", 1, true) and not about_http:find("post-nav", 1, true), "static page should omit post-nav!")

-- Pinned post appears first on index + pagination works across >12 posts!
assert(idx_http:find('Pinned</span>', 1, true), "pinned badge missing on index")
local p_pos = idx_http:find("Rich Guide", 1, true)
local h_pos = idx_http:find("Hello World", 1, true)
assert(p_pos and h_pos and p_pos < h_pos, "pinned post should sort above older posts")

settle1(200000000)
for pi = 1, 13 do
  local r = on_l2call('publish {"slug":"post-' .. pi .. '","title":"Post Number ' .. pi .. '","body_md":"Body ' .. pi .. '"}', { payer = OWNER })
  assert(r:find('"ok":true', 1, true), "bulk publish failed: " .. pi .. " -> " .. tostring(r))
end
local p1_http = http_get("/")
local p2_http = http_get("/?page=2")
assert(p1_http:find("Page 1 of 2", 1, true) and p1_http:find('href="./?page=2"', 1, true), "page 1 pager missing")
assert(p2_http:find("Page 2 of 2", 1, true) and p2_http:find('href="./"', 1, true), "page 2 pager missing")

-- Verify 24h cooling on earn_temp!
advance1(86400)
local stat_24h = on_l2call("stat", {})
assert(stat_24h:find('"earn_temp":30000000', 1, true) and stat_24h:find('"total_earned":60000000', 1, true), "24h earn_temp cooling mismatch: " .. stat_24h)

-- Test 1f: Export, 301 Redirects + chain flattening, Wikilinks + Backlinks, SEO/JSON Feed/JSON-LD, Scheduled, Views flush, Mentions, /raw/<slug>, zero-JS CSP
settle1(200000000)
assert(post_http:find("Content-Security-Policy: default-src 'none'", 1, true), "strict zero-JS CSP must stay enforced")

-- /raw/<slug> (free markdown OK, paywalled 402)
local raw_ok = http_get("/raw/hello-world")
assert(raw_ok:find("200 OK", 1, true) and raw_ok:find("text/plain; charset=utf-8", 1, true) and raw_ok:find("Line one.", 1, true), "raw free post failed: " .. raw_ok)
local raw_paid = http_get("/raw/secret-essay")
assert(raw_paid:find("402 ", 1, true) and not raw_paid:find("ULTRA_SECRET_PAID_BODY_XYZ", 1, true), "raw paid post must 402 without leaking body")

-- #3 301 Redirects + chain flattening + #4 Wikilinks + code exclusion + Backlinks + JSON-LD </script> escape
assert(on_l2call("redirect oldest-slug legacy-slug", { payer = OWNER }):find('"ok":true', 1, true), "manual redirect set failed")
local wik_pub = on_l2call('publish {"slug":"wiki-note","title":"Wiki </script> Note","renamed_from":"legacy-slug","body_md":"See [[hello-world]] and [[rich-guide|The Guide]]. Ignore `[[about]]` and:\\n```\\n[[about]]\\n```"}', { payer = OWNER })
assert(wik_pub:find('"ok":true', 1, true), "wiki publish failed: " .. wik_pub)
local wik_http = http_get("/wiki-note")
assert(wik_http:find('class="wikilink" href="./hello-world">Hello World</a>', 1, true), "wikilink title resolve failed")
assert(wik_http:find('class="wikilink" href="./rich-guide">The Guide</a>', 1, true), "wikilink custom label failed")
assert(wik_http:find('href="./raw/wiki-note">Raw</a>', 1, true), "colophon Raw link missing")
assert(wik_http:find('\\u003c/script\\u003e', 1, true) and not wik_http:find('"headline":"Wiki </script>', 1, true), "JSON-LD did not escape </script>!")
local about_back = http_get("/about")
assert(not about_back:find("Linked from", 1, true), "inline/fenced [[about]] should NOT create a backlink!")
local redir_http = http_get("/legacy-slug")
assert(redir_http:find("301 Moved Permanently", 1, true) and redir_http:find("Location: /wiki-note", 1, true), "301 redirect failed: " .. redir_http)
local flat_http = http_get("/oldest-slug")
assert(flat_http:find("301 Moved Permanently", 1, true) and flat_http:find("Location: /wiki-note", 1, true), "redirect chain flattening failed: " .. flat_http)
local back_http = http_get("/hello-world")
assert(back_http:find("Linked from (1)", 1, true) and back_http:find('href="./wiki-note">Wiki &lt;/script&gt; Note</a>', 1, true), "backlink missing on hello-world")
assert(back_http:find('application/ld+json', 1, true) and back_http:find('"BlogPosting"', 1, true), "JSON-LD missing on post")

-- #5 robots.txt, sitemap.xml, feed.json, RFC 4287 absolute feed.xml
assert(http_get("/robots.txt"):find("Sitemap: https://ces.pubcom.org/@alice/blog/sitemap.xml", 1, true), "robots.txt failed")
assert(http_get("/sitemap.xml"):find("<loc>https://ces.pubcom.org/@alice/blog/hello-world</loc>", 1, true), "sitemap.xml failed")
local atom_abs = http_get("/feed.xml")
assert(atom_abs:find('href="https://ces.pubcom.org/@alice/blog/feed.xml"', 1, true) and atom_abs:find('href="https://ces.pubcom.org/@alice/blog/hello-world"', 1, true), "RFC 4287 Atom absolute URLs failed: " .. atom_abs)
local fj = http_get("/feed.json")
assert(fj:find("200 OK", 1, true) and fj:find("https://jsonfeed.org/version/1.1", 1, true) and fj:find("hello-world", 1, true), "feed.json failed")

-- #6 Zero-cron Scheduled Publish
local fut_ts = math.floor(env1.now() / 1000000) + 3600
local sch_pub = on_l2call('publish {"slug":"tomorrow-news","title":"Tomorrow News","publish_at":' .. fut_ts .. ',"body_md":"From the future."}', { payer = OWNER })
assert(sch_pub:find('"ok":true', 1, true), "scheduled publish failed: " .. sch_pub)
assert(http_get("/tomorrow-news"):find("404 Not Found", 1, true), "future post must 404 before publish_at")
assert(http_get("/raw/tomorrow-news"):find("404 ", 1, true), "future raw post must 404 before publish_at")
assert(not http_get("/"):find("Tomorrow News", 1, true), "future post leaked to index")
assert(not http_get("/feed.json"):find("Tomorrow News", 1, true), "future post leaked to feed.json")
assert(not http_get("/sitemap.xml"):find("tomorrow-news", 1, true), "future post leaked to sitemap.xml")
assert(not on_l2call("list", { payer = ALICE }):find("tomorrow-news", 1, true), "future post leaked to public list")
assert(on_l2call("get tomorrow-news", { payer = ALICE }):find("not_found", 1, true), "future post leaked to public get")
assert(on_l2call("list", { payer = OWNER }):find("tomorrow-news", 1, true), "owner must still see scheduled post")
advance1(3605)
assert(http_get("/tomorrow-news"):find("From the future.", 1, true), "scheduled post did not auto-publish!")
assert(http_get("/raw/tomorrow-news"):find("From the future.", 1, true), "scheduled raw post did not auto-publish!")

-- #7 O(1) Cookieless Views flushed lazily on on_sleep()
on_sleep()
assert(type(kv_data1["own:views"]) == "string" and kv_data1["own:views"]:find("hello-world", 1, true), "on_sleep did not flush own:views")

-- #8 Signed Cross-Blog Mentions + dedup + delete
local men_r = on_l2call('mention {"slug":"hello-world","from_handle":"alice","from_slug":"reply-post","from_title":"Alice Replies","excerpt":"Great thoughts!"}', { payer = ALICE, value = 2000000 })
assert(men_r:find('"ok":true', 1, true), "mention failed: " .. men_r)
local men_dup = on_l2call('mention {"slug":"hello-world","from_handle":"alice","from_slug":"reply-post","from_title":"Alice Replies","excerpt":"Dup"}', { payer = ALICE, value = 2000000 })
assert(men_dup:find('"duplicate":true', 1, true), "duplicate mention should dedup: " .. men_dup)
local men_http = http_get("/hello-world")
assert(men_http:find("Mentioned across CES (1)", 1, true) and men_http:find("Alice Replies", 1, true) and men_http:find("@alice", 1, true), "mention missing from post HTML")
local mid = men_r:match('"id":"([0-9]+)"')
assert(mid and on_l2call("del_mention hello-world " .. mid, { payer = OWNER }):find('"deleted":true', 1, true), "del_mention failed")

-- #1 Owner-only Export Bundle (includes paid body + redirects!)
assert(on_l2call("export", { payer = ALICE }) == "err:forbidden", "non-owner export must be forbidden")
local exp_r = on_l2call('export {"offset":0,"limit":20}', { payer = OWNER })
assert(exp_r:find('"format":"shimu-blog-backup/1"', 1, true) and exp_r:find("legacy-slug", 1, true) and exp_r:find("ULTRA_SECRET_PAID_BODY_XYZ", 1, true), "export bundle missing metadata/redirects/paid body")

-- Regression tests for v0.2.0 hardening (H1, H2, H3, H4, M1, L1, L2):
-- H1: Scheduled future paid post MUST NOT leak via unlock/comment/mention/keep/comments/mentions
local fut2 = math.floor(env1.now() / 1000000) + 7200
local sch_paid = on_l2call('publish {"slug":"future-paid","title":"Future Paid","publish_at":' .. fut2 .. ',"price_raw":2000000,"body_md":"Teaser.\\n\\n<!-- more -->\\n\\nFUTURE_PAID_SECRET_999"}', { payer = OWNER })
assert(sch_paid:find('"ok":true', 1, true), "scheduled paid publish failed: " .. sch_paid)
local h1_u = on_l2call("unlock future-paid", { payer = ALICE, value = 2000000 })
assert(h1_u:find('"not_found"', 1, true) and not h1_u:find("FUTURE_PAID_SECRET_999", 1, true), "H1 LEAK: unlock returned scheduled paid post: " .. h1_u)
assert(on_l2call("comments future-paid", { payer = ALICE }):find('"not_found"', 1, true), "H1: comments leaked scheduled post")
assert(on_l2call("mentions future-paid", { payer = ALICE }):find('"not_found"', 1, true), "H1: mentions leaked scheduled post")
assert(on_l2call('comment {"slug":"future-paid","body":"hi"}', { payer = ALICE, value = 1000000 }):find('"post_not_found"', 1, true), "H1: comment allowed on scheduled post")
assert(on_l2call('mention {"slug":"future-paid","from_slug":"x","from_title":"x"}', { payer = ALICE, value = 1000000 }):find('"post_not_found"', 1, true), "H1: mention allowed on scheduled post")
assert(on_l2call("keep future-paid", { payer = ALICE, value = 1000000 }):find('"not_found"', 1, true), "H1: keep allowed on scheduled post")

-- H2: Price floor < 1M rejected + durable own:outbox preserves exact payout across restart without haircut/drop
assert(on_l2call('publish {"slug":"cheap-paid","title":"Too Cheap","price_raw":500000,"body_md":"No"}', { payer = OWNER }):find('"price_too_low"', 1, true), "H2: price < 1M should be rejected")
local outbox_env, _, outbox_settle, _, outbox_xfers, outbox_kv = make_ces(OWNER, PROG)
_G.ces = outbox_env
dofile(src_dir .. "/server.lua")
assert(on_l2call('publish {"slug":"ob-paid","title":"Outbox Paid","price_raw":2000000,"body_md":"Preview\\n\\n<!-- more -->\\n\\nOB_SECRET"}', { payer = OWNER }):find('"ok":true', 1, true))
-- Drain wallet down near keep floor (8M) so unlock transfer stays queued in own:outbox even across >6 calls & restart!
local u_ob = on_l2call("unlock ob-paid", { payer = ALICE, value = 2000000 })
assert(u_ob:find('"ok":true', 1, true), "outbox unlock failed: " .. u_ob)
local expected_payout = tonumber(u_ob:match('"author_payout":([0-9]+)'))
assert(expected_payout and expected_payout >= 1500000, "unexpected author_payout: " .. u_ob)
-- Simulate low balance while 8 pings + keepalive run (keepalive MUST NOT cannibalize pending author payout!)
outbox_settle(-(outbox_env.account_read(PROG).balance - 9000000))
for _ = 1, 8 do on_l2call("ping", {}) end
local ka_ob = on_l2call('keepalive {"reset":true,"target_ttl_s":2592000,"min_ttl_s":2592000}', { payer = OWNER })
assert(ka_ob:find('"low_wallet":true', 1, true), "S4-3: keepalive must respect outbox reserve and stop with low_wallet: " .. ka_ob)
assert(outbox_env.account_read(PROG).balance >= 8000000, "S4-3: keepalive spent below 8M keep floor + outbox reserve!")
assert(#outbox_xfers == 0, "transfer should wait while wallet below floor+amount")
assert(type(outbox_kv["own:outbox"]) == "string" and outbox_kv["own:outbox"]:find(tostring(expected_payout), 1, true), "H2: own:outbox did not persist exact payout!")
-- Simulate full worker restart (re-dofile server.lua with same KV + now settled funds) -> exact payout drains!
dofile(src_dir .. "/server.lua")
outbox_settle(20000000)
on_l2call("ping", {})
assert(#outbox_xfers == 1 and outbox_xfers[1].amount == expected_payout, "H2: persisted outbox transfer did not pay exact amount after restart! got=" .. tostring(outbox_xfers[1] and outbox_xfers[1].amount))
assert(outbox_kv["own:outbox"] == nil, "H2: own:outbox should erase once drained")

-- Restore env1 for remaining server.lua tests
_G.ces = env1
dofile(src_dir .. "/server.lua")

-- H3: Renaming a paid story preserves Alice's receipt, paid_count, and total_earned!
local ren_paid = on_l2call('publish {"slug":"secret-essay-v2","title":"Secret Essay V2","renamed_from":"secret-essay","price_raw":50000000,"body_md":"Free teaser.\\n\\n<!-- more -->\\n\\nULTRA_SECRET_V2_BODY"}', { payer = OWNER })
assert(ren_paid:find('"ok":true', 1, true), "H3 paid rename failed: " .. ren_paid)
local alice_after_ren = on_l2call("get secret-essay-v2", { payer = ALICE })
assert(alice_after_ren:find('"locked":false', 1, true) and alice_after_ren:find("ULTRA_SECRET_V2_BODY", 1, true), "H3: Alice lost paid access after rename: " .. alice_after_ren)
assert(alice_after_ren:find('"paid_count":1', 1, true) and alice_after_ren:find('"total_earned":50000000', 1, true), "H3: paid_count/total_earned reset on rename: " .. alice_after_ren)

-- H4: keep_post splits patronage across own:post:<slug> AND own:body:<slug>
local pbal_before = kv_bal1["own:post:secret-essay-v2"] or 0
local bbal_before = kv_bal1["own:body:secret-essay-v2"] or 0
local kp_paid = on_l2call("keep secret-essay-v2", { payer = BOB, value = 10000000 })
assert(kp_paid:find('"ok":true', 1, true), "H4 keep paid failed: " .. kp_paid)
settle1(10000000)
on_l2call("ping", {})
assert((kv_bal1["own:post:secret-essay-v2"] or 0) > pbal_before, "H4: keep_post did not fund own:post:<slug>")
assert((kv_bal1["own:body:secret-essay-v2"] or 0) > bbal_before, "H4: keep_post did not fund own:body:<slug>")

-- M1: export_bundle stays strictly under 48 KiB per page + restore honors explicit published_s
local big_body = string.rep("Paragraph of text for export pagination testing.\n\n", 500)
for bi = 1, 3 do
  local r = on_l2call('publish {"slug":"big-post-' .. bi .. '","title":"Big ' .. bi .. '","published_s":1700000' .. bi .. '00,"body_md":"' .. big_body:gsub("\n", "\\n") .. '"}', { payer = OWNER })
  assert(r:find('"ok":true', 1, true), "M1 big publish failed: " .. tostring(r))
end
local restored_get = on_l2call("get big-post-1", { payer = OWNER })
assert(restored_get:find('"published_s":1700000100', 1, true), "M1: explicit published_s not preserved on restore: " .. restored_get)
local exp_big = on_l2call('export {"offset":0,"limit":20}', { payer = OWNER })
assert(#exp_big < 52000, "M1: export_bundle exceeded safe broker cap! size=" .. #exp_big)

-- L1: HEAD /hello-world must NOT increment views
local g_before = on_l2call("get hello-world", { payer = OWNER })
local v_before = tonumber(g_before:match('"views":([0-9]+)')) or 0
local head_r = http_req1("HEAD", "/hello-world")
assert(head_r:find("200 OK", 1, true), "HEAD /hello-world failed")
local g_after = on_l2call("get hello-world", { payer = OWNER })
local v_after = tonumber(g_after:match('"views":([0-9]+)')) or 0
assert(v_after == v_before, "L1: HEAD incremented views from " .. v_before .. " to " .. v_after)

-- L2: Publishing a fresh post at a previously redirected slug clears stale redirect
assert(on_l2call('publish {"slug":"legacy-slug","title":"Reclaimed Slug","body_md":"Fresh post at old slug."}', { payer = OWNER }):find('"ok":true', 1, true))
local rmap_after = on_l2call("redirects", {})
assert(not rmap_after:find('"legacy-slug":', 1, true), "L2: stale redirect for legacy-slug was not cleared: " .. rmap_after)

print("server.lua v1.0.0 tests (pay-per-read, OG, favicon, footnotes, TOC, export/redirects/wikilinks/feeds/mentions, /raw, zero-JS CSP) PASSED!")

-- Test 2: blogdir.lua v2 (stories sync, burn, 3 metrics: temp / burn_per_day / burned_total, 24h half-life cooling!)
local env2, _, settle2, advance2 = make_ces(OWNER, PROG)
_G.ces = env2
dofile(src_dir .. "/blogdir.lua")
assert(on_l2call("ping", {}):find("ok blogdir/v2", 1, true), "blogdir v2 ping failed")
local reg1 = on_l2call('register {"handle":"alice","author":"Alice","title":"Alice Notes","accent":"amber","posts":1,"latest_slug":"hello-world","latest_title":"Hello World","story_items":[{"slug":"hello-world","title":"Hello World","summary":"Intro","tags":["ces"],"published_s":1798000000,"reading_min":2,"price_raw":0}]}', { payer = OWNER, value = 500000 })
assert(reg1:find('"ok":true', 1, true) and reg1:find('"synced_stories":1', 1, true), "blogdir register failed: " .. reg1)
settle2(500000)

-- Burn 100M on hello-world -> temp = 100M, burned_total = 100M, burn_per_day = 100M (age <= 1d)
local owner_hex = string.rep("aa", 32)
local burn1 = on_l2call('burn {"owner":"' .. owner_hex .. '","slug":"hello-world"}', { payer = ALICE, value = 100000000 })
assert(burn1:find('"ok":true', 1, true) and burn1:find('"temp":100000000', 1, true) and burn1:find('"burned_total":100000000', 1, true) and burn1:find('"burn_per_day":100000000', 1, true), "burn1 failed: " .. burn1)
settle2(100000000)

-- Advance clock by 24 hours (1 half-life) -> temp cools to 50M, burned_total stays 100M, burn_per_day = 100M (age=1d)!
advance2(86400)
local st24 = on_l2call("story " .. owner_hex .. " hello-world", {})
assert(st24:find('"temp":50000000', 1, true) and st24:find('"burned_total":100000000', 1, true) and st24:find('"burn_per_day":100000000', 1, true), "24h cooling mismatch: " .. st24)

-- Advance another 24 hours (total age = 2d, 2 half-lives) -> temp = 25M, burned_total = 100M, burn_per_day = 50M!
advance2(86400)
local st48 = on_l2call("story " .. owner_hex .. " hello-world", {})
assert(st48:find('"temp":25000000', 1, true) and st48:find('"burned_total":100000000', 1, true) and st48:find('"burn_per_day":50000000', 1, true), "48h cooling mismatch: " .. st48)

-- Re-registering story preserves thermal history!
local reg2 = on_l2call('register {"handle":"alice","author":"Alice","title":"Alice Notes","accent":"amber","posts":1,"story_items":[{"slug":"hello-world","title":"Hello World Edited","published_s":1798000000,"price_raw":50000000}]}', { payer = OWNER, value = 500000 })
assert(reg2:find('"ok":true', 1, true), "re-register failed")
local lst = on_l2call("list", {})
assert(lst:find('"title":"Hello World Edited"', 1, true) and lst:find('"burned_total":100000000', 1, true) and lst:find('"temp":25000000', 1, true) and lst:find('"price_raw":50000000', 1, true), "re-register wiped heat: " .. lst)

-- H7 & M5 regression tests on blogdir.lua:
-- M5: Non-owner burn of unregistered slug MUST be rejected (no spoofed story creation!)
local spoof_burn = on_l2call('burn {"owner":"' .. owner_hex .. '","slug":"fake-spoofed-slug","title":"Fake Title"}', { payer = ALICE, value = 5000000 })
assert(spoof_burn:find('"story_not_registered"', 1, true), "M5: non-owner burn should not fabricate unregistered story: " .. spoof_burn)

-- H7: list payload stays strictly under 56 KiB even with many registered blogs/stories!
settle2(500000000)
for bi = 1, 90 do
  local b_bin = string.char(bi) .. string.rep("\x33", 31)
  local r = on_l2call('register {"handle":"user' .. bi .. '","author":"Author Number ' .. bi .. '","title":"A Long Blog Title Number ' .. bi .. '","subtitle":"Subtitle for testing blogdir payload packing cap ' .. bi .. '","accent":"amber","posts":2,"story_items":[{"slug":"story-' .. bi .. '-a","title":"Story A for User ' .. bi .. '","summary":"Summary text for story A testing strict size packing cap.","tags":["ces","blog","test"],"published_s":1798000' .. string.format("%03d", bi) .. ',"reading_min":3},{"slug":"story-' .. bi .. '-b","title":"Story B for User ' .. bi .. '","summary":"Summary text for story B testing strict size packing cap.","tags":["ces","notes"],"published_s":1798001' .. string.format("%03d", bi) .. ',"reading_min":4}]}', { payer = b_bin, value = 1000000 })
  assert(r:find('"ok":true', 1, true), "H7 bulk register failed at " .. bi .. ": " .. r)
end
local big_lst = on_l2call("list", {})
assert(#big_lst < 56000, "H7: blogdir list exceeded 56 KiB cap! size=" .. #big_lst)
assert(big_lst:find('"total_blogs":', 1, true) and big_lst:find('"total_stories":', 1, true), "H7: blogdir list missing total counts")
print("blogdir.lua v2 thermodynamics + H7/M5 tests PASSED!")
