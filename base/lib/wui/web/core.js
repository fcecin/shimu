// Core: DOM-free render-half logic. No reference to `document` or the DOM.
// Owns wire-format parsing (array-tuple nodes + attrs/child disambiguation), text
// escaping, form-value collection, and event-JSON construction.
//
// UMD export: attaches `WuiCore` as a browser global and as node's module.exports.

(function (root, factory) {
  "use strict";
  var api = factory();
  if (typeof module === "object" && module.exports) {
    module.exports = api;            // node
  }
  if (root) {
    root.WuiCore = api;             // browser global (window)
  }
})(typeof self !== "undefined" ? self : (typeof window !== "undefined" ? window : this), function () {
  "use strict";

  // console.warn a message at most once per session, keyed by `key`, so a re-rendering
  // panel does not spam the console.
  var _warnedKeys = {};
  function warnOnce(key, msg) {
    if (_warnedKeys[key]) return;
    _warnedKeys[key] = true;
    if (typeof console !== "undefined" && typeof console.warn === "function") console.warn(msg);
  }

  // Closed widget vocabulary. An unknown `type` becomes a visible error node rather
  // than being rendered. DOM-free so the renderer and validators share one membership set.
  var WIDGET_TYPES = [
    // layout / containers
    "card", "row", "stack", "grid", "split", "tabs", "tab", "section", "divider", "spacer", "modal",
    // display
    "text", "heading", "badge", "stat", "kv", "table", "chart", "progress",
    "breakdown", "log", "code", "alert", "tree", "image", "sandbox", "markdown", "link",
    // monitoring tier
    "gauge", "metric", "timeseries", "netgraph",
    // controls
    "button", "form", "field", "select", "checkbox", "submit", "file_drop"
  ];
  var WIDGET_SET = {};
  for (var wi = 0; wi < WIDGET_TYPES.length; wi++) WIDGET_SET[WIDGET_TYPES[wi]] = true;

  // Enum attr -> CSS-class-suffix whitelists. A value not in the whitelist is ignored
  // (never turned into a class), so tree data cannot inject an arbitrary class/selector.
  var ENUMS = {
    // "crit" is an alias of "err"; "accent" opts a series/gauge into the accent color.
    tone:  ["default", "muted", "strong", "code", "ok", "warn", "err", "info", "crit", "accent"],
    kind:  ["default", "primary", "publish", "danger", "ghost", "text", "number", "password", "textarea",
            "sparkline", "line", "bar"],
    align: ["start", "center", "end", "between"],
    dir:   ["row", "col"],
    trend: ["up", "down", "flat"],
    layout: ["radial", "ring", "fixed", "force"],
    variant: ["default", "paper", "bar", "title", "subtitle", "prose", "plain", "pill", "subtle", "shelf"]
  };

  // ---- primitives ---------------------------------------------------------

  function isPlainObject(x) {
    return x !== null && typeof x === "object" && !Array.isArray(x);
  }

  // A node is a non-empty array whose [0] is a string.
  function isNode(x) {
    return Array.isArray(x) && typeof x[0] === "string";
  }

  // A child slot value that is scalar text (rendered escaped): string/number/bool.
  function isText(x) {
    return typeof x === "string" || typeof x === "number" || typeof x === "boolean";
  }

  // Normalize a scalar to the string the DOM layer hands to textContent/createTextNode
  // (which escapes it). Booleans -> "true"/"false". null/undefined -> "".
  function textOf(x) {
    if (x === null || x === undefined) return "";
    if (x === true) return "true";
    if (x === false) return "false";
    return String(x);
  }

  // HTML-escape a string (&, <, >, ", '). The renderer uses textContent and does not
  // need this; a string host that builds markup can escape through here.
  function escapeText(x) {
    var s = textOf(x);
    return s.replace(/[&<>"']/g, function (ch) {
      switch (ch) {
        case "&": return "&amp;";
        case "<": return "&lt;";
        case ">": return "&gt;";
        case '"': return "&quot;";
        case "'": return "&#39;";
      }
      return ch;
    });
  }

  // Map an enum attr value to a safe CSS class suffix, or null if not whitelisted.
  function enumClass(kind, value) {
    var allowed = ENUMS[kind];
    if (!allowed) return null;
    return allowed.indexOf(value) >= 0 ? value : null;
  }

  // Parse a node. Returns { ok, type, attrs, children } or { ok:false, error }.
  //
  //   node    = [ type, attrs?, child*, ... ]
  //   type    = index 0, a string (required)
  //   attrs   = index 1 iff it is a plain object; else index 1 is the first child.
  //   child*  = everything after attrs (or after index 0). null/undefined skipped.
  //
  // A non-array, an empty array, or a non-string [0] is malformed -> ok:false.
  function parseNode(node) {
    if (!Array.isArray(node)) {
      return { ok: false, error: "malformed node: not an array" };
    }
    if (typeof node[0] !== "string") {
      return { ok: false, error: "malformed node: type (index 0) is not a string" };
    }
    var type = node[0];
    var attrs = {};
    var start = 1;
    // Load-bearing disambiguation: index 1 is attrs only when a plain object (an empty
    // `{}` counts). A string/array/number/bool/null at index 1 is the first child.
    if (node.length > 1 && isPlainObject(node[1])) {
      attrs = node[1];
      start = 2;
    }
    var children = [];
    for (var i = start; i < node.length; i++) {
      var c = node[i];
      if (c === null || c === undefined) continue;
      children.push(c);
    }
    return { ok: true, type: type, attrs: attrs, children: children };
  }

  function isKnownType(type) {
    return WIDGET_SET[type] === true;
  }

  // Build the submit `value` map from a flat list of field descriptors, each
  // { kind:"field"|"select"|"checkbox", name, value, checked }.
  //   field  -> string value (number kind still sent as string)
  //   select -> selected option value string
  //   checkbox -> boolean
  // Descriptors without a `name` are skipped. Later duplicates overwrite earlier.
  function collectFormValue(descriptors) {
    var out = {};
    for (var i = 0; i < descriptors.length; i++) {
      var d = descriptors[i];
      if (!d || d.name == null || d.name === "") continue;
      if (d.kind === "checkbox") {
        out[d.name] = !!d.checked;
      } else {
        out[d.name] = d.value == null ? "" : String(d.value);
      }
    }
    return out;
  }

  // Event-JSON construction. Every event is { on, value }; these builders are the one
  // source of truth for the per-interaction `value` shape.

  function eventButton(on) {
    return { on: on, value: null };
  }
  function eventSubmit(on, valueMap) {
    return { on: on, value: valueMap || {} };
  }
  // field/select change: the new scalar value (string form).
  function eventChange(on, value) {
    return { on: on, value: value == null ? "" : String(value) };
  }
  // checkbox toggle: boolean.
  function eventToggle(on, checked) {
    return { on: on, value: !!checked };
  }
  // table row action: { row: <int index> }. Math.trunc, not `| 0`, so huge indices
  // don't wrap at 32 bits.
  function eventRow(on, rowIndex) {
    return { on: on, value: { row: Math.trunc(rowIndex) } };
  }
  // tabs select: { tab: <id> }.
  function eventTab(on, tabId) {
    return { on: on, value: { tab: String(tabId) } };
  }
  // Strict URL allowlists for image and sandbox widgets (never javascript:, http:// remote, or ..).
  function isSafeAssetPath(s) {
    if (typeof s !== "string") return false;
    if (s.indexOf("/asset/") !== 0 || s.length <= 7) return false;
    if (s.indexOf("..") >= 0 || s.indexOf("\\") >= 0 || s.indexOf("\0") >= 0) return false;
    return true;
  }
  function isSafeImageSrc(s) {
    if (typeof s !== "string" || !s.length) return false;
    if (isSafeAssetPath(s)) return true;
    return /^data:image\/(png|jpeg|jpg|gif|webp|bmp|svg\+xml);base64,[A-Za-z0-9+/=\s]+$/.test(s);
  }
  function isSafeSandboxSrc(s) {
    return isSafeAssetPath(s);
  }
  function isSafeLinkHref(s) {
    if (typeof s !== "string" || !s.length) return false;
    if (isSafeAssetPath(s)) return true;
    return /^https?:\/\/[^\s"'<>]+$/i.test(s);
  }

  // ---- zero-innerHTML Markdown parser (DOM-free, node-testable) -----------
  // Parses a practical GFM subset into plain AST blocks/inlines so renderer.js
  // builds real DOM nodes via createElement/createTextNode with zero innerHTML.

  function splitTableRow(line) {
    var s = line.trim();
    if (s.charAt(0) === "|") s = s.slice(1);
    if (s.length && s.charAt(s.length - 1) === "|") s = s.slice(0, -1);
    return s.split("|").map(function (c) { return c.trim(); });
  }
  function isTableSep(line) {
    var s = line.trim();
    if (s.indexOf("|") < 0 && s.indexOf("-") < 0) return false;
    var cells = splitTableRow(s);
    if (!cells.length) return false;
    for (var i = 0; i < cells.length; i++) {
      if (!/^:?-{3,}:?$/.test(cells[i])) return false;
    }
    return true;
  }

  function parseMarkdownBlocks(raw) {
    var lines = textOf(raw).replace(/\r\n?/g, "\n").split("\n");
    var blocks = [];
    var i = 0, n = lines.length;
    while (i < n) {
      var ln = lines[i];
      if (/^\s*$/.test(ln)) { i++; continue; }

      // Fenced code block ```lang
      var fm = /^\s*```([^\s`]*)\s*$/.exec(ln);
      if (fm) {
        var lang = fm[1] || "";
        var clines = [];
        i++;
        while (i < n && !/^\s*```\s*$/.test(lines[i])) {
          clines.push(lines[i]);
          i++;
        }
        if (i < n) i++;
        blocks.push({ type: "code", lang: lang, text: clines.join("\n") });
        continue;
      }

      // Horizontal rule --- / ---- / *** / ___
      if (/^\s*([-*_])(?:\s*\1){2,}\s*$/.test(ln)) {
        blocks.push({ type: "hr" });
        i++;
        continue;
      }

      // ATX heading # .. ####
      var hm = /^(#{1,4})\s+(.*)$/.exec(ln.trim());
      if (hm) {
        blocks.push({ type: "heading", level: hm[1].length, text: hm[2].replace(/\s+#+\s*$/, "") });
        i++;
        continue;
      }

      // Blockquote > ...
      if (/^\s*>\s?/.test(ln)) {
        var qlines = [];
        while (i < n && /^\s*>\s?/.test(lines[i])) {
          qlines.push(lines[i].replace(/^\s*>\s?/, ""));
          i++;
        }
        blocks.push({ type: "quote", lines: qlines });
        continue;
      }

      // GFM pipe table: header row + separator row
      if (i + 1 < n && ln.indexOf("|") >= 0 && isTableSep(lines[i + 1])) {
        var headers = splitTableRow(ln);
        var rows = [];
        i += 2;
        while (i < n && !/^\s*$/.test(lines[i]) && lines[i].indexOf("|") >= 0) {
          rows.push(splitTableRow(lines[i]));
          i++;
        }
        blocks.push({ type: "table", headers: headers, rows: rows });
        continue;
      }

      // Unordered list - / * / +
      if (/^\s*[-*+]\s+/.test(ln)) {
        var uitems = [];
        while (i < n && /^\s*[-*+]\s+/.test(lines[i])) {
          uitems.push(lines[i].replace(/^\s*[-*+]\s+/, ""));
          i++;
        }
        blocks.push({ type: "ul", items: uitems });
        continue;
      }

      // Ordered list 1. ...
      if (/^\s*\d+\.\s+/.test(ln)) {
        var oitems = [];
        while (i < n && /^\s*\d+\.\s+/.test(lines[i])) {
          oitems.push(lines[i].replace(/^\s*\d+\.\s+/, ""));
          i++;
        }
        blocks.push({ type: "ol", items: oitems });
        continue;
      }

      // Paragraph: collect contiguous plain lines
      var plines = [ln.trim()];
      i++;
      while (i < n && !/^\s*$/.test(lines[i]) &&
             !/^\s*```/.test(lines[i]) &&
             !/^#{1,4}\s+/.test(lines[i].trim()) &&
             !/^\s*>\s?/.test(lines[i]) &&
             !/^\s*[-*+]\s+/.test(lines[i]) &&
             !/^\s*\d+\.\s+/.test(lines[i]) &&
             !/^\s*([-*_])(?:\s*\1){2,}\s*$/.test(lines[i])) {
        if (i + 1 < n && lines[i].indexOf("|") >= 0 && isTableSep(lines[i + 1])) break;
        plines.push(lines[i].trim());
        i++;
      }
      blocks.push({ type: "p", text: plines.join(" ") });
    }
    return blocks;
  }

  function parseMarkdownInlines(text) {
    var s = textOf(text);
    var out = [];
    var buf = "";
    var i = 0, n = s.length;
    function flush() { if (buf.length) { out.push({ type: "text", text: buf }); buf = ""; } }
    while (i < n) {
      var ch = s.charAt(i);
      // Inline code `...`
      if (ch === "`") {
        var endC = s.indexOf("`", i + 1);
        if (endC > i + 1) {
          flush();
          out.push({ type: "code", text: s.slice(i + 1, endC) });
          i = endC + 1;
          continue;
        }
      }
      // Link [label](url)
      if (ch === "[") {
        var closeB = s.indexOf("]", i + 1);
        if (closeB > i + 1 && s.charAt(closeB + 1) === "(") {
          var closeP = s.indexOf(")", closeB + 2);
          if (closeP > closeB + 2) {
            var label = s.slice(i + 1, closeB);
            var href = s.slice(closeB + 2, closeP).trim();
            flush();
            if (isSafeLinkHref(href)) {
              out.push({ type: "link", label: label, href: href });
            } else {
              out.push({ type: "text", text: label });
            }
            i = closeP + 1;
            continue;
          }
        }
      }
      // Bold **...**
      if (ch === "*" && s.charAt(i + 1) === "*") {
        var endB = s.indexOf("**", i + 2);
        if (endB > i + 2) {
          flush();
          out.push({ type: "strong", text: s.slice(i + 2, endB) });
          i = endB + 2;
          continue;
        }
      }
      // Strike ~~...~~
      if (ch === "~" && s.charAt(i + 1) === "~") {
        var endS = s.indexOf("~~", i + 2);
        if (endS > i + 2) {
          flush();
          out.push({ type: "strike", text: s.slice(i + 2, endS) });
          i = endS + 2;
          continue;
        }
      }
      // Italic *...*
      if (ch === "*" && s.charAt(i + 1) !== "*") {
        var endI = s.indexOf("*", i + 1);
        if (endI > i + 1) {
          flush();
          out.push({ type: "em", text: s.slice(i + 1, endI) });
          i = endI + 1;
          continue;
        }
      }
      buf += ch;
      i++;
    }
    flush();
    return out;
  }

  // netgraph node click: { node: <id> }.
  function eventNode(on, nodeId) {
    return { on: on, value: { node: String(nodeId) } };
  }
  // tree row click: { id: <nodeId> }.
  function eventTree(on, nodeId) {
    return { on: on, value: { id: String(nodeId) } };
  }
  // modal close: null.
  function eventClose(on) {
    return { on: on, value: null };
  }
  // keyboard shortcut: { combo, key, ctrl, alt, shift }.
  function eventKey(on, info) {
    return { on: on, value: info || {} };
  }
  // file_drop upload: { files: [{name, size, type, path}] }.
  function eventFiles(on, files) {
    return { on: on, value: { files: Array.isArray(files) ? files : [] } };
  }

  // ---- monitoring-tier pure math (DOM-free, node-testable) ----------------
  // The live widgets keep their math here so it is unit-testable with no canvas/SVG.
  // The DOM controllers in renderer.js call into these.

  function clamp(x, lo, hi) { return x < lo ? lo : (x > hi ? hi : x); }

  // Fixed-capacity ring buffer of numbers. push() overwrites the oldest once full;
  // toArray() returns oldest->newest. A stream of pushes costs O(1) and memory is
  // bounded to `window`+guard samples.
  function RingBuffer(capacity) {
    this.cap = Math.max(1, capacity | 0);
    this.buf = new Array(this.cap);
    this.start = 0;   // index of the oldest element
    this.len = 0;     // number of valid elements
  }
  RingBuffer.prototype.push = function (v) {
    var i = (this.start + this.len) % this.cap;
    if (this.len < this.cap) {
      this.buf[i] = v;
      this.len++;
    } else {
      this.buf[this.start] = v;
      this.start = (this.start + 1) % this.cap;
    }
    return this;
  };
  RingBuffer.prototype.toArray = function () {
    var out = new Array(this.len);
    for (var i = 0; i < this.len; i++) out[i] = this.buf[(this.start + i) % this.cap];
    return out;
  };
  RingBuffer.prototype.clear = function () { this.start = 0; this.len = 0; return this; };
  // Reset the buffer to hold exactly the tail of `arr` (last `cap` values).
  RingBuffer.prototype.setFrom = function (arr) {
    this.clear();
    if (!arr || !arr.length) return this;
    var from = Math.max(0, arr.length - this.cap);
    for (var i = from; i < arr.length; i++) this.push(arr[i]);
    return this;
  };

  // Largest-Triangle-Three-Buckets downsampling: reduce parallel arrays `xs`/`ys` to
  // `threshold` points while preserving visual peaks. Returns the kept points as
  // [[x,y], ...]. If threshold >= n or <= 2, returns all points unchanged. Deterministic.
  function lttb(xs, ys, threshold) {
    var n = xs.length;
    if (threshold >= n || threshold <= 2 || n === 0) {
      var all = new Array(n);
      for (var k = 0; k < n; k++) all[k] = [xs[k], ys[k]];
      return all;
    }
    var sampled = [];
    var bucketSize = (n - 2) / (threshold - 2);
    var a = 0; // the first point is always kept
    sampled.push([xs[0], ys[0]]);
    for (var i = 0; i < threshold - 2; i++) {
      // average point of the next bucket
      var avgX = 0, avgY = 0, avgN = 0;
      var rangeStart = Math.floor((i + 1) * bucketSize) + 1;
      var rangeEnd = Math.floor((i + 2) * bucketSize) + 1;
      if (rangeEnd > n) rangeEnd = n;
      for (var j = rangeStart; j < rangeEnd; j++) { avgX += xs[j]; avgY += ys[j]; avgN++; }
      if (avgN === 0) { avgX = xs[n - 1]; avgY = ys[n - 1]; }
      else { avgX /= avgN; avgY /= avgN; }
      // from this bucket, pick the point forming the largest triangle with a & avg
      var curStart = Math.floor(i * bucketSize) + 1;
      var curEnd = Math.floor((i + 1) * bucketSize) + 1;
      if (curEnd > n) curEnd = n;
      var ax = xs[a], ay = ys[a];
      var maxArea = -1, chosen = curStart;
      for (var m = curStart; m < curEnd; m++) {
        var area = Math.abs((ax - avgX) * (ys[m] - ay) - (ax - xs[m]) * (avgY - ay)) * 0.5;
        if (area > maxArea) { maxArea = area; chosen = m; }
      }
      sampled.push([xs[chosen], ys[chosen]]);
      a = chosen;
    }
    sampled.push([xs[n - 1], ys[n - 1]]);
    return sampled;
  }

  // "Nice" axis scale: given a raw [min,max] and a target tick count, return
  // { min, max, step, ticks:[...] } snapped to 1/2/5×10ⁿ steps, range rounded outward
  // to whole steps.
  function niceNum(range, round) {
    if (range <= 0 || !isFinite(range)) return 1;
    var exp = Math.floor(Math.log(range) / Math.LN10);
    var frac = range / Math.pow(10, exp);
    var nf;
    if (round) {
      if (frac < 1.5) nf = 1; else if (frac < 3) nf = 2;
      else if (frac < 7) nf = 5; else nf = 10;
    } else {
      if (frac <= 1) nf = 1; else if (frac <= 2) nf = 2;
      else if (frac <= 5) nf = 5; else nf = 10;
    }
    return nf * Math.pow(10, exp);
  }
  function niceScale(min, max, tickCount) {
    tickCount = (tickCount && tickCount > 1) ? tickCount : 5;
    if (!(max > min)) {
      // degenerate range (flat data): open a symmetric window around the value.
      var pad = Math.abs(max) > 1e-9 ? Math.abs(max) * 0.5 : 1;
      min = max - pad; max = max + pad;
    }
    var range = niceNum(max - min, false);
    var step = niceNum(range / (tickCount - 1), true);
    var niceMin = Math.floor(min / step) * step;
    var niceMax = Math.ceil(max / step) * step;
    var ticks = [];
    var maxTicks = 1000;   // guard against fp drift producing a runaway loop
    for (var v = niceMin, i = 0; v <= niceMax + step * 0.5 && i < maxTicks; v += step, i++) {
      // snap tiny fp residue to clean zeros
      ticks.push(Math.abs(v) < step * 1e-9 ? 0 : v);
    }
    return { min: niceMin, max: niceMax, step: step, ticks: ticks };
  }

  // ---- netgraph layout math (pure) ----------------------------------------
  // Build adjacency from an edge list. Each edge is [a,b] or [a,b,weight]; nodes is a
  // list of {id,...}. Returns { ids, index:{id->i}, adj:[[i,...],...] } (undirected).
  function buildAdjacency(nodes, edges) {
    var ids = [], index = Object.create(null);
    for (var i = 0; i < nodes.length; i++) {
      var id = nodes[i] && nodes[i].id != null ? String(nodes[i].id) : String(i);
      // Duplicate node ids are ambiguous; the first declaration owns the id (edges and
      // clicks resolve to it), later duplicates are ignored. Warn once.
      if (Object.prototype.hasOwnProperty.call(index, id)) {
        warnOnce("dup-node-" + id,
          "Wui netgraph: duplicate node id \"" + id + "\"; keeping the first, ignoring " +
          "later duplicates (edges/clicks resolve to the first). Use unique node ids.");
      } else {
        index[id] = i;
      }
      ids.push(id);
    }
    var adj = [];
    for (var k = 0; k < ids.length; k++) adj.push([]);
    for (var e = 0; e < edges.length; e++) {
      var edge = edges[e] || [];
      var ai = index[String(edge[0])], bi = index[String(edge[1])];
      if (ai == null || bi == null || ai === bi) continue;
      if (adj[ai].indexOf(bi) < 0) adj[ai].push(bi);
      if (adj[bi].indexOf(ai) < 0) adj[bi].push(ai);
    }
    return { ids: ids, index: index, adj: adj };
  }

  // Radial-by-BFS-depth layout. Ring r holds all nodes at BFS depth r, spread evenly
  // around a circle of radius r*step. Returns [{x,y}, ...] parallel to nodes, centered
  // on (cx,cy). Deterministic.
  function radialLayout(nodes, edges, opts) {
    opts = opts || {};
    var cx = opts.cx || 0, cy = opts.cy || 0, ringStep = opts.ringStep || 90;
    var n = nodes.length;
    var pos = new Array(n);
    if (n === 0) return pos;
    var g = buildAdjacency(nodes, edges);
    var depth = new Array(n); for (var i = 0; i < n; i++) depth[i] = -1;
    // BFS from node 0; handle forests by seeding any unvisited node.
    var byDepth = [];
    var order = 0;
    for (var seed = 0; seed < n; seed++) {
      if (depth[seed] >= 0) continue;
      depth[seed] = 0;
      var queue = [seed];
      while (queue.length) {
        var cur = queue.shift();
        (byDepth[depth[cur]] || (byDepth[depth[cur]] = [])).push(cur);
        var nb = g.adj[cur];
        for (var j = 0; j < nb.length; j++) {
          if (depth[nb[j]] < 0) { depth[nb[j]] = depth[cur] + 1; queue.push(nb[j]); }
        }
      }
      order++;
    }
    for (var d = 0; d < byDepth.length; d++) {
      var ring = byDepth[d] || [];
      var count = ring.length;
      if (d === 0) {
        // center node(s): if multiple roots (forest), fan them slightly off-center.
        for (var c0 = 0; c0 < count; c0++) {
          if (count === 1) { pos[ring[0]] = { x: cx, y: cy }; }
          else {
            var a0 = (c0 / count) * Math.PI * 2;
            pos[ring[c0]] = { x: cx + Math.cos(a0) * ringStep * 0.4,
                              y: cy + Math.sin(a0) * ringStep * 0.4 };
          }
        }
        continue;
      }
      var radius = d * ringStep;
      for (var c = 0; c < count; c++) {
        var ang = (c / count) * Math.PI * 2 - Math.PI / 2;
        pos[ring[c]] = { x: cx + Math.cos(ang) * radius, y: cy + Math.sin(ang) * radius };
      }
    }
    // any node the BFS somehow missed (shouldn't happen) -> origin
    for (var z = 0; z < n; z++) if (!pos[z]) pos[z] = { x: cx, y: cy };
    return pos;
  }

  // Ring layout: all nodes evenly on ONE circle (order = input order).
  function ringLayout(nodes, opts) {
    opts = opts || {};
    var cx = opts.cx || 0, cy = opts.cy || 0;
    var n = nodes.length, pos = new Array(n);
    var radius = opts.radius || (n > 1 ? (opts.ringStep || 90) * Math.max(1, n / 6) : 0);
    for (var i = 0; i < n; i++) {
      if (n === 1) { pos[i] = { x: cx, y: cy }; continue; }
      var ang = (i / n) * Math.PI * 2 - Math.PI / 2;
      pos[i] = { x: cx + Math.cos(ang) * radius, y: cy + Math.sin(ang) * radius };
    }
    return pos;
  }

  // One iteration of a Fruchterman-Reingold force layout. `pos` is [{x,y},...], mutated
  // in place and returned. Repulsion between every pair, attraction along edges, then a
  // displacement capped by `temp` (cooling schedule owned by the caller). `k` (ideal edge
  // length) defaults from area/N. Deterministic.
  function forceStep(pos, edges, index, opts) {
    opts = opts || {};
    var n = pos.length;
    if (n === 0) return pos;
    var area = opts.area || (600 * 400);
    var k = opts.k || Math.sqrt(area / n);
    var temp = opts.temp != null ? opts.temp : k;
    var k2 = k * k;
    var disp = new Array(n);
    for (var i = 0; i < n; i++) disp[i] = { x: 0, y: 0 };
    // repulsive forces (all pairs)
    for (var a = 0; a < n; a++) {
      for (var b = a + 1; b < n; b++) {
        var dx = pos[a].x - pos[b].x, dy = pos[a].y - pos[b].y;
        var dist = Math.sqrt(dx * dx + dy * dy);
        // coincident nodes: nudge apart along a deterministic per-pair direction so the
        // repulsion has a nonzero unit vector.
        if (dist < 1e-6) {
          var ang = ((a * 131 + b * 977) % 360) * Math.PI / 180;
          dx = Math.cos(ang) * 0.01; dy = Math.sin(ang) * 0.01; dist = 0.01;
        }
        var rep = k2 / dist;
        var ux = dx / dist, uy = dy / dist;
        disp[a].x += ux * rep; disp[a].y += uy * rep;
        disp[b].x -= ux * rep; disp[b].y -= uy * rep;
      }
    }
    // attractive forces (edges)
    for (var e = 0; e < edges.length; e++) {
      var edge = edges[e] || [];
      var ia = index[String(edge[0])], ib = index[String(edge[1])];
      if (ia == null || ib == null || ia === ib) continue;
      var ex = pos[ia].x - pos[ib].x, ey = pos[ia].y - pos[ib].y;
      var elen = Math.sqrt(ex * ex + ey * ey) || 0.01;
      var att = (elen * elen) / k;
      var vx = ex / elen, vy = ey / elen;
      disp[ia].x -= vx * att; disp[ia].y -= vy * att;
      disp[ib].x += vx * att; disp[ib].y += vy * att;
    }
    // integrate, capped by temperature
    for (var p = 0; p < n; p++) {
      var d = disp[p];
      var dlen = Math.sqrt(d.x * d.x + d.y * d.y) || 0.01;
      var cap = Math.min(dlen, temp);
      pos[p].x += (d.x / dlen) * cap;
      pos[p].y += (d.y / dlen) * cap;
    }
    return pos;
  }

  // Cursor-anchored zoom. Given the current transform {tx,ty,s}, a zoom factor, and the
  // pointer position (mx,my) in viewport space, return the new transform that keeps the
  // world point under the cursor fixed: tx' = mx - (mx-tx)*(s'/s).
  function zoomAt(tf, factor, mx, my, minS, maxS) {
    var s0 = tf.s;
    var s1 = clamp(s0 * factor, minS || 0.1, maxS || 10);
    var ratio = s1 / s0;
    return { s: s1, tx: mx - (mx - tf.tx) * ratio, ty: my - (my - tf.ty) * ratio };
  }

  return {
    // vocabulary
    WIDGET_TYPES: WIDGET_TYPES,
    isKnownType: isKnownType,
    ENUMS: ENUMS,
    isSafeAssetPath: isSafeAssetPath,
    isSafeImageSrc: isSafeImageSrc,
    isSafeSandboxSrc: isSafeSandboxSrc,
    isSafeLinkHref: isSafeLinkHref,
    parseMarkdownBlocks: parseMarkdownBlocks,
    parseMarkdownInlines: parseMarkdownInlines,
    // predicates / helpers
    isPlainObject: isPlainObject,
    isNode: isNode,
    isText: isText,
    textOf: textOf,
    escapeText: escapeText,
    enumClass: enumClass,
    // parsing
    parseNode: parseNode,
    // form + events
    collectFormValue: collectFormValue,
    eventButton: eventButton,
    eventSubmit: eventSubmit,
    eventChange: eventChange,
    eventToggle: eventToggle,
    eventRow: eventRow,
    eventTab: eventTab,
    eventNode: eventNode,
    eventTree: eventTree,
    eventClose: eventClose,
    eventKey: eventKey,
    eventFiles: eventFiles,
    // monitoring-tier pure math (node-testable)
    clamp: clamp,
    RingBuffer: RingBuffer,
    lttb: lttb,
    niceScale: niceScale,
    buildAdjacency: buildAdjacency,
    radialLayout: radialLayout,
    ringLayout: ringLayout,
    forceStep: forceStep,
    zoomAt: zoomAt
  };
});
