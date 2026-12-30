/*
 * base/lib/ces/web/shell.js - Untamperable broker shell controller
 *
 * Security invariants:
 *   1. Zero innerHTML anywhere; all strings rendered via textContent.
 *   2. Accepts postMessage ONLY from frame.contentWindow (e.source === frame.contentWindow).
 *   3. Wraps every app message strictly as {"ch":"app", ...} (app can NEVER forge "ch":"ui").
 *   4. Only shell-owned gear buttons & link-confirm buttons send {"ch":"ui", ...}.
 *   5. External links from the sandboxed frame display the full raw URL in the
 *      shell bar and arm the confirmation button after 350ms (anti-double-click bait).
 *   6. Uploads stream from parent shell to POST /upload (iframe never sees host paths).
 */
(function () {
  "use strict";

  var MAX_APP_MSG_BYTES = 512 * 1024;
  var MAX_UPLOAD_BYTES = 1024 * 1024; /* matches broker 1 MiB cap */
  var MAX_DOWNLOAD_BYTES = 2 * 1024 * 1024;
  var lastDownloadMs = 0;

  var frame = document.getElementById("app-frame");
  var dotEl = document.getElementById("sh-dot");
  var fuelWrapEl = document.getElementById("sh-fuel-wrap");
  var fuelGhostEl = document.getElementById("sh-fuel-ghost");
  var fuelFillEl = document.getElementById("sh-fuel-fill");
  var fuelPctEl = document.getElementById("sh-fuel-pct");
  var fuelDeltaEl = document.getElementById("sh-fuel-delta");
  var fuelMks = [
    { el: document.getElementById("sh-mk-1"), min: 100000000 },
    { el: document.getElementById("sh-mk-2"), min: 1000000000 },
    { el: document.getElementById("sh-mk-3"), min: 10000000000 },
    { el: document.getElementById("sh-mk-4"), min: 100000000000 }
  ];
  var homeEl = document.getElementById("sh-home");
  var serversEl = document.getElementById("sh-servers");
  var budgetEl = document.getElementById("sh-budget");
  var daemonEl = document.getElementById("sh-daemon");
  var gearsEl = document.getElementById("sh-gears");
  var openBar = document.getElementById("open-bar");
  var openUrlEl = document.getElementById("open-url");
  var openConfirmBtn = document.getElementById("open-confirm");
  var openCancelBtn = document.getElementById("open-cancel");
  var dlBar = document.getElementById("dl-bar");
  var dlNameEl = document.getElementById("dl-name");
  var dlConfirmBtn = document.getElementById("dl-confirm");
  var dlCancelBtn = document.getElementById("dl-cancel");
  var pendingDownload = null;
  var toastBox = document.getElementById("toast-box");
  var shutdownVeil = document.getElementById("shutdown-veil");
  var shutdownMsg = document.getElementById("shutdown-msg");
  var shutdownSub = document.getElementById("shutdown-sub");
  var shutdownRetryBtn = document.getElementById("shutdown-retry");
  var baseDocTitle = document.title || "Shimu";

  var metaFrame = document.querySelector('meta[name="shimu-frame"]');
  var frameSrc = metaFrame ? String(metaFrame.getAttribute("content") || "") : "";
  if (frameSrc && frameSrc.indexOf("/a/") === 0) {
    frame.setAttribute("src", frameSrc);
  }

  var ws = null;
  var wsOpen = false;
  var frameHello = false;
  var pendingOpenUrl = null;
  var openArmTimer = null;
  var trustedGateways = [];
  var lastFastOpenMs = 0;

  function currentHashRoute() {
    var h = String(location.hash || "");
    if (h.indexOf("#") === 0) h = h.slice(1);
    return h;
  }

  function sanitizeRoute(raw) {
    var s = String(raw || "").trim();
    if (!s || s.length > 512) return "";
    if (s.indexOf("/") !== 0) s = "/" + s;
    for (var i = 0; i < s.length; i++) {
      var c = s.charCodeAt(i);
      if (c < 32 || c === 127) return "";
    }
    return s;
  }

  function sanitizeTitle(raw) {
    var s = String(raw || "").replace(/[\r\n\t]+/g, " ").trim();
    return s.length > 160 ? s.slice(0, 160) : s;
  }

  function postToFrame(obj) {
    if (!frame || !frame.contentWindow) return;
    try { frame.contentWindow.postMessage(obj, "*"); } catch (_e) {}
  }

  var lastPostedRoute = null;
  function notifyFrameRoute() {
    if (!frameHello) return;
    var r = currentHashRoute();
    if (r === lastPostedRoute) return;
    lastPostedRoute = r;
    postToFrame({ __shimu: 1, t: "route", route: r });
  }
  window.addEventListener("hashchange", notifyFrameRoute);
  window.addEventListener("popstate", notifyFrameRoute);

  function showToast(text, level) {
    var el = document.createElement("div");
    el.className = "sh-toast sh-toast-" + (level || "info");
    el.textContent = String(text || "");
    toastBox.appendChild(el);
    setTimeout(function () {
      if (el.parentNode) el.parentNode.removeChild(el);
    }, 3400);
  }

  function fmtRaw(n) {
    n = Math.max(0, Number(n) || 0);
    if (n >= 1000000000000) return (n / 1000000000000).toFixed(2).replace(/\.?0+$/, "") + "T";
    if (n >= 10000000000) return (n / 1000000000).toFixed(1).replace(/\.0$/, "") + "B";
    if (n >= 1000000000) return (n / 1000000000).toFixed(2).replace(/0$/, "").replace(/\.0$/, "") + "B";
    if (n >= 100000000) return Math.round(n / 1000000) + "M";
    if (n >= 1000000) return (n / 1000000).toFixed(1).replace(/\.0$/, "") + "M";
    if (n >= 1000) return Math.round(n / 1000) + "K";
    return String(Math.round(n));
  }

  /* 4-quarter exponential gauge:
   *   Q1 (0-25%):   0 -> 100M (1x, linear so 0 is truly empty)
   *   Q2 (25-50%):  100M -> 1B (10x, log10)
   *   Q3 (50-75%):  1B -> 10B (100x, log10)
   *   Q4 (75-100%): 10B -> 100B (1000x, log10)
   */
  function fuelGaugePct(balRaw) {
    var b = Math.max(0, Number(balRaw) || 0);
    if (b <= 0) return 0;
    if (b <= 100000000) return Math.max(1.5, (b / 100000000) * 25);
    var decade = Math.log(b / 100000000) / Math.LN10;
    return Math.max(25, Math.min(100, 25 + decade * 25));
  }

  /* ---- Game-Netcode Real-Time Credit Meter (60fps Prediction + Reconciliation) ---- */
  var fuelState = {
    inited: false,
    hasBal: false,
    dispBal: 0,
    targetBal: 0,
    ghostBal: 0,
    ghostMode: "",     /* "" | "drain" | "charge" */
    ghostHoldUntil: 0,
    mining: false,
    fallbackPct: 0,
    predicted: false,
    motionDir: 0,      /* -1 draining | 0 settled | 1 charging */
    lastFrameMs: 0,
    rafId: 0,
    deltaShown: 0,
    deltaHideTimer: null,
    authAnchorBal: null
  };

  function showFuelDelta(deltaRaw) {
    if (!fuelDeltaEl || !isFinite(deltaRaw) || Math.abs(deltaRaw) < 100000) return;
    var sign = deltaRaw > 0 ? "+" : "-";
    fuelDeltaEl.textContent = sign + fmtRaw(Math.abs(deltaRaw));
    fuelDeltaEl.className = "sh-delta show " + (deltaRaw > 0 ? "charge" : "drain");
    if (fuelDeltaEl.classList && fuelState.deltaHideTimer) {
      clearTimeout(fuelState.deltaHideTimer);
    }
    fuelState.deltaHideTimer = setTimeout(function () {
      fuelState.deltaHideTimer = null;
      fuelState.deltaShown = 0;
      if (fuelDeltaEl) fuelDeltaEl.className = "sh-delta";
    }, 1800);
  }

  function paintFuelFrame() {
    var hasBal = fuelState.hasBal;
    var bal = Math.max(0, fuelState.dispBal);
    var pct = hasBal ? fuelGaugePct(bal) : Math.max(0, Math.min(100, fuelState.fallbackPct));
    fuelFillEl.style.width = pct.toFixed(2) + "%";

    if (fuelGhostEl) {
      if (hasBal && fuelState.ghostMode) {
        var gPct = fuelGaugePct(Math.max(0, fuelState.ghostBal));
        fuelGhostEl.style.width = gPct.toFixed(2) + "%";
        fuelGhostEl.className = "sh-meter-ghost " + fuelState.ghostMode;
      } else {
        fuelGhostEl.style.width = "0%";
        fuelGhostEl.className = "sh-meter-ghost";
      }
    }

    var cls = "sh-meter-fill";
    if (hasBal ? bal < 20000000 : pct < 15) cls += " crit";
    else if (hasBal ? bal < 100000000 : pct < 25) cls += " low";
    else if (hasBal && bal >= 100000000000) cls += " overdrive";
    if (fuelState.motionDir < 0) cls += " draining";
    else if (fuelState.motionDir > 0) cls += " charging";
    if (fuelState.mining) cls += " mining";
    fuelFillEl.className = cls;

    for (var mi = 0; mi < fuelMks.length; mi++) {
      if (fuelMks[mi].el) fuelMks[mi].el.classList.toggle("reached", hasBal && bal >= fuelMks[mi].min);
    }

    var balTxt = hasBal ? fmtRaw(bal) : (Math.round(pct) + "%");
    fuelPctEl.textContent = balTxt + (fuelState.mining ? " ⚡" : "");
    var vCls = "sh-val";
    if (fuelState.motionDir < 0) vCls += " draining";
    else if (fuelState.motionDir > 0) vCls += " charging";
    fuelPctEl.className = vCls;
  }

  function stepFuelAnim(nowMs) {
    fuelState.rafId = 0;
    var dt = fuelState.lastFrameMs ? Math.min(0.05, Math.max(0.004, (nowMs - fuelState.lastFrameMs) / 1000)) : 0.016;
    fuelState.lastFrameMs = nowMs;

    var diff = fuelState.targetBal - fuelState.dispBal;
    var eps = Math.max(25000, Math.abs(fuelState.targetBal) * 0.0012);
    var active = false;

    if (Math.abs(diff) > eps) {
      /* Critically-damped exponential glide (framerate-independent, retargets cleanly mid-flight) */
      var kMain = diff < 0 ? 9.5 : 7.5;
      fuelState.dispBal += diff * (1 - Math.exp(-kMain * dt));
      fuelState.motionDir = diff < 0 ? -1 : 1;
      active = true;
    } else {
      fuelState.dispBal = fuelState.targetBal;
      fuelState.motionDir = 0;
    }

    if (fuelState.ghostMode === "drain") {
      if (nowMs < fuelState.ghostHoldUntil) {
        active = true;
      } else {
        var gDiff = fuelState.dispBal - fuelState.ghostBal;
        if (Math.abs(gDiff) > eps) {
          fuelState.ghostBal += gDiff * (1 - Math.exp(-6.5 * dt));
          active = true;
        } else {
          fuelState.ghostBal = fuelState.dispBal;
          fuelState.ghostMode = "";
        }
      }
    } else if (fuelState.ghostMode === "charge") {
      fuelState.ghostBal = fuelState.targetBal;
      if (Math.abs(fuelState.targetBal - fuelState.dispBal) > eps) {
        active = true;
      } else {
        fuelState.ghostMode = "";
      }
    }

    paintFuelFrame();
    if (active) {
      fuelState.rafId = requestAnimationFrame(stepFuelAnim);
    } else {
      fuelState.lastFrameMs = 0;
    }
  }

  function kickFuelAnim() {
    if (!fuelState.rafId) {
      fuelState.lastFrameMs = 0;
      fuelState.rafId = requestAnimationFrame(stepFuelAnim);
    }
  }

  function renderTelemetry(t) {
    if (!t || typeof t !== "object") return;
    var hasBal = typeof t.balance_raw === "number";
    var bal = hasBal ? Math.max(0, Number(t.balance_raw) || 0) : 0;
    var pct = Math.max(0, Math.min(100, Number(t.fuel_pct) || 0));
    var isPred = t.predicted === true;
    fuelState.hasBal = hasBal;
    fuelState.mining = !!t.mining;
    fuelState.fallbackPct = pct;
    fuelState.predicted = isPred;

    if (!hasBal) {
      paintFuelFrame();
    } else if (!fuelState.inited) {
      fuelState.inited = true;
      fuelState.dispBal = bal;
      fuelState.targetBal = bal;
      fuelState.ghostBal = bal;
      fuelState.ghostMode = "";
      fuelState.authAnchorBal = bal;
      paintFuelFrame();
    } else {
      var prevTarget = fuelState.targetBal;
      var delta = bal - prevTarget;
      fuelState.targetBal = bal;
      if (Math.abs(delta) >= 50000) {
        var nowMs = performance.now ? performance.now() : Date.now();
        if (bal < fuelState.dispBal) {
          /* Drain: lock warm ember ghost at the higher watermark briefly, then trail down */
          fuelState.ghostBal = Math.max(fuelState.ghostBal, fuelState.dispBal);
          fuelState.ghostMode = "drain";
          fuelState.ghostHoldUntil = nowMs + 200;
        } else if (bal > fuelState.dispBal) {
          /* Charge: emerald leading ghost jumps ahead, main bar surges up to fill it */
          fuelState.ghostBal = bal;
          fuelState.ghostMode = "charge";
        }
        /* Show clean net delta without double-counting optimistic prediction + authoritative reconciliation */
        if (isPred) {
          fuelState.deltaShown += delta;
          showFuelDelta(fuelState.deltaShown);
        } else {
          var authDelta = (fuelState.authAnchorBal !== null) ? (bal - fuelState.authAnchorBal) : delta;
          fuelState.authAnchorBal = bal;
          if (Math.abs(authDelta) >= 100000) {
            fuelState.deltaShown = authDelta;
            showFuelDelta(authDelta);
          } else {
            fuelState.deltaShown = 0;
            if (fuelDeltaEl) fuelDeltaEl.className = "sh-delta";
          }
        }
        kickFuelAnim();
      } else {
        if (!isPred) fuelState.authAnchorBal = bal;
        paintFuelFrame();
      }
    }

    if (fuelWrapEl && hasBal) {
      fuelWrapEl.title = bal.toLocaleString() + " raw" + (isPred ? " (confirming...)" : "") + " · log scale: 100M · 1B · 10B · 100B";
    }

    var homeEp = String(t.home_ep || "");
    var homeDisp = homeEp.replace(/:53830$/, "");
    homeEl.textContent = homeDisp || "Offline";
    homeEl.title = homeEp ? ("Home CES server: " + homeEp) : "No home CES server configured";

    var up = Number(typeof t.servers_healthy === "number" ? t.servers_healthy : t.mesh_healthy) || 0;
    var tot = Number(typeof t.servers_total === "number" ? t.servers_total : t.mesh_total) || 0;
    var cpct = Number(t.commons_pct) || 0;
    var srvSep = serversEl.previousElementSibling;
    var showSrvs = (tot > 1 || up < tot || cpct > 0);
    if (showSrvs) {
      serversEl.textContent = up + "/" + tot + " servers" + (cpct > 0 ? " · Commons " + cpct + "%" : "");
      serversEl.classList.remove("sh-hidden");
      if (srvSep && srvSep.classList.contains("sh-sep")) srvSep.classList.remove("sh-hidden");
    } else {
      serversEl.classList.add("sh-hidden");
      if (srvSep && srvSep.classList.contains("sh-sep")) srvSep.classList.add("sh-hidden");
    }

    var budgetSepEl = document.getElementById("sh-budget-sep");
    var showBudget = (typeof t.budget_remaining === "number" && typeof t.budget_max === "number" && t.budget_max > 0);
    if (showBudget) {
      budgetEl.textContent = "Budget " + fmtRaw(t.budget_remaining) + "/" + fmtRaw(t.budget_max);
      budgetEl.classList.remove("sh-hidden");
      if (budgetSepEl) budgetSepEl.classList.remove("sh-hidden");
    } else {
      budgetEl.classList.add("sh-hidden");
      if (budgetSepEl) budgetSepEl.classList.add("sh-hidden");
    }

    var pmode = String(t.daemon_mode || "OFF").toUpperCase();
    var gear = String(t.gear || "off").toLowerCase();
    var daemonSep = daemonEl.previousElementSibling;
    if (t.bootstrap_mining) {
      var bthr = Number(t.threads) || 1;
      daemonEl.textContent = "Mining first credits (" + bthr + "T)";
      daemonEl.title = "You have no credits yet, so this computer mines the first ones. Click OFF to stop.";
      daemonEl.classList.remove("sh-hidden");
      if (daemonSep && daemonSep.classList.contains("sh-sep")) daemonSep.classList.remove("sh-hidden");
    } else if (t.mining) {
      var thr = Number(t.threads) || 1;
      daemonEl.textContent = "Mining (" + thr + "T)";
      daemonEl.title = "Mining credits with " + thr + (thr === 1 ? " thread" : " threads");
      daemonEl.classList.remove("sh-hidden");
      if (daemonSep && daemonSep.classList.contains("sh-sep")) daemonSep.classList.remove("sh-hidden");
    } else if (pmode === "OFF" && gear !== "off") {
      daemonEl.textContent = "Miner stopped";
      daemonEl.title = "The background miner does not run";
      daemonEl.classList.remove("sh-hidden");
      if (daemonSep && daemonSep.classList.contains("sh-sep")) daemonSep.classList.remove("sh-hidden");
    } else {
      daemonEl.classList.add("sh-hidden");
      if (daemonSep && daemonSep.classList.contains("sh-sep")) daemonSep.classList.add("sh-hidden");
    }

    var btns = gearsEl.querySelectorAll("button.sh-gear");
    for (var i = 0; i < btns.length; i++) {
      var b = btns[i];
      var g = b.getAttribute("data-gear");
      b.className = "sh-gear" + (g === gear ? (g === "full" ? " active-full" : " active") : "");
    }
    if (Array.isArray(t.trusted_gateways)) {
      var nextGw = [];
      for (var j = 0; j < t.trusted_gateways.length; j++) {
        var gw = String(t.trusted_gateways[j] || "").trim().toLowerCase();
        if (gw.indexOf("https://") === 0) nextGw.push(gw);
      }
      trustedGateways = nextGw;
    }
  }

  function setDot(state) {
    dotEl.className = "sh-dot sh-dot-" + state;
  }

  function wsSend(obj) {
    if (ws && ws.readyState === 1) {
      ws.send(JSON.stringify(obj));
      return true;
    }
    return false;
  }

  /* ---- Mining Level Buttons (Untamperable ch:"ui") ---- */
  gearsEl.addEventListener("click", function (ev) {
    var btn = ev.target && ev.target.closest ? ev.target.closest("button.sh-gear") : null;
    if (!btn) return;
    var g = btn.getAttribute("data-gear");
    if (!g) return;
    if (!wsSend({ ch: "ui", u: "gear", gear: g })) {
      showDisconnectedVeil("This Shimu tab is disconnected.", "The local backend for this tab stopped. Switch to the newer tab or relaunch from your terminal.");
      showToast("Disconnected: this tab's Shimu backend stopped.", "error");
    }
  });

  /* ---- External Link Confirmation Sheet ---- */
  function hideOpenBar() {
    pendingOpenUrl = null;
    if (openArmTimer) { clearTimeout(openArmTimer); openArmTimer = null; }
    openConfirmBtn.disabled = true;
    openBar.classList.add("sh-hidden");
  }

  function askOpenUrl(url) {
    if (pendingOpenUrl) {
      showToast("Confirm or cancel the current link prompt before opening another.", "warn");
      return;
    }
    var parsed = null;
    try { parsed = new URL(String(url || "")); } catch (_e) { parsed = null; }
    if (!parsed || parsed.protocol !== "https:" || parsed.username || parsed.password) {
      showToast("Blocked unsafe or non-HTTPS link request from app.", "warn");
      return;
    }
    var canonical = parsed.href;
    pendingOpenUrl = canonical;
    openUrlEl.textContent = canonical;
    openConfirmBtn.disabled = true;
    openBar.classList.remove("sh-hidden");
    if (openArmTimer) clearTimeout(openArmTimer);
    openArmTimer = setTimeout(function () {
      openArmTimer = null;
      if (pendingOpenUrl === canonical) openConfirmBtn.disabled = false;
    }, 350);
  }

  openConfirmBtn.addEventListener("click", function () {
    if (!pendingOpenUrl || openConfirmBtn.disabled) return;
    var u = pendingOpenUrl;
    hideOpenBar();
    wsSend({ ch: "ui", u: "open_url", url: u });
  });
  openCancelBtn.addEventListener("click", hideOpenBar);

  /* ---- Sandboxed Iframe Upload Bridge ---- */
  var MAX_INFLIGHT_UPLOADS = 4;
  var inflightUploads = Object.create(null);
  var inflightUploadCount = 0;

  function releaseUploadSlot(uid) {
    var k = String(uid);
    if (Object.prototype.hasOwnProperty.call(inflightUploads, k)) {
      delete inflightUploads[k];
      inflightUploadCount = Math.max(0, inflightUploadCount - 1);
    }
  }

  function clearInflightUploads() {
    var keys = Object.keys(inflightUploads);
    inflightUploads = {};
    inflightUploadCount = 0;
    for (var i = 0; i < keys.length; i++) {
      var entry = null;
      try { entry = keys[i]; } catch (_e) {}
      postToFrame({ __shimu: 1, t: "up_done", id: entry, error: { code: "E_DISCONNECTED", msg: "broker disconnected" } });
    }
  }

  function handleFrameUpload(d) {
    var uid = d.id;
    var uk = String(uid);
    if (Object.prototype.hasOwnProperty.call(inflightUploads, uk)) {
      postToFrame({ __shimu: 1, t: "up_done", id: uid, error: { code: "E_BUSY", msg: "duplicate upload id already in flight" } });
      return;
    }
    if (inflightUploadCount >= MAX_INFLIGHT_UPLOADS) {
      postToFrame({ __shimu: 1, t: "up_done", id: uid, error: { code: "E_BUSY", msg: "too many concurrent uploads (max 4)" } });
      return;
    }
    var rawName = String(d.name || (d.file && d.file.name) || "upload.bin");
    var ftype = String(d.type || (d.file && d.file.type) || "application/octet-stream");
    var blob = null;
    if (d.bytes instanceof ArrayBuffer) {
      if (d.bytes.byteLength > MAX_UPLOAD_BYTES) {
        postToFrame({ __shimu: 1, t: "up_done", id: uid, error: { code: "E_TOO_LARGE", msg: "file exceeds 1 MiB cap" } });
        return;
      }
      blob = new Blob([d.bytes], { type: ftype });
    } else if (ArrayBuffer.isView(d.bytes)) {
      if (d.bytes.byteLength > MAX_UPLOAD_BYTES) {
        postToFrame({ __shimu: 1, t: "up_done", id: uid, error: { code: "E_TOO_LARGE", msg: "file exceeds 1 MiB cap" } });
        return;
      }
      blob = new Blob([d.bytes], { type: ftype });
    } else if (d.file instanceof Blob) {
      blob = d.file;
    } else {
      postToFrame({ __shimu: 1, t: "up_done", id: uid, error: { code: "E_UPLOAD", msg: "invalid file object" } });
      return;
    }
    if (blob.size > MAX_UPLOAD_BYTES) {
      postToFrame({ __shimu: 1, t: "up_done", id: uid, error: { code: "E_TOO_LARGE", msg: "file exceeds 1 MiB cap" } });
      return;
    }
    var fname = encodeURIComponent(rawName);
    var xhr = new XMLHttpRequest();
    inflightUploads[uk] = xhr;
    inflightUploadCount++;
    xhr.open("POST", "/upload?name=" + fname, true);
    xhr.setRequestHeader("Content-Type", ftype);
    if (xhr.upload) {
      xhr.upload.onprogress = function (ev) {
        var loaded = ev.loaded || 0;
        var total = ev.total || blob.size || 0;
        var pct = total > 0 ? Math.min(100, Math.round((loaded / total) * 100)) : 0;
        postToFrame({ __shimu: 1, t: "up_prog", id: uid, loaded: loaded, total: total, pct: pct });
      };
    }
    xhr.onload = function () {
      if (xhr.status !== 200) {
        releaseUploadSlot(uid);
        postToFrame({ __shimu: 1, t: "up_done", id: uid, error: { code: "E_UPLOAD", msg: "upload HTTP " + xhr.status } });
        return;
      }
      var meta = null;
      try { meta = JSON.parse(xhr.responseText); } catch (_e) {
        releaseUploadSlot(uid);
        postToFrame({ __shimu: 1, t: "up_done", id: uid, error: { code: "E_UPLOAD", msg: "malformed upload response" } });
        return;
      }
      if (!wsSend({ ch: "app_up", id: uid, file: meta })) {
        releaseUploadSlot(uid);
        postToFrame({ __shimu: 1, t: "up_done", id: uid, error: { code: "E_DISCONNECTED", msg: "broker disconnected" } });
      }
    };
    xhr.onerror = function () {
      releaseUploadSlot(uid);
      postToFrame({ __shimu: 1, t: "up_done", id: uid, error: { code: "E_UPLOAD", msg: "upload failed (network error)" } });
    };
    xhr.onabort = function () {
      releaseUploadSlot(uid);
      postToFrame({ __shimu: 1, t: "up_done", id: uid, error: { code: "E_ABORTED", msg: "upload aborted" } });
    };
    xhr.send(blob);
  }

  /* ---- Safe Plain-Text / Markdown / JSON Download Bridge (preserves iframe sandbox) ---- */
  function hideDownloadBar() {
    pendingDownload = null;
    if (dlBar) dlBar.classList.add("sh-hidden");
  }

  function triggerDownload(base, text) {
    try {
      var mime = /\.json$/i.test(base) ? "application/json;charset=utf-8" : "text/plain;charset=utf-8";
      var blob = new Blob([text], { type: mime });
      var url = URL.createObjectURL(blob);
      var a = document.createElement("a");
      a.href = url;
      a.download = base;
      a.className = "sh-hidden";
      document.body.appendChild(a);
      a.click();
      setTimeout(function () {
        if (a.parentNode) a.parentNode.removeChild(a);
        URL.revokeObjectURL(url);
      }, 1000);
      return true;
    } catch (_e) {
      showToast("Browser blocked file download.", "warn");
      return false;
    }
  }

  if (dlConfirmBtn) {
    dlConfirmBtn.addEventListener("click", function () {
      var item = pendingDownload;
      hideDownloadBar();
      if (item) triggerDownload(item.name, item.text);
    });
  }
  if (dlCancelBtn) {
    dlCancelBtn.addEventListener("click", hideDownloadBar);
  }

  function handleFrameDownload(d) {
    var nowMs = Date.now();
    if ((nowMs - lastDownloadMs) < 350) return;
    if (typeof d.text !== "string" || d.text.length > MAX_DOWNLOAD_BYTES) {
      showToast("Export blocked: file exceeds 2 MiB text limit.", "warn");
      return;
    }
    var rawName = String(d.name || "export.md").replace(/\\/g, "/");
    var base = rawName.slice(rawName.lastIndexOf("/") + 1).replace(/[^A-Za-z0-9._-]+/g, "-").replace(/^\.+/, "");
    if (!base) base = "export.md";
    if (!/\.(md|markdown|txt|json)$/i.test(base)) base = base + ".md";
    if (base.length > 80) base = base.slice(0, 75) + (base.slice(-5).toLowerCase() === ".json" ? ".json" : ".md");
    lastDownloadMs = nowMs;
    if (navigator.userActivation && !navigator.userActivation.isActive) {
      if (dlBar && dlNameEl) {
        pendingDownload = { name: base, text: d.text };
        dlNameEl.textContent = base + " (" + Math.ceil(d.text.length / 1024) + " KiB)";
        dlBar.classList.remove("sh-hidden");
      } else {
        showToast("Blocked automatic file download without user interaction.", "warn");
      }
      return;
    }
    triggerDownload(base, d.text);
  }

  /* ---- postMessage Bridge (STRICTLY e.source === frame.contentWindow) ---- */
  window.addEventListener("message", function (ev) {
    if (!frame || ev.source !== frame.contentWindow) return;
    var d = ev.data;
    if (!d || typeof d !== "object" || d.__shimu !== 1) return;
    if (d.t === "hello") {
      frameHello = true;
      var initRoute = currentHashRoute();
      if (wsOpen) postToFrame({ __shimu: 1, t: "ready", route: initRoute });
    } else if (d.t === "nav") {
      var title = sanitizeTitle(d.title);
      if (title) {
        baseDocTitle = title;
        document.title = wsOpen ? title : ("[Disconnected] " + title);
      }
      var r = sanitizeRoute(d.route);
      if (r && r !== currentHashRoute()) {
        lastPostedRoute = r;
        try {
          if (d.replace) history.replaceState(null, "", "#" + r);
          else history.pushState(null, "", "#" + r);
        } catch (_e) {
          location.hash = r;
        }
      }
    } else if (d.t === "rpc") {
      var raw = "";
      try { raw = JSON.stringify(d.body); } catch (_e) { return; }
      if (raw.length > MAX_APP_MSG_BYTES) {
        if (d.body && (typeof d.body.id === "number" || typeof d.body.id === "string")) {
          postToFrame({ __shimu: 1, t: "msg", body: { jsonrpc: "2.0", id: d.body.id, error: { code: -32005, message: "message exceeds size limit", data: { code: "E_TOO_LARGE" } } } });
        }
        return;
      }
      if (!wsSend({ ch: "app", body: d.body })) {
        if (d.body && (typeof d.body.id === "number" || typeof d.body.id === "string")) {
          postToFrame({ __shimu: 1, t: "msg", body: { jsonrpc: "2.0", id: d.body.id, error: { code: -32006, message: "broker disconnected", data: { code: "E_DISCONNECTED" } } } });
        }
      }
    } else if (d.t === "theme") {
      var th = d.theme === "dark" ? "dark" : "light";
      document.documentElement.setAttribute("data-theme", th);
    } else if (d.t === "up") {
      handleFrameUpload(d);
    } else if (d.t === "download") {
      handleFrameDownload(d);
    } else if (d.t === "open") {
      askOpenUrl(d.url);
    }
  });

  /* ---- WebSocket Connection to Broker (Fail-Loud Disconnect Veil) ---- */
  var reconnectMs = 250;
  var reconnectTimer = null;
  var wasEverOpen = false;
  var explicitShutdown = false;
  var closedRetries = 0;

  function showDisconnectedVeil(msg, sub) {
    shutdownMsg.textContent = String(msg || "This Shimu session ended.");
    if (shutdownSub) {
      shutdownSub.textContent = String(sub || "The local Shimu process for this tab stopped or restarted in a newer tab. Switch to the newer tab or relaunch from your terminal.");
    }
    shutdownVeil.classList.remove("sh-hidden");
    setDot("err");
    if (document.title.indexOf("[Disconnected]") !== 0) {
      document.title = "[Disconnected] " + (baseDocTitle || document.title || "Shimu");
    }
  }

  function hideDisconnectedVeil() {
    shutdownVeil.classList.add("sh-hidden");
    if (baseDocTitle) document.title = baseDocTitle;
  }

  if (shutdownRetryBtn) {
    shutdownRetryBtn.addEventListener("click", function () {
      if (reconnectTimer) { clearTimeout(reconnectTimer); reconnectTimer = null; }
      explicitShutdown = false;
      reconnectMs = 250;
      connect();
    });
  }

  function connect() {
    var proto = location.protocol === "https:" ? "wss:" : "ws:";
    if (shutdownVeil.classList.contains("sh-hidden")) setDot("conn");
    try { ws = new WebSocket(proto + "//" + location.host + "/ws"); } catch (_e) { scheduleReconnect(); return; }

    ws.onopen = function () {
      var wasDown = !shutdownVeil.classList.contains("sh-hidden");
      wsOpen = true;
      wasEverOpen = true;
      explicitShutdown = false;
      closedRetries = 0;
      reconnectMs = 250;
      setDot("ok");
      hideDisconnectedVeil();
      wsSend({ ch: "ui", u: "hello" });
      if (frameHello) postToFrame({ __shimu: 1, t: "ready", route: currentHashRoute() });
      if (wasDown) showToast("Reconnected to Shimu backend.", "ok");
    };

    ws.onmessage = function (ev) {
      var m = null;
      try { m = JSON.parse(ev.data); } catch (_e) { return; }
      if (!m || typeof m !== "object") return;
      if (m.ch === "app") {
        postToFrame({ __shimu: 1, t: "msg", body: m.body });
      } else if (m.ch === "app_up") {
        releaseUploadSlot(m.id);
        postToFrame({ __shimu: 1, t: "up_done", id: m.id, result: m.result, error: m.error });
      } else if (m.ch === "ui") {
        if (m.u === "telemetry") {
          renderTelemetry(m.data);
        } else if (m.u === "toast") {
          showToast(m.text, m.level);
        } else if (m.u === "title" && typeof m.title === "string") {
          baseDocTitle = m.title;
          document.title = wsOpen ? m.title : ("[Disconnected] " + m.title);
        } else if (m.u === "shutdown") {
          explicitShutdown = true;
          showDisconnectedVeil(m.text || "This Shimu session ended.", "You can close this tab, switch to a newer tab, or relaunch from your terminal.");
        }
      }
    };

    ws.onclose = function () {
      var wasOpen = wsOpen;
      wsOpen = false;
      ws = null;
      closedRetries++;
      clearInflightUploads();
      if (wasOpen) postToFrame({ __shimu: 1, t: "disconnected" });
      if (explicitShutdown) {
        setDot("err");
        return;
      }
      if (wasEverOpen && closedRetries >= 2) {
        showDisconnectedVeil("Disconnected from Shimu backend.", "This tab's local process stopped (or restarted in a newer tab). Close this stale tab, switch to the newer tab, or relaunch.");
      } else {
        setDot("warn");
      }
      scheduleReconnect();
    };
    ws.onerror = function () {};
  }

  function scheduleReconnect() {
    if (reconnectTimer) return;
    reconnectTimer = setTimeout(function () {
      reconnectTimer = null;
      reconnectMs = Math.min(reconnectMs * 2, 3000);
      connect();
    }, reconnectMs);
  }

  connect();
})();
