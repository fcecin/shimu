/*
 * Shimu Blog v2.0 - Federated Studio & Reader
 * Zero innerHTML (100% pure DOM + SVG DOM). Talks exclusively through window.shimu SDK.
 */
(function () {
  "use strict";

  var $ = function (id) { return document.getElementById(id); };
  var SVG_NS = "http://www.w3.org/2000/svg";
  var MAX_STATE_SAFE_BYTES = 470 * 1024;
  var MAX_UPLOAD_RAW_BYTES = 880 * 1024;

  /* ---- Application State ---- */
  var S = {
    place: "home",          /* "home" | "stories" | "read" | "write" */
    homeTab: "server",      /* "server" | "following" */
    homeSort: "hot",        /* "hot" | "new" | "cold" | "rate" | "total" */
    homeTopic: "",
    storiesTab: "published",/* "published" | "drafts" | "media" */
    writeTab: "write",      /* "write" | "preview" */
    busy: false,
    busyCount: 0,

    identity: { pubkey: "", handle: "", verified_handle: "", server_handles: {}, home_ep: "", home_gateway: "" },
    servers: [],
    activeEp: "",
    activeGateway: "",

    own: {
      initialized: false, resolved: false, needs_fuel: false, error: "",
      ep: "", gateway: "", remote: "", live_url: "", program_pubkey: "",
      bundled_version: "1.0.0", needs_upgrade: false,
      earnings: { unlock_count: 0, unlock_earned: 0, tip_count: 0, tip_earned: 0, total_earned: 0, earn_temp: 0 },
      meta: { title: "My Notes", subtitle: "", author: "", author_handle: "", theme_accent: "amber", version: "" },
      posts: [], min_ttl_s: -1, total_comments: 0
    },

    pages: {
      home: 1,
      storiesPub: 1,
      storiesDrafts: 1,
      storiesMedia: 1,
      readPosts: 1,
      readComments: 1
    },

    /* Read Place */
    readBlog: null,
    readTag: "",
    readArticle: null,
    readNotFoundSlug: "",
    articleTray: "",        /* "" | "keep" | "burn" | "tip" */
    articleThermal: null,
    publishEndowRaw: null,
    publishPriceRaw: 0,

    /* Write Place */
    editor: {
      sessionSeq: 1,
      rev: 0,
      draftId: "",
      activeSlug: "",
      originalSlug: "",
      editingExisting: false,
      slugCustom: false,
      priceRaw: 0,
      coverUrl: "",
      pinned: false,
      unlisted: false,
      isPage: false,
      publishAt: 0,
      dirty: false,
      saveState: "idle", /* "idle" | "saving" | "saved" | "error" */
      comments: [],
      blocks: [{ type: "text", text: "" }],
      activeBlockIdx: 0,
      activeSelStart: 0,
      activeSelEnd: 0,
      selectedImgIdx: -1,
      undoStack: [],
      redoStack: [],
      lastOpWasBlock: false,
      dragImgIdx: -1,
      dropTargetSlot: -1
    },

    /* Server directory, federated reading feed & instant-read caches */
    dirBlogs: [],
    dirStories: [],
    dirNowS: 0,
    dirLoadedEp: "",
    dirError: "",
    burnOpenKey: "",
    followingPosts: [],
    followingLoaded: false,
    cache: {
      blogs: Object.create(null),    /* key -> { blog, ts } */
      articles: Object.create(null)  /* key -> { art, ts } */
    },
    scrollMap: Object.create(null),
    currentRouteKey: "",

    /* Persisted local state via broker app_state */
    localStateLoaded: false,
    local: {
      drafts: [],
      following: [],
      bookmarks: [],
      media: [],
      prefs: { theme: "light", listed: true, auto_pay_max: 0 }
    },

    inFlight: {
      comment: false,
      keep: Object.create(null),
      keepPost: Object.create(null),
      burn: Object.create(null),
      unlock: false,
      tip: false,
      publish: false
    },

    previewMap: Object.create(null),
    cmdItems: [],
    cmdSel: 0,
    confirmDeleteSlug: "",
    confirmDeleteDraftId: "",
    confirmDeleteCommentId: "",
    confirmDeleteMediaKey: "",
    lightboxItem: null
  };

  var saveTimer = null;
  var fuelPollTimer = null;
  var fuelPollCount = 0;
  var navSeq = 0;
  var feedSeq = 0;
  var editorSessionSeq = 1;

  /* ---- Formatting & Utility Helpers ---- */
  function slugify(s) {
    var raw = String(s || "");
    if (typeof raw.normalize === "function") {
      raw = raw.normalize("NFD").replace(/[\u0300-\u036f]/g, "");
    }
    return raw.toLowerCase().trim()
      .replace(/[^a-z0-9]+/g, "-").replace(/^-+|-+$/g, "").slice(0, 64);
  }

  function clearEl(el) {
    if (!el) return;
    while (el.firstChild) el.removeChild(el.firstChild);
  }

  function el(tag, cls, text) {
    var n = document.createElement(tag);
    if (cls) n.className = cls;
    if (text !== undefined && text !== null) n.textContent = String(text);
    return n;
  }

  function hostOf(url) {
    try { return new URL(String(url || "")).host.toLowerCase(); } catch (_e) { return ""; }
  }

  function originOf(url) {
    try { return new URL(String(url || "")).origin.toLowerCase(); } catch (_e) { return ""; }
  }

  function trustedGatewayOrigins() {
    var out = [];
    var add = function (u) {
      var o = originOf(u);
      if (o && out.indexOf(o) < 0) out.push(o);
    };
    add(S.identity.home_gateway);
    add(S.activeGateway);
    add(S.own.gateway);
    add(S.own.live_url);
    for (var i = 0; i < S.servers.length; i++) add(S.servers[i].web_gateway);
    return out;
  }

  function findServerByHost(host) {
    var lh = String(host || "").toLowerCase().trim();
    if (!lh) return null;
    for (var i = 0; i < S.servers.length; i++) {
      var s = S.servers[i];
      if (hostOf(s.web_gateway) === lh || String(s.endpoint || "").toLowerCase() === lh) return s;
    }
    return null;
  }

  function fmtDate(sec) {
    var n = Number(sec) || 0;
    if (n <= 0) return "";
    try {
      var d = new Date(n * 1000);
      var months = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
      return months[d.getUTCMonth()] + " " + d.getUTCDate() + ", " + d.getUTCFullYear();
    } catch (_e) { return ""; }
  }

  function fmtUntilDate(ttlSec) {
    var n = Number(ttlSec);
    if (isNaN(n) || n <= 0) return "";
    try {
      var d = new Date(Date.now() + n * 1000);
      var months = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
      return months[d.getMonth()] + " " + d.getDate();
    } catch (_e) { return ""; }
  }

  function fmtRelMs(ms) {
    var d = Math.max(0, Math.floor((Date.now() - (Number(ms) || 0)) / 1000));
    if (d < 45) return "just now";
    if (d < 3600) return Math.floor(d / 60) + "m ago";
    if (d < 86400) return Math.floor(d / 3600) + "h ago";
    return Math.floor(d / 86400) + "d ago";
  }

  function fmtTtl(sec) {
    if (sec === undefined || sec === null) return "";
    var n = Number(sec);
    if (isNaN(n)) return "";
    if (n < 0) return "unbounded";
    if (n === 0) return "expiring";
    if (n >= 86400) return Math.floor(n / 86400) + "d " + Math.floor((n % 86400) / 3600) + "h";
    if (n >= 3600) return Math.floor(n / 3600) + "h " + Math.floor((n % 3600) / 60) + "m";
    if (n >= 60) return Math.floor(n / 60) + "m";
    return Math.floor(n) + "s";
  }

  function fmtHorizon(ttlSec) {
    if (ttlSec === undefined || ttlSec === null) return "";
    var n = Number(ttlSec);
    if (isNaN(n)) return "";
    if (n < 0) return "Permanent";
    if (n === 0) return "Expiring";
    if (n < 2 * 86400) return "Expires in " + fmtTtl(n);
    var days = n / 86400;
    var months = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
    var nowYr = new Date().getUTCFullYear();
    if (days >= 365 * 50000) return "Alive for millennia";
    try {
      var d = new Date(Date.now() + n * 1000);
      var yr = d.getUTCFullYear();
      if (isNaN(yr)) return "Alive until " + Math.round(nowYr + days / 365.25);
      if (days < 120) return "Alive until " + months[d.getUTCMonth()] + " " + d.getUTCDate() + ", " + yr;
      if (days < 365) return "Alive until " + months[d.getUTCMonth()] + " " + yr;
      return "Alive until " + yr;
    } catch (_e) {
      return "Alive until " + Math.round(nowYr + days / 365.25);
    }
  }

  function fmtHorizonTarget(totalSec) {
    var n = Number(totalSec) || 0;
    if (n <= 0) return "No change";
    var days = n / 86400;
    if (days < 2) return "Until +" + fmtTtl(n);
    var months = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
    var nowYr = new Date().getUTCFullYear();
    if (days >= 365 * 50000) return "Millennia";
    try {
      var d = new Date(Date.now() + n * 1000);
      var yr = d.getUTCFullYear();
      if (isNaN(yr)) return "Until " + Math.round(nowYr + days / 365.25);
      if (days < 120) return "Until " + months[d.getUTCMonth()] + " " + d.getUTCDate();
      if (days < 365) return "Until " + months[d.getUTCMonth()] + " " + yr;
      return "Until " + yr;
    } catch (_e) {
      return "Until " + Math.round(nowYr + days / 365.25);
    }
  }

  function fmtRawCompact(raw) {
    var n = Math.max(0, Math.round(Number(raw) || 0));
    if (n === 0) return "0 raw";
    if (n >= 1000000000) return (n / 1000000000).toFixed(n % 1000000000 === 0 ? 0 : 1) + "B raw";
    if (n >= 1000000) return (n / 1000000).toFixed(n % 1000000 === 0 ? 0 : 1) + "M raw";
    if (n >= 1000) return Math.round(n / 1000) + "K raw";
    return n + " raw";
  }

  function roundRawStep(raw) {
    var n = Math.max(1000000, Math.ceil(Number(raw) || 0));
    if (n >= 10000000) return Math.ceil(n / 1000000) * 1000000;
    return Math.ceil(n / 500000) * 500000;
  }

  function estimateStoredBytes(post) {
    if (!post) return 512;
    var bodyLen = String(post.body_md || "").length;
    var titleLen = String(post.title || "").length;
    return Math.max(220, bodyLen + titleLen + 220);
  }

  function computeConcaveEndow(storedBytes) {
    var s = Math.max(220, Number(storedBytes) || 512);
    var raw = 45000000 * Math.sqrt(s / 1000);
    var clamped = Math.max(24000000, Math.min(90000000, raw));
    return Math.round(clamped / 1000000) * 1000000;
  }

  function fmtBytes(n) {
    n = Number(n) || 0;
    if (n >= 1048576) return (n / 1048576).toFixed(1) + " MB";
    if (n >= 1024) return Math.round(n / 1024) + " KB";
    return n + " B";
  }

  function getAutoPayMax() {
    if (S.local && S.local.prefs && typeof S.local.prefs.auto_pay_max === "number") {
      return Math.max(0, Math.floor(S.local.prefs.auto_pay_max));
    }
    return 0; /* default: ask before unlocking paid stories */
  }

  function thermalTier(tempRaw) {
    var t = Number(tempRaw) || 0;
    if (t >= 250000000) return "blazing";
    if (t >= 30000000) return "hot";
    if (t > 0) return "warm";
    return "cold";
  }

  function buildThermalLine(tempRaw, burnPerDay, burnedTotal) {
    var temp = Math.max(0, Number(tempRaw) || 0);
    var rate = Math.max(0, Number(burnPerDay) || 0);
    var tot = Math.max(0, Number(burnedTotal) || 0);
    var tier = thermalTier(temp);
    var wrap = el("span", "thermal-line");
    wrap.appendChild(el("span", "thermal-pip thermal-pip-" + tier));
    if (temp > 0) {
      var tCls = (tier === "hot" || tier === "blazing") ? "thermal-temp-hot" : "thermal-temp-warm";
      wrap.appendChild(el("span", tCls, fmtRawCompact(temp) + " hot"));
    } else {
      wrap.appendChild(el("span", "thermal-temp-cold", "Cold"));
    }
    if (tot > 0 || rate > 0) {
      wrap.appendChild(el("span", "", " · " + fmtRawCompact(rate) + "/d"));
      wrap.appendChild(el("span", "", " · " + fmtRawCompact(tot) + " burned"));
    }
    wrap.title = "Temp: " + (temp > 0 ? fmtRawCompact(temp) : "Cold (0)") +
      " · Rate: " + fmtRawCompact(rate) + "/day · Total burned: " + fmtRawCompact(tot);
    return wrap;
  }

  function makeTtlPill(ttlSec, refDays, verbose) {
    var wrap = el("span", "ttl-pill");
    if (ttlSec === undefined || ttlSec === null) return wrap;
    var n = Number(ttlSec);
    if (isNaN(n) || n < 0) return wrap;
    var refS = (refDays || 30) * 86400;
    var pct = n === 0 ? 0 : Math.min(100, Math.round((n / refS) * 100));
    if (n >= 86400 && pct < 22) pct = 22;
    else if (n > 0 && pct < 8) pct = 8;
    var tier = (n === 0 || n < 18 * 3600) ? " low" : (n < 5 * 86400 ? " mid" : "");
    var bar = el("span", "ttl-bar");
    var fill = el("span", "ttl-fill" + tier);
    fill.style.width = pct + "%";
    bar.appendChild(fill);
    wrap.appendChild(bar);
    var until = fmtUntilDate(n);
    var txt = n === 0
      ? "Expiring"
      : (verbose ? fmtHorizon(n) : (fmtTtl(n) + " left"));
    wrap.title = until ? ("CES storage lease (" + fmtTtl(n) + " remaining)") : "CES storage lease";
    wrap.appendChild(el("span", "", txt));
    return wrap;
  }

  function shortDisplayUrl(url) {
    var s = String(url || "").trim();
    if (!s) return "";
    s = s.replace(/^https?:\/\//i, "");
    s = s.replace(/\/service\/%2Fh%2F([0-9a-f]{8})[0-9a-f]{56}%2F/i, "/h/$1…/");
    s = s.replace(/\/h\/([0-9a-f]{8})[0-9a-f]{56}\//i, "/h/$1…/");
    return s;
  }

  /* STRICT per-server verified handle lookup: prefers newest non-auto vanity handle. */
  function verifiedHandleForEp(ep) {
    var sh = S.identity.server_handles || {};
    var arr = ep && Array.isArray(sh[ep]) ? sh[ep] : [];
    var bestVanity = "", lastAny = "";
    for (var i = 0; i < arr.length; i++) {
      var h = String(arr[i] || "").replace(/^@+/, "");
      if (!h) continue;
      lastAny = h;
      if (!isAutoHandle(h)) bestVanity = h;
    }
    return bestVanity || lastAny;
  }

  function ownServerEp() {
    return S.own.ep || S.identity.home_ep || S.activeEp || "";
  }

  function ownServerGateway() {
    return S.own.gateway || S.identity.home_gateway || "";
  }

  function ownServerHost() {
    return hostOf(ownServerGateway()) || ownServerEp() || "ces";
  }

  function myDisplayHandle() {
    var h = verifiedHandleForEp(ownServerEp());
    return h ? ("@" + h) : (S.identity.pubkey ? S.identity.pubkey.slice(0, 10) : "you");
  }

  function isAutoHandle(h) {
    return /^shimu[a-z]+\d{4,}$/i.test(String(h || ""));
  }

  /* Returns LIVE canonical URL ONLY if the blog is actually deployed on CES; returns "" otherwise! */
  function myLiveBlogUrl() {
    if (!S.own.initialized) return "";
    if (S.own.live_url && /^https:\/\//i.test(S.own.live_url)) return S.own.live_url;
    var gw = ownServerGateway();
    var vh = verifiedHandleForEp(ownServerEp());
    if (gw && vh) return gw.replace(/\/+$/, "") + "/@" + encodeURIComponent(vh) + "/blog/";
    if (gw && S.identity.pubkey) return gw.replace(/\/+$/, "") + "/service/%2Fh%2F" + S.identity.pubkey + "%2Fblog/";
    return "";
  }

  /* Projected URL (used ONLY inside publish preview / settings explanation when not yet deployed) */
  function myProjectedBlogUrl() {
    var live = myLiveBlogUrl();
    if (live) return live;
    var gw = ownServerGateway();
    var vh = verifiedHandleForEp(ownServerEp());
    if (gw && vh) return gw.replace(/\/+$/, "") + "/@" + encodeURIComponent(vh) + "/blog/";
    if (gw && S.identity.pubkey) return gw.replace(/\/+$/, "") + "/service/%2Fh%2F" + S.identity.pubkey + "%2Fblog/";
    return "";
  }

  function isAutoHexAuthor(author, owner) {
    var a = String(author || "").trim().toLowerCase();
    if (!a) return true;
    var o = String(owner || "").trim().toLowerCase();
    if (o.length >= 12 && a.length >= 8 && a.length <= 16 && /^[0-9a-f]+$/.test(a) && o.indexOf(a) === 0) {
      return true;
    }
    return false;
  }

  function displayAuthorName(author, handle, owner, fallback) {
    var a = String(author || "").trim();
    var h = String(handle || "").trim().replace(/^@+/, "");
    if (h && isAutoHexAuthor(a, owner)) return "@" + h;
    if (a) return a;
    if (h) return "@" + h;
    var o = String(owner || "").trim();
    if (o) return o.slice(0, 12);
    return fallback || "Author";
  }

  function joinUrl(base, sub) {
    if (!base) return "";
    var b = base.replace(/\/+$/, "");
    var s = String(sub || "").replace(/^\/+/, "");
    return s ? (b + "/" + s) : (b + "/");
  }

  /* Deterministic 5x5 symmetric geometric SVG identicon (pure SVG DOM) */
  function renderIdenticon(container, seedStr) {
    if (!container) return;
    clearEl(container);
    var seed = String(seedStr || "shimu");
    var h = 2166136261;
    for (var i = 0; i < seed.length; i++) {
      h ^= seed.charCodeAt(i);
      h = Math.imul(h, 16777619) >>> 0;
    }
    var hue = h % 360;
    var bg = "hsl(" + hue + ", 42%, 92%)";
    var fg = "hsl(" + hue + ", 58%, 38%)";
    var svg = document.createElementNS(SVG_NS, "svg");
    svg.setAttribute("viewBox", "0 0 5 5");
    svg.setAttribute("aria-hidden", "true");
    var rectBg = document.createElementNS(SVG_NS, "rect");
    rectBg.setAttribute("width", "5");
    rectBg.setAttribute("height", "5");
    rectBg.setAttribute("fill", bg);
    svg.appendChild(rectBg);
    var bits = h;
    for (var y = 0; y < 5; y++) {
      for (var x = 0; x < 3; x++) {
        bits = (Math.imul(bits ^ (y * 17 + x * 31 + 7), 1664525) + 1013904223) >>> 0;
        if ((bits >>> 28) & 1) {
          var r1 = document.createElementNS(SVG_NS, "rect");
          r1.setAttribute("x", String(x));
          r1.setAttribute("y", String(y));
          r1.setAttribute("width", "1");
          r1.setAttribute("height", "1");
          r1.setAttribute("fill", fg);
          svg.appendChild(r1);
          if (x < 2) {
            var r2 = document.createElementNS(SVG_NS, "rect");
            r2.setAttribute("x", String(4 - x));
            r2.setAttribute("y", String(y));
            r2.setAttribute("width", "1");
            r2.setAttribute("height", "1");
            r2.setAttribute("fill", fg);
            svg.appendChild(r2);
          }
        }
      }
    }
    container.appendChild(svg);
  }

  function makeAvatar(cls, seed) {
    var sp = el("span", "avatar " + cls);
    renderIdenticon(sp, seed);
    return sp;
  }

  /* ---- Toast, Busy, Copy, Scroll-Safe Auto-Grow ---- */
  function cleanErrMsg(err) {
    var s = String((err && err.message) ? err.message : (err || "Unknown error")).trim();
    s = s.replace(/^(?:(?:burn|unlock|tip|keep|publish|delete|comment|upkeep|settings save|claim|announce)\s+failed:\s*)+/i, "");
    s = s.replace(/^(?:app-broker|shimu-ces-app)\s+[a-z0-9_]+(?:\s+failed)?:\s*/i, "");
    s = s.replace(/^ces:\s*/i, "");
    s = s.replace(/\(have\s+(\d+),\s*need\s+(\d+)\)/i, function (_m, h, n) {
      return "(have " + fmtRawCompact(Number(h)) + ", need " + fmtRawCompact(Number(n)) + ")";
    });
    if (s.length > 0) s = s.charAt(0).toUpperCase() + s.slice(1);
    return s;
  }

  function toast(msg, level) {
    var box = $("toasts");
    var node = el("div", "toast toast-" + (level || "info"), msg);
    box.appendChild(node);
    var ms = (level === "error") ? 5600 : 3600;
    setTimeout(function () { if (node.parentNode) node.parentNode.removeChild(node); }, ms);
  }

  function setBusy(on, msg, spinPublish) {
    if (on) S.busyCount++;
    else S.busyCount = Math.max(0, S.busyCount - 1);
    S.busy = S.busyCount > 0;
    $("top-prog").classList.toggle("active", S.busy);
    $("btn-publish").disabled = S.inFlight.publish;
    $("pub-spin").classList.toggle("hidden", !(S.inFlight.publish && spinPublish !== false));
    if (S.busy && msg) {
      $("busy-text").textContent = msg;
      $("busy-pill").classList.remove("hidden");
    } else if (!S.busy) {
      $("busy-pill").classList.add("hidden");
    }
  }

  function copyText(text, label, quietValue) {
    var s = String(text || "");
    if (!s) return;
    var okMsg = (quietValue || s.indexOf("\n") >= 0 || s.length > 96)
      ? (label || "Copied")
      : ((label || "Copied") + ": " + s);
    var useAsyncClip = (window.origin !== "null" && shimu.mode !== "brokered" &&
                        navigator.clipboard && typeof navigator.clipboard.writeText === "function");
    if (useAsyncClip) {
      navigator.clipboard.writeText(s).then(function () {
        toast(okMsg, "ok");
      }, function () {
        fallbackCopy(s, okMsg);
      });
    } else {
      fallbackCopy(s, okMsg);
    }
  }

  function fallbackCopy(s, okMsg) {
    var ta = document.createElement("textarea");
    ta.value = s;
    ta.style.position = "fixed";
    ta.style.opacity = "0";
    document.body.appendChild(ta);
    ta.select();
    var ok = false;
    try { ok = !!document.execCommand("copy"); } catch (_e) { ok = false; }
    document.body.removeChild(ta);
    if (ok) toast(okMsg || "Copied", "ok");
    else toast("Clipboard copy blocked by browser.", "warn");
  }

  function autoGrow(ta) {
    if (!ta) return;
    var vp = $("viewport");
    var prevScroll = vp ? vp.scrollTop : 0;
    ta.style.height = "auto";
    ta.style.height = ta.scrollHeight + "px";
    if (vp) vp.scrollTop = prevScroll;
  }

  /* ---- Persistent Local State (Fail-Closed + Truthful Save Acknowledgements) ---- */
  function checkStateSize() {
    try {
      var bytes = JSON.stringify(S.local).length;
      if (bytes > MAX_STATE_SAFE_BYTES) {
        return "Local drafts/state (" + fmtBytes(bytes) + ") exceeds 470 KB limit. Delete older drafts to save.";
      }
      return "";
    } catch (_e) { return "Failed to serialize local state."; }
  }

  function doStateSave(fromDraftRev) {
    if (!S.localStateLoaded) return Promise.resolve(false);
    var sizeErr = checkStateSize();
    if (sizeErr) {
      if (S.place === "write") {
        S.editor.saveState = "error";
        updateEditorCounts();
      }
      toast(sizeErr, "error");
      return Promise.resolve(false);
    }
    return shimu.call("state.save", { data: S.local }).then(function () {
      if (fromDraftRev !== undefined && S.editor.rev === fromDraftRev) {
        S.editor.saveState = "saved";
        updateEditorCounts();
      }
      return true;
    }, function (err) {
      if (fromDraftRev !== undefined && S.editor.rev === fromDraftRev) {
        S.editor.saveState = "error";
        updateEditorCounts();
      }
      toast("Local save failed: " + (err && err.message ? err.message : "unknown"), "error");
      return false;
    });
  }

  function scheduleStateSave(fromDraftRev) {
    if (!S.localStateLoaded) return;
    if (saveTimer) clearTimeout(saveTimer);
    saveTimer = setTimeout(function () {
      saveTimer = null;
      doStateSave(fromDraftRev);
    }, 650);
  }

  function saveStateNow(fromDraftRev) {
    if (saveTimer) { clearTimeout(saveTimer); saveTimer = null; }
    return doStateSave(fromDraftRev);
  }

  function isFollowing(ownerOrTarget) {
    if (!ownerOrTarget) return false;
    var list = S.local.following || [];
    for (var i = 0; i < list.length; i++) {
      if ((list[i].owner && list[i].owner === ownerOrTarget) || list[i].target === ownerOrTarget) return true;
    }
    return false;
  }

  function toggleFollow(blogObj) {
    if (!blogObj) return;
    var key = blogObj.web_url || blogObj.target || blogObj.owner || "";
    if (!key) return;
    var list = S.local.following || [];
    var idx = -1;
    for (var i = 0; i < list.length; i++) {
      if ((blogObj.owner && list[i].owner && list[i].owner === blogObj.owner) || list[i].target === key) { idx = i; break; }
    }
    var dispTitle = (blogObj.meta && blogObj.meta.title) || blogObj.title || blogObj.handle || "blog";
    if (idx >= 0) {
      list.splice(idx, 1);
      toast("Unfollowed " + dispTitle, "info");
    } else {
      list.unshift({
        target: key,
        endpoint: blogObj.endpoint || S.activeEp,
        gateway: blogObj.gateway || S.activeGateway,
        host: blogObj.host || hostOf(blogObj.gateway || blogObj.web_url || ""),
        handle: blogObj.handle || "",
        owner: blogObj.owner || "",
        title: dispTitle,
        accent: (blogObj.meta && blogObj.meta.theme_accent) || blogObj.accent || "amber"
      });
      toast("Following " + dispTitle, "ok");
    }
    S.local.following = list;
    S.followingLoaded = false;
    saveStateNow();
    renderAllVisible();
  }

  /* ---- Pagination, Bookmarks, O(1) Economic Gauges & Markdown Import/Export ---- */
  var HOME_PAGE_SIZE = 15;
  var STORIES_PAGE_SIZE = 15;
  var MEDIA_PAGE_SIZE = 18;
  var READ_POSTS_PAGE_SIZE = 15;
  var COMMENTS_PAGE_SIZE = 20;

  function renderPager(container, totalItems, pageSize, curPage, onPage, prevLabel, nextLabel) {
    if (!container) return { page: 1, start: 0, end: totalItems };
    clearEl(container);
    var totalPages = Math.max(1, Math.ceil(totalItems / pageSize));
    var page = Math.max(1, Math.min(totalPages, Number(curPage) || 1));
    if (totalPages > 1) {
      var nav = el("nav", "pager");
      nav.setAttribute("aria-label", "Pagination");
      var prev = el("button", "pager-btn", prevLabel || "← Newer");
      prev.type = "button";
      prev.disabled = (page <= 1);
      prev.addEventListener("click", function () {
        onPage(page - 1);
        var vp = $("viewport");
        if (vp) vp.scrollTop = 0;
      });
      var info = el("span", "pager-info", "Page " + page + " of " + totalPages + " (" + totalItems + ")");
      var next = el("button", "pager-btn", nextLabel || "Older →");
      next.type = "button";
      next.disabled = (page >= totalPages);
      next.addEventListener("click", function () {
        onPage(page + 1);
        var vp = $("viewport");
        if (vp) vp.scrollTop = 0;
      });
      nav.appendChild(prev);
      nav.appendChild(info);
      nav.appendChild(next);
      container.appendChild(nav);
    }
    var start = (page - 1) * pageSize;
    return { page: page, start: start, end: Math.min(totalItems, start + pageSize) };
  }

  function renderEconStrip(container, showWhenEmpty) {
    if (!container) return;
    clearEl(container);
    var e = (S.own && S.own.earnings) || {};
    var tot = Number(e.total_earned) || 0;
    var uCnt = Number(e.unlock_count) || 0;
    var uSum = Number(e.unlock_earned) || 0;
    var tCnt = Number(e.tip_count) || 0;
    var tSum = Number(e.tip_earned) || 0;
    var heat = Number(e.earn_temp) || 0;
    var hasPaidPost = (S.own.posts || []).some(function (p) { return (Number(p.price_raw) || 0) > 0; });
    var visible = S.own.initialized && (showWhenEmpty || tot > 0 || uCnt > 0 || tCnt > 0 || hasPaidPost);
    container.classList.toggle("hidden", !visible);
    if (!visible) return;

    var addStat = function (lbl, val, extraCls) {
      var st = el("span", "econ-stat");
      st.appendChild(el("span", "econ-label", lbl));
      st.appendChild(el("span", "econ-val" + (extraCls ? (" " + extraCls) : ""), val));
      container.appendChild(st);
    };
    addStat("Earned", fmtRawCompact(tot));
    addStat("Unlocks", uCnt + (uSum > 0 ? (" (" + fmtRawCompact(uSum) + ")") : ""));
    addStat("Tips", tCnt + (tSum > 0 ? (" (" + fmtRawCompact(tSum) + ")") : ""));
    addStat("24h heat", heat > 0 ? fmtRawCompact(heat) : "0", heat > 0 ? "econ-heat" : "");
    var totViews = Number(S.own && S.own.total_views) || 0;
    var vHeat = Number(S.own && S.own.view_heat) || 0;
    if (totViews > 0 || showWhenEmpty) {
      addStat("Reads", String(totViews) + (vHeat >= 1 ? (" (" + Math.round(vHeat) + " hot)") : ""));
    }
  }

  function bookmarkKey(ownerOrTarget, slug) {
    return String(ownerOrTarget || "blog").toLowerCase() + ":" + String(slug || "").toLowerCase();
  }

  function isBookmarked(ownerOrTarget, slug) {
    var k = bookmarkKey(ownerOrTarget, slug);
    var list = S.local.bookmarks || [];
    for (var i = 0; i < list.length; i++) {
      if (list[i] && list[i].key === k) return true;
    }
    return false;
  }

  function toggleBookmark(item) {
    if (!item || !item.slug) return;
    var k = bookmarkKey(item.owner || item.target, item.slug);
    var list = S.local.bookmarks || [];
    var idx = -1;
    for (var i = 0; i < list.length; i++) {
      if (list[i] && list[i].key === k) { idx = i; break; }
    }
    if (idx >= 0) {
      list.splice(idx, 1);
      toast("Removed from Saved.", "info");
    } else {
      list.unshift({
        key: k,
        isOwn: !!item.isOwn,
        owner: item.owner || "",
        handle: item.handle || "",
        author: item.author || "",
        blogTitle: item.blogTitle || "Blog",
        accent: item.accent || "amber",
        host: item.host || "",
        gateway: item.gateway || "",
        endpoint: item.endpoint || "",
        target: item.target || "blog",
        web_url: item.web_url || "",
        slug: item.slug,
        title: item.title || item.slug,
        summary: item.summary || "",
        cover_url: item.cover_url || "",
        tags: Array.isArray(item.tags) ? item.tags.slice(0, 8) : [],
        published_s: Number(item.published_s) || 0,
        reading_min: Number(item.reading_min) || 1,
        price_raw: Number(item.price_raw) || 0,
        saved_ms: Date.now()
      });
      if (list.length > 200) list = list.slice(0, 200);
      toast("Saved to reading list.", "ok");
    }
    S.local.bookmarks = list;
    saveStateNow();
    renderAllVisible();
  }

  function isRawImageFilename(alt) {
    var t = String(alt || "").trim();
    if (!t) return true;
    if (t.indexOf(" ") >= 0) return false;
    return /\.(png|jpe?g|gif|webp|svg|avif)$/i.test(t);
  }

  function parseMarkdownWithFrontmatter(rawText, fallbackName) {
    var src = String(rawText || "").replace(/\r\n?/g, "\n");
    var meta = {
      title: "", slug: "", summary: "", tags: [], cover_url: "",
      price_raw: 0, pinned: false, unlisted: false, is_page: false
    };
    var body = src;

    if (src.slice(0, 4) === "---\n") {
      var closeIdx = src.indexOf("\n---", 4);
      if (closeIdx > 4) {
        var afterFence = closeIdx + 4;
        if (afterFence === src.length || src[afterFence] === "\n") {
          var fmLines = src.slice(4, closeIdx).split("\n");
          body = src.slice(afterFence).replace(/^\n+/, "");
          var curListKey = "";
          var unq = function (v) {
            v = String(v || "").trim();
            if ((v.length >= 2) && ((v[0] === '"' && v[v.length - 1] === '"') || (v[0] === "'" && v[v.length - 1] === "'"))) {
              return v.slice(1, -1);
            }
            return v;
          };
          for (var i = 0; i < fmLines.length; i++) {
            var ln = fmLines[i];
            var tr = ln.trim();
            if (!tr || tr[0] === "#") continue;
            if (curListKey === "tags" && /^-\s+/.test(tr)) {
              var tv = unq(tr.slice(2)).toLowerCase();
              if (tv && meta.tags.indexOf(tv) < 0) meta.tags.push(tv);
              continue;
            }
            curListKey = "";
            var col = ln.indexOf(":");
            if (col <= 0) continue;
            var k = ln.slice(0, col).trim().toLowerCase();
            var rawV = ln.slice(col + 1).trim();
            var v = unq(rawV);
            if (k === "title") meta.title = v;
            else if (k === "slug") meta.slug = slugify(v);
            else if (k === "summary" || k === "description" || k === "excerpt") meta.summary = v;
            else if (k === "cover" || k === "cover_url" || k === "image") {
              if (/^https:\/\//i.test(v)) meta.cover_url = v;
            } else if (k === "price" || k === "price_raw") {
              var pn = Number(v);
              if (isFinite(pn) && pn > 0) meta.price_raw = Math.floor(pn);
            } else if (k === "pinned") meta.pinned = (v.toLowerCase() === "true");
            else if (k === "unlisted") meta.unlisted = (v.toLowerCase() === "true");
            else if (k === "page" || k === "is_page") meta.is_page = (v.toLowerCase() === "true");
            else if (k === "tags") {
              if (!rawV) {
                curListKey = "tags";
              } else {
                var inner = rawV;
                if (inner[0] === "[" && inner[inner.length - 1] === "]") inner = inner.slice(1, -1);
                var parts = inner.split(",");
                for (var pi = 0; pi < parts.length; pi++) {
                  var tg = unq(parts[pi]).toLowerCase();
                  if (tg && meta.tags.indexOf(tg) < 0) meta.tags.push(tg);
                }
              }
            }
          }
        }
      }
    }

    if (!meta.title) {
      var blines = body.split("\n");
      for (var bi = 0; bi < blines.length; bi++) {
        var bt = blines[bi].trim();
        if (!bt) continue;
        if (bt.slice(0, 2) === "# ") {
          meta.title = bt.slice(2).trim();
          blines.splice(bi, 1);
          while (blines.length && !blines[0].trim()) blines.shift();
          body = blines.join("\n");
        }
        break;
      }
    }
    if (!meta.title && fallbackName) {
      meta.title = String(fallbackName).replace(/\.(md|markdown|txt)$/i, "").replace(/[-_]+/g, " ").trim();
    }
    if (!meta.slug && meta.title) meta.slug = slugify(meta.title);
    return { meta: meta, body_md: body };
  }

  function yamlQuote(s) {
    return '"' + String(s || "").replace(/\\/g, "\\\\").replace(/"/g, '\\"').replace(/\r?\n/g, " ") + '"';
  }

  function serializeStoryToMarkdown(st) {
    var lines = ["---"];
    lines.push("title: " + yamlQuote(st.title || "Untitled"));
    if (st.slug) lines.push("slug: " + st.slug);
    if (st.published_s) {
      try { lines.push("date: " + new Date(Number(st.published_s) * 1000).toISOString()); } catch (_e) {}
    }
    if (st.summary) lines.push("summary: " + yamlQuote(st.summary));
    var tags = Array.isArray(st.tags)
      ? st.tags
      : String(st.tags || "").split(",").map(function (x) { return x.trim(); }).filter(Boolean);
    if (tags.length) lines.push("tags: [" + tags.join(", ") + "]");
    if (st.cover_url) lines.push("cover: " + yamlQuote(st.cover_url));
    if (Number(st.price_raw) > 0) lines.push("price_raw: " + Math.floor(Number(st.price_raw)));
    if (st.pinned) lines.push("pinned: true");
    if (st.unlisted) lines.push("unlisted: true");
    if (st.is_page) lines.push("is_page: true");
    lines.push("---", "");
    lines.push(String(st.body_md || ""));
    return lines.join("\n");
  }

  function exportStoryMarkdown(st) {
    if (!st) return;
    var md = serializeStoryToMarkdown(st);
    var fname = (slugify(st.slug || st.title || "story") || "story") + ".md";
    if (typeof shimu.downloadText === "function" && shimu.downloadText(fname, md)) {
      toast("Exported " + fname, "ok");
    } else {
      copyText(md, "Copied Markdown");
    }
  }

  function importMarkdownFile(file) {
    if (!file) return;
    if (file.size > 256 * 1024) {
      toast("Markdown file exceeds 256 KiB import limit.", "warn");
      return;
    }
    var readText = (typeof file.text === "function")
      ? file.text()
      : new Promise(function (res, rej) {
          var fr = new FileReader();
          fr.onload = function () { res(String(fr.result || "")); };
          fr.onerror = function () { rej(new Error("Could not read file")); };
          fr.readAsText(file);
        });
    readText.then(function (txt) {
      var parsed = parseMarkdownWithFrontmatter(txt, file.name || "Imported story");
      var m = parsed.meta;
      var inBlankWrite = (S.place === "write" && !S.editor.editingExisting && !$("input-title").value.trim() && !$("input-body").value.trim());
      if (!inBlankWrite) startNewDraft(true);
      pushBlockUndo();
      $("input-title").value = m.title || "";
      $("opt-slug").value = m.slug || slugify(m.title || "");
      $("opt-tags").value = (m.tags || []).join(", ");
      $("opt-summary").value = m.summary || "";
      $("opt-cover").value = m.cover_url || "";
      S.editor.slugCustom = !!m.slug;
      S.editor.coverUrl = m.cover_url || "";
      S.editor.priceRaw = m.price_raw || 0;
      S.editor.pinned = !!m.pinned;
      S.editor.unlisted = !!m.unlisted;
      S.editor.isPage = !!m.is_page;
      S.editor.rev++;
      S.editor.dirty = true;
      loadBodyIntoBlocks(parsed.body_md || "");
      autoGrow($("input-title"));
      updateEditorCounts();
      persistCurrentDraftLocal(true);
      renderGpsBar(false);
      toast("Imported \"" + (m.title || file.name) + "\"", "ok");
    }, function (err) {
      toast("Import failed: " + cleanErrMsg(err), "error");
    });
  }

  /* ---- Canonical Route Codec & Address Bar ---- */
  function formatBlogRoute(rb, slug) {
    if (rb && rb.is_own && !S.own.initialized && !slug) return "/my-blog";
    var host = (rb && (rb.host || hostOf(rb.gateway || rb.web_url || ""))) || hostOf(S.activeGateway) || S.activeEp || "ces";
    var base = "";
    if (rb && rb.handle) {
      base = "/" + host + "/@" + rb.handle + "/blog";
    } else if (rb && rb.owner) {
      base = "/" + host + "/h/" + rb.owner + "/blog";
    } else {
      base = "/my-blog";
    }
    return slug ? (base + "/" + encodeURIComponent(slug)) : base;
  }

  function computeCurrentCoord() {
    var browseGw = S.activeGateway || S.identity.home_gateway || "";
    var browseHost = hostOf(browseGw) || S.activeEp || "ces";
    var myHost = ownServerHost();
    var myEp = ownServerEp();
    var myH = verifiedHandleForEp(myEp);
    var myLive = myLiveBlogUrl();

    if (S.place === "read" && S.readBlog) {
      var rb = S.readBlog;
      var rHost = rb.host || hostOf(rb.gateway || rb.web_url || "") || browseHost;
      var rHandle = rb.handle ? ("@" + rb.handle) : (rb.owner ? rb.owner.slice(0, 10) : "blog");
      var bUrl = rb.is_own ? myLive : (rb.web_url || "");
      if (S.readNotFoundSlug) {
        return {
          host: rHost,
          endpoint: rb.endpoint || browseHost,
          crumbs: [
            { label: rHost, kind: "server", ep: rb.endpoint || S.activeEp },
            { label: rHandle, kind: "blog", blog: rb },
            { label: "blog", kind: "blog", blog: rb },
            { label: S.readNotFoundSlug, kind: "current" }
          ],
          url: "",
          liveUrl: "",
          route: formatBlogRoute(rb, S.readNotFoundSlug),
          title: "Story not found | " + rHandle + " · " + rHost,
          trust: "Not found"
        };
      }
      if (S.readArticle && S.readArticle.post) {
        var slug = S.readArticle.post.slug || "";
        var pUrl = bUrl ? joinUrl(bUrl, slug) : "";
        return {
          host: rHost,
          endpoint: rb.endpoint || S.activeEp,
          crumbs: [
            { label: rHost, kind: "server", ep: rb.endpoint || S.activeEp },
            { label: rHandle, kind: "blog", blog: rb },
            { label: "blog", kind: "blog", blog: rb },
            { label: slug, kind: "current", copyUrl: pUrl }
          ],
          url: pUrl,
          liveUrl: pUrl,
          route: formatBlogRoute(rb, slug),
          title: (S.readArticle.post.title || slug) + " | " + rHandle + " · " + rHost,
          trust: rb.is_own ? "Your blog" : (rb.endpoint && rb.endpoint !== S.identity.home_ep ? "Federated" : "On " + rHost)
        };
      }
      return {
        host: rHost,
        endpoint: rb.endpoint || S.activeEp,
        crumbs: [
          { label: rHost, kind: "server", ep: rb.endpoint || S.activeEp },
          { label: rHandle, kind: "blog", blog: rb },
          { label: "blog", kind: "current", copyUrl: bUrl }
        ],
        url: bUrl,
        liveUrl: bUrl,
        route: rb.is_own && !rb.handle && !rb.owner ? "/my-blog" : formatBlogRoute(rb, ""),
        title: ((rb.meta && rb.meta.title) || "Blog") + " | " + rHandle + " · " + rHost,
        trust: rb.is_own ? (S.own.initialized ? "Your blog" : "Not deployed yet") : ("On " + rHost)
      };
    }

    if (S.place === "write") {
      var slugW = $("opt-slug").value.trim() || slugify($("input-title").value) || "new-story";
      var isLiveStory = S.editor.editingExisting && S.own.initialized && !!S.editor.originalSlug;
      var wUrl = isLiveStory && myLive ? joinUrl(myLive, S.editor.originalSlug) : "";
      var wRoute = S.editor.editingExisting
        ? ("/edit/" + encodeURIComponent(S.editor.originalSlug || S.editor.activeSlug))
        : (S.editor.draftId ? ("/write/" + encodeURIComponent(S.editor.draftId)) : "/write");
      return {
        host: myHost,
        endpoint: myEp,
        crumbs: [
          { label: myHost, kind: "server", ep: myEp },
          { label: myH ? ("@" + myH) : myDisplayHandle(), kind: "myblog" },
          { label: "blog", kind: "myblog" },
          { label: slugW + (S.editor.editingExisting ? " · editing" : " · draft"), kind: "current", copyUrl: wUrl }
        ],
        url: wUrl,
        liveUrl: wUrl,
        route: wRoute,
        title: ($("input-title").value.trim() || "New story") + " | Shimu Blog",
        trust: S.editor.editingExisting ? "Editing published" : "Draft"
      };
    }

    if (S.place === "stories") {
      return {
        host: myHost,
        endpoint: myEp,
        crumbs: [
          { label: myHost, kind: "server", ep: myEp },
          { label: myH ? ("@" + myH) : myDisplayHandle(), kind: "myblog" },
          { label: "blog", kind: "myblog" },
          { label: "stories", kind: "current", copyUrl: myLive }
        ],
        url: myLive,
        liveUrl: myLive,
        route: "/stories",
        title: "Your stories | " + (S.own.meta.title || "Shimu Blog"),
        trust: myH ? ("Verified @" + myH) : "No @handle on " + myHost
      };
    }

    /* Home / World */
    var rootUrl = browseGw ? (browseGw.replace(/\/+$/, "") + "/") : "";
    var homeSeg = S.homeTab === "saved" ? "saved" : (S.homeTab === "following" ? "following" : "blogs");
    var homeRoute = S.homeTab === "saved" ? "/saved" : (S.homeTab === "following" ? "/following" : ("/world/" + encodeURIComponent(browseHost)));
    return {
      host: browseHost,
      endpoint: S.activeEp,
      crumbs: [
        { label: browseHost, kind: "server", ep: S.activeEp },
        { label: homeSeg, kind: "current", copyUrl: rootUrl }
      ],
      url: rootUrl,
      liveUrl: rootUrl,
      route: homeRoute,
      title: browseHost + " | Shimu Blog",
      trust: S.servers.length > 1 ? (S.servers.length + " federated servers") : "Federated CES"
    };
  }

  function openGpsOmnibox() {
    var c = computeCurrentCoord();
    $("gps-crumbs").classList.add("hidden");
    $("btn-gps-edit").classList.add("hidden");
    $("gps-omni-form").classList.remove("hidden");
    var inp = $("gps-omni-input");
    inp.value = c.url || (c.host ? ("https://" + c.host + "/") : "");
    inp.focus();
    inp.select();
  }

  function closeGpsOmnibox() {
    $("gps-omni-form").classList.add("hidden");
    $("gps-crumbs").classList.remove("hidden");
    $("btn-gps-edit").classList.remove("hidden");
  }

  function renderGpsBar(pushHistory) {
    closeGpsOmnibox();
    var c = computeCurrentCoord();
    var box = $("gps-crumbs");
    clearEl(box);
    for (var i = 0; i < c.crumbs.length; i++) {
      var isMid = (i > 0 && i < c.crumbs.length - 1);
      if (i > 0) box.appendChild(el("span", "gps-sep" + (isMid ? " gps-sep-mid" : ""), "/"));
      (function (seg, idx, midFlag) {
        var cls = "gps-seg" + (idx === 0 ? " gps-seg-host" : "") + (seg.kind === "current" ? " gps-seg-cur" : "") + (midFlag ? " gps-seg-mid" : "");
        var lbl = idx === 0 && S.servers.length > 1 ? (seg.label + " ▾") : seg.label;
        var btn = el("button", cls, lbl);
        btn.type = "button";
        btn.title = seg.kind === "current" ? "Click to edit address or paste a CES URL" : ("Go to " + seg.label);
        btn.addEventListener("click", function (ev) {
          ev.stopPropagation();
          if (seg.kind === "server") {
            if (S.servers.length > 1) toggleServerPop();
            else goHome("server");
          } else if (seg.kind === "myblog") {
            openOwnBlog();
          } else if (seg.kind === "blog" && seg.blog) {
            S.readArticle = null;
            S.readNotFoundSlug = "";
            S.readTag = "";
            showPlace("read");
          } else {
            openGpsOmnibox();
          }
        });
        box.appendChild(btn);
      })(c.crumbs[i], i, isMid);
    }

    var myH = verifiedHandleForEp(ownServerEp());
    $("btn-claim-pill").classList.toggle("hidden", !!myH || !S.identity.pubkey);

    var trustEl = $("gps-trust");
    if (c.trust) {
      trustEl.textContent = c.trust;
      trustEl.classList.remove("hidden");
    } else {
      trustEl.classList.add("hidden");
    }

    var copyBtn = $("btn-copy-url");
    copyBtn.dataset.url = c.url || "";
    copyBtn.classList.toggle("hidden", !c.url);

    var liveBtn = $("btn-open-live");
    var isHttps = !!(c.liveUrl && /^https:\/\//i.test(c.liveUrl));
    liveBtn.dataset.url = isHttps ? c.liveUrl : "";
    liveBtn.classList.toggle("hidden", !isHttps);

    S.currentRouteKey = c.route;
    if (pushHistory !== "suppress" && typeof shimu.setRoute === "function") {
      shimu.setRoute(c.route, c.title, { replace: !pushHistory });
    }
  }

  /* ---- Top Nav, Identity Pill & Theme ---- */
  function applyAccent(acc) {
    document.documentElement.setAttribute("data-accent", acc || "amber");
  }

  function applyTheme(t) {
    var eff = t === "dark" ? "dark" : "light";
    document.documentElement.setAttribute("data-theme", eff);
    var glyph = eff === "dark" ? "☀" : "☾";
    $("btn-theme").textContent = glyph;
    $("btn-theme-write").textContent = glyph;
    if (typeof shimu.setTheme === "function") shimu.setTheme(eff);
  }

  function renderIdentityChrome() {
    var pub = S.identity.pubkey || "";
    var vh = verifiedHandleForEp(ownServerEp());
    renderIdenticon($("id-avatar"), pub);
    $("id-label").textContent = vh ? ("@" + vh) : (pub ? pub.slice(0, 8) + "…" : "You");
    $("menu-name").textContent = (S.own.meta && S.own.meta.author) || (vh ? ("@" + vh) : "Your CES Identity");
    $("menu-sub").textContent = vh
      ? ("@" + vh + "@" + ownServerHost())
      : (pub ? pub.slice(0, 20) + "…" : "");
    var nPosts = (S.own.posts || []).length;
    var nDrafts = (S.local.drafts || []).length;
    var badge = $("nav-stories-count");
    badge.textContent = String(nPosts + nDrafts);
    badge.classList.toggle("hidden", (nPosts + nDrafts) === 0);
  }

  function showPlace(place, pushHistory, restoreScroll) {
    var vp = $("viewport");
    if (vp && S.currentRouteKey) S.scrollMap[S.currentRouteKey] = vp.scrollTop;

    S.place = place;
    closeOverlays();
    $("place-home").classList.toggle("hidden", place !== "home");
    $("place-stories").classList.toggle("hidden", place !== "stories");
    $("place-read").classList.toggle("hidden", place !== "read");
    $("place-write").classList.toggle("hidden", place !== "write");

    $("nav-main").classList.toggle("hidden", place === "write");
    $("nav-write").classList.toggle("hidden", place !== "write");

    $("nav-home").classList.toggle("active", place === "home");
    $("nav-stories").classList.toggle("active", place === "stories");
    $("nav-myblog").classList.toggle("active", place === "read" && S.readBlog && S.readBlog.is_own);

    if (place === "read" && S.readBlog && S.readBlog.meta) {
      applyAccent(S.readBlog.meta.theme_accent || "amber");
    } else {
      applyAccent((S.own.meta && S.own.meta.theme_accent) || "amber");
    }

    renderAllVisible();
    renderGpsBar(pushHistory === undefined ? true : pushHistory);

    if (vp) {
      var savedY = restoreScroll ? (S.scrollMap[S.currentRouteKey] || 0) : 0;
      vp.scrollTop = savedY;
    }
  }

  function renderAllVisible() {
    renderIdentityChrome();
    $("fuel-banner").classList.toggle("hidden", !(S.own.needs_fuel && !S.own.initialized));
    var showErr = !S.own.resolved && !S.own.needs_fuel && !!S.own.error;
    $("error-banner").classList.toggle("hidden", !showErr);
    if (showErr) $("error-banner-text").textContent = "Could not load your blog from CES: " + S.own.error;

    if (S.place === "home") renderHome();
    else if (S.place === "stories") renderStories();
    else if (S.place === "read") renderRead();
    else if (S.place === "write") renderWriteChrome();
  }

  /* ---- PLACE 1: HOME / WORLD ---- */
  function buildServerFeedItems() {
    var items = [];
    var byKey = Object.create(null);
    var host = hostOf(S.activeGateway) || S.activeEp;

    /* 1. Per-story thermal entries from blogdir/v2 (authoritative temp, burn/day, total burned) */
    for (var s = 0; s < (S.dirStories || []).length; s++) {
      var st = S.dirStories[s];
      if (!st || !st.owner || !st.slug || st.verified === false) continue;
      var sk = st.owner + ":" + st.slug;
      var isOwnS = (st.owner === S.identity.pubkey && (!S.activeEp || !S.own.ep || S.own.ep === S.activeEp));
      var targetS = isOwnS ? "blog" : ("/h/" + st.owner + "/blog");
      var webU = isOwnS
        ? myLiveBlogUrl()
        : (S.activeGateway
            ? (st.handle
                ? (S.activeGateway.replace(/\/+$/, "") + "/@" + encodeURIComponent(st.handle) + "/blog/")
                : (S.activeGateway.replace(/\/+$/, "") + "/service/%2Fh%2F" + st.owner + "%2Fblog/"))
            : "");
      var rec = {
        isOwn: isOwnS,
        owner: st.owner,
        handle: st.handle || "",
        author: st.author || (st.handle ? ("@" + st.handle) : String(st.owner).slice(0, 10)),
        blogTitle: st.blog_title || "Blog",
        accent: st.accent || "amber",
        host: host,
        gateway: S.activeGateway,
        endpoint: S.activeEp,
        target: targetS,
        web_url: webU,
        slug: st.slug,
        title: st.title || st.slug,
        summary: st.summary || "",
        tags: Array.isArray(st.tags) ? st.tags : [],
        published_s: st.published_s || st.updated_s || 0,
        reading_min: st.reading_min || 1,
        price_raw: Number(st.price_raw) || 0,
        temp: Number(st.temp) || 0,
        burn_per_day: Number(st.burn_per_day) || 0,
        burned_total: Number(st.burned_total) || 0,
        burn_count: Number(st.burn_count) || 0,
        comment_count: null,
        ttl_s: null,
        showThermal: true
      };
      byKey[sk] = rec;
      items.push(rec);
    }

    /* 2. Merge own stories on active server (enriching thermal records with live comment_count / ttl_s / price) */
    var ownOnActive = !S.activeEp || !S.own.ep || S.own.ep === S.activeEp;
    if (S.own.initialized && ownOnActive) {
      var myH = verifiedHandleForEp(S.own.ep || S.activeEp);
      var myBase = myLiveBlogUrl();
      for (var i = 0; i < (S.own.posts || []).length; i++) {
        var p = S.own.posts[i];
        if (p.unlisted || p.is_page || p.scheduled) continue;
        var key = (S.identity.pubkey || "me") + ":" + p.slug;
        if (byKey[key]) {
          byKey[key].title = p.title || byKey[key].title;
          byKey[key].summary = p.summary || byKey[key].summary;
          byKey[key].cover_url = p.cover_url || byKey[key].cover_url || "";
          byKey[key].pinned = !!p.pinned;
          byKey[key].price_raw = Number(p.price_raw) || byKey[key].price_raw || 0;
          byKey[key].comment_count = p.comment_count;
          byKey[key].ttl_s = p.ttl_s;
          byKey[key].web_url = myBase || byKey[key].web_url;
          continue;
        }
        var ownItem = {
          isOwn: true,
          owner: S.identity.pubkey,
          handle: myH,
          author: (S.own.meta && S.own.meta.author) || (myH ? ("@" + myH) : "You"),
          blogTitle: (S.own.meta && S.own.meta.title) || "My Notes",
          accent: (S.own.meta && S.own.meta.theme_accent) || "amber",
          host: hostOf(S.own.gateway || S.activeGateway) || host,
          gateway: S.own.gateway || S.activeGateway,
          endpoint: S.own.ep || S.activeEp,
          target: "blog",
          web_url: myBase,
          slug: p.slug,
          title: p.title || p.slug,
          summary: p.summary || "",
          cover_url: p.cover_url || "",
          pinned: !!p.pinned,
          tags: Array.isArray(p.tags) ? p.tags : [],
          published_s: p.published_s || p.updated_s || 0,
          reading_min: p.reading_min || 1,
          price_raw: Number(p.price_raw) || 0,
          temp: 0,
          burn_per_day: 0,
          burned_total: 0,
          burn_count: 0,
          comment_count: p.comment_count,
          ttl_s: p.ttl_s,
          showThermal: true
        };
        byKey[key] = ownItem;
        items.push(ownItem);
      }
    }

    /* 3. Fallback: older blogdir blog entries without story_items */
    for (var j = 0; j < (S.dirBlogs || []).length; j++) {
      var b = S.dirBlogs[j];
      if (!b || !b.latest_slug) continue;
      var k2 = (b.owner || "") + ":" + b.latest_slug;
      if (byKey[k2]) continue;
      var target = b.owner ? ("/h/" + b.owner + "/blog") : (b.handle ? ("@" + b.handle + "@" + S.activeEp + "/blog") : "");
      var bUrl = S.activeGateway && b.owner
        ? (S.activeGateway.replace(/\/+$/, "") + "/service/%2Fh%2F" + b.owner + "%2Fblog/")
        : "";
      var bItem = {
        isOwn: b.owner === S.identity.pubkey,
        owner: b.owner || "",
        handle: b.handle || "",
        author: b.author || (b.handle ? ("@" + b.handle) : String(b.owner || "").slice(0, 10)),
        blogTitle: b.title || "Blog",
        accent: b.accent || "amber",
        host: host,
        gateway: S.activeGateway,
        endpoint: S.activeEp,
        target: target,
        web_url: bUrl,
        slug: b.latest_slug,
        title: b.latest_title || b.latest_slug,
        summary: b.latest_summary || b.subtitle || "",
        tags: Array.isArray(b.latest_tags) ? b.latest_tags : [],
        published_s: b.latest_published_s || b.updated_s || 0,
        reading_min: b.latest_reading_min || null,
        price_raw: 0,
        temp: 0,
        burn_per_day: 0,
        burned_total: 0,
        burn_count: 0,
        comment_count: null,
        ttl_s: null,
        showThermal: true
      };
      byKey[k2] = bItem;
      items.push(bItem);
    }

    var sortMode = S.homeSort || "hot";
    items.sort(function (a, b) {
      if (sortMode === "hot") {
        if ((b.temp || 0) !== (a.temp || 0)) return (b.temp || 0) - (a.temp || 0);
        return (b.published_s || 0) - (a.published_s || 0);
      }
      if (sortMode === "cold") {
        if ((a.temp || 0) !== (b.temp || 0)) return (a.temp || 0) - (b.temp || 0);
        return (b.published_s || 0) - (a.published_s || 0);
      }
      if (sortMode === "rate") {
        if ((b.burn_per_day || 0) !== (a.burn_per_day || 0)) return (b.burn_per_day || 0) - (a.burn_per_day || 0);
        if ((b.burned_total || 0) !== (a.burned_total || 0)) return (b.burned_total || 0) - (a.burned_total || 0);
        return (b.published_s || 0) - (a.published_s || 0);
      }
      if (sortMode === "total") {
        if ((b.burned_total || 0) !== (a.burned_total || 0)) return (b.burned_total || 0) - (a.burned_total || 0);
        return (b.published_s || 0) - (a.published_s || 0);
      }
      return (b.published_s || 0) - (a.published_s || 0);
    });
    return items;
  }

  function renderFeedCard(item) {
    var tier = thermalTier(item.temp);
    var cardCls = "feed-card" + (tier === "blazing" ? " is-blazing" : (tier === "hot" ? " is-hot" : ""));
    var card = el("article", cardCls);
    var postUrl = item.web_url ? joinUrl(item.web_url, item.slug) : "";
    var itemKey = (item.owner || "") + ":" + (item.slug || "");

    var top = el("div", "feed-card-author");
    var authBtn = el("button", "feed-author-btn");
    authBtn.type = "button";
    authBtn.appendChild(makeAvatar("avatar-xs", item.owner || item.handle || item.author));
    var cardAuthorDisp = displayAuthorName(item.author, item.handle, item.owner, item.blogTitle);
    authBtn.appendChild(el("span", "", cardAuthorDisp));
    authBtn.addEventListener("click", function () {
      if (item.isOwn) openOwnBlog();
      else visitBlog(item.target, item.endpoint, "");
    });
    top.appendChild(authBtn);
    if (item.handle && cardAuthorDisp !== ("@" + item.handle)) top.appendChild(el("span", "feed-server-chip", "@" + item.handle));
    if (item.host) top.appendChild(el("span", "feed-server-chip", "· " + item.host));
    if (item.published_s) top.appendChild(el("span", "feed-server-chip", "· " + fmtDate(item.published_s)));
    if (item.pinned) top.appendChild(el("span", "pinned-badge", "Pinned"));
    if (item.price_raw > 0) top.appendChild(el("span", "price-badge", fmtRawCompact(item.price_raw)));
    if (item.isOwn) top.appendChild(el("span", "feed-yours-pill", "Yours"));
    card.appendChild(top);

    var openStory = function (ev) {
      if (ev && (ev.metaKey || ev.ctrlKey || ev.shiftKey || ev.button === 1)) {
        if (postUrl) { ev.preventDefault(); shimu.open(postUrl).catch(function () {}); }
        return;
      }
      if (ev) ev.preventDefault();
      if (item.isOwn) openOwnArticle(item.slug);
      else visitBlog(item.target, item.endpoint, item.slug);
    };

    var covSrc = safeImgSrc(item.cover_url);
    var bodyRow = covSrc ? el("div", "feed-card-body-row") : null;
    var bodyHost = covSrc ? el("div", "feed-card-body-main") : card;

    var h2 = el("h2", "feed-card-title");
    var aTitle = document.createElement("a");
    aTitle.className = "feed-card-link";
    aTitle.href = postUrl || ("#" + (item.slug || ""));
    aTitle.textContent = item.title || item.slug;
    aTitle.addEventListener("click", openStory);
    h2.appendChild(aTitle);
    bodyHost.appendChild(h2);

    if (item.summary) {
      var deck = el("p", "feed-card-deck", item.summary);
      deck.addEventListener("click", openStory);
      bodyHost.appendChild(deck);
    }

    if (covSrc) {
      bodyRow.appendChild(bodyHost);
      var thWrap = el("div", "feed-card-thumb");
      var thImg = document.createElement("img");
      thImg.src = covSrc;
      thImg.alt = "";
      thImg.loading = "lazy";
      thWrap.appendChild(thImg);
      thWrap.addEventListener("click", openStory);
      bodyRow.appendChild(thWrap);
      card.appendChild(bodyRow);
    }

    var foot = el("div", "feed-card-foot");
    var meta = el("div", "feed-card-meta");
    if (item.showThermal || (item.burned_total || 0) > 0 || (item.temp || 0) > 0) {
      meta.appendChild(buildThermalLine(item.temp, item.burn_per_day, item.burned_total));
    }
    var tags = item.tags || [];
    for (var t = 0; t < Math.min(4, tags.length); t++) {
      (function (tg) {
        var chip = el("button", "tag-chip", "#" + tg);
        chip.type = "button";
        chip.addEventListener("click", function () {
          S.homeTopic = (S.homeTopic === tg) ? "" : tg;
          renderHome();
        });
        meta.appendChild(chip);
      })(tags[t]);
    }
    if (item.reading_min) {
      meta.appendChild(el("span", "", (meta.childNodes.length > 0 ? "· " : "") + item.reading_min + " min read"));
    }
    if (typeof item.comment_count === "number" && item.comment_count > 0) {
      meta.appendChild(el("span", "", "· " + item.comment_count + (item.comment_count === 1 ? " response" : " responses")));
    }
    if (item.ttl_s !== undefined && item.ttl_s !== null && item.ttl_s >= 0 && item.ttl_s < 3 * 86400) {
      meta.appendChild(el("span", "feed-expiring", "· Expiring soon"));
    }
    foot.appendChild(meta);

    var acts = el("div", "feed-card-actions");
    var savedFlag = isBookmarked(item.owner || item.target, item.slug);
    var saveBtn = el("button", "btn-text-sm" + (savedFlag ? " btn-save-active" : ""), savedFlag ? "Saved" : "Save");
    saveBtn.type = "button";
    saveBtn.title = savedFlag ? "Remove from Saved reading list" : "Save to local reading list";
    saveBtn.addEventListener("click", function () { toggleBookmark(item); });
    acts.appendChild(saveBtn);

    if (item.owner && item.slug) {
      var bOpen = (S.burnOpenKey === itemKey);
      var burnBtn = el("button", "btn-text-sm feed-burn-btn", bOpen ? "Close" : "Burn");
      burnBtn.type = "button";
      burnBtn.title = "Burn fuel to heat this story on the server front page";
      burnBtn.addEventListener("click", function () {
        S.burnOpenKey = bOpen ? "" : itemKey;
        renderAllVisible();
      });
      acts.appendChild(burnBtn);
    }
    if (postUrl) {
      var cpBtn = el("button", "btn-text-sm", "Copy link");
      cpBtn.type = "button";
      cpBtn.addEventListener("click", function () { copyText(postUrl, "Copied story URL"); });
      acts.appendChild(cpBtn);
    }
    if (item.isOwn) {
      var edBtn = el("button", "btn-text-sm", "Edit");
      edBtn.type = "button";
      edBtn.addEventListener("click", function () { openEditOwnPost(item.slug); });
      acts.appendChild(edBtn);
    }
    foot.appendChild(acts);
    card.appendChild(foot);

    if (item.owner && item.slug && S.burnOpenKey === itemKey) {
      var bBusy = !!S.inFlight.burn[itemKey];
      var bBar = el("div", "burn-inline");
      bBar.appendChild(el("span", "", "Burn fuel to heat:"));
      var bAmts = [10000000, 50000000, 250000000];
      for (var bi = 0; bi < bAmts.length; bi++) {
        (function (amt) {
          var cb = el("button", "burn-chip", fmtRawCompact(amt));
          cb.type = "button";
          cb.disabled = bBusy;
          cb.addEventListener("click", function () { burnStoryFuel(item, amt); });
          bBar.appendChild(cb);
        })(bAmts[bi]);
      }
      card.appendChild(bBar);
    }
    return card;
  }

  function renderHome() {
    var host = hostOf(S.activeGateway) || S.activeEp || "this server";
    $("tab-feed-server").textContent = "On " + host;
    $("tab-feed-server").classList.toggle("active", S.homeTab === "server");
    $("tab-feed-following").classList.toggle("active", S.homeTab === "following");
    $("tab-feed-saved").classList.toggle("active", S.homeTab === "saved");
    $("cnt-saved").textContent = String((S.local.bookmarks || []).length);
    $("rail-dir-heading").textContent = "Writers on " + host;

    var sortBar = $("home-sort-bar");
    if (sortBar) {
      sortBar.classList.toggle("hidden", S.homeTab !== "server");
      var sBtns = sortBar.querySelectorAll("button.sort-pill");
      for (var si = 0; si < sBtns.length; si++) {
        sBtns[si].classList.toggle("active", sBtns[si].getAttribute("data-sort") === S.homeSort);
      }
    }

    var rawItems = S.homeTab === "saved"
      ? (S.local.bookmarks || [])
      : (S.homeTab === "following" ? (S.followingPosts || []) : buildServerFeedItems());
    var topicCounts = Object.create(null);
    for (var i = 0; i < rawItems.length; i++) {
      var ts = rawItems[i].tags || [];
      for (var j = 0; j < ts.length; j++) topicCounts[ts[j]] = (topicCounts[ts[j]] || 0) + 1;
    }
    var topics = Object.keys(topicCounts).sort();
    var tStrip = $("home-topic-strip");
    clearEl(tStrip);
    if (topics.length > 0) {
      tStrip.classList.remove("hidden");
      var allBtn = el("button", "topic-pill" + (!S.homeTopic ? " active" : ""), "All");
      allBtn.type = "button";
      allBtn.addEventListener("click", function () { S.homeTopic = ""; S.pages.home = 1; renderHome(); });
      tStrip.appendChild(allBtn);
      for (var k = 0; k < Math.min(12, topics.length); k++) {
        (function (tg) {
          var b = el("button", "topic-pill" + (S.homeTopic === tg ? " active" : ""), "#" + tg);
          b.type = "button";
          b.addEventListener("click", function () { S.homeTopic = (S.homeTopic === tg) ? "" : tg; S.pages.home = 1; renderHome(); });
          tStrip.appendChild(b);
        })(topics[k]);
      }
    } else {
      tStrip.classList.add("hidden");
    }

    var filtered = S.homeTopic
      ? rawItems.filter(function (it) { return (it.tags || []).indexOf(S.homeTopic) >= 0; })
      : rawItems;

    var listEl = $("home-feed-list");
    var pagerEl = $("home-feed-pager");
    clearEl(listEl);
    if (pagerEl) clearEl(pagerEl);
    if (filtered.length === 0) {
      var emp = el("div", "empty-state");
      if (S.homeTab === "saved") {
        emp.appendChild(el("h3", "", "Your reading list is empty"));
        emp.appendChild(el("p", "", "Click Save on any story card or article header to keep it here locally for later."));
        var swB = el("button", "btn-sm btn-sm-solid", "Browse " + host);
        swB.type = "button";
        swB.addEventListener("click", function () { S.homeTab = "server"; S.pages.home = 1; renderHome(); renderGpsBar(false); });
        emp.appendChild(swB);
      } else if (S.homeTab === "following") {
        emp.appendChild(el("h3", "", "Your federated reading feed is ready"));
        emp.appendChild(el("p", "", "Follow writers on " + host + " or paste any https://<server>/@user/blog URL in the sidebar to read and comment across CES."));
        var swBtn = el("button", "btn-sm btn-sm-solid", "Browse " + host);
        swBtn.type = "button";
        swBtn.addEventListener("click", function () { S.homeTab = "server"; S.pages.home = 1; renderHome(); renderGpsBar(false); });
        emp.appendChild(swBtn);
      } else if (!S.own.resolved && S.own.error) {
        emp.appendChild(el("h3", "", "Couldn't reach " + host));
        emp.appendChild(el("p", "", S.own.error));
        var rb = el("button", "btn-sm btn-sm-solid", "Retry connection");
        rb.type = "button";
        rb.addEventListener("click", refreshOwnState);
        emp.appendChild(rb);
      } else {
        emp.appendChild(el("h3", "", "Publish the first story on " + host));
        emp.appendChild(el("p", "", "Your blog runs as a sovereign CES micro-service with a real HTTPS coordinate and self-funded reader responses."));
        var wrBtn = el("button", "btn-publish", "Write a story");
        wrBtn.type = "button";
        wrBtn.addEventListener("click", function () { startNewDraft(); });
        emp.appendChild(wrBtn);
      }
      listEl.appendChild(emp);
    } else {
      var pg = renderPager(pagerEl, filtered.length, HOME_PAGE_SIZE, S.pages.home, function (np) {
        S.pages.home = np;
        renderHome();
      });
      S.pages.home = pg.page;
      for (var m = pg.start; m < pg.end; m++) listEl.appendChild(renderFeedCard(filtered[m]));
    }

    /* Right Rail: Your Publication Card */
    renderIdenticon($("rail-my-avatar"), S.identity.pubkey);
    $("rail-my-title").textContent = (S.own.meta && S.own.meta.title) || "Your Blog";
    var myEp = ownServerEp();
    var myHost = ownServerHost();
    var vh = verifiedHandleForEp(myEp);
    var handleStr = vh ? ("@" + vh + "@" + myHost) : ("No @handle on " + myHost);
    $("rail-my-handle").textContent = handleStr;
    $("rail-my-handle").title = handleStr;

    var myLive = myLiveBlogUrl();
    var myUrlEl = $("rail-my-url");
    myUrlEl.textContent = myLive ? shortDisplayUrl(myLive) : (S.own.initialized ? "Deployed on " + myHost : "Deploys automatically on first story");
    myUrlEl.title = myLive || "";
    var railCp = $("btn-rail-copy-url");
    railCp.classList.toggle("hidden", !myLive);
    railCp.dataset.url = myLive;

    $("rail-vanity-tip").classList.toggle("hidden", !isAutoHandle(vh));

    var statsEl = $("rail-my-stats");
    clearEl(statsEl);
    var pCnt = (S.own.posts || []).length;
    var dCnt = (S.local.drafts || []).length;
    statsEl.appendChild(el("span", "", pCnt + (pCnt === 1 ? " story" : " stories")));
    if (dCnt > 0) statsEl.appendChild(el("span", "", "· " + dCnt + (dCnt === 1 ? " draft" : " drafts")));
    if (S.own.initialized && S.own.min_ttl_s !== undefined && S.own.min_ttl_s !== null && S.own.min_ttl_s >= 0) {
      statsEl.appendChild(el("span", "", "· " + fmtHorizon(S.own.min_ttl_s)));
    }

    /* Right Rail: Directory Writers on Active Server (List mine ONLY on your blog's host server!) */
    var myListed = false;
    for (var d = 0; d < (S.dirBlogs || []).length; d++) {
      if (S.dirBlogs[d] && S.dirBlogs[d].owner === S.identity.pubkey) { myListed = true; break; }
    }
    var ownOnThisServer = S.own.initialized && (!S.activeEp || !S.own.ep || S.own.ep === S.activeEp);
    $("btn-rail-announce").classList.toggle("hidden", !(ownOnThisServer && !myListed));

    var dirEl = $("rail-dir-list");
    clearEl(dirEl);
    if (S.dirError) {
      dirEl.appendChild(el("div", "muted-empty", "Directory unavailable on " + host + ": " + S.dirError));
    } else if ((S.dirBlogs || []).length === 0) {
      dirEl.appendChild(el("div", "muted-empty", "No public blogs listed on " + host + " yet."));
    } else {
      for (var w = 0; w < S.dirBlogs.length; w++) {
        (function (b) {
          if (!b) return;
          var row = el("div", "writer-row");
          var left = el("div", "writer-row-left");
          left.appendChild(makeAvatar("avatar-sm", b.owner || b.handle));
          var info = el("div", "writer-row-info");
          info.appendChild(el("div", "writer-row-title", b.title || b.handle || "Blog"));
          var pCount = Number(b.posts || 0);
          var subTxt = (b.handle ? ("@" + b.handle) : String(b.owner || "").slice(0, 10)) + " · " + pCount + (pCount === 1 ? " story" : " stories");
          info.appendChild(el("div", "writer-row-sub", subTxt));
          left.appendChild(info);
          var target = b.owner ? ("/h/" + b.owner + "/blog") : ("@" + b.handle + "@" + S.activeEp + "/blog");
          left.addEventListener("click", function () {
            if (b.owner === S.identity.pubkey && (!S.own.ep || S.activeEp === S.own.ep)) openOwnBlog();
            else visitBlog(target, S.activeEp, "");
          });
          row.appendChild(left);
          if (b.owner !== S.identity.pubkey) {
            var fol = isFollowing(b.owner || target);
            var fBtn = el("button", "btn-sm" + (fol ? " btn-sm-following" : ""), fol ? "Following" : "Follow");
            fBtn.type = "button";
            fBtn.addEventListener("click", function () {
              toggleFollow({ target: target, endpoint: S.activeEp, gateway: S.activeGateway, host: host, handle: b.handle, owner: b.owner, title: b.title, accent: b.accent });
            });
            row.appendChild(fBtn);
          } else {
            row.appendChild(el("span", "feed-yours-pill", "You"));
          }
          dirEl.appendChild(row);
        })(S.dirBlogs[w]);
      }
    }

    /* Right Rail: Following */
    var folList = S.local.following || [];
    $("rail-follow-count").textContent = String(folList.length);
    var folEl = $("rail-follow-list");
    clearEl(folEl);
    if (folList.length === 0) {
      folEl.appendChild(el("div", "muted-empty", "Follow any blog to pin it across servers."));
    } else {
      for (var f = 0; f < folList.length; f++) {
        (function (fb) {
          var row = el("div", "writer-row");
          var left = el("div", "writer-row-left");
          left.appendChild(makeAvatar("avatar-sm", fb.owner || fb.handle || fb.target));
          var info = el("div", "writer-row-info");
          info.appendChild(el("div", "writer-row-title", fb.title || fb.handle || fb.target));
          var fSubParts = [];
          if (fb.handle) fSubParts.push("@" + fb.handle);
          if (fb.host) fSubParts.push(fb.host);
          info.appendChild(el("div", "writer-row-sub", fSubParts.join(" · ")));
          left.appendChild(info);
          left.addEventListener("click", function () { visitBlog(fb.target, fb.endpoint || "", ""); });
          row.appendChild(left);
          var uBtn = el("button", "btn-text-sm", "×");
          uBtn.type = "button";
          uBtn.title = "Unfollow";
          uBtn.addEventListener("click", function () { toggleFollow(fb); });
          row.appendChild(uBtn);
          folEl.appendChild(row);
        })(folList[f]);
      }
    }
  }

  /* ---- PLACE 2: STORIES WORKSPACE (/me/stories) ---- */
  function renderStories() {
    var pubLine = $("stories-pub-line");
    clearEl(pubLine);
    var myLive = myLiveBlogUrl();
    pubLine.appendChild(el("strong", "", (S.own.meta && S.own.meta.title) || "My Notes"));
    if (myLive) {
      var urlBtn = el("button", "story-row-slug", shortDisplayUrl(myLive));
      urlBtn.type = "button";
      urlBtn.title = "Copy " + myLive;
      urlBtn.addEventListener("click", function () { copyText(myLive, "Copied blog URL"); });
      pubLine.appendChild(urlBtn);
    }
    if (S.own.initialized && S.own.min_ttl_s !== undefined && S.own.min_ttl_s !== null && S.own.min_ttl_s >= 0) {
      pubLine.appendChild(makeTtlPill(S.own.min_ttl_s, 30, true));
    }

    renderEconStrip($("stories-econ-strip"), false);

    $("stories-upgrade-banner").classList.toggle("hidden", !(S.own.initialized && S.own.needs_upgrade));
    if (S.own.bundled_version) $("upgrade-banner-title").textContent = "Blog engine v" + S.own.bundled_version + " available";
    if (S.own.meta && S.own.meta.version) $("upgrade-cur-ver").textContent = S.own.meta.version;

    var vh = verifiedHandleForEp(ownServerEp());
    $("stories-claim-banner").classList.toggle("hidden", !!vh || !S.identity.pubkey);
    $("claim-banner-host").textContent = ownServerHost();

    var posts = S.own.posts || [];
    var drafts = S.local.drafts || [];
    var media = S.local.media || [];
    $("cnt-published").textContent = String(posts.length);
    $("cnt-drafts").textContent = String(drafts.length);
    $("cnt-media").textContent = String(media.length);

    $("stab-published").classList.toggle("active", S.storiesTab === "published");
    $("stab-drafts").classList.toggle("active", S.storiesTab === "drafts");
    $("stab-media").classList.toggle("active", S.storiesTab === "media");

    $("stories-pane-published").classList.toggle("hidden", S.storiesTab !== "published");
    $("stories-pane-drafts").classList.toggle("hidden", S.storiesTab !== "drafts");
    $("stories-pane-media").classList.toggle("hidden", S.storiesTab !== "media");

    var q = ($("stories-search").value || "").toLowerCase().trim();

    if (S.storiesTab === "published") {
      var box = $("stories-pane-published");
      clearEl(box);
      if (!S.own.resolved && S.own.error) {
        var ebox = el("div", "empty-state");
        ebox.appendChild(el("h3", "", "Could not load published stories"));
        ebox.appendChild(el("p", "", S.own.error));
        var rbtn = el("button", "btn-sm btn-sm-solid", "Retry");
        rbtn.type = "button";
        rbtn.addEventListener("click", refreshOwnState);
        ebox.appendChild(rbtn);
        box.appendChild(ebox);
        return;
      }
      var filt = posts.filter(function (p) {
        if (!q) return true;
        return ((p.title || "") + " " + (p.slug || "") + " " + (p.tags || []).join(" ")).toLowerCase().indexOf(q) >= 0;
      });
      if (filt.length === 0) {
        var emp = el("div", "empty-state");
        emp.appendChild(el("h3", "", posts.length ? "No published stories match your filter" : "No published stories yet"));
        emp.appendChild(el("p", "", posts.length ? "Try clearing your search filter." : "Write your first story and publish it to CES."));
        if (!posts.length) {
          var wb = el("button", "btn-publish", "Write a story");
          wb.type = "button";
          wb.addEventListener("click", startNewDraft);
          emp.appendChild(wb);
        }
        box.appendChild(emp);
      } else {
        var pubPagerBox = el("div", "");
        var pubPg = renderPager(pubPagerBox, filt.length, STORIES_PAGE_SIZE, S.pages.storiesPub, function (np) {
          S.pages.storiesPub = np;
          renderStories();
        });
        S.pages.storiesPub = pubPg.page;
        for (var i = pubPg.start; i < pubPg.end; i++) {
          (function (p) {
            var row = el("div", "story-row");
            var main = el("div", "story-row-main");
            var postUrl = myLive ? joinUrl(myLive, p.slug) : "";
            var h = el("h3", "story-row-title");
            var a = document.createElement("a");
            a.href = postUrl || ("#" + p.slug);
            a.textContent = p.title || p.slug;
            a.addEventListener("click", function (ev) { ev.preventDefault(); openOwnArticle(p.slug); });
            h.appendChild(a);
            main.appendChild(h);
            if (p.summary) main.appendChild(el("p", "story-row-excerpt", p.summary));
            var meta = el("div", "story-row-meta");
            var hasUnpub = drafts.some(function (dr) { return dr.editing_slug === p.slug; });
            if (hasUnpub) meta.appendChild(el("span", "draft-edit-pill", "Unpublished edits"));
            if (p.pinned) meta.appendChild(el("span", "pinned-badge", "Pinned"));
            if (p.unlisted) meta.appendChild(el("span", "unlisted-badge", "Unlisted"));
            if (p.is_page) meta.appendChild(el("span", "page-badge", "Page"));
            if (p.scheduled) meta.appendChild(el("span", "scheduled-badge", "Scheduled " + fmtDate(p.publish_at)));
            var sl = el("button", "story-row-slug", "/" + p.slug);
            sl.type = "button";
            sl.title = postUrl ? ("Copy " + postUrl) : p.slug;
            sl.addEventListener("click", function () { copyText(postUrl || ("/" + p.slug), "Copied link"); });
            meta.appendChild(sl);
            if (p.price_raw > 0) meta.appendChild(el("span", "price-badge", fmtRawCompact(p.price_raw)));
            if (p.published_s) meta.appendChild(el("span", "", fmtDate(p.published_s)));
            if (p.reading_min) meta.appendChild(el("span", "", "· " + p.reading_min + " min read"));
            if (Number(p.views) > 0) {
              meta.appendChild(el("span", "", "· " + p.views + (Number(p.views) === 1 ? " read" : " reads")));
            }
            if (typeof p.comment_count === "number") {
              meta.appendChild(el("span", "", "· " + p.comment_count + (p.comment_count === 1 ? " response" : " responses")));
            }
            if (p.ttl_s !== undefined && p.ttl_s !== null && p.ttl_s >= 0) meta.appendChild(makeTtlPill(p.ttl_s, 30, true));
            main.appendChild(meta);
            row.appendChild(main);

            var acts = el("div", "story-row-actions");
            var editB = el("button", "btn-sm btn-sm-solid", hasUnpub ? "Resume edits" : "Edit");
            editB.type = "button";
            editB.addEventListener("click", function () { openEditOwnPost(p.slug); });
            acts.appendChild(editB);

            var readB = el("button", "btn-sm", "Read");
            readB.type = "button";
            readB.addEventListener("click", function () { openOwnArticle(p.slug); });
            acts.appendChild(readB);

            var expB = el("button", "btn-sm", ".md");
            expB.type = "button";
            expB.title = "Export story as Markdown (.md)";
            expB.addEventListener("click", function () {
              shimu.call("own.post.get", { slug: p.slug }).then(function (r) {
                if (r && r.post) exportStoryMarkdown(r.post);
              }, function (err) { toast("Export failed: " + cleanErrMsg(err), "error"); });
            });
            acts.appendChild(expB);

            if (postUrl) {
              var cpB = el("button", "btn-sm", "Copy URL");
              cpB.type = "button";
              cpB.addEventListener("click", function () { copyText(postUrl, "Copied story URL"); });
              acts.appendChild(cpB);

              var lvB = el("button", "btn-sm", "Web ↗");
              lvB.type = "button";
              lvB.addEventListener("click", function () { shimu.open(postUrl).catch(function () {}); });
              acts.appendChild(lvB);
            }

            if (S.confirmDeleteSlug === p.slug) {
              var yB = el("button", "btn-danger-solid", "Confirm delete");
              yB.type = "button";
              yB.addEventListener("click", function () { deleteOwnPost(p.slug); });
              var nB = el("button", "btn-sm", "Cancel");
              nB.type = "button";
              nB.addEventListener("click", function () { S.confirmDeleteSlug = ""; renderStories(); });
              acts.appendChild(yB);
              acts.appendChild(nB);
            } else {
              var dB = el("button", "btn-danger", "Delete");
              dB.type = "button";
              dB.addEventListener("click", function () { S.confirmDeleteSlug = p.slug; renderStories(); });
              acts.appendChild(dB);
            }

            row.appendChild(acts);
            box.appendChild(row);
          })(filt[i]);
        }
        if (pubPagerBox.childNodes.length) box.appendChild(pubPagerBox);
      }
    } else if (S.storiesTab === "drafts") {
      var dBox = $("stories-pane-drafts");
      clearEl(dBox);
      var dFilt = drafts.filter(function (dr) {
        if (!q) return true;
        return ((dr.title || "") + " " + (dr.body_md || "")).toLowerCase().indexOf(q) >= 0;
      });
      if (dFilt.length === 0) {
        var demp = el("div", "empty-state");
        demp.appendChild(el("h3", "", "No local drafts"));
        demp.appendChild(el("p", "", "Drafts and unpublished edits auto-save locally to disk as you write."));
        var dwb = el("button", "btn-publish", "Start a draft");
        dwb.type = "button";
        dwb.addEventListener("click", startNewDraft);
        demp.appendChild(dwb);
        dBox.appendChild(demp);
      } else {
        var drPagerBox = el("div", "");
        var drPg = renderPager(drPagerBox, dFilt.length, STORIES_PAGE_SIZE, S.pages.storiesDrafts, function (np) {
          S.pages.storiesDrafts = np;
          renderStories();
        });
        S.pages.storiesDrafts = drPg.page;
        for (var di = drPg.start; di < drPg.end; di++) {
          (function (dr) {
            var row = el("div", "story-row");
            var main = el("div", "story-row-main");
            var h = el("h3", "story-row-title");
            var da = document.createElement("a");
            da.href = "#/write/" + encodeURIComponent(dr.id);
            da.textContent = dr.title || "Untitled draft";
            da.addEventListener("click", function (ev) {
              ev.preventDefault();
              if (dr.editing_slug) openEditOwnPost(dr.editing_slug);
              else openLocalDraft(dr.id);
            });
            h.appendChild(da);
            main.appendChild(h);
            var ex = String(dr.body_md || "").trim().replace(/\s+/g, " ").slice(0, 160);
            if (ex) main.appendChild(el("p", "story-row-excerpt", ex));
            var words = String(dr.body_md || "").trim() ? String(dr.body_md).trim().split(/\s+/).length : 0;
            var meta = el("div", "story-row-meta");
            if (dr.editing_slug) meta.appendChild(el("span", "draft-edit-pill", "Edits to /" + dr.editing_slug));
            meta.appendChild(el("span", "", words + " words"));
            if (dr.updated_ms) meta.appendChild(el("span", "", "· Saved " + fmtRelMs(dr.updated_ms)));
            main.appendChild(meta);
            row.appendChild(main);

            var acts = el("div", "story-row-actions");
            var ed = el("button", "btn-sm btn-sm-solid", "Continue editing");
            ed.type = "button";
            ed.addEventListener("click", function () {
              if (dr.editing_slug) openEditOwnPost(dr.editing_slug);
              else openLocalDraft(dr.id);
            });
            acts.appendChild(ed);

            var expD = el("button", "btn-sm", ".md");
            expD.type = "button";
            expD.title = "Export draft as Markdown (.md)";
            expD.addEventListener("click", function () { exportStoryMarkdown(dr); });
            acts.appendChild(expD);

            if (S.confirmDeleteDraftId === dr.id) {
              var dy = el("button", "btn-danger-solid", "Confirm");
              dy.type = "button";
              dy.addEventListener("click", function () {
                S.local.drafts = (S.local.drafts || []).filter(function (x) { return x.id !== dr.id; });
                S.confirmDeleteDraftId = "";
                saveStateNow();
                renderStories();
                renderIdentityChrome();
                toast("Draft deleted.", "info");
              });
              var dn = el("button", "btn-sm", "Cancel");
              dn.type = "button";
              dn.addEventListener("click", function () { S.confirmDeleteDraftId = ""; renderStories(); });
              acts.appendChild(dy);
              acts.appendChild(dn);
            } else {
              var rm = el("button", "btn-danger", "Delete");
              rm.type = "button";
              rm.addEventListener("click", function () { S.confirmDeleteDraftId = dr.id; renderStories(); });
              acts.appendChild(rm);
            }
            row.appendChild(acts);
            dBox.appendChild(row);
          })(dFilt[di]);
        }
        if (drPagerBox.childNodes.length) dBox.appendChild(drPagerBox);
      }
    } else if (S.storiesTab === "media") {
      var grid = $("media-grid");
      var mPager = $("stories-media-pager");
      clearEl(grid);
      if (mPager) clearEl(mPager);
      if (media.length === 0) {
        grid.appendChild(el("div", "muted-empty", "No uploaded media yet. Upload here or paste/drop any image onto your story paper."));
      } else {
        var mPg = renderPager(mPager, media.length, MEDIA_PAGE_SIZE, S.pages.storiesMedia, function (np) {
          S.pages.storiesMedia = np;
          renderStories();
        });
        S.pages.storiesMedia = mPg.page;
        for (var mi = mPg.start; mi < mPg.end; mi++) {
          (function (m) {
            var mKey = m.url || m.rel_path || m.remote || m.name || String(mi);
            var card = el("div", "media-card");
            /* Prefer active-session previewMap or canonical gateway URL (persists across restarts!) */
            var src = safeImgSrc(S.previewMap[m.url] || m.url || m.preview_src);
            var isImg = !!(src && /\.(png|jpe?g|gif|webp)$/i.test(m.name || ""));
            var subTxt = fmtBytes(m.size) + (m.uploaded_ms ? (" · " + fmtRelMs(m.uploaded_ms)) : "");
            if (isImg) {
              var thBtn = document.createElement("button");
              thBtn.type = "button";
              thBtn.className = "media-thumb media-thumb-btn";
              thBtn.title = "View full image";
              var im = document.createElement("img");
              im.src = src;
              im.alt = m.name || "image";
              im.loading = "lazy";
              im.addEventListener("error", function () {
                clearEl(thBtn);
                thBtn.classList.remove("media-thumb-btn");
                thBtn.appendChild(el("span", "media-thumb-file", m.name || "image"));
              });
              thBtn.appendChild(im);
              thBtn.addEventListener("click", function () {
                openImageLightbox({
                  src: src,
                  name: m.name || "image",
                  sub: subTxt,
                  url: m.url || m.remote || "",
                  snippet: m.snippet || "",
                  media: m
                });
              });
              card.appendChild(thBtn);
            } else {
              var th = el("div", "media-thumb");
              th.appendChild(el("span", "media-thumb-file", m.name || "file"));
              card.appendChild(th);
            }
            var info = el("div", "media-info");
            info.appendChild(el("div", "media-name", m.name || "asset"));
            info.appendChild(el("div", "media-sub", subTxt));
            var acts = el("div", "media-acts");
            if (S.confirmDeleteMediaKey === mKey) {
              var cWrap = el("div", "media-del-confirm");
              var dy = el("button", "btn-danger-solid", "Confirm");
              dy.type = "button";
              dy.addEventListener("click", function () { deleteOwnMedia(m); });
              var dn = el("button", "btn-sm", "Cancel");
              dn.type = "button";
              dn.addEventListener("click", function () { S.confirmDeleteMediaKey = ""; renderStories(); });
              cWrap.appendChild(dy);
              cWrap.appendChild(dn);
              acts.appendChild(cWrap);
            } else {
              var cm = el("button", "btn-sm", "Markdown");
              cm.type = "button";
              cm.title = "Copy Markdown snippet";
              cm.addEventListener("click", function () { copyText(m.snippet || m.url, "Copied Markdown"); });
              var cu = el("button", "btn-sm", "URL");
              cu.type = "button";
              cu.title = "Copy image URL";
              cu.addEventListener("click", function () { copyText(m.url || m.remote, "Copied media URL"); });
              var rm = el("button", "btn-danger", "Delete");
              rm.type = "button";
              rm.title = "Delete from CES";
              rm.addEventListener("click", function () { S.confirmDeleteMediaKey = mKey; renderStories(); });
              acts.appendChild(cm);
              acts.appendChild(cu);
              acts.appendChild(rm);
            }
            info.appendChild(acts);
            card.appendChild(info);
            grid.appendChild(card);
          })(media[mi]);
        }
      }
    }
  }

  /* ---- PLACE 3: UNIFIED READER ---- */
  function renderRead() {
    var rb = S.readBlog;
    if (!rb) return;
    var showNotFound = !!S.readNotFoundSlug;
    var showArticle = !showNotFound && !!(S.readArticle && S.readArticle.post);
    $("read-not-found").classList.toggle("hidden", !showNotFound);
    $("read-blog-index").classList.toggle("hidden", showNotFound || showArticle);
    $("read-article-wrap").classList.toggle("hidden", !showArticle);

    if (showNotFound) {
      $("not-found-title").textContent = "Story not found: /" + S.readNotFoundSlug;
      $("not-found-sub").textContent = "That story was not found on " + ((rb.meta && rb.meta.title) || rb.handle || "this blog") + ".";
    } else if (!showArticle) {
      renderReadBlogIndex(rb);
    } else {
      renderReadArticle(rb, S.readArticle);
    }
  }

  function renderReadBlogIndex(rb) {
    var mh = $("read-masthead");
    clearEl(mh);
    var m = rb.meta || {};
    var row = el("div", "masthead-row");
    var who = el("div", "masthead-who");
    who.appendChild(makeAvatar("avatar-lg", rb.owner || rb.handle || m.title));
    var tx = el("div", "");
    tx.appendChild(el("h1", "masthead-title", m.title || "Blog"));
    if (m.subtitle) tx.appendChild(el("p", "masthead-sub", m.subtitle));
    var coord = el("div", "masthead-coord");
    if (rb.handle) coord.appendChild(el("span", "", "@" + rb.handle + (rb.host ? ("@" + rb.host) : "")));
    else if (rb.host) coord.appendChild(el("span", "", rb.host));
    if (rb.owner) coord.appendChild(el("span", "", "· " + rb.owner.slice(0, 12) + "…"));
    var allEntries = rb.posts || [];
    var staticPages = allEntries.filter(function (p) { return !!p.is_page && !p.unlisted; });
    staticPages.sort(function (a, b) {
      var pa = Number(a.published_s) || 0, pb = Number(b.published_s) || 0;
      if (pa !== pb) return pa - pb;
      return String(a.slug || "").localeCompare(String(b.slug || ""));
    });
    var posts = allEntries.filter(function (p) { return !p.is_page && (!p.unlisted || rb.is_own); });
    var rbPostCount = posts.length;
    coord.appendChild(el("span", "", "· " + rbPostCount + (rbPostCount === 1 ? " story" : " stories") +
      (staticPages.length > 0 ? (" · " + staticPages.length + (staticPages.length === 1 ? " page" : " pages")) : "")));
    tx.appendChild(coord);
    who.appendChild(tx);
    row.appendChild(who);

    var acts = el("div", "masthead-actions");
    if (rb.is_own) {
      var wb = el("button", "btn-publish btn-sm-pill", "Write a story");
      wb.type = "button";
      wb.addEventListener("click", startNewDraft);
      acts.appendChild(wb);
      var sb = el("button", "btn-sm", "Manage stories");
      sb.type = "button";
      sb.addEventListener("click", function () { navSeq++; showPlace("stories"); });
      acts.appendChild(sb);
      var stB = el("button", "btn-sm", "Settings");
      stB.type = "button";
      stB.addEventListener("click", function () { openSettingsModal(false); });
      acts.appendChild(stB);
    } else {
      var fol = isFollowing(rb.owner || rb.web_url || rb.target);
      var fb = el("button", "btn-sm" + (fol ? " btn-sm-following" : " btn-sm-solid"), fol ? "Following" : "Follow");
      fb.type = "button";
      fb.addEventListener("click", function () { toggleFollow(rb); });
      acts.appendChild(fb);
    }
    var copyU = rb.is_own ? myLiveBlogUrl() : rb.web_url;
    if (copyU) {
      var cp = el("button", "btn-sm", "Copy URL");
      cp.type = "button";
      cp.addEventListener("click", function () { copyText(copyU, "Copied blog URL"); });
      acts.appendChild(cp);
    }
    row.appendChild(acts);
    mh.appendChild(row);

    var pagesNav = $("read-pages-nav");
    if (pagesNav) {
      clearEl(pagesNav);
      if (staticPages.length > 0) {
        pagesNav.classList.remove("hidden");
        var artBtn = el("button", "read-page-link active", "Articles");
        artBtn.type = "button";
        artBtn.addEventListener("click", function () { S.readTag = ""; S.pages.readPosts = 1; renderRead(); });
        pagesNav.appendChild(artBtn);
        for (var spi = 0; spi < Math.min(8, staticPages.length); spi++) {
          (function (pg) {
            var pb = el("button", "read-page-link", pg.title || pg.slug);
            pb.type = "button";
            pb.addEventListener("click", function () { openArticleInReadBlog(pg.slug); });
            pagesNav.appendChild(pb);
          })(staticPages[spi]);
        }
      } else {
        pagesNav.classList.add("hidden");
      }
    }

    var tagSet = Object.create(null);
    for (var i = 0; i < posts.length; i++) {
      var ts = posts[i].tags || [];
      for (var j = 0; j < ts.length; j++) tagSet[ts[j]] = true;
    }
    var tags = Object.keys(tagSet).sort();
    var tBar = $("read-tags-bar");
    clearEl(tBar);
    if (tags.length > 0) {
      tBar.classList.remove("hidden");
      var allB = el("button", "topic-pill" + (!S.readTag ? " active" : ""), "All");
      allB.type = "button";
      allB.addEventListener("click", function () { S.readTag = ""; S.pages.readPosts = 1; renderRead(); });
      tBar.appendChild(allB);
      for (var k = 0; k < tags.length; k++) {
        (function (tg) {
          var b = el("button", "topic-pill" + (S.readTag === tg ? " active" : ""), "#" + tg);
          b.type = "button";
          b.addEventListener("click", function () { S.readTag = (S.readTag === tg) ? "" : tg; S.pages.readPosts = 1; renderRead(); });
          tBar.appendChild(b);
        })(tags[k]);
      }
    } else {
      tBar.classList.add("hidden");
    }

    var filt = S.readTag ? posts.filter(function (p) { return (p.tags || []).indexOf(S.readTag) >= 0; }) : posts;
    var pList = $("read-posts-list");
    var pPager = $("read-posts-pager");
    clearEl(pList);
    if (pPager) clearEl(pPager);
    if (filt.length === 0) {
      var emp = el("div", "empty-state");
      emp.appendChild(el("h3", "", rb.is_own ? "Your publication has no stories yet" : "No stories published yet"));
      var hintU = myProjectedBlogUrl();
      emp.appendChild(el("p", "", rb.is_own ? ("Write your first story to go live" + (hintU ? (" at " + hintU) : "") + ".") : "Check back later."));
      if (rb.is_own) {
        var b0 = el("button", "btn-publish", "Write your first story");
        b0.type = "button";
        b0.addEventListener("click", startNewDraft);
        emp.appendChild(b0);
      }
      pList.appendChild(emp);
    } else {
      var rPg = renderPager(pPager, filt.length, READ_POSTS_PAGE_SIZE, S.pages.readPosts, function (np) {
        S.pages.readPosts = np;
        renderRead();
      });
      S.pages.readPosts = rPg.page;
      for (var pi = rPg.start; pi < rPg.end; pi++) {
        var p = filt[pi];
        pList.appendChild(renderFeedCard({
          isOwn: rb.is_own,
          owner: rb.owner,
          handle: rb.handle,
          author: displayAuthorName(m.author, rb.handle, rb.owner, "Author"),
          blogTitle: m.title || "Blog",
          accent: m.theme_accent || "amber",
          host: rb.host,
          gateway: rb.gateway,
          endpoint: rb.endpoint,
          target: rb.target,
          web_url: copyU,
          slug: p.slug,
          title: p.title || p.slug,
          summary: p.summary || "",
          cover_url: p.cover_url || "",
          pinned: !!p.pinned,
          tags: p.tags || [],
          published_s: p.published_s || p.updated_s || 0,
          reading_min: p.reading_min || 1,
          price_raw: Number(p.price_raw) || 0,
          comment_count: p.comment_count,
          ttl_s: p.ttl_s
        }));
      }
    }
  }

  function renderReadArticle(rb, art) {
    var post = art.post;
    var m = rb.meta || {};
    $("btn-article-back").textContent = "← " + (m.title || "All stories");

    var oActs = $("article-owner-actions");
    clearEl(oActs);
    var baseU = rb.is_own ? myLiveBlogUrl() : rb.web_url;
    var pUrl = baseU ? joinUrl(baseU, post.slug) : "";
    var isSavedArt = isBookmarked(rb.owner || rb.target, post.slug);
    var saveArtBtn = el("button", "btn-sm" + (isSavedArt ? " btn-save-active" : ""), isSavedArt ? "Saved" : "Save");
    saveArtBtn.type = "button";
    saveArtBtn.id = "btn-article-save";
    saveArtBtn.addEventListener("click", function () {
      toggleBookmark({
        isOwn: rb.is_own,
        owner: rb.owner,
        handle: rb.handle,
        author: displayAuthorName(m.author, rb.handle, rb.owner, "Author"),
        blogTitle: m.title || "Blog",
        accent: m.theme_accent || "amber",
        host: rb.host,
        gateway: rb.gateway,
        endpoint: rb.endpoint,
        target: rb.target,
        web_url: baseU,
        slug: post.slug,
        title: post.title || post.slug,
        summary: post.summary || "",
        cover_url: post.cover_url || "",
        tags: post.tags || [],
        published_s: post.published_s || 0,
        reading_min: post.reading_min || 1,
        price_raw: Number(art.price_raw || post.price_raw) || 0
      });
    });
    oActs.appendChild(saveArtBtn);
    if (rb.is_own) {
      var ed = el("button", "btn-sm btn-sm-solid", "Edit story");
      ed.type = "button";
      ed.addEventListener("click", function () { openEditOwnPost(post.slug); });
      oActs.appendChild(ed);
    } else {
      var fol = isFollowing(rb.owner || rb.web_url || rb.target);
      var fb = el("button", "btn-sm" + (fol ? " btn-sm-following" : ""), fol ? "Following" : "Follow");
      fb.type = "button";
      fb.addEventListener("click", function () { toggleFollow(rb); });
      oActs.appendChild(fb);
    }

    var hdr = $("article-header");
    clearEl(hdr);
    hdr.appendChild(el("h1", "article-h1", post.title || post.slug));

    var by = el("div", "article-byline");
    var byL = el("div", "article-byline-left");
    byL.appendChild(makeAvatar("avatar-md", rb.owner || rb.handle || m.author));
    var byT = el("div", "");
    var aName = el("div", "article-author-name", displayAuthorName(m.author, rb.handle, rb.owner, "Author"));
    aName.addEventListener("click", function () { S.readArticle = null; renderRead(); renderGpsBar(true); });
    byT.appendChild(aName);
    var subParts = [];
    if (rb.handle) subParts.push("@" + rb.handle + (rb.host ? ("@" + rb.host) : ""));
    if (post.is_page) {
      subParts.push("Static page");
      if (post.updated_s) subParts.push("Updated " + fmtDate(post.updated_s));
    } else {
      if (post.pinned) subParts.push("Pinned");
      if (post.unlisted) subParts.push("Unlisted");
      if (post.scheduled) subParts.push("Scheduled " + fmtDate(post.publish_at));
      if (post.published_s) subParts.push(fmtDate(post.published_s));
      if (post.reading_min) subParts.push(post.reading_min + " min read");
      var vCnt = Number(art.views || post.views) || 0;
      if (vCnt > 0) subParts.push(vCnt + (vCnt === 1 ? " read" : " reads"));
    }
    var priceRaw = Number(art.price_raw || post.price_raw) || 0;
    if (priceRaw > 0) subParts.push(art.locked ? ("Pay-per-view · " + fmtRawCompact(priceRaw)) : (rb.is_own ? ("Paid · " + fmtRawCompact(priceRaw)) : ("Unlocked · " + fmtRawCompact(priceRaw))));
    byT.appendChild(el("div", "article-meta-sub", subParts.join(" · ")));
    byL.appendChild(byT);
    by.appendChild(byL);
    hdr.appendChild(by);

    if (Array.isArray(post.tags) && post.tags.length > 0 && !post.is_page) {
      var tgBox = el("div", "article-tags");
      for (var ti = 0; ti < post.tags.length; ti++) {
        (function (tg) {
          var c = el("button", "tag-chip", "#" + tg);
          c.type = "button";
          c.addEventListener("click", function () {
            S.readArticle = null;
            S.readTag = tg;
            S.pages.readPosts = 1;
            renderRead();
            renderGpsBar(true);
          });
          tgBox.appendChild(c);
        })(post.tags[ti]);
      }
      hdr.appendChild(tgBox);
    }

    var bodyEl = $("article-body");
    if (art.locked && priceRaw > 0) {
      renderMarkdown(bodyEl, art.preview_md || post.preview_md || "", rb, pUrl);
      var pw = el("div", "paywall-box");
      var pwHead = el("div", "paywall-box-head");
      pwHead.appendChild(el("span", "paywall-box-title", "Unlock full piece"));
      pwHead.appendChild(el("span", "paywall-box-price", fmtRawCompact(priceRaw)));
      pw.appendChild(pwHead);
      pw.appendChild(el("p", "paywall-box-sub", "Signed by your Shimu wallet. 90% transfers straight to " + (rb.handle ? ("@" + rb.handle) : "the author") + ", 10% funds this story's CES horizon. Permanent unlock for your key."));
      var pwActs = el("div", "paywall-box-acts");
      var uBtn = el("button", "btn-publish", S.inFlight.unlock ? "Unlocking…" : ("Unlock · " + fmtRawCompact(priceRaw)));
      uBtn.type = "button";
      uBtn.id = "btn-article-unlock";
      uBtn.disabled = !!S.inFlight.unlock;
      uBtn.addEventListener("click", function () { unlockArticle(rb, post.slug, priceRaw, false); });
      pwActs.appendChild(uBtn);
      var apLink = el("button", "btn-text-sm", "Auto-unlock settings");
      apLink.type = "button";
      apLink.addEventListener("click", function () { openSettingsModal(false); });
      pwActs.appendChild(apLink);
      pw.appendChild(pwActs);
      bodyEl.appendChild(pw);
    } else {
      renderMarkdown(bodyEl, post.body_md || "", rb, pUrl);
    }
    var heroCov = safeImgSrc(post.cover_url);
    if (heroCov) {
      var covFig = el("figure", "story-cover");
      var covImg = document.createElement("img");
      covImg.src = heroCov;
      covImg.alt = post.title || "";
      covImg.addEventListener("click", function () {
        openImageLightbox({ src: heroCov, name: post.title || "Cover image", sub: "", url: post.cover_url || "" });
      });
      covFig.appendChild(covImg);
      bodyEl.insertBefore(covFig, bodyEl.firstChild);
    }

    /* Backlinks ("Linked from") + Cross-Blog Mentions ("Mentioned across CES") */
    var bls = Array.isArray(art.backlinks) ? art.backlinks : [];
    if (bls.length > 0) {
      var blSec = el("section", "article-graph-sec");
      blSec.appendChild(el("h3", "article-graph-title", "Linked from (" + bls.length + ")"));
      var blRow = el("div", "backlinks-row");
      for (var bli = 0; bli < bls.length; bli++) {
        (function (bitem) {
          var bBtn = el("button", "tag-chip", bitem.title || bitem.slug);
          bBtn.type = "button";
          bBtn.addEventListener("click", function () { openReadPost(rb, bitem.slug); });
          blRow.appendChild(bBtn);
        })(bls[bli]);
      }
      blSec.appendChild(blRow);
      bodyEl.appendChild(blSec);
    }
    var mns = Array.isArray(art.mentions) ? art.mentions : [];
    if (mns.length > 0) {
      var mSec = el("section", "article-graph-sec");
      mSec.appendChild(el("h3", "article-graph-title", "Mentioned across CES (" + mns.length + ")"));
      var mList = el("div", "mentions-cards");
      for (var mni = 0; mni < mns.length; mni++) {
        (function (mn) {
          var card = el("div", "mention-item");
          var mh = el("div", "mention-item-head");
          var mTitle = el("strong", "", mn.from_title || mn.from_slug || "Mention");
          mh.appendChild(mTitle);
          var whoTxt = mn.from_handle ? ("@" + mn.from_handle) : String(mn.from_pub || "").slice(0, 12);
          var mRight = el("span", "mono", whoTxt);
          mh.appendChild(mRight);
          if (mn.from_handle && mn.from_slug) {
            var vBtn = el("button", "btn-text-xs", "Visit");
            vBtn.type = "button";
            vBtn.addEventListener("click", function () { visitBlog("@" + mn.from_handle, rb.endpoint || "", mn.from_slug); });
            mh.appendChild(vBtn);
          }
          if (rb.is_own && mn.id) {
            var dBtn = el("button", "btn-text-xs", "Remove");
            dBtn.type = "button";
            dBtn.addEventListener("click", async function () {
              try {
                await shimu.call("own.mention.delete", { slug: post.slug, id: mn.id });
                art.mentions = (art.mentions || []).filter(function (x) { return x.id !== mn.id; });
                renderRead();
                toast("Removed mention", "ok");
              } catch (e) { toast(cleanErrMsg(e), "error"); }
            });
            mh.appendChild(dBtn);
          }
          card.appendChild(mh);
          if (mn.excerpt) card.appendChild(el("p", "mention-item-excerpt", mn.excerpt));
          mList.appendChild(card);
        })(mns[mni]);
      }
      mSec.appendChild(mList);
      bodyEl.appendChild(mSec);
    }

    var col = $("article-colophon");
    clearEl(col);
    var curTtl = (art.post_ttl_s !== undefined && art.post_ttl_s !== null) ? Number(art.post_ttl_s) : null;
    var rowMain = el("div", "colophon-main");
    var leftMeta = el("div", "colophon-left");
    var horizonText = (curTtl !== null && !isNaN(curTtl)) ? fmtHorizon(curTtl) : "Hosted on CES";
    var horizonEl = el("span", "colophon-horizon" + (curTtl !== null && curTtl >= 0 && curTtl < 2 * 86400 ? " warn" : ""), horizonText);
    if (curTtl !== null && curTtl > 0) horizonEl.title = fmtTtl(curTtl) + " remaining on CES";
    leftMeta.appendChild(horizonEl);
    var th = S.articleThermal;
    if (th && th.slug === post.slug && (!th.owner || !rb.owner || th.owner === rb.owner)) {
      leftMeta.appendChild(el("span", "meta-sep", " · "));
      leftMeta.appendChild(buildThermalLine(th.temp, th.burn_per_day, th.burned_total));
    }
    rowMain.appendChild(leftMeta);

    var cActs = el("div", "colophon-actions");
    var toggleTray = function (which) {
      S.articleTray = (S.articleTray === which) ? "" : which;
      renderRead();
    };
    if (rb.owner) {
      var burnTog = el("button", "btn-keep-toggle" + (S.articleTray === "burn" ? " active" : ""), S.articleTray === "burn" ? "Close" : "Burn");
      burnTog.type = "button";
      burnTog.id = "btn-article-burn-toggle";
      burnTog.title = "Burn fuel to heat this story on the server front page";
      burnTog.addEventListener("click", function () { toggleTray("burn"); });
      cActs.appendChild(burnTog);
    }
    if (!rb.is_own) {
      var tipTog = el("button", "btn-keep-toggle" + (S.articleTray === "tip" ? " active" : ""), S.articleTray === "tip" ? "Close" : "Tip");
      tipTog.type = "button";
      tipTog.id = "btn-article-tip-toggle";
      tipTog.title = "Send fuel directly to the author's wallet";
      tipTog.addEventListener("click", function () { toggleTray("tip"); });
      cActs.appendChild(tipTog);
    }
    var keepToggle = el("button", "btn-keep-toggle" + (S.articleTray === "keep" ? " active" : ""), S.articleTray === "keep" ? "Close" : "Keep alive");
    keepToggle.type = "button";
    keepToggle.id = "btn-article-keep-toggle";
    keepToggle.addEventListener("click", function () { toggleTray("keep"); });
    cActs.appendChild(keepToggle);
    if (!art.locked) {
      var expArtBtn = el("button", "btn-text-xs", "Export .md");
      expArtBtn.type = "button";
      expArtBtn.title = "Download as Markdown with YAML frontmatter";
      expArtBtn.addEventListener("click", function () { exportStoryMarkdown(post); });
      cActs.appendChild(expArtBtn);
    }
    if (pUrl) {
      var colCp = el("button", "btn-text-xs", "Copy link");
      colCp.type = "button";
      colCp.addEventListener("click", function () { copyText(pUrl, "Copied story URL"); });
      cActs.appendChild(colCp);
    }
    rowMain.appendChild(cActs);
    col.appendChild(rowMain);

    if (S.articleTray === "burn" && rb.owner) {
      var bTray = el("div", "patron-tray");
      bTray.appendChild(el("p", "patron-lead", "Burn fuel irreversibly into the server directory to heat this story on Hot. Heat cools by half every 24h; total fuel burned stays forever."));
      var bGrid = el("div", "patron-presets");
      var bKey = rb.owner + ":" + post.slug;
      var bBusy = !!S.inFlight.burn[bKey];
      var bItem = {
        owner: rb.owner, slug: post.slug, title: post.title || post.slug,
        summary: post.summary || "", tags: post.tags || [], published_s: post.published_s || 0,
        reading_min: post.reading_min || 1, price_raw: priceRaw,
        handle: rb.handle || "", author: m.author || "", blogTitle: m.title || "",
        accent: m.theme_accent || "amber", endpoint: rb.endpoint || S.activeEp
      };
      var bPresets = [
        { label: "Warm", amt: 10000000 },
        { label: "Heat", amt: 50000000 },
        { label: "Blaze", amt: 250000000 }
      ];
      for (var bpi = 0; bpi < bPresets.length; bpi++) {
        (function (bp) {
          var b = el("button", "patron-preset");
          b.type = "button";
          b.disabled = bBusy;
          b.appendChild(el("span", "patron-preset-horizon", bp.label));
          b.appendChild(el("span", "patron-preset-cost", fmtRawCompact(bp.amt)));
          b.addEventListener("click", function () { burnStoryFuel(bItem, bp.amt); });
          bGrid.appendChild(b);
        })(bPresets[bpi]);
      }
      bTray.appendChild(bGrid);
      col.appendChild(bTray);
    } else if (S.articleTray === "tip" && !rb.is_own) {
      var tTray = el("div", "patron-tray");
      tTray.appendChild(el("p", "patron-lead", "Send fuel straight to " + (rb.handle ? ("@" + rb.handle) : "the author") + "'s personal wallet on CES."));
      var tGrid = el("div", "patron-presets");
      var tPresets = [
        { label: "Coffee", amt: 10000000 },
        { label: "Patron", amt: 50000000 },
        { label: "Sponsor", amt: 250000000 }
      ];
      for (var tpi = 0; tpi < tPresets.length; tpi++) {
        (function (tp) {
          var b = el("button", "patron-preset");
          b.type = "button";
          b.disabled = !!S.inFlight.tip;
          b.appendChild(el("span", "patron-preset-horizon", tp.label));
          b.appendChild(el("span", "patron-preset-cost", fmtRawCompact(tp.amt)));
          b.addEventListener("click", function () { tipAuthor(rb, post.slug, tp.amt); });
          tGrid.appendChild(b);
        })(tPresets[tpi]);
      }
      tTray.appendChild(tGrid);
      col.appendChild(tTray);
    } else if (S.articleTray === "keep") {
      var tray = el("div", "patron-tray");
      tray.id = "article-patron-tray";
      tray.appendChild(el("p", "patron-lead", "Time on CES is patronage. Anyone can extend this piece's horizon."));

      var storedBytes = (art.post_size && art.post_size > 0) ? Number(art.post_size) : estimateStoredBytes(post);
      var ratePerDay = storedBytes * 1500;
      var baseTtlS = (curTtl !== null && curTtl > 0) ? curTtl : 0;
      var maxAvail = (typeof S.identity.budget_remaining === "number" && S.identity.budget_remaining > 0)
        ? Math.max(0, S.identity.budget_remaining - 2000000)
        : 200000000;
      var kpKey = (rb.target || "blog") + ":" + post.slug;
      var kpBusy = !!S.inFlight.keepPost[kpKey];

      var wantDays = [30, 90, 365];
      var presetDefs = [];
      var seenAmts = Object.create(null);
      for (var wi = 0; wi < wantDays.length; wi++) {
        var dTarget = wantDays[wi];
        var rawNeed = roundRawStep(ratePerDay * dTarget);
        if (rawNeed > maxAvail && maxAvail >= 2000000) {
          rawNeed = Math.floor(maxAvail / 1000000) * 1000000;
        }
        if (rawNeed < 1000000) rawNeed = 1000000;
        if (seenAmts[rawNeed]) continue;
        seenAmts[rawNeed] = true;
        var addSec = Math.floor((rawNeed / ratePerDay) * 86400);
        presetDefs.push({ raw: rawNeed, addSec: addSec, totalSec: baseTtlS + addSec });
      }
      if (presetDefs.length < 3) {
        var fallbacks = [10000000, 30000000, 100000000];
        for (var fbi = 0; fbi < fallbacks.length && presetDefs.length < 3; fbi++) {
          var fbAmt = fallbacks[fbi];
          if (fbAmt > maxAvail && maxAvail >= 2000000) continue;
          if (seenAmts[fbAmt]) continue;
          seenAmts[fbAmt] = true;
          var fbAdd = Math.floor((fbAmt / ratePerDay) * 86400);
          presetDefs.push({ raw: fbAmt, addSec: fbAdd, totalSec: baseTtlS + fbAdd });
        }
      }

      var presetsGrid = el("div", "patron-presets");
      for (var pri = 0; pri < presetDefs.length; pri++) {
        (function (pd) {
          var btn = el("button", "patron-preset");
          btn.type = "button";
          btn.disabled = kpBusy;
          btn.appendChild(el("span", "patron-preset-horizon", fmtHorizonTarget(pd.totalSec)));
          btn.appendChild(el("span", "patron-preset-cost", "+" + fmtRawCompact(pd.raw)));
          btn.addEventListener("click", function () { keepPost(rb, post.slug, pd.raw); });
          presetsGrid.appendChild(btn);
        })(presetDefs[pri]);
      }
      tray.appendChild(presetsGrid);

      var custForm = el("form", "patron-custom");
      var custIn = document.createElement("input");
      custIn.type = "number";
      custIn.min = "1";
      custIn.step = "1";
      custIn.placeholder = "Custom (M raw)";
      custIn.className = "field-input mono";
      custIn.setAttribute("aria-label", "Custom patronage in millions of raw credits");
      var custHint = el("span", "patron-custom-hint", "");
      custIn.addEventListener("input", function () {
        var mv = parseFloat(custIn.value);
        if (isFinite(mv) && mv > 0) {
          var addS = Math.floor(((mv * 1000000) / ratePerDay) * 86400);
          custHint.textContent = fmtHorizonTarget(baseTtlS + addS);
        } else {
          custHint.textContent = "";
        }
      });
      var custBtn = el("button", "btn-sm btn-sm-solid", kpBusy ? "Funding…" : "Fund");
      custBtn.type = "submit";
      custBtn.disabled = kpBusy;
      custForm.addEventListener("submit", function (ev) {
        ev.preventDefault();
        var mv = parseFloat(custIn.value);
        if (!isFinite(mv) || mv < 0.1) { toast("Enter an amount in millions of raw credits (e.g. 25).", "warn"); return; }
        keepPost(rb, post.slug, Math.round(mv * 1000000));
      });
      custForm.appendChild(custIn);
      custForm.appendChild(custHint);
      custForm.appendChild(custBtn);
      tray.appendChild(custForm);

      var foot = el("div", "patron-foot");
      var cliTarget = rb.handle ? ("@" + rb.handle + "/blog") : (rb.owner ? ("/h/" + rb.owner + "/blog") : "blog");
      var cliCmd = "shimu -x blog keep " + cliTarget + " " + post.slug + " --tip 25000000";
      var progPub = rb.program_pubkey || art.program_pubkey || (rb.is_own ? S.own.program_pubkey : "") || "";
      foot.appendChild(el("span", "", "Share patronage"));
      var flinks = el("div", "patron-foot-links");
      var cpCli = el("button", "btn-text-xs", "Copy CLI");
      cpCli.type = "button";
      cpCli.title = cliCmd;
      cpCli.addEventListener("click", function () { copyText(cliCmd, "Copied keep command"); });
      flinks.appendChild(cpCli);
      if (progPub) {
        var cpAddr = el("button", "btn-text-xs", "Copy address");
        cpAddr.type = "button";
        cpAddr.title = "CES deposit address " + progPub.slice(0, 12) + "…";
        cpAddr.addEventListener("click", function () { copyText(progPub, "Copied CES deposit address"); });
        flinks.appendChild(cpAddr);
      }
      foot.appendChild(flinks);
      tray.appendChild(foot);
      col.appendChild(tray);
    }

    var nav = $("article-neighbors");
    clearEl(nav);
    var posts = (rb.posts || []).filter(function (x) { return !x.is_page && !x.unlisted; });
    var curIdx = -1;
    if (!post.is_page && !post.unlisted) {
      for (var pi = 0; pi < posts.length; pi++) {
        if (posts[pi].slug === post.slug) { curIdx = pi; break; }
      }
    }
    var prevP = (curIdx >= 0 && curIdx + 1 < posts.length) ? posts[curIdx + 1] : null;
    var nextP = (curIdx > 0) ? posts[curIdx - 1] : null;
    if (prevP || nextP) {
      nav.classList.remove("hidden");
      if (prevP) {
        var pb = el("button", "neighbor-card");
        pb.type = "button";
        pb.appendChild(el("span", "neighbor-dir", "← Previous"));
        pb.appendChild(el("span", "neighbor-title", prevP.title || prevP.slug));
        pb.addEventListener("click", function () { openArticleInReadBlog(prevP.slug); });
        nav.appendChild(pb);
      } else {
        nav.appendChild(el("span", ""));
      }
      if (nextP) {
        var nb = el("button", "neighbor-card neighbor-next");
        nb.type = "button";
        nb.appendChild(el("span", "neighbor-dir", "Next →"));
        nb.appendChild(el("span", "neighbor-title", nextP.title || nextP.slug));
        nb.addEventListener("click", function () { openArticleInReadBlog(nextP.slug); });
        nav.appendChild(nb);
      } else {
        nav.appendChild(el("span", ""));
      }
    } else {
      nav.classList.add("hidden");
    }

    renderIdenticon($("compose-avatar"), S.identity.pubkey);
    var myHOnTarget = verifiedHandleForEp(rb.endpoint || ownServerEp());
    var myDispAuthor = displayAuthorName(S.own.meta && S.own.meta.author, myHOnTarget, S.identity.pubkey, myDisplayHandle());
    $("compose-identity").textContent = (myHOnTarget && myDispAuthor !== ("@" + myHOnTarget))
      ? (myDispAuthor + " (@" + myHOnTarget + ")")
      : myDispAuthor;
    $("btn-comment-submit").disabled = S.inFlight.comment;

    var cs = art.comments || [];
    $("article-comments-count").textContent = String(cs.length);
    var cList = $("article-comments-list");
    var cPager = $("article-comments-pager");
    clearEl(cList);
    if (cPager) clearEl(cPager);
    if (cs.length === 0) {
      cList.appendChild(el("div", "muted-empty", "No responses yet."));
    } else {
      var cPg = renderPager(cPager, cs.length, COMMENTS_PAGE_SIZE, S.pages.readComments, function (np) {
        S.pages.readComments = np;
        renderRead();
      }, "← Previous", "Next →");
      S.pages.readComments = cPg.page;
      for (var ci = cPg.start; ci < cPg.end; ci++) {
        (function (c) {
          var card = el("div", "comment-card");
          var head = el("div", "comment-head");
          var who = el("div", "comment-who");
          who.appendChild(makeAvatar("avatar-xs", c.author_pub || c.author_name));

          /* Navigate by cryptographically authenticated author_pub (/h/<pub>/blog) to prevent handle spoofing! */
          var cTarget = c.author_pub
            ? ("/h/" + c.author_pub + "/blog")
            : (c.author_handle && rb.endpoint ? ("@" + c.author_handle + "@" + rb.endpoint + "/blog") : "");
          var aBtn = el("button", "comment-author-btn", c.author_name || (c.author_pub ? c.author_pub.slice(0, 12) : "Reader"));
          aBtn.type = "button";
          aBtn.title = "Visit commenter's blog";
          if (cTarget) {
            aBtn.addEventListener("click", function () { visitBlog(cTarget, rb.endpoint || "", ""); });
          }
          who.appendChild(aBtn);

          if (c.author_handle) {
            var hl = el("button", "comment-handle-link", "@" + c.author_handle);
            hl.type = "button";
            hl.addEventListener("click", function () { visitBlog(cTarget, rb.endpoint || "", ""); });
            who.appendChild(hl);
          }
          if (c.author_pub) who.appendChild(el("span", "comment-pub", c.author_pub.slice(0, 10)));
          if (c.ts) who.appendChild(el("span", "", fmtDate(c.ts)));
          head.appendChild(who);
          if (c.ttl_s !== undefined && c.ttl_s !== null && c.ttl_s >= 0) {
            head.appendChild(el("span", "comment-horizon", fmtHorizon(c.ttl_s)));
          }
          card.appendChild(head);

          card.appendChild(el("p", "comment-body", c.body || ""));

          var acts = el("div", "comment-actions");
          var keepKey = (rb.target || "blog") + ":" + post.slug + ":" + c.id;
          var keepB = el("button", "btn-sm", S.inFlight.keep[keepKey] ? "Extending…" : "Keep alive");
          keepB.type = "button";
          keepB.disabled = !!S.inFlight.keep[keepKey];
          keepB.addEventListener("click", function () { keepComment(rb, post.slug, c.id); });
          acts.appendChild(keepB);

          if (rb.is_own) {
            if (S.confirmDeleteCommentId === c.id) {
              var yDel = el("button", "btn-danger-solid", "Confirm delete");
              yDel.type = "button";
              yDel.addEventListener("click", function () { deleteOwnComment(post.slug, c.id); });
              var nDel = el("button", "btn-sm", "Cancel");
              nDel.type = "button";
              nDel.addEventListener("click", function () { S.confirmDeleteCommentId = ""; renderRead(); });
              acts.appendChild(yDel);
              acts.appendChild(nDel);
            } else {
              var delB = el("button", "btn-danger", "Delete");
              delB.type = "button";
              delB.addEventListener("click", function () { S.confirmDeleteCommentId = c.id; renderRead(); });
              acts.appendChild(delB);
            }
          }
          card.appendChild(acts);
          cList.appendChild(card);
        })(cs[ci]);
      }
    }
  }

  /* ---- PLACE 4: WRITE / EDIT (Interleaved WYSIWYG Image + Seamless Text Block Composer) ---- */
  function cleanAltForMd(s) {
    return String(s || "").replace(/[\[\]\r\n]/g, " ").trim();
  }

  function normalizeEditorBlocks(blocks) {
    var out = [];
    for (var i = 0; i < (blocks || []).length; i++) {
      var b = blocks[i];
      if (!b) continue;
      if (b.type === "image") {
        if (out.length === 0 || out[out.length - 1].type !== "text") {
          out.push({ type: "text", text: "" });
        }
        out.push(b);
      } else {
        var txt = String(b.text || "");
        if (out.length > 0 && out[out.length - 1].type === "text") {
          var prev = out[out.length - 1].text;
          out[out.length - 1].text = (prev && txt) ? (prev + "\n\n" + txt) : (prev || txt);
        } else {
          out.push({ type: "text", text: txt });
        }
      }
    }
    if (out.length === 0 || out[out.length - 1].type !== "text") {
      out.push({ type: "text", text: "" });
    }
    return out;
  }

  function parseBodyToBlocks(md) {
    var src = String(md || "").replace(/\r\n?/g, "\n");
    if (!src) return [{ type: "text", text: "" }];
    var lines = src.split("\n");
    var blocks = [];
    var buf = [];
    var inCode = false;

    var flushBuf = function (trimEdgeBlank) {
      if (!buf.length) return;
      var arr = buf.slice();
      if (trimEdgeBlank) {
        if (arr.length && arr[0].trim() === "" && blocks.length > 0) arr.shift();
        if (arr.length && arr[arr.length - 1].trim() === "") arr.pop();
      }
      var joined = arr.join("\n");
      if (joined.length > 0 || blocks.length === 0) {
        blocks.push({ type: "text", text: joined });
      }
      buf = [];
    };

    for (var i = 0; i < lines.length; i++) {
      var ln = lines[i];
      var tr = ln.trim();
      if (/^```/.test(tr)) {
        inCode = !inCode;
        buf.push(ln);
        continue;
      }
      if (!inCode) {
        var simg = parseStandaloneImageLine(tr);
        if (simg && safeImgSrc(simg.href)) {
          flushBuf(true);
          blocks.push({
            type: "image",
            alt: simg.alt || "",
            url: simg.href,
            previewUrl: S.previewMap[simg.href] || "",
            uploading: false,
            progress: 100
          });
          continue;
        }
      }
      buf.push(ln);
    }
    if (buf.length) {
      if (blocks.length > 0 && buf[0].trim() === "") buf.shift();
      blocks.push({ type: "text", text: buf.join("\n") });
    }
    return normalizeEditorBlocks(blocks);
  }

  function serializeBlocksToMd(blocks) {
    var parts = [];
    for (var i = 0; i < (blocks || []).length; i++) {
      var b = blocks[i];
      if (!b) continue;
      if (b.type === "image") {
        if (b.url) parts.push("![" + cleanAltForMd(b.alt) + "](" + b.url + ")");
      } else {
        var t = String(b.text || "");
        if (t.length > 0) parts.push(t);
      }
    }
    return parts.join("\n\n");
  }

  function syncBlocksToInputBody() {
    var md = serializeBlocksToMd(S.editor.blocks);
    $("input-body").value = md;
    return md;
  }

  function hasUploadingBlock() {
    var bs = S.editor.blocks || [];
    for (var i = 0; i < bs.length; i++) {
      if (bs[i] && bs[i].type === "image" && bs[i].uploading) return true;
    }
    return false;
  }

  function getActiveBodyTextarea() {
    var container = $("body-blocks");
    if (!container) return null;
    var active = document.activeElement;
    if (active && active.classList && active.classList.contains("ed-text-block")) return active;
    var exact = container.querySelector('.ed-text-block[data-block-idx="' + S.editor.activeBlockIdx + '"]');
    if (exact) return exact;
    var all = container.querySelectorAll(".ed-text-block");
    return all.length ? all[all.length - 1] : null;
  }

  function focusEditorBlock(idx, pos) {
    var container = $("body-blocks");
    if (!container) return;
    var ta = container.querySelector('.ed-text-block[data-block-idx="' + idx + '"]');
    if (!ta) {
      var all = container.querySelectorAll(".ed-text-block");
      ta = all.length ? all[all.length - 1] : null;
    }
    if (!ta) return;
    ta.focus();
    var p = (pos === "end") ? ta.value.length : Math.max(0, Math.min(ta.value.length, Number(pos) || 0));
    try { ta.setSelectionRange(p, p); } catch (_e) {}
    S.editor.activeBlockIdx = Number(ta.dataset.blockIdx) || 0;
    S.editor.activeSelStart = p;
    S.editor.activeSelEnd = p;
  }

  function autoGrowEditorBlocks() {
    var container = $("body-blocks");
    if (!container) return;
    var tas = container.querySelectorAll(".ed-text-block");
    for (var i = 0; i < tas.length; i++) autoGrow(tas[i]);
  }

  function loadBodyIntoBlocks(md) {
    S.editor.blocks = parseBodyToBlocks(md);
    S.editor.activeBlockIdx = 0;
    S.editor.activeSelStart = 0;
    S.editor.activeSelEnd = 0;
    S.editor.selectedImgIdx = -1;
    syncBlocksToInputBody();
    renderEditorBlocks();
  }

  function snapshotEditorBlocks() {
    var out = [];
    var bs = S.editor.blocks || [];
    for (var i = 0; i < bs.length; i++) {
      var b = bs[i];
      if (!b) continue;
      if (b.type === "image") {
        if (b.uploading) continue;
        out.push({ type: "image", alt: b.alt || "", url: b.url || "", previewUrl: b.previewUrl || "", uploading: false, progress: 100 });
      } else {
        out.push({ type: "text", text: String(b.text || "") });
      }
    }
    return { blocks: normalizeEditorBlocks(out), selectedImgIdx: S.editor.selectedImgIdx };
  }

  function pushBlockUndo() {
    if (!Array.isArray(S.editor.undoStack)) S.editor.undoStack = [];
    S.editor.undoStack.push(snapshotEditorBlocks());
    if (S.editor.undoStack.length > 40) S.editor.undoStack.shift();
    S.editor.redoStack = [];
    S.editor.lastOpWasBlock = true;
  }

  function applyBlockSnapshot(snap) {
    if (!snap) return;
    S.editor.blocks = normalizeEditorBlocks(snap.blocks);
    S.editor.selectedImgIdx = (typeof snap.selectedImgIdx === "number") ? snap.selectedImgIdx : -1;
    S.editor.rev++;
    S.editor.dirty = true;
    syncBlocksToInputBody();
    renderEditorBlocks();
    updateEditorCounts();
    persistCurrentDraftLocal(false);
  }

  function undoBlockOp() {
    if (!S.editor.undoStack || !S.editor.undoStack.length) return false;
    if (!Array.isArray(S.editor.redoStack)) S.editor.redoStack = [];
    S.editor.redoStack.push(snapshotEditorBlocks());
    var prev = S.editor.undoStack.pop();
    applyBlockSnapshot(prev);
    S.editor.lastOpWasBlock = S.editor.undoStack.length > 0;
    toast("Undone", "info");
    return true;
  }

  function redoBlockOp() {
    if (!S.editor.redoStack || !S.editor.redoStack.length) return false;
    if (!Array.isArray(S.editor.undoStack)) S.editor.undoStack = [];
    S.editor.undoStack.push(snapshotEditorBlocks());
    var nxt = S.editor.redoStack.pop();
    applyBlockSnapshot(nxt);
    S.editor.lastOpWasBlock = true;
    toast("Redone", "info");
    return true;
  }

  function removeImageBlock(imgIdx) {
    var bs = S.editor.blocks || [];
    if (imgIdx < 0 || imgIdx >= bs.length || bs[imgIdx].type !== "image") return;
    pushBlockUndo();
    var beforeTxt = (imgIdx > 0 && bs[imgIdx - 1].type === "text") ? bs[imgIdx - 1].text : "";
    var focusPos = beforeTxt.length;
    bs.splice(imgIdx, 1);
    S.editor.blocks = normalizeEditorBlocks(bs);
    S.editor.selectedImgIdx = -1;
    S.editor.rev++;
    S.editor.dirty = true;
    syncBlocksToInputBody();
    renderEditorBlocks();
    focusEditorBlock(Math.max(0, imgIdx - 1), focusPos);
    updateEditorCounts();
    persistCurrentDraftLocal(false);
  }

  function canMoveImage(imgIdx, dir) {
    var bs = S.editor.blocks || [];
    if (imgIdx < 0 || imgIdx >= bs.length || bs[imgIdx].type !== "image") return false;
    if (dir < 0) {
      if (imgIdx > 0 && bs[imgIdx - 1].type === "text" && bs[imgIdx - 1].text.trim().length > 0) return true;
      return imgIdx >= 3;
    }
    if (imgIdx + 1 < bs.length && bs[imgIdx + 1].type === "text" && bs[imgIdx + 1].text.trim().length > 0) return true;
    return imgIdx + 2 < bs.length;
  }

  function moveImageBlock(imgIdx, dir) {
    var bs = S.editor.blocks || [];
    if (!canMoveImage(imgIdx, dir)) return;
    pushBlockUndo();
    var img = bs[imgIdx];
    var newImgIdx = imgIdx;
    if (dir < 0) {
      var prev = bs[imgIdx - 1];
      if (prev && prev.type === "text" && prev.text.trim().length > 0) {
        var paras = prev.text.split(/\n\n+/);
        var movedPara = paras.pop();
        prev.text = paras.join("\n\n");
        var next = bs[imgIdx + 1];
        if (next && next.type === "text") {
          next.text = next.text ? (movedPara + "\n\n" + next.text) : movedPara;
        }
        newImgIdx = imgIdx;
      } else if (imgIdx >= 3 && bs[imgIdx - 2].type === "image") {
        bs[imgIdx] = bs[imgIdx - 2];
        bs[imgIdx - 2] = img;
        newImgIdx = imgIdx - 2;
      }
    } else {
      var nxt = bs[imgIdx + 1];
      if (nxt && nxt.type === "text" && nxt.text.trim().length > 0) {
        var nparas = nxt.text.split(/\n\n+/);
        var firstPara = nparas.shift();
        nxt.text = nparas.join("\n\n");
        var prv = bs[imgIdx - 1];
        if (prv && prv.type === "text") {
          prv.text = prv.text ? (prv.text + "\n\n" + firstPara) : firstPara;
        }
        newImgIdx = imgIdx;
      } else if (imgIdx + 2 < bs.length && bs[imgIdx + 2].type === "image") {
        bs[imgIdx] = bs[imgIdx + 2];
        bs[imgIdx + 2] = img;
        newImgIdx = imgIdx + 2;
      }
    }
    S.editor.blocks = normalizeEditorBlocks(bs);
    S.editor.selectedImgIdx = newImgIdx;
    S.editor.rev++;
    S.editor.dirty = true;
    syncBlocksToInputBody();
    renderEditorBlocks();
    updateEditorCounts();
    persistCurrentDraftLocal(false);
  }

  function reorderImageToSlot(fromIdx, targetSlot) {
    var bs = S.editor.blocks || [];
    if (fromIdx < 0 || fromIdx >= bs.length || bs[fromIdx].type !== "image") return;
    if (targetSlot < 0 || targetSlot > bs.length) return;
    if (targetSlot === fromIdx || targetSlot === fromIdx + 1) return;
    pushBlockUndo();
    var moved = bs.splice(fromIdx, 1)[0];
    var ins = (targetSlot > fromIdx) ? (targetSlot - 1) : targetSlot;
    bs.splice(ins, 0, moved);
    S.editor.blocks = normalizeEditorBlocks(bs);
    S.editor.selectedImgIdx = S.editor.blocks.indexOf(moved);
    S.editor.rev++;
    S.editor.dirty = true;
    syncBlocksToInputBody();
    renderEditorBlocks();
    updateEditorCounts();
    persistCurrentDraftLocal(false);
  }

  function clearDropSlotHighlights() {
    S.editor.dropTargetSlot = -1;
    var box = $("body-blocks");
    if (!box) return;
    var slots = box.querySelectorAll(".ed-drop-slot.active");
    for (var i = 0; i < slots.length; i++) slots[i].classList.remove("active");
  }

  function highlightDropSlot(slotIdx) {
    if (S.editor.dropTargetSlot === slotIdx) return;
    clearDropSlotHighlights();
    S.editor.dropTargetSlot = slotIdx;
    var box = $("body-blocks");
    if (!box) return;
    var slot = box.querySelector('.ed-drop-slot[data-slot="' + slotIdx + '"]');
    if (slot) slot.classList.add("active");
  }

  function insertImageBlockAtCursor(alt, url, previewUrl, uploading) {
    if (!uploading) pushBlockUndo();
    var bs = S.editor.blocks || [{ type: "text", text: "" }];
    var tIdx = S.editor.activeBlockIdx;
    if (tIdx < 0 || tIdx >= bs.length || bs[tIdx].type !== "text") {
      tIdx = bs.length - 1;
      if (bs[tIdx].type !== "text") {
        bs.push({ type: "text", text: "" });
        tIdx = bs.length - 1;
      }
    }
    var curTxt = bs[tIdx].text || "";
    var s = Math.max(0, Math.min(curTxt.length, S.editor.activeSelStart || 0));
    var e = Math.max(s, Math.min(curTxt.length, S.editor.activeSelEnd || s));
    var before = curTxt.slice(0, s).replace(/\n+$/, "");
    var after = curTxt.slice(e).replace(/^\n+/, "");
    var imgBlk = {
      type: "image",
      alt: alt || "",
      url: url || "",
      previewUrl: previewUrl || "",
      uploading: !!uploading,
      progress: uploading ? 0 : 100
    };
    bs.splice(tIdx, 1, { type: "text", text: before }, imgBlk, { type: "text", text: after });
    S.editor.blocks = normalizeEditorBlocks(bs);
    var placedIdx = S.editor.blocks.indexOf(imgBlk);
    S.editor.selectedImgIdx = -1;
    S.editor.activeBlockIdx = Math.min(S.editor.blocks.length - 1, placedIdx + 1);
    S.editor.activeSelStart = 0;
    S.editor.activeSelEnd = 0;
    if (!uploading) {
      S.editor.rev++;
      S.editor.dirty = true;
      syncBlocksToInputBody();
      updateEditorCounts();
      persistCurrentDraftLocal(false);
    }
    renderEditorBlocks();
    if (!uploading) focusEditorBlock(placedIdx + 1, 0);
    return imgBlk;
  }

  function upgradeInlineImagesInTextBlock(blockIdx, caretPos) {
    var bs = S.editor.blocks || [];
    var blk = bs[blockIdx];
    if (!blk || blk.type !== "text") return false;
    var lines = String(blk.text || "").split("\n");
    var inCode = false;
    var hasImg = false;
    for (var i = 0; i < lines.length; i++) {
      var tr = lines[i].trim();
      if (/^```/.test(tr)) { inCode = !inCode; continue; }
      if (!inCode) {
        var simg = parseStandaloneImageLine(tr);
        if (simg && safeImgSrc(simg.href)) { hasImg = true; break; }
      }
    }
    if (!hasImg) return false;
    var sub = parseBodyToBlocks(blk.text);
    var args = [blockIdx, 1].concat(sub);
    Array.prototype.splice.apply(bs, args);
    S.editor.blocks = normalizeEditorBlocks(bs);
    syncBlocksToInputBody();
    renderEditorBlocks();
    focusEditorBlock(Math.min(S.editor.blocks.length - 1, blockIdx + sub.length - 1), "end");
    return true;
  }

  function renderEditorBlocks() {
    var box = $("body-blocks");
    if (!box) return;
    var vp = $("viewport");
    var prevScroll = vp ? vp.scrollTop : 0;
    clearEl(box);
    var bs = S.editor.blocks || [{ type: "text", text: "" }];
    var soloText = (bs.length === 1 && bs[0].type === "text");

    var makeDropSlot = function (slotIdx) {
      var slot = el("div", "ed-drop-slot");
      slot.dataset.slot = String(slotIdx);
      slot.addEventListener("dragover", function (ev) {
        if (S.editor.dragImgIdx < 0) return;
        ev.preventDefault();
        ev.stopPropagation();
        ev.dataTransfer.dropEffect = "move";
        highlightDropSlot(slotIdx);
      });
      slot.addEventListener("drop", function (ev) {
        if (S.editor.dragImgIdx < 0) return;
        ev.preventDefault();
        ev.stopPropagation();
        var from = S.editor.dragImgIdx;
        S.editor.dragImgIdx = -1;
        clearDropSlotHighlights();
        reorderImageToSlot(from, slotIdx);
      });
      return slot;
    };

    box.appendChild(makeDropSlot(0));

    for (var i = 0; i < bs.length; i++) {
      (function (blk, idx) {
        if (blk.type === "text") {
          var isLast = (idx === bs.length - 1);
          var cls = "ed-text-block" + (soloText ? " ed-text-solo" : (isLast ? " ed-text-tail" : ""));
          var ta = document.createElement("textarea");
          ta.className = cls;
          ta.rows = soloText ? 12 : (isLast ? 3 : 1);
          ta.spellcheck = true;
          ta.dataset.blockIdx = String(idx);
          ta.value = blk.text || "";
          if (soloText) {
            ta.placeholder = "Tell your story… (paste or drop photos right into your writing)";
          } else if (isLast && !blk.text) {
            ta.placeholder = "Continue writing…";
          }

          var rememberCaret = function () {
            S.editor.activeBlockIdx = idx;
            S.editor.activeSelStart = ta.selectionStart || 0;
            S.editor.activeSelEnd = ta.selectionEnd || 0;
            if (S.editor.selectedImgIdx >= 0) {
              S.editor.selectedImgIdx = -1;
              var prevSel = box.querySelector(".ed-img-block.selected");
              if (prevSel) prevSel.classList.remove("selected");
            }
          };
          ta.addEventListener("focus", rememberCaret);
          ta.addEventListener("keyup", rememberCaret);
          ta.addEventListener("mouseup", rememberCaret);
          ta.addEventListener("select", rememberCaret);
          ta.addEventListener("dragover", function (ev) {
            if (S.editor.dragImgIdx < 0) return;
            ev.preventDefault();
            ev.stopPropagation();
            ev.dataTransfer.dropEffect = "move";
            var rect = ta.getBoundingClientRect();
            var upper = (ev.clientY < rect.top + rect.height / 2);
            highlightDropSlot(upper ? idx : (idx + 1));
          });
          ta.addEventListener("drop", function (ev) {
            if (S.editor.dragImgIdx < 0) return;
            ev.preventDefault();
            ev.stopPropagation();
            var rect = ta.getBoundingClientRect();
            var upper = (ev.clientY < rect.top + rect.height / 2);
            var targetSlot = upper ? idx : (idx + 1);
            var from = S.editor.dragImgIdx;
            S.editor.dragImgIdx = -1;
            clearDropSlotHighlights();
            reorderImageToSlot(from, targetSlot);
          });
          ta.addEventListener("input", function () {
            blk.text = ta.value;
            S.editor.lastOpWasBlock = false;
            S.editor.activeBlockIdx = idx;
            S.editor.activeSelStart = ta.selectionStart || 0;
            S.editor.activeSelEnd = ta.selectionEnd || 0;
            S.editor.rev++;
            S.editor.dirty = true;
            autoGrow(ta);
            syncBlocksToInputBody();
            persistCurrentDraftLocal(false);
            updateEditorCounts();
            renderGpsBar(false);
            if (ta.value.indexOf("![") >= 0) {
              upgradeInlineImagesInTextBlock(idx, ta.selectionStart || 0);
            }
          });
          ta.addEventListener("paste", function (ev) {
            var cd = ev.clipboardData;
            if (!cd || !cd.items) return;
            var imgs = [];
            for (var pi = 0; pi < cd.items.length; pi++) {
              if (cd.items[pi].kind === "file" && /^image\//i.test(cd.items[pi].type || "")) {
                var f = cd.items[pi].getAsFile();
                if (f) imgs.push(f);
              }
            }
            if (imgs.length > 0) {
              ev.preventDefault();
              rememberCaret();
              uploadFiles(imgs, true);
            }
          });
          ta.addEventListener("keydown", function (ev) {
            var mod = ev.metaKey || ev.ctrlKey;
            var k = String(ev.key || "").toLowerCase();
            if (mod && k === "b") { ev.preventDefault(); wrapSelection(ta, "**", "**", "bold text"); return; }
            if (mod && k === "i") { ev.preventDefault(); wrapSelection(ta, "*", "*", "italic text"); return; }

            if (ev.key === "Backspace" && ta.selectionStart === 0 && ta.selectionEnd === 0 && idx >= 2 && bs[idx - 1].type === "image") {
              ev.preventDefault();
              S.editor.selectedImgIdx = idx - 1;
              var figEl = box.querySelector('.ed-img-block[data-block-idx="' + (idx - 1) + '"]');
              if (figEl) { figEl.classList.add("selected"); figEl.focus(); }
              return;
            }
            if (ev.key === "ArrowUp" && idx >= 2) {
              var beforeCaret = ta.value.slice(0, ta.selectionStart || 0);
              if (beforeCaret.indexOf("\n") < 0) {
                ev.preventDefault();
                focusEditorBlock(idx - 2, "end");
              }
            } else if (ev.key === "ArrowDown" && idx + 2 < bs.length) {
              var afterCaret = ta.value.slice(ta.selectionEnd || 0);
              if (afterCaret.indexOf("\n") < 0) {
                ev.preventDefault();
                focusEditorBlock(idx + 2, 0);
              }
            }
          });
          box.appendChild(ta);
        } else if (blk.type === "image") {
          var fig = el("figure", "ed-img-block" + (blk.uploading ? " uploading" : "") + (S.editor.selectedImgIdx === idx ? " selected" : ""));
          fig.dataset.blockIdx = String(idx);
          fig.tabIndex = 0;

          var stage = el("div", "ed-img-stage");
          if (!blk.uploading) {
            stage.draggable = true;
            stage.title = "Drag to reorder photo";
            stage.addEventListener("dragstart", function (ev) {
              S.editor.dragImgIdx = idx;
              fig.classList.add("dragging");
              if (ev.dataTransfer) {
                ev.dataTransfer.effectAllowed = "move";
                try { ev.dataTransfer.setData("text/x-shimu-img", String(idx)); } catch (_e) {}
              }
            });
            stage.addEventListener("dragend", function () {
              S.editor.dragImgIdx = -1;
              fig.classList.remove("dragging");
              clearDropSlotHighlights();
            });
          }
          fig.addEventListener("dragover", function (ev) {
            if (S.editor.dragImgIdx < 0 || S.editor.dragImgIdx === idx) return;
            ev.preventDefault();
            ev.stopPropagation();
            ev.dataTransfer.dropEffect = "move";
            var rect = fig.getBoundingClientRect();
            highlightDropSlot(ev.clientY < rect.top + rect.height / 2 ? idx : (idx + 1));
          });
          fig.addEventListener("drop", function (ev) {
            if (S.editor.dragImgIdx < 0) return;
            ev.preventDefault();
            ev.stopPropagation();
            var rect = fig.getBoundingClientRect();
            var targetSlot = (ev.clientY < rect.top + rect.height / 2) ? idx : (idx + 1);
            var from = S.editor.dragImgIdx;
            S.editor.dragImgIdx = -1;
            clearDropSlotHighlights();
            reorderImageToSlot(from, targetSlot);
          });

          var src = blk.uploading
            ? (blk.previewUrl || "")
            : (S.previewMap[blk.url] || safeImgSrc(blk.url) || blk.previewUrl || "");
          var img = document.createElement("img");
          img.src = src;
          img.alt = blk.alt || "";
          img.draggable = false;
          img.addEventListener("error", function () {
            var live = safeImgSrc(blk.url);
            if (live && img.src !== live) img.src = live;
          });
          stage.appendChild(img);

          if (blk.uploading) {
            var prog = el("div", "ed-img-progress");
            prog.appendChild(el("span", "pill-spin"));
            var pTxt = el("span", "", blk.progress > 0 ? ("Uploading " + blk.progress + "%…") : "Uploading…");
            prog.appendChild(pTxt);
            blk._progEl = pTxt;
            stage.appendChild(prog);
          } else {
            var tools = el("div", "ed-img-tools");
            var dragH = el("span", "ed-img-drag-handle", "⋮⋮");
            dragH.title = "Drag photo to reorder";
            tools.appendChild(dragH);

            var upB = el("button", "ed-img-tool-btn", "↑");
            upB.type = "button";
            upB.title = "Move photo up";
            upB.disabled = !canMoveImage(idx, -1);
            upB.addEventListener("click", function (ev) { ev.stopPropagation(); moveImageBlock(idx, -1); });

            var dnB = el("button", "ed-img-tool-btn", "↓");
            dnB.type = "button";
            dnB.title = "Move photo down";
            dnB.disabled = !canMoveImage(idx, 1);
            dnB.addEventListener("click", function (ev) { ev.stopPropagation(); moveImageBlock(idx, 1); });

            var rmB = el("button", "ed-img-tool-btn ed-img-tool-del", "×");
            rmB.type = "button";
            rmB.title = "Remove photo";
            rmB.addEventListener("click", function (ev) { ev.stopPropagation(); removeImageBlock(idx); });

            tools.appendChild(upB);
            tools.appendChild(dnB);
            tools.appendChild(rmB);
            stage.appendChild(tools);
          }
          fig.appendChild(stage);

          var cap = document.createElement("input");
          cap.type = "text";
          cap.className = "ed-img-caption";
          cap.placeholder = "Add a caption (optional)";
          cap.value = blk.alt || "";
          cap.disabled = !!blk.uploading;
          cap.addEventListener("click", function (ev) { ev.stopPropagation(); });
          cap.addEventListener("input", function () {
            blk.alt = cap.value;
            img.alt = cap.value;
            S.editor.lastOpWasBlock = false;
            S.editor.rev++;
            S.editor.dirty = true;
            syncBlocksToInputBody();
            persistCurrentDraftLocal(false);
            updateEditorCounts();
          });
          cap.addEventListener("keydown", function (ev) {
            if (ev.key === "Enter") { ev.preventDefault(); focusEditorBlock(idx + 1, 0); }
          });
          fig.appendChild(cap);

          fig.addEventListener("click", function (ev) {
            if (ev.target === cap || (ev.target.closest && ev.target.closest(".ed-img-tools"))) return;
            S.editor.selectedImgIdx = idx;
            var allFigs = box.querySelectorAll(".ed-img-block");
            for (var fi = 0; fi < allFigs.length; fi++) allFigs[fi].classList.toggle("selected", allFigs[fi] === fig);
            fig.focus();
          });
          fig.addEventListener("keydown", function (ev) {
            if (ev.target === cap) return;
            if ((ev.key === "Backspace" || ev.key === "Delete") && !blk.uploading) {
              ev.preventDefault();
              removeImageBlock(idx);
            } else if (ev.key === "Enter") {
              ev.preventDefault();
              focusEditorBlock(idx + 1, 0);
            } else if (ev.key === "ArrowUp") {
              ev.preventDefault();
              focusEditorBlock(Math.max(0, idx - 1), "end");
            } else if (ev.key === "ArrowDown") {
              ev.preventDefault();
              focusEditorBlock(Math.min(bs.length - 1, idx + 1), 0);
            }
          });
          box.appendChild(fig);
        }
        box.appendChild(makeDropSlot(idx + 1));
      })(bs[i], i);
    }

    autoGrowEditorBlocks();
    if (vp) vp.scrollTop = prevScroll;
  }

  function renderWriteChrome() {
    $("write-pub-name").textContent = (S.own.meta && S.own.meta.title) || "My Notes";
    updateEditorCounts();
    renderOptAssets();
    renderOptComments();
    $("sec-delete").classList.toggle("hidden", !S.editor.editingExisting);
  }

  function updateEditorCounts() {
    var bs = S.editor.blocks || [];
    var textOnly = [];
    var imgCount = 0;
    for (var bi = 0; bi < bs.length; bi++) {
      if (bs[bi].type === "image") { imgCount++; if (bs[bi].alt) textOnly.push(bs[bi].alt); }
      else if (bs[bi].text) textOnly.push(bs[bi].text);
    }
    var joinedTxt = textOnly.join(" ").trim();
    var title = $("input-title").value;
    var words = joinedTxt ? joinedTxt.split(/\s+/).length : 0;
    var mins = Math.max(1, Math.round(words / 220));
    var statParts = [words + (words === 1 ? " word" : " words")];
    if (imgCount > 0) statParts.push(imgCount + (imgCount === 1 ? " photo" : " photos"));
    statParts.push(mins + " min read");
    $("word-stats").textContent = statParts.join(" · ");

    var slug = $("opt-slug").value.trim() || slugify(title);
    $("slug-preview").textContent = slug ? ("/" + slug) : "";
    var projBase = myProjectedBlogUrl();
    var fullProj = (projBase && slug) ? joinUrl(projBase, slug) : (slug ? ("/" + slug) : "");
    $("opt-full-url").textContent = fullProj ? shortDisplayUrl(fullProj) : "";
    $("opt-full-url").title = fullProj;

    var saveTag = S.editor.saveState === "saving"
      ? "Saving…"
      : (S.editor.saveState === "not_saved"
          ? "Not being saved"
          : (S.editor.saveState === "error"
              ? "Save failed"
              : (S.editor.saveState === "saved" ? "Saved locally" : (S.editor.editingExisting ? "Published" : "Draft"))));
    var stLabel = S.editor.editingExisting
      ? (S.editor.dirty ? ("Edited · " + saveTag) : "Published")
      : (S.editor.dirty ? ("Draft · " + saveTag) : "Draft");
    $("draft-status").textContent = stLabel;
    $("pub-label").textContent = S.editor.editingExisting ? "Update…" : "Publish…";
  }

  /* Persists BOTH brand-new drafts AND unpublished edits to live stories! */
  function persistCurrentDraftLocal(immediate) {
    var title = $("input-title").value;
    var body = $("input-body").value;
    if (!S.editor.editingExisting && !title.trim() && !body.trim()) return Promise.resolve(true);
    if (S.editor.editingExisting && !S.editor.dirty) return Promise.resolve(true);

    if (!S.editor.draftId) {
      S.editor.draftId = S.editor.editingExisting
        ? ("edit_" + S.editor.originalSlug)
        : ("d_" + Date.now() + "_" + Math.floor(Math.random() * 10000));
    }
    var rec = {
      id: S.editor.draftId,
      editing_slug: S.editor.editingExisting ? S.editor.originalSlug : "",
      title: title,
      body_md: body,
      slug: $("opt-slug").value.trim(),
      slug_custom: !!S.editor.slugCustom,
      tags: $("opt-tags").value.trim(),
      summary: $("opt-summary").value.trim(),
      cover_url: ($("opt-cover") ? $("opt-cover").value.trim() : "") || S.editor.coverUrl || "",
      price_raw: Number(S.editor.priceRaw) || 0,
      pinned: !!S.editor.pinned,
      unlisted: !!S.editor.unlisted,
      is_page: !!S.editor.isPage,
      publish_at: Number(S.editor.publishAt) || 0,
      updated_ms: Date.now()
    };
    var others = (S.local.drafts || []).filter(function (x) { return x.id !== rec.id; });
    if (others.length >= 40) {
      toast("You have 40+ local drafts. Consider pruning old drafts in Stories.", "warn");
    }
    S.local.drafts = [rec].concat(others);
    if (!S.localStateLoaded) {
      S.editor.saveState = "not_saved";
      updateEditorCounts();
      renderIdentityChrome();
      return Promise.resolve(false);
    }
    S.editor.saveState = "saving";
    var rev = S.editor.rev;
    updateEditorCounts();
    renderIdentityChrome();
    return immediate ? saveStateNow(rev) : (scheduleStateSave(rev), Promise.resolve(true));
  }

  function startNewDraft(push) {
    navSeq++;
    S.editor = {
      sessionSeq: ++editorSessionSeq,
      rev: S.editor.rev + 1,
      draftId: "",
      activeSlug: "",
      originalSlug: "",
      editingExisting: false,
      slugCustom: false,
      priceRaw: 0,
      coverUrl: "",
      pinned: false,
      unlisted: false,
      isPage: false,
      publishAt: 0,
      dirty: false,
      saveState: "idle",
      comments: [],
      blocks: [{ type: "text", text: "" }],
      activeBlockIdx: 0,
      activeSelStart: 0,
      activeSelEnd: 0,
      selectedImgIdx: -1,
      undoStack: [],
      redoStack: [],
      lastOpWasBlock: false,
      dragImgIdx: -1,
      dropTargetSlot: -1
    };
    $("input-title").value = "";
    $("opt-slug").value = "";
    $("opt-tags").value = "";
    $("opt-summary").value = "";
    if ($("opt-cover")) $("opt-cover").value = "";
    $("live-notice").classList.add("hidden");
    loadBodyIntoBlocks("");
    setWriteTab("write");
    showPlace("write", push !== false);
    autoGrow($("input-title"));
    autoGrowEditorBlocks();
    $("input-title").focus();
  }

  function openLocalDraft(draftId, push) {
    navSeq++;
    var dr = null;
    var list = S.local.drafts || [];
    for (var i = 0; i < list.length; i++) {
      if (list[i].id === draftId) { dr = list[i]; break; }
    }
    if (!dr) return startNewDraft(push);
    if (dr.editing_slug) return openEditOwnPost(dr.editing_slug, push);
    S.editor = {
      sessionSeq: ++editorSessionSeq,
      rev: S.editor.rev + 1,
      draftId: dr.id,
      activeSlug: "",
      originalSlug: "",
      editingExisting: false,
      slugCustom: dr.slug_custom === true,
      priceRaw: Number(dr.price_raw) || 0,
      coverUrl: dr.cover_url || "",
      pinned: !!dr.pinned,
      unlisted: !!dr.unlisted,
      isPage: !!dr.is_page,
      publishAt: Number(dr.publish_at) || 0,
      dirty: true,
      saveState: "saved",
      comments: [],
      blocks: [{ type: "text", text: "" }],
      activeBlockIdx: 0,
      activeSelStart: 0,
      activeSelEnd: 0,
      selectedImgIdx: -1,
      undoStack: [],
      redoStack: [],
      lastOpWasBlock: false,
      dragImgIdx: -1,
      dropTargetSlot: -1
    };
    $("input-title").value = dr.title || "";
    $("opt-slug").value = dr.slug || "";
    $("opt-tags").value = dr.tags || "";
    $("opt-summary").value = dr.summary || "";
    if ($("opt-cover")) $("opt-cover").value = dr.cover_url || "";
    $("live-notice").classList.add("hidden");
    loadBodyIntoBlocks(dr.body_md || "");
    setWriteTab("write");
    showPlace("write", push !== false);
    autoGrow($("input-title"));
    autoGrowEditorBlocks();
  }

  async function openEditOwnPost(slug, push) {
    var myNav = ++navSeq;
    setBusy(true, "Loading \"" + slug + "\"…");
    try {
      var res = await shimu.call("own.post.get", { slug: slug });
      if (myNav !== navSeq) return;
      var post = res.post || {};
      var effSlug = post.slug || slug;
      /* Check if there are unsaved local edits for this published story! */
      var savedEdit = (S.local.drafts || []).find(function (d) { return d.editing_slug === effSlug; });
      S.editor = {
        sessionSeq: ++editorSessionSeq,
        rev: S.editor.rev + 1,
        draftId: savedEdit ? savedEdit.id : ("edit_" + effSlug),
        activeSlug: effSlug,
        originalSlug: effSlug,
        editingExisting: true,
        slugCustom: true,
        priceRaw: savedEdit ? (Number(savedEdit.price_raw) || Number(post.price_raw) || 0) : (Number(post.price_raw) || 0),
        coverUrl: savedEdit ? (savedEdit.cover_url || "") : (post.cover_url || ""),
        pinned: savedEdit ? !!savedEdit.pinned : !!post.pinned,
        unlisted: savedEdit ? !!savedEdit.unlisted : !!post.unlisted,
        isPage: savedEdit ? !!savedEdit.is_page : !!post.is_page,
        publishAt: savedEdit ? (Number(savedEdit.publish_at) || 0) : (Number(post.publish_at) || 0),
        dirty: !!savedEdit,
        saveState: savedEdit ? "saved" : "idle",
        comments: Array.isArray(res.comments) ? res.comments : [],
        blocks: [{ type: "text", text: "" }],
        activeBlockIdx: 0,
        activeSelStart: 0,
        activeSelEnd: 0,
        selectedImgIdx: -1,
        undoStack: [],
        redoStack: [],
        lastOpWasBlock: false,
        dragImgIdx: -1,
        dropTargetSlot: -1
      };
      $("input-title").value = savedEdit ? (savedEdit.title || "") : (post.title || "");
      $("opt-slug").value = savedEdit ? (savedEdit.slug || effSlug) : effSlug;
      $("opt-tags").value = savedEdit ? (savedEdit.tags || "") : (Array.isArray(post.tags) ? post.tags.join(", ") : "");
      $("opt-summary").value = savedEdit ? (savedEdit.summary || "") : (post.summary || "");
      if ($("opt-cover")) $("opt-cover").value = S.editor.coverUrl;
      $("live-notice").classList.add("hidden");
      $("del-row-idle").classList.remove("hidden");
      $("del-row-confirm").classList.add("hidden");
      loadBodyIntoBlocks(savedEdit ? (savedEdit.body_md || "") : (post.body_md || ""));
      setWriteTab("write");
      showPlace("write", push !== false);
      autoGrow($("input-title"));
      autoGrowEditorBlocks();
      if (savedEdit) toast("Restored your unpublished local edits.", "info");
    } catch (err) {
      if (myNav !== navSeq) return;
      /* Recoverable fallback: if live story was deleted elsewhere, open saved local edits so user work is NEVER stranded! */
      var savedEdit2 = (S.local.drafts || []).find(function (d) { return d.editing_slug === slug; });
      if (savedEdit2) {
        S.editor = {
          sessionSeq: ++editorSessionSeq,
          rev: S.editor.rev + 1,
          draftId: savedEdit2.id,
          activeSlug: savedEdit2.slug || slug,
          originalSlug: "",
          editingExisting: false,
          slugCustom: true,
          priceRaw: Number(savedEdit2.price_raw) || 0,
          coverUrl: savedEdit2.cover_url || "",
          pinned: !!savedEdit2.pinned,
          unlisted: !!savedEdit2.unlisted,
          isPage: !!savedEdit2.is_page,
          publishAt: Number(savedEdit2.publish_at) || 0,
          dirty: true,
          saveState: "saved",
          comments: [],
          blocks: [{ type: "text", text: "" }],
          activeBlockIdx: 0,
          activeSelStart: 0,
          activeSelEnd: 0,
          selectedImgIdx: -1,
          undoStack: [],
          redoStack: [],
          lastOpWasBlock: false,
          dragImgIdx: -1,
          dropTargetSlot: -1
        };
        $("input-title").value = savedEdit2.title || "";
        $("opt-slug").value = savedEdit2.slug || slug;
        $("opt-tags").value = savedEdit2.tags || "";
        $("opt-summary").value = savedEdit2.summary || "";
        if ($("opt-cover")) $("opt-cover").value = savedEdit2.cover_url || "";
        $("live-notice").classList.add("hidden");
        loadBodyIntoBlocks(savedEdit2.body_md || "");
        setWriteTab("write");
        showPlace("write", push !== false);
        autoGrow($("input-title"));
        autoGrowEditorBlocks();
        toast("Published story unavailable (" + cleanErrMsg(err) + "). Opened your saved local edits so you can republish.", "warn");
      } else {
        toast(cleanErrMsg(err), "error");
      }
    } finally {
      setBusy(false);
    }
  }

  function setWriteTab(tab) {
    S.writeTab = tab;
    var isPrev = (tab === "preview");
    $("tab-write").classList.toggle("active", !isPrev);
    $("tab-preview").classList.toggle("active", isPrev);
    $("pane-write").classList.toggle("hidden", isPrev);
    $("pane-preview").classList.toggle("hidden", !isPrev);
    if (isPrev) renderWritePreview();
    else { autoGrow($("input-title")); autoGrowEditorBlocks(); }
  }

  function renderWritePreview() {
    var title = $("input-title").value.trim() || "Untitled story";
    var body = $("input-body").value;
    var tags = $("opt-tags").value.split(",").map(function (t) { return t.trim(); }).filter(Boolean);
    var words = body.trim() ? body.trim().split(/\s+/).length : 0;
    var mins = Math.max(1, Math.round(words / 220));
    var vh = verifiedHandleForEp(ownServerEp());
    var authorLabel = displayAuthorName(S.own.meta && S.own.meta.author, vh, S.identity.pubkey, "You");
    $("preview-title").textContent = title;
    renderIdenticon($("preview-avatar"), S.identity.pubkey || authorLabel);
    $("preview-author").textContent = authorLabel;
    var metaParts = [];
    if (vh) metaParts.push("@" + vh + "@" + ownServerHost());
    metaParts.push(fmtDate(Math.floor(Date.now() / 1000)));
    metaParts.push(mins + " min read");
    $("preview-meta").textContent = metaParts.join(" · ");
    var tb = $("preview-tags");
    clearEl(tb);
    tb.classList.toggle("hidden", tags.length === 0);
    for (var i = 0; i < tags.length; i++) tb.appendChild(el("span", "tag-chip", "#" + tags[i]));
    renderMarkdown($("preview-body"), body || "_Nothing written yet._", {
      is_own: true,
      target: "blog",
      endpoint: ownServerEp(),
      gateway: ownServerGateway(),
      web_url: myLiveBlogUrl()
    });
    var prevCov = safeImgSrc(($("opt-cover") ? $("opt-cover").value.trim() : "") || S.editor.coverUrl);
    if (prevCov) {
      var pFig = el("figure", "story-cover");
      var pImg = document.createElement("img");
      pImg.src = prevCov;
      pImg.alt = title;
      pFig.appendChild(pImg);
      $("preview-body").insertBefore(pFig, $("preview-body").firstChild);
    }
  }

  function openPublishSheet() {
    if (S.inFlight.publish) return;
    if (hasUploadingBlock()) { toast("Wait for photo upload to finish before publishing.", "warn"); return; }
    syncBlocksToInputBody();
    var title = $("input-title").value.trim();
    var body = $("input-body").value;
    if (!title) { toast("Add a title before publishing.", "warn"); $("input-title").focus(); return; }
    if (!body.trim()) { toast("Write a few words before publishing.", "warn"); focusEditorBlock(0, 0); return; }

    var slug = $("opt-slug").value.trim() || slugify(title) || ("story-" + Date.now().toString(36));
    $("pub-sheet-heading").textContent = S.editor.editingExisting ? "Update published story?" : "Ready to publish?";
    $("btn-pub-confirm").textContent = S.editor.editingExisting ? "Update now" : "Publish now";
    $("pub-sheet-slug").value = slug;
    $("pub-sheet-summary").value = $("opt-summary").value.trim();
    $("pub-sheet-tags").value = $("opt-tags").value.trim();
    var curCover = ($("opt-cover") ? $("opt-cover").value.trim() : "") || S.editor.coverUrl || "";
    $("pub-sheet-cover").value = curCover;
    $("pub-sheet-pinned").checked = !!S.editor.pinned && !S.editor.isPage && !S.editor.unlisted;
    $("pub-sheet-unlisted").checked = !!S.editor.unlisted;
    $("pub-sheet-page").checked = !!S.editor.isPage;
    $("pub-sheet-listed").checked = !(S.local.prefs && S.local.prefs.listed === false);
    $("pub-sheet-host").textContent = ownServerHost();

    /* Scheduled publish & cross-blog mentions */
    var schEl = $("pub-sheet-schedule");
    if (schEl) {
      if (S.editor.publishAt && S.editor.publishAt > Math.floor(Date.now() / 1000)) {
        var dt = new Date(S.editor.publishAt * 1000);
        var pad2 = function (x) { return String(x).padStart(2, "0"); };
        schEl.value = dt.getFullYear() + "-" + pad2(dt.getMonth() + 1) + "-" + pad2(dt.getDate()) + "T" + pad2(dt.getHours()) + ":" + pad2(dt.getMinutes());
      } else {
        schEl.value = "";
      }
    }
    var detectedMentions = extractExternalBlogMentions(body);
    var mRow = $("pub-mentions-row");
    if (mRow) {
      mRow.classList.toggle("hidden", detectedMentions.length === 0);
      if (detectedMentions.length > 0) {
        $("pub-mentions-label").textContent = "Send signed mention ping to " + detectedMentions.length + (detectedMentions.length === 1 ? " referenced CES blog" : " referenced CES blogs");
        $("pub-sheet-mentions").checked = true;
      }
    }

    /* Cover quick-picks from story photos & uploaded media */
    var picksBox = $("pub-cover-picks");
    clearEl(picksBox);
    var candUrls = [];
    var pushCand = function (u) {
      if (u && /^https:\/\//i.test(u) && candUrls.indexOf(u) < 0) candUrls.push(u);
    };
    var bs = S.editor.blocks || [];
    for (var bi = 0; bi < bs.length; bi++) {
      if (bs[bi] && bs[bi].type === "image" && bs[bi].url) pushCand(bs[bi].url);
    }
    var med = S.local.media || [];
    for (var mi = 0; mi < med.length && candUrls.length < 8; mi++) {
      if (med[mi] && /\.(png|jpe?g|gif|webp)$/i.test(med[mi].name || "")) pushCand(med[mi].url);
    }
    var paintCoverPicks = function () {
      var cur = $("pub-sheet-cover").value.trim();
      var btns = picksBox.querySelectorAll("button.cover-pick-btn");
      for (var i = 0; i < btns.length; i++) {
        btns[i].classList.toggle("selected", btns[i].dataset.url === cur);
      }
    };
    if (candUrls.length > 0) {
      picksBox.classList.remove("hidden");
      for (var ci = 0; ci < candUrls.length; ci++) {
        (function (u) {
          var src = safeImgSrc(S.previewMap[u] || u);
          if (!src) return;
          var btn = el("button", "cover-pick-btn hidden");
          btn.type = "button";
          btn.dataset.url = u;
          btn.title = "Use as cover image";
          var im = document.createElement("img");
          im.src = src;
          im.alt = "";
          im.addEventListener("load", function () { btn.classList.remove("hidden"); });
          im.addEventListener("error", function () {
            if (btn.parentNode) btn.parentNode.removeChild(btn);
          });
          btn.appendChild(im);
          btn.addEventListener("click", function () {
            $("pub-sheet-cover").value = ($("pub-sheet-cover").value.trim() === u) ? "" : u;
            paintCoverPicks();
          });
          picksBox.appendChild(btn);
        })(candUrls[ci]);
      }
      var clrCov = el("button", "btn-text-xs", "Clear");
      clrCov.type = "button";
      clrCov.addEventListener("click", function () { $("pub-sheet-cover").value = ""; paintCoverPicks(); });
      picksBox.appendChild(clrCov);
      $("pub-sheet-cover").oninput = paintCoverPicks;
      paintCoverPicks();
    } else {
      picksBox.classList.add("hidden");
    }

    var syncVisibilityFlags = function () {
      var isPg = $("pub-sheet-page").checked;
      var isUnl = $("pub-sheet-unlisted").checked;
      $("pub-sheet-pinned").disabled = (isPg || isUnl);
      if (isPg || isUnl) $("pub-sheet-pinned").checked = false;
    };
    $("pub-sheet-page").onchange = syncVisibilityFlags;
    $("pub-sheet-unlisted").onchange = syncVisibilityFlags;
    syncVisibilityFlags();

    var baseNote = S.own.initialized
      ? "Anyone can extend this piece later from its page."
      : "First publish deploys your personal CES blog (~1-2s), then publishes this story.";

    /* Populate Pay-Per-Read price selector */
    S.publishPriceRaw = Number(S.editor.priceRaw) || 0;
    var pBox = $("pub-price-tiers");
    var pCustRow = $("pub-price-custom-row");
    var pCustIn = $("pub-price-custom");
    var pHint = $("pub-price-hint");
    clearEl(pBox);
    var pricePresets = [
      { label: "Free", raw: 0 },
      { label: "10M", raw: 10000000 },
      { label: "50M", raw: 50000000 },
      { label: "250M", raw: 250000000 },
      { label: "Custom", raw: -1 }
    ];
    var isPresetPrice = function (v) {
      return v === 0 || v === 10000000 || v === 50000000 || v === 250000000;
    };
    var customMode = !isPresetPrice(S.publishPriceRaw);
    pCustIn.value = customMode ? String(Math.round(S.publishPriceRaw / 1000000)) : "";
    var paintPrices = function () {
      var btns = pBox.querySelectorAll("button.price-tier");
      for (var pi = 0; pi < btns.length; pi++) {
        var rv = Number(btns[pi].getAttribute("data-price"));
        var sel = (rv === -1) ? customMode : (!customMode && rv === S.publishPriceRaw);
        btns[pi].classList.toggle("selected", sel);
      }
      pCustRow.classList.toggle("hidden", !customMode);
      pHint.textContent = S.publishPriceRaw > 0
        ? ("Paid on CES (" + fmtRawCompact(S.publishPriceRaw) + " to unlock in Shimu; 90% to your wallet, 10% story rent). Free teaser on Web.")
        : "Free on CES and full-text open on the public Web gateway.";
    };
    for (var pti = 0; pti < pricePresets.length; pti++) {
      (function (pr) {
        var b = el("button", "price-tier", pr.label);
        b.type = "button";
        b.setAttribute("data-price", String(pr.raw));
        b.addEventListener("click", function () {
          if (pr.raw === -1) {
            customMode = true;
            var mv = parseFloat(pCustIn.value);
            S.publishPriceRaw = (isFinite(mv) && mv >= 1) ? Math.round(mv * 1000000) : 100000000;
            if (!pCustIn.value) pCustIn.value = String(Math.round(S.publishPriceRaw / 1000000));
            paintPrices();
            pCustIn.focus();
          } else {
            customMode = false;
            S.publishPriceRaw = pr.raw;
            paintPrices();
          }
        });
        pBox.appendChild(b);
      })(pricePresets[pti]);
    }
    pCustIn.oninput = function () {
      var mv = parseFloat(pCustIn.value);
      S.publishPriceRaw = (isFinite(mv) && mv >= 1) ? Math.round(mv * 1000000) : 0;
      paintPrices();
    };
    paintPrices();

    /* Populate concave endowment tiers */
    var storedEst = Math.max(220, body.length + title.length + 220);
    var ratePerDay = storedEst * 1500;
    var stdRaw = computeConcaveEndow(storedEst);
    var maxAvail = (typeof S.identity.budget_remaining === "number" && S.identity.budget_remaining > 0)
      ? Math.max(0, S.identity.budget_remaining - 4000000)
      : 200000000;

    var tiers = [];
    if (S.editor.editingExisting) {
      $("pub-endow-label").textContent = "Horizon top-up";
      var t30 = roundRawStep(Math.max(5000000, ratePerDay * 30));
      var t90 = roundRawStep(Math.max(15000000, ratePerDay * 90));
      tiers.push({ name: "Keep current", horizon: "No extra deposit", raw: 0 });
      if (t30 <= maxAvail) tiers.push({ name: "+30 days", horizon: "Add ~1 month", raw: t30 });
      if (t90 <= maxAvail && t90 !== t30) tiers.push({ name: "+90 days", horizon: "Add ~3 months", raw: t90 });
      S.publishEndowRaw = 0;
    } else {
      $("pub-endow-label").textContent = "Initial horizon";
      var s1 = Math.min(stdRaw, maxAvail >= 6000000 ? Math.floor(maxAvail / 1000000) * 1000000 : 0);
      var s2 = Math.min(roundRawStep(stdRaw * 2.5), maxAvail >= 12000000 ? Math.floor(maxAvail / 1000000) * 1000000 : s1);
      var s3 = Math.min(roundRawStep(stdRaw * 5), maxAvail >= 24000000 ? Math.floor(maxAvail / 1000000) * 1000000 : s2);
      var addTier = function (name, raw) {
        if (tiers.some(function (x) { return x.raw === raw; })) return;
        var secs = raw > 0 ? Math.floor((raw / ratePerDay) * 86400) : (2 * 86400);
        tiers.push({ name: name, horizon: raw > 0 ? fmtHorizonTarget(secs) : "2-day minimal", raw: raw });
      };
      addTier("Standard", s1);
      addTier("Extended", s2);
      addTier("Archive", s3);
      S.publishEndowRaw = tiers[0] ? tiers[0].raw : 0;
    }

    var tBox = $("pub-endow-tiers");
    clearEl(tBox);
    var paintTiers = function () {
      var btns = tBox.querySelectorAll("button.endow-tier");
      for (var bi = 0; bi < btns.length; bi++) {
        var r = Number(btns[bi].getAttribute("data-raw"));
        btns[bi].classList.toggle("selected", r === S.publishEndowRaw);
      }
    };
    for (var ti = 0; ti < tiers.length; ti++) {
      (function (tr) {
        var b = el("button", "endow-tier" + (tr.raw === S.publishEndowRaw ? " selected" : ""));
        b.type = "button";
        b.setAttribute("data-raw", String(tr.raw));
        b.appendChild(el("span", "endow-tier-name", tr.name));
        b.appendChild(el("span", "endow-tier-horizon", tr.horizon));
        b.appendChild(el("span", "endow-tier-cost", tr.raw > 0 ? fmtRawCompact(tr.raw) : "0 raw"));
        b.addEventListener("click", function () {
          S.publishEndowRaw = tr.raw;
          paintTiers();
        });
        tBox.appendChild(b);
      })(tiers[ti]);
    }

    var updateSheetUrl = function () {
      var sl = slugify($("pub-sheet-slug").value) || (S.editor.editingExisting ? S.editor.originalSlug : slug);
      var base = myProjectedBlogUrl();
      $("pub-sheet-url").textContent = base ? joinUrl(base, sl) : ("/" + sl);
      if (S.editor.editingExisting && S.editor.originalSlug && sl !== S.editor.originalSlug) {
        $("pub-sheet-note").textContent = "Note: Renaming /" + S.editor.originalSlug + " → /" + sl + " moves the story URL; existing responses on the old URL are not migrated.";
      } else {
        $("pub-sheet-note").textContent = baseNote;
      }
    };
    $("pub-sheet-slug").oninput = updateSheetUrl;
    updateSheetUrl();
    openOverlay("modal-publish");
  }

  function renderOptAssets() {
    var box = $("opt-assets-list");
    clearEl(box);
    var media = S.local.media || [];
    if (!media.length) {
      box.className = "muted-empty";
      box.textContent = "Drop or paste an image onto your story to publish it on CES.";
      return;
    }
    box.className = "";
    for (var i = 0; i < Math.min(20, media.length); i++) {
      (function (a) {
        var row = el("div", "asset-item");
        row.appendChild(el("span", "asset-name", a.name));
        var btn = el("button", "btn-sm", "Insert");
        btn.type = "button";
        btn.addEventListener("click", function () {
          closeOverlays();
          if (/\.(png|jpe?g|gif|webp)$/i.test(a.name || "") && a.url) {
            insertImageBlockAtCursor("", a.url, S.previewMap[a.url] || "", false);
          } else {
            var ta = getActiveBodyTextarea();
            if (ta) insertAtCursor(ta, "\n\n" + (a.snippet || a.url) + "\n");
          }
          toast("Inserted " + a.name, "info");
        });
        row.appendChild(btn);
        box.appendChild(row);
      })(media[i]);
    }
  }

  function renderOptComments() {
    var box = $("opt-comments-list");
    clearEl(box);
    var cs = S.editor.comments || [];
    $("opt-comments-count").textContent = String(cs.length);
    if (!cs.length) {
      box.className = "muted-empty";
      box.textContent = "No responses on this story yet.";
      return;
    }
    box.className = "";
    for (var i = 0; i < cs.length; i++) {
      (function (c) {
        var card = el("div", "comment-card");
        var head = el("div", "comment-head");
        head.appendChild(el("strong", "", c.author_name || "Reader"));
        head.appendChild(makeTtlPill(c.ttl_s, 7));
        card.appendChild(head);
        card.appendChild(el("p", "comment-body", c.body || ""));
        var acts = el("div", "comment-actions");
        var kb = el("button", "btn-sm", "Keep (+7d)");
        kb.type = "button";
        kb.addEventListener("click", function () { keepComment({ target: "blog", endpoint: ownServerEp(), is_own: true }, S.editor.activeSlug, c.id); });
        var db = el("button", "btn-danger", "Delete");
        db.type = "button";
        db.addEventListener("click", function () { deleteOwnComment(S.editor.activeSlug, c.id); });
        acts.appendChild(kb);
        acts.appendChild(db);
        card.appendChild(acts);
        box.appendChild(card);
      })(cs[i]);
    }
  }

  /* ---- Linear-Time Pure-DOM Markdown Renderer (Zero Backtracking, Balanced URL Parens, _italic_, Nested Lists) ---- */
  function safeImgSrc(rawUrl) {
    if (!rawUrl) return null;
    if (S.previewMap[rawUrl]) return S.previewMap[rawUrl];
    if (/^(data:image\/(png|jpeg|gif|webp);base64,|blob:|media\/|\/a\/)/i.test(rawUrl)) return rawUrl;
    var orig = originOf(rawUrl);
    if (orig && trustedGatewayOrigins().indexOf(orig) >= 0) return rawUrl;
    return null;
  }

  function handleMarkdownLinkClick(href, blogCtx) {
    var relM = String(href || "").match(/^(?:\.\/)?([a-z0-9][a-z0-9-]{0,63})\/?(?:#.*)?$/i);
    if (relM && blogCtx && !/^(t|api|assets|health)$/i.test(relM[1])) {
      if (blogCtx.is_own) openOwnArticle(relM[1].toLowerCase());
      else visitBlog(blogCtx.target, blogCtx.endpoint || "", relM[1].toLowerCase());
      return;
    }
    var orig = originOf(href);
    if (orig && trustedGatewayOrigins().indexOf(orig) >= 0 && /\/(@[^\/]+\/blog|service\/|h\/[0-9a-f]{64}\/blog)/i.test(href)) {
      visitBlog(href, "", "");
      return;
    }
    shimu.open(href).catch(function () {});
  }

  function parseBalancedHref(s, openParenIdx) {
    var depth = 0, i = openParenIdx + 1;
    while (i < s.length) {
      var ch = s[i];
      if (ch === "(") depth++;
      else if (ch === ")") {
        if (depth === 0) return { href: s.slice(openParenIdx + 1, i).trim(), end: i + 1 };
        depth--;
      } else if (ch === " " || ch === "\t" || ch === "\n") {
        break;
      }
      i++;
    }
    return null;
  }

  function appendInlines(parent, text, blogCtx, fnCtx) {
    var s = String(text || "");
    var n = s.length, i = 0, buf = "";
    var flush = function () { if (buf) { parent.appendChild(document.createTextNode(buf)); buf = ""; } };

    while (i < n) {
      var ch = s[i];

      /* Inline code `...` */
      if (ch === "`") {
        var cEnd = s.indexOf("`", i + 1);
        if (cEnd > i + 1) {
          flush();
          parent.appendChild(el("code", "", s.slice(i + 1, cEnd)));
          i = cEnd + 1;
          continue;
        }
      }

      /* Wiki link [[slug]] or [[slug|Label]] */
      if (ch === "[" && s[i + 1] === "[") {
        var wEnd = s.indexOf("]]", i + 2);
        if (wEnd > i + 2 && (wEnd - i) <= 160) {
          var wInner = s.slice(i + 2, wEnd);
          var bar = wInner.indexOf("|");
          var wSlug = (bar >= 0 ? wInner.slice(0, bar) : wInner).trim().toLowerCase();
          if (/^[a-z0-9][a-z0-9-]{0,63}$/.test(wSlug)) {
            var wLabel = bar >= 0 ? wInner.slice(bar + 1).trim() : "";
            if (!wLabel && blogCtx && Array.isArray(blogCtx.posts)) {
              for (var wi = 0; wi < blogCtx.posts.length; wi++) {
                if (blogCtx.posts[wi] && blogCtx.posts[wi].slug === wSlug) {
                  wLabel = blogCtx.posts[wi].title || wSlug;
                  break;
                }
              }
            }
            flush();
            var wa = el("a", "wikilink", wLabel || wSlug);
            wa.href = "#";
            (function (targetSlug) {
              wa.addEventListener("click", function (ev) {
                ev.preventDefault();
                if (blogCtx) openReadPost(blogCtx, targetSlug);
              });
            })(wSlug);
            parent.appendChild(wa);
            i = wEnd + 2;
            continue;
          }
        }
      }

      /* Footnote inline reference [^id] */
      if (ch === "[" && s[i + 1] === "^" && fnCtx) {
        var fEnd = s.indexOf("]", i + 2);
        if (fEnd > i + 2 && (fEnd - i - 2) <= 24) {
          var fid = s.slice(i + 2, fEnd);
          if (/^[A-Za-z0-9_-]+$/.test(fid) && Object.prototype.hasOwnProperty.call(fnCtx.defs, fid)) {
            var fnum = fnCtx.num[fid];
            if (!fnum) {
              fnum = fnCtx.order.length + 1;
              fnCtx.num[fid] = fnum;
              fnCtx.order.push(fid);
            }
            var rcnt = (fnCtx.refCnt[fid] || 0) + 1;
            fnCtx.refCnt[fid] = rcnt;
            flush();
            var sup = el("sup", "fn-ref");
            sup.id = (rcnt === 1) ? ("fnref-" + fnum) : ("fnref-" + fnum + "-" + rcnt);
            var fa = document.createElement("a");
            fa.href = "#fn-" + fnum;
            fa.textContent = String(fnum);
            (function (targetId) {
              fa.addEventListener("click", function (ev) {
                ev.preventDefault();
                var tEl = document.getElementById(targetId);
                if (tEl && typeof tEl.scrollIntoView === "function") tEl.scrollIntoView({ behavior: "smooth", block: "center" });
              });
            })("fn-" + fnum);
            sup.appendChild(fa);
            parent.appendChild(sup);
            i = fEnd + 1;
            continue;
          }
        }
      }

      /* Image ![alt](url) or Link [label](url) with balanced parens */
      if ((ch === "!" && s[i + 1] === "[") || ch === "[") {
        var isImg = (ch === "!");
        var lbStart = isImg ? i + 2 : i + 1;
        var lbEnd = s.indexOf("]", lbStart);
        if (lbEnd >= lbStart && s[lbEnd + 1] === "(") {
          var parsedH = parseBalancedHref(s, lbEnd + 1);
          if (parsedH && parsedH.href) {
            var label = s.slice(lbStart, lbEnd);
            var href = parsedH.href;
            flush();
            if (isImg) {
              var resolved = safeImgSrc(href);
              if (resolved) {
                var img = document.createElement("img");
                img.className = "inline-img";
                img.src = resolved;
                img.alt = label;
                img.loading = "lazy";
                parent.appendChild(img);
              } else {
                parent.appendChild(el("span", "tag-chip", "[Image: " + (label || href) + "]"));
              }
            } else if (/^(https?:\/\/|\.\.?\/|\/)/i.test(href)) {
              var a = document.createElement("a");
              a.textContent = label;
              a.href = /^https?:\/\//i.test(href) ? href : "#";
              a.rel = "noopener noreferrer";
              a.title = href;
              (function (u) {
                a.addEventListener("click", function (ev) {
                  ev.preventDefault();
                  handleMarkdownLinkClick(u, blogCtx);
                });
              })(href);
              parent.appendChild(a);
            } else {
              parent.appendChild(document.createTextNode(label));
            }
            i = parsedH.end;
            continue;
          }
        }
      }

      /* Bold + Italic ***...*** */
      if (ch === "*" && s[i + 1] === "*" && s[i + 2] === "*") {
        var biEnd = s.indexOf("***", i + 3);
        if (biEnd > i + 3) {
          flush();
          var stBi = el("strong", "");
          var emBi = el("em", "");
          appendInlines(emBi, s.slice(i + 3, biEnd), blogCtx, fnCtx);
          stBi.appendChild(emBi);
          parent.appendChild(stBi);
          i = biEnd + 3;
          continue;
        }
      }

      /* Bold **...** */
      if (ch === "*" && s[i + 1] === "*") {
        var bEnd = s.indexOf("**", i + 2);
        if (bEnd > i + 2) {
          flush();
          var st = el("strong", "");
          appendInlines(st, s.slice(i + 2, bEnd), blogCtx, fnCtx);
          parent.appendChild(st);
          i = bEnd + 2;
          continue;
        }
      }

      /* Strikethrough ~~...~~ */
      if (ch === "~" && s[i + 1] === "~") {
        var dEnd = s.indexOf("~~", i + 2);
        if (dEnd > i + 2) {
          flush();
          var dl = el("del", "");
          appendInlines(dl, s.slice(i + 2, dEnd), blogCtx, fnCtx);
          parent.appendChild(dl);
          i = dEnd + 2;
          continue;
        }
      }

      /* Italic *...* or _..._ (word-boundary safe for underscores in snake_case!) */
      if (ch === "*" && s[i + 1] !== " " && s[i + 1] !== "*") {
        var iEnd = s.indexOf("*", i + 1);
        if (iEnd > i + 1 && s[iEnd - 1] !== " ") {
          flush();
          var em = el("em", "");
          appendInlines(em, s.slice(i + 1, iEnd), blogCtx, fnCtx);
          parent.appendChild(em);
          i = iEnd + 1;
          continue;
        }
      }
      if (ch === "_" && (i === 0 || !/[A-Za-z0-9]/.test(s[i - 1])) && s[i + 1] !== " " && s[i + 1] !== "_") {
        var uEnd = s.indexOf("_", i + 1);
        if (uEnd > i + 1 && s[uEnd - 1] !== " " && (uEnd + 1 >= n || !/[A-Za-z0-9]/.test(s[uEnd + 1]))) {
          flush();
          var em2 = el("em", "");
          appendInlines(em2, s.slice(i + 1, uEnd), blogCtx, fnCtx);
          parent.appendChild(em2);
          i = uEnd + 1;
          continue;
        }
      }

      buf += ch;
      i++;
    }
    flush();
  }

  function parseStandaloneImageLine(tr) {
    if (!tr || tr.slice(0, 2) !== "![") return null;
    var lbEnd = tr.indexOf("]", 2);
    if (lbEnd < 2 || tr[lbEnd + 1] !== "(") return null;
    var parsedH = parseBalancedHref(tr, lbEnd + 1);
    if (!parsedH || !parsedH.href || parsedH.end !== tr.length) return null;
    return { alt: tr.slice(2, lbEnd), href: parsedH.href };
  }

  function appendMultilineInlines(parent, lineArr, blogCtx, fnCtx) {
    for (var k = 0; k < lineArr.length; k++) {
      if (k > 0) parent.appendChild(document.createElement("br"));
      appendInlines(parent, lineArr[k], blogCtx, fnCtx);
    }
  }

  function headingAnchorId(text, usedIds) {
    var sl = slugify(text).slice(0, 48) || "section";
    var base = "sec-" + sl;
    var id = base, n = 2;
    while (usedIds[id]) { id = base + "-" + n; n++; }
    usedIds[id] = true;
    return id;
  }

  function renderMarkdown(container, md, blogCtx, canonicalUrl) {
    clearEl(container);
    var rawLines = String(md || "").replace(/\r\n?/g, "\n").split("\n");

    /* Pass 1: extract [^id]: footnote definitions (outside fenced code blocks) */
    var fnCtx = { defs: Object.create(null), order: [], num: Object.create(null), refCnt: Object.create(null) };
    var lines = [];
    var scanCode = false;
    var activeFnId = "";
    for (var rli = 0; rli < rawLines.length; rli++) {
      var rln = rawLines[rli];
      var rtr = rln.trim();
      if (/^```/.test(rtr)) {
        scanCode = !scanCode;
        activeFnId = "";
        lines.push(rln);
      } else if (scanCode) {
        lines.push(rln);
      } else {
        var fm = rln.match(/^\[\^([A-Za-z0-9_-]{1,24})\]:\s*(.*)$/);
        if (fm) {
          fnCtx.defs[fm[1]] = fm[2].trim();
          activeFnId = fm[1];
        } else if (activeFnId && (/^(\s{2,}|\t)/.test(rln)) && rtr) {
          fnCtx.defs[activeFnId] = fnCtx.defs[activeFnId] ? (fnCtx.defs[activeFnId] + " " + rtr) : rtr;
        } else {
          activeFnId = "";
          lines.push(rln);
        }
      }
    }

    var toc = [];
    var usedIds = Object.create(null);
    var i = 0;
    while (i < lines.length) {
      var ln = lines[i];
      var tr = ln.trim();
      if (!tr) { i++; continue; }
      if (/^<!--\s*more\s*-->$/i.test(tr)) {
        if (S.place === "write" && S.writeTab === "preview") {
          container.appendChild(el("div", "preview-break-rule", "Free preview ends here (paid readers unlock below)"));
        }
        i++; continue;
      }
      if (/^```/.test(tr)) {
        var rawLang = tr.slice(3).trim().split(/\s+/)[0] || "";
        var cleanLang = rawLang.replace(/[^A-Za-z0-9+_.-]/g, "").slice(0, 24);
        var cl = []; i++;
        while (i < lines.length && !/^```/.test(lines[i].trim())) { cl.push(lines[i]); i++; }
        if (i < lines.length) i++;
        var codeText = cl.join("\n");
        var wrap = el("div", "code-block");
        var head = el("div", "code-head");
        head.appendChild(el("span", "code-lang-lbl", cleanLang || "code"));
        var cpBtn = el("button", "code-copy-btn", "Copy");
        cpBtn.type = "button";
        (function (rawCode, btnEl) {
          btnEl.addEventListener("click", function () {
            copyText(rawCode, "Copied code", true);
            btnEl.textContent = "Copied";
            setTimeout(function () { btnEl.textContent = "Copy"; }, 1400);
          });
        })(codeText, cpBtn);
        head.appendChild(cpBtn);
        wrap.appendChild(head);
        var pre = el("pre", "");
        pre.appendChild(el("code", "", codeText));
        wrap.appendChild(pre);
        container.appendChild(wrap);
        continue;
      }
      var hm = ln.match(/^(#{1,4})\s+(.+)$/);
      if (hm) {
        var hlev = hm[1].length;
        var htxt = hm[2].trim();
        var h = el("h" + hlev, "");
        appendInlines(h, htxt, blogCtx, fnCtx);
        if (hlev === 2 || hlev === 3) {
          var hid = headingAnchorId(htxt, usedIds);
          h.id = hid;
          toc.push({ level: hlev, id: hid, text: htxt });
          var anc = el("button", "h-anchor", "#");
          anc.type = "button";
          anc.title = "Copy link to section";
          (function (secId) {
            anc.addEventListener("click", function () {
              var targetEl = document.getElementById(secId);
              if (targetEl && typeof targetEl.scrollIntoView === "function") targetEl.scrollIntoView({ behavior: "smooth", block: "start" });
              if (canonicalUrl) copyText(canonicalUrl + "#" + secId, "Copied section link");
              else toast("Jumped to #" + secId, "info");
            });
          })(hid);
          h.appendChild(anc);
        }
        container.appendChild(h);
        i++; continue;
      }
      var simg = parseStandaloneImageLine(tr);
      if (simg) {
        var resolvedS = safeImgSrc(simg.href);
        if (resolvedS) {
          var figS = el("figure", "");
          var imgS = document.createElement("img");
          imgS.src = resolvedS;
          imgS.alt = simg.alt;
          imgS.loading = "lazy";
          imgS.title = "View full image";
          (function (uSrc, uAlt, uHref) {
            imgS.addEventListener("click", function () {
              openImageLightbox({ src: uSrc, name: uAlt || "Image", sub: "", url: uHref });
            });
          })(resolvedS, simg.alt, simg.href);
          figS.appendChild(imgS);
          if (!isRawImageFilename(simg.alt)) figS.appendChild(el("figcaption", "", simg.alt));
          container.appendChild(figS);
        } else {
          var pf = el("p", "");
          pf.appendChild(el("span", "tag-chip", "[Image: " + (simg.alt || simg.href) + "]"));
          container.appendChild(pf);
        }
        i++; continue;
      }
      if (/^([-*_])\1{2,}\s*$/.test(tr)) {
        container.appendChild(document.createElement("hr"));
        i++; continue;
      }
      if (/^>\s?/.test(ln)) {
        var ql = [];
        while (i < lines.length && /^>\s?/.test(lines[i])) { ql.push(lines[i].replace(/^>\s?/, "")); i++; }
        var bq = el("blockquote", "");
        var qpara = [];
        var flushQ = function () {
          if (!qpara.length) return;
          var qp = el("p", "");
          appendMultilineInlines(qp, qpara, blogCtx, fnCtx);
          bq.appendChild(qp);
          qpara = [];
        };
        for (var qi = 0; qi < ql.length; qi++) {
          if (!ql[qi].trim()) flushQ();
          else qpara.push(ql[qi]);
        }
        flushQ();
        container.appendChild(bq);
        continue;
      }
      /* Unordered list (supports 2+ space nested sub-items) */
      if (/^\s*[-*+]\s+/.test(ln)) {
        var ul = el("ul", "");
        var lastLi = null;
        while (i < lines.length && /^\s*[-*+]\s+/.test(lines[i])) {
          var indent = lines[i].match(/^(\s*)/)[1].length;
          var content = lines[i].replace(/^\s*[-*+]\s+/, "");
          var li = el("li", "");
          appendInlines(li, content, blogCtx, fnCtx);
          if (indent >= 2 && lastLi) {
            var subUl = lastLi.querySelector("ul");
            if (!subUl) { subUl = el("ul", ""); lastLi.appendChild(subUl); }
            subUl.appendChild(li);
          } else {
            ul.appendChild(li);
            lastLi = li;
          }
          i++;
        }
        container.appendChild(ul);
        continue;
      }
      /* Ordered list (preserves explicit starting number across blank lines!) */
      var olm = ln.match(/^\s*(\d+)\.\s+/);
      if (olm) {
        var ol = el("ol", "");
        var startNum = parseInt(olm[1], 10);
        if (startNum > 1) ol.setAttribute("start", String(startNum));
        while (i < lines.length && /^\s*\d+\.\s+/.test(lines[i])) {
          var oli = el("li", "");
          appendInlines(oli, lines[i].replace(/^\s*\d+\.\s+/, ""), blogCtx, fnCtx);
          ol.appendChild(oli); i++;
        }
        container.appendChild(ol);
        continue;
      }
      if (/^\|.+\|$/.test(tr) && i + 1 < lines.length && /^\|[\s:|-]+\|$/.test(lines[i + 1].trim())) {
        var parseRow = function (r) { return r.trim().replace(/^\|/, "").replace(/\|$/, "").split("|").map(function (c) { return c.trim(); }); };
        var tw = el("div", "table-wrap");
        var tbl = el("table", ""), thead = el("thead", ""), trh = el("tr", "");
        var hc = parseRow(ln);
        for (var hi = 0; hi < hc.length; hi++) { var th = el("th", ""); appendInlines(th, hc[hi], blogCtx, fnCtx); trh.appendChild(th); }
        thead.appendChild(trh); tbl.appendChild(thead); i += 2;
        var tbody = el("tbody", "");
        while (i < lines.length && /^\|.+\|$/.test(lines[i].trim())) {
          var trEl = el("tr", ""), cells = parseRow(lines[i]);
          for (var ci = 0; ci < cells.length; ci++) { var td = el("td", ""); appendInlines(td, cells[ci], blogCtx, fnCtx); trEl.appendChild(td); }
          tbody.appendChild(trEl); i++;
        }
        tbl.appendChild(tbody); tw.appendChild(tbl); container.appendChild(tw);
        continue;
      }
      var pl = [lines[i++]];
      while (i < lines.length && lines[i].trim() &&
             !/^(#{1,4}\s+|```|>\s?|\s*[-*+]\s+|\s*\d+\.\s+|([-*_])\1{2,}\s*$|\|.+\|$)/.test(lines[i]) &&
             !parseStandaloneImageLine(lines[i].trim())) {
        pl.push(lines[i++]);
      }
      var p = el("p", "");
      appendMultilineInlines(p, pl, blogCtx, fnCtx);
      container.appendChild(p);
    }

    /* Automatic collapsible Table of Contents when >= 3 headings */
    if (toc.length >= 3) {
      var tocDet = el("details", "toc-box");
      tocDet.appendChild(el("summary", "", "Contents (" + toc.length + ")"));
      var tocUl = el("ul", "toc-list");
      for (var tci = 0; tci < toc.length; tci++) {
        (function (tItem) {
          var tli = el("li", tItem.level === 3 ? "toc-sub" : "");
          var ta = document.createElement("a");
          ta.href = "#" + tItem.id;
          ta.textContent = tItem.text;
          ta.addEventListener("click", function (ev) {
            ev.preventDefault();
            var targetEl = document.getElementById(tItem.id);
            if (targetEl && typeof targetEl.scrollIntoView === "function") targetEl.scrollIntoView({ behavior: "smooth", block: "start" });
          });
          tli.appendChild(ta);
          tocUl.appendChild(tli);
        })(toc[tci]);
      }
      tocDet.appendChild(tocUl);
      container.insertBefore(tocDet, container.firstChild);
    }

    /* Footnotes section */
    if (fnCtx.order.length > 0) {
      var fnSec = el("section", "footnotes");
      fnSec.setAttribute("aria-label", "Footnotes");
      var fnOl = el("ol", "");
      for (var fni = 0; fni < fnCtx.order.length; fni++) {
        (function (fid2, num2) {
          var fli = el("li", "");
          fli.id = "fn-" + num2;
          var fp = el("p", "");
          appendInlines(fp, fnCtx.defs[fid2] || "", blogCtx, null);
          var back = document.createElement("a");
          back.className = "fn-back";
          back.href = "#fnref-" + num2;
          back.textContent = "↩";
          back.setAttribute("aria-label", "Back to reference");
          back.addEventListener("click", function (ev) {
            ev.preventDefault();
            var refEl = document.getElementById("fnref-" + num2);
            if (refEl && typeof refEl.scrollIntoView === "function") refEl.scrollIntoView({ behavior: "smooth", block: "center" });
          });
          fp.appendChild(document.createTextNode(" "));
          fp.appendChild(back);
          fli.appendChild(fp);
          fnOl.appendChild(fli);
        })(fnCtx.order[fni], fni + 1);
      }
      fnSec.appendChild(fnOl);
      container.appendChild(fnSec);
    }
  }

  /* ---- Undo-Preserving Editor Insertion & Formatting ---- */
  function replaceRangePreserveUndo(ta, start, end, text) {
    if (!ta) return;
    ta.focus();
    ta.setSelectionRange(start, end);
    var ok = false;
    try { ok = !!document.execCommand("insertText", false, text); } catch (_e) { ok = false; }
    if (!ok) {
      var v = ta.value;
      ta.value = v.slice(0, start) + text + v.slice(end);
      ta.setSelectionRange(start + text.length, start + text.length);
    }
    var bi = Number(ta.dataset.blockIdx);
    if (!isNaN(bi) && S.editor.blocks && S.editor.blocks[bi] && S.editor.blocks[bi].type === "text") {
      S.editor.blocks[bi].text = ta.value;
      S.editor.activeBlockIdx = bi;
    }
    S.editor.activeSelStart = ta.selectionStart || 0;
    S.editor.activeSelEnd = ta.selectionEnd || 0;
    S.editor.rev++;
    S.editor.dirty = true;
    autoGrow(ta);
    syncBlocksToInputBody();
    updateEditorCounts();
    persistCurrentDraftLocal(false);
  }

  function insertAtCursor(ta, text) {
    if (!ta) ta = getActiveBodyTextarea();
    if (!ta) return;
    var s = (document.activeElement === ta)
      ? (ta.selectionStart || 0)
      : Math.min(ta.value.length, (typeof S.editor.activeSelStart === "number" ? S.editor.activeSelStart : ta.value.length));
    var e = (document.activeElement === ta)
      ? (ta.selectionEnd || s)
      : Math.max(s, Math.min(ta.value.length, (typeof S.editor.activeSelEnd === "number" ? S.editor.activeSelEnd : s)));
    replaceRangePreserveUndo(ta, s, e, text);
  }

  function wrapSelection(ta, before, after, placeholder) {
    if (!ta) ta = getActiveBodyTextarea();
    if (!ta) return;
    var s = (document.activeElement === ta) ? (ta.selectionStart || 0) : Math.min(ta.value.length, S.editor.activeSelStart || 0);
    var e = (document.activeElement === ta) ? (ta.selectionEnd || s) : Math.min(ta.value.length, S.editor.activeSelEnd || s);
    var sel = ta.value.slice(s, e) || placeholder;
    replaceRangePreserveUndo(ta, s, e, before + sel + after);
    ta.setSelectionRange(s + before.length, s + before.length + sel.length);
    S.editor.activeSelStart = s + before.length;
    S.editor.activeSelEnd = s + before.length + sel.length;
  }

  /* ---- Automatic Client-Side Canvas Downscaling for Large Images (>880 KB) ---- */
  function maybeDownscaleImage(file) {
    if (!file || !/^image\/(png|jpeg|webp)$/i.test(file.type || "") || file.size <= MAX_UPLOAD_RAW_BYTES) {
      return Promise.resolve(file);
    }
    return new Promise(function (resolve) {
      var img = new Image();
      var objUrl = URL.createObjectURL(file);
      img.onload = function () {
        URL.revokeObjectURL(objUrl);
        try {
          var maxDim = 1920;
          var w = img.naturalWidth || img.width;
          var h = img.naturalHeight || img.height;
          if (w > maxDim || h > maxDim) {
            var sc = Math.min(maxDim / w, maxDim / h);
            w = Math.max(1, Math.round(w * sc));
            h = Math.max(1, Math.round(h * sc));
          }
          var canvas = document.createElement("canvas");
          canvas.width = w;
          canvas.height = h;
          var ctx = canvas.getContext("2d");
          var hasAlpha = /^image\/(png|webp)$/i.test(file.type || "");
          var finish = function (blob, ext, mime) {
            var base = String(file.name || "image").replace(/\.[^.]+$/, "");
            var outName = base + ext;
            try { resolve(new File([blob], outName, { type: mime })); }
            catch (_e) { blob.name = outName; resolve(blob); }
          };
          var tryJpeg = function (q) {
            /* Paint white paper background first so transparent PNGs never turn ugly black in JPEG! */
            ctx.save();
            ctx.fillStyle = "#ffffff";
            ctx.fillRect(0, 0, w, h);
            ctx.drawImage(img, 0, 0, w, h);
            ctx.restore();
            canvas.toBlob(function (blob) {
              if (!blob) { resolve(file); return; }
              if (blob.size <= MAX_UPLOAD_RAW_BYTES || q <= 0.55) finish(blob, ".jpg", "image/jpeg");
              else tryJpeg(q - 0.14);
            }, "image/jpeg", q);
          };
          if (hasAlpha) {
            /* Preserve transparency natively using WebP first */
            ctx.drawImage(img, 0, 0, w, h);
            canvas.toBlob(function (wblob) {
              if (wblob && wblob.type === "image/webp" && wblob.size <= MAX_UPLOAD_RAW_BYTES) {
                finish(wblob, ".webp", "image/webp");
              } else {
                tryJpeg(0.84);
              }
            }, "image/webp", 0.84);
          } else {
            tryJpeg(0.84);
          }
        } catch (_e2) {
          resolve(file);
        }
      };
      img.onerror = function () { URL.revokeObjectURL(objUrl); resolve(file); };
      img.src = objUrl;
    });
  }

  /* ---- Overlays (Drawers, Modals, Command Palette, Link Picker, Lightbox, Server Switcher) ---- */
  function closeOverlays() {
    $("modal-backdrop").classList.add("hidden");
    $("modal-publish").classList.add("hidden");
    $("drawer-options").classList.add("hidden");
    $("modal-settings").classList.add("hidden");
    $("modal-cmd").classList.add("hidden");
    $("modal-link").classList.add("hidden");
    $("modal-lightbox").classList.add("hidden");
    $("id-menu").classList.add("hidden");
    $("server-pop").classList.add("hidden");
    $("btn-id-pill").setAttribute("aria-expanded", "false");
    S.lightboxItem = null;
  }

  function openOverlay(id) {
    closeOverlays();
    $("modal-backdrop").classList.remove("hidden");
    $(id).classList.remove("hidden");
  }

  function openImageLightbox(item) {
    if (!item || !item.src) return;
    S.lightboxItem = item;
    var im = $("lightbox-img");
    im.src = item.src;
    im.alt = item.name || "";
    $("lightbox-name").textContent = item.name || "Image";
    $("lightbox-sub").textContent = item.sub || "";
    var acts = $("lightbox-actions");
    clearEl(acts);
    if (item.snippet) {
      var cm = el("button", "btn-sm", "Copy Markdown");
      cm.type = "button";
      cm.addEventListener("click", function () { copyText(item.snippet, "Copied Markdown"); });
      acts.appendChild(cm);
    }
    if (item.url) {
      var cu = el("button", "btn-sm", "Copy URL");
      cu.type = "button";
      cu.addEventListener("click", function () { copyText(item.url, "Copied URL"); });
      acts.appendChild(cu);
      if (/^https:\/\//i.test(item.url)) {
        var op = el("button", "btn-sm", "Open ↗");
        op.type = "button";
        op.addEventListener("click", function () { shimu.open(item.url).catch(function () {}); });
        acts.appendChild(op);
      }
    }
    if (item.media) {
      var delWrap = el("span", "media-del-confirm");
      var renderDelBtn = function (confirming) {
        clearEl(delWrap);
        if (confirming) {
          var dy = el("button", "btn-danger-solid", "Confirm delete");
          dy.type = "button";
          dy.addEventListener("click", function () { deleteOwnMedia(item.media); });
          var dn = el("button", "btn-sm", "Cancel");
          dn.type = "button";
          dn.addEventListener("click", function () { renderDelBtn(false); });
          delWrap.appendChild(dy);
          delWrap.appendChild(dn);
        } else {
          var rm = el("button", "btn-danger", "Delete");
          rm.type = "button";
          rm.addEventListener("click", function () { renderDelBtn(true); });
          delWrap.appendChild(rm);
        }
      };
      renderDelBtn(false);
      acts.appendChild(delWrap);
    }
    openOverlay("modal-lightbox");
  }

  function toggleServerPop() {
    var pop = $("server-pop");
    var wasHidden = pop.classList.contains("hidden");
    closeOverlays();
    if (!wasHidden) return;
    var list = $("server-pop-list");
    clearEl(list);
    for (var i = 0; i < S.servers.length; i++) {
      (function (srv) {
        if (!srv.web_gateway && srv.endpoint !== S.activeEp) return;
        var h = hostOf(srv.web_gateway) || srv.endpoint;
        var item = el("button", "pop-menu-item" + (srv.endpoint === S.activeEp ? " active" : ""));
        item.type = "button";
        item.appendChild(el("span", "", h + (srv.is_home ? " (home)" : "")));
        item.appendChild(el("span", "cmd-item-sub", srv.ok ? (srv.rtt_ms + "ms") : "offline"));
        item.addEventListener("click", function () {
          closeOverlays();
          switchActiveServer(srv.endpoint, srv.web_gateway);
        });
        list.appendChild(item);
      })(S.servers[i]);
    }
    pop.classList.remove("hidden");
  }

  function openSettingsModal(focusClaim) {
    var pub = S.identity.pubkey || "";
    var myEp = ownServerEp();
    var vh = verifiedHandleForEp(myEp);
    var host = ownServerHost();
    renderIdenticon($("set-id-avatar"), pub);
    $("set-id-handle").textContent = vh ? ("Verified @" + vh + " on " + host) : ("Unclaimed handle on " + host);
    $("set-id-pub").textContent = pub;
    $("claim-srv-label").textContent = host;
    $("claim-handle-input").value = isAutoHandle(vh) ? "" : vh;
    $("btn-claim-submit").textContent = vh ? "Claim another @handle" : "Claim @handle";

    var m = S.own.meta || {};
    $("set-title").value = m.title || "My Notes";
    $("set-subtitle").value = m.subtitle || "";
    $("set-author").value = m.author || "";
    $("set-alias").value = "";
    $("set-listed").checked = (S.local.prefs && S.local.prefs.listed !== false);
    selectSwatch(m.theme_accent || "amber");

    var liveU = myLiveBlogUrl();
    $("set-live-url").textContent = liveU || "Not yet deployed. Deploys automatically on your first story.";
    $("btn-open-blog-set").classList.toggle("hidden", !(liveU && /^https:\/\//i.test(liveU)));
    $("btn-copy-set-url").classList.toggle("hidden", !liveU);

    var engLine = $("set-engine-line");
    if (S.own.initialized) {
      engLine.textContent = "CES blog service engine v" + (m.version || "1.0.0") + (S.own.needs_upgrade ? (" → v" + S.own.bundled_version + " available") : " (up to date)");
    } else {
      engLine.textContent = "Will deploy with v" + S.own.bundled_version + " engine on first publish.";
    }
    $("btn-set-upgrade").classList.toggle("hidden", !(S.own.initialized && S.own.needs_upgrade));

    var curAutoPay = getAutoPayMax();
    var apBtns = $("autopay-pills").querySelectorAll("button.autopay-pill");
    for (var api = 0; api < apBtns.length; api++) {
      apBtns[api].classList.toggle("selected", Number(apBtns[api].getAttribute("data-autopay")) === curAutoPay);
    }
    renderEconStrip($("set-econ-box"), true);
    loadRedirectsInSettings();

    openOverlay("modal-settings");
    if (focusClaim) setTimeout(function () { $("claim-handle-input").focus(); }, 30);
  }

  function selectSwatch(acc) {
    var btns = $("accent-swatches").querySelectorAll("button.swatch");
    for (var i = 0; i < btns.length; i++) {
      btns[i].classList.toggle("selected", btns[i].getAttribute("data-swatch") === acc);
    }
  }

  function selectedSwatch() {
    var sel = $("accent-swatches").querySelector("button.swatch.selected");
    return sel ? sel.getAttribute("data-swatch") : "amber";
  }

  /* ---- ⌘K Command & Federated Address Palette ---- */
  function openCmdPalette() {
    $("cmd-input").value = "";
    renderCmdResults("");
    openOverlay("modal-cmd");
    setTimeout(function () { $("cmd-input").focus(); }, 20);
  }

  function renderCmdResults(rawQ) {
    var q = String(rawQ || "").trim();
    var ql = q.toLowerCase();
    var items = [];

    if (q && (/^https?:\/\//i.test(q) || q.indexOf("@") === 0 || q.indexOf("/h/") === 0 || /^[a-z0-9.-]+\.[a-z]{2,}\//i.test(q))) {
      items.push({
        title: "Visit " + q,
        sub: "Open federated CES blog right inside Reader",
        kind: "Go",
        action: function () { closeOverlays(); visitBlog(q, "", ""); }
      });
    }

    if (!ql || "write new story".indexOf(ql) >= 0) {
      items.push({ title: "Write a new story", sub: "Open warm-paper composer", kind: "Action", action: function () { closeOverlays(); startNewDraft(); } });
    }
    if (!ql || "stories drafts published media".indexOf(ql) >= 0) {
      items.push({ title: "Your stories", sub: "Drafts, Published, TTL bars & Media", kind: "Place", action: function () { closeOverlays(); navSeq++; showPlace("stories"); } });
    }
    if (!ql || "my blog profile".indexOf(ql) >= 0) {
      var myLiveCmd = myLiveBlogUrl();
      items.push({ title: "My Blog", sub: myLiveCmd ? shortDisplayUrl(myLiveCmd) : "Your publication", kind: "Place", action: function () { closeOverlays(); openOwnBlog(); } });
    }

    var posts = S.own.posts || [];
    for (var i = 0; i < posts.length; i++) {
      (function (p) {
        var hay = ((p.title || "") + " " + (p.slug || "") + " " + (p.tags || []).join(" ")).toLowerCase();
        if (!ql || hay.indexOf(ql) >= 0) {
          items.push({
            title: p.title || p.slug,
            sub: "/" + p.slug,
            kind: "Story",
            action: function () { closeOverlays(); openOwnArticle(p.slug); }
          });
        }
      })(posts[i]);
    }

    var drafts = S.local.drafts || [];
    for (var d = 0; d < drafts.length; d++) {
      (function (dr) {
        if (!ql || (dr.title || "").toLowerCase().indexOf(ql) >= 0) {
          items.push({
            title: dr.title || "Untitled draft",
            sub: (dr.editing_slug ? ("Edits to /" + dr.editing_slug) : "Local draft") + " · " + fmtRelMs(dr.updated_ms),
            kind: "Draft",
            action: function () { closeOverlays(); openLocalDraft(dr.id); }
          });
        }
      })(drafts[d]);
    }

    var seenB = Object.create(null);
    var allBlogs = (S.local.following || []).concat((S.dirBlogs || []).map(function (b) {
      return {
        target: b.handle ? ("@" + b.handle + "@" + S.activeEp + "/blog") : ("/h/" + b.owner + "/blog"),
        endpoint: S.activeEp,
        handle: b.handle,
        owner: b.owner,
        title: b.title,
        host: hostOf(S.activeGateway) || S.activeEp
      };
    }));
    for (var b = 0; b < allBlogs.length; b++) {
      (function (bl) {
        var k = bl.owner || bl.target;
        if (!k || seenB[k]) return;
        seenB[k] = true;
        var hay = ((bl.title || "") + " " + (bl.handle || "") + " " + (bl.host || "")).toLowerCase();
        if (!ql || hay.indexOf(ql) >= 0) {
          var bSub = [];
          if (bl.handle) bSub.push("@" + bl.handle);
          if (bl.host) bSub.push(bl.host);
          items.push({
            title: bl.title || ("@" + bl.handle),
            sub: bSub.join(" · "),
            kind: "Blog",
            action: function () { closeOverlays(); visitBlog(bl.target, bl.endpoint || "", ""); }
          });
        }
      })(allBlogs[b]);
    }

    if (q && items.length === 0) {
      items.push({
        title: "Visit @" + q.replace(/^@+/, "") + "/blog",
        sub: "Resolve handle on " + (hostOf(S.activeGateway) || S.activeEp),
        kind: "Go",
        action: function () { closeOverlays(); visitBlog("@" + q.replace(/^@+/, ""), S.activeEp, ""); }
      });
    }

    S.cmdItems = items.slice(0, 14);
    S.cmdSel = 0;
    paintCmdList();
  }

  function paintCmdList() {
    var box = $("cmd-results");
    clearEl(box);
    var selEl = null;
    for (var i = 0; i < S.cmdItems.length; i++) {
      (function (it, idx) {
        var btn = el("button", "cmd-item" + (idx === S.cmdSel ? " selected" : ""));
        btn.type = "button";
        var left = el("div", "");
        left.appendChild(el("div", "cmd-item-title", it.title));
        if (it.sub) left.appendChild(el("div", "cmd-item-sub", it.sub));
        btn.appendChild(left);
        btn.appendChild(el("span", "cmd-item-kind", it.kind));
        btn.addEventListener("click", it.action);
        box.appendChild(btn);
        if (idx === S.cmdSel) selEl = btn;
      })(S.cmdItems[i], i);
    }
    if (selEl && typeof selEl.scrollIntoView === "function") selEl.scrollIntoView({ block: "nearest" });
  }

  /* ---- Smart Link Picker (Write Mode) ---- */
  function openLinkPicker() {
    var ta = getActiveBodyTextarea();
    var sel = ta ? ta.value.slice(S.editor.activeSelStart || 0, S.editor.activeSelEnd || 0) : "";
    $("link-text-input").value = sel || "";
    $("link-url-input").value = "";
    var list = $("link-pick-list");
    clearEl(list);

    var myBase = myLiveBlogUrl();
    var choices = [];
    for (var i = 0; i < (S.own.posts || []).length; i++) {
      var p = S.own.posts[i];
      choices.push({
        title: p.title || p.slug,
        url: myBase ? joinUrl(myBase, p.slug) : ("./" + p.slug),
        kind: "Yours"
      });
    }
    for (var j = 0; j < (S.followingPosts || []).length; j++) {
      var fp = S.followingPosts[j];
      if (fp.web_url && fp.slug) {
        choices.push({ title: fp.title || fp.slug, url: joinUrl(fp.web_url, fp.slug), kind: "@" + (fp.handle || "blog") });
      }
    }
    for (var k = 0; k < (S.dirBlogs || []).length; k++) {
      var db = S.dirBlogs[k];
      if (db && db.handle && S.activeGateway) {
        var bu = S.activeGateway.replace(/\/+$/, "") + "/@" + db.handle + "/blog/";
        choices.push({ title: db.title || ("@" + db.handle), url: db.latest_slug ? joinUrl(bu, db.latest_slug) : bu, kind: "@" + db.handle });
      }
    }

    if (!choices.length) {
      list.appendChild(el("div", "muted-empty", "Paste any https:// URL above to insert."));
    } else {
      for (var c = 0; c < Math.min(20, choices.length); c++) {
        (function (ch) {
          var btn = el("button", "cmd-item");
          btn.type = "button";
          var left = el("div", "");
          left.appendChild(el("div", "cmd-item-title", ch.title));
          left.appendChild(el("div", "cmd-item-sub", ch.url));
          btn.appendChild(left);
          btn.appendChild(el("span", "cmd-item-kind", ch.kind));
          btn.addEventListener("click", function () {
            var label = $("link-text-input").value.trim() || ch.title;
            closeOverlays();
            insertAtCursor(getActiveBodyTextarea(), "[" + label + "](" + ch.url + ")");
          });
          list.appendChild(btn);
        })(choices[c]);
      }
    }
    openOverlay("modal-link");
    setTimeout(function () { $("link-url-input").focus(); }, 20);
  }

  /* ---- Backend RPC Actions & Route Dispatcher ---- */
  async function bootLoad(fast) {
    var bootNav = navSeq;
    setBusy(true, "Connecting to CES…");
    try {
      var res = await shimu.call("boot.get", { fast: !!fast });
      S.identity = res.identity || S.identity;
      S.servers = Array.isArray(res.servers) ? res.servers : [];
      S.own = res.own || S.own;
      S.activeEp = S.own.ep || S.identity.home_ep || (S.servers[0] && S.servers[0].endpoint) || "";
      S.activeGateway = S.own.gateway || S.identity.home_gateway || (S.servers[0] && S.servers[0].web_gateway) || "";

      S.localStateLoaded = res.local_state_ok !== false;
      if (S.localStateLoaded && res.local_state && typeof res.local_state === "object") {
        S.local.drafts = Array.isArray(res.local_state.drafts) ? res.local_state.drafts : [];
        S.local.following = Array.isArray(res.local_state.following) ? res.local_state.following : [];
        S.local.bookmarks = Array.isArray(res.local_state.bookmarks) ? res.local_state.bookmarks : [];
        S.local.media = Array.isArray(res.local_state.media) ? res.local_state.media : [];
        var loadedPrefs = (res.local_state.prefs && typeof res.local_state.prefs === "object") ? res.local_state.prefs : {};
        // An older version saved a limit of 10M that the reader did not select. That value counts only after a click in Settings.
        var savedAutoPay = (typeof loadedPrefs.auto_pay_max === "number") ? Math.max(0, Math.floor(loadedPrefs.auto_pay_max)) : 0;
        if (savedAutoPay === 10000000 && loadedPrefs.auto_pay_selected !== true) savedAutoPay = 0;
        S.local.prefs = {
          theme: loadedPrefs.theme || "light",
          listed: loadedPrefs.listed !== false,
          auto_pay_max: savedAutoPay,
          auto_pay_selected: loadedPrefs.auto_pay_selected === true
        };
      } else if (!S.localStateLoaded) {
        toast("Local state file could not be read; local draft saving paused to protect your data.", "error");
      }

      applyTheme((S.local.prefs && S.local.prefs.theme) || "light");
      applyAccent((S.own.meta && S.own.meta.theme_accent) || "amber");

      var initTarget = res.initial_target || "";
      var initRoute = (typeof shimu.getInitialRoute === "function") ? shimu.getInitialRoute() : "";
      if (navSeq !== bootNav) {
        if (S.place === "read" && S.readBlog && S.readBlog.is_own) S.readBlog = makeOwnReadBlog();
        renderAllVisible();
        renderGpsBar(false);
      } else if (initTarget) {
        await handleDeepTarget(initTarget);
      } else if (initRoute) {
        await handleBrowserRoute(initRoute, false);
      } else {
        showPlace("home", false);
      }

      loadServerDirectory(S.activeEp, true);
      if ((S.local.following || []).length > 0) loadFollowingFeed(true);
      scheduleFuelPollIfNeeded();
    } catch (err) {
      S.own.resolved = false;
      S.own.error = err && err.message ? err.message : "Failed to connect to CES";
      toast("Failed to connect to CES: " + S.own.error, "error");
      showPlace("home", false);
    } finally {
      setBusy(false);
    }
  }

  async function handleDeepTarget(t) {
    if (t === "write") { startNewDraft(false); return; }
    if (t === "stories") { navSeq++; showPlace("stories", false); return; }
    if (t === "world" || t === "home") { navSeq++; showPlace("home", false); return; }
    var res = await visitBlog(t, "", "", false);
    if (res === false) showPlace("home", false);
  }

  function safeDecode(s) {
    try { return decodeURIComponent(s); } catch (_e) { return s; }
  }

  async function handleBrowserRoute(route, fromPop) {
    var r = String(route || "").trim();
    var pMode = "suppress";
    if (!r || r === "/") {
      navSeq++;
      S.homeTab = "server";
      showPlace("home", pMode, !!fromPop);
      return;
    }
    var wm = r.match(/^\/world\/([^\/]+)$/);
    if (wm) {
      navSeq++;
      var wh = safeDecode(wm[1]);
      var srv = findServerByHost(wh);
      if (srv && srv.endpoint !== S.activeEp) {
        S.activeEp = srv.endpoint;
        S.activeGateway = srv.web_gateway || S.activeGateway;
        S.dirBlogs = [];
        S.dirStories = [];
        S.dirNowS = 0;
        S.dirLoadedEp = "";
        S.dirError = "";
      }
      S.homeTab = "server";
      showPlace("home", pMode, !!fromPop);
      if (S.dirLoadedEp !== S.activeEp) loadServerDirectory(S.activeEp, true);
      return;
    }
    if (r === "/following") {
      navSeq++;
      S.homeTab = "following";
      S.pages.home = 1;
      showPlace("home", pMode, !!fromPop);
      if (!S.followingLoaded) loadFollowingFeed(true);
      return;
    }
    if (r === "/saved") {
      navSeq++;
      S.homeTab = "saved";
      S.pages.home = 1;
      showPlace("home", pMode, !!fromPop);
      return;
    }
    if (r === "/stories") {
      navSeq++;
      showPlace("stories", pMode, !!fromPop);
      return;
    }
    if (r === "/my-blog") {
      await openOwnBlog(pMode);
      return;
    }
    if (r === "/write") {
      startNewDraft(pMode);
      return;
    }
    var wdm = r.match(/^\/write\/([^\/]+)$/);
    if (wdm) {
      openLocalDraft(safeDecode(wdm[1]), pMode);
      return;
    }
    var em = r.match(/^\/edit\/([^\/]+)$/);
    if (em) {
      await openEditOwnPost(safeDecode(em[1]), pMode);
      return;
    }
    var cm = r.match(/^\/([^\/]+)\/(@[^\/]+\/blog|h\/[0-9a-f]{64}\/blog)(?:\/([^\/]+))?$/i);
    if (cm) {
      var chost = safeDecode(cm[1]);
      var cpath = cm[2];
      var cslug = cm[3] ? safeDecode(cm[3]) : "";
      var res1 = await visitBlog(chost + "/" + cpath, "", cslug, pMode);
      if (res1 === false) showPlace("home", false);
      return;
    }
    var rm = r.match(/^\/read\/([^\/]+)(?:\/([^\/]+))?$/);
    if (rm) {
      var targ = safeDecode(rm[1]);
      var sl = rm[2] ? safeDecode(rm[2]) : "";
      var res2 = await visitBlog(targ, "", sl, pMode);
      if (res2 === false) showPlace("home", false);
      return;
    }
    navSeq++;
    showPlace("home", pMode, !!fromPop);
  }

  function goHome(tab) {
    navSeq++;
    if (tab) S.homeTab = tab;
    showPlace("home");
    if (S.homeTab === "following" && !S.followingLoaded) loadFollowingFeed(false);
    if (S.homeTab === "server" && S.dirLoadedEp !== S.activeEp) loadServerDirectory(S.activeEp, false);
  }

  function switchActiveServer(ep, gw) {
    navSeq++;
    if (ep && ep !== S.activeEp) {
      S.dirBlogs = [];
      S.dirStories = [];
      S.dirNowS = 0;
      S.dirLoadedEp = "";
      S.dirError = "";
    }
    S.activeEp = ep || S.activeEp;
    S.activeGateway = gw || S.activeGateway;
    S.homeTab = "server";
    S.homeTopic = "";
    showPlace("home");
    loadServerDirectory(S.activeEp, false);
  }

  async function loadServerDirectory(ep, silent) {
    if (!ep) return;
    if (!silent) setBusy(true, "Loading directory on " + (hostOf(S.activeGateway) || ep) + "…");
    try {
      var res = await shimu.call("world.directory", { endpoint: ep });
      if (ep !== S.activeEp) return;
      if (res && res.ok) {
        S.dirBlogs = Array.isArray(res.blogs) ? res.blogs : [];
        S.dirStories = Array.isArray(res.stories) ? res.stories : [];
        S.dirNowS = Number(res.now_s) || 0;
        S.dirLoadedEp = ep;
        S.dirError = "";
        if (res.gateway) S.activeGateway = res.gateway;
      } else {
        S.dirBlogs = [];
        S.dirStories = [];
        S.dirError = (res && res.error) ? String(res.error) : "unreachable";
      }
      if (S.place === "home") renderHome();
    } catch (err) {
      if (ep === S.activeEp) {
        S.dirBlogs = [];
        S.dirError = err && err.message ? err.message : "unreachable";
        if (S.place === "home") renderHome();
      }
    } finally {
      if (!silent) setBusy(false);
    }
  }

  /* Non-blocking incremental per-blog feed loader (interleaves with user clicks, sorts by date!) */
  async function loadFollowingFeed(silent) {
    var fol = (S.local.following || []).slice(0, 24);
    if (!fol.length) {
      S.followingPosts = [];
      S.followingLoaded = true;
      if (S.place === "home") renderHome();
      return;
    }
    var myFeed = ++feedSeq;
    var acc = [];
    if (!silent) setBusy(true, "Refreshing followed blogs…");
    try {
      for (var i = 0; i < fol.length; i++) {
        if (myFeed !== feedSeq) return;
        var fb = fol[i];
        try {
          var res = await shimu.call("world.feed.one", { target: fb.target, endpoint: fb.endpoint || "" });
          if (myFeed !== feedSeq) return;
          if (res && Array.isArray(res.posts)) {
            acc = acc.concat(res.posts);
            acc.sort(function (a, b) { return (b.published_s || 0) - (a.published_s || 0); });
            S.followingPosts = acc.slice();
            if (S.place === "home" && S.homeTab === "following") renderHome();
          }
        } catch (_e1) {}
      }
      if (myFeed === feedSeq) S.followingLoaded = true;
    } finally {
      if (!silent) setBusy(false);
    }
  }

  function scheduleFuelPollIfNeeded() {
    if (fuelPollTimer) { clearTimeout(fuelPollTimer); fuelPollTimer = null; }
    var needFuel = !!(S.own.needs_fuel && !S.own.initialized);
    var needGw = !S.activeGateway && fuelPollCount < 20;
    if (!needFuel && !needGw) return;
    fuelPollTimer = setTimeout(async function () {
      fuelPollTimer = null;
      fuelPollCount++;
      try {
        var wasNeedsFuel = S.own.needs_fuel;
        var res = await shimu.call("boot.get", { fast: true });
        if (res) {
          S.identity = res.identity || S.identity;
          if (Array.isArray(res.servers) && res.servers.length) S.servers = res.servers;
          if (res.own) S.own = res.own;
          if (S.own.gateway) S.activeGateway = S.own.gateway;
          else if (!S.activeGateway && S.identity.home_gateway) S.activeGateway = S.identity.home_gateway;
          if (S.own.ep && !S.activeEp) S.activeEp = S.own.ep;
          renderAllVisible();
          renderGpsBar(false);
          if (wasNeedsFuel && !S.own.needs_fuel) {
            loadServerDirectory(S.activeEp, true);
            toast("CES fuel ready. You can publish and claim a @handle now.", "ok");
          }
          if (!S.own.needs_fuel && S.activeGateway) return;
        }
      } catch (_e) {}
      scheduleFuelPollIfNeeded();
    }, 3500);
  }

  async function refreshOwnState() {
    setBusy(true, "Refreshing from CES…");
    try {
      var res = await shimu.call("own.refresh", { fast: false });
      if (res) {
        S.own = res;
        if (S.place === "read" && S.readBlog && S.readBlog.is_own) {
          S.readBlog = makeOwnReadBlog();
        }
        renderAllVisible();
        renderGpsBar(false);
      }
    } catch (err) {
      toast(cleanErrMsg(err), "error");
    } finally {
      setBusy(false);
    }
  }

  async function upgradeBlogEngine() {
    setBusy(true, "Upgrading CES blog engine to v" + (S.own.bundled_version || "2.2.0") + "…");
    try {
      var res = await shimu.call("own.upgrade", {});
      if (res && res.own) S.own = res.own;
      toast("Upgraded blog engine to v" + (S.own.meta.version || "2.1.0") + "!", "ok");
      closeOverlays();
      renderAllVisible();
      renderGpsBar(false);
    } catch (err) {
      toast("Upgrade failed: " + cleanErrMsg(err), "error");
    } finally {
      setBusy(false);
    }
  }

  function makeOwnReadBlog() {
    var gw = ownServerGateway();
    var ep = ownServerEp();
    var vh = verifiedHandleForEp(ep);
    return {
      target: "blog",
      endpoint: ep,
      gateway: gw,
      host: hostOf(gw) || ep,
      handle: vh,
      owner: S.identity.pubkey,
      program_pubkey: S.own.program_pubkey || "",
      is_own: true,
      web_url: myLiveBlogUrl(),
      meta: S.own.meta || {},
      posts: S.own.posts || []
    };
  }

  async function openOwnBlog(push) {
    navSeq++;
    S.readBlog = makeOwnReadBlog();
    S.readArticle = null;
    S.readNotFoundSlug = "";
    S.readTag = "";
    S.pages.readPosts = 1;
    S.pages.readComments = 1;
    S.articleTray = "";
    S.articleThermal = null;
    $("comment-input").value = "";
    showPlace("read", push !== false);
  }

  function loadArticleThermal(owner, slug, ep) {
    if (!owner || !slug) { S.articleThermal = null; return; }
    var hit = (S.dirStories || []).find(function (x) { return x.owner === owner && x.slug === slug; });
    S.articleThermal = hit
      ? { owner: owner, slug: slug, temp: hit.temp || 0, burn_per_day: hit.burn_per_day || 0, burned_total: hit.burned_total || 0 }
      : { owner: owner, slug: slug, temp: 0, burn_per_day: 0, burned_total: 0 };
    shimu.call("world.story.thermal", { owner: owner, slug: slug, endpoint: ep || S.activeEp }).then(function (r) {
      if (r && r.ok && S.readArticle && S.readArticle.post && S.readArticle.post.slug === slug) {
        S.articleThermal = {
          owner: owner, slug: slug,
          temp: Number(r.temp) || 0,
          burn_per_day: Number(r.burn_per_day) || 0,
          burned_total: Number(r.burned_total) || 0
        };
        if (S.place === "read") renderRead();
      }
    }).catch(function () {});
  }

  function maybeAutoUnlockArticle(rb, art) {
    if (!rb || !art || !art.locked || rb.is_own) return;
    var price = Number(art.price_raw || (art.post && art.post.price_raw)) || 0;
    var maxAuto = getAutoPayMax();
    if (price > 0 && maxAuto > 0 && price <= maxAuto && !S.inFlight.unlock) {
      unlockArticle(rb, art.post.slug, price, true);
    }
  }

  function openReadPost(blogCtx, slug) {
    if (!slug) return;
    if (!blogCtx || blogCtx.is_own) return openOwnArticle(slug);
    if (S.readBlog && S.readBlog.target === blogCtx.target && (S.readBlog.endpoint || "") === (blogCtx.endpoint || "")) {
      return openArticleInReadBlog(slug);
    }
    return visitBlog(blogCtx.target, blogCtx.endpoint || "", slug);
  }

  async function openOwnArticle(slug, push) {
    var myNav = ++navSeq;
    S.readBlog = makeOwnReadBlog();
    S.readNotFoundSlug = "";
    S.pages.readComments = 1;
    S.articleTray = "";
    $("comment-input").value = "";
    var cacheKey = "own:" + slug;
    var cached = S.cache.articles[cacheKey];
    if (cached && cached.art) {
      S.readArticle = cached.art;
      showPlace("read", push !== false);
    } else {
      setBusy(true, "Loading story…");
    }
    try {
      var res = await shimu.call("own.post.get", { slug: slug });
      if (myNav !== navSeq) return;
      var art = {
        post: res.post,
        locked: false,
        unlocked: false,
        price_raw: Number(res.price_raw || (res.post && res.post.price_raw)) || 0,
        preview_md: res.preview_md || "",
        comments: res.comments || [],
        mentions: Array.isArray(res.mentions) ? res.mentions : [],
        backlinks: Array.isArray(res.backlinks) ? res.backlinks : [],
        views: Number(res.views) || 0,
        post_ttl_s: res.post_ttl_s,
        post_size: res.post_size || null,
        program_pubkey: res.program_pubkey || S.own.program_pubkey || ""
      };
      if (res.program_pubkey) {
        S.own.program_pubkey = res.program_pubkey;
        if (S.readBlog && S.readBlog.is_own) S.readBlog.program_pubkey = res.program_pubkey;
      }
      S.cache.articles[cacheKey] = { art: art, ts: Date.now() };
      S.readArticle = art;
      S.readNotFoundSlug = "";
      loadArticleThermal(S.identity.pubkey, slug, S.own.ep || S.activeEp);
      if (cached) {
        renderRead();
        renderGpsBar(false);
      } else {
        showPlace("read", push === undefined ? true : push);
      }
    } catch (err) {
      if (myNav !== navSeq) return;
      if (!cached) {
        S.readArticle = null;
        S.readNotFoundSlug = slug;
        showPlace("read", push === undefined ? true : push);
      }
    } finally {
      if (!cached) setBusy(false);
    }
  }

  async function openArticleInReadBlog(slug) {
    if (!S.readBlog) return;
    if (S.readBlog.is_own) return openOwnArticle(slug);
    var myNav = ++navSeq;
    var rb = S.readBlog;
    S.readNotFoundSlug = "";
    S.pages.readComments = 1;
    S.articleTray = "";
    $("comment-input").value = "";
    var cacheKey = (rb.endpoint || "") + ":" + (rb.owner || rb.target) + ":" + slug;
    var cached = S.cache.articles[cacheKey];
    if (cached && cached.art && !cached.art.locked) {
      S.readArticle = cached.art;
      showPlace("read");
    } else {
      setBusy(true, "Loading story…");
    }
    try {
      var res = await shimu.call("blog.post.get", { target: rb.target, slug: slug, endpoint: rb.endpoint || "" });
      if (myNav !== navSeq) return;
      var art = {
        post: res.post,
        locked: !!res.locked,
        unlocked: !!res.unlocked,
        price_raw: Number(res.price_raw || (res.post && res.post.price_raw)) || 0,
        preview_md: res.preview_md || "",
        comments: res.comments || [],
        mentions: Array.isArray(res.mentions) ? res.mentions : [],
        backlinks: Array.isArray(res.backlinks) ? res.backlinks : [],
        views: Number(res.views) || 0,
        post_ttl_s: res.post_ttl_s,
        post_size: res.post_size || null,
        program_pubkey: res.program_pubkey || rb.program_pubkey || ""
      };
      S.cache.articles[cacheKey] = { art: art, ts: Date.now() };
      S.readArticle = art;
      loadArticleThermal(rb.owner, slug, rb.endpoint || S.activeEp);
      if (cached && !cached.art.locked) {
        renderRead();
        renderGpsBar(false);
      } else {
        showPlace("read");
      }
      maybeAutoUnlockArticle(rb, art);
    } catch (err) {
      if (myNav !== navSeq) return;
      if (!cached) {
        S.readArticle = null;
        S.readNotFoundSlug = slug;
        showPlace("read");
      }
    } finally {
      if (!cached || cached.art.locked) setBusy(false);
    }
  }

  async function visitBlog(rawTarget, epHint, slugHint, push) {
    var t = String(rawTarget || "").trim();
    if (!t) return false;
    if (/^https:\/\/[^\/]+\/?$/i.test(t)) {
      var srv = findServerByHost(hostOf(t));
      if (srv) {
        switchActiveServer(srv.endpoint, srv.web_gateway);
        return true;
      }
    }
    if (t === "blog") {
      if (slugHint) await openOwnArticle(slugHint, push);
      else await openOwnBlog(push);
      return true;
    }

    var myNav = ++navSeq;
    $("comment-input").value = "";
    var cacheKey = t + "|" + (epHint || "");
    var cachedBlog = S.cache.blogs[cacheKey];
    var showedCached = !!(cachedBlog && !slugHint);
    if (showedCached) {
      S.readBlog = cachedBlog.blog;
      S.readArticle = null;
      S.readNotFoundSlug = "";
      S.readTag = "";
      showPlace("read", push === undefined ? true : push);
    } else {
      setBusy(true, "Visiting " + t + "…");
    }

    try {
      var res = await shimu.call("blog.visit", { target: t, endpoint: epHint || "", slug: slugHint || "" });
      if (myNav !== navSeq) return "superseded";
      if (!res || !res.ok || !res.blog) {
        toast((res && res.error) || ("Could not open " + t), "error");
        return false;
      }
      var b = res.blog;
      /* Only treat as home own-blog when endpoints match (prevents cross-server Edit/Delete misdirection!) */
      if (b.is_own && (!S.own.ep || b.endpoint === S.own.ep)) {
        S.readBlog = makeOwnReadBlog();
        if (b.posts && b.posts.length) S.readBlog.posts = b.posts;
      } else {
        b.is_own = false;
        S.readBlog = b;
      }
      S.cache.blogs[cacheKey] = { blog: S.readBlog, ts: Date.now() };
      S.readTag = b.active_tag || "";
      S.pages.readPosts = 1;
      S.pages.readComments = 1;
      if (b.post_not_found && b.requested_slug) {
        S.readArticle = null;
        S.readNotFoundSlug = b.requested_slug;
      } else if (b.active_post) {
        S.readNotFoundSlug = "";
        S.articleTray = "";
        S.readArticle = {
          post: b.active_post,
          locked: !!b.locked,
          unlocked: !!b.unlocked,
          price_raw: Number(b.price_raw || b.active_post.price_raw) || 0,
          preview_md: b.preview_md || "",
          comments: b.comments || [],
          mentions: Array.isArray(b.mentions) ? b.mentions : [],
          backlinks: Array.isArray(b.backlinks) ? b.backlinks : [],
          views: Number(b.views) || 0,
          post_ttl_s: b.post_ttl_s,
          post_size: b.post_size || null,
          program_pubkey: b.program_pubkey || S.readBlog.program_pubkey || ""
        };
        var aKey = (S.readBlog.endpoint || "") + ":" + (S.readBlog.owner || S.readBlog.target) + ":" + b.active_post.slug;
        S.cache.articles[aKey] = { art: S.readArticle, ts: Date.now() };
        loadArticleThermal(S.readBlog.owner, b.active_post.slug, S.readBlog.endpoint || S.activeEp);
      } else {
        S.readNotFoundSlug = "";
        S.readArticle = null;
      }
      if (showedCached) {
        renderRead();
        renderGpsBar(false);
      } else {
        showPlace("read", push === undefined ? true : push);
      }
      if (S.readArticle && S.readArticle.locked) maybeAutoUnlockArticle(S.readBlog, S.readArticle);
      return true;
    } catch (err) {
      if (myNav !== navSeq) return "superseded";
      toast("Could not open " + t + ": " + cleanErrMsg(err), "error");
      return false;
    } finally {
      if (!showedCached) setBusy(false);
    }
  }

  async function executePublish(ev) {
    ev.preventDefault();
    if (S.inFlight.publish) return;

    /* Sync review sheet inputs back into options drawer */
    var sheetSlug = slugify($("pub-sheet-slug").value.trim());
    var sheetSummary = $("pub-sheet-summary").value.trim();
    var sheetTags = $("pub-sheet-tags").value.trim();
    var sheetCover = $("pub-sheet-cover").value.trim();
    var sheetPage = $("pub-sheet-page").checked;
    var sheetUnlisted = $("pub-sheet-unlisted").checked;
    var sheetPinned = !sheetPage && !sheetUnlisted && $("pub-sheet-pinned").checked;
    var sheetListed = $("pub-sheet-listed").checked;
    var sheetSchVal = $("pub-sheet-schedule") ? $("pub-sheet-schedule").value.trim() : "";
    var sheetPubAt = 0;
    if (sheetSchVal) {
      var parsedMs = Date.parse(sheetSchVal);
      if (isFinite(parsedMs) && parsedMs > Date.now()) sheetPubAt = Math.floor(parsedMs / 1000);
    }
    var sheetPingMentions = ($("pub-sheet-mentions") && !$("pub-mentions-row").classList.contains("hidden") && $("pub-sheet-mentions").checked && sheetPubAt === 0);

    $("opt-slug").value = sheetSlug;
    $("opt-summary").value = sheetSummary;
    $("opt-tags").value = sheetTags;
    if ($("opt-cover")) $("opt-cover").value = sheetCover;
    S.editor.coverUrl = sheetCover;
    S.editor.pinned = sheetPinned;
    S.editor.unlisted = sheetUnlisted;
    S.editor.isPage = sheetPage;
    S.editor.publishAt = sheetPubAt;
    S.local.prefs = S.local.prefs || {};
    S.local.prefs.listed = sheetListed;

    /* Capture immutable snapshot BEFORE await so clicking New mid-publish NEVER corrupts the new draft! */
    var snap = {
      rev: S.editor.rev,
      draftId: S.editor.draftId,
      editingExisting: S.editor.editingExisting,
      originalSlug: S.editor.originalSlug,
      title: $("input-title").value.trim(),
      body: $("input-body").value,
      slug: sheetSlug,
      tags: sheetTags,
      summary: sheetSummary,
      coverUrl: sheetCover,
      pinned: sheetPinned,
      unlisted: sheetUnlisted,
      isPage: sheetPage,
      publishAt: sheetPubAt,
      pingMentions: sheetPingMentions,
      listed: sheetListed
    };

    closeOverlays();
    S.inFlight.publish = true;
    setBusy(true, S.own.initialized ? "Publishing to CES…" : "Deploying blog and publishing…", true);
    try {
      var res = await shimu.call("own.post.publish", {
        title: snap.title,
        slug: snap.slug,
        original_slug: snap.originalSlug,
        tags: snap.tags,
        summary: snap.summary,
        cover_url: snap.coverUrl,
        pinned: snap.pinned,
        unlisted: snap.unlisted,
        is_page: snap.isPage,
        publish_at: snap.publishAt,
        body_md: snap.body,
        editing_existing: snap.editingExisting,
        listed: snap.listed,
        price_raw: Math.max(0, Math.floor(Number(S.publishPriceRaw) || 0)),
        endow_raw: typeof S.publishEndowRaw === "number" ? S.publishEndowRaw : undefined
      });
      S.editor.priceRaw = Math.max(0, Math.floor(Number(S.publishPriceRaw) || 0));
      S.own.initialized = true;
      S.own.resolved = true;
      S.own.needs_fuel = false;
      S.own.error = "";
      if (res.live_url) S.own.live_url = res.live_url;
      if (res.meta) S.own.meta = res.meta;
      if (Array.isArray(res.posts)) S.own.posts = res.posts;
      if (res.min_ttl_s !== undefined) S.own.min_ttl_s = res.min_ttl_s;
      if (typeof res.budget_remaining === "number") S.identity.budget_remaining = res.budget_remaining;
      delete S.cache.articles["own:" + (res.slug || snap.slug)];

      var savedSlug = res.slug || snap.slug;
      var sameDraftOpen = (S.place === "write" && (
        (snap.draftId && S.editor.draftId === snap.draftId) ||
        (!snap.draftId && !S.editor.draftId && S.editor.rev === snap.rev)
      ));

      if (S.editor.rev === snap.rev && sameDraftOpen) {
        /* Unchanged during publish -> clean transition to published, delete draft record */
        if (snap.draftId) {
          S.local.drafts = (S.local.drafts || []).filter(function (x) { return x.id !== snap.draftId; });
          saveStateNow();
        }
        S.editor.draftId = "";
        S.editor.activeSlug = savedSlug;
        S.editor.originalSlug = savedSlug;
        S.editor.editingExisting = true;
        S.editor.slugCustom = true;
        S.editor.dirty = false;
        S.editor.saveState = "idle";
        S.editor.comments = Array.isArray(res.comments) ? res.comments : [];
        $("opt-slug").value = savedSlug;
      } else if (sameDraftOpen) {
        /* User kept typing in the SAME draft mid-publish -> preserve every newer keystroke under published identity! */
        if (snap.draftId) {
          S.local.drafts = (S.local.drafts || []).filter(function (x) { return x.id !== snap.draftId; });
        }
        S.editor.draftId = "edit_" + savedSlug;
        S.editor.activeSlug = savedSlug;
        S.editor.originalSlug = savedSlug;
        S.editor.editingExisting = true;
        S.editor.slugCustom = true;
        S.editor.dirty = true;
        S.editor.comments = Array.isArray(res.comments) ? res.comments : [];
        $("opt-slug").value = savedSlug;
        persistCurrentDraftLocal(true);
      } else if (snap.draftId) {
        /* User switched away (e.g. clicked New) -> delete ONLY the published draft snapshot, leave new editor untouched! */
        S.local.drafts = (S.local.drafts || []).filter(function (x) { return x.id !== snap.draftId; });
        saveStateNow();
      }

      if (sameDraftOpen) {
        var postUrl = res.post_url || (myLiveBlogUrl() ? joinUrl(myLiveBlogUrl(), savedSlug) : "");
        var pubP = Math.max(0, Math.floor(Number(S.publishPriceRaw) || 0));
        $("live-notice-text").textContent = (pubP > 0 ? ("Published · " + fmtRawCompact(pubP) + " in Shimu (teaser on Web)") : "Published") + (postUrl ? (" · " + postUrl) : "");
        var ob = $("btn-notice-open"), cb = $("btn-notice-copy");
        if (postUrl && /^https:\/\//i.test(postUrl)) {
          ob.dataset.url = postUrl; cb.dataset.url = postUrl;
          ob.classList.remove("hidden"); cb.classList.remove("hidden");
        } else {
          ob.classList.add("hidden"); cb.classList.add("hidden");
        }
        $("live-notice").classList.remove("hidden");
        renderWriteChrome();
        renderGpsBar(false);
      }
      renderIdentityChrome();
      toast("Published \"" + snap.title + "\"", "ok");
      if (res.rename_warn) toast(res.rename_warn, "warn");
      if (res.dir_ok === false && res.dir_error) {
        toast("Story is live, but server directory listing failed: " + res.dir_error, "warn");
      }
      if (snap.pingMentions) {
        var pubUrl = res.post_url || (myLiveBlogUrl() ? joinUrl(myLiveBlogUrl(), savedSlug) : "");
        sendDetectedMentions(snap.body, savedSlug, snap.title, snap.summary, pubUrl);
      }
      loadServerDirectory(S.activeEp, true);
    } catch (err) {
      toast(cleanErrMsg(err), "error");
    } finally {
      S.inFlight.publish = false;
      setBusy(false);
    }
  }

  async function deleteOwnPost(slug) {
    if (!slug) return;
    setBusy(true, "Deleting \"" + slug + "\"…");
    try {
      var res = await shimu.call("own.post.delete", {
        slug: slug,
        listed: !(S.local.prefs && S.local.prefs.listed === false)
      });
      S.own.posts = Array.isArray(res.posts) ? res.posts : [];
      S.local.drafts = (S.local.drafts || []).filter(function (d) { return d.editing_slug !== slug; });
      saveStateNow();
      S.confirmDeleteSlug = "";
      delete S.cache.articles["own:" + slug];
      toast("Deleted \"" + slug + "\"", "ok");
      if (S.place === "write") showPlace("stories");
      else renderAllVisible();
      loadServerDirectory(S.activeEp, true);
    } catch (err) {
      toast(cleanErrMsg(err), "error");
    } finally {
      setBusy(false);
    }
  }

  async function deleteOwnMedia(m) {
    if (!m) return;
    var rpath = m.rel_path || m.remote || "";
    setBusy(true, "Deleting " + (m.name || "media") + " from CES…");
    try {
      var res = rpath
        ? await shimu.call("own.media.delete", {
            path: rpath,
            stored_name: m.stored_name || "",
            name: m.name || ""
          })
        : { ok: true, not_found: true };
      S.local.media = (S.local.media || []).filter(function (x) {
        if (m.url && x.url) return x.url !== m.url;
        if (m.rel_path && x.rel_path) return x.rel_path !== m.rel_path;
        return x !== m;
      });
      if (m.url) delete S.previewMap[m.url];
      S.confirmDeleteMediaKey = "";
      if (S.lightboxItem && S.lightboxItem.media === m) closeOverlays();
      saveStateNow();
      renderAllVisible();
      toast(res && res.not_found
        ? ("Removed " + (m.name || "file") + " (already gone on CES)")
        : ("Deleted " + (m.name || "file") + " from CES"), "ok");
    } catch (err) {
      toast("Delete failed: " + cleanErrMsg(err), "error");
    } finally {
      setBusy(false);
    }
  }

  async function postComment(ev) {
    ev.preventDefault();
    if (S.inFlight.comment) return;
    if (!S.readBlog || !S.readArticle || !S.readArticle.post) return;
    var body = $("comment-input").value.trim();
    if (!body) { toast("Write a response first.", "warn"); return; }

    /* Capture target snapshot before await so navigating away mid-post never throws false errors! */
    var snap = {
      target: S.readBlog.target,
      endpoint: S.readBlog.endpoint || "",
      slug: S.readArticle.post.slug
    };
    S.inFlight.comment = true;
    $("btn-comment-submit").disabled = true;
    setBusy(true, "Posting self-funded response on CES…");
    try {
      var res = await shimu.call("blog.comment.add", {
        target: snap.target,
        endpoint: snap.endpoint,
        slug: snap.slug,
        body: body
      });
      if (S.readBlog && S.readArticle && S.readArticle.post &&
          S.readBlog.target === snap.target && S.readArticle.post.slug === snap.slug) {
        $("comment-input").value = "";
        if (Array.isArray(res.comments)) S.readArticle.comments = res.comments;
        renderRead();
      }
      toast("Response published! Funded for " + fmtTtl(res.ttl_s), "ok");
    } catch (err) {
      toast(cleanErrMsg(err), "error");
    } finally {
      S.inFlight.comment = false;
      $("btn-comment-submit").disabled = false;
      setBusy(false);
    }
  }

  async function burnStoryFuel(item, amountRaw) {
    if (!item || !item.owner || !item.slug) return;
    var key = item.owner + ":" + item.slug;
    if (S.inFlight.burn[key]) return;
    S.inFlight.burn[key] = true;
    renderAllVisible();
    setBusy(true, "Burning " + fmtRawCompact(amountRaw) + " fuel on \"" + (item.title || item.slug) + "\"…");
    try {
      var res = await shimu.call("world.burn", {
        owner: item.owner,
        slug: item.slug,
        amount: Math.round(Number(amountRaw) || 10000000),
        endpoint: item.endpoint || S.activeEp,
        title: item.title || item.slug,
        summary: item.summary || "",
        tags: item.tags || [],
        published_s: item.published_s || 0,
        reading_min: item.reading_min || 1,
        price_raw: item.price_raw || 0,
        handle: item.handle || "",
        author: item.author || "",
        blog_title: item.blogTitle || "",
        accent: item.accent || "amber"
      });
      if (typeof res.budget_remaining === "number") S.identity.budget_remaining = res.budget_remaining;
      if (res && res.story) {
        var idx = (S.dirStories || []).findIndex(function (x) { return x.owner === item.owner && x.slug === item.slug; });
        if (idx >= 0) S.dirStories[idx] = res.story;
        else S.dirStories.unshift(res.story);
      }
      if (S.readArticle && S.readArticle.post && S.readArticle.post.slug === item.slug) {
        S.articleThermal = {
          owner: item.owner, slug: item.slug,
          temp: Number(res.temp) || 0,
          burn_per_day: Number(res.burn_per_day) || 0,
          burned_total: Number(res.burned_total) || 0
        };
      }
      S.burnOpenKey = "";
      toast("Burned " + fmtRawCompact(amountRaw) + " · temp " + fmtRawCompact(res.temp) + " · " + fmtRawCompact(res.burned_total) + " total", "ok");
    } catch (err) {
      toast("Burn failed: " + cleanErrMsg(err), "error");
    } finally {
      delete S.inFlight.burn[key];
      setBusy(false);
      renderAllVisible();
    }
  }

  async function unlockArticle(rb, slug, priceRaw, isAuto) {
    if (!rb || !slug || S.inFlight.unlock) return;
    S.inFlight.unlock = true;
    renderAllVisible();
    setBusy(true, (isAuto ? "Auto-unlocking (" : "Unlocking (") + fmtRawCompact(priceRaw) + ")…");
    try {
      var res = await shimu.call("blog.post.unlock", {
        target: rb.is_own ? "blog" : rb.target,
        endpoint: rb.endpoint || "",
        slug: slug,
        price_raw: Math.round(Number(priceRaw) || 0)
      });
      if (typeof res.budget_remaining === "number") S.identity.budget_remaining = res.budget_remaining;
      var art = {
        post: res.post,
        locked: false,
        unlocked: true,
        price_raw: Number(res.price_raw || priceRaw) || 0,
        preview_md: "",
        comments: res.comments || (S.readArticle ? S.readArticle.comments : []),
        post_ttl_s: res.post_ttl_s !== undefined ? res.post_ttl_s : (S.readArticle ? S.readArticle.post_ttl_s : null),
        post_size: res.post_size || (S.readArticle ? S.readArticle.post_size : null),
        program_pubkey: res.program_pubkey || rb.program_pubkey || ""
      };
      var ck = (rb.endpoint || "") + ":" + (rb.owner || rb.target) + ":" + slug;
      S.cache.articles[ck] = { art: art, ts: Date.now() };
      if (S.readBlog && S.readArticle && S.readArticle.post && S.readArticle.post.slug === slug) {
        S.readArticle = art;
      }
      toast((isAuto ? "Auto-unlocked · " : "Unlocked · ") + fmtRawCompact(priceRaw) + " (90% to author)", "ok");
    } catch (err) {
      toast("Unlock failed: " + cleanErrMsg(err), "error");
    } finally {
      S.inFlight.unlock = false;
      setBusy(false);
      renderAllVisible();
    }
  }

  async function tipAuthor(rb, slug, amountRaw) {
    if (!rb || S.inFlight.tip) return;
    S.inFlight.tip = true;
    renderAllVisible();
    setBusy(true, "Sending " + fmtRawCompact(amountRaw) + " tip to author…");
    try {
      var res = await shimu.call("blog.tip", {
        target: rb.target,
        endpoint: rb.endpoint || "",
        slug: slug || "",
        amount: Math.round(Number(amountRaw) || 10000000)
      });
      if (typeof res.budget_remaining === "number") S.identity.budget_remaining = res.budget_remaining;
      S.articleTray = "";
      toast("Tipped " + fmtRawCompact(amountRaw) + " straight to " + (rb.handle ? ("@" + rb.handle) : "author"), "ok");
    } catch (err) {
      toast("Tip failed: " + cleanErrMsg(err), "error");
    } finally {
      S.inFlight.tip = false;
      setBusy(false);
      renderAllVisible();
    }
  }

  async function keepPost(rb, slug, tipRaw) {
    var kpKey = (rb.target || "blog") + ":" + slug;
    if (S.inFlight.keepPost[kpKey]) return;
    S.inFlight.keepPost[kpKey] = true;
    renderAllVisible();
    setBusy(true, "Extending horizon on CES…");
    try {
      var res = await shimu.call("blog.post.keep", {
        target: rb.is_own ? "blog" : rb.target,
        endpoint: rb.endpoint || "",
        slug: slug,
        tip: Math.round(Number(tipRaw) || 25000000),
        is_own: !!rb.is_own
      });
      if (typeof res.budget_remaining === "number") S.identity.budget_remaining = res.budget_remaining;
      if (Array.isArray(res.posts)) S.own.posts = res.posts;
      if (res.min_ttl_s !== undefined) S.own.min_ttl_s = res.min_ttl_s;
      if (S.readBlog && S.readArticle && S.readArticle.post && S.readArticle.post.slug === slug) {
        if (typeof res.ttl_s === "number") S.readArticle.post_ttl_s = res.ttl_s;
        if (typeof res.post_size === "number" && res.post_size > 0) S.readArticle.post_size = res.post_size;
        var ck = rb.is_own ? ("own:" + slug) : ((rb.endpoint || "") + ":" + (rb.owner || rb.target) + ":" + slug);
        if (S.cache.articles[ck] && S.cache.articles[ck].art) {
          S.cache.articles[ck].art.post_ttl_s = S.readArticle.post_ttl_s;
          S.cache.articles[ck].art.post_size = S.readArticle.post_size;
        }
      }
      toast(fmtHorizon(res.ttl_s), "ok");
    } catch (err) {
      toast("Patronage failed: " + cleanErrMsg(err), "error");
    } finally {
      delete S.inFlight.keepPost[kpKey];
      setBusy(false);
      renderAllVisible();
    }
  }

  async function keepComment(rb, slug, cid) {
    var keepKey = (rb.target || "blog") + ":" + slug + ":" + cid;
    if (S.inFlight.keep[keepKey]) return;
    S.inFlight.keep[keepKey] = true;
    renderAllVisible();
    setBusy(true, "Extending response #" + cid + " TTL…");
    try {
      var res = await shimu.call("blog.comment.keep", {
        target: rb.target,
        endpoint: rb.endpoint || "",
        slug: slug,
        id: cid
      });
      if (S.readBlog && S.readArticle && S.readArticle.post &&
          S.readBlog.target === rb.target && S.readArticle.post.slug === slug &&
          Array.isArray(res.comments)) {
        S.readArticle.comments = res.comments;
      }
      if (S.place === "write" && S.editor.activeSlug === slug && Array.isArray(res.comments)) {
        S.editor.comments = res.comments;
      }
      toast("Extended response lease (" + fmtTtl(res.ttl_s) + " left)", "ok");
    } catch (err) {
      toast(cleanErrMsg(err), "error");
    } finally {
      delete S.inFlight.keep[keepKey];
      setBusy(false);
      renderAllVisible();
    }
  }

  async function deleteOwnComment(slug, cid) {
    setBusy(true, "Deleting response #" + cid + "…");
    try {
      var res = await shimu.call("own.comment.delete", { slug: slug, id: cid });
      S.confirmDeleteCommentId = "";
      if (S.readArticle && S.readArticle.post && S.readArticle.post.slug === slug && Array.isArray(res.comments)) {
        S.readArticle.comments = res.comments;
      }
      if (S.place === "write" && S.editor.activeSlug === slug && Array.isArray(res.comments)) {
        S.editor.comments = res.comments;
      }
      renderAllVisible();
      toast("Response deleted.", "info");
    } catch (err) {
      toast(cleanErrMsg(err), "error");
    } finally {
      setBusy(false);
    }
  }

  async function saveSettings(ev) {
    ev.preventDefault();
    var title = $("set-title").value.trim();
    if (!title) { toast("Blog title cannot be empty.", "warn"); return; }
    var listed = $("set-listed").checked;
    S.local.prefs = S.local.prefs || {};
    S.local.prefs.listed = listed;
    saveStateNow();

    setBusy(true, "Saving blog settings on CES…");
    try {
      var res = await shimu.call("own.settings.save", {
        title: title,
        subtitle: $("set-subtitle").value.trim(),
        author: $("set-author").value.trim(),
        theme_accent: selectedSwatch(),
        alias: $("set-alias").value.trim(),
        listed: listed
      });
      S.own.initialized = true;
      S.own.resolved = true;
      S.own.error = "";
      if (res.meta) S.own.meta = res.meta;
      if (res.live_url) S.own.live_url = res.live_url;
      applyAccent((S.own.meta && S.own.meta.theme_accent) || "amber");
      closeOverlays();
      renderAllVisible();
      renderGpsBar(false);
      toast("Blog settings saved.", "ok");
      loadServerDirectory(S.activeEp, true);
    } catch (err) {
      toast(cleanErrMsg(err), "error");
    } finally {
      setBusy(false);
    }
  }

  async function claimHandle() {
    var h = $("claim-handle-input").value.trim().replace(/^@+/, "").toLowerCase();
    if (!h) { toast("Enter a handle name (e.g. alice).", "warn"); return; }
    setBusy(true, "Claiming @" + h + " on CES…");
    try {
      var res = await shimu.call("identity.claim", {
        handle: h,
        endpoint: ownServerEp(),
        listed: !(S.local.prefs && S.local.prefs.listed === false)
      });
      if (!res || !res.ok) {
        toast((res && (res.err || res.error)) || "Handle claim failed.", "error");
        return;
      }
      if (res.server_handles) S.identity.server_handles = res.server_handles;
      if (res.blog_url) S.own.live_url = res.blog_url;
      if (res.meta) S.own.meta = res.meta;
      var msg = res.initialized
        ? ("Claimed @" + h + "! Your blog is live at " + (res.blog_url || ("/@" + h + "/blog/")))
        : ("Claimed @" + h + "! Publish your first story to go live at /@" + h + "/blog/");
      toast(msg, "ok");
      closeOverlays();
      renderAllVisible();
      renderGpsBar(false);
      loadServerDirectory(S.activeEp, true);
    } catch (err) {
      toast(cleanErrMsg(err), "error");
    } finally {
      setBusy(false);
    }
  }

  async function runUpkeep() {
    /* Unified permanence lease: renew stories/KV AND every uploaded blog-assets/* image together! */
    var assetPaths = [];
    var media = S.local.media || [];
    for (var i = 0; i < media.length; i++) {
      var p = media[i].rel_path || media[i].remote || "";
      if (p) assetPaths.push(p);
    }
    setBusy(true, "Renewing 30-day lease for stories" + (assetPaths.length ? " & media…" : "…"));
    try {
      var res = await shimu.call("own.upkeep", { days: 30, asset_paths: assetPaths });
      if (Array.isArray(res.posts)) S.own.posts = res.posts;
      if (res.min_ttl_s !== undefined) S.own.min_ttl_s = res.min_ttl_s;
      renderAllVisible();
      toast(res.msg || "30-day upkeep complete.", "ok");
    } catch (err) {
      toast(cleanErrMsg(err), "error");
    } finally {
      setBusy(false);
    }
  }

  async function announceBlogInDir() {
    setBusy(true, "Listing your blog in server directory…");
    try {
      var res = await shimu.call("world.announce", { endpoint: S.activeEp });
      if (!res || !res.ok) {
        toast((res && res.error) || "Could not list blog in directory.", "error");
        return;
      }
      toast("Your blog is now listed on " + (hostOf(S.activeGateway) || S.activeEp) + "!", "ok");
      await loadServerDirectory(S.activeEp, true);
      renderHome();
    } catch (err) {
      toast(cleanErrMsg(err), "error");
    } finally {
      setBusy(false);
    }
  }

  async function uploadFiles(filesList, insertIntoEditor) {
    /* Snapshot FileList AND active editor session before await so uploads NEVER land in another draft
     * (even if a new draft lazily receives its draftId while the upload is still in flight)! */
    var files = Array.prototype.slice.call(filesList || []);
    if (!files.length) return;
    var targetSessionSeq = S.editor.sessionSeq;
    var isSameEditor = function () {
      return (S.place === "write" && S.editor.sessionSeq === targetSessionSeq);
    };
    for (var i = 0; i < files.length; i++) {
      var origFile = files[i];
      var isImg = /^image\//i.test(origFile.type || "") || /\.(png|jpe?g|gif|webp)$/i.test(origFile.name || "");
      var placeholderBlk = null;
      var blobUrl = "";
      if (insertIntoEditor && isImg && isSameEditor()) {
        try { blobUrl = URL.createObjectURL(origFile); } catch (_e) { blobUrl = ""; }
        placeholderBlk = insertImageBlockAtCursor("", "", blobUrl, true);
      }
      setBusy(true, "Preparing " + (origFile.name || "image") + "…");
      try {
        var f = await maybeDownscaleImage(origFile);
        $("busy-text").textContent = "Uploading " + (f.name || "file") + " to CES…";
        var res = await shimu.upload(f, {
          onprogress: function (ev) {
            $("busy-text").textContent = "Uploading " + (f.name || "file") + " (" + ev.pct + "%)…";
            if (placeholderBlk) {
              placeholderBlk.progress = ev.pct;
              if (placeholderBlk._progEl) placeholderBlk._progEl.textContent = "Uploading " + ev.pct + "%…";
            }
          }
        });
        if (res && res.url && (res.preview_src || blobUrl)) {
          S.previewMap[res.url] = res.preview_src || blobUrl;
        }
        var rec = {
          name: res.name || f.name,
          stored_name: res.stored_name || res.name || f.name,
          rel_path: res.rel_path || "",
          size: res.size || f.size,
          remote: res.remote || "",
          url: res.url || "",
          preview_src: res.preview_src || "",
          snippet: res.snippet || "",
          uploaded_ms: Date.now()
        };
        S.local.media = [rec].concat((S.local.media || []).filter(function (x) { return x.url !== rec.url; })).slice(0, 80);
        saveStateNow();
        if (placeholderBlk && isSameEditor() && (S.editor.blocks || []).indexOf(placeholderBlk) >= 0) {
          pushBlockUndo();
          placeholderBlk.url = rec.url;
          placeholderBlk.previewUrl = res.preview_src || blobUrl || "";
          placeholderBlk.uploading = false;
          placeholderBlk.progress = 100;
          delete placeholderBlk._progEl;
          var pIdx = S.editor.blocks.indexOf(placeholderBlk);
          S.editor.rev++;
          S.editor.dirty = true;
          syncBlocksToInputBody();
          renderEditorBlocks();
          focusEditorBlock(Math.min(S.editor.blocks.length - 1, pIdx + 1), 0);
          updateEditorCounts();
          persistCurrentDraftLocal(false);
          toast("Uploaded " + rec.name + (f !== origFile ? " (auto-optimized)" : ""), "ok");
        } else if (insertIntoEditor && isSameEditor() && rec.snippet) {
          insertAtCursor(getActiveBodyTextarea(), "\n\n" + rec.snippet + "\n");
          toast("Uploaded " + rec.name + (f !== origFile ? " (auto-optimized)" : ""), "ok");
        } else {
          toast("Uploaded " + rec.name + " (saved to Media)", "ok");
        }
        renderAllVisible();
      } catch (err) {
        if (placeholderBlk && isSameEditor()) {
          var badIdx = (S.editor.blocks || []).indexOf(placeholderBlk);
          if (badIdx >= 0) {
            S.editor.blocks.splice(badIdx, 1);
            S.editor.blocks = normalizeEditorBlocks(S.editor.blocks);
            syncBlocksToInputBody();
            renderEditorBlocks();
          }
        }
        toast("Upload failed: " + cleanErrMsg(err), "error");
      } finally {
        setBusy(false);
      }
    }
  }

  /* ---- Wire DOM Events ---- */
  function wireEvents() {
    /* Address Bar & Editable Omnibox */
    $("btn-copy-url").addEventListener("click", function () { copyText(this.dataset.url, "Copied URL"); });
    $("btn-open-live").addEventListener("click", function () { if (this.dataset.url) shimu.open(this.dataset.url).catch(function () {}); });
    $("btn-claim-pill").addEventListener("click", function () { openSettingsModal(true); });
    $("btn-gps-edit").addEventListener("click", openGpsOmnibox);
    $("btn-omni-cancel").addEventListener("click", closeGpsOmnibox);
    $("gps-omni-form").addEventListener("submit", function (ev) {
      ev.preventDefault();
      var v = $("gps-omni-input").value.trim();
      closeGpsOmnibox();
      if (v) visitBlog(v, "", "");
    });
    $("gps-omni-input").addEventListener("keydown", function (ev) {
      if (ev.key === "Escape") { ev.preventDefault(); closeGpsOmnibox(); }
    });

    /* Top Nav */
    $("btn-brand-home").addEventListener("click", function () { goHome("server"); });
    $("btn-cmd-open").addEventListener("click", openCmdPalette);
    $("nav-home").addEventListener("click", function () { goHome(); });
    $("nav-stories").addEventListener("click", function () { navSeq++; showPlace("stories"); });
    $("nav-myblog").addEventListener("click", function () { openOwnBlog(); });
    $("btn-top-write").addEventListener("click", function () { startNewDraft(); });
    $("btn-retry-load").addEventListener("click", function () { bootLoad(false); });
    $("btn-retry-err").addEventListener("click", function () {
      if (!S.localStateLoaded) bootLoad(false);
      else refreshOwnState();
    });

    var toggleTheme = function () {
      var next = document.documentElement.getAttribute("data-theme") === "dark" ? "light" : "dark";
      applyTheme(next);
      S.local.prefs = S.local.prefs || {};
      S.local.prefs.theme = next;
      scheduleStateSave();
    };
    $("btn-theme").addEventListener("click", toggleTheme);
    $("btn-theme-write").addEventListener("click", toggleTheme);

    /* Identity Menu */
    $("btn-id-pill").addEventListener("click", function (ev) {
      ev.stopPropagation();
      var menu = $("id-menu");
      var open = menu.classList.contains("hidden");
      closeOverlays();
      if (open) {
        menu.classList.remove("hidden");
        this.setAttribute("aria-expanded", "true");
      }
    });
    $("id-menu").addEventListener("click", function (ev) {
      var btn = ev.target && ev.target.closest ? ev.target.closest("button[data-menu]") : null;
      if (!btn) return;
      var act = btn.getAttribute("data-menu");
      closeOverlays();
      if (act === "myblog") openOwnBlog();
      else if (act === "stories") { navSeq++; showPlace("stories"); }
      else if (act === "write") startNewDraft();
      else if (act === "settings") openSettingsModal(false);
      else if (act === "claim") openSettingsModal(true);
      else if (act === "copy-blog") copyText(myLiveBlogUrl() || myProjectedBlogUrl(), "Copied blog URL");
      else if (act === "copy-pub") copyText(S.identity.pubkey, "Copied pubkey");
    });

    /* Home Place */
    $("tab-feed-server").addEventListener("click", function () {
      S.homeTab = "server"; S.homeTopic = ""; S.pages.home = 1; renderHome(); renderGpsBar(true);
      if (S.dirLoadedEp !== S.activeEp) loadServerDirectory(S.activeEp, false);
    });
    $("tab-feed-following").addEventListener("click", function () {
      S.homeTab = "following"; S.homeTopic = ""; S.pages.home = 1; renderHome(); renderGpsBar(true);
      if (!S.followingLoaded) loadFollowingFeed(false);
    });
    $("tab-feed-saved").addEventListener("click", function () {
      S.homeTab = "saved"; S.homeTopic = ""; S.pages.home = 1; renderHome(); renderGpsBar(true);
    });
    $("home-sort-bar").addEventListener("click", function (ev) {
      var b = ev.target && ev.target.closest ? ev.target.closest("button.sort-pill") : null;
      if (!b) return;
      var s = b.getAttribute("data-sort");
      if (s && s !== S.homeSort) { S.homeSort = s; S.pages.home = 1; renderHome(); }
    });
    $("btn-home-refresh").addEventListener("click", function () {
      refreshOwnState();
      loadServerDirectory(S.activeEp, false);
      if ((S.local.following || []).length > 0) loadFollowingFeed(false);
    });
    $("btn-rail-write").addEventListener("click", function () { startNewDraft(); });
    $("btn-rail-stories").addEventListener("click", function () { navSeq++; showPlace("stories"); });
    $("btn-rail-blog").addEventListener("click", function () { openOwnBlog(); });
    $("btn-rail-copy-url").addEventListener("click", function () { copyText(this.dataset.url, "Copied blog URL"); });
    $("btn-rail-claim-vanity").addEventListener("click", function () { openSettingsModal(true); });
    $("btn-rail-announce").addEventListener("click", announceBlogInDir);
    $("visit-form").addEventListener("submit", function (ev) {
      ev.preventDefault();
      var v = $("visit-input").value.trim();
      if (v) { $("visit-input").value = ""; visitBlog(v, "", ""); }
    });

    /* Stories Place */
    $("btn-stories-write").addEventListener("click", function () { startNewDraft(); });
    $("btn-stories-import").addEventListener("click", function () { $("md-picker").click(); });
    $("md-picker").addEventListener("change", function () {
      if (this.files && this.files.length) {
        var f = this.files[0];
        this.value = "";
        importMarkdownFile(f);
      }
    });
    $("btn-stories-upkeep").addEventListener("click", runUpkeep);
    $("btn-stories-settings").addEventListener("click", function () { openSettingsModal(false); });
    $("btn-stories-claim").addEventListener("click", function () { openSettingsModal(true); });
    $("btn-stories-upgrade").addEventListener("click", upgradeBlogEngine);
    $("btn-stories-refresh").addEventListener("click", refreshOwnState);
    $("stories-search").addEventListener("input", function () {
      S.pages.storiesPub = 1;
      S.pages.storiesDrafts = 1;
      renderStories();
    });
    ["published", "drafts", "media"].forEach(function (t) {
      $("stab-" + t).addEventListener("click", function () { S.storiesTab = t; renderStories(); });
    });
    $("btn-media-upload").addEventListener("click", function () { $("file-picker").click(); });

    /* Reader Place */
    $("btn-article-back").addEventListener("click", function () { navSeq++; S.readArticle = null; renderRead(); renderGpsBar(true); });
    $("btn-not-found-back").addEventListener("click", function () { navSeq++; S.readNotFoundSlug = ""; renderRead(); renderGpsBar(true); });
    $("comment-compose-form").addEventListener("submit", postComment);

    /* Writer Place */
    $("btn-write-back").addEventListener("click", function () {
      navSeq++;
      persistCurrentDraftLocal(true);
      showPlace("stories");
    });
    $("btn-write-new").addEventListener("click", function () {
      persistCurrentDraftLocal(true);
      startNewDraft();
    });
    $("tab-write").addEventListener("click", function () { setWriteTab("write"); });
    $("tab-preview").addEventListener("click", function () { setWriteTab("preview"); });
    $("btn-options").addEventListener("click", function () { renderOptAssets(); renderOptComments(); openOverlay("drawer-options"); });
    $("btn-write-settings").addEventListener("click", function () { openSettingsModal(false); });
    $("btn-publish").addEventListener("click", openPublishSheet);
    $("publish-sheet-form").addEventListener("submit", executePublish);

    $("input-title").addEventListener("input", function () {
      S.editor.rev++;
      S.editor.dirty = true;
      autoGrow(this);
      if (!S.editor.slugCustom) $("opt-slug").value = slugify(this.value);
      persistCurrentDraftLocal(false);
      updateEditorCounts();
      renderGpsBar(false);
    });
    $("input-title").addEventListener("keydown", function (ev) {
      if (ev.key === "Enter" && !ev.isComposing) { ev.preventDefault(); focusEditorBlock(0, 0); }
    });
    $("body-blocks").addEventListener("click", function (ev) {
      if (ev.target === this) {
        focusEditorBlock((S.editor.blocks || []).length - 1, "end");
      }
    });

    $("opt-slug").addEventListener("input", function () {
      S.editor.rev++;
      S.editor.slugCustom = !!this.value.trim();
      S.editor.dirty = true;
      updateEditorCounts();
      renderGpsBar(false);
      persistCurrentDraftLocal(false);
    });
    $("opt-tags").addEventListener("input", function () { S.editor.rev++; S.editor.dirty = true; persistCurrentDraftLocal(false); });
    $("opt-summary").addEventListener("input", function () { S.editor.rev++; S.editor.dirty = true; persistCurrentDraftLocal(false); });
    if ($("opt-cover")) {
      $("opt-cover").addEventListener("input", function () {
        S.editor.coverUrl = this.value.trim();
        S.editor.rev++;
        S.editor.dirty = true;
        persistCurrentDraftLocal(false);
      });
    }
    if ($("btn-opt-import-md")) {
      $("btn-opt-import-md").addEventListener("click", function () { closeOverlays(); $("md-picker").click(); });
    }
    if ($("btn-opt-export-md")) {
      $("btn-opt-export-md").addEventListener("click", function () {
        syncBlocksToInputBody();
        exportStoryMarkdown({
          title: $("input-title").value.trim() || "Untitled",
          slug: $("opt-slug").value.trim() || slugify($("input-title").value),
          summary: $("opt-summary").value.trim(),
          tags: $("opt-tags").value.trim(),
          cover_url: ($("opt-cover") ? $("opt-cover").value.trim() : "") || S.editor.coverUrl || "",
          price_raw: Number(S.editor.priceRaw) || 0,
          pinned: !!S.editor.pinned,
          unlisted: !!S.editor.unlisted,
          is_page: !!S.editor.isPage,
          body_md: $("input-body").value
        });
      });
    }

    var fmtBtns = document.querySelectorAll(".fmt-btn[data-fmt]");
    for (var fi = 0; fi < fmtBtns.length; fi++) {
      fmtBtns[fi].addEventListener("click", function () {
        var k = this.getAttribute("data-fmt"), ta = getActiveBodyTextarea();
        if (!ta) return;
        if (k === "bold") wrapSelection(ta, "**", "**", "bold text");
        else if (k === "italic") wrapSelection(ta, "*", "*", "italic text");
        else if (k === "h2") wrapSelection(ta, "\n## ", "\n", "Section heading");
        else if (k === "list") {
          var ls = Math.min(ta.value.length, S.editor.activeSelStart || 0);
          var le = Math.min(ta.value.length, S.editor.activeSelEnd || ls);
          var lsel = ta.value.slice(ls, le);
          if (lsel) {
            var bulleted = lsel.split("\n").map(function (line) {
              return /^\s*[-*+]\s+/.test(line) ? line : ("- " + line);
            }).join("\n");
            replaceRangePreserveUndo(ta, ls, le, bulleted);
          } else {
            wrapSelection(ta, "\n- ", "\n", "List item");
          }
        }
        else if (k === "quote") wrapSelection(ta, "\n> ", "\n", "Quote");
        else if (k === "code") {
          var cs = Math.min(ta.value.length, S.editor.activeSelStart || 0);
          var ce = Math.min(ta.value.length, S.editor.activeSelEnd || cs);
          var csel = ta.value.slice(cs, ce);
          if (csel.indexOf("\n") >= 0) wrapSelection(ta, "\n```\n", "\n```\n", "code");
          else wrapSelection(ta, "`", "`", "code");
        }
      });
    }
    window.addEventListener("resize", function () {
      if (S.place === "write" && S.writeTab === "write") {
        autoGrow($("input-title"));
        autoGrowEditorBlocks();
      }
    });
    $("btn-insert-link").addEventListener("click", openLinkPicker);
    $("btn-insert-break").addEventListener("click", function () {
      var ta = getActiveBodyTextarea();
      if (!ta) return;
      insertAtCursor(ta, "\n\n<!-- more -->\n\n");
      toast("Inserted free preview break for paid stories.", "info");
    });
    $("link-custom-form").addEventListener("submit", function (ev) {
      ev.preventDefault();
      var u = $("link-url-input").value.trim();
      if (!u) return;
      var txt = $("link-text-input").value.trim() || u;
      closeOverlays();
      insertAtCursor(getActiveBodyTextarea(), "[" + txt + "](" + u + ")");
    });

    $("btn-add-img").addEventListener("click", function () { $("file-picker").click(); });
    $("btn-opt-upload").addEventListener("click", function () { $("file-picker").click(); });
    $("file-picker").addEventListener("change", function () {
      if (this.files && this.files.length) {
        var list = Array.prototype.slice.call(this.files);
        this.value = "";
        uploadFiles(list, S.place === "write");
      }
    });

    var dragDepth = 0;
    document.addEventListener("dragenter", function (ev) {
      if (S.place !== "write" || S.editor.dragImgIdx >= 0) return;
      if (ev.dataTransfer && ev.dataTransfer.types && ev.dataTransfer.types.indexOf("Files") >= 0) {
        dragDepth++;
        $("drop-halo").classList.remove("hidden");
      }
    });
    document.addEventListener("dragover", function (ev) { if (S.place === "write") ev.preventDefault(); });
    document.addEventListener("dragleave", function () {
      if (dragDepth > 0) dragDepth--;
      if (dragDepth === 0) $("drop-halo").classList.add("hidden");
    });
    document.addEventListener("drop", function (ev) {
      if (S.place !== "write" || S.editor.dragImgIdx >= 0) return;
      ev.preventDefault(); dragDepth = 0;
      $("drop-halo").classList.add("hidden");
      if (ev.dataTransfer && ev.dataTransfer.files && ev.dataTransfer.files.length) {
        var dropped = Array.prototype.slice.call(ev.dataTransfer.files);
        if (dropped.length === 1 && /\.(md|markdown)$/i.test(dropped[0].name || "")) {
          importMarkdownFile(dropped[0]);
        } else {
          uploadFiles(dropped, true);
        }
      }
    });

    $("btn-notice-read").addEventListener("click", function () {
      if (S.editor.activeSlug) openOwnArticle(S.editor.activeSlug);
    });
    $("btn-notice-open").addEventListener("click", function () { if (this.dataset.url) shimu.open(this.dataset.url).catch(function () {}); });
    $("btn-notice-copy").addEventListener("click", function () { copyText(this.dataset.url, "Copied story URL"); });
    $("btn-notice-close").addEventListener("click", function () { $("live-notice").classList.add("hidden"); });

    $("btn-del-ask").addEventListener("click", function () {
      $("del-row-idle").classList.add("hidden");
      $("del-row-confirm").classList.remove("hidden");
    });
    $("btn-del-no").addEventListener("click", function () {
      $("del-row-confirm").classList.add("hidden");
      $("del-row-idle").classList.remove("hidden");
    });
    $("btn-del-yes").addEventListener("click", function () {
      closeOverlays();
      deleteOwnPost(S.editor.originalSlug || S.editor.activeSlug);
    });

    /* Settings & Identity Modal */
    $("autopay-pills").addEventListener("click", function (ev) {
      var b = ev.target && ev.target.closest ? ev.target.closest("button.autopay-pill") : null;
      if (!b) return;
      var val = Math.max(0, Number(b.getAttribute("data-autopay")) || 0);
      S.local.prefs = S.local.prefs || {};
      S.local.prefs.auto_pay_max = val;
      S.local.prefs.auto_pay_selected = true;
      var all = $("autopay-pills").querySelectorAll("button.autopay-pill");
      for (var i = 0; i < all.length; i++) all[i].classList.toggle("selected", all[i] === b);
      saveStateNow();
      toast(val > 0 ? ("Auto-unlock enabled up to " + fmtRawCompact(val)) : "Auto-unlock disabled (will ask every time)", "ok");
    });
    $("accent-swatches").addEventListener("click", function (ev) {
      var b = ev.target && ev.target.closest ? ev.target.closest("button.swatch") : null;
      if (!b) return;
      selectSwatch(b.getAttribute("data-swatch"));
    });
    $("settings-form").addEventListener("submit", saveSettings);
    $("btn-claim-submit").addEventListener("click", claimHandle);
    $("btn-upkeep").addEventListener("click", runUpkeep);
    $("btn-set-upgrade").addEventListener("click", upgradeBlogEngine);
    $("btn-copy-set-url").addEventListener("click", function () { copyText(myLiveBlogUrl(), "Copied blog URL"); });
    $("btn-open-blog-set").addEventListener("click", function () {
      var u = myLiveBlogUrl();
      if (u) shimu.open(u).catch(function () {});
    });

    /* ⌘K Palette */
    $("cmd-input").addEventListener("input", function () { renderCmdResults(this.value); });
    $("cmd-input").addEventListener("keydown", function (ev) {
      if (ev.key === "ArrowDown") {
        ev.preventDefault();
        if (S.cmdItems.length) { S.cmdSel = (S.cmdSel + 1) % S.cmdItems.length; paintCmdList(); }
      } else if (ev.key === "ArrowUp") {
        ev.preventDefault();
        if (S.cmdItems.length) { S.cmdSel = (S.cmdSel - 1 + S.cmdItems.length) % S.cmdItems.length; paintCmdList(); }
      } else if (ev.key === "Enter") {
        ev.preventDefault();
        if (S.cmdItems[S.cmdSel]) S.cmdItems[S.cmdSel].action();
      }
    });

    /* Overlay close buttons & backdrop */
    $("modal-backdrop").addEventListener("click", closeOverlays);
    var closeBtns = document.querySelectorAll("[data-close-overlay]");
    for (var ci = 0; ci < closeBtns.length; ci++) closeBtns[ci].addEventListener("click", closeOverlays);
    document.addEventListener("click", function (ev) {
      if (!$("id-menu").classList.contains("hidden") && !ev.target.closest(".id-menu-wrap")) closeOverlays();
      if (!$("server-pop").classList.contains("hidden") && !ev.target.closest("#server-pop") && !ev.target.closest(".gps-seg-host")) closeOverlays();
    });

    /* Global Keyboard Shortcuts (⌘S = save draft ONLY, NEVER silent public publish; NEVER hijack Ctrl+L!) */
    document.addEventListener("keydown", function (ev) {
      var mod = ev.metaKey || ev.ctrlKey;
      var key = String(ev.key || "").toLowerCase();
      var inField = !!(ev.target && /^(INPUT|TEXTAREA|SELECT)$/i.test(ev.target.tagName));

      if (mod && key === "k") {
        ev.preventDefault();
        openCmdPalette();
        return;
      }
      if (ev.key === "/" && !mod && !inField && $("modal-backdrop").classList.contains("hidden")) {
        ev.preventDefault();
        openGpsOmnibox();
        return;
      }
      if (ev.key === "Escape") {
        if (!$("gps-omni-form").classList.contains("hidden")) { closeGpsOmnibox(); return; }
        closeOverlays();
        return;
      }
      if (S.place === "write") {
        if (mod && key === "z" && !ev.shiftKey) {
          if (S.editor.undoStack && S.editor.undoStack.length > 0 &&
              (S.editor.lastOpWasBlock || S.editor.selectedImgIdx >= 0 || !inField)) {
            ev.preventDefault();
            undoBlockOp();
            return;
          }
        }
        if ((mod && key === "z" && ev.shiftKey) || (ev.ctrlKey && !ev.metaKey && key === "y")) {
          if (S.editor.redoStack && S.editor.redoStack.length > 0 &&
              (S.editor.lastOpWasBlock || S.editor.selectedImgIdx >= 0 || !inField)) {
            ev.preventDefault();
            redoBlockOp();
            return;
          }
        }
        if (mod && key === "s") {
          ev.preventDefault();
          persistCurrentDraftLocal(true).then(function (ok) {
            if (ok) toast("Draft saved locally.", "ok");
          });
          return;
        }
        if (mod && ev.key === "Enter") {
          ev.preventDefault();
          openPublishSheet();
          return;
        }
      }
    });

    /* Backup/Restore & Redirects */
    wireQuickPackFeatures();

    /* Browser Back / Forward / Hash Sync + Progress Events */
    shimu.on("__shimu:route", function (d) {
      if (d && typeof d.route === "string") handleBrowserRoute(d.route, true);
    });
    shimu.on("progress", function (d) {
      if (d && d.msg && S.busy) $("busy-text").textContent = String(d.msg);
    });
  }

  /* ---- Mentions, Backup/Restore & 301 Redirects ---- */
  function extractExternalBlogMentions(md) {
    var s = String(md || "");
    var out = [], seen = {};
    var myH = verifiedHandleForEp(ownServerEp());
    var myHost = hostOf(ownServerGateway() || "") || ownServerHost();
    var re = /https?:\/\/([^\/\s)"'<>]+)\/@([a-zA-Z0-9._-]{1,32})\/blog\/([a-z0-9][a-z0-9-]{0,63})/g;
    var m;
    while ((m = re.exec(s)) !== null && out.length < 4) {
      var host = m[1].toLowerCase(), h = m[2].toLowerCase(), sl = m[3].toLowerCase();
      if (myH && h === myH.toLowerCase() && (!myHost || host === myHost.toLowerCase())) continue;
      var k = host + "/" + h + "/" + sl;
      if (!seen[k]) { seen[k] = true; out.push({ host: host, handle: h, slug: sl }); }
    }
    return out;
  }

  async function sendDetectedMentions(body, fromSlug, fromTitle, summary, fromUrl) {
    var list = extractExternalBlogMentions(body);
    var myHost = (hostOf(ownServerGateway() || "") || ownServerHost() || "").toLowerCase();
    var sent = 0;
    for (var i = 0; i < list.length; i++) {
      try {
        var srv = list[i].host ? findServerByHost(list[i].host) : null;
        if (list[i].host && !srv && (!myHost || list[i].host !== myHost)) continue;
        var targetEp = (srv && srv.endpoint) ? srv.endpoint : ownServerEp();
        var r = await shimu.call("blog.mention.send", {
          target: "@" + list[i].handle + "/blog",
          endpoint: targetEp,
          slug: list[i].slug,
          from_slug: fromSlug,
          from_title: fromTitle,
          from_url: fromUrl || "",
          excerpt: (summary || "").slice(0, 220)
        });
        if (r && r.ok) sent++;
      } catch (_e) {}
    }
    if (sent > 0) toast("Sent " + sent + " signed CES mention" + (sent > 1 ? "s" : ""), "ok");
  }

  async function loadRedirectsInSettings() {
    var box = $("set-redirects-box");
    if (!box) return;
    clearEl(box);
    if (!S.own.initialized) { box.classList.add("hidden"); return; }
    try {
      var res = await shimu.call("own.redirects.get", {});
      var map = (res && res.redirects) || {};
      var keys = Object.keys(map).sort();
      if (!keys.length) { box.classList.add("hidden"); return; }
      box.classList.remove("hidden");
      box.appendChild(el("div", "field-label", "Active 301 Redirects (" + keys.length + ")"));
      for (var i = 0; i < keys.length; i++) {
        (function (oldSl, newSl) {
          var row = el("div", "redir-row");
          row.appendChild(el("span", "", "/" + oldSl + " -> /" + newSl));
          var rm = el("button", "btn-text-xs", "Remove");
          rm.type = "button";
          rm.addEventListener("click", async function () {
            try {
              await shimu.call("own.redirect.set", { old_slug: oldSl, new_slug: "" });
              toast("Removed redirect /" + oldSl, "ok");
              loadRedirectsInSettings();
            } catch (e) { toast(cleanErrMsg(e), "error"); }
          });
          row.appendChild(rm);
          box.appendChild(row);
        })(keys[i], map[keys[i]]);
      }
    } catch (_e) {
      box.classList.add("hidden");
    }
  }

  function wireQuickPackFeatures() {
    /* #1 Full Blog Backup Export & 1-Click Restore */
    var expBtn = $("btn-backup-export");
    if (expBtn) {
      expBtn.addEventListener("click", async function () {
        if (!S.own.initialized) { toast("Publish your first story before exporting a backup.", "warn"); return; }
        setBusy(true, "Exporting full blog backup…");
        try {
          var res = await shimu.call("own.backup.export", {});
          if (res && res.ok && res.bundle) {
            var fn = "shimu-blog-backup-" + (verifiedHandleForEp(ownServerEp()) || "blog") + "-" + new Date().toISOString().slice(0, 10) + ".json";
            shimu.downloadText(fn, JSON.stringify(res.bundle, null, 2));
            toast("Backup ready (" + (res.bundle.posts ? res.bundle.posts.length : 0) + " stories) → " + fn, "ok");
          }
        } catch (err) {
          toast("Backup export failed: " + cleanErrMsg(err), "error");
        } finally {
          setBusy(false);
        }
      });
    }
    var rstBtn = $("btn-backup-restore");
    var rstPick = $("backup-picker");
    if (rstBtn && rstPick) {
      rstBtn.addEventListener("click", function () { rstPick.value = ""; rstPick.click(); });
      rstPick.addEventListener("change", function () {
        var f = rstPick.files && rstPick.files[0];
        if (!f) return;
        var reader = new FileReader();
        reader.onload = async function () {
          try {
            var bundle = JSON.parse(String(reader.result || "{}"));
            if (!bundle || bundle.format !== "shimu-blog-backup/1" || !Array.isArray(bundle.posts)) {
              toast("Invalid Shimu Blog backup JSON file.", "error");
              return;
            }
            setBusy(true, "Restoring " + bundle.posts.length + " stories to CES…", true);
            var res = await shimu.call("own.backup.restore", { bundle: bundle });
            if (res && res.own) S.own = res.own;
            renderAllVisible();
            renderGpsBar(false);
            loadRedirectsInSettings();
            toast("Restored " + (res.restored || 0) + " stories" + (res.failed ? (" (" + res.failed + " failed)") : ""), "ok");
          } catch (err) {
            toast("Restore failed: " + cleanErrMsg(err), "error");
          } finally {
            setBusy(false);
          }
        };
        reader.readAsText(f);
      });
    }
  }

  /* ---- Init ---- */
  wireEvents();
  shimu.ready.then(function () { bootLoad(true); });
})();
