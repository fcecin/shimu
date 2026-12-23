/*
 * base/lib/webapp/web/shimu.js — Zero-dependency browser RPC/event/upload SDK
 *
 * Works identically in BOTH modes:
 *   - Standalone trusted local apps (direct WebSocket to /ws + POST /upload)
 *   - Brokered jailed apps inside <iframe sandbox="allow-scripts allow-forms">
 *     (postMessage bridge to outer untamperable broker shell)
 *
 * Public API:
 *   await shimu.call(method, params, { signal, timeoutMs })
 *   const off = shimu.on(event, fn)
 *   const res = await shimu.upload(file, { onprogress })
 *   await shimu.open(url)
 *   shimu.mode   // "standalone" | "brokered"
 *   shimu.ready  // Promise<void>
 */
(function () {
  "use strict";

  /* Install an in-memory Storage fallback when sandboxed opaque origin throws SecurityError. */
  function installSafeStorage(prop) {
    try {
      var s = window[prop];
      var k = "__shimu_probe__";
      s.setItem(k, "1");
      s.removeItem(k);
    } catch (_err) {
      var store = Object.create(null);
      var mem = {
        get length() { return Object.keys(store).length; },
        key: function (i) { var ks = Object.keys(store); return i >= 0 && i < ks.length ? ks[i] : null; },
        getItem: function (k) { k = String(k); return Object.prototype.hasOwnProperty.call(store, k) ? store[k] : null; },
        setItem: function (k, v) { store[String(k)] = String(v); },
        removeItem: function (k) { delete store[String(k)]; },
        clear: function () { store = Object.create(null); }
      };
      try {
        Object.defineProperty(window, prop, { value: mem, configurable: true });
      } catch (_e2) {}
    }
  }
  installSafeStorage("localStorage");
  installSafeStorage("sessionStorage");

  var isBrokered = (window.origin === "null") ||
                   (window.parent && window.parent !== window &&
                    typeof location === "object" && String(location.pathname || "").indexOf("/a/") === 0);

  var nextId = 1;
  var pending = Object.create(null);   /* id -> { resolve, reject, timer, abortCleanup } */
  var upPending = Object.create(null); /* id -> { resolve, reject, onprogress } */
  var listeners = Object.create(null); /* event -> [fn, ...] */
  var outQueue = [];
  var connected = false;
  var hasConnectedOnce = false;
  var ws = null;
  var initialRoute = "";
  var readyResolve = null;
  var readyPromise = new Promise(function (res) { readyResolve = res; });

  function makeErr(code, msg) {
    var e = new Error(String(msg || code || "shimu error"));
    e.code = String(code || "E_APP");
    return e;
  }

  function emitLocal(ev, data) {
    var list = listeners[ev];
    if (list && list.length) {
      var copy = list.slice();
      for (var i = 0; i < copy.length; i++) {
        try { copy[i](data, ev); } catch (err) { console.error("shimu.on handler error:", err); }
      }
    }
    var wild = listeners["*"];
    if (wild && wild.length && ev !== "*") {
      var wcopy = wild.slice();
      for (var j = 0; j < wcopy.length; j++) {
        try { wcopy[j](ev, data); } catch (err2) { console.error("shimu.on('*') error:", err2); }
      }
    }
  }

  function rejectAllPending(code, msg) {
    var ks = Object.keys(pending);
    for (var i = 0; i < ks.length; i++) {
      var id = ks[i];
      var p = pending[id];
      delete pending[id];
      if (p.timer) clearTimeout(p.timer);
      if (p.abortCleanup) p.abortCleanup();
      p.reject(makeErr(code, msg));
    }
    var uks = Object.keys(upPending);
    for (var j = 0; j < uks.length; j++) {
      var uid = uks[j];
      var u = upPending[uid];
      delete upPending[uid];
      u.reject(makeErr(code, msg));
    }
  }

  function handleIncoming(msg) {
    if (!msg || typeof msg !== "object" || msg.jsonrpc !== "2.0") return;
    if (typeof msg.method === "string" && msg.id === undefined) {
      emitLocal(msg.method, msg.params);
      return;
    }
    if (typeof msg.id === "number" || typeof msg.id === "string") {
      var p = pending[String(msg.id)];
      if (!p) return;
      delete pending[String(msg.id)];
      if (p.timer) clearTimeout(p.timer);
      if (p.abortCleanup) p.abortCleanup();
      if (msg.error && typeof msg.error === "object") {
        var sym = (msg.error.data && msg.error.data.code) || msg.error.code || "E_APP";
        var err = makeErr(sym, msg.error.message || msg.error.msg || "call failed");
        if (typeof msg.error.code === "number") err.rpcCode = msg.error.code;
        p.reject(err);
      } else {
        p.resolve(msg.result);
      }
    }
  }

  function flushQueue() {
    if (!connected || !outQueue.length) return;
    var q = outQueue;
    outQueue = [];
    for (var i = 0; i < q.length; i++) {
      var req = q[i];
      if (req && (typeof req.id === "number" || typeof req.id === "string") && !pending[String(req.id)]) {
        continue; /* skip timed-out or aborted calls */
      }
      sendRaw(req);
    }
  }

  function sendRaw(obj) {
    if (isBrokered) {
      window.parent.postMessage({ __shimu: 1, t: "rpc", body: obj }, "*");
    } else if (ws && ws.readyState === 1) {
      ws.send(JSON.stringify(obj));
    } else {
      outQueue.push(obj);
    }
  }

  /* ---- Transport Initialization ---- */
  if (isBrokered) {
    window.addEventListener("message", function (ev) {
      if (ev.source !== window.parent) return;
      var d = ev.data;
      if (!d || typeof d !== "object" || d.__shimu !== 1) return;
      if (d.t === "ready") {
        connected = true;
        hasConnectedOnce = true;
        if (typeof d.route === "string") initialRoute = d.route;
        if (readyResolve) { readyResolve(); readyResolve = null; }
        flushQueue();
        emitLocal("__shimu:connected", { mode: "brokered", route: initialRoute });
      } else if (d.t === "route") {
        var nextRoute = typeof d.route === "string" ? d.route : "";
        initialRoute = nextRoute;
        emitLocal("__shimu:route", { route: nextRoute });
      } else if (d.t === "disconnected") {
        connected = false;
        rejectAllPending("E_DISCONNECTED", "connection to Shimu host lost");
        emitLocal("__shimu:disconnected", {});
      } else if (d.t === "msg") {
        handleIncoming(d.body);
      } else if (d.t === "up_prog") {
        var up = upPending[String(d.id)];
        if (up && typeof up.onprogress === "function") {
          try { up.onprogress({ loaded: d.loaded || 0, total: d.total || 0, pct: d.pct || 0 }); } catch (_e) {}
        }
      } else if (d.t === "up_done") {
        var ud = upPending[String(d.id)];
        if (!ud) return;
        delete upPending[String(d.id)];
        if (d.error) ud.reject(makeErr(d.error.code || "E_UPLOAD", d.error.msg || "upload failed"));
        else ud.resolve(d.result);
      }
    });
    /* Announce readiness to outer broker shell */
    try { window.parent.postMessage({ __shimu: 1, t: "hello" }, "*"); } catch (_e) {}
  } else {
    var reconnectMs = 250;
    function connectWs() {
      var proto = location.protocol === "https:" ? "wss:" : "ws:";
      var url = proto + "//" + location.host + "/ws";
      var h0 = String(location.hash || "");
      initialRoute = h0.indexOf("#") === 0 ? h0.slice(1) : h0;
      try { ws = new WebSocket(url); } catch (_e) { scheduleReconnect(); return; }
      ws.onopen = function () {
        connected = true;
        hasConnectedOnce = true;
        reconnectMs = 250;
        if (readyResolve) { readyResolve(); readyResolve = null; }
        flushQueue();
        emitLocal("__shimu:connected", { mode: "standalone" });
      };
      ws.onmessage = function (ev) {
        var obj = null;
        try { obj = JSON.parse(ev.data); } catch (_e) { return; }
        handleIncoming(obj);
      };
      ws.onclose = function () {
        var wasConnected = connected;
        connected = false;
        ws = null;
        if (wasConnected) {
          rejectAllPending("E_DISCONNECTED", "WebSocket disconnected");
          emitLocal("__shimu:disconnected", {});
        }
        scheduleReconnect();
      };
      ws.onerror = function () {};
    }
    function scheduleReconnect() {
      setTimeout(function () {
        reconnectMs = Math.min(reconnectMs * 2, 3000);
        connectWs();
      }, reconnectMs);
    }
    window.addEventListener("hashchange", function () {
      var h = String(location.hash || "");
      var r = h.indexOf("#") === 0 ? h.slice(1) : h;
      initialRoute = r;
      emitLocal("__shimu:route", { route: r });
    });
    connectWs();
  }

  /* ---- Public API ---- */
  function call(method, params, opts) {
    opts = opts || {};
    if (typeof method !== "string" || !method) {
      return Promise.reject(makeErr("E_ARG", "shimu.call: method must be a non-empty string"));
    }
    if (params !== undefined && params !== null && typeof params !== "object") {
      return Promise.reject(makeErr("E_ARG", "shimu.call: params must be an object or array"));
    }
    if (opts.signal && opts.signal.aborted) {
      return Promise.reject(makeErr("E_ABORTED", "aborted"));
    }
    if (hasConnectedOnce && !connected) {
      return Promise.reject(makeErr("E_DISCONNECTED", "Disconnected from Shimu host - this tab's session ended."));
    }
    var id = nextId++;
    var req = { jsonrpc: "2.0", id: id, method: method, params: (params === undefined || params === null) ? {} : params };
    return new Promise(function (resolve, reject) {
      var rec = { resolve: resolve, reject: reject, timer: null, abortCleanup: null };
      var effTimeout = (typeof opts.timeoutMs === "number" && opts.timeoutMs > 0) ? opts.timeoutMs : 45000;
      rec.timer = setTimeout(function () {
        if (!pending[String(id)]) return;
        delete pending[String(id)];
        if (rec.abortCleanup) rec.abortCleanup();
        reject(makeErr("E_TIMEOUT", "Request timed out (" + method + ")"));
      }, effTimeout);
      if (opts.signal && typeof opts.signal.addEventListener === "function") {
        var onAbort = function () {
          if (!pending[String(id)]) return;
          delete pending[String(id)];
          if (rec.timer) clearTimeout(rec.timer);
          reject(makeErr("E_ABORTED", "shimu.call aborted: " + method));
        };
        opts.signal.addEventListener("abort", onAbort, { once: true });
        rec.abortCleanup = function () {
          try { opts.signal.removeEventListener("abort", onAbort); } catch (_e) {}
        };
      }
      pending[String(id)] = rec;
      if (connected) sendRaw(req);
      else outQueue.push(req);
    });
  }

  function on(event, fn) {
    if (typeof event !== "string" || typeof fn !== "function") return function () {};
    if (!listeners[event]) listeners[event] = [];
    listeners[event].push(fn);
    return function () {
      var list = listeners[event];
      if (!list) return;
      var idx = list.indexOf(fn);
      if (idx >= 0) list.splice(idx, 1);
    };
  }

  function upload(file, opts) {
    opts = opts || {};
    if (!file || typeof file.size !== "number") {
      return Promise.reject(makeErr("E_ARG", "shimu.upload: expected a File or Blob"));
    }
    if (isBrokered) {
      if (file.size > 1024 * 1024) {
        return Promise.reject(makeErr("E_TOO_LARGE", "file exceeds 1 MiB cap"));
      }
      var uid = nextId++;
      return new Promise(function (resolve, reject) {
        upPending[String(uid)] = { resolve: resolve, reject: reject, onprogress: opts.onprogress || null };
        /* Read bytes inside the sandboxed iframe (which holds the file-picker disk grant) and
         * transfer the ArrayBuffer to the outer shell so OOPIF/Site Isolation never rejects XHR. */
        var readBuf = (typeof file.arrayBuffer === "function")
          ? file.arrayBuffer()
          : new Promise(function (resB, rejB) {
              var fr = new FileReader();
              fr.onload = function () { resB(fr.result); };
              fr.onerror = function () { rejB(makeErr("E_UPLOAD", "failed to read file")); };
              fr.readAsArrayBuffer(file);
            });
        readBuf.then(function (buf) {
          if (!upPending[String(uid)]) return;
          if (!(buf instanceof ArrayBuffer)) {
            delete upPending[String(uid)];
            reject(makeErr("E_UPLOAD", "failed to read file bytes"));
            return;
          }
          if (buf.byteLength > 1024 * 1024) {
            delete upPending[String(uid)];
            reject(makeErr("E_TOO_LARGE", "file exceeds 1 MiB cap"));
            return;
          }
          try {
            window.parent.postMessage({
              __shimu: 1,
              t: "up",
              id: uid,
              name: String(file.name || "upload.bin"),
              type: String(file.type || "application/octet-stream"),
              bytes: buf
            }, "*", [buf]);
          } catch (err) {
            delete upPending[String(uid)];
            reject(makeErr("E_UPLOAD", err && err.message ? err.message : "postMessage upload failed"));
          }
        }, function (err) {
          if (!upPending[String(uid)]) return;
          delete upPending[String(uid)];
          reject(makeErr("E_UPLOAD", err && err.message ? err.message : "failed to read file"));
        });
      });
    }
    return new Promise(function (resolve, reject) {
      var xhr = new XMLHttpRequest();
      var fname = encodeURIComponent(String(file.name || "upload.bin"));
      xhr.open("POST", "/upload?name=" + fname, true);
      xhr.setRequestHeader("Content-Type", String(file.type || "application/octet-stream"));
      if (typeof opts.onprogress === "function" && xhr.upload) {
        xhr.upload.onprogress = function (ev) {
          var loaded = ev.loaded || 0;
          var total = ev.total || file.size || 0;
          var pct = total > 0 ? Math.min(100, Math.round((loaded / total) * 100)) : 0;
          try { opts.onprogress({ loaded: loaded, total: total, pct: pct }); } catch (_e) {}
        };
      }
      xhr.onload = function () {
        if (xhr.status !== 200) {
          reject(makeErr("E_UPLOAD", "upload HTTP " + xhr.status));
          return;
        }
        var meta = null;
        try { meta = JSON.parse(xhr.responseText); } catch (_e) {
          reject(makeErr("E_UPLOAD", "invalid upload response"));
          return;
        }
        call("__shimu:upload", meta).then(resolve, reject);
      };
      xhr.onerror = function () { reject(makeErr("E_UPLOAD", "upload network error")); };
      xhr.send(file);
    });
  }

  function open(url) {
    if (typeof url !== "string" || !/^https?:\/\//i.test(url)) {
      return Promise.reject(makeErr("E_ARG", "shimu.open: only http:// or https:// URLs allowed"));
    }
    if (isBrokered) {
      window.parent.postMessage({ __shimu: 1, t: "open", url: url }, "*");
      return Promise.resolve();
    }
    return call("__shimu:open", { url: url });
  }

  function setRoute(route, title, opts) {
    opts = opts || {};
    var r = typeof route === "string" ? route : "";
    var t = typeof title === "string" ? title : "";
    var rep = !!opts.replace;
    if (isBrokered) {
      try {
        window.parent.postMessage({ __shimu: 1, t: "nav", route: r, title: t, replace: rep }, "*");
      } catch (_e) {}
      return;
    }
    if (t) document.title = t;
    if (r) {
      var norm = r.indexOf("/") === 0 ? r : ("/" + r);
      if (("#" + norm) !== location.hash) {
        try {
          if (rep) history.replaceState(null, "", "#" + norm);
          else history.pushState(null, "", "#" + norm);
        } catch (_e2) {
          location.hash = norm;
        }
      }
    }
  }

  function getInitialRoute() {
    return initialRoute;
  }

  function setTheme(theme) {
    var eff = theme === "dark" ? "dark" : "light";
    if (isBrokered) {
      try { window.parent.postMessage({ __shimu: 1, t: "theme", theme: eff }, "*"); } catch (_e) {}
    } else {
      document.documentElement.setAttribute("data-theme", eff);
    }
  }

  function downloadText(filename, text) {
    var name = String(filename || "export.md");
    var body = String(text || "");
    if (isBrokered) {
      try {
        window.parent.postMessage({ __shimu: 1, t: "download", name: name, text: body }, "*");
        return true;
      } catch (_e) { return false; }
    }
    try {
      var blob = new Blob([body], { type: "text/plain;charset=utf-8" });
      var url = URL.createObjectURL(blob);
      var a = document.createElement("a");
      a.href = url;
      a.download = name;
      a.style.display = "none";
      document.body.appendChild(a);
      a.click();
      setTimeout(function () {
        if (a.parentNode) a.parentNode.removeChild(a);
        URL.revokeObjectURL(url);
      }, 1000);
      return true;
    } catch (_e2) { return false; }
  }

  window.shimu = Object.freeze({
    call: call,
    on: on,
    upload: upload,
    open: open,
    setRoute: setRoute,
    getInitialRoute: getInitialRoute,
    setTheme: setTheme,
    downloadText: downloadText,
    mode: isBrokered ? "brokered" : "standalone",
    ready: readyPromise
  });
})();
