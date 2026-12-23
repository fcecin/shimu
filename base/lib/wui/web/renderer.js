// Wui renderer: tree-JSON -> DOM, and DOM event -> event-JSON. Array-tuple nodes,
// attrs-if-object, text always escaped, closed widget vocabulary, unknown type ->
// visible error. Vanilla browser JS, no build step, no npm deps; embedded into the C++
// host as a string. The DOM-free logic lives in core.js (its UMD `WuiCore` global).
//
// Public API:
//   Wui.renderTree(node) -> HTMLElement           (node = ["type", {attrs?}, child*])
//   Wui.mountPanel(rootEl, tree, onEvent)          render tree; onEvent({on,value})
//
// Security:
//   * Tree text reaches the DOM only via textContent / createTextNode, never innerHTML,
//     so a hostile extension cannot inject <script>.
//   * Enum attrs (tone/kind/align) map to a whitelisted CSS class suffix; a value not on
//     the whitelist is ignored. Tree data never becomes raw class/style/HTML.
//   * A malformed node or unknown widget type renders a visible `wui-error` element,
//     never raw markup.

(function (global) {
  "use strict";

  // core.js loads first (both are plain <script> includes, core before renderer).
  var S = global.WuiCore;
  if (!S) {
    throw new Error("Wui: core.js must be loaded before renderer.js");
  }

  var SVG_NS = "http://www.w3.org/2000/svg";

  // Monotonic counter for unique-per-instance ARIA ids. Deterministic and collision-free
  // within a document session.
  var uidCounter = 0;
  function nextUid() { return ++uidCounter; }

  // ---- safe DOM helpers ---------------------------------------------------
  function el(tag, cls) {
    var e = document.createElement(tag);
    if (cls) e.className = cls;
    return e;
  }
  function svg(tag) {
    return document.createElementNS(SVG_NS, tag);
  }
  // Set escaped text content (the only way tree strings enter the DOM).
  function setText(node, x) {
    node.textContent = S.textOf(x);
    return node;
  }
  function txt(x) {
    return document.createTextNode(S.textOf(x)); // escaped by construction
  }
  // Append a tone/kind/align enum as an extra class, safely.
  function addEnumClass(node, prefix, kind, value) {
    if (value == null) return;
    var suffix = S.enumClass(kind, value);
    if (suffix) node.classList.add(prefix + "-" + suffix);
  }

  // Append a list of parsed children (nodes or scalar text) to `parent`.
  function appendChildren(parent, children) {
    for (var i = 0; i < children.length; i++) {
      var c = children[i];
      if (Array.isArray(c)) {
        parent.appendChild(renderTree(c)); // a child node
      } else {
        parent.appendChild(txt(c));        // scalar text, escaped
      }
    }
  }

  // A visible, non-markup error node (the security fallback).
  function errorNode(msg) {
    var e = el("div", "wui-error");
    e.appendChild(txt("⚠ " + msg));
    return e;
  }

  // ---- widget renderers ---------------------------------------------------
  // Each takes (attrs, children) already parsed by parseNode and returns an HTMLElement.
  // Interactive widgets tag the DOM with data-wui-* metadata that the delegated
  // listeners (mountPanel) read to build event-JSON. Data-bearing widgets read arrays out
  // of attrs: kv.rows, table.rows/cols, chart.data, select.options, log.lines.
  var WIDGETS = {

    // ---------- layout / containers ----------
    card: function (a, ch) {
      var c = el("div", "wui-card");
      addEnumClass(c, "wui-card", "tone", a.tone);
      addEnumClass(c, "wui-card-v", "variant", a.variant);
      if (a.title != null || a.subtitle != null) {
        var head = el("div", "wui-card-head");
        if (a.title != null) head.appendChild(setText(el("div", "wui-card-title"), a.title));
        if (a.subtitle != null) head.appendChild(setText(el("div", "wui-card-subtitle"), a.subtitle));
        c.appendChild(head);
      }
      var body = el("div", "wui-card-body");
      appendChildren(body, ch);
      c.appendChild(body);
      return c;
    },

    row: function (a, ch) {
      var e = el("div", "wui-row");
      addEnumClass(e, "wui-align", "align", a.align);
      addEnumClass(e, "wui-row-v", "variant", a.variant);
      if (a.wrap) e.classList.add("wui-wrap");
      if (typeof a.gap === "number") e.style.gap = a.gap + "px";
      appendChildren(e, ch);
      return e;
    },

    stack: function (a, ch) {
      var e = el("div", "wui-stack");
      addEnumClass(e, "wui-stack-v", "variant", a.variant);
      if (typeof a.gap === "number") e.style.gap = a.gap + "px";
      appendChildren(e, ch);
      return e;
    },

    grid: function (a, ch) {
      var e = el("div", "wui-grid");
      var cols = (typeof a.cols === "number" && a.cols > 0) ? a.cols : 1;
      e.style.gridTemplateColumns = "repeat(" + cols + ", minmax(0, 1fr))";
      if (typeof a.gap === "number") e.style.gap = a.gap + "px";
      appendChildren(e, ch);
      return e;
    },

    // split: resizable 2-pane master/detail splitter {dir?:"row"|"col", ratio?:0.1..0.9|10..90, height?:n}.
    // Accepts either a fraction (0.3) or integer percentage (30) for ergonomic integer-only callers.
    split: function (a, ch) {
      var dir = S.enumClass("dir", a.dir) || "row";
      var rawR = (typeof a.ratio === "number" && isFinite(a.ratio)) ? a.ratio : 0.3;
      if (rawR > 1) rawR = rawR / 100;
      var ratio = S.clamp(rawR, 0.1, 0.9);
      var wrap = el("div", "wui-split wui-split-" + dir);
      wrap.setAttribute("data-wui-split", dir);
      wrap.setAttribute("data-wui-split-ratio", String(ratio));
      if (typeof a.height === "number" && a.height > 0) wrap.style.height = a.height + "px";
      var pA = el("div", "wui-split-pane wui-split-a");
      pA.style.flexBasis = (ratio * 100).toFixed(2) + "%";
      if (ch.length > 0) appendChildren(pA, [ch[0]]);
      var handle = el("div", "wui-split-handle");
      handle.setAttribute("role", "separator");
      handle.setAttribute("tabindex", "0");
      handle.setAttribute("aria-orientation", dir === "row" ? "vertical" : "horizontal");
      handle.setAttribute("data-wui-split-handle", "1");
      var pB = el("div", "wui-split-pane wui-split-b");
      if (ch.length > 1) appendChildren(pB, ch.slice(1));
      wrap.appendChild(pA);
      wrap.appendChild(handle);
      wrap.appendChild(pB);
      return wrap;
    },

    // modal: overlay dialog {open:b, title?:s, on_close?:s, width?:n}.
    modal: function (a, ch) {
      if (!a.open) {
        var closed = el("div", "wui-modal-closed");
        closed.setAttribute("hidden", "");
        return closed;
      }
      var back = el("div", "wui-modal-backdrop");
      back.setAttribute("role", "dialog");
      back.setAttribute("aria-modal", "true");
      if (a.on_close != null) back.setAttribute("data-wui-modal-close", String(a.on_close));
      var box = el("div", "wui-modal-box");
      if (typeof a.width === "number" && a.width >= 200) box.style.maxWidth = a.width + "px";
      if (a.title != null || a.on_close != null) {
        var head = el("div", "wui-modal-head");
        head.appendChild(setText(el("div", "wui-modal-title"), a.title != null ? a.title : ""));
        if (a.on_close != null) {
          var xbtn = el("button", "wui-modal-x");
          xbtn.type = "button";
          xbtn.setAttribute("aria-label", "Close dialog");
          xbtn.setAttribute("data-wui-modal-x", String(a.on_close));
          xbtn.appendChild(txt("×"));
          head.appendChild(xbtn);
        }
        box.appendChild(head);
      }
      var body = el("div", "wui-modal-body");
      appendChildren(body, ch);
      box.appendChild(body);
      back.appendChild(box);
      return back;
    },

    // tree: collapsible hierarchy {nodes:[{id,label,icon?,badge?,expanded?,children?}], selected?, on?, height?}.
    // Expand/collapse overrides live on the persistent .wui-tree element (__wuiTreeState).
    tree: function (a) {
      var wrap = el("div", "wui-tree");
      wrap.setAttribute("role", "tree");
      if (a.on != null) wrap.setAttribute("data-wui-tree-on", String(a.on));
      if (typeof a.height === "number" && a.height > 0) wrap.style.maxHeight = a.height + "px";
      var sel = a.selected != null ? String(a.selected) : null;
      var nodes = Array.isArray(a.nodes) ? a.nodes : [];
      function buildItems(list, depth) {
        var ul = el("div", "wui-tree-group");
        for (var i = 0; i < list.length; i++) {
          var nd = list[i] || {};
          var id = nd.id != null ? String(nd.id) : (depth + ":" + i);
          var kids = Array.isArray(nd.children) ? nd.children : null;
          var isBranch = !!nd.branch || (kids !== null && kids.length > 0);
          var item = el("div", "wui-tree-item");
          item.setAttribute("role", "treeitem");
          item.setAttribute("data-wui-tree-id", id);
          if (isBranch) {
            item.setAttribute("data-wui-tree-branch", "1");
            item.setAttribute("data-wui-tree-default-exp", nd.expanded ? "1" : "0");
          }
          var row = el("div", "wui-tree-row");
          if (sel !== null && id === sel) row.classList.add("is-selected");
          row.style.paddingLeft = (8 + depth * 14) + "px";
          row.setAttribute("data-wui-tree-row", id);
          row.setAttribute("tabindex", "0");
          if (isBranch) {
            var tog = el("button", "wui-tree-toggle");
            tog.type = "button";
            tog.setAttribute("data-wui-tree-toggle", id);
            tog.setAttribute("aria-label", "Toggle");
            tog.appendChild(txt(nd.expanded ? "▾" : "▸"));
            row.appendChild(tog);
          } else {
            var pad = el("span", "wui-tree-leaf-pad");
            pad.appendChild(txt("·"));
            row.appendChild(pad);
          }
          if (nd.icon != null) row.appendChild(setText(el("span", "wui-tree-icon"), nd.icon));
          row.appendChild(setText(el("span", "wui-tree-label"), nd.label != null ? nd.label : id));
          if (nd.badge != null) row.appendChild(setText(el("span", "wui-tree-badge"), nd.badge));
          item.appendChild(row);
          if (kids && kids.length > 0) {
            var sub = buildItems(kids, depth + 1);
            sub.setAttribute("data-wui-tree-children", id);
            if (!nd.expanded) sub.style.display = "none";
            item.appendChild(sub);
          }
          ul.appendChild(item);
        }
        return ul;
      }
      wrap.appendChild(buildItems(nodes, 0));
      return wrap;
    },

    // image: whitelisted local asset or base64 data URI {src, alt?, width?, height?, caption?}.
    image: function (a) {
      if (!S.isSafeImageSrc(a.src)) return errorNode("image: src must be /asset/... or data:image/...;base64,...");
      var fig = el("figure", "wui-image");
      var img = el("img", "wui-image-el");
      img.setAttribute("src", a.src);
      img.setAttribute("alt", a.alt != null ? S.textOf(a.alt) : "");
      if (typeof a.width === "number" && a.width > 0) img.setAttribute("width", String(Math.round(a.width)));
      if (typeof a.height === "number" && a.height > 0) img.setAttribute("height", String(Math.round(a.height)));
      fig.appendChild(img);
      if (a.caption != null) fig.appendChild(setText(el("figcaption", "wui-image-caption"), a.caption));
      return fig;
    },

    // sandbox: strictly origin-isolated iframe for opt-in wasm32 / Canvas islands {src, id?, on?, height?, title?}.
    sandbox: function (a) {
      if (!S.isSafeSandboxSrc(a.src)) return errorNode("sandbox: src must be /asset/...");
      var wrap = el("div", "wui-sandbox-wrap");
      var ifr = el("iframe", "wui-sandbox");
      ifr.setAttribute("sandbox", "allow-scripts");
      ifr.setAttribute("referrerpolicy", "no-referrer");
      ifr.setAttribute("src", a.src);
      if (a.id != null) ifr.setAttribute("data-wui-sandbox-id", String(a.id));
      if (a.on != null) ifr.setAttribute("data-wui-sandbox-on", String(a.on));
      ifr.setAttribute("title", a.title != null ? S.textOf(a.title) : "Sandboxed island");
      if (a.height === "fill") {
        wrap.classList.add("wui-sandbox-fill");
        ifr.style.height = "calc(100vh - 54px)";
      } else {
        var h = (typeof a.height === "number" && a.height >= 40) ? a.height : 320;
        ifr.style.height = h + "px";
      }
      wrap.appendChild(ifr);
      return wrap;
    },

    // markdown: safe zero-innerHTML GFM prose renderer {text?, copy?}, child text.
    markdown: function (a, ch) {
      var raw = (a.text != null) ? S.textOf(a.text) : ch.map(S.textOf).join("\n");
      var wrap = el("div", "wui-md");
      addEnumClass(wrap, "wui-md-v", "variant", a.variant);
      var blocks = S.parseMarkdownBlocks(raw);
      function appendInlines(parent, s) {
        var toks = S.parseMarkdownInlines(s);
        for (var t = 0; t < toks.length; t++) {
          var tok = toks[t];
          if (tok.type === "code") {
            parent.appendChild(setText(el("code", "wui-md-icode"), tok.text));
          } else if (tok.type === "strong") {
            parent.appendChild(setText(el("strong"), tok.text));
          } else if (tok.type === "em") {
            parent.appendChild(setText(el("em"), tok.text));
          } else if (tok.type === "strike") {
            parent.appendChild(setText(el("del"), tok.text));
          } else if (tok.type === "link") {
            var lnk = el("a", "wui-md-link");
            lnk.setAttribute("href", tok.href);
            if (/^https?:\/\//i.test(tok.href)) {
              lnk.setAttribute("target", "_blank");
              lnk.setAttribute("rel", "noopener noreferrer");
            }
            setText(lnk, tok.label);
            parent.appendChild(lnk);
          } else {
            parent.appendChild(txt(tok.text));
          }
        }
      }
      for (var i = 0; i < blocks.length; i++) {
        var b = blocks[i];
        if (b.type === "heading") {
          var hEl = el("h" + b.level, "wui-heading wui-heading-" + b.level);
          appendInlines(hEl, b.text);
          wrap.appendChild(hEl);
        } else if (b.type === "hr") {
          wrap.appendChild(el("hr", "wui-divider"));
        } else if (b.type === "code") {
          var pre = el("pre", "wui-code");
          var cd = el("code");
          cd.appendChild(txt(b.text));
          pre.appendChild(cd);
          if (a.copy !== false) {
            pre.classList.add("has-copy");
            pre.appendChild(copyButton());
          }
          wrap.appendChild(pre);
        } else if (b.type === "quote") {
          var bq = el("blockquote", "wui-md-quote");
          for (var q = 0; q < b.lines.length; q++) {
            var qp = el("p");
            appendInlines(qp, b.lines[q]);
            bq.appendChild(qp);
          }
          wrap.appendChild(bq);
        } else if (b.type === "ul" || b.type === "ol") {
          var lst = el(b.type, "wui-md-list");
          for (var li = 0; li < b.items.length; li++) {
            var item = el("li");
            appendInlines(item, b.items[li]);
            lst.appendChild(item);
          }
          wrap.appendChild(lst);
        } else if (b.type === "table") {
          var tbl = el("table", "wui-table");
          var thead = el("thead"), htr = el("tr");
          for (var hc = 0; hc < b.headers.length; hc++) {
            var th = el("th");
            appendInlines(th, b.headers[hc]);
            htr.appendChild(th);
          }
          thead.appendChild(htr);
          tbl.appendChild(thead);
          var tbody = el("tbody");
          for (var r = 0; r < b.rows.length; r++) {
            var tr = el("tr");
            for (var c = 0; c < b.rows[r].length; c++) {
              var td = el("td");
              appendInlines(td, b.rows[r][c]);
              tr.appendChild(td);
            }
            tbody.appendChild(tr);
          }
          tbl.appendChild(tbody);
          wrap.appendChild(tbl);
        } else {
          var pEl = el("p", "wui-md-p");
          appendInlines(pEl, b.text);
          wrap.appendChild(pEl);
        }
      }
      return wrap;
    },

    // link: safe hyperlink or /asset/... native browser Save-As download button.
    // {href, download?:true|filename, kind?:default|primary|danger|ghost, new_tab?:bool}.
    link: function (a, ch) {
      if (!S.isSafeLinkHref(a.href)) return errorNode("link: href must be /asset/... or http(s)://...");
      var href = a.href;
      var isDl = (a.download === true || (typeof a.download === "string" && a.download.length > 0));
      var asBtn = isDl || (a.kind != null);
      var lnk = el("a", asBtn ? "wui-button wui-link-btn" : "wui-link");
      if (asBtn) {
        addEnumClass(lnk, "wui-button", "kind", a.kind);
        addEnumClass(lnk, "wui-button-v", "variant", a.variant);
      } else {
        addEnumClass(lnk, "wui-link-v", "variant", a.variant);
      }
      if (isDl && S.isSafeAssetPath(href)) {
        var dlVal = (typeof a.download === "string") ? a.download : "1";
        href += (href.indexOf("?") >= 0 ? "&" : "?") + "download=" + encodeURIComponent(dlVal);
        lnk.setAttribute("download", typeof a.download === "string" ? a.download : "");
      } else if (/^https?:\/\//i.test(href) || a.new_tab) {
        lnk.setAttribute("target", "_blank");
        lnk.setAttribute("rel", "noopener noreferrer");
      }
      lnk.setAttribute("href", href);
      if (ch.length) appendChildren(lnk, ch);
      else lnk.appendChild(txt(isDl ? "Download" : a.href));
      return lnk;
    },

    // tabs: strip of tab buttons + the active tab's panel. Switches client-side and emits
    // {on, value:{tab:id}}. Children must be `tab` nodes. role=tablist/tab/tabpanel,
    // aria-selected, and each button is aria-labelledby-linked to its panel via generated
    // static ids (never tree data). Keyboard nav (Left/Right/Home/End) is wired by the
    // delegated strip listener.
    tabs: function (a, ch) {
      var wrap = el("div", "wui-tabs");
      var strip = el("div", "wui-tab-strip");
      strip.setAttribute("role", "tablist");
      var panels = el("div", "wui-tab-panels");

      // Unique-per-instance id prefix so many tabs-widgets on one page don't collide.
      var uid = nextUid();

      // Parse each child tab (id/label/content). Non-`tab` children are ignored for the
      // strip.
      var tabs = [];
      for (var i = 0; i < ch.length; i++) {
        var raw = ch[i];
        var parsed = S.parseNode(raw);
        if (parsed.ok && parsed.type === "tab") {
          // id falls back to index; label falls back to id (never blank).
          var tid = parsed.attrs.id != null ? String(parsed.attrs.id) : String(i);
          var tlabel = parsed.attrs.label != null ? parsed.attrs.label
                     : (parsed.attrs.id != null ? parsed.attrs.id : tid);
          tabs.push({ id: tid, label: tlabel, children: parsed.children });
        }
      }

      var active = a.active != null ? String(a.active) : (tabs.length ? tabs[0].id : null);
      if (a.on != null) wrap.setAttribute("data-wui-tabs-on", String(a.on));

      tabs.forEach(function (t, idx) {
        // Static generated ids (not tree data), safe for setAttribute.
        var btnId = "wui-tab-" + uid + "-" + idx;
        var panelId = "wui-tabpanel-" + uid + "-" + idx;
        var isActive = t.id === active;

        var btn = el("button", "wui-tab-btn");
        btn.type = "button";
        setText(btn, t.label);
        btn.setAttribute("data-wui-tab", t.id);
        btn.setAttribute("role", "tab");
        btn.id = btnId;
        btn.setAttribute("aria-controls", panelId);
        btn.setAttribute("aria-selected", isActive ? "true" : "false");
        if (isActive) btn.classList.add("is-active");
        strip.appendChild(btn);

        var panel = el("div", "wui-tab-panel");
        panel.setAttribute("data-wui-tab-panel", t.id);
        panel.setAttribute("role", "tabpanel");
        panel.id = panelId;
        panel.setAttribute("aria-labelledby", btnId);
        panel.setAttribute("tabindex", "0");
        if (!isActive) panel.style.display = "none";
        appendChildren(panel, t.children);
        panels.appendChild(panel);
      });

      wrap.appendChild(strip);
      wrap.appendChild(panels);
      return wrap;
    },

    // A bare `tab` outside `tabs` renders its content (normally consumed by `tabs`).
    tab: function (a, ch) {
      var e = el("div", "wui-tab-panel");
      appendChildren(e, ch);
      return e;
    },

    section: function (a, ch) {
      var e = el("section", "wui-section");
      if (a.title != null) e.appendChild(setText(el("div", "wui-section-title"), a.title));
      var body = el("div", "wui-section-body");
      appendChildren(body, ch);
      e.appendChild(body);
      return e;
    },

    divider: function () {
      return el("hr", "wui-divider");
    },

    spacer: function (a) {
      var e = el("div", "wui-spacer");
      var size = (typeof a.size === "number") ? a.size : 8;
      e.style.width = size + "px";
      e.style.height = size + "px";
      return e;
    },

    // ---------- display ----------
    // {tone?, copy?}. copy=true wraps the span with a copy-to-clipboard button; the
    // button copies the text span's textContent (never markup).
    text: function (a, ch) {
      var e = el("span", "wui-text");
      addEnumClass(e, "wui-text", "tone", a.tone);
      appendChildren(e, ch);
      if (a.copy) {
        var wrap = el("span", "wui-copy-wrap");
        wrap.appendChild(e);
        wrap.appendChild(copyButton());
        return wrap;
      }
      return e;
    },

    heading: function (a, ch) {
      var level = (typeof a.level === "number" && a.level >= 1 && a.level <= 4) ? (a.level | 0) : 2;
      var e = el("h" + level, "wui-heading wui-heading-" + level);
      appendChildren(e, ch);
      return e;
    },

    badge: function (a, ch) {
      var e = el("span", "wui-badge");
      addEnumClass(e, "wui-badge", "tone", a.tone);
      appendChildren(e, ch);
      return e;
    },

    // big-number tile: {label, value, tone?, delta?}.
    stat: function (a) {
      var e = el("div", "wui-stat");
      addEnumClass(e, "wui-stat", "tone", a.tone);
      e.appendChild(setText(el("div", "wui-stat-val"), a.value));
      if (a.delta != null) e.appendChild(setText(el("div", "wui-stat-delta"), a.delta));
      e.appendChild(setText(el("div", "wui-stat-label"), a.label));
      return e;
    },

    // 2-column key/value; rows = [[k,v], ...] in attrs.
    kv: function (a) {
      var t = el("table", "wui-kv");
      var body = el("tbody");
      var rows = Array.isArray(a.rows) ? a.rows : [];
      for (var i = 0; i < rows.length; i++) {
        var r = rows[i] || [];
        var tr = el("tr");
        tr.appendChild(setText(el("td", "wui-kv-k"), r[0]));
        tr.appendChild(setText(el("td", "wui-kv-v"), r[1]));
        body.appendChild(tr);
      }
      t.appendChild(body);
      return t;
    },

    // data table: {cols:[...], rows:[[...],...], on?, sortable?, page_size?}.
    // Row click (if `on`) -> {on, value:{row:i}} (delegated; each tr tagged with
    // data-wui-row = the MODEL row index, so events are unaffected by the visual
    // order). sortable/page_size are client-side VIEW state (like scroll position):
    // header clicks cycle asc -> desc -> off, nav buttons page; the state lives on
    // the persistent <table> element and applyTableViews re-applies it after every
    // re-render. It never round-trips to the server.
    table: function (a) {
      var t = el("table", "wui-table");
      addEnumClass(t, "wui-table-v", "variant", a.variant);
      var cols = Array.isArray(a.cols) ? a.cols : [];
      var rows = Array.isArray(a.rows) ? a.rows : [];
      var sortable = !!a.sortable;
      if (sortable) t.setAttribute("data-wui-sortable", "1");
      // A column is numeric when every non-empty cell parses as a finite number; such
      // columns get the `wui-num` class (right-aligned, tabular figures).
      var numericCol = columnsAreNumeric(cols.length, rows);
      if (cols.length) {
        var thead = el("thead"), htr = el("tr");
        for (var c = 0; c < cols.length; c++) {
          var th = el("th");
          if (numericCol[c]) th.classList.add("wui-num");
          if (sortable) {
            // Focusable + button role so Enter/Space sort like a click.
            th.classList.add("wui-th-sort");
            th.setAttribute("data-wui-sort-col", String(c));
            th.setAttribute("tabindex", "0");
            th.setAttribute("role", "button");
          }
          htr.appendChild(setText(th, cols[c]));
        }
        thead.appendChild(htr);
        t.appendChild(thead);
      }
      var tbody = el("tbody");
      var clickable = a.on != null;
      if (clickable) t.setAttribute("data-wui-table-on", String(a.on));
      for (var i = 0; i < rows.length; i++) {
        var r = rows[i] || [];
        var tr = el("tr");
        // Every row remembers its model index so sorting can restore model order
        // (and use it as the stable-sort tiebreak).
        tr.setAttribute("data-wui-idx", String(i));
        if (clickable) {
          tr.classList.add("is-clickable");
          tr.setAttribute("data-wui-row", String(i));
          // Focusable + button role so Enter/Space work; the keydown handler in mountPanel
          // emits the same eventRow as a click.
          tr.setAttribute("tabindex", "0");
          tr.setAttribute("role", "button");
        }
        for (var j = 0; j < r.length; j++) {
          var td = el("td");
          if (numericCol[j]) td.classList.add("wui-num");
          tr.appendChild(setText(td, r[j]));
        }
        tbody.appendChild(tr);
      }
      t.appendChild(tbody);
      // optional scroll container: cap height, scroll the body (sticky header via CSS).
      // The wrapper persists across renders, so scroll position is preserved.
      var out = t;
      if (typeof a.height === "number" && a.height > 0) {
        var scroller = el("div", "wui-table-scroll");
        scroller.style.maxHeight = a.height + "px";
        scroller.appendChild(t);
        out = scroller;
      }
      var ps = (typeof a.page_size === "number" && a.page_size >= 1) ? Math.floor(a.page_size) : 0;
      if (ps > 0) {
        t.setAttribute("data-wui-page-size", String(ps));
        // Box = table (or scroller) + a nav footer. applyTableViews fills the page
        // info and disables the ends; the buttons are presentational (no data-wui-on).
        var box = el("div", "wui-table-box");
        box.appendChild(out);
        var nav = el("div", "wui-table-nav");
        var prev = el("button", "wui-table-pagebtn");
        prev.type = "button";
        prev.setAttribute("data-wui-page", "prev");
        prev.setAttribute("aria-label", "Previous page");
        prev.appendChild(txt("Prev"));
        var info = el("span", "wui-table-pageinfo");
        var next = el("button", "wui-table-pagebtn");
        next.type = "button";
        next.setAttribute("data-wui-page", "next");
        next.setAttribute("aria-label", "Next page");
        next.appendChild(txt("Next"));
        nav.appendChild(prev);
        nav.appendChild(info);
        nav.appendChild(next);
        box.appendChild(nav);
        return box;
      }
      return out;
    },

    // inline SVG chart, no libraries: kind = sparkline | line | bar.
    // Optional `grid`, `axis` (y ticks), `area` gradient fill, min/max.
    chart: function (a) {
      var kind = S.enumClass("kind", a.kind) === a.kind ? a.kind : "sparkline";
      // only chart kinds are valid here; anything else -> sparkline
      if (kind !== "sparkline" && kind !== "line" && kind !== "bar") kind = "sparkline";
      var data = (Array.isArray(a.data) ? a.data : []).map(Number).filter(function (n) {
        return typeof n === "number" && isFinite(n);
      });
      var W = (typeof a.width === "number" && a.width > 0) ? a.width : 240;
      var H = (typeof a.height === "number" && a.height > 0) ? a.height : (kind === "sparkline" ? 40 : 120);
      var wantAxis = !!a.axis && kind !== "sparkline";
      var wantGrid = !!a.grid && kind !== "sparkline";
      // area fill: explicit `area:true`, else on by default for `line`.
      var wantArea = a.area != null ? !!a.area : (kind === "line");
      // left gutter for y-axis labels + bottom gutter for the lowest gridline/label when
      // axis is requested; the plain chart keeps a tight 4px edge.
      var PL = wantAxis ? 30 : 4, PR = 4, PT = 6, PB = wantAxis ? 16 : 4;

      var s = svg("svg");
      s.setAttribute("class", "wui-chart wui-chart-" + kind);
      s.setAttribute("width", W);
      s.setAttribute("height", H);
      s.setAttribute("viewBox", "0 0 " + W + " " + H);
      // axis charts must not stretch (labels would skew); sparklines may.
      s.setAttribute("preserveAspectRatio", wantAxis ? "xMidYMid meet" : "none");

      if (!data.length) return s;

      var dmin = Math.min.apply(null, data), dmax = Math.max.apply(null, data);
      var min, max, ticks = null;
      if (wantAxis) {
        var lo = (typeof a.min === "number") ? a.min : dmin;
        var hi = (typeof a.max === "number") ? a.max : dmax;
        var ns = S.niceScale(lo, hi, 4);
        min = ns.min; max = ns.max; ticks = ns.ticks;
      } else {
        min = (typeof a.min === "number") ? a.min : dmin;
        max = (typeof a.max === "number") ? a.max : dmax;
        if (max < min) { var tmp = min; min = max; max = tmp; }
      }
      var span = (max - min) || 1;
      var innerW = W - PL - PR, innerH = H - PT - PB;

      function y(v) { return PT + innerH - ((v - min) / span) * innerH; }

      // gridlines + y-axis tick labels, drawn first (behind the series).
      if ((wantGrid || wantAxis) && ticks) {
        for (var g = 0; g < ticks.length; g++) {
          var gy = y(ticks[g]);
          if (wantGrid) {
            var gl = svg("line");
            gl.setAttribute("class", "wui-chart-grid");
            gl.setAttribute("x1", PL.toFixed(1)); gl.setAttribute("y1", gy.toFixed(1));
            gl.setAttribute("x2", (W - PR).toFixed(1)); gl.setAttribute("y2", gy.toFixed(1));
            s.appendChild(gl);
          }
          if (wantAxis) {
            var lbl = svg("text");
            lbl.setAttribute("class", "wui-chart-axis-label");
            lbl.setAttribute("x", (PL - 5).toFixed(1));
            lbl.setAttribute("y", (gy + 3).toFixed(1));
            lbl.setAttribute("text-anchor", "end");
            setText(lbl, fmtTick(ticks[g]));
            s.appendChild(lbl);
          }
        }
      }

      if (kind === "bar") {
        var n = data.length;
        var slot = innerW / n;
        var bw = Math.max(1, slot * 0.7);
        var base = PT + innerH;
        for (var i = 0; i < n; i++) {
          var bx = PL + i * slot + (slot - bw) / 2;
          var by = y(data[i]);
          var rect = svg("rect");
          rect.setAttribute("class", "wui-bar");
          rect.setAttribute("x", bx.toFixed(2));
          rect.setAttribute("y", by.toFixed(2));
          rect.setAttribute("width", bw.toFixed(2));
          rect.setAttribute("height", Math.max(0, base - by).toFixed(2));
          rect.setAttribute("rx", Math.min(2, bw / 3).toFixed(1));
          s.appendChild(rect);
        }
      } else {
        // sparkline / line: a polyline; the area fill uses a color-derived gradient.
        var stepX = data.length > 1 ? innerW / (data.length - 1) : 0;
        var coords = data.map(function (v, i) {
          return (PL + i * stepX).toFixed(2) + "," + y(v).toFixed(2);
        });
        if (wantArea && data.length > 1) {
          var gid = "wui-chart-grad-" + nextUid();
          s.appendChild(vGradient(gid, "currentColor"));
          var area = svg("polygon");
          area.setAttribute("class", "wui-chart-area");
          area.setAttribute("fill", "url(#" + gid + ")");
          area.setAttribute("points",
            (PL).toFixed(2) + "," + (PT + innerH).toFixed(2) + " " +
            coords.join(" ") + " " +
            (PL + (data.length - 1) * stepX).toFixed(2) + "," + (PT + innerH).toFixed(2));
          s.appendChild(area);
        }
        var poly = svg("polyline");
        poly.setAttribute("class", "wui-chart-line");
        poly.setAttribute("fill", "none");
        poly.setAttribute("points", coords.join(" "));
        s.appendChild(poly);
        if (kind === "line") {
          var last = data.length - 1;
          var dot = svg("circle");
          dot.setAttribute("class", "wui-chart-dot");
          dot.setAttribute("cx", (PL + last * stepX).toFixed(2));
          dot.setAttribute("cy", y(data[last]).toFixed(2));
          dot.setAttribute("r", "2.5");
          s.appendChild(dot);
        }
      }
      return s;
    },

    // progress bar: {value:0..1 | 0..100 | 0..max, max?, label?, tone?}.
    progress: function (a) {
      var v = (typeof a.value === "number" && isFinite(a.value)) ? a.value : 0;
      if (typeof a.max === "number" && isFinite(a.max) && a.max > 0) {
        v = v / a.max;
      } else if (v > 1) {
        v = v / 100;
      }
      if (v < 0) v = 0; else if (v > 1) v = 1;
      var e = el("div", "wui-progress");
      addEnumClass(e, "wui-progress", "tone", a.tone);
      if (a.label != null) {
        var head = el("div", "wui-progress-head");
        head.appendChild(setText(el("span", "wui-progress-label"), a.label));
        head.appendChild(setText(el("span", "wui-progress-pct"), Math.round(v * 100) + "%"));
        e.appendChild(head);
      }
      var track = el("div", "wui-progress-track");
      var fill = el("div", "wui-progress-fill");
      fill.style.width = (v * 100).toFixed(1) + "%";
      track.appendChild(fill);
      e.appendChild(track);
      return e;
    },

    // composition breakdown: {parts:[[label, value, tone?],...], label?}. A single
    // horizontal stacked bar (each part's width = its share of the sum) plus a
    // legend with per-part value and percentage. Zero-value parts appear in the
    // legend but draw no segment; an all-zero sum draws an empty track. Colors:
    // the optional tone, else the series palette cycled by part index (same rule
    // as timeseries).
    breakdown: function (a) {
      var e = el("div", "wui-breakdown");
      if (a.label != null) e.appendChild(setText(el("div", "wui-breakdown-label"), a.label));
      var parts = Array.isArray(a.parts) ? a.parts : [];
      var total = 0;
      for (var i = 0; i < parts.length; i++) {
        var v = Number(parts[i] && parts[i][1]);
        if (isFinite(v) && v > 0) total += v;
      }
      var bar = el("div", "wui-breakdown-bar");
      if (total <= 0) bar.classList.add("is-empty");
      // The legend carries the accessible content; the bar is decoration.
      bar.setAttribute("aria-hidden", "true");
      var legend = el("div", "wui-breakdown-legend");
      for (var p = 0; p < parts.length; p++) {
        var part = parts[p] || [];
        var label = part[0], val = Number(part[1]);
        if (!isFinite(val) || val < 0) val = 0;
        var color = seriesColorVar(part[2], p);
        if (val > 0 && total > 0) {
          var seg = el("div", "wui-breakdown-seg");
          seg.style.width = ((val / total) * 100).toFixed(2) + "%";
          seg.style.backgroundColor = color;
          bar.appendChild(seg);
        }
        var item = el("span", "wui-breakdown-item");
        var dot = el("span", "wui-breakdown-dot");
        dot.style.backgroundColor = color;
        item.appendChild(dot);
        item.appendChild(txt(label));
        var pct = total > 0 ? trimZeros(((val / total) * 100).toFixed(1)) : "0";
        item.appendChild(setText(el("span", "wui-breakdown-val"),
                                 S.textOf(val) + " (" + pct + "%)"));
        legend.appendChild(item);
      }
      e.appendChild(bar);
      e.appendChild(legend);
      return e;
    },

    // monospace log pane: {lines:[...], height?, follow?}.
    log: function (a) {
      var pre = el("pre", "wui-log");
      var lines = Array.isArray(a.lines) ? a.lines : [];
      pre.appendChild(txt(lines.map(S.textOf).join("\n")));
      if (typeof a.height === "number") pre.style.maxHeight = a.height + "px";
      if (a.follow) pre.setAttribute("data-wui-follow", "1"); // autoscrolled after mount
      return pre;
    },

    // {lang?, copy?}. copy=true adds a copy-to-clipboard button inside the block
    // (top-right); it copies the <code> child's textContent, not the button label.
    code: function (a, ch) {
      var pre = el("pre", "wui-code");
      var codeEl = el("code");
      if (a.lang != null) codeEl.setAttribute("data-lang", S.textOf(a.lang));
      appendChildren(codeEl, ch);
      pre.appendChild(codeEl);
      if (a.copy) {
        pre.classList.add("has-copy");
        pre.appendChild(copyButton());
      }
      return pre;
    },

    // inline banner: {tone, title?}; body is text or nodes.
    alert: function (a, ch) {
      var e = el("div", "wui-alert");
      addEnumClass(e, "wui-alert", "tone", a.tone);
      if (a.busy) {
        e.classList.add("is-busy");
        e.setAttribute("aria-busy", "true");
      }
      var icon = el("span", "wui-alert-icon");
      icon.appendChild(txt(a.busy ? "" : alertIcon(a.tone)));
      e.appendChild(icon);
      var body = el("div", "wui-alert-body");
      if (a.title != null) body.appendChild(setText(el("div", "wui-alert-title"), a.title));
      var msg = el("div", "wui-alert-msg");
      appendChildren(msg, ch);
      body.appendChild(msg);
      e.appendChild(body);
      return e;
    },

    // ---------- monitoring tier ----------
    // gauge: 270° radial arc via stroke-dasharray. {value,min,max,label,unit,
    // thresholds:[[frac|value,tone],...],size}. Threshold zones recolor the arc; big
    // centered tabular value + unit; min/max labels at the arc ends.
    gauge: function (a) {
      var min = num(a.min, 0), max = num(a.max, 1);
      if (max === min) max = min + 1;
      var raw = num(a.value, min);
      var frac = S.clamp((raw - min) / (max - min), 0, 1);
      var size = (typeof a.size === "number" && a.size > 0) ? a.size : 140;

      // tone = the highest threshold the fraction has crossed (see pickGaugeTone).
      var tone = pickGaugeTone(a.thresholds, frac, raw, min, max);

      var wrap = el("div", "wui-gauge");
      if (tone) wrap.classList.add("wui-gauge-tone-" + tone);

      // ARIA meter: roles and range numbers are derived numeric strings; the aria-label
      // is the node's own label + value + unit via S.textOf (a plain string, never markup).
      wrap.setAttribute("role", "meter");
      wrap.setAttribute("aria-valuenow", String(raw));
      wrap.setAttribute("aria-valuemin", String(min));
      wrap.setAttribute("aria-valuemax", String(max));
      wrap.setAttribute("aria-label", gaugeAriaLabel(a.label, raw, a.unit));

      // geometry: 270° sweep with the gap at the bottom (135° to 405°). A <circle> plus
      // stroke-dasharray draws `sweep` of the circumference, rotated so the gap is at the
      // bottom.
      var stroke = Math.max(6, Math.round(size * 0.085));
      var r = (size - stroke) / 2 - 1;
      var cx = size / 2, cy = size / 2;
      var circ = 2 * Math.PI * r;
      var sweepFrac = 0.75;                 // 270° of 360°
      var arcLen = circ * sweepFrac;

      var s = svg("svg");
      s.setAttribute("class", "wui-gauge-svg");
      s.setAttribute("width", size); s.setAttribute("height", size);
      s.setAttribute("viewBox", "0 0 " + size + " " + size);
      // rotate the ring so the 270° arc opens downward (gap centered at bottom).
      var g = svg("g");
      g.setAttribute("transform", "rotate(135 " + cx + " " + cy + ")");

      function ring(cls, dash) {
        var c = svg("circle");
        c.setAttribute("class", cls);
        c.setAttribute("cx", cx); c.setAttribute("cy", cy); c.setAttribute("r", r.toFixed(2));
        c.setAttribute("stroke-width", stroke);
        c.setAttribute("stroke-dasharray", dash);
        return c;
      }
      // track: the full 270° sweep at low contrast.
      g.appendChild(ring("wui-gauge-track", arcLen.toFixed(2) + " " + circ.toFixed(2)));
      // value arc: `frac` of the sweep, rendered statically at its value.
      var valArc = ring("wui-gauge-arc", arcLen.toFixed(2) + " " + circ.toFixed(2));
      valArc.setAttribute("stroke-dashoffset", (arcLen * (1 - frac)).toFixed(2));
      g.appendChild(valArc);
      s.appendChild(g);
      wrap.appendChild(s);

      // centered value + unit + label overlay.
      var center = el("div", "wui-gauge-center");
      var valWrap = el("div", "wui-gauge-value");
      valWrap.appendChild(txt(fmtMetric(raw)));
      if (a.unit != null) valWrap.appendChild(setText(el("span", "wui-gauge-unit"), a.unit));
      center.appendChild(valWrap);
      if (a.label != null) center.appendChild(setText(el("div", "wui-gauge-label"), a.label));
      wrap.appendChild(center);
      wrap.style.width = size + "px";

      // min/max end labels under the arc.
      var ends = el("div", "wui-gauge-ends");
      ends.appendChild(setText(el("span", "wui-gauge-end"), fmtMetric(min)));
      ends.appendChild(setText(el("span", "wui-gauge-end"), fmtMetric(max)));
      wrap.appendChild(ends);
      return wrap;
    },

    // metric: stat panel. {label,value,unit,delta,trend,spark,tone}. Uppercase muted
    // label, big clamp() tabular value + glued unit, a delta chip with ▲/▼ trend colored
    // by tone, an embedded sparkline (gradient fill + end dot).
    metric: function (a) {
      var e = el("div", "wui-metric");
      addEnumClass(e, "wui-metric", "tone", a.tone);
      // Summarizing aria-label (label + value + unit) from S.textOf (a plain string, no
      // markup); the visible text below is still the real, escaped content.
      e.setAttribute("aria-label", metricAriaLabel(a.label, a.value, a.unit));

      var head = el("div", "wui-metric-head");
      if (a.label != null) head.appendChild(setText(el("div", "wui-metric-label"), a.label));
      // delta chip
      if (a.delta != null || a.trend != null) {
        var trend = S.enumClass("trend", a.trend) === a.trend ? a.trend : trendFromDelta(a.delta);
        var chip = el("div", "wui-metric-delta");
        if (trend) chip.classList.add("wui-metric-delta-" + trend);
        var arrow = el("span", "wui-metric-arrow");
        arrow.appendChild(txt(trend === "up" ? "▲" : trend === "down" ? "▼" : "–"));
        chip.appendChild(arrow);
        if (a.delta != null) chip.appendChild(txt(S.textOf(a.delta)));
        head.appendChild(chip);
      }
      e.appendChild(head);

      // big value + glued unit, rendered immediately: numbers via fmtMetric, strings
      // verbatim. No count-up (every push is a re-mount, so it would restart each tick).
      var val = el("div", "wui-metric-value");
      if (typeof a.value === "number" && isFinite(a.value)) {
        val.appendChild(txt(fmtMetric(a.value)));
      } else {
        val.appendChild(txt(S.textOf(a.value)));
      }
      if (a.unit != null) val.appendChild(setText(el("span", "wui-metric-unit"), a.unit));
      e.appendChild(val);

      // embedded sparkline (currentColor follows the tone class on the box).
      var spark = (Array.isArray(a.spark) ? a.spark : []).map(Number).filter(function (n) {
        return isFinite(n);
      });
      if (spark.length > 1) e.appendChild(buildSparkline(spark));
      return e;
    },

    // Live widgets (timeseries, netgraph) render placeholders here; mountPanel reconciles
    // them to persistent stateful controllers keyed by author `id`. The placeholder keeps
    // renderTree pure/synchronous and testable.
    timeseries: function (a) { return livePlaceholder("timeseries", a); },
    netgraph: function (a) { return livePlaceholder("netgraph", a); },

    // ---------- controls ----------
    // button: {on, kind?, disabled?, confirm?} -> click -> {on, value:null}. `confirm`
    // shows window.confirm(text) first (handled by the delegated listener).
    button: function (a, ch) {
      var b = el("button", "wui-button");
      b.type = "button";
      addEnumClass(b, "wui-button", "kind", a.kind);
      addEnumClass(b, "wui-button-v", "variant", a.variant);
      appendChildren(b, ch);
      if (a.busy) {
        b.classList.add("is-busy");
        b.setAttribute("aria-busy", "true");
        b.disabled = true;
      } else if (a.disabled) {
        b.disabled = true;
      }
      if (a.on != null) b.setAttribute("data-wui-on", String(a.on));
      if (a.confirm != null) b.setAttribute("data-wui-confirm", String(a.confirm));
      return b;
    },

    // form: {on}; on submit, walk descendant field/select/checkbox by `name`.
    form: function (a, ch) {
      var f = el("form", "wui-form");
      addEnumClass(f, "wui-form-v", "variant", a.variant);
      if (a.on != null) f.setAttribute("data-wui-on", String(a.on));
      appendChildren(f, ch);
      return f;
    },

    // labeled input: {name, kind?(text|number|password|textarea), multiline?, rows?,
    // label?, placeholder?, value?, on?}. change (if `on`) -> {on, value:str}.
    field: function (a) {
      var kind = a.multiline === true ? "textarea" : (S.enumClass("kind", a.kind) === a.kind ? a.kind : "text");
      if (kind !== "text" && kind !== "number" && kind !== "password" && kind !== "textarea") {
        kind = "text";
      }
      var wrap = el("label", "wui-field");
      addEnumClass(wrap, "wui-field-v", "variant", a.variant);
      if (a.label != null) wrap.appendChild(setText(el("span", "wui-field-label"), a.label));

      var input;
      if (kind === "textarea") {
        input = el("textarea", "wui-input wui-textarea");
        if (typeof a.rows === "number" && isFinite(a.rows) && a.rows >= 2 && a.rows <= 80) {
          var r = Math.round(a.rows);
          input.rows = r;
          input.setAttribute("rows", String(r));
        }
      } else {
        input = el("input", "wui-input");
        input.type = (kind === "number") ? "number" : (kind === "password") ? "password" : "text";
      }
      if (a.name != null) input.setAttribute("name", String(a.name));
      if (a.placeholder != null) input.setAttribute("placeholder", S.textOf(a.placeholder));
      var initVal = (a.value != null) ? S.textOf(a.value) : "";
      input.value = initVal;
      input.__wuiModelVal = initVal;
      input.setAttribute("data-wui-input", "field");
      if (a.on != null) input.setAttribute("data-wui-change", String(a.on));
      if (a.on_input != null) {
        input.setAttribute("data-wui-input-on", String(a.on_input));
        var deb = (typeof a.debounce_ms === "number" && a.debounce_ms >= 0) ? Math.round(a.debounce_ms) : 150;
        input.setAttribute("data-wui-debounce", String(deb));
      }
      wrap.appendChild(input);
      return wrap;
    },

    // dropdown: {name, options:[[value,label],...], value?, label?, on?}.
    select: function (a) {
      var wrap = el("label", "wui-field");
      if (a.label != null) wrap.appendChild(setText(el("span", "wui-field-label"), a.label));
      var sel = el("select", "wui-input wui-select");
      if (a.name != null) sel.setAttribute("name", String(a.name));
      sel.setAttribute("data-wui-input", "select");
      if (a.on != null) sel.setAttribute("data-wui-change", String(a.on));
      var options = Array.isArray(a.options) ? a.options : [];
      var want = (a.value != null) ? S.textOf(a.value) : null;
      var matched = false;
      for (var i = 0; i < options.length; i++) {
        var o = options[i] || [];
        var opt = el("option");
        var val = S.textOf(o[0]);
        opt.value = val;
        setText(opt, o.length > 1 ? o[1] : o[0]);
        if (want !== null && val === want) { opt.selected = true; matched = true; }
        opt.__wuiModelSel = !!opt.selected;
        sel.appendChild(opt);
      }
      // Value matches no option: prepend a selected option carrying `want` so
      // display == submit == model (otherwise the browser shows/submits the first option).
      // Label is the raw value, escaped via setText.
      if (want !== null && !matched) {
        var extra = el("option");
        extra.value = want;
        setText(extra, want);
        extra.selected = true;
        extra.__wuiModelSel = true;
        sel.insertBefore(extra, sel.firstChild || null);
      }
      wrap.appendChild(sel);
      return wrap;
    },

    // checkbox: {name, label?, checked?, on?} -> toggle (if `on`) -> {on, value:bool}.
    checkbox: function (a) {
      var wrap = el("label", "wui-checkbox");
      var box = el("input");
      box.type = "checkbox";
      if (a.name != null) box.setAttribute("name", String(a.name));
      if (a.checked) box.checked = true;
      box.__wuiModelChecked = !!box.checked;
      box.setAttribute("data-wui-input", "checkbox");
      if (a.on != null) box.setAttribute("data-wui-change", String(a.on));
      wrap.appendChild(box);
      if (a.label != null) wrap.appendChild(setText(el("span", "wui-checkbox-label"), a.label));
      return wrap;
    },

    // form submit button: {kind?, variant?, disabled?, busy?}. Submits the enclosing form.
    submit: function (a, ch) {
      var b = el("button", "wui-button wui-submit");
      b.type = "submit";
      addEnumClass(b, "wui-button", "kind", a.kind);
      addEnumClass(b, "wui-button-v", "variant", a.variant);
      if (a.busy) {
        b.classList.add("is-busy");
        b.setAttribute("aria-busy", "true");
        b.disabled = true;
      } else if (a.disabled) {
        b.disabled = true;
      }
      if (ch.length) appendChildren(b, ch);
      else b.appendChild(txt("Submit"));
      return b;
    },

    // file_drop: drag-and-drop + click-to-browse streaming upload to host POST /upload.
    // {on, label?, hint?, accept?, multiple?, max_mb?} -> {on, value:{files:[{name,size,type,path}]}}.
    file_drop: function (a) {
      var zone = el("div", "wui-filedrop");
      zone.setAttribute("role", "button");
      zone.setAttribute("tabindex", "0");
      if (a.on != null) zone.setAttribute("data-wui-drop-on", String(a.on));
      var maxMb = (typeof a.max_mb === "number" && a.max_mb > 0) ? a.max_mb : 64;
      zone.setAttribute("data-wui-drop-max-mb", String(maxMb));
      var inp = el("input", "wui-filedrop-input");
      inp.type = "file";
      inp.setAttribute("data-wui-filedrop-input", "1");
      if (a.accept != null) inp.setAttribute("accept", S.textOf(a.accept));
      if (a.multiple) inp.setAttribute("multiple", "");
      zone.appendChild(inp);
      zone.appendChild(setText(el("div", "wui-filedrop-label"),
        a.label != null ? a.label : "Drop files here or click to browse"));
      zone.appendChild(setText(el("div", "wui-filedrop-hint"),
        a.hint != null ? a.hint : ("Streams directly to host (max " + maxMb + " MiB)")));
      zone.appendChild(el("div", "wui-filedrop-status"));
      return zone;
    }
  };

  function alertIcon(tone) {
    switch (tone) {
      case "ok": return "✔";
      case "warn": return "⚠";
      case "err": return "✖";
      default: return "ℹ";     // info / default
    }
  }

  // ---- monitoring-tier render helpers -------------------------------------

  // Coerce to a finite number, else the fallback (numbers pass through).
  function num(x, fallback) {
    var n = typeof x === "number" ? x : Number(x);
    return isFinite(n) ? n : (typeof fallback === "number" && isFinite(fallback) ? fallback : 0);
  }

  // Compact human number for big stat values: 1234567 -> "1.23M"; keeps small ints.
  function fmtMetric(v) {
    if (typeof v !== "number" || !isFinite(v)) return S.textOf(v);
    var abs = Math.abs(v);
    if (abs >= 1e12) return trimZeros((v / 1e12).toFixed(2)) + "T";
    if (abs >= 1e9)  return trimZeros((v / 1e9).toFixed(2)) + "B";
    if (abs >= 1e6)  return trimZeros((v / 1e6).toFixed(2)) + "M";
    if (abs >= 1e4)  return trimZeros((v / 1e3).toFixed(1)) + "k";
    if (Number.isInteger(v)) return String(v);
    if (abs >= 100) return v.toFixed(0);
    if (abs >= 10)  return trimZeros(v.toFixed(1));
    return trimZeros(v.toFixed(2));
  }
  // Axis tick label: compact but keeps small decimals distinguishable.
  function fmtTick(v) {
    if (typeof v !== "number" || !isFinite(v)) return S.textOf(v);
    var abs = Math.abs(v);
    if (abs >= 1e6) return trimZeros((v / 1e6).toFixed(1)) + "M";
    if (abs >= 1e3) return trimZeros((v / 1e3).toFixed(1)) + "k";
    if (Number.isInteger(v)) return String(v);
    return trimZeros(v.toFixed(2));
  }
  function trimZeros(s) { return s.indexOf(".") >= 0 ? s.replace(/\.?0+$/, "") : s; }

  // One-line ARIA summary for a metric tile: "<label> <value><unit>". Numbers use the
  // same compact fmtMetric the tile shows; every part is normalized via S.textOf, so the
  // result is a plain string for setAttribute, not markup.
  function metricAriaLabel(label, value, unit) {
    var v = (typeof value === "number" && isFinite(value)) ? fmtMetric(value) : S.textOf(value);
    var parts = [];
    if (label != null && S.textOf(label) !== "") parts.push(S.textOf(label));
    if (v !== "") parts.push(v + (unit != null ? S.textOf(unit) : ""));
    return parts.join(" ");
  }
  // ARIA label for a gauge meter: "<label> <value><unit>" (value compacted).
  function gaugeAriaLabel(label, value, unit) {
    var v = (typeof value === "number" && isFinite(value)) ? fmtMetric(value) : S.textOf(value);
    var parts = [];
    if (label != null && S.textOf(label) !== "") parts.push(S.textOf(label));
    if (v !== "") parts.push(v + (unit != null ? S.textOf(unit) : ""));
    return parts.join(" ");
  }

  // A column is numeric iff every non-empty cell parses to a finite number.
  function columnsAreNumeric(colCount, rows) {
    var count = colCount;
    // if there is no header, infer width from the widest row.
    if (!count) for (var r0 = 0; r0 < rows.length; r0++) {
      if (rows[r0] && rows[r0].length > count) count = rows[r0].length;
    }
    var numeric = new Array(count);
    for (var c = 0; c < count; c++) numeric[c] = true;
    var sawValue = new Array(count);
    for (var i = 0; i < rows.length; i++) {
      var row = rows[i] || [];
      for (var j = 0; j < count; j++) {
        var cell = row[j];
        if (cell === null || cell === undefined || cell === "") continue;
        sawValue[j] = true;
        if (typeof cell === "boolean" || !isFinite(Number(cell))) numeric[j] = false;
      }
    }
    // a column with no data at all is not numeric (avoid right-aligning an empty column).
    for (var k = 0; k < count; k++) if (!sawValue[k]) numeric[k] = false;
    return numeric;
  }

  // Vertical top->bottom fade gradient (opaque-ish top -> transparent bottom) for
  // chart/metric area fills. `color` is a CSS color (usually "currentColor"). Returns a
  // <defs> holding one linearGradient.
  function vGradient(id, color) {
    var defs = svg("defs");
    var lg = svg("linearGradient");
    lg.setAttribute("id", id);
    lg.setAttribute("x1", "0"); lg.setAttribute("y1", "0");
    lg.setAttribute("x2", "0"); lg.setAttribute("y2", "1");
    var stops = [["0%", ".35"], ["100%", "0"]];
    for (var i = 0; i < stops.length; i++) {
      var st = svg("stop");
      st.setAttribute("offset", stops[i][0]);
      st.setAttribute("stop-color", color);
      st.setAttribute("stop-opacity", stops[i][1]);
      lg.appendChild(st);
    }
    defs.appendChild(lg);
    return defs;
  }

  // Build a metric sparkline SVG (0..W viewBox, area gradient + line + end dot). Color
  // comes from currentColor (the tone class on the metric box).
  function buildSparkline(data) {
    var W = 120, H = 34, P = 3;
    var s = svg("svg");
    s.setAttribute("class", "wui-metric-spark");
    s.setAttribute("viewBox", "0 0 " + W + " " + H);
    s.setAttribute("preserveAspectRatio", "none");
    var min = Math.min.apply(null, data), max = Math.max.apply(null, data);
    var span = (max - min) || 1;
    var innerW = W - 2 * P, innerH = H - 2 * P;
    var stepX = data.length > 1 ? innerW / (data.length - 1) : 0;
    function y(v) { return P + innerH - ((v - min) / span) * innerH; }
    var coords = data.map(function (v, i) {
      return (P + i * stepX).toFixed(2) + "," + y(v).toFixed(2);
    });
    var gid = "wui-spark-grad-" + nextUid();
    s.appendChild(vGradient(gid, "currentColor"));
    var area = svg("polygon");
    area.setAttribute("class", "wui-chart-area");
    area.setAttribute("fill", "url(#" + gid + ")");
    area.setAttribute("points",
      P.toFixed(2) + "," + (P + innerH).toFixed(2) + " " + coords.join(" ") + " " +
      (P + (data.length - 1) * stepX).toFixed(2) + "," + (P + innerH).toFixed(2));
    s.appendChild(area);
    var poly = svg("polyline");
    poly.setAttribute("class", "wui-metric-spark-line");
    poly.setAttribute("points", coords.join(" "));
    s.appendChild(poly);
    var last = data.length - 1;
    var dot = svg("circle");
    dot.setAttribute("class", "wui-metric-spark-dot");
    dot.setAttribute("cx", (P + last * stepX).toFixed(2));
    dot.setAttribute("cy", y(data[last]).toFixed(2));
    dot.setAttribute("r", "2.5");
    s.appendChild(dot);
    return s;
  }

  // Choose a gauge tone from thresholds. Each entry is [cut, tone]; the chosen tone is
  // the one for the HIGHEST cut the value has reached. `cut` is interpreted as a
  // fraction of the min..max span when 0<=cut<=1, else as an absolute value.
  function pickGaugeTone(thresholds, frac, raw, min, max) {
    if (!Array.isArray(thresholds)) return null;
    var span = (max - min) || 1;
    var best = null, bestCut = -Infinity;
    for (var i = 0; i < thresholds.length; i++) {
      var t = thresholds[i]; if (!Array.isArray(t)) continue;
      var cut = Number(t[0]);
      if (!isFinite(cut)) continue;
      var cutFrac = (cut >= 0 && cut <= 1) ? cut : (cut - min) / span;
      var tone = S.enumClass("tone", t[1]);
      if (tone && frac >= cutFrac && cutFrac >= bestCut) { best = tone; bestCut = cutFrac; }
    }
    return best;
  }

  // Infer a metric trend from a delta string when `trend` isn't given: a leading "-"
  // (or "▼"/"down") => down; "+"/nonzero => up; "0"/none => flat.
  function trendFromDelta(delta) {
    if (delta == null) return "flat";
    var s = String(delta).trim();
    if (/^[-−▼]/.test(s) || /down/i.test(s)) return "down";
    if (/^[+▲]/.test(s) || /up/i.test(s)) return "up";
    // a bare nonzero number counts as up; zero/blank as flat.
    var n = parseFloat(s);
    if (isFinite(n)) return n > 0 ? "up" : (n < 0 ? "down" : "flat");
    return "flat";
  }

  // Map a series/index to a CSS color variable. Explicit tone wins (ok/warn/.../accent);
  // otherwise cycle the 8-color ramp --s1..--s8 by index. Returns a `var(--x)` string.
  function seriesColorVar(tone, index) {
    var toneVar = {
      ok: "--ok", warn: "--warn", err: "--crit", crit: "--crit",
      info: "--info", accent: "--accent"
    };
    var t = S.enumClass("tone", tone);
    if (t && toneVar[t]) return "var(" + toneVar[t] + ")";
    return "var(--s" + ((index % 8) + 1) + ")";
  }

  // The placeholder a live widget renders to. mountPanel swaps in the real controller
  // element (canvas/svg) keyed by `id`. The parsed attrs are stashed on the element so
  // the reconciler can feed them to controller.update() without re-parsing.
  //
  // An explicit `id` is the reconciliation key. An id-less widget must also persist, but
  // a fresh uid each render would reset its ring buffer / pan-zoom / rAF; instead it is
  // marked auto-keyed and prepareLive derives a stable key from document-order position
  // among same-type live widgets. Warn once so authors add an explicit id.
  function livePlaceholder(type, attrs) {
    var e = el("div", "wui-live wui-live-" + type);
    e.setAttribute("data-wui-live", type);
    if (attrs && attrs.id != null) {
      e.setAttribute("data-wui-id", String(attrs.id));
    } else {
      e.setAttribute("data-wui-auto", type);   // prepareLive assigns a positional key
      warnOnce("wui-live-noid-" + type,
        "Wui: a <" + type + "> live widget has no `id`; it will persist by document " +
        "position, which is fragile if the layout shifts. Give it an explicit id.");
    }
    e.__wuiAttrs = attrs || {};
    return e;
  }

  // console.warn a message at most once per session, keyed by `key`, so a re-rendering
  // panel doesn't spam.
  var _warnedKeys = {};
  function warnOnce(key, msg) {
    if (_warnedKeys[key]) return;
    _warnedKeys[key] = true;
    if (typeof console !== "undefined" && typeof console.warn === "function") console.warn(msg);
  }

  // ---- render -------------------------------------------------------------
  function renderTree(node) {
    var p = S.parseNode(node);
    if (!p.ok) return errorNode(p.error);
    if (!S.isKnownType(p.type)) return errorNode("unknown widget: " + p.type);
    var w = WIDGETS[p.type];
    try {
      return w(p.attrs, p.children);
    } catch (err) {
      return errorNode(p.type + ": " + (err && err.message ? err.message : "render error"));
    }
  }

  // After (re)mount, auto-scroll any follow logs to the bottom and re-apply table
  // view state (sort order, page window) that the in-place patch reset to model
  // order.
  function applyPostMount(rootEl) {
    var logs = rootEl.querySelectorAll("pre.wui-log[data-wui-follow]");
    for (var i = 0; i < logs.length; i++) {
      // Stick to the bottom only if the operator was already at the bottom (captured in
      // mountPanel before the patch) or on first mount (__wuiStick undefined). If they
      // scrolled up, leave the viewport where it is.
      if (logs[i].__wuiStick !== false) logs[i].scrollTop = logs[i].scrollHeight;
      logs[i].__wuiStick = undefined;
    }
    applyTableViews(rootEl);
    applySplitViews(rootEl);
    applyTreeViews(rootEl);
  }

  // Re-apply user-dragged split ratios stored on persistent .wui-split elements.
  function applySplitViews(rootEl) {
    var splits = rootEl.querySelectorAll(".wui-split[data-wui-split]");
    for (var i = 0; i < splits.length; i++) {
      var sp = splits[i];
      if (typeof sp.__wuiRatio === "number" && isFinite(sp.__wuiRatio)) {
        var paneA = sp.firstChild;
        if (paneA && paneA.style) paneA.style.flexBasis = (S.clamp(sp.__wuiRatio, 0.1, 0.9) * 100).toFixed(2) + "%";
      }
    }
  }

  // Re-apply client-owned tree expand/collapse overrides stored on persistent .wui-tree elements.
  function applyTreeViews(rootEl) {
    var trees = rootEl.querySelectorAll(".wui-tree");
    for (var i = 0; i < trees.length; i++) {
      var tree = trees[i];
      var st = tree.__wuiTreeState;
      if (!st) continue;
      var items = tree.querySelectorAll(".wui-tree-item[data-wui-tree-branch]");
      for (var j = 0; j < items.length; j++) {
        var it = items[j];
        var id = it.getAttribute("data-wui-tree-id");
        if (!Object.prototype.hasOwnProperty.call(st, id)) continue;
        var exp = !!st[id];
        var tog = it.querySelector ? it.querySelector(".wui-tree-toggle") : null;
        if (tog) tog.textContent = exp ? "▾" : "▸";
        for (var k = 0; k < it.childNodes.length; k++) {
          var ch = it.childNodes[k];
          if (ch.getAttribute && ch.getAttribute("data-wui-tree-children") === id) {
            ch.style.display = exp ? "" : "none";
          }
        }
      }
    }
  }

  // ---- copy-to-clipboard (text/code `copy` attr) ---------------------------
  // Presentational; never emits a server event. The button copies its widget's
  // rendered textContent — data that is already in the operator's DOM.

  // The button the text/code renderers append. The click is handled by the
  // delegated listener in mountPanel (doCopy).
  function copyButton() {
    var b = el("button", "wui-copy-btn");
    b.type = "button";
    b.setAttribute("data-wui-copy", "1");
    b.setAttribute("aria-label", "Copy to clipboard");
    b.setAttribute("title", "Copy");
    b.appendChild(txt("copy"));
    return b;
  }

  // The text a copy button copies: the textContent of its widget's content element
  // (the first element sibling that is not the button itself — the text <span> in a
  // copy-wrap, the <code> child in a code block).
  function copySourceText(btn) {
    var parent = btn.parentNode;
    if (!parent) return "";
    for (var i = 0; i < parent.childNodes.length; i++) {
      var c = parent.childNodes[i];
      if (c !== btn && !isText(c)) return c.textContent || "";
    }
    return "";
  }

  // Write `txt` to the clipboard: the async clipboard API when present (secure
  // contexts, incl. localhost), else a transient-textarea execCommand fallback.
  // Returns true if a mechanism accepted the write.
  function writeClipboard(txt) {
    var nav = (typeof navigator !== "undefined") ? navigator : global.navigator;
    if (nav && nav.clipboard && typeof nav.clipboard.writeText === "function") {
      try {
        var res = nav.clipboard.writeText(txt);
        if (res && typeof res.then === "function") res.then(null, function () {});
        return true;
      } catch (e) { /* fall through */ }
    }
    try {
      if (typeof document !== "undefined" && document.body &&
          typeof document.execCommand === "function") {
        var ta = document.createElement("textarea");
        ta.value = txt;
        ta.setAttribute("readonly", "");
        ta.style.position = "fixed";
        ta.style.left = "-9999px";
        document.body.appendChild(ta);
        ta.select();
        var ok = document.execCommand("copy");
        document.body.removeChild(ta);
        return !!ok;
      }
    } catch (e2) { /* no mechanism */ }
    return false;
  }

  // Copy + feedback: flip the button to "copied" briefly. The class/label are
  // presentation-only; the next re-render resets them anyway (patch rebuilds from
  // the target), which is a fine fallback when setTimeout is unavailable.
  function doCopy(btn) {
    if (!writeClipboard(copySourceText(btn))) return;
    btn.classList.add("is-copied");
    btn.textContent = "copied";
    if (typeof setTimeout === "function") {
      setTimeout(function () {
        btn.classList.remove("is-copied");
        btn.textContent = "copy";
      }, 1200);
    }
  }

  // ---- table view state (sort / pagination) --------------------------------
  // Sort order and page number are VIEW state, owned by the browser like scroll
  // position — they never round-trip to the server. The state object lives on the
  // persistent <table> element (__wuiView), so it survives re-renders; the
  // in-place patch resets the DOM to model order/content, and applyTableViews
  // re-applies the view on every mount. Row identity for events rides
  // data-wui-row (the model index), so the visual order never affects payloads.

  function tableViewOf(t) {
    return t.__wuiView || (t.__wuiView = { col: null, dir: 1, page: 0 });
  }

  // All tables in the panel carrying view features or stale view state.
  // Scanning table.wui-table ensures tables transitioning sortable/paged -> off
  // reset their cached __wuiView cleanly on re-render.
  function applyTableViews(rootEl) {
    var tables = rootEl.querySelectorAll("table.wui-table");
    for (var i = 0; i < tables.length; i++) {
      var t = tables[i];
      if (t.getAttribute("data-wui-sortable") || t.getAttribute("data-wui-page-size") || t.__wuiView) {
        applyTableView(t);
      }
    }
  }

  // Direct children of `parent` with tag `tag` (upper-case).
  function childrenByTag(parent, tag) {
    var out = [];
    for (var i = 0; i < parent.childNodes.length; i++) {
      var c = parent.childNodes[i];
      if (!isText(c) && c.tagName === tag) out.push(c);
    }
    return out;
  }

  // The sort key of row `tr` at column `col`: numeric columns compare as numbers
  // (non-parsable cells sort last), other columns as case-folded text.
  function rowSortKey(tr, col, numeric) {
    var tds = childrenByTag(tr, "TD");
    var s = (col < tds.length) ? (tds[col].textContent || "") : "";
    if (numeric) {
      var n = parseFloat(s);
      return isFinite(n) ? n : -Infinity;
    }
    return String(s).toLowerCase();
  }

  // Re-apply one table's view: order the tbody rows (sort column or model order),
  // then window them to the current page and refresh the nav footer.
  function applyTableView(table) {
    var st = tableViewOf(table);
    var theads = childrenByTag(table, "THEAD");
    var tbodys = childrenByTag(table, "TBODY");
    if (!tbodys.length) return;
    var tbody = tbodys[0];
    var rows = childrenByTag(tbody, "TR");
    var ths = theads.length ? childrenByTag(childrenByTag(theads[0], "TR")[0] || { childNodes: [] }, "TH") : [];

    // ---- order ----
    var keyed = [];
    for (var i = 0; i < rows.length; i++) {
      var idx = parseInt(rows[i].getAttribute("data-wui-idx"), 10);
      keyed.push({ tr: rows[i], idx: isFinite(idx) ? idx : i });
    }
    var sortable = !!table.getAttribute("data-wui-sortable");
    if (!sortable) { st.col = null; st.dir = 0; }
    if (st.col != null && st.col < ths.length) {
      var numeric = ths[st.col].classList.contains("wui-num");
      var dir = st.dir < 0 ? -1 : 1;
      for (var k = 0; k < keyed.length; k++) {
        keyed[k].key = rowSortKey(keyed[k].tr, st.col, numeric);
      }
      keyed.sort(function (a, b) {
        if (a.key < b.key) return -dir;
        if (a.key > b.key) return dir;
        return a.idx - b.idx;             // stable tiebreak: model order
      });
    } else {
      keyed.sort(function (a, b) { return a.idx - b.idx; });  // model order
    }
    // Move rows into the computed order (appendChild moves, preserving identity).
    for (var m = 0; m < keyed.length; m++) tbody.appendChild(keyed[m].tr);

    // ---- header indicators ----
    for (var h = 0; h < ths.length; h++) {
      var active = (st.col === h);
      ths[h].classList.toggle("is-sorted-asc", active && st.dir > 0);
      ths[h].classList.toggle("is-sorted-desc", active && st.dir < 0);
      if (active) ths[h].setAttribute("aria-sort", st.dir > 0 ? "ascending" : "descending");
      else if (ths[h].getAttribute("aria-sort") != null) ths[h].removeAttribute("aria-sort");
    }

    // ---- page window ----
    var ps = parseInt(table.getAttribute("data-wui-page-size"), 10) || 0;
    if (ps > 0) {
      var total = keyed.length;
      var pages = Math.max(1, Math.ceil(total / ps));
      if (st.page > pages - 1) st.page = pages - 1;
      if (st.page < 0) st.page = 0;
      var lo = st.page * ps, hi = lo + ps;
      for (var r = 0; r < keyed.length; r++) {
        keyed[r].tr.classList.toggle("is-page-hidden", r < lo || r >= hi);
      }
      var box = table.closest ? table.closest(".wui-table-box") : null;
      if (box) {
        var infos = box.querySelectorAll(".wui-table-pageinfo");
        if (infos.length) {
          var last = Math.min(hi, total);
          infos[0].textContent = total ? (lo + 1) + "-" + last + " of " + total : "0 of 0";
        }
        var btns = box.querySelectorAll("button[data-wui-page]");
        for (var b = 0; b < btns.length; b++) {
          var dirn = btns[b].getAttribute("data-wui-page");
          btns[b].disabled = (dirn === "prev") ? (st.page <= 0) : (st.page >= pages - 1);
        }
      }
    } else {
      st.page = 0;
      for (var r2 = 0; r2 < keyed.length; r2++) {
        keyed[r2].tr.classList.remove("is-page-hidden");
      }
      if (!sortable) delete table.__wuiView;
    }
  }

  // Header click: cycle this column asc -> desc -> off (model order).
  function cycleTableSort(table, col) {
    var st = tableViewOf(table);
    if (st.col !== col) { st.col = col; st.dir = 1; }
    else if (st.dir > 0) { st.dir = -1; }
    else { st.col = null; st.dir = 1; }
    applyTableView(table);
  }

  function prefersReducedMotion() {
    try {
      return typeof matchMedia === "function" &&
             matchMedia("(prefers-reduced-motion: reduce)").matches;
    } catch (e) { return false; }
  }

  // ---- live-widget controllers --------------------------------------------
  // Streaming charts (Canvas + rAF + ring buffer) and pan/zoom graphs must survive the
  // full-tree re-render, so they are stateful controllers keyed by author `id` and
  // reconciled across renders rather than rebuilt each frame.
  //
  // A controller = { el, update(attrs), destroy() }. `el` is the real canvas/svg moved
  // into each render's placeholder position; update(attrs) feeds new data (the rAF loop +
  // ring buffer + zoom persist); destroy() cancels rAF + listeners.

  var LIVE_FACTORY = {
    timeseries: makeTimeseriesController,
    netgraph: makeNetgraphController
  };

  // Can this environment host a live canvas controller? (Feature-detect so the
  // fake-DOM tests, which have no getContext/rAF, degrade gracefully.)
  function canvasCapable() {
    if (typeof document === "undefined" || !document.createElement) return false;
    try {
      var c = document.createElement("canvas");
      return !!(c && typeof c.getContext === "function" && c.getContext("2d"));
    } catch (e) { return false; }
  }

  // renderTree emits a lightweight placeholder for each live widget; reconciliation
  // resolves every placeholder to its persistent controller element (reusing/creating one
  // per id) instead of diffing into it. The reconciler's live integration:
  //
  //   prepareLive(target)         — walk the target subtree (root + descendants), assign a
  //                                 stable positional key to every id-less placeholder,
  //                                 warn on dup ids, and return the placeholder list.
  //                                 Runs before reconcile so each live slot has its id.
  //   resolveLive(ph, ctx)        — for one placeholder: reuse-or-create the controller,
  //                                 feed it attrs, mark the id `seen`, return the element.
  //   resolveLiveMarkers(list,ctx)— phase 2: swap each attached marker for its controller
  //                                 element (steady-state kept elements just get update()).
  //   sweepLive(rootEl, seen)     — destroy controllers whose ids vanished this render.

  // Collect the target's live placeholders (root included — querySelectorAll alone skips
  // the context node), assign positional keys to id-less ones, and warn on duplicate
  // explicit ids. Returns the placeholder list for phase 2.
  function prepareLive(target) {
    var placeholders = Array.prototype.slice.call(target.querySelectorAll("[data-wui-live]"));
    if (livePlaceholderType(target)) placeholders.unshift(target);   // a bare live root
    var autoCounts = {};
    for (var pi = 0; pi < placeholders.length; pi++) {
      var pph = placeholders[pi];
      if (pph.getAttribute("data-wui-id") != null) continue;   // explicit id
      var atype = pph.getAttribute("data-wui-live");
      var ord = autoCounts[atype] || 0; autoCounts[atype] = ord + 1;
      pph.setAttribute("data-wui-id", "__auto-" + atype + "-" + ord);
    }
    var explicitSeen = {};
    for (var xi = 0; xi < placeholders.length; xi++) {
      var xph = placeholders[xi];
      var xattrs = xph.__wuiAttrs || {};
      if (!xattrs || xattrs.id == null) continue;
      var xid = String(xattrs.id);
      if (explicitSeen[xid]) {
        warnOnce("wui-live-dupid-" + xid,
          "Wui: two live widgets share id \"" + xid + "\"; the later one will reuse " +
          "the former's controller. Give each live widget a unique id.");
      }
      explicitSeen[xid] = true;
    }
    return placeholders;
  }

  // Resolve one live placeholder to its persistent controller element: reuse the
  // controller registered under this id when its type matches (feeding it the new attrs),
  // else (re)create it. Marks the id `seen` so sweepLive keeps it. The returned element is
  // never diffed by the generic reconciler, so the controller's canvas/svg and its
  // rAF/ring-buffer/pan-zoom state survive. When no factory is available (not
  // canvas-capable), returns the placeholder itself so the slot is still filled.
  function resolveLive(placeholder, ctx) {
    var registry = ctx.registry;
    var type = placeholder.getAttribute("data-wui-live");
    var id = placeholder.getAttribute("data-wui-id");
    var attrs = placeholder.__wuiAttrs || {};
    ctx.seen[id] = true;
    var ctrl = registry[id];
    if (ctrl && ctrl.__type === type) {
      try { ctrl.update(attrs); } catch (e) { /* keep the panel alive */ }
      return ctrl.el;
    }
    if (ctrl) destroyController(ctrl);
    var factory = LIVE_FACTORY[type];
    ctrl = factory ? safeMakeController(factory, attrs) : null;
    if (ctrl) {
      ctrl.__type = type;
      registry[id] = ctrl;
      try { ctrl.update(attrs); } catch (e2) { /* ignore */ }
      return ctrl.el;
    }
    return placeholder;
  }

  // Phase 2: after the generic diff settles the structure, walk the target's live
  // placeholders (captured before reconcile, stable node references) and make each slot
  // hold its persistent controller element. A placeholder still attached (a marker the
  // diff dropped into a new/changed slot) is swapped for the controller element; one the
  // diff discarded (steady state — the controller element was kept in place) is already
  // mounted and only needs update() (done inside resolveLive). Marks `seen` for every id.
  function resolveLiveMarkers(rootEl, placeholders, live) {
    for (var i = 0; i < placeholders.length; i++) {
      var ph = placeholders[i];
      var elForSlot = resolveLive(ph, live);
      // Only swap when `ph` is an attached marker in the live tree. A discarded
      // placeholder still has a parentNode, but in the detached target tree;
      // rootEl.contains(ph) tells them apart, so a kept controller element is never yanked.
      if (elForSlot !== ph && rootEl.contains && rootEl.contains(ph)) {
        replaceInParent(ph.parentNode, ph, elForSlot);
      }
    }
  }

  // Destroy controllers whose ids were not resolved this render (their widget vanished
  // from the tree) — cancels their rAF and disconnects observers.
  function sweepLive(rootEl, seen) {
    var registry = rootEl.__wuiControllers;
    if (!registry) return;
    for (var key in registry) {
      if (!Object.prototype.hasOwnProperty.call(registry, key)) continue;
      if (!seen[key]) { destroyController(registry[key]); delete registry[key]; }
    }
  }

  // Hand the root's current emit callback to every controller that dispatches events
  // (netgraph node clicks). Called each render so the latest callback is used.
  function wireLiveEmit(rootEl) {
    var reg = rootEl.__wuiControllers;
    if (!reg) return;
    var emit = rootEl.__wuiEmit || function () {};
    for (var k in reg) {
      if (!Object.prototype.hasOwnProperty.call(reg, k)) continue;
      var c = reg[k];
      if (c && typeof c.setEmit === "function") c.setEmit(emit);
    }
  }

  function safeMakeController(factory, attrs) {
    try { return factory(attrs); } catch (e) { return null; }
  }
  function destroyController(ctrl) {
    try { if (ctrl && typeof ctrl.destroy === "function") ctrl.destroy(); } catch (e) { /* ignore */ }
  }
  // Destroy all controllers on a root (full clear; the per-id teardown for vanished
  // widgets is sweepLive, driven by the reconciler each render).
  function destroyAllControllers(rootEl) {
    var reg = rootEl.__wuiControllers;
    if (!reg) return;
    for (var k in reg) if (Object.prototype.hasOwnProperty.call(reg, k)) destroyController(reg[k]);
    rootEl.__wuiControllers = {};
  }

  // ---- timeseries controller ----------------------------------------------
  // Canvas 2D moving multi-series (line + gradient area, round caps) with a time-based
  // rAF scroll; LTTB downsample to ~1pt/px; DOM/SVG overlay for axes, gridlines,
  // crosshair+tooltip, legend, and a right-edge live-value pill; y-autoscale with eased
  // rebasing; per-push leading-dot pulse. Reduced-motion => static discrete updates.
  function makeTimeseriesController(attrs) {
    var host = el("div", "wui-live wui-ts");
    var reduced = prefersReducedMotion();
    var capable = canvasCapable();

    // DOM scaffold: canvas (series) under an SVG overlay (axes/crosshair) + HTML
    // legend/pill/tooltip on top.
    var canvas = capable ? document.createElement("canvas") : el("div");
    if (capable) canvas.className = "wui-ts-canvas";
    var overlay = svg("svg"); overlay.setAttribute("class", "wui-ts-overlay");
    var legend = el("div", "wui-ts-legend");
    host.appendChild(canvas);
    host.appendChild(overlay);
    host.appendChild(legend);

    var state = {
      W: 600, H: 160, dpr: 1,
      series: [],           // [{name,color,area,ring}]
      window: 60, interval: 250,
      xnow: 0, xstep: 1, xunit: "",
      ymin: null, ymax: null,      // author-forced bounds (null = auto)
      grid: true,
      lastPush: 0,
      // y-scale easing state
      curMin: 0, curMax: 1, tgtMin: 0, tgtMax: 1, scaleT: 1,
      // The rAF loop parks when settled (scroll caught up + y-scale settled + no hover) and
      // pauses while the host is offscreen. Visibility is read live from offsetParent +
      // document.hidden; the IntersectionObserver only re-kicks the parked loop when the
      // host scrolls back into view.
      raf: 0, hover: null, destroyed: false,
      io: null, ro: null
    };

    var ctx = capable ? canvas.getContext("2d") : null;
    var pill = null;    // right-edge live value pill for the first series

    function setSize() {
      var rect = host.getBoundingClientRect ? host.getBoundingClientRect() : { width: state.W, height: state.H };
      var w = Math.max(120, Math.round(rect.width || state.W));
      var h = state.H;
      state.W = w;
      state.dpr = (typeof devicePixelRatio === "number" && devicePixelRatio > 0) ? devicePixelRatio : 1;
      if (capable) {
        canvas.width = Math.round(w * state.dpr);
        canvas.height = Math.round(h * state.dpr);
        canvas.style.width = w + "px";
        canvas.style.height = h + "px";
      }
      overlay.setAttribute("viewBox", "0 0 " + w + " " + h);
      overlay.setAttribute("width", w); overlay.setAttribute("height", h);
    }

    // plot rect (leaves a left gutter for y labels, small right gutter for the pill).
    function plot() {
      return { x: 34, y: 8, w: state.W - 34 - 8, h: state.H - 8 - 18 };
    }

    function update(a) {
      a = a || {};
      state.H = (typeof a.height === "number" && a.height > 0) ? a.height : 160;
      host.style.height = state.H + "px";
      state.window = (typeof a.window === "number" && a.window > 1) ? Math.round(a.window) : 60;
      state.interval = (typeof a.interval === "number" && a.interval > 0) ? a.interval : 250;
      state.xnow = num(a.xnow, state.xnow);
      state.xstep = num(a.xstep, 1) || 1;
      state.xunit = a.xunit != null ? String(a.xunit) : "";
      state.ymin = (typeof a.ymin === "number") ? a.ymin : null;
      state.ymax = (typeof a.ymax === "number") ? a.ymax : null;
      state.grid = a.grid !== false;

      var incoming = Array.isArray(a.series) ? a.series.slice(0, 5) : [];
      // reconcile series by position: keep ring buffers where the slot persists.
      var next = [];
      for (var i = 0; i < incoming.length; i++) {
        var sIn = incoming[i] || {};
        var data = (Array.isArray(sIn.data) ? sIn.data : []).map(Number).filter(isFinite);
        var prev = state.series[i];
        var ring = (prev && prev.ring) ? prev.ring : new S.RingBuffer(state.window + 2);
        if (ring.cap !== state.window + 2) ring = new S.RingBuffer(state.window + 2);
        ring.setFrom(data);
        var rawColor = (typeof sIn.color === "string" &&
          /^#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/.test(sIn.color))
          ? sIn.color : seriesColorVar(sIn.tone, i);
        next.push({
          name: sIn.name != null ? String(sIn.name) : ("s" + (i + 1)),
          color: rawColor,
          area: !!sIn.area,
          ring: ring
        });
      }
      state.series = next;
      state.lastPush = now();
      // recompute the target y-scale from the current window.
      rescale(true);
      setSize();
      buildLegend();
      if (!capable) { renderStaticFallback(); return; }
      if (reduced) { if (isVisible()) draw(1); return; } // static discrete update, no tween
      // new data unsettles the scroll tween + y-scale; re-kick the loop (a no-op if it is
      // already running or the host is offscreen).
      kick();
    }

    // Is the host on-screen right now? offsetParent === null covers a display:none ancestor
    // (an inactive tab) and detached nodes; document.hidden covers a backgrounded tab. Live
    // gate, no cached flag to go stale on an async observer callback.
    function isVisible() {
      if (typeof document !== "undefined" && document.hidden) return false;
      if (typeof host.offsetParent !== "undefined") return host.offsetParent !== null;
      return true; // fake DOM / SVG hosts have no offsetParent — treat as visible
    }

    // Has everything come to rest? Park the loop once the scroll tween is caught up
    // (t >= 1), the y-scale easing has settled, and no crosshair is shown.
    function settled(scrollT) {
      return scrollT >= 1 && state.scaleT >= 1 && !state.hover;
    }

    // Start (or re-arm) the rAF loop unless parked-and-settled or offscreen. Called on new
    // data, hover/pointer move, and resize/visibility resume.
    function kick() {
      if (state.destroyed || !ctx) return;
      if (!isVisible()) return;            // don't burn frames while hidden
      if (state.raf) return;               // already looping
      if (typeof requestAnimationFrame !== "function") { draw(1); return; }
      state.raf = requestAnimationFrame(tick);
    }

    function now() {
      return (typeof performance !== "undefined" && performance.now) ? performance.now() : Date.now();
    }

    // gather min/max across all series' windows; snap to a nice scale (+8% headroom).
    function rescale(force) {
      var lo = Infinity, hi = -Infinity;
      for (var i = 0; i < state.series.length; i++) {
        var arr = state.series[i].ring.toArray();
        for (var j = 0; j < arr.length; j++) {
          if (arr[j] < lo) lo = arr[j];
          if (arr[j] > hi) hi = arr[j];
        }
      }
      if (!isFinite(lo)) { lo = 0; hi = 1; }
      if (state.ymin != null) lo = state.ymin;
      if (state.ymax != null) hi = state.ymax;
      // +8% headroom on any auto edge; author-forced edges get no padding.
      var pad = (hi - lo) * 0.08 || Math.abs(hi) * 0.08 || 1;
      var ns = S.niceScale(lo, hi + (state.ymax != null ? 0 : pad), 4);
      var nMin = state.ymin != null ? state.ymin : ns.min;
      var nMax = state.ymax != null ? state.ymax : ns.max;
      state.ticks = ns.ticks;
      // only rebase when data exits range or underfills >40%.
      var span = state.curMax - state.curMin || 1;
      var used = (hi - lo) / span;
      var exits = hi > state.curMax || lo < state.curMin;
      if (force || exits || used < 0.6) {
        state.tgtMin = nMin; state.tgtMax = nMax;
        if (force) { state.curMin = nMin; state.curMax = nMax; state.scaleT = 1; }
        else state.scaleT = 0;
      }
    }

    function easedScale() {
      if (state.scaleT >= 1) { state.curMin = state.tgtMin; state.curMax = state.tgtMax; return; }
      state.scaleT = Math.min(1, state.scaleT + 0.06);
      var e = 1 - Math.pow(1 - state.scaleT, 3);
      state.curMin = state.curMin + (state.tgtMin - state.curMin) * e;
      state.curMax = state.curMax + (state.tgtMax - state.curMax) * e;
    }

    function draw(scrollT) {
      if (!ctx) return;
      var p = plot();
      var dpr = state.dpr;
      easedScale();
      var yMin = state.curMin, yMax = state.curMax, ySpan = (yMax - yMin) || 1;

      ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      ctx.clearRect(0, 0, state.W, state.H);

      // pixels-per-step and the scroll offset (linear, time-based).
      var win = state.window;
      var pxPerStep = p.w / win;
      var shift = scrollT * pxPerStep;

      // clip to the plot rect so the line exits cleanly at the left edge.
      ctx.save();
      ctx.beginPath();
      ctx.rect(p.x, p.y, p.w, p.h);
      ctx.clip();

      function xFor(i, n) {
        // newest sample at the right edge; scroll shifts everything left by `shift`.
        var idxFromRight = (n - 1) - i;
        return p.x + p.w - idxFromRight * pxPerStep - shift;
      }
      function yFor(v) { return p.y + p.h - ((v - yMin) / ySpan) * p.h; }

      for (var s = 0; s < state.series.length; s++) {
        var ser = state.series[s];
        var arr = ser.ring.toArray();
        var n = arr.length;
        if (n < 2) continue;
        var color = resolveColor(ser.color);

        // pixel points, LTTB-downsampled to ~1pt/px when dense.
        var xs = new Array(n), ys = new Array(n);
        for (var i = 0; i < n; i++) { xs[i] = xFor(i, n); ys[i] = arr[i]; }
        var pts;
        if (n > p.w) {
          pts = S.lttb(xs, ys, Math.max(2, Math.round(p.w)));
        } else {
          pts = new Array(n);
          for (var q = 0; q < n; q++) pts[q] = [xs[q], ys[q]];
        }

        // area fill
        if (ser.area) {
          var grad = ctx.createLinearGradient(0, p.y, 0, p.y + p.h);
          grad.addColorStop(0, withAlpha(color, 0.32));
          grad.addColorStop(1, withAlpha(color, 0));
          ctx.beginPath();
          ctx.moveTo(pts[0][0], p.y + p.h);
          for (var f = 0; f < pts.length; f++) ctx.lineTo(pts[f][0], yFor(pts[f][1]));
          ctx.lineTo(pts[pts.length - 1][0], p.y + p.h);
          ctx.closePath();
          ctx.fillStyle = grad;
          ctx.fill();
        }

        // line
        ctx.beginPath();
        ctx.moveTo(pts[0][0], yFor(pts[0][1]));
        for (var g = 1; g < pts.length; g++) ctx.lineTo(pts[g][0], yFor(pts[g][1]));
        ctx.lineWidth = 1.75;
        ctx.strokeStyle = color;
        ctx.lineJoin = "round"; ctx.lineCap = "round";
        ctx.stroke();

        // leading dot pulse (once per push, size 2->3.5 over the push window).
        var lead = arr[n - 1];
        var lx = xFor(n - 1, n), ly = yFor(lead);
        var pulse = reduced ? 0 : (1 - Math.min(1, scrollT));   // strongest right after push
        var rad = 2 + 1.5 * pulse;
        ctx.beginPath();
        ctx.arc(lx, ly, rad, 0, Math.PI * 2);
        ctx.fillStyle = color;
        if (pulse > 0.01) { ctx.shadowColor = color; ctx.shadowBlur = 8 * pulse; }
        ctx.fill();
        ctx.shadowBlur = 0;
      }
      ctx.restore();

      drawOverlay(p, yMin, yMax);
      updatePill(p, yMin, yMax);
    }

    // SVG overlay: gridlines + y tick labels + x time-ticks (crisp text).
    function drawOverlay(p, yMin, yMax) {
      while (overlay.firstChild) overlay.removeChild(overlay.firstChild);
      var ySpan = (yMax - yMin) || 1;
      var ticks = state.ticks || [];
      for (var i = 0; i < ticks.length; i++) {
        var gy = p.y + p.h - ((ticks[i] - yMin) / ySpan) * p.h;
        if (gy < p.y - 0.5 || gy > p.y + p.h + 0.5) continue;
        if (state.grid) {
          var gl = svg("line");
          gl.setAttribute("class", "wui-ts-grid");
          gl.setAttribute("x1", p.x); gl.setAttribute("y1", gy.toFixed(1));
          gl.setAttribute("x2", p.x + p.w); gl.setAttribute("y2", gy.toFixed(1));
          overlay.appendChild(gl);
        }
        var lbl = svg("text");
        lbl.setAttribute("class", "wui-ts-axis-label");
        lbl.setAttribute("x", (p.x - 5)); lbl.setAttribute("y", (gy + 3).toFixed(1));
        lbl.setAttribute("text-anchor", "end");
        setText(lbl, fmtTick(ticks[i]));
        overlay.appendChild(lbl);
      }
      // x time-ticks: relative offsets from the right edge (= now), e.g. "-60s" … "now",
      // derived from window/xstep/xunit. Absolute xnow is in the crosshair tooltip, so the
      // axis stays legible even when xnow is large.
      var win = state.window, xcount = 4;
      for (var t = 0; t <= xcount; t++) {
        var frac = t / xcount;
        var xx = p.x + frac * p.w;
        var stepsBack = Math.round((1 - frac) * (win - 1));
        var offset = stepsBack * state.xstep;
        var xt = svg("text");
        xt.setAttribute("class", "wui-ts-xtick");
        xt.setAttribute("x", xx.toFixed(1)); xt.setAttribute("y", (p.y + p.h + 13).toFixed(1));
        xt.setAttribute("text-anchor", t === 0 ? "start" : (t === xcount ? "end" : "middle"));
        setText(xt, (stepsBack === 0 ? "now" : "-" + fmtTick(offset) + state.xunit));
        overlay.appendChild(xt);
      }
      // crosshair + tooltip on hover.
      if (state.hover) drawCrosshair(p, yMin, yMax);
    }

    function drawCrosshair(p, yMin, yMax) {
      var mx = state.hover.x;
      if (mx < p.x || mx > p.x + p.w) return;
      var line = svg("line");
      line.setAttribute("class", "wui-ts-crosshair");
      line.setAttribute("x1", mx.toFixed(1)); line.setAttribute("y1", p.y);
      line.setAttribute("x2", mx.toFixed(1)); line.setAttribute("y2", p.y + p.h);
      overlay.appendChild(line);
      // nearest sample index from the right edge.
      var pxPerStep = p.w / state.window;
      var idxFromRight = Math.round((p.x + p.w - mx) / pxPerStep);
      renderTooltip(p, idxFromRight, yMin, yMax, mx);
    }

    function renderTooltip(p, idxFromRight, yMin, yMax, mx) {
      if (tooltip) { host.removeChild(tooltip); tooltip = null; }
      tooltip = el("div", "wui-ts-tooltip");
      var any = false;
      for (var s = 0; s < state.series.length; s++) {
        var arr = state.series[s].ring.toArray();
        var idx = arr.length - 1 - idxFromRight;
        if (idx < 0 || idx >= arr.length) continue;
        any = true;
        var row = el("div", "wui-ts-tooltip-row");
        var sw = el("span", "wui-ts-tooltip-sw");
        sw.style.backgroundColor = state.series[s].color;
        row.appendChild(sw);
        row.appendChild(setText(el("span", "wui-ts-tooltip-name"), state.series[s].name));
        row.appendChild(setText(el("span", "wui-ts-tooltip-val"), fmtMetric(arr[idx])));
        tooltip.appendChild(row);
      }
      if (!any) { tooltip = null; return; }
      tooltip.style.left = mx + "px";
      tooltip.style.top = (p.y + 4) + "px";
      host.appendChild(tooltip);
    }
    var tooltip = null;

    // right-edge live-value pill for the first series.
    function updatePill(p, yMin, yMax) {
      if (!state.series.length) { if (pill) { host.removeChild(pill); pill = null; } return; }
      var ser = state.series[0];
      var arr = ser.ring.toArray();
      if (!arr.length) return;
      var v = arr[arr.length - 1];
      var ySpan = (yMax - yMin) || 1;
      var py = p.y + p.h - ((v - yMin) / ySpan) * p.h;
      if (!pill) { pill = el("div", "wui-ts-pill"); host.appendChild(pill); }
      pill.style.backgroundColor = ser.color;
      pill.style.top = S.clamp(py, p.y + 6, p.y + p.h - 6) + "px";
      pill.textContent = fmtMetric(v);
    }

    function buildLegend() {
      while (legend.firstChild) legend.removeChild(legend.firstChild);
      for (var s = 0; s < state.series.length; s++) {
        var ser = state.series[s];
        var item = el("div", "wui-ts-legend-item");
        var sw = el("span", "wui-ts-legend-sw");
        sw.style.backgroundColor = ser.color; sw.style.color = ser.color;
        item.appendChild(sw);
        item.appendChild(setText(el("span", "wui-ts-legend-name"), ser.name));
        var arr = ser.ring.toArray();
        item.appendChild(setText(el("span", "wui-ts-legend-val"),
          arr.length ? fmtMetric(arr[arr.length - 1]) : "–"));
        legend.appendChild(item);
      }
    }

    // static fallback (no canvas): show the latest values as text.
    function renderStaticFallback() {
      var box = el("div", "wui-ts-empty");
      var parts = state.series.map(function (ser) {
        var arr = ser.ring.toArray();
        return ser.name + " " + (arr.length ? fmtMetric(arr[arr.length - 1]) : "–");
      });
      box.appendChild(txt(parts.join("   ") || "no data"));
      // clear any prior fallback then append.
      var old = host.querySelector ? host.querySelector(".wui-ts-empty") : null;
      if (old) host.removeChild(old);
      host.appendChild(box);
    }

    function tick() {
      state.raf = 0;                        // this frame is now spending itself
      if (state.destroyed) return;
      // pause while offscreen: draw nothing, schedule nothing. The IntersectionObserver /
      // visibilitychange handler re-kicks on reveal.
      if (!isVisible()) return;
      var t = state.interval > 0 ? Math.min((now() - state.lastPush) / state.interval, 1) : 1;
      draw(t);
      buildLegend();
      // park once settled: the final frame is drawn (above), then stop scheduling.
      // update()/hover/resize/visibility re-arm the loop via kick().
      if (settled(t)) return;
      state.raf = requestAnimationFrame(tick);
    }

    // hover wiring: a pointer over the host maps to plot coords. Pointer Events cover
    // mouse + touch + pen (touch-action:none is set in CSS). A hovering crosshair keeps the
    // loop alive (settled() returns false while state.hover is set).
    function onMove(ev) {
      var rect = host.getBoundingClientRect();
      state.hover = { x: ev.clientX - rect.left, y: ev.clientY - rect.top };
      if (reduced || !capable) drawOverlayOnly();
      else kick();                          // resume so the crosshair renders/tracks
    }
    function onLeave() {
      state.hover = null;
      if (tooltip) { host.removeChild(tooltip); tooltip = null; }
      if (reduced || !capable) drawOverlayOnly();
      else kick();                          // one more frame to clear the crosshair, then park
    }
    function drawOverlayOnly() { drawOverlay(plot(), state.curMin, state.curMax); }
    if (host.addEventListener) {
      host.addEventListener("pointermove", onMove);
      host.addEventListener("pointerleave", onLeave);
    }

    // Re-measure on a size change (a tab reveal widens the host from 0), and observe
    // visibility to pause offscreen and resume (re-measuring) on reveal. Both are
    // feature-detected, so the fake-DOM tests skip them.
    function onResize() { setSize(); kick(); }
    if (typeof ResizeObserver === "function") {
      try { state.ro = new ResizeObserver(onResize); state.ro.observe(host); } catch (e) { state.ro = null; }
    }
    if (typeof IntersectionObserver === "function") {
      try {
        state.io = new IntersectionObserver(function (entries) {
          var vis = false;
          for (var i = 0; i < entries.length; i++) if (entries[i].isIntersecting) vis = true;
          // resume when the host reveals: re-measure (width may have changed while hidden)
          // then re-arm the loop. kick() re-checks isVisible(), so a spurious
          // not-intersecting entry is harmless.
          if (vis) { setSize(); kick(); }
        });
        state.io.observe(host);
      } catch (e) { state.io = null; }
    }
    // Document-level tab-away/back: a hidden document parks the loop (tick() returns early);
    // returning to the tab re-kicks it.
    function onVisibility() {
      if (typeof document === "undefined") return;
      if (document.hidden) return;          // parking happens naturally (tick returns)
      kick();
    }
    if (typeof document !== "undefined" && document.addEventListener) {
      document.addEventListener("visibilitychange", onVisibility);
    }

    return {
      el: host,
      update: update,
      destroy: function () {
        state.destroyed = true;
        if (state.raf && typeof cancelAnimationFrame === "function") cancelAnimationFrame(state.raf);
        state.raf = 0;
        // tear down the observers so a destroyed controller stops observing.
        if (state.io) { try { state.io.disconnect(); } catch (e) {} state.io = null; }
        if (state.ro) { try { state.ro.disconnect(); } catch (e) {} state.ro = null; }
        if (typeof document !== "undefined" && document.removeEventListener) {
          document.removeEventListener("visibilitychange", onVisibility);
        }
        if (host.removeEventListener) {
          host.removeEventListener("pointermove", onMove);
          host.removeEventListener("pointerleave", onLeave);
        }
      }
    };
  }

  // Resolve a CSS var()/color to an actual color string via a probe element, since the
  // canvas can't read `var(--x)`. Falls back to a default color.
  var _colorProbe = null;
  function resolveColor(css) {
    if (!css) return "#4aa8ff";
    if (css.charAt(0) === "#" || /^rgb|^oklch|^hsl/.test(css)) return css;
    if (typeof document === "undefined" || !document.createElement) return "#4aa8ff";
    try {
      if (!_colorProbe) {
        _colorProbe = document.createElement("span");
        _colorProbe.style.display = "none";
        if (document.body) document.body.appendChild(_colorProbe);
      }
      _colorProbe.style.color = "";
      _colorProbe.style.color = css;
      var got = (typeof getComputedStyle === "function") ? getComputedStyle(_colorProbe).color : "";
      return got || "#4aa8ff";
    } catch (e) { return "#4aa8ff"; }
  }
  // apply an alpha to an rgb()/rgba()/hex color for canvas gradient stops.
  function withAlpha(color, alpha) {
    var m = /^rgba?\(([^)]+)\)/.exec(color);
    if (m) {
      var parts = m[1].split(",").map(function (x) { return x.trim(); });
      return "rgba(" + parts[0] + "," + parts[1] + "," + parts[2] + "," + alpha + ")";
    }
    if (color.charAt(0) === "#") {
      var hex = color.slice(1);
      if (hex.length === 3) hex = hex[0] + hex[0] + hex[1] + hex[1] + hex[2] + hex[2];
      var r = parseInt(hex.slice(0, 2), 16), g = parseInt(hex.slice(2, 4), 16), b = parseInt(hex.slice(4, 6), 16);
      return "rgba(" + r + "," + g + "," + b + "," + alpha + ")";
    }
    return color; // oklch etc.: let the browser handle it
  }

  // ---- netgraph controller -------------------------------------------------
  // SVG <g transform> pan (drag bg) + cursor-anchored wheel zoom; radial-by-BFS-depth
  // layout (default) or a Fruchterman-Reingold force layout; edges counter-scale stroke
  // (1/s); status-colored node circles + labels (above a zoom threshold / on hover); node
  // drag; node click -> {on, value:{node:id}}; hover highlights node+edges. Pan/zoom
  // persists across renders.
  function makeNetgraphController(attrs) {
    var host = el("div", "wui-live wui-netgraph");
    var s = svg("svg"); s.setAttribute("class", "wui-netgraph-svg");
    var viewport = svg("g");           // the pan/zoom transform group
    var edgeLayer = svg("g");
    var nodeLayer = svg("g");
    viewport.appendChild(edgeLayer);
    viewport.appendChild(nodeLayer);
    s.appendChild(viewport);
    host.appendChild(s);
    var hint = el("div", "wui-netgraph-hint");
    hint.appendChild(txt("drag to pan · scroll to zoom"));
    host.appendChild(hint);

    var st = {
      W: 600, H: 300, on: null,
      nodes: [], edges: [], layoutName: "radial",
      pos: [], index: {},
      tf: { tx: 0, ty: 0, s: 1 },
      inited: false, hoverId: null,
      minS: 0.3, maxS: 4, labelZoom: 0.85,
      onEvent: null, userInteracted: false,
      drag: null, panning: false, raf: 0, destroyed: false, pointerId: null
    };

    function setSize() {
      var rect = host.getBoundingClientRect ? host.getBoundingClientRect() : { width: st.W };
      st.W = Math.max(160, Math.round(rect.width || st.W));
      s.setAttribute("viewBox", "0 0 " + st.W + " " + st.H);
      s.setAttribute("width", st.W); s.setAttribute("height", st.H);
      host.style.height = st.H + "px";
    }

    function update(a) {
      a = a || {};
      st.H = (typeof a.height === "number" && a.height > 0) ? a.height : 300;
      st.on = a.on != null ? String(a.on) : null;
      var layout = S.enumClass("layout", a.layout) === a.layout ? a.layout : "radial";
      var nodes = Array.isArray(a.nodes) ? a.nodes : [];
      var edges = Array.isArray(a.edges) ? a.edges.filter(Array.isArray) : [];
      st.nodes = nodes; st.edges = edges; st.layoutName = layout;
      setSize();

      var g = S.buildAdjacency(nodes, edges);
      st.index = g.index;

      // (re)compute layout only when the topology or layout changed (keeps pan/zoom and
      // any dragged positions stable across data-only re-renders).
      var sig = layoutSignature(nodes, edges, layout);
      if (sig !== st.__sig || st.pos.length !== nodes.length) {
        st.__sig = sig;
        computeLayout();
        // fit the fresh layout into the viewport until the operator pans/zooms; after that
        // leave their chosen view alone. Keeps the graph centered across topology/data
        // updates and viewport resizes.
        if (!st.userInteracted) { fitView(); st.inited = true; }
        // defer one more fit to catch the real measured width after first layout (the
        // initial getBoundingClientRect can precede final layout in some browsers).
        if (!st.inited || st.__needRefit == null) scheduleRefit();
      } else {
        // topology unchanged: honor explicit fixed coords if provided, else keep positions.
        for (var i = 0; i < nodes.length; i++) {
          if (typeof nodes[i].x === "number" && typeof nodes[i].y === "number") {
            st.pos[i] = { x: nodes[i].x, y: nodes[i].y };
          }
        }
      }
      render();
    }

    function layoutSignature(nodes, edges, layout) {
      var ids = nodes.map(function (n, i) { return n && n.id != null ? String(n.id) : String(i); });
      var es = edges.map(function (e) { return String(e[0]) + ">" + String(e[1]); });
      return layout + "|" + ids.join(",") + "|" + es.join(",");
    }

    function computeLayout() {
      var cx = st.W / 2, cy = st.H / 2;
      var nodes = st.nodes;
      if (st.layoutName === "fixed") {
        st.pos = nodes.map(function (n, i) {
          return { x: typeof n.x === "number" ? n.x : cx, y: typeof n.y === "number" ? n.y : cy };
        });
      } else if (st.layoutName === "ring") {
        st.pos = S.ringLayout(nodes, { cx: cx, cy: cy, ringStep: 70 });
      } else if (st.layoutName === "force") {
        // seed on a ring, then relax with a cooling schedule.
        st.pos = S.ringLayout(nodes, { cx: cx, cy: cy, ringStep: 70 });
        var k = Math.sqrt((st.W * st.H) / Math.max(1, nodes.length));
        var temp = st.W / 8;
        for (var it = 0; it < 120; it++) {
          S.forceStep(st.pos, st.edges, st.index, { area: st.W * st.H, k: k, temp: temp });
          temp *= 0.96;
        }
        // recenter the relaxed graph in the viewport.
        recenter(cx, cy);
      } else {
        st.pos = S.radialLayout(nodes, st.edges, { cx: cx, cy: cy, ringStep: 80 });
      }
    }

    function recenter(cx, cy) {
      if (!st.pos.length) return;
      var minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity;
      for (var i = 0; i < st.pos.length; i++) {
        minX = Math.min(minX, st.pos[i].x); maxX = Math.max(maxX, st.pos[i].x);
        minY = Math.min(minY, st.pos[i].y); maxY = Math.max(maxY, st.pos[i].y);
      }
      var dx = cx - (minX + maxX) / 2, dy = cy - (minY + maxY) / 2;
      for (var j = 0; j < st.pos.length; j++) { st.pos[j].x += dx; st.pos[j].y += dy; }
    }

    // fit the current layout into the viewport with a margin (sets initial transform).
    function fitView() {
      if (!st.pos.length) { st.tf = { tx: 0, ty: 0, s: 1 }; return; }
      var minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity;
      for (var i = 0; i < st.pos.length; i++) {
        minX = Math.min(minX, st.pos[i].x); maxX = Math.max(maxX, st.pos[i].x);
        minY = Math.min(minY, st.pos[i].y); maxY = Math.max(maxY, st.pos[i].y);
      }
      var w = (maxX - minX) || 1, h = (maxY - minY) || 1;
      // margin so overhanging node labels don't clip, and cap the fit below maxS so a
      // small graph isn't blown up huge.
      var margin = 56;
      var scale = Math.min((st.W - margin * 2) / w, (st.H - margin * 2) / h, 1.6);
      if (!isFinite(scale) || scale <= 0) scale = 1;
      scale = S.clamp(scale, st.minS, st.maxS);
      st.tf.s = scale;
      st.tf.tx = st.W / 2 - ((minX + maxX) / 2) * scale;
      st.tf.ty = st.H / 2 - ((minY + maxY) / 2) * scale;
    }

    function applyTransform() {
      viewport.setAttribute("transform",
        "translate(" + st.tf.tx.toFixed(2) + " " + st.tf.ty.toFixed(2) + ") scale(" + st.tf.s.toFixed(4) + ")");
      // counter-scale edge strokes + labels so they stay crisp regardless of zoom.
      var sw = (1.4 / st.tf.s).toFixed(3);
      var edges = edgeLayer.childNodes;
      for (var i = 0; i < edges.length; i++) edges[i].setAttribute("stroke-width", sw);
      var showLabels = st.tf.s >= st.labelZoom;
      var labels = nodeLayer.querySelectorAll ? nodeLayer.querySelectorAll(".wui-net-label") : [];
      for (var j = 0; j < labels.length; j++) {
        var lid = labels[j].getAttribute("data-node");
        var vis = showLabels || lid === st.hoverId;
        labels[j].setAttribute("visibility", vis ? "visible" : "hidden");
        labels[j].setAttribute("transform", "scale(" + (1 / st.tf.s).toFixed(4) + ")");
      }
    }

    function render() {
      while (edgeLayer.firstChild) edgeLayer.removeChild(edgeLayer.firstChild);
      while (nodeLayer.firstChild) nodeLayer.removeChild(nodeLayer.firstChild);

      // edges
      for (var e = 0; e < st.edges.length; e++) {
        var edge = st.edges[e];
        var ai = st.index[String(edge[0])], bi = st.index[String(edge[1])];
        if (ai == null || bi == null) continue;
        var ln = svg("line");
        ln.setAttribute("class", "wui-net-edge");
        ln.setAttribute("data-a", String(edge[0])); ln.setAttribute("data-b", String(edge[1]));
        ln.setAttribute("x1", st.pos[ai].x.toFixed(2)); ln.setAttribute("y1", st.pos[ai].y.toFixed(2));
        ln.setAttribute("x2", st.pos[bi].x.toFixed(2)); ln.setAttribute("y2", st.pos[bi].y.toFixed(2));
        var w = Number(edge[2]);
        if (isFinite(w) && w > 0) ln.setAttribute("stroke-opacity", S.clamp(0.3 + w * 0.15, 0.3, 1).toFixed(2));
        edgeLayer.appendChild(ln);
      }
      // nodes
      for (var i = 0; i < st.nodes.length; i++) {
        var nd = st.nodes[i] || {};
        var id = nd.id != null ? String(nd.id) : String(i);
        var gEl = svg("g");
        gEl.setAttribute("class", "wui-net-node");
        gEl.setAttribute("data-node", id);
        gEl.setAttribute("transform", "translate(" + st.pos[i].x.toFixed(2) + " " + st.pos[i].y.toFixed(2) + ")");
        gEl.setAttribute("tabindex", "0");
        gEl.setAttribute("role", "button");
        // Name the focusable node for screen readers. The label (or id fallback) via
        // S.textOf is a plain string, safe for setAttribute (never markup).
        gEl.setAttribute("aria-label", S.textOf(nd.label != null ? nd.label : id));
        var r = (typeof nd.size === "number" && nd.size > 0) ? nd.size / 2 : 8;
        var circle = svg("circle");
        circle.setAttribute("class", "wui-net-node-circle");
        addEnumClass(circle, "wui-net-node-tone", "tone", nd.tone);
        circle.setAttribute("r", r.toFixed(2));
        gEl.appendChild(circle);
        if (nd.label != null) {
          var label = svg("text");
          label.setAttribute("class", "wui-net-label");
          label.setAttribute("data-node", id);
          label.setAttribute("y", (-r - 5).toFixed(1));
          setText(label, nd.label);
          gEl.appendChild(label);
        }
        nodeLayer.appendChild(gEl);
      }
      applyTransform();
      applyHoverStyles();
    }

    // Defer a re-fit to the next frame so the final measured width is used (the first
    // getBoundingClientRect can precede layout). No-op once the operator interacts, or when
    // rAF is unavailable. Marks __needRefit so it runs once.
    function scheduleRefit() {
      st.__needRefit = true;
      if (typeof requestAnimationFrame !== "function") return;
      requestAnimationFrame(function () {
        if (st.destroyed || st.userInteracted || !st.__needRefit) return;
        st.__needRefit = false;
        var prevW = st.W;
        setSize();
        fitView();
        applyTransform();
        // if the width materially changed, the layout centering also shifts — redraw.
        if (Math.abs(prevW - st.W) > 1) render();
      });
    }

    // ---- interaction ----
    function clientToLocal(ev) {
      var rect = s.getBoundingClientRect();
      return { x: ev.clientX - rect.left, y: ev.clientY - rect.top };
    }
    function onWheel(ev) {
      if (ev.preventDefault) ev.preventDefault();
      st.userInteracted = true;
      var m = clientToLocal(ev);
      var factor = ev.deltaY < 0 ? 1.12 : 1 / 1.12;
      st.tf = S.zoomAt(st.tf, factor, m.x, m.y, st.minS, st.maxS);
      applyTransform();
    }
    // Pointer Events (mouse + touch + pen). setPointerCapture routes move/up back to the
    // SVG even when the pointer leaves it mid-drag, so no window-level listeners are needed.
    // touch-action:none is set in CSS.
    function onDown(ev) {
      st.userInteracted = true;
      var target = ev.target;
      var nodeEl = target && target.closest ? target.closest(".wui-net-node") : null;
      var m = clientToLocal(ev);
      if (nodeEl) {
        var id = nodeEl.getAttribute("data-node");
        var idx = st.index[id];
        st.drag = { id: id, idx: idx, moved: false,
                    startX: m.x, startY: m.y,
                    ox: st.pos[idx].x, oy: st.pos[idx].y };
      } else {
        st.panning = true;
        s.classList.add("is-panning");
        st.drag = { pan: true, startX: m.x, startY: m.y, otx: st.tf.tx, oty: st.tf.ty };
      }
      st.pointerId = (ev.pointerId != null) ? ev.pointerId : null;
      if (st.pointerId != null && typeof s.setPointerCapture === "function") {
        try { s.setPointerCapture(st.pointerId); } catch (e) { /* ignore */ }
      }
    }
    function onMove(ev) {
      if (!st.drag) return;
      var rect = s.getBoundingClientRect();
      var m = { x: ev.clientX - rect.left, y: ev.clientY - rect.top };
      if (st.drag.pan) {
        st.tf.tx = st.drag.otx + (m.x - st.drag.startX);
        st.tf.ty = st.drag.oty + (m.y - st.drag.startY);
        applyTransform();
      } else {
        var dx = (m.x - st.drag.startX) / st.tf.s, dy = (m.y - st.drag.startY) / st.tf.s;
        if (Math.abs(dx) + Math.abs(dy) > 2) st.drag.moved = true;
        st.pos[st.drag.idx] = { x: st.drag.ox + dx, y: st.drag.oy + dy };
        render();
      }
    }
    function onUp(ev) {
      if (st.pointerId != null && typeof s.releasePointerCapture === "function") {
        try { s.releasePointerCapture(st.pointerId); } catch (e) { /* ignore */ }
      }
      st.pointerId = null;
      s.classList.remove("is-panning");
      st.panning = false;
      var drag = st.drag; st.drag = null;
      // a node click (no drag) fires the event.
      if (drag && !drag.pan && !drag.moved && st.on && st.onEvent) {
        emitNode(drag.id);
      }
    }
    // A focused node fires the same eventNode as a click on Enter/Space. Shared emit path
    // so keyboard and pointer stay in sync.
    function emitNode(id) {
      if (!st.on || !st.onEvent) return;
      st.onEvent(S.eventNode ? S.eventNode(st.on, id) : { on: st.on, value: { node: id } });
    }
    function onKeyDown(ev) {
      var key = ev.key;
      if (key !== "Enter" && key !== " " && key !== "Spacebar") return;
      var nodeEl = ev.target && ev.target.closest ? ev.target.closest(".wui-net-node") : null;
      if (!nodeEl) return;
      if (ev.preventDefault) ev.preventDefault();   // Space would otherwise scroll
      emitNode(nodeEl.getAttribute("data-node"));
    }
    function onOver(ev) {
      var nodeEl = ev.target && ev.target.closest ? ev.target.closest(".wui-net-node") : null;
      var id = nodeEl ? nodeEl.getAttribute("data-node") : null;
      if (id !== st.hoverId) { st.hoverId = id; applyHoverStyles(); applyTransform(); }
    }
    function applyHoverStyles() {
      var nodes = nodeLayer.childNodes;
      for (var i = 0; i < nodes.length; i++) {
        var nid = nodes[i].getAttribute("data-node");
        nodes[i].classList.toggle("is-hot", !!st.hoverId && nid === st.hoverId);
      }
      var edges = edgeLayer.childNodes;
      for (var e = 0; e < edges.length; e++) {
        var a = edges[e].getAttribute("data-a"), b = edges[e].getAttribute("data-b");
        var hot = !!st.hoverId && (a === st.hoverId || b === st.hoverId);
        edges[e].classList.toggle("is-hot", hot);
      }
    }

    if (s.addEventListener) {
      s.addEventListener("wheel", onWheel, { passive: false });
      s.addEventListener("pointerdown", onDown);
      s.addEventListener("pointermove", onMove);   // drag tracking (only acts while st.drag)
      s.addEventListener("pointermove", onOver);    // hover highlight
      s.addEventListener("pointerup", onUp);
      s.addEventListener("pointercancel", onUp);
      s.addEventListener("keydown", onKeyDown);     // Enter/Space on a focused node
    }

    return {
      el: host,
      update: update,
      // the reconciler hands over the current emit callback each render.
      setEmit: function (fn) { st.onEvent = fn; },
      destroy: function () {
        st.destroyed = true;
        if (st.raf && typeof cancelAnimationFrame === "function") cancelAnimationFrame(st.raf);
        if (s.removeEventListener) {
          s.removeEventListener("wheel", onWheel);
          s.removeEventListener("pointerdown", onDown);
          s.removeEventListener("pointermove", onMove);
          s.removeEventListener("pointermove", onOver);
          s.removeEventListener("pointerup", onUp);
          s.removeEventListener("pointercancel", onUp);
          s.removeEventListener("keydown", onKeyDown);
        }
      }
    };
  }

  // ---- in-place DOM reconciliation ----------------------------------------
  // renderTree builds a fresh target subtree; mountPanel diffs it against the existing DOM
  // and patches in place rather than swapping wholesale. Stable elements keep their
  // identity across renders, so interactions are never interrupted and browser state
  // (focus/caret/scroll/selection) survives.
  //
  // reconcileSlot(parent, oldNode, newNode, refBefore, live) is a generic, widget-agnostic
  // vdom-style diff over one slot (it does the DOM insert/remove/replace itself and returns
  // the node now occupying the slot):
  //   • oldNode absent  -> insert newNode.
  //   • newNode absent  -> remove oldNode.
  //   • different node types (text vs element, tagName, SVG/HTML namespace, or the stable
  //                      primary CSS class) -> replace oldNode with newNode.
  //   • same type        -> patch oldNode in place (attrs/class/style/props/text +
  //                         reconcile children by index) and keep oldNode.
  // Live widgets (timeseries/netgraph) are handled specially: their target node is a
  // placeholder and the existing DOM holds the persistent controller element, which is
  // never diffed into; a two-phase pass keeps it and feeds the controller new data.

  var XHTML_NS = "http://www.w3.org/1999/xhtml";

  // A node's namespace, tolerant of the fake-DOM shim (stores it on `.ns`) and the real DOM
  // (`.namespaceURI`). HTML elements normalize to the XHTML namespace so a shim HTML node
  // (ns null) and a real HTML node (ns xhtml) compare equal.
  function nsOf(node) {
    if (!node) return null;
    var ns = ("namespaceURI" in node) ? node.namespaceURI : node.ns;
    return ns || XHTML_NS;
  }
  function isText(node) {
    return !!node && (node.isTextNode === true || node.nodeType === 3);
  }
  // Same "kind" of node? Text-vs-element, tagName, namespace, and the stable primary CSS
  // class must all match for an in-place patch; otherwise the node is replaced. The
  // primary-class check distinguishes two widgets sharing a tag — a `metric` and a `gauge`
  // are both <div> but `wui-metric` vs `wui-gauge`. renderTree sets each element's base
  // class first (enum/state classes appended after), so the first token is a stable
  // structural tag. Class-less nodes (tr/td/option/raw svg <g>) compare equal here and fall
  // back to tag+namespace matching.
  function sameType(a, b) {
    if (isText(a) !== isText(b)) return false;
    if (isText(a)) return true;               // two text nodes are always patch-compatible
    if (a.tagName !== b.tagName) return false;
    if (nsOf(a) !== nsOf(b)) return false;
    return primaryClass(a) === primaryClass(b);
  }
  // The first CSS class token of a node (from className for HTML, the class attribute for
  // SVG), or "" when it has none.
  function primaryClass(node) {
    var cls = (nsOf(node) === XHTML_NS) ? node.className : getAttr(node, "class");
    if (!cls) return "";
    var sp = String(cls).indexOf(" ");
    return sp < 0 ? String(cls) : String(cls).slice(0, sp);
  }

  // Is `node` a live-widget placeholder (what renderTree emits for timeseries/netgraph)?
  // The real controller element also carries `wui-live` but not this data attribute.
  function livePlaceholderType(node) {
    return (node && node.getAttribute) ? node.getAttribute("data-wui-live") : null;
  }

  var TEXTISH = { INPUT: true, TEXTAREA: true, SELECT: true };

  // Reconcile one slot: given the existing node `oldNode` and the target node `newNode`
  // (either may be null), make the DOM at that slot match `newNode`, reusing `oldNode`
  // when possible, and return the node that now occupies the slot (or null if removed).
  // `parent` is the DOM parent (needed to insert/remove/replace). `refBefore` is the
  // node to insert before (for ordered insertion); null => append.
  function reconcileSlot(parent, oldNode, newNode, refBefore, live) {
    // Live-widget slot: newNode is a placeholder. Do not diff into the persistent
    // controller element (that would tear down its canvas/svg). Instead:
    //   • if the slot already holds this id's controller element, keep it untouched
    //     (steady state — phase 2 just calls controller.update);
    //   • otherwise drop the lightweight placeholder marker into the slot.
    // resolveLiveMarkers then swaps every marker for its controller element after the
    // generic structure has settled; decoupling avoids the index-cursor colliding with a
    // controller element that must relocate.
    var liveType = livePlaceholderType(newNode);
    if (liveType) {
      var id = newNode.getAttribute("data-wui-id");
      var ctrl = live.registry[id];
      if (oldNode && ctrl && ctrl.__type === liveType && ctrl.el === oldNode) {
        return oldNode;                      // keep the live element in place, no diff
      }
      if (oldNode) replaceInParent(parent, oldNode, newNode);
      else parent.insertBefore(newNode, refBefore || null);
      return newNode;                        // marker; phase 2 resolves it
    }
    if (!newNode) { if (oldNode) parent.removeChild(oldNode); return null; }
    if (!oldNode) { parent.insertBefore(newNode, refBefore || null); return newNode; }
    if (!sameType(oldNode, newNode)) {
      // Structural change (text vs element, tag, or namespace differs): swap the nodes. A
      // live subtree replaced away won't be marked `seen` this render, so sweepLive
      // reclaims its controllers.
      replaceInParent(parent, oldNode, newNode);
      return newNode;
    }
    patchNode(oldNode, newNode, live);
    return oldNode;
  }

  // Swap `oldNode` for `newNode` under `parent` (real DOM replaceChild, else emulate).
  function replaceInParent(parent, oldNode, newNode) {
    if (typeof parent.replaceChild === "function") parent.replaceChild(newNode, oldNode);
    else { parent.insertBefore(newNode, oldNode); parent.removeChild(oldNode); }
  }

  // Patch `oldNode` to match `newNode` in place (same tag + namespace already checked).
  function patchNode(oldNode, newNode, live) {
    if (isText(oldNode)) {
      // text node: touch nodeValue only when it changed.
      var nv = ("nodeValue" in newNode) ? newNode.nodeValue : newNode.textContent;
      var ov = ("nodeValue" in oldNode) ? oldNode.nodeValue : oldNode.textContent;
      if (ov !== nv) {
        if ("nodeValue" in oldNode) oldNode.nodeValue = nv;
        else oldNode.textContent = nv;
      }
      return oldNode;
    }
    patchAttributes(oldNode, newNode);
    patchClass(oldNode, newNode);
    patchStyle(oldNode, newNode);
    patchProps(oldNode, newNode);
    reconcileChildren(oldNode, newNode, live);
    return oldNode;
  }

  // Read attributes from either a real browser NamedNodeMap (array-like of Attr {name,value})
  // or a plain-object test shim ({attrName: attrValue}).
  function attrMap(node) {
    var out = Object.create(null);
    var a = node && node.attributes;
    if (!a) return out;
    if (typeof a.length === "number" && (a.length > 0 || typeof a.item === "function")) {
      for (var i = 0; i < a.length; i++) {
        var it = a[i];
        if (it && typeof it.name === "string") out[it.name] = it.value;
      }
      return out;
    }
    for (var k in a) {
      if (Object.prototype.hasOwnProperty.call(a, k)) out[k] = a[k];
    }
    return out;
  }

  // Diff setAttribute()-set attributes: remove attrs on old but not new; set attrs whose
  // value differs. `class`/`style` have dedicated diffs and are skipped here to avoid
  // clobbering className / the style object.
  function patchAttributes(oldNode, newNode) {
    var oldA = attrMap(oldNode), newA = attrMap(newNode);
    // Remove attrs gone from the target.
    for (var k in oldA) {
      if (k === "class" || k === "style") continue;
      if (!(k in newA)) removeAttr(oldNode, k);
    }
    // Add / update.
    for (var j in newA) {
      if (j === "class" || j === "style") continue;
      if (getAttr(oldNode, j) !== newA[j]) oldNode.setAttribute(j, newA[j]);
    }
  }
  function getAttr(node, k) { return node.getAttribute ? node.getAttribute(k) : null; }
  function removeAttr(node, k) {
    if (typeof node.removeAttribute === "function") node.removeAttribute(k);
    else if (node.attributes) delete node.attributes[k];
  }

  // Diff className: assign only when the whole class string differs.
  function patchClass(oldNode, newNode) {
    // SVG nodes carry class via the `class` attribute (their className is not a plain
    // string); HTML nodes use the className property.
    if (nsOf(newNode) !== XHTML_NS) {
      var oc = getAttr(oldNode, "class"), nc = getAttr(newNode, "class");
      if (oc !== nc) {
        if (nc == null) removeAttr(oldNode, "class");
        else oldNode.setAttribute("class", nc);
      }
      return;
    }
    if (oldNode.className !== newNode.className) oldNode.className = newNode.className;
  }

  // Diff inline style: the renderer only sets individual style.<prop> values (never a
  // style attribute), so compare the two style objects property-by-property. Works for the
  // fake shim (plain object) and the real CSSStyleDeclaration (index-iterable).
  function patchStyle(oldNode, newNode) {
    var os = oldNode.style, ns = newNode.style;
    if (!os || !ns) return;
    var oldKeys = styleKeys(os), newKeys = styleKeys(ns);
    // clear props no longer set by the target.
    for (var i = 0; i < oldKeys.length; i++) {
      var ok = oldKeys[i];
      if (newKeys.indexOf(ok) < 0) setStyle(os, ok, "");
    }
    // set/update props from the target.
    for (var j = 0; j < newKeys.length; j++) {
      var nk = newKeys[j];
      var nvv = getStyle(ns, nk);
      if (getStyle(os, nk) !== nvv) setStyle(os, nk, nvv);
    }
  }
  // Property names currently set on a style object. Real CSSStyleDeclaration exposes them
  // as numeric-indexed entries (0..length-1); the fake shim is a plain object.
  function styleKeys(styleObj) {
    var keys = [];
    if (typeof styleObj.length === "number" &&
        (styleObj.length > 0 || typeof styleObj.item === "function")) {
      for (var i = 0; i < styleObj.length; i++) keys.push(styleObj[i]);
      return keys;
    }
    for (var k in styleObj) {
      if (!Object.prototype.hasOwnProperty.call(styleObj, k)) continue;
      if (k === "length" || k === "cssText" || k === "parentRule") continue;
      keys.push(k);
    }
    return keys;
  }
  // Get/set a style value, tolerant of camelCase (fake shim) vs setProperty (real DOM's
  // hyphenated names from index iteration).
  function getStyle(styleObj, key) {
    if (typeof styleObj.getPropertyValue === "function" && key.indexOf("-") >= 0) {
      return styleObj.getPropertyValue(key);
    }
    return styleObj[key];
  }
  function setStyle(styleObj, key, value) {
    if (typeof styleObj.setProperty === "function" && key.indexOf("-") >= 0) {
      if (value === "") styleObj.removeProperty(key); else styleObj.setProperty(key, value);
      return;
    }
    styleObj[key] = value;
  }

  // Diff the DOM properties the widget renderers set directly (not via setAttribute):
  // value / checked / disabled / selected / type. These don't appear in `attributes`, so
  // the attribute diff misses them; patch them explicitly.
  //
  // Focus safety (the value rule): if the element is document.activeElement (the operator
  // is editing it), `value` is not overwritten from the target — the uncommitted edit and
  // caret win. When not focused, the target's (model) value is applied. Preserves an
  // in-flight edit across a live re-render.
  function patchProps(oldNode, newNode) {
    var tag = oldNode.tagName;
    if (tag === "INPUT" || tag === "BUTTON") {
      if (oldNode.type !== newNode.type) oldNode.type = newNode.type;
    }
    if (tag === "OPTION") {
      if (oldNode.value !== newNode.value) oldNode.value = newNode.value;
      var newSel = !!newNode.selected;
      var prevSel = ("__wuiModelSel" in oldNode) ? oldNode.__wuiModelSel : !!oldNode.selected;
      if (newSel !== prevSel) {
        oldNode.__wuiModelSel = newSel;
        if (!!oldNode.selected !== newSel) oldNode.selected = newSel;
      }
    }
    if (tag === "BUTTON" || tag === "INPUT" || tag === "SELECT" || tag === "TEXTAREA") {
      // Coerce to boolean: an unset `.disabled` is undefined (fake DOM) or false (real
      // DOM), both meaning "enabled", so a disabled->enabled transition clears the flag.
      if (!!oldNode.disabled !== !!newNode.disabled) oldNode.disabled = !!newNode.disabled;
    }
    if (tag === "INPUT" && (newNode.type === "checkbox" || newNode.type === "radio")) {
      var newChk = !!newNode.checked;
      var prevChk = ("__wuiModelChecked" in oldNode) ? oldNode.__wuiModelChecked : !!oldNode.checked;
      if (newChk !== prevChk) {
        oldNode.__wuiModelChecked = newChk;
        if (!!oldNode.checked !== newChk) oldNode.checked = newChk;
      }
    }
    if (TEXTISH[tag]) {
      var active = (typeof document !== "undefined") ? document.activeElement : null;
      // SELECT reflects .value through its <option>.selected children (patched via child
      // reconcile), so assign a raw value only for INPUT/TEXTAREA.
      // Preserve uncommitted edits in unfocused form fields across live background pushes
      // whenever the server's rendered model value itself has not changed.
      if (tag !== "SELECT") {
        var newVal = (newNode.value == null) ? "" : newNode.value;
        var prevModelVal = ("__wuiModelVal" in oldNode) ? oldNode.__wuiModelVal : ((oldNode.value == null) ? "" : oldNode.value);
        if (newVal !== prevModelVal) {
          oldNode.__wuiModelVal = newVal;
          if (oldNode !== active && oldNode.value !== newVal) {
            if (oldNode.__wuiInputTimer) {
              if (typeof clearTimeout === "function") clearTimeout(oldNode.__wuiInputTimer);
              oldNode.__wuiInputTimer = null;
            }
            oldNode.value = newVal;
          }
        }
      }
    }
  }

  // Reconcile children by index: pair old[i] with new[i], patching/replacing in place and
  // inserting/removing the tail difference. Index-based (not keyed), since structure is
  // stable across renders; a live placeholder is resolved to its controller element by
  // reconcileSlot. Walks a live cursor node (not an index) so it survives inserts/removes
  // and needs no NodeList.indexOf.
  function reconcileChildren(oldParent, newParent, live) {
    // Snapshot the target children into a static array first: inserting a target node into
    // the old tree detaches it from newParent (real-DOM move semantics), which would mutate
    // a live newParent.childNodes and make us skip nodes mid-loop.
    var newKids = [];
    for (var k = 0; k < newParent.childNodes.length; k++) newKids.push(newParent.childNodes[k]);
    var cursor = oldParent.firstChild;           // current old child under consideration
    for (var i = 0; i < newKids.length; i++) {
      var oldChild = cursor;
      // Capture the next old sibling before reconcile (which patches/replaces/live-swaps the
      // cursor node) — it is where we resume. When oldChild is present, every branch
      // consumes its slot, so advance to nextOld; when null, the target child appended and
      // the cursor is already exhausted.
      var nextOld = cursor ? cursor.nextSibling : null;
      reconcileSlot(oldParent, oldChild, newKids[i], cursor, live);
      if (oldChild) cursor = nextOld;
    }
    // Remove any old children the target no longer has (everything from cursor on).
    while (cursor) {
      var toRemove = cursor;
      cursor = cursor.nextSibling;
      oldParent.removeChild(toRemove);
    }
  }

  // ---- event collection (DOM -> event-JSON) -------------------------------
  // Delegated: one set of listeners on the panel root, wired once. They read the
  // data-wui-* metadata the widget renderers stamped on and build event-JSON via the wire
  // builders.

  // Collect a form's submit value by walking its descendant inputs (field/select/checkbox)
  // in document order, by `name`. checkbox -> bool.
  function collectForm(formEl) {
    var nodes = formEl.querySelectorAll("[data-wui-input][name]");
    var descriptors = [];
    for (var i = 0; i < nodes.length; i++) {
      var n = nodes[i];
      var role = n.getAttribute("data-wui-input");
      descriptors.push({
        kind: role,                       // "field" | "select" | "checkbox"
        name: n.getAttribute("name"),
        value: n.value,
        checked: n.checked
      });
    }
    return S.collectFormValue(descriptors);
  }

  function mountPanel(rootEl, tree, onEvent) {
    // Keep the latest callback on the element. The delegated listeners (wired once) read
    // rootEl.__wuiEmit each time, so a later mountPanel(root,tree,otherCb) routes to
    // otherCb. Set it before reconciliation so live controllers (netgraph) route
    // node-clicks correctly.
    rootEl.__wuiEmit = typeof onEvent === "function" ? onEvent : function () {};

    // Log "stick to bottom": before patching, record whether each follow-log is pinned to
    // the bottom, so applyPostMount auto-scrolls only when the operator was already there.
    // Sticking resumes when they scroll back down (next render re-captures at-bottom).
    var followLogs = rootEl.querySelectorAll("pre.wui-log[data-wui-follow]");
    for (var fl = 0; fl < followLogs.length; fl++) {
      var lg = followLogs[fl];
      lg.__wuiStick = (lg.scrollHeight - lg.scrollTop - lg.clientHeight) <= 4;
    }

    // Build the fresh target subtree (renderTree is pure/synchronous — live widgets are
    // placeholders in it), then reconcile the existing DOM to match it in place. Nothing is
    // cleared: stable elements keep their identity, so an in-flight click is never
    // interrupted and focus/caret/selection/scroll survive.
    var target = renderTree(tree);

    // Prepare live placeholders on the target (positional keys for id-less widgets, dup
    // warnings) before the diff; keep the list for phase-2 resolution.
    var live = { registry: rootEl.__wuiControllers || (rootEl.__wuiControllers = {}),
                 seen: {} };
    var livePlaceholders = prepareLive(target);

    // Reconcile the panel's single root child against the freshly rendered target root.
    // reconcileSlot handles insert (first mount), in-place patch (steady state), replace
    // (structural change), and live slots, reusing existing nodes. It leaves a marker in
    // any changed/new live slot and keeps an already-correct live element in place.
    reconcileSlot(rootEl, rootEl.firstChild || null, target, null, live);

    // Phase 2: swap each live marker for its persistent controller element and feed every
    // live controller the new data (steady-state kept elements just get update()).
    resolveLiveMarkers(rootEl, livePlaceholders, live);
    // Destroy controllers whose live widgets vanished from the tree this render.
    sweepLive(rootEl, live.seen);
    // Hand the current emit callback to any live controllers that dispatch events.
    wireLiveEmit(rootEl);

    // Follow logs autoscroll to the bottom after the patch; non-follow logs keep their
    // scroll automatically (the <pre> element persists across renders).
    applyPostMount(rootEl);

    // Keep the top progress bar visible iff the authoritative tree still carries a busy
    // indicator; otherwise clear transient click-pending state from the previous action.
    if (rootEl.classList) {
      var hasBusy = !!(rootEl.querySelector && rootEl.querySelector(".is-busy"));
      rootEl.classList.toggle("is-wui-working", hasBusy);
    }

    if (rootEl.__wuiWired) return;
    rootEl.__wuiWired = true;
    function emit(evt) { rootEl.__wuiEmit(evt); }

    // clicks: buttons, tab strip, table rows.
    rootEl.addEventListener("click", function (ev) {
      var t = ev.target;

      // tabs: switch active panel client-side AND emit {on, value:{tab:id}}.
      var tabBtn = t.closest ? t.closest(".wui-tab-btn[data-wui-tab]") : null;
      if (tabBtn) {
        activateTab(tabBtn, emit);
        return;
      }

      // plain action button (not a form submit; those go through the submit handler).
      var btn = t.closest ? t.closest("button[data-wui-on]") : null;
      if (btn && btn.type !== "submit") {
        ev.preventDefault();
        if (btn.disabled) return;
        var confirmMsg = btn.getAttribute("data-wui-confirm");
        if (confirmMsg != null && !global.confirm(confirmMsg)) return;
        // 0ms tactile feedback until the server replies with its next render.
        if (btn.classList) btn.classList.add("is-busy");
        btn.setAttribute("aria-busy", "true");
        if (rootEl.classList) rootEl.classList.add("is-wui-working");
        emit(S.eventButton(btn.getAttribute("data-wui-on")));
        return;
      }

      // copy button (text/code copy attr): presentational, no server event.
      var cbtn = t.closest ? t.closest("button[data-wui-copy]") : null;
      if (cbtn) {
        ev.preventDefault();
        doCopy(cbtn);
        return;
      }

      // table page nav: presentational view state, no server event.
      var pbtn = t.closest ? t.closest("button[data-wui-page]") : null;
      if (pbtn) {
        ev.preventDefault();
        if (pbtn.disabled) return;
        var box = pbtn.closest ? pbtn.closest(".wui-table-box") : null;
        var ptables = box ? box.querySelectorAll("table[data-wui-page-size]") : [];
        if (ptables.length) {
          var pst = tableViewOf(ptables[0]);
          pst.page += (pbtn.getAttribute("data-wui-page") === "next") ? 1 : -1;
          applyTableView(ptables[0]);
        }
        return;
      }

      // sortable header: cycle asc -> desc -> off. Presentational, no server event.
      var th = t.closest ? t.closest("th[data-wui-sort-col]") : null;
      if (th) {
        var stable = th.closest ? th.closest("table[data-wui-sortable]") : null;
        if (stable) cycleTableSort(stable, parseInt(th.getAttribute("data-wui-sort-col"), 10));
        return;
      }

      // modal close (× button or backdrop click).
      var mclose = t.closest ? t.closest("button[data-wui-modal-x]") : null;
      if (mclose) {
        ev.preventDefault();
        emit(S.eventClose(mclose.getAttribute("data-wui-modal-x")));
        return;
      }
      if (t && t.classList && t.classList.contains("wui-modal-backdrop")) {
        var mOn = t.getAttribute("data-wui-modal-close");
        if (mOn) emit(S.eventClose(mOn));
        return;
      }

      // tree expand/collapse toggle (client-owned view state).
      var ttog = t.closest ? t.closest("button[data-wui-tree-toggle]") : null;
      if (ttog) {
        ev.preventDefault();
        var tWrap = ttog.closest(".wui-tree");
        var tItem = ttog.closest(".wui-tree-item");
        if (tWrap && tItem) {
          var tid = ttog.getAttribute("data-wui-tree-toggle");
          var tst = tWrap.__wuiTreeState || (tWrap.__wuiTreeState = {});
          var cur = Object.prototype.hasOwnProperty.call(tst, tid)
            ? !!tst[tid]
            : (tItem.getAttribute("data-wui-tree-default-exp") === "1");
          tst[tid] = !cur;
          applyTreeViews(rootEl);
        }
        return;
      }

      // tree row selection.
      var trow = t.closest ? t.closest(".wui-tree-row[data-wui-tree-row]") : null;
      if (trow) {
        var tRoot = trow.closest(".wui-tree[data-wui-tree-on]");
        if (tRoot) emit(S.eventTree(tRoot.getAttribute("data-wui-tree-on"), trow.getAttribute("data-wui-tree-row")));
        return;
      }

      // file_drop click: open hidden native file picker.
      var fdrop = t.closest ? t.closest(".wui-filedrop[data-wui-drop-on]") : null;
      if (fdrop && (!t.classList || !t.classList.contains("wui-filedrop-input"))) {
        var finp = fdrop.querySelector ? fdrop.querySelector("input.wui-filedrop-input") : null;
        if (finp && typeof finp.click === "function") finp.click();
        return;
      }

      // table row click.
      var tr = t.closest ? t.closest("tr[data-wui-row]") : null;
      if (tr) emitRow(tr, emit);
    });

    // file_drop drag-and-drop streaming upload helper.
    function uploadDroppedFiles(zone, fileList) {
      if (!zone || !fileList || !fileList.length) return;
      var on = zone.getAttribute("data-wui-drop-on");
      if (!on) return;
      var maxMb = parseFloat(zone.getAttribute("data-wui-drop-max-mb") || "64") || 64;
      var maxBytes = maxMb * 1024 * 1024;
      var statusEl = zone.querySelector ? zone.querySelector(".wui-filedrop-status") : null;
      var qTok = "";
      if (typeof location !== "undefined" && location.search) {
        var tm = /[?&]t=([^&]+)/.exec(location.search);
        if (tm) qTok = "&t=" + tm[1];
      }
      var inpEl = zone.querySelector ? zone.querySelector("input.wui-filedrop-input") : null;
      var allowMulti = !!(inpEl && inpEl.hasAttribute && inpEl.hasAttribute("multiple"));
      var files = [];
      var maxCount = allowMulti ? fileList.length : Math.min(1, fileList.length);
      for (var fi = 0; fi < maxCount; fi++) files.push(fileList[fi]);
      if (statusEl) statusEl.textContent = "Uploading " + files.length + " file(s)…";
      zone.classList.add("is-uploading");

      var uploaded = [];
      var idx = 0;
      function nextFile() {
        if (idx >= files.length) {
          zone.classList.remove("is-uploading");
          if (statusEl) statusEl.textContent = "Uploaded " + uploaded.length + " file(s)";
          if (uploaded.length) emit(S.eventFiles(on, uploaded));
          return;
        }
        var f = files[idx++];
        if (f.size > maxBytes) {
          zone.classList.remove("is-uploading");
          if (statusEl) statusEl.textContent = "Error: " + f.name + " exceeds " + maxMb + " MiB limit";
          return;
        }
        var url = "/upload?name=" + encodeURIComponent(f.name || "upload.bin") + qTok;
        if (typeof fetch !== "function") {
          zone.classList.remove("is-uploading");
          if (statusEl) statusEl.textContent = "Error: fetch unavailable";
          return;
        }
        fetch(url, {
          method: "POST",
          credentials: "same-origin",
          headers: { "Content-Type": f.type || "application/octet-stream" },
          body: f
        }).then(function (resp) {
          if (!resp.ok) throw new Error("HTTP " + resp.status);
          return resp.json();
        }).then(function (meta) {
          uploaded.push({
            name: meta.name || f.name,
            size: typeof meta.size === "number" ? meta.size : f.size,
            type: meta.type || f.type || "application/octet-stream",
            path: meta.path || ""
          });
          nextFile();
        }).catch(function (err) {
          zone.classList.remove("is-uploading");
          if (statusEl) statusEl.textContent = "Upload failed: " + (err && err.message ? err.message : "error");
        });
      }
      nextFile();
    }

    rootEl.addEventListener("dragover", function (ev) {
      var z = ev.target && ev.target.closest ? ev.target.closest(".wui-filedrop[data-wui-drop-on]") : null;
      if (!z) return;
      if (ev.preventDefault) ev.preventDefault();
      z.classList.add("is-dragover");
    });
    rootEl.addEventListener("dragleave", function (ev) {
      var z = ev.target && ev.target.closest ? ev.target.closest(".wui-filedrop[data-wui-drop-on]") : null;
      if (!z) return;
      z.classList.remove("is-dragover");
    });
    rootEl.addEventListener("drop", function (ev) {
      var z = ev.target && ev.target.closest ? ev.target.closest(".wui-filedrop[data-wui-drop-on]") : null;
      if (!z) return;
      if (ev.preventDefault) ev.preventDefault();
      z.classList.remove("is-dragover");
      if (ev.dataTransfer && ev.dataTransfer.files && ev.dataTransfer.files.length) {
        uploadDroppedFiles(z, ev.dataTransfer.files);
      }
    });

    // split handle pointer drag (client-owned pane sizing).
    rootEl.addEventListener("pointerdown", function (ev) {
      var handle = ev.target && ev.target.closest ? ev.target.closest(".wui-split-handle[data-wui-split-handle]") : null;
      if (!handle) return;
      var split = handle.closest(".wui-split[data-wui-split]");
      if (!split) return;
      if (ev.preventDefault) ev.preventDefault();
      var dir = split.getAttribute("data-wui-split") || "row";
      handle.classList.add("is-dragging");
      function onMove(mv) {
        var rect = split.getBoundingClientRect();
        var frac = (dir === "col")
          ? (mv.clientY - rect.top) / Math.max(1, rect.height)
          : (mv.clientX - rect.left) / Math.max(1, rect.width);
        split.__wuiRatio = S.clamp(frac, 0.1, 0.9);
        var paneA = split.firstChild;
        if (paneA && paneA.style) paneA.style.flexBasis = (split.__wuiRatio * 100).toFixed(2) + "%";
      }
      function onUp() {
        handle.classList.remove("is-dragging");
        if (typeof global.removeEventListener === "function") {
          global.removeEventListener("pointermove", onMove);
          global.removeEventListener("pointerup", onUp);
          global.removeEventListener("pointercancel", onUp);
        }
      }
      if (typeof global.addEventListener === "function") {
        global.addEventListener("pointermove", onMove);
        global.addEventListener("pointerup", onUp);
        global.addEventListener("pointercancel", onUp);
      }
    });

    // keydown: tab-strip arrow nav + Enter/Space on a clickable row.
    rootEl.addEventListener("keydown", function (ev) {
      var t = ev.target;
      var key = ev.key;

      // tab strip: Left/Right (and Home/End) move focus AND activate the sibling tab.
      var tabBtn = t.closest ? t.closest(".wui-tab-btn[data-wui-tab]") : null;
      if (tabBtn && (key === "ArrowLeft" || key === "ArrowRight" ||
                     key === "Home" || key === "End")) {
        var wrap = tabBtn.closest(".wui-tabs");
        if (!wrap) return;
        var btns = directTabButtons(wrap);
        if (!btns.length) return;
        var cur = -1;
        for (var i = 0; i < btns.length; i++) if (btns[i] === tabBtn) { cur = i; break; }
        var next = cur;
        if (key === "ArrowLeft") next = (cur - 1 + btns.length) % btns.length;
        else if (key === "ArrowRight") next = (cur + 1) % btns.length;
        else if (key === "Home") next = 0;
        else if (key === "End") next = btns.length - 1;
        if (ev.preventDefault) ev.preventDefault();
        var target = btns[next];
        if (typeof target.focus === "function") target.focus();
        activateTab(target, emit);
        return;
      }

      // sortable header: Enter or Space cycles the sort like a click.
      var th = t.closest ? t.closest("th[data-wui-sort-col]") : null;
      if (th && (key === "Enter" || key === " " || key === "Spacebar")) {
        if (ev.preventDefault) ev.preventDefault();
        var stable = th.closest ? th.closest("table[data-wui-sortable]") : null;
        if (stable) cycleTableSort(stable, parseInt(th.getAttribute("data-wui-sort-col"), 10));
        return;
      }

      // tree row: Enter or Space selects.
      var trow = t.closest ? t.closest(".wui-tree-row[data-wui-tree-row]") : null;
      if (trow && (key === "Enter" || key === " " || key === "Spacebar")) {
        if (ev.preventDefault) ev.preventDefault();
        var tRoot = trow.closest(".wui-tree[data-wui-tree-on]");
        if (tRoot) emit(S.eventTree(tRoot.getAttribute("data-wui-tree-on"), trow.getAttribute("data-wui-tree-row")));
        return;
      }

      // file_drop: Enter or Space opens the native file picker.
      var fdrop = t.closest ? t.closest(".wui-filedrop[data-wui-drop-on]") : null;
      if (fdrop && (key === "Enter" || key === " " || key === "Spacebar")) {
        if (ev.preventDefault) ev.preventDefault();
        var finp = fdrop.querySelector ? fdrop.querySelector("input.wui-filedrop-input") : null;
        if (finp && typeof finp.click === "function") finp.click();
        return;
      }

      // clickable row: Enter or Space emits the same eventRow as a click.
      var tr = t.closest ? t.closest("tr[data-wui-row]") : null;
      if (tr && (key === "Enter" || key === " " || key === "Spacebar")) {
        if (ev.preventDefault) ev.preventDefault();
        emitRow(tr, emit);
        return;
      }
    });

    // form submit: collect named descendants -> {on, value:{...}}.
    rootEl.addEventListener("submit", function (ev) {
      var f = ev.target.closest ? ev.target.closest("form[data-wui-on]") : null;
      if (!f) return;
      ev.preventDefault();
      var subs = f.querySelectorAll ? f.querySelectorAll("button.wui-submit") : [];
      for (var si = 0; si < subs.length; si++) {
        if (subs[si].disabled) return;
      }
      var payload = collectForm(f);
      // 0ms tactile feedback + prevent double-submit until next server render.
      for (var sj = 0; sj < subs.length; sj++) {
        if (subs[sj].classList) subs[sj].classList.add("is-busy");
        subs[sj].setAttribute("aria-busy", "true");
        subs[sj].disabled = true;
      }
      if (rootEl.classList) rootEl.classList.add("is-wui-working");
      emit(S.eventSubmit(f.getAttribute("data-wui-on"), payload));
    });

    // field / select live change + file_drop hidden input selection.
    rootEl.addEventListener("change", function (ev) {
      var finp = ev.target && ev.target.closest ? ev.target.closest("input[data-wui-filedrop-input]") : null;
      if (finp) {
        var fz = finp.closest ? finp.closest(".wui-filedrop[data-wui-drop-on]") : null;
        if (fz && finp.files && finp.files.length) uploadDroppedFiles(fz, finp.files);
        try { finp.value = ""; } catch (e) {}
        return;
      }
      var n = ev.target.closest ? ev.target.closest("[data-wui-change]") : null;
      if (!n) return;
      var on = n.getAttribute("data-wui-change");
      var role = n.getAttribute("data-wui-input");
      if (role === "checkbox") emit(S.eventToggle(on, n.checked));
      else emit(S.eventChange(on, n.value));
    });

    // field live keystroke input (debounced; focus/caret preserved by patchProps).
    rootEl.addEventListener("input", function (ev) {
      var n = ev.target && ev.target.closest ? ev.target.closest("[data-wui-input-on]") : null;
      if (!n) return;
      var on = n.getAttribute("data-wui-input-on");
      var deb = parseInt(n.getAttribute("data-wui-debounce") || "150", 10);
      if (!isFinite(deb) || deb < 0) deb = 150;
      if (n.__wuiInputTimer) { clearTimeout(n.__wuiInputTimer); n.__wuiInputTimer = null; }
      if (deb === 0 || typeof setTimeout !== "function") {
        emit(S.eventChange(on, n.value));
      } else {
        n.__wuiInputTimer = setTimeout(function () {
          n.__wuiInputTimer = null;
          if (n.isConnected === false) return;
          emit(S.eventChange(on, n.value));
        }, deb);
      }
    });
  }

  // Switch to a tab client-side and emit its {on, value:{tab:id}} (if the tabs widget
  // carries an `on`). Shared by click and keyboard nav.
  function activateTab(tabBtn, emit) {
    selectTab(tabBtn);
    var tabsWrap = tabBtn.closest(".wui-tabs");
    var tabsOn = tabsWrap && tabsWrap.getAttribute("data-wui-tabs-on");
    if (tabsOn) emit(S.eventTab(tabsOn, tabBtn.getAttribute("data-wui-tab")));
  }

  // Emit a clickable table row's eventRow. Shared by click and keyboard.
  function emitRow(tr, emit) {
    var table = tr.closest("table[data-wui-table-on]");
    var tableOn = table && table.getAttribute("data-wui-table-on");
    if (tableOn) emit(S.eventRow(tableOn, parseInt(tr.getAttribute("data-wui-row"), 10)));
  }

  function directTabButtons(wrap) {
    var out = [];
    for (var i = 0; i < wrap.childNodes.length; i++) {
      var c = wrap.childNodes[i];
      if (!isText(c) && c.classList && c.classList.contains("wui-tab-strip")) {
        for (var j = 0; j < c.childNodes.length; j++) {
          var b = c.childNodes[j];
          if (!isText(b) && b.getAttribute && b.getAttribute("data-wui-tab") != null) out.push(b);
        }
        break;
      }
    }
    return out;
  }

  function directTabPanels(wrap) {
    var out = [];
    for (var i = 0; i < wrap.childNodes.length; i++) {
      var c = wrap.childNodes[i];
      if (!isText(c) && c.classList && c.classList.contains("wui-tab-panels")) {
        for (var j = 0; j < c.childNodes.length; j++) {
          var p = c.childNodes[j];
          if (!isText(p) && p.getAttribute && p.getAttribute("data-wui-tab-panel") != null) out.push(p);
        }
        break;
      }
    }
    return out;
  }

  // Client-side tab switch: mark the clicked button active, show its panel, hide the
  // siblings, and keep aria-selected in sync. Presentational; the emit happens in
  // activateTab.
  function selectTab(tabBtn) {
    var wrap = tabBtn.closest(".wui-tabs");
    if (!wrap) return;
    var id = tabBtn.getAttribute("data-wui-tab");
    var btns = directTabButtons(wrap);
    for (var i = 0; i < btns.length; i++) {
      var on = btns[i].getAttribute("data-wui-tab") === id;
      btns[i].classList.toggle("is-active", on);
      btns[i].setAttribute("aria-selected", on ? "true" : "false");
    }
    var panels = directTabPanels(wrap);
    for (var j = 0; j < panels.length; j++) {
      var show = panels[j].getAttribute("data-wui-tab-panel") === id;
      panels[j].style.display = show ? "" : "none";
    }
  }

  global.Wui = {
    renderTree: renderTree,
    mountPanel: mountPanel,
    WIDGETS: WIDGETS,
    core: S
  };
})(typeof window !== "undefined" ? window : this);
