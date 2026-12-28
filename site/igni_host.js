// Igni — Minimal Browser Host for Freestanding WebAssembly (Stonebreak Labs)
// Full Post-FX & Vector parity: WebGPU (WGSL primary) + automatic WebGL2 (GLSL ES 3.00 fallback).
// Zero npm dependencies; runs the exact same pure-C11 app as native Wayland+Vulkan.

const ATLAS_W = 2048;
const ATLAS_H = 2048;
const QUAD_BYTES = 256; // 16 x vec4 std430
const OP_BYTES   = 80;  // 20 x f32/u32

const CURSORS = [
  "default", "default", "pointer", "text", "move",
  "ew-resize", "ns-resize", "grab", "grabbing", "not-allowed", "crosshair"
];

const A11Y_ROLES = [
  "",            // 0 NONE
  "",            // 1 WINDOW (wrapped by <main>)
  "group",       // 2 GROUP
  "region",      // 3 REGION
  "heading",     // 4 HEADING
  "text",        // 5 TEXT (plain <span>, never role="paragraph" + aria-label)
  "button",      // 6 BUTTON
  "checkbox",    // 7 CHECKBOX
  "switch",      // 8 SWITCH
  "radio",       // 9 RADIO
  "slider",      // 10 SLIDER
  "textbox",     // 11 TEXTBOX
  "tablist",     // 12 TABLIST
  "tab",         // 13 TAB
  "tabpanel",    // 14 TABPANEL
  "list",        // 15 LIST
  "listitem",    // 16 LISTITEM
  "menu",        // 17 MENU
  "menuitem",    // 18 MENUITEM
  "dialog",      // 19 DIALOG
  "alert",       // 20 ALERT
  "progressbar", // 21 PROGRESSBAR
  "img",         // 22 IMAGE
  "link",        // 23 LINK
  "toolbar",     // 24 TOOLBAR
  "table",       // 25 TABLE
  "row",         // 26 ROW
  "cell",        // 27 CELL
  "tree",        // 28 TREE
  "treeitem",    // 29 TREEITEM
  "combobox",    // 30 COMBOBOX
  "tooltip",     // 31 TOOLTIP
  "separator",   // 32 SEPARATOR
  "main",        // 33 MAIN
  "navigation",  // 34 NAVIGATION
  "banner",      // 35 BANNER
  "contentinfo", // 36 CONTENTINFO
  "search",      // 37 SEARCH
  "status",      // 38 STATUS
];

const A11Y_STATE_FOCUSABLE = 1 << 0;
const A11Y_STATE_DISABLED  = 1 << 2;
const A11Y_STATE_CHECKED   = 1 << 3;
const A11Y_STATE_EXPANDED  = 1 << 4;
const A11Y_STATE_SELECTED  = 1 << 5;
const A11Y_STATE_MODAL     = 1 << 6;
const A11Y_STATE_PRESSED   = 1 << 8;

const A11Y_INTERACTIVE = new Set([
  "button", "checkbox", "switch", "radio", "slider", "textbox",
  "tab", "menuitem", "link", "treeitem", "combobox",
]);

const A11Y_DISABLED_ALLOWED = new Set([
  "button", "checkbox", "switch", "radio", "slider", "textbox",
  "tab", "menuitem", "link", "treeitem", "combobox",
  "group", "radiogroup", "tablist", "menu", "toolbar", "tree", "grid", "listbox",
]);

const A11Y_NATIVE_TAGS = {
  button: "button",
  main: "main",
  navigation: "nav",
  banner: "header",
  contentinfo: "footer",
  search: "search",
};

function sanitizeHref(raw) {
  if (!raw || typeof raw !== "string") return "";
  if (raw.length > 2048 || /[\u0000-\u0020\u007F"'<>`\\]/.test(raw) || /\s/.test(raw)) return "";
  if (/^https?:\/\/[^/?#]+/.test(raw)) return raw;
  if (/^mailto:[^@?]+@[^@?.]+(?:\.[^@?.]+)+(?:\?.*)?$/.test(raw)) return raw;
  if (/^#/.test(raw)) return raw;
  if (/^\/(?!\/)/.test(raw)) return raw;
  return "";
}

function setAttrIfChanged(el, name, val) {
  if (val === null || val === undefined || val === "") {
    if (el.hasAttribute(name)) el.removeAttribute(name);
  } else {
    const s = String(val);
    if (el.getAttribute(name) !== s) el.setAttribute(name, s);
  }
}

class AriaBridge {
  constructor(canvas, rootEl, mainEl, callbacks) {
    this.canvas = canvas;
    this.root = rootEl;
    this.mainEl = mainEl || null;
    this.callbacks = callbacks || {};
    this.staged = [];
    this.stagedById = new Map();
    this.domByKey = new Map();
    this.liveIds = new Set();
    this._inertEls = new Set();
    this.pendingFocus = 0;
    this.pendingKbMode = false;
    this.lastFocusId = 0;
    this.lastKbMode = false;
    this.syncingFocus = false;
    this.synthSeq = 1;
    this.bootAnnounced = false;
    this.lastAnnouncedTitle = "";

    const annParent = (mainEl || (rootEl && rootEl.parentElement) || document.body);
    let ann = document.getElementById("ig-a11y-announcer");
    if (!ann && annParent) {
      ann = document.createElement("div");
      ann.id = "ig-a11y-announcer";
      ann.setAttribute("role", "status");
      ann.setAttribute("aria-live", "polite");
      ann.setAttribute("aria-atomic", "true");
      ann.style.cssText =
        "position:fixed;left:0;top:0;width:1px;height:1px;opacity:0;pointer-events:none;" +
        "overflow:hidden;clip-path:inset(50%);margin:0;padding:0;border:0;";
      annParent.appendChild(ann);
    }
    this.announcer = ann;
  }

  announce(title) {
    const t = (title || "").trim();
    if (!t) return;
    if (!this.bootAnnounced) {
      this.bootAnnounced = true;
      this.lastAnnouncedTitle = t;
      return;
    }
    if (t === this.lastAnnouncedTitle) return;
    this.lastAnnouncedTitle = t;
    if (this.announcer) {
      this.announcer.textContent = "";
      this.announcer.textContent = t;
    }
  }

  begin(focusedRaw, kbMode) {
    this.staged.length = 0;
    this.stagedById.clear();
    this.pendingFocus = focusedRaw >>> 0;
    this.pendingKbMode = Boolean(kbMode);
    this.synthSeq = 1;
  }

  pushNode(nodeRaw, parentRaw, roleIdx, states, headingLevel, valNow, valMin, valMax, label, valStr, href, x, y, w, h) {
    const id = nodeRaw >>> 0;
    const parentId = parentRaw >>> 0;
    const role = A11Y_ROLES[roleIdx] || "";
    const n = {
      id,
      parentId,
      role,
      states: states >>> 0,
      headingLevel: headingLevel >>> 0,
      effectiveHeadingLevel: 0,
      valNow,
      valMin,
      valMax,
      label: (label || "").trim(),
      valStr: (valStr || "").trim(),
      href: sanitizeHref(href),
      x: Number.isFinite(x) ? x : 0,
      y: Number.isFinite(y) ? y : 0,
      w: Number.isFinite(w) ? w : 0,
      h: Number.isFinite(h) ? h : 0,
      children: [],
    };
    this.staged.push(n);
    this.stagedById.set(id, n);
  }

  _makeSynth(role, label, children) {
    const kids = children || [];
    let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
    for (const c of kids) {
      if (c && c.w > 0 && c.h > 0) {
        if (c.x < x0) x0 = c.x;
        if (c.y < y0) y0 = c.y;
        if (c.x + c.w > x1) x1 = c.x + c.w;
        if (c.y + c.h > y1) y1 = c.y + c.h;
      }
    }
    const valid = Number.isFinite(x0) && Number.isFinite(x1) && x1 > x0 && y1 > y0;
    return {
      id: 0,
      synthId: this.synthSeq++,
      parentId: 0,
      role,
      states: 0,
      headingLevel: 0,
      effectiveHeadingLevel: 0,
      valNow: 0,
      valMin: 0,
      valMax: 0,
      label: label || "",
      valStr: "",
      href: "",
      x: valid ? x0 : 0,
      y: valid ? y0 : 0,
      w: valid ? (x1 - x0) : 1,
      h: valid ? (y1 - y0) : 1,
      children: kids,
    };
  }

  _applyRect(el, node, ctx) {
    const ox = ctx.canvasLeft || 0;
    const oy = ctx.canvasTop || 0;
    const cw = ctx.canvasWidth || window.innerWidth || 1280;
    const ch = ctx.canvasHeight || window.innerHeight || 800;
    const rawX = Number.isFinite(node.x) ? node.x : 0;
    const rawY = Number.isFinite(node.y) ? node.y : 0;
    const rawW = Number.isFinite(node.w) && node.w > 0 ? node.w : 1;
    const rawH = Number.isFinite(node.h) && node.h > 0 ? node.h : 1;
    const left = Math.max(0, Math.min(cw - 1, Math.round(ox + rawX)));
    const top  = Math.max(0, Math.min(ch - 1, Math.round(oy + rawY)));
    const width  = Math.max(1, Math.min(cw - left, Math.round(rawW)));
    const height = Math.max(1, Math.min(ch - top,  Math.round(rawH)));
    const css =
      `position:fixed;left:${left}px;top:${top}px;width:${width}px;height:${height}px;` +
      `opacity:0;pointer-events:none;overflow:hidden;margin:0;padding:0;border:0;font-size:1px;line-height:1;`;
    if (el.style.cssText !== css) {
      el.style.cssText = css;
    }
  }

  _normalizeChildren(list, parentRole, inInteractive) {
    const out = [];
    for (const node of list) {
      let r = node.role;

      // Upgrade group containing radio children to radiogroup
      if (r === "group" && node.children.some(c => c.role === "radio")) {
        r = "radiogroup";
      }

      // Enforce required ARIA parent roles
      if (r === "tab" && parentRole !== "tablist") {
        r = node.label ? "button" : "";
      } else if (r === "menuitem" && parentRole !== "menu" && parentRole !== "menubar") {
        if (parentRole !== "__menu_group__") {
          r = node.label ? "button" : "";
        }
      } else if (r === "listitem" && parentRole !== "list") {
        r = "";
      } else if (r === "treeitem" && parentRole !== "tree" && parentRole !== "group") {
        r = (node.label && (node.states & A11Y_STATE_FOCUSABLE)) ? "button" : "";
      } else if (r === "row" && parentRole !== "table") {
        r = "";
      } else if ((r === "cell" || r === "columnheader") && parentRole !== "row") {
        r = "";
      }

      // Require non-empty accessible names on roles that mandate them
      if (r === "heading" && !node.label) {
        r = "";
      } else if ((r === "button" || r === "link" || r === "menuitem" || r === "tab" || r === "treeitem") && !node.label) {
        r = "";
      } else if (r === "img" && !node.label) {
        r = "";
      } else if ((r === "alert" || r === "status" || r === "tooltip") && !node.label) {
        r = "";
      } else if (r === "dialog" && !node.label) {
        node.label = "Dialog";
      } else if ((r === "checkbox" || r === "switch" || r === "radio" || r === "slider" || r === "textbox" || r === "combobox" || r === "progressbar") && !node.label) {
        if (node.states & A11Y_STATE_FOCUSABLE) {
          node.label = r[0].toUpperCase() + r.slice(1);
        } else {
          r = "";
        }
      }

      node.role = r;

      // Normalize children recursively first
      const childInInteractive = inInteractive || A11Y_INTERACTIVE.has(r);
      let normKids = [];
      if (node.children.length > 0) {
        const hasDirectMenuItems = (r === "dialog" || r === "region" || r === "group" || r === "") &&
          node.children.some(c => c.role === "menuitem");
        if (hasDirectMenuItems) {
          const menuItems = [];
          const others = [];
          for (const ch of node.children) {
            if (ch.role === "menuitem") menuItems.push(ch);
            else others.push(ch);
          }
          normKids = this._normalizeChildren(others, r, childInInteractive);
          const normMenuItems = this._normalizeChildren(menuItems, "menu", false).filter(c => c.role === "menuitem");
          if (normMenuItems.length > 0) {
            normKids.push(this._makeSynth("menu", node.label ? `${node.label} options` : "Options", normMenuItems));
          }
        } else {
          normKids = this._normalizeChildren(node.children, r, childInInteractive);
        }
      }

      // Hoist nested interactive descendants out of interactive parents (avoids axe nested-interactive)
      const hoistedAfter = [];
      if (A11Y_INTERACTIVE.has(r)) {
        const kept = [];
        for (const ch of normKids) {
          if (A11Y_INTERACTIVE.has(ch.role)) hoistedAfter.push(ch);
          else kept.push(ch);
        }
        normKids = kept;
      }

      // Enforce required ARIA children on composite/table/list/menu/tree/tablist containers
      if (r === "row") {
        const rowCells = [];
        for (const ch of normKids) {
          if (ch.role === "cell" || ch.role === "columnheader" || ch.role === "rowheader") {
            rowCells.push(ch);
          } else if (ch.role === "button") {
            rowCells.push(this._makeSynth("columnheader", "", [ch]));
          } else if (ch.role === "text" || ch.label || ch.children.length > 0) {
            rowCells.push(this._makeSynth("cell", "", [ch]));
          }
        }
        normKids = rowCells;
        if (normKids.length === 0) node.role = "";
      } else if (r === "table") {
        const rows = [];
        for (const ch of normKids) {
          if (ch.role === "row") rows.push(ch);
          else hoistedAfter.push(ch);
        }
        normKids = rows;
        if (rows.length === 0) node.role = "group";
      } else if (r === "tablist") {
        const tabs = [];
        for (const ch of normKids) {
          if (ch.role === "tab") tabs.push(ch);
          else hoistedAfter.push(ch);
        }
        normKids = tabs;
        if (tabs.length === 0) node.role = "group";
      } else if (r === "list") {
        const items = [];
        for (const ch of normKids) {
          if (ch.role === "listitem") items.push(ch);
          else hoistedAfter.push(ch);
        }
        normKids = items;
        if (items.length === 0) node.role = "group";
      } else if (r === "menu") {
        const items = [];
        for (const ch of normKids) {
          if (ch.role === "menuitem" || ch.role === "separator" || ch.role === "group") items.push(ch);
          else hoistedAfter.push(ch);
        }
        normKids = items;
        if (!items.some(c => c.role === "menuitem")) node.role = "group";
      } else if (r === "tree") {
        const items = [];
        for (const ch of normKids) {
          if (ch.role === "treeitem" || ch.role === "group") items.push(ch);
          else hoistedAfter.push(ch);
        }
        normKids = items;
        if (!items.some(c => c.role === "treeitem")) node.role = "group";
      }

      node.children = normKids;

      // Drop pure empty containers with no role and no children and no label
      if (node.role === "" && node.children.length === 0 && !node.label) {
        for (const h of hoistedAfter) out.push(h);
        continue;
      }
      // Flatten anonymous pass-through wrappers (role === "" with children)
      if (node.role === "" && node.children.length > 0 && !node.label) {
        for (const c of node.children) out.push(c);
        for (const h of hoistedAfter) out.push(h);
        continue;
      }

      out.push(node);
      for (const h of hoistedAfter) out.push(h);
    }
    return out;
  }

  _acquireElement(key, tag, nodeId) {
    let el = this.domByKey.get(key);
    if (!el || el.tagName.toLowerCase() !== tag) {
      el = document.createElement(tag);
      if (tag === "button") el.type = "button";
      if (nodeId) {
        el.dataset.igNodeId = String(nodeId);
        el.addEventListener("click", (ev) => {
          ev.preventDefault();
          ev.stopPropagation();
          const nid = Number(el.dataset.igNodeId || 0);
          if (nid && this.callbacks.onActivate) this.callbacks.onActivate(nid);
        });
        el.addEventListener("focus", () => {
          if (this.syncingFocus) return;
          const nid = Number(el.dataset.igNodeId || 0);
          if (nid && this.callbacks.onFocus) this.callbacks.onFocus(nid);
        });
      }
    } else if (nodeId && el.dataset.igNodeId !== String(nodeId)) {
      el.dataset.igNodeId = String(nodeId);
    }
    return el;
  }

  _reconcileChildren(parentEl, desired) {
    const wantSet = new Set(desired);
    // Remove stale children not in desired
    for (let i = parentEl.childNodes.length - 1; i >= 0; i--) {
      const ch = parentEl.childNodes[i];
      if (!wantSet.has(ch)) {
        parentEl.removeChild(ch);
      }
    }
    // Insert/reorder only out-of-place nodes (0 DOM churn when unchanged!)
    for (let i = 0; i < desired.length; i++) {
      const target = desired[i];
      const cur = parentEl.childNodes[i] || null;
      if (cur !== target) {
        parentEl.insertBefore(target, cur);
      }
    }
  }

  _reconcileNode(node, parentKey, idxInParent, ctx, nextDomByKey) {
    const r = node.role;

    // Plain text leaf (never role="paragraph" + aria-label!)
    if (r === "text" || (r === "" && node.children.length === 0)) {
      if (!node.label) return null;
      const key = node.id ? `n:${node.id}` : `s:${parentKey}:text:${idxInParent}`;
      const span = this._acquireElement(key, "span", node.id);
      nextDomByKey.set(key, span);
      if (node.id) {
        setAttrIfChanged(span, "id", `ig-node-${node.id}`);
        this.liveIds.add(node.id);
      }
      this._applyRect(span, node, ctx);
      setAttrIfChanged(span, "data-ig-code", node.label.includes("\n") ? "1" : null);
      if (span.textContent !== node.label) span.textContent = node.label;
      return span;
    }

    let finalRole = r;

    // Landmark uniqueness: unnamed or duplicate region/toolbar/main/banner/contentinfo/nav
    if (finalRole === "region") {
      const rk = node.label.toLowerCase();
      if (!rk || ctx.seenRegions.has(rk)) {
        finalRole = "group";
      } else {
        ctx.seenRegions.add(rk);
      }
    } else if (finalRole === "toolbar") {
      const lbl = node.label || "Toolbar";
      const tk = lbl.toLowerCase();
      if (ctx.seenToolbars.has(tk)) {
        finalRole = "group";
      } else {
        ctx.seenToolbars.add(tk);
        node.label = lbl;
      }
    } else if (finalRole === "main") {
      if (ctx.seenMain) finalRole = "group";
      else ctx.seenMain = true;
    } else if (finalRole === "banner") {
      if (ctx.seenBanner) finalRole = "group";
      else ctx.seenBanner = true;
    } else if (finalRole === "contentinfo") {
      if (ctx.seenContentInfo) finalRole = "group";
      else ctx.seenContentInfo = true;
    }

    // Choose native semantic HTML tag where applicable
    let tag = "div";
    let implicitRole = "";
    if (finalRole === "heading") {
      const lvl = Math.max(1, Math.min(6, node.effectiveHeadingLevel || 2));
      tag = `h${lvl}`;
      implicitRole = "heading";
    } else if (finalRole === "link" && node.href) {
      tag = "a";
      implicitRole = "link";
    } else if (A11Y_NATIVE_TAGS[finalRole]) {
      tag = A11Y_NATIVE_TAGS[finalRole];
      implicitRole = finalRole;
    }

    const key = node.id ? `n:${node.id}` : `s:${parentKey}:${finalRole || "box"}:${idxInParent}`;
    const el = this._acquireElement(key, tag, node.id);
    nextDomByKey.set(key, el);

    if (node.id) {
      setAttrIfChanged(el, "id", `ig-node-${node.id}`);
      this.liveIds.add(node.id);
    }
    this._applyRect(el, node, ctx);

    // Alert / Status -> live region (preserve interactive children such as Dismiss buttons)
    if (finalRole === "alert" || finalRole === "status") {
      setAttrIfChanged(el, "role", finalRole === "alert" ? "alert" : "status");
      setAttrIfChanged(el, "aria-live", finalRole === "alert" ? "assertive" : "polite");
      if (node.children.length > 0) {
        setAttrIfChanged(el, "aria-label", node.label || null);
        const childDoms = [];
        for (let i = 0; i < node.children.length; i++) {
          const domCh = this._reconcileNode(node.children[i], key, i, ctx, nextDomByKey);
          if (domCh) childDoms.push(domCh);
        }
        this._reconcileChildren(el, childDoms);
      } else {
        setAttrIfChanged(el, "aria-label", null);
        if (el.textContent !== node.label) el.textContent = node.label;
      }
      return el;
    }

    // Role attribute (omit redundant explicit role on native HTML5 semantic elements)
    if (finalRole && finalRole !== implicitRole) {
      setAttrIfChanged(el, "role", finalRole);
    } else if (finalRole === "search" && tag === "search") {
      setAttrIfChanged(el, "role", "search");
    } else {
      setAttrIfChanged(el, "role", null);
    }

    // Native <a href="...">
    if (tag === "a" && node.href) {
      setAttrIfChanged(el, "href", node.href);
    } else {
      setAttrIfChanged(el, "href", null);
    }

    // Heading: native <h1>..<h6> with textContent
    if (finalRole === "heading") {
      setAttrIfChanged(el, "aria-level", null);
      setAttrIfChanged(el, "aria-label", null);
      if (el.textContent !== node.label) el.textContent = node.label;
      return el;
    }

    // Make focusable/interactive elements programmatically focusable without entering sequential Tab order
    const wantTabIndex = Boolean((node.states & A11Y_STATE_FOCUSABLE) || A11Y_INTERACTIVE.has(finalRole));
    if (wantTabIndex) {
      setAttrIfChanged(el, "tabindex", "-1");
    } else {
      setAttrIfChanged(el, "tabindex", null);
    }

    // Role-specific required ARIA attributes
    if (finalRole === "checkbox" || finalRole === "switch" || finalRole === "radio") {
      const checked = (node.states & (A11Y_STATE_CHECKED | A11Y_STATE_SELECTED)) !== 0;
      setAttrIfChanged(el, "aria-checked", checked ? "true" : "false");
    } else {
      setAttrIfChanged(el, "aria-checked", null);
    }

    if (finalRole === "tab") {
      const selected = (node.states & A11Y_STATE_SELECTED) !== 0;
      setAttrIfChanged(el, "aria-selected", selected ? "true" : "false");
    } else {
      setAttrIfChanged(el, "aria-selected", null);
    }

    if (finalRole === "slider" || finalRole === "progressbar") {
      const mn = Number.isFinite(node.valMin) ? node.valMin : 0;
      const mx = (Number.isFinite(node.valMax) && node.valMax > mn) ? node.valMax : (mn + 100);
      const nw = Number.isFinite(node.valNow) ? Math.min(mx, Math.max(mn, node.valNow)) : mn;
      setAttrIfChanged(el, "aria-valuemin", String(Math.round(mn * 100) / 100));
      setAttrIfChanged(el, "aria-valuemax", String(Math.round(mx * 100) / 100));
      setAttrIfChanged(el, "aria-valuenow", String(Math.round(nw * 100) / 100));
    } else {
      setAttrIfChanged(el, "aria-valuemin", null);
      setAttrIfChanged(el, "aria-valuemax", null);
      setAttrIfChanged(el, "aria-valuenow", null);
    }

    if (finalRole === "combobox") {
      const expanded = (node.states & A11Y_STATE_EXPANDED) !== 0;
      setAttrIfChanged(el, "aria-expanded", expanded ? "true" : "false");
      const lbKey = `aux:cb:${node.id || node.synthId}`;
      const lbId = `ig-cb-list-${node.id || node.synthId}`;
      setAttrIfChanged(el, "aria-controls", lbId);
      const lb = this._acquireElement(lbKey, "div", 0);
      nextDomByKey.set(lbKey, lb);
      setAttrIfChanged(lb, "id", lbId);
      setAttrIfChanged(lb, "role", "listbox");
      setAttrIfChanged(lb, "aria-label", `${node.label || "Select"} options`);
      lb.hidden = true;
      ctx.auxElements.push(lb);
    } else {
      setAttrIfChanged(el, "aria-expanded", null);
      setAttrIfChanged(el, "aria-controls", null);
    }

    if (finalRole === "dialog" && (node.states & A11Y_STATE_MODAL)) {
      setAttrIfChanged(el, "aria-modal", "true");
      ctx.modalElements.push(el);
    } else {
      setAttrIfChanged(el, "aria-modal", null);
    }

    if (finalRole === "button" && (node.states & A11Y_STATE_PRESSED)) {
      setAttrIfChanged(el, "aria-pressed", "true");
    } else {
      setAttrIfChanged(el, "aria-pressed", null);
    }

    if ((node.states & A11Y_STATE_DISABLED) && A11Y_DISABLED_ALLOWED.has(finalRole)) {
      setAttrIfChanged(el, "aria-disabled", "true");
    } else {
      setAttrIfChanged(el, "aria-disabled", null);
    }

    const hasKids = node.children.length > 0;
    if (finalRole === "cell" || finalRole === "columnheader" || finalRole === "listitem") {
      setAttrIfChanged(el, "aria-label", null);
      if (hasKids) {
        const childDoms = [];
        for (let i = 0; i < node.children.length; i++) {
          const domCh = this._reconcileNode(node.children[i], key, i, ctx, nextDomByKey);
          if (domCh) childDoms.push(domCh);
        }
        this._reconcileChildren(el, childDoms);
      } else {
        if (el.textContent !== node.label) el.textContent = node.label;
      }
      return el;
    }

    // Leaf native <button> / <a href> use textContent (natural screen-reader name, no redundant aria-label)
    if (!hasKids && (tag === "button" || tag === "a") && node.label) {
      setAttrIfChanged(el, "aria-label", null);
      if (el.textContent !== node.label) el.textContent = node.label;
      return el;
    }

    if (node.label && finalRole) {
      setAttrIfChanged(el, "aria-label", node.label);
    } else {
      setAttrIfChanged(el, "aria-label", null);
    }

    if (finalRole === "textbox" && !hasKids) {
      if (el.textContent !== node.valStr) el.textContent = node.valStr;
      return el;
    }

    const childDoms = [];
    for (let i = 0; i < node.children.length; i++) {
      const domCh = this._reconcileNode(node.children[i], key, i, ctx, nextDomByKey);
      if (domCh) childDoms.push(domCh);
    }
    this._reconcileChildren(el, childDoms);
    return el;
  }

  _syncModalIsolation(modalElements) {
    // Clear ALL previously isolated elements (including those inside nested portal roots)
    for (const el of this._inertEls) {
      if (el) {
        if (el.inert) el.inert = false;
        if (el.getAttribute("aria-hidden") === "true") el.removeAttribute("aria-hidden");
      }
    }
    this._inertEls.clear();
    if (!modalElements || modalElements.length === 0) {
      return;
    }
    const activeModal = modalElements[modalElements.length - 1];
    // Walk from activeModal up to this.root, marking all non-ancestor siblings inert + aria-hidden
    let cur = activeModal;
    while (cur && cur !== this.root && cur.parentElement) {
      const parent = cur.parentElement;
      for (const sib of parent.children) {
        if (sib === cur) {
          if (sib.inert) sib.inert = false;
          if (sib.getAttribute("aria-hidden") === "true") sib.removeAttribute("aria-hidden");
        } else {
          sib.inert = true;
          sib.setAttribute("aria-hidden", "true");
          this._inertEls.add(sib);
        }
      }
      cur = parent;
    }
  }

  end() {
    const roots = [];
    for (const n of this.staged) {
      if (n.parentId && this.stagedById.has(n.parentId)) {
        this.stagedById.get(n.parentId).children.push(n);
      } else {
        roots.push(n);
      }
    }

    const tree = this._normalizeChildren(roots, "", false);

    // Compute heading order in document order (never skip > +1, ensure H1 present)
    let anyExplicitH1 = false;
    const scanH1 = (nodes) => {
      for (const n of nodes) {
        if (n.role === "heading" && n.headingLevel === 1) anyExplicitH1 = true;
        if (n.children.length > 0) scanH1(n.children);
      }
    };
    scanH1(tree);

    let lastLevel = 0;
    let hasH1 = false;
    const assignHeadings = (nodes) => {
      for (const n of nodes) {
        if (n.role === "heading") {
          let lvl = n.headingLevel >= 1 && n.headingLevel <= 6 ? n.headingLevel : 2;
          if (lastLevel === 0 && !anyExplicitH1) {
            lvl = 1;
          } else if (lastLevel > 0 && lvl > lastLevel + 1) {
            lvl = lastLevel + 1;
          }
          n.effectiveHeadingLevel = lvl;
          lastLevel = lvl;
          if (lvl === 1) hasH1 = true;
        }
        if (n.children.length > 0) assignHeadings(n.children);
      }
    };
    assignHeadings(tree);

    const cRect = this.canvas ? this.canvas.getBoundingClientRect() : { left: 0, top: 0, width: window.innerWidth || 1280, height: window.innerHeight || 800 };
    const ctx = {
      seenRegions: new Set(),
      seenToolbars: new Set(),
      seenMain: false,
      seenBanner: false,
      seenContentInfo: false,
      auxElements: [],
      modalElements: [],
      canvasLeft: cRect.left || 0,
      canvasTop: cRect.top || 0,
      canvasWidth: cRect.width || window.innerWidth || 1280,
      canvasHeight: cRect.height || window.innerHeight || 800,
    };
    this.liveIds.clear();
    const nextDomByKey = new Map();
    const topDoms = [];

    if (!hasH1) {
      const h1 = this._acquireElement("aux:page-h1", "h1", 0);
      nextDomByKey.set("aux:page-h1", h1);
      setAttrIfChanged(h1, "id", "ig-page-h1");
      const ttl = document.title || "Igni";
      if (h1.textContent !== ttl) h1.textContent = ttl;
      this._applyRect(h1, { x: 0, y: 0, w: 1, h: 1 }, ctx);
      topDoms.push(h1);
    }
    for (let i = 0; i < tree.length; i++) {
      const dom = this._reconcileNode(tree[i], "root", i, ctx, nextDomByKey);
      if (dom) topDoms.push(dom);
    }
    for (const aux of ctx.auxElements) {
      topDoms.push(aux);
    }

    this._reconcileChildren(this.root, topDoms);
    this.domByKey = nextDomByKey;

    // Avoid duplicate <main> landmark when app emits explicit IG_A11Y_ROLE_MAIN
    if (this.mainEl && this.mainEl.tagName.toLowerCase() !== "main") {
      setAttrIfChanged(this.mainEl, "role", ctx.seenMain ? null : "main");
    }

    this._syncModalIsolation(ctx.modalElements);
    this.setFocus(this.pendingFocus, this.pendingKbMode);
  }

  setFocus(focusedRaw, kbMode) {
    const id = focusedRaw >>> 0;
    this.lastFocusId = id;
    this.lastKbMode = Boolean(kbMode);
    if (id !== 0 && this.liveIds.has(id)) {
      const el = this.domByKey.get(`n:${id}`);
      const isTextInput = Boolean(this.callbacks.isTextInputFocused && this.callbacks.isTextInputFocused());
      if (isTextInput) {
        if (this.callbacks.onTextInputLabel && el) {
          this.callbacks.onTextInputLabel(el.getAttribute("aria-label") || "");
        }
        this.canvas.setAttribute("aria-activedescendant", `ig-node-${id}`);
        return;
      }
      if (kbMode && el && typeof el.focus === "function") {
        this.canvas.removeAttribute("aria-activedescendant");
        if (document.activeElement !== el) {
          this.syncingFocus = true;
          try { el.focus({ preventScroll: true }); } catch { try { el.focus(); } catch {} }
          this.syncingFocus = false;
        }
      } else {
        this.canvas.setAttribute("aria-activedescendant", `ig-node-${id}`);
      }
    } else {
      this.canvas.removeAttribute("aria-activedescendant");
    }
  }
}

const KEY_MAP = {
  Tab: 1, Enter: 2, Escape: 3, " ": 4, Backspace: 5, Delete: 6,
  ArrowLeft: 7, ArrowRight: 8, ArrowUp: 9, ArrowDown: 10,
  Home: 11, End: 12, PageUp: 13, PageDown: 14,
  "+": 15, "=": 15, "-": 16, "0": 17, F3: 18, F2: 19, F10: 20
};

function mapDomKey(ev) {
  if (KEY_MAP[ev.key] !== undefined) return KEY_MAP[ev.key];
  if (ev.key && ev.key.length === 1) return 0x100 + ev.key.charCodeAt(0);
  return 0;
}

function domMods(ev) {
  return (ev.shiftKey ? 1 : 0) | (ev.ctrlKey ? 2 : 0) | (ev.altKey ? 4 : 0) | (ev.metaKey ? 8 : 0);
}

function srgbToLin(c) {
  return c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4);
}

// Bits 0..1: weight (400/500/600/700), bit 2: monospace, bit 3: tabular-nums
function fontCss(slot, px) {
  const base = slot & 7;
  const mono = base >= 4;
  const weights = [400, 500, 600, 700];
  const w = weights[base & 3];
  const fam = mono
    ? '"JetBrains Mono", "Adwaita Mono", ui-monospace, SFMono-Regular, Menlo, monospace'
    : '"Adwaita Sans", "Inter", system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif';
  return `${w} ${px}px ${fam}`;
}

function clampLetterSpacingEm(em) {
  if (!Number.isFinite(em) || Math.abs(em) < 1e-5) return 0;
  return Math.max(-0.25, Math.min(1.0, em));
}

const EMOJI_QUICK_RE = /[\u{1F000}-\u{1FAFF}\u{231A}-\u{23FA}\u{25AA}-\u{25FE}\u{2600}-\u{27BF}\u{2B1B}-\u{2B55}\uFE0F\u20E3]/u;

function isEmojiPresCp(cp) {
  if (cp >= 0x1F300 && cp <= 0x1FAFF) return true;
  if (cp >= 0x1F1E6 && cp <= 0x1F1FF) return true;
  if (cp === 0x1F004 || cp === 0x1F0CF || cp === 0x1F18E || (cp >= 0x1F191 && cp <= 0x1F19A) || (cp >= 0x1F201 && cp <= 0x1F251)) return true;
  if ((cp >= 0x231A && cp <= 0x231B) || (cp >= 0x23E9 && cp <= 0x23EC) || cp === 0x23F0 || cp === 0x23F3) return true;
  if ((cp >= 0x25AA && cp <= 0x25FE) || (cp >= 0x2600 && cp <= 0x27BF) || cp === 0x2B1B || cp === 0x2B1C || cp === 0x2B50 || cp === 0x2B55) return true;
  return false;
}

function splitEmojiRuns(str) {
  if (!EMOJI_QUICK_RE.test(str)) return null;
  const cps = Array.from(str);
  const segs = [];
  let i = 0;
  while (i < cps.length) {
    let cluster = cps[i];
    const cp0 = cps[i].codePointAt(0);
    let forceEmoji = false;
    let forceText = false;
    let hasZwj = false;
    i++;
    if (cp0 >= 0x1F1E6 && cp0 <= 0x1F1FF && i < cps.length) {
      const cp1 = cps[i].codePointAt(0);
      if (cp1 >= 0x1F1E6 && cp1 <= 0x1F1FF) { cluster += cps[i++]; forceEmoji = true; }
    }
    while (i < cps.length) {
      const nxt = cps[i].codePointAt(0);
      if (nxt === 0xFE0F) { forceEmoji = true; cluster += cps[i++]; }
      else if (nxt === 0xFE0E) { forceText = true; cluster += cps[i++]; }
      else if ((nxt >= 0x1F3FB && nxt <= 0x1F3FF) || (nxt >= 0xE0020 && nxt <= 0xE007F) || nxt === 0x20E3) {
        forceEmoji = true; cluster += cps[i++];
      } else if (nxt === 0x200D) {
        const emojiBase = !forceText && (forceEmoji || isEmojiPresCp(cp0) || cp0 >= 0x2300);
        if (!emojiBase) break;
        hasZwj = true; cluster += cps[i++];
        if (i < cps.length) {
          const jcp = cps[i].codePointAt(0);
          if (isEmojiPresCp(jcp)) forceEmoji = true;
          cluster += cps[i++];
        }
      } else {
        break;
      }
    }
    const isEm = !forceText && (forceEmoji || isEmojiPresCp(cp0) || (hasZwj && cp0 >= 0x2300));
    if (segs.length > 0 && segs[segs.length - 1].isEmoji === isEm) {
      segs[segs.length - 1].text += cluster;
    } else {
      segs.push({ text: cluster, isEmoji: isEm });
    }
  }
  return segs;
}

class GlyphAtlas {
  constructor() {
    this.canvas = document.createElement("canvas");
    this.canvas.width = ATLAS_W;
    this.canvas.height = ATLAS_H;
    this.ctx = this.canvas.getContext("2d", { willReadFrequently: true });
    this.ctx.clearRect(0, 0, ATLAS_W, ATLAS_H);
    this.penX = 2;
    this.penY = 2;
    this.rowH = 0;
    this.dirty = false;
    this.dirtyX0 = ATLAS_W;
    this.dirtyY0 = ATLAS_H;
    this.dirtyX1 = 0;
    this.dirtyY1 = 0;
    this.overflowedThisFrame = false;
    this.uploadCount = 0;
    this.uploadBytes = 0;
    this.resetCount = 0;
    this.cache = new Map();
    this.measureCache = new Map();
    this.tabDigitCache = new Map();
  }

  _resetShelf() {
    this.ctx.clearRect(0, 0, ATLAS_W, ATLAS_H);
    this.cache.clear();
    this.penX = 2;
    this.penY = 2;
    this.rowH = 0;
    this.dirtyX0 = ATLAS_W;
    this.dirtyY0 = ATLAS_H;
    this.dirtyX1 = 0;
    this.dirtyY1 = 0;
    this.dirty = false;
    this.resetCount++;
  }

  beginFrame() {
    this.overflowedThisFrame = false;
    if (this.penY > ATLAS_H - 128) {
      this._resetShelf();
      return true;
    }
    return false;
  }

  _applyFontState(slot, physPx) {
    this.ctx.font = fontCss(slot, physPx);
  }

  _getTabDigitW(slot, physPx) {
    const tkey = `${slot & 7}:${physPx}`;
    let dw = this.tabDigitCache.get(tkey);
    if (dw === undefined) {
      let maxW = 0;
      for (let d = 0; d < 10; d++) {
        const w = this.ctx.measureText(String(d)).width;
        if (w > maxW) maxW = w;
      }
      if (this.tabDigitCache.size > 256) this.tabDigitCache.clear();
      this.tabDigitCache.set(tkey, maxW);
      dw = maxW;
    }
    return dw;
  }

  _hasAsciiDigit(str) {
    for (let i = 0; i < str.length; i++) {
      const c = str.charCodeAt(i);
      if (c >= 48 && c <= 57) return true;
    }
    return false;
  }

  measureRun(slot, logicalPx, scale, str, letterSpacingEm = 0) {
    const sc = (scale && scale >= 0.25) ? scale : 1;
    const physPx = Math.max(8, Math.round(logicalPx * sc));
    const lsEm = clampLetterSpacingEm(letterSpacingEm);
    const lsQ = lsEm !== 0 ? Math.round(lsEm * 10000) : 0;
    const key = `${slot}:${physPx}:${lsQ}:${str}`;
    let physW = this.measureCache.get(key);
    if (physW === undefined) {
      this._applyFontState(slot, physPx);
      const useTab = ((slot & 8) !== 0) && this._hasAsciiDigit(str);
      if (lsEm === 0 && !useTab) {
        physW = this.ctx.measureText(str).width;
      } else {
        const tabDigitW = useTab ? this._getTabDigitW(slot, physPx) : 0;
        if (lsEm === 0) {
          let acc = 0;
          let i = 0;
          while (i < str.length) {
            const c = str.charCodeAt(i);
            if (c >= 48 && c <= 57) {
              acc += tabDigitW;
              i++;
            } else {
              const s0 = i;
              i++;
              while (i < str.length) {
                const cc = str.charCodeAt(i);
                if (cc >= 48 && cc <= 57) break;
                i++;
              }
              acc += this.ctx.measureText(str.slice(s0, i)).width;
            }
          }
          physW = Math.max(0, acc);
        } else {
          const cps = Array.from(str);
          const lsPhys = lsEm * physPx;
          let acc = 0;
          for (let i = 0; i < cps.length; i++) {
            if (i > 0) acc += lsPhys;
            const cp = cps[i];
            if (useTab && cp.length === 1) {
              const c = cp.charCodeAt(0);
              if (c >= 48 && c <= 57) {
                acc += tabDigitW;
                continue;
              }
            }
            acc += this.ctx.measureText(cp).width;
          }
          physW = Math.max(0, acc);
        }
      }
      if (this.measureCache.size > 8192) this.measureCache.clear();
      this.measureCache.set(key, physW);
    }
    return physW / sc;
  }

  getRun(slot, logicalPx, scale, str, letterSpacingEm = 0) {
    const sc = (scale && scale >= 0.25) ? scale : 1;
    const physPx = Math.max(8, Math.round(logicalPx * sc));
    const lsEm = clampLetterSpacingEm(letterSpacingEm);
    const lsQ = lsEm !== 0 ? Math.round(lsEm * 10000) : 0;
    const key = `${slot}:${physPx}:${lsQ}:${str}`;
    let g = this.cache.get(key);
    if (g) return g;

    this._applyFontState(slot, physPx);
    const tm = this.ctx.measureText(str);
    const useTab = ((slot & 8) !== 0) && this._hasAsciiDigit(str);
    let items = null;
    let padL = 2;
    let padR = 2;
    let w = 1;
    if (lsEm === 0 && !useTab) {
      const bbL = Number.isFinite(tm.actualBoundingBoxLeft) ? Math.max(0, tm.actualBoundingBoxLeft) : 0;
      const bbR = Number.isFinite(tm.actualBoundingBoxRight) ? Math.max(tm.width, tm.actualBoundingBoxRight) : tm.width;
      padL = Math.max(2, Math.min(16, Math.ceil(bbL) + 1));
      padR = Math.max(2, Math.min(16, Math.ceil(Math.max(0, bbR - tm.width)) + 1));
      w = Math.min(ATLAS_W - 8, Math.max(1, Math.ceil(tm.width) + padL + padR));
    } else {
      const tabDigitW = useTab ? this._getTabDigitW(slot, physPx) : 0;
      items = [];
      let pen = 0;
      let minX = 0;
      let maxX = 0;
      const pushSeg = (seg, isDigit) => {
        const cm = this.ctx.measureText(seg);
        const cellW = isDigit ? tabDigitW : cm.width;
        const drawX = isDigit ? (pen + (tabDigitW - cm.width) * 0.5) : pen;
        const cL = Number.isFinite(cm.actualBoundingBoxLeft) ? Math.max(0, cm.actualBoundingBoxLeft) : 0;
        const cR = Number.isFinite(cm.actualBoundingBoxRight) ? Math.max(cm.width, cm.actualBoundingBoxRight) : cm.width;
        if (drawX - cL < minX) minX = drawX - cL;
        if (drawX + cR > maxX) maxX = drawX + cR;
        if (pen < minX) minX = pen;
        if (pen + cellW > maxX) maxX = pen + cellW;
        items.push({ text: seg, drawX });
        pen += cellW;
      };
      if (lsEm === 0) {
        let i = 0;
        while (i < str.length) {
          const c = str.charCodeAt(i);
          if (c >= 48 && c <= 57) {
            pushSeg(str[i], true);
            i++;
          } else {
            const s0 = i;
            i++;
            while (i < str.length) {
              const cc = str.charCodeAt(i);
              if (cc >= 48 && cc <= 57) break;
              i++;
            }
            pushSeg(str.slice(s0, i), false);
          }
        }
      } else {
        const cps = Array.from(str);
        const lsPhys = lsEm * physPx;
        for (let i = 0; i < cps.length; i++) {
          if (i > 0) pen += lsPhys;
          const cp = cps[i];
          const isDigit = useTab && cp.length === 1 && cp.charCodeAt(0) >= 48 && cp.charCodeAt(0) <= 57;
          pushSeg(cp, isDigit);
        }
      }
      const leftOverhang = Math.max(0, -minX);
      padL = Math.max(2, Math.min(ATLAS_W - 16, Math.ceil(leftOverhang) + 1));
      padR = 2;
      w = Math.min(ATLAS_W - 8, Math.max(1, Math.ceil(Math.max(0, maxX)) + padL + padR));
    }
    const lineH = Math.max(6, Math.round(Math.ceil(logicalPx * 1.38) * sc));
    const asc = (tm.fontBoundingBoxAscent > 0) ? tm.fontBoundingBoxAscent : (physPx * 0.78);
    const desc = (tm.fontBoundingBoxDescent > 0) ? tm.fontBoundingBoxDescent : (physPx * 0.22);
    const halfLead = Math.max(0, (lineH - (asc + desc)) * 0.5);
    const baselineOff = Math.round(halfLead) + Math.round(asc);
    const h = Math.min(ATLAS_H - 8, Math.max(lineH, Math.ceil(baselineOff + desc + 2)));

    if (this.penX + w + 2 > ATLAS_W) {
      this.penX = 2;
      this.penY += this.rowH + 2;
      this.rowH = 0;
    }
    if (this.penY + h + 2 > ATLAS_H && this.penY > 2) {
      this._resetShelf();
      this.overflowedThisFrame = true;
    }

    const x = this.penX;
    const y = this.penY;
    this.penX += w + 2;
    if (h > this.rowH) this.rowH = h;

    this.ctx.save();
    this.ctx.beginPath();
    this.ctx.rect(x, y, w, h);
    this.ctx.clip();
    this.ctx.fillStyle = "#ffffff";
    this.ctx.textBaseline = "alphabetic";
    if (!items) {
      this.ctx.fillText(str, x + padL, y + baselineOff);
    } else {
      const originX = x + padL;
      for (let i = 0; i < items.length; i++) {
        this.ctx.fillText(items[i].text, originX + items[i].drawX, y + baselineOff);
      }
    }
    this.ctx.restore();
    this.dirtyX0 = Math.min(this.dirtyX0, Math.max(0, x - 1));
    this.dirtyY0 = Math.min(this.dirtyY0, Math.max(0, y - 1));
    this.dirtyX1 = Math.max(this.dirtyX1, Math.min(ATLAS_W, x + w + 1));
    this.dirtyY1 = Math.max(this.dirtyY1, Math.min(ATLAS_H, y + h + 1));
    this.dirty = true;

    let hasColor = false;
    if (EMOJI_QUICK_RE.test(str)) {
      const img = this.ctx.getImageData(x, y, w, h).data;
      for (let pi = 0; pi < img.length; pi += 4) {
        const a = img[pi + 3];
        if (a > 24) {
          const r = img[pi], gv = img[pi + 1], b = img[pi + 2];
          const maxC = r > gv ? (r > b ? r : b) : (gv > b ? gv : b);
          const minC = r < gv ? (r < b ? r : b) : (gv < b ? gv : b);
          /* Monochrome text uses fillStyle="#ffffff"; detect both chromatic and shaded/grayscale color emoji */
          if ((maxC - minC) > 10 || (a > 180 && maxC < 225)) { hasColor = true; break; }
        }
      }
    }

    g = {
      w, h, padL, hasColor,
      u0: x / ATLAS_W, v0: y / ATLAS_H,
      u1: (x + w) / ATLAS_W, v1: (y + h) / ATLAS_H,
    };
    this.cache.set(key, g);
    return g;
  }

  getDirtySlice() {
    /* Align X bounds to 64-pixel boundaries (64 * 4 = 256 bytes) so WebGPU bytesPerRow is
     * always 256-byte aligned with zero extra copy while keeping uploads tight. */
    const rawX0 = Math.max(0, Math.min(ATLAS_W - 1, this.dirtyX0));
    const rawX1 = Math.max(rawX0 + 1, Math.min(ATLAS_W, this.dirtyX1));
    const x0 = rawX0 & ~63;
    const x1 = Math.min(ATLAS_W, (rawX1 + 63) & ~63);
    const w = Math.max(64, x1 - x0);
    const y0 = Math.max(0, Math.min(ATLAS_H - 1, this.dirtyY0));
    const y1 = Math.max(y0 + 1, Math.min(ATLAS_H, this.dirtyY1));
    const h = y1 - y0;
    const pixels = this.ctx.getImageData(x0, y0, w, h).data;
    /* Premultiply sRGB RGB by alpha before GPU upload so linear texture filtering around
     * transformed/scaled color emoji edges matches Vulkan's premultiplied RGBA8 atlas (0 dark halos). */
    for (let pi = 0; pi < pixels.length; pi += 4) {
      const a = pixels[pi + 3];
      if (a === 0) {
        pixels[pi] = 0; pixels[pi + 1] = 0; pixels[pi + 2] = 0;
      } else if (a < 255) {
        pixels[pi]     = (pixels[pi]     * a + 127) / 255 | 0;
        pixels[pi + 1] = (pixels[pi + 1] * a + 127) / 255 | 0;
        pixels[pi + 2] = (pixels[pi + 2] * a + 127) / 255 | 0;
      }
    }
    this.dirtyX0 = ATLAS_W;
    this.dirtyY0 = ATLAS_H;
    this.dirtyX1 = 0;
    this.dirtyY1 = 0;
    this.dirty = false;
    this.uploadCount++;
    this.uploadBytes += pixels.byteLength;
    return { x0, y0, w, h, pixels };
  }

  markFullDirty() {
    this.dirtyX0 = 0;
    this.dirtyY0 = 0;
    this.dirtyX1 = ATLAS_W;
    this.dirtyY1 = Math.min(ATLAS_H, Math.max(4, this.penY + this.rowH + 4));
    this.dirty = true;
  }
}

function isSoftwareRendererStr(s) {
  return /swiftshader|llvmpipe|lavapipe|software|microsoft basic render|mesa offscreen/i.test(s || "");
}

function parseGpuTierParam() {
  const p = new URLSearchParams(location.search).get("gpu");
  if (p === "software" || p === "sw") return 0;
  if (p === "low" || p === "low-power") return 1;
  if (p === "full") return 2;
  return null;
}

async function fetchText(url) {
  const r = await fetch(url);
  if (!r.ok) throw new Error(`HTTP ${r.status} fetching ${url}`);
  return r.text();
}

async function loadWasmModule(wasmUrl) {
  const resp = await fetch(wasmUrl, { credentials: "same-origin" });
  if (!resp.ok) throw new Error(`HTTP ${resp.status} fetching ${wasmUrl}`);
  if (typeof WebAssembly.compileStreaming === "function") {
    const ct = (resp.headers.get("content-type") || "").toLowerCase();
    if (ct.includes("application/wasm")) {
      try {
        const mod = await WebAssembly.compileStreaming(resp.clone());
        if (resp.body && typeof resp.body.cancel === "function") {
          resp.body.cancel().catch(() => {});
        }
        return mod;
      } catch {
        // Fall through to arrayBuffer + WebAssembly.compile
      }
    }
  }
  const bytes = await resp.arrayBuffer();
  return await WebAssembly.compile(bytes);
}

// ==================== Main Igni WASM Bootloader ====================

export async function mountIgni(canvas, opts = {}) {
  const wasmUrl       = opts.wasmUrl    || "./app.wasm";
  const shadersUrl    = opts.shadersUrl || "./shaders";
  // Start WASM fetch + streaming compilation immediately in parallel with GPU renderer module load
  const wasmModulePromise = loadWasmModule(wasmUrl);
  wasmModulePromise.catch(() => {});
  const rendererParam = new URLSearchParams(location.search).get("renderer");
  const forceGl2      = rendererParam === "webgl2" || rendererParam === "gl2";
  const forceWebGpu   = rendererParam === "webgpu";
  const canTryWebGpu  = !forceGl2 && ("gpu" in navigator);
  const webGpuModPromise = canTryWebGpu ? import("./igni_webgpu.js") : null;
  if (webGpuModPromise) webGpuModPromise.catch(() => {});
  const webGl2ModPromise = !canTryWebGpu ? import("./igni_webgl2.js") : null;
  if (webGl2ModPromise) webGl2ModPromise.catch(() => {});
  const gpuTierOverride = parseGpuTierParam();
  const rendererHelpers = {
    ATLAS_W,
    ATLAS_H,
    QUAD_BYTES,
    OP_BYTES,
    fetchText,
    isSoftwareRendererStr,
    srgbToLin,
    onShaderReady: () => {
      forcePresent = true;
      scheduleFn();
    },
  };
  let webOsMod = null;
  let webOsModPromise = null;
  function loadWebOs() {
    if (webOsMod) return Promise.resolve(webOsMod);
    if (!webOsModPromise) {
      webOsModPromise = import("./igni_web_os.js").then((mod) => {
        webOsMod = mod;
        return mod;
      }).catch((err) => {
        webOsModPromise = null;
        throw err;
      });
    }
    return webOsModPromise;
  }
  const dec           = new TextDecoder();
  const enc           = new TextEncoder();
  const externalImages = new Map();
  let nextExternalImgId = 1;
  function registerExternalImage(source, autoClose = false) {
    if (!source) return 0;
    const id = nextExternalImgId++;
    externalImages.set(id, { source, autoClose: Boolean(autoClose) });
    return id;
  }
  function unregisterExternalImage(id) {
    const rec = externalImages.get(id >>> 0);
    if (!rec) return;
    if (rec.autoClose && rec.source && typeof rec.source.close === "function") {
      try { rec.source.close(); } catch {}
    }
    externalImages.delete(id >>> 0);
  }

  canvas.style.touchAction = "none";

  // Hidden hierarchical WAI-ARIA accessibility mirror synced from C11 core
  const hostParent = document.getElementById("igni-main") || canvas.closest("main") || canvas.parentElement || document.body;

  // Transparent full-bleed input <div> over pointer-events:none <canvas>:
  // eliminates bogus browser "Copy image" / "Save image as..." context items on empty space
  // while keeping exact canvas device-pixel-content-box sizing untouched.
  const surfaceParent = canvas.parentElement || hostParent;
  if (surfaceParent && surfaceParent !== document.body) {
    const pos = window.getComputedStyle ? window.getComputedStyle(surfaceParent).position : "";
    if (pos === "static") surfaceParent.style.position = "relative";
  }
  let inputSurface = surfaceParent ? surfaceParent.querySelector(".ig-input-surface") : null;
  if (!inputSurface) {
    inputSurface = document.createElement("div");
    inputSurface.className = "ig-input-surface";
    inputSurface.style.cssText =
      "position:absolute;inset:0;width:100%;height:100%;touch-action:none;" +
      "outline:none;background:transparent;user-select:none;-webkit-user-select:none;";
    const surfLabel = canvas.getAttribute("aria-label") || "Igni interactive surface";
    inputSurface.setAttribute("tabindex", "0");
    inputSurface.setAttribute("role", "group");
    inputSurface.setAttribute("aria-label", surfLabel);
    const owns = canvas.getAttribute("aria-owns");
    if (owns) {
      inputSurface.setAttribute("aria-owns", owns);
      canvas.removeAttribute("aria-owns");
    }
    canvas.removeAttribute("tabindex");
    canvas.setAttribute("aria-hidden", "true");
    canvas.style.pointerEvents = "none";
    if (surfaceParent) {
      if (canvas.nextSibling) surfaceParent.insertBefore(inputSurface, canvas.nextSibling);
      else surfaceParent.appendChild(inputSurface);
    }
  } else {
    canvas.removeAttribute("tabindex");
    canvas.setAttribute("aria-hidden", "true");
    canvas.style.pointerEvents = "none";
  }

  let a11yRoot = document.getElementById("ig-a11y-root");
  if (!a11yRoot) {
    a11yRoot = document.createElement("div");
    a11yRoot.id = "ig-a11y-root";
    a11yRoot.className = "ig-a11y-overlay";
    a11yRoot.style.cssText = "position:fixed;inset:0;width:100%;height:100%;pointer-events:none;overflow:hidden;margin:0;padding:0;border:0;";
    hostParent.appendChild(a11yRoot);
  }
  const skipLink = document.getElementById("ig-skip-to-main");
  let wasm = null;
  let inst = null;
  let scheduleFn = () => {};
  let renderNowFn = () => scheduleFn();
  let forcePresent = true;
  let inNativeClipboardEvent = false;
  let clipWriteSeq = 0;
  let hasUserThemeOverride = false;
  const storageGet = (k) => { try { return window.localStorage ? window.localStorage.getItem(k) : null; } catch { return null; } };
  const storageSet = (k, v) => { try { if (window.localStorage) window.localStorage.setItem(k, v); } catch {} };
  const storageDel = (k) => { try { if (window.localStorage) window.localStorage.removeItem(k); } catch {} };

  let vkProxy = null;
  const a11yBridge = new AriaBridge(inputSurface, a11yRoot, document.getElementById("igni-main"), {
    onActivate: (nodeId) => {
      if (wasm && wasm.ig_wasm_a11y_activate) {
        wasm.ig_wasm_a11y_activate(nodeId >>> 0);
        scheduleFn();
      }
    },
    onFocus: (nodeId) => {
      if (wasm && wasm.ig_wasm_a11y_focus) {
        wasm.ig_wasm_a11y_focus(nodeId >>> 0);
        scheduleFn();
      }
    },
    isTextInputFocused: () => Boolean(wasm && wasm.ig_wasm_focus_is_text_input && wasm.ig_wasm_focus_is_text_input() !== 0),
    onTextInputLabel: (lbl) => {
      if (vkProxy && lbl) vkProxy.setAttribute("aria-label", lbl);
    },
  });

  // Synchronized transparent IME / dead-key / mobile virtual-keyboard proxy (desktop + mobile)
  vkProxy = document.getElementById("ig-vk-proxy");
  if (!vkProxy) {
    vkProxy = document.createElement("textarea");
    vkProxy.id = "ig-vk-proxy";
    vkProxy.tabIndex = -1;
    vkProxy.setAttribute("aria-label", "Text input");
    vkProxy.setAttribute("autocapitalize", "off");
    vkProxy.setAttribute("autocorrect", "off");
    vkProxy.setAttribute("autocomplete", "off");
    vkProxy.setAttribute("spellcheck", "false");
    vkProxy.setAttribute("enterkeyhint", "done");
    vkProxy.style.cssText =
      "position:fixed;left:0;top:0;width:1px;height:1px;opacity:0;pointer-events:none;" +
      "border:0;padding:0;margin:0;overflow:hidden;clip-path:inset(50%);font-size:16px;" +
      "color:#f1f3fa;background:#0b0e13;resize:none;";
    hostParent.appendChild(vkProxy);
  }

  let atlas = null;

  let renderer = null;
  if (webGpuModPromise) {
    try {
      const { createWebGPURenderer } = await webGpuModPromise;
      renderer = await createWebGPURenderer(canvas, shadersUrl, forceWebGpu, gpuTierOverride, rendererHelpers);
    } catch (err) {
      if (forceWebGpu) {
        console.error("WebGPU init failed:", err && err.message ? err.message : String(err));
      }
      renderer = null;
    }
  }
  if (!renderer) {
    const { createWebGL2Renderer } = await (webGl2ModPromise || import("./igni_webgl2.js"));
    renderer = await createWebGL2Renderer(canvas, shadersUrl, () => {
      if (atlas) atlas.markFullDirty();
      forcePresent = true;
      scheduleFn();
    }, gpuTierOverride, rendererHelpers);
  }
  let currentGpuTier = (gpuTierOverride !== null)
    ? gpuTierOverride
    : (renderer.detectedGpuTier !== undefined ? renderer.detectedGpuTier : 2);

  // Construct software-backed GlyphAtlas strictly AFTER GPU renderer selection
  // so no probe or fallback can poison Canvas2D SharedImage state.
  atlas = new GlyphAtlas();

  let mem  = null;
  let routerMode = (opts.routeMode === "history") ? 1 : 0;
  const resolvedWasmUrl = new URL(wasmUrl, window.location.href);
  const wasmFileName = resolvedWasmUrl.pathname.split("/").pop() || "app.wasm";
  const chunkFilePrefix = wasmFileName.replace(/\.wasm$/i, "");
  const chunksBaseUrl = opts.chunksUrl || new URL("./chunks", resolvedWasmUrl).href.replace(/\/$/, "");
  const routeBaseUrl = new URL("./", resolvedWasmUrl).href.replace(/\/$/, "");

  const pendingDebug = Object.create(null);
  const hostCtx = {
    getMemory:    () => mem,
    getExports:   () => wasm,
    getTable:     () => (wasm ? wasm.__indirect_function_table : null),
    getInstance:  () => inst,
    readUtf8:     (ptr, len) => (mem && ptr && len > 0 ? dec.decode(new Uint8Array(mem.buffer, ptr >>> 0, len >>> 0)) : ""),
    allocUtf8:    (str) => {
      const bytes = enc.encode(String(str || ""));
      if (bytes.length === 0) return { ptr: 0, len: 0, free: () => {} };
      if (wasm && wasm.malloc) {
        const ptr = wasm.malloc(bytes.length + 1) >>> 0;
        if (ptr) {
          const view = new Uint8Array(mem.buffer, ptr, bytes.length + 1);
          view.set(bytes, 0);
          view[bytes.length] = 0;
          return { ptr, len: bytes.length, free: () => { if (wasm && wasm.free) wasm.free(ptr); } };
        }
      }
      if (wasm && wasm.ig_wasm_scratch_ptr) {
        const ptr = wasm.ig_wasm_scratch_ptr() >>> 0;
        const n = Math.min(bytes.length, 3900);
        new Uint8Array(mem.buffer, ptr, n).set(bytes.subarray(0, n));
        return { ptr, len: n, free: () => {} };
      }
      return { ptr: 0, len: 0, free: () => {} };
    },
    schedule:     () => scheduleFn(),
    renderNow:    () => renderNowFn(),
    getRouteBase: () => routeBaseUrl,
    loadChunk:    (name) => ensureChunkInstantiated(name).then((rec) => rec ? rec.instance.exports : null),
    setDebug:     (k, v) => { if (window.__igni) window.__igni[k] = v; else pendingDebug[k] = v; },
  };
  const ext = (typeof opts.extraImports === "function")
    ? (opts.extraImports(hostCtx) || {})
    : (opts.extraImports || {});
  const extraEnv = (ext.env && typeof ext.env === "object") ? ext.env : {};

  const chunkCompiled = new Map();      // chunkName -> Promise<WebAssembly.Module>
  const chunkCompiledMod = new Map();   // chunkName -> resolved WebAssembly.Module (for sync instantiation)
  const chunkInstantiated = new Map();  // chunkName -> { instance, entryIdxMap: Map<string, number> }
  const chunkPendingLoad = new Map();   // chunkName -> Promise<{ instance, entryIdxMap }>
  const chunkTimings = {};              // chunkName -> { fetchMs, instMs, bytes }
  const hostGotFuncIdx = new Map();     // fnName -> tableIdx
  let syncInstantiatedChunks = 0;

  const CHUNK_NAME_RE = /^[a-zA-Z0-9_-]{1,64}$/;
  const CHUNK_ENTRY_RE = /^[a-zA-Z0-9_]{1,96}$/;
  const MAX_CHUNK_MEM_BYTES = 64 * 1024 * 1024;
  const MAX_CHUNK_TBL_ELEMS = 65536;
  const MAX_CHUNK_MEM_ALIGN = 65536;

  function readUleb128(bytes, pos) {
    let val = 0, shift = 0;
    for (let i = 0; i < 5; i++) {
      if (pos >= bytes.length) {
        throw new Error("Truncated ULEB128 in dylink.0 section");
      }
      const b = bytes[pos++];
      if (i === 4 && (b & 0xf0) !== 0) {
        throw new Error("Overlong ULEB128 in dylink.0 section");
      }
      val |= (b & 0x7f) << shift;
      if ((b & 0x80) === 0) {
        return [val >>> 0, pos];
      }
      shift += 7;
    }
    throw new Error("Overlong ULEB128 in dylink.0 section");
  }

  function parseDylink0(mod) {
    const secs = WebAssembly.Module.customSections(mod, "dylink.0");
    if (!secs || secs.length === 0) {
      return { memSize: 0, memAlign: 4, tblSize: 0, tblAlign: 0 };
    }
    const buf = new Uint8Array(secs[0]);
    let pos = 0;
    let memSize = 0, memAlign = 4, tblSize = 0, tblAlign = 0;
    while (pos < buf.length) {
      const kind = buf[pos++];
      let subLen;
      [subLen, pos] = readUleb128(buf, pos);
      const end = pos + subLen;
      if (end > buf.length) {
        throw new Error(`Invalid dylink.0 subsection length (${subLen} past ${buf.length})`);
      }
      if (kind === 1) { // WASM_DYLINK_MEM_INFO
        [memSize, pos]  = readUleb128(buf, pos);
        [memAlign, pos] = readUleb128(buf, pos);
        [tblSize, pos]  = readUleb128(buf, pos);
        if (pos < end) [tblAlign, pos] = readUleb128(buf, pos);
        if (pos > end) {
          throw new Error("Invalid dylink.0 WASM_DYLINK_MEM_INFO bounds");
        }
      }
      pos = end;
    }
    if (memSize > MAX_CHUNK_MEM_BYTES) {
      throw new Error(`Chunk memory size ${memSize} exceeds limit (${MAX_CHUNK_MEM_BYTES})`);
    }
    if (tblSize > MAX_CHUNK_TBL_ELEMS) {
      throw new Error(`Chunk table size ${tblSize} exceeds limit (${MAX_CHUNK_TBL_ELEMS})`);
    }
    if (memAlign > 16) {
      throw new Error(`Chunk memory alignment 2^${memAlign} exceeds limit (${MAX_CHUNK_MEM_ALIGN})`);
    }
    return { memSize, memAlign, tblSize, tblAlign };
  }

  function prefetchRouteChunk(chunkName) {
    if (typeof chunkName !== "string" || !CHUNK_NAME_RE.test(chunkName)) {
      return Promise.reject(new Error(`Invalid chunk name '${String(chunkName)}'`));
    }
    if (chunkCompiled.has(chunkName)) return chunkCompiled.get(chunkName);
    const url = `${chunksBaseUrl}/${chunkFilePrefix}_${chunkName}.wasm`;
    const t0 = performance.now();
    const p = (async () => {
      const resp = await fetch(url);
      if (!resp.ok) throw new Error(`HTTP ${resp.status} fetching ${url}`);
      let mod = null;
      let byteLen = Number(resp.headers.get("content-length") || 0);
      if (typeof WebAssembly.compileStreaming === "function") {
        const ct = (resp.headers.get("content-type") || "").toLowerCase();
        if (ct.includes("application/wasm")) {
          try {
            mod = await WebAssembly.compileStreaming(resp.clone());
            if (resp.body && typeof resp.body.cancel === "function") {
              resp.body.cancel().catch(() => {});
            }
          } catch {
            mod = null;
          }
        }
      }
      if (!mod) {
        const buf = await resp.arrayBuffer();
        byteLen = buf.byteLength;
        mod = await WebAssembly.compile(buf);
      }
      chunkTimings[chunkName] = {
        fetchMs: Math.round((performance.now() - t0) * 100) / 100,
        instMs: 0,
        bytes: byteLen,
      };
      chunkCompiledMod.set(chunkName, mod);
      return mod;
    })().catch((err) => {
      chunkCompiled.delete(chunkName);
      chunkCompiledMod.delete(chunkName);
      throw err;
    });
    chunkCompiled.set(chunkName, p);
    return p;
  }

  function getChunkEntryIdx(rec, entryName) {
    if (typeof entryName !== "string" || !CHUNK_ENTRY_RE.test(entryName)) {
      throw new Error(`Invalid chunk entry '${String(entryName)}'`);
    }
    if (rec.entryIdxMap.has(entryName)) return rec.entryIdxMap.get(entryName);
    const fn = Object.prototype.hasOwnProperty.call(rec.instance.exports, entryName)
      ? rec.instance.exports[entryName]
      : undefined;
    if (typeof fn !== "function") {
      throw new Error(`Chunk missing exported entry '${entryName}'`);
    }
    const tbl = wasm.__indirect_function_table;
    const idx = tbl.length;
    tbl.grow(1);
    tbl.set(idx, fn);
    rec.entryIdxMap.set(entryName, idx);
    return idx;
  }

  function instantiateChunkSync(chunkName, mod) {
    if (chunkInstantiated.has(chunkName)) return chunkInstantiated.get(chunkName);
    const tInst0 = performance.now();
    const info = parseDylink0(mod);
    const align = Math.max(16, 1 << (info.memAlign || 4));
    if (info.memSize > MAX_CHUNK_MEM_BYTES || info.tblSize > MAX_CHUNK_TBL_ELEMS ||
        align < 16 || align > MAX_CHUNK_MEM_ALIGN || (align & (align - 1)) !== 0) {
      throw new Error(`Invalid dylink.0 layout for chunk '${chunkName}'`);
    }
    let rawPtr = 0;
    let memBase = 0;
    if (info.memSize > 0) {
      if (!wasm.malloc) throw new Error("Main WASM must export malloc() for dynamic chunks");
      rawPtr = wasm.malloc(info.memSize + align) >>> 0;
      if (!rawPtr) throw new Error(`OOM allocating ${info.memSize}B for chunk '${chunkName}'`);
    }
    try {
      if (info.memSize > 0) {
        memBase = ((rawPtr + align - 1) & ~(align - 1)) >>> 0;
        new Uint8Array(mem.buffer, memBase, info.memSize).fill(0);
      }
      const tbl = wasm.__indirect_function_table;
      if (!tbl) throw new Error("Main WASM must export __indirect_function_table for dynamic chunks");
      const tblBase = tbl.length;
      if (info.tblSize > 0) tbl.grow(info.tblSize);

      const env = buildSharedEnv();
      env.__stack_pointer = wasm.__stack_pointer;
      env.__memory_base   = new WebAssembly.Global({ value: "i32", mutable: false }, memBase);
      env.__table_base    = new WebAssembly.Global({ value: "i32", mutable: false }, tblBase);
      env.ig_wasm_sinf    = Math.sin;
      env.ig_wasm_cosf    = Math.cos;
      env.ig_wasm_atan2f  = Math.atan2;
      env.ig_wasm_expf    = Math.exp;
      env.ig_wasm_powf    = Math.pow;
      env.ig_wasm_js_now_ms = () => performance.now();
      env.ig_wasm_js_wall_clock_ms = () => Date.now();
      env.ig_wasm_js_tz_offset_min = () => -new Date().getTimezoneOffset();

      const gotFunc = {};
      const gotMem  = {};
      const missing = [];
      for (const imp of WebAssembly.Module.imports(mod)) {
        if (imp.module === "env") {
          if (env[imp.name] === undefined) missing.push(`env.${imp.name}`);
        } else if (imp.module === "GOT.func") {
          const target = env[imp.name];
          if (typeof target !== "function") {
            missing.push(`GOT.func.${imp.name}`);
          } else {
            let idx = hostGotFuncIdx.get(imp.name);
            if (idx === undefined) {
              idx = tbl.length;
              tbl.grow(1);
              tbl.set(idx, target);
              hostGotFuncIdx.set(imp.name, idx);
            }
            gotFunc[imp.name] = new WebAssembly.Global({ value: "i32", mutable: true }, idx);
          }
        } else if (imp.module === "GOT.mem") {
          const g = wasm[imp.name];
          if (g instanceof WebAssembly.Global) {
            gotMem[imp.name] = new WebAssembly.Global({ value: "i32", mutable: true }, g.value | 0);
          } else if (typeof g === "number") {
            gotMem[imp.name] = new WebAssembly.Global({ value: "i32", mutable: true }, g);
          } else {
            missing.push(`GOT.mem.${imp.name}`);
          }
        } else {
          missing.push(`${imp.module}.${imp.name}`);
        }
      }
      if (missing.length > 0) {
        throw new Error(`Chunk '${chunkName}' unresolved imports: ${missing.join(", ")}`);
      }

      const inst = new WebAssembly.Instance(mod, { env, "GOT.func": gotFunc, "GOT.mem": gotMem });
      if (typeof inst.exports.__wasm_apply_data_relocs === "function") {
        inst.exports.__wasm_apply_data_relocs();
      }
      if (typeof inst.exports.__wasm_call_ctors === "function") {
        inst.exports.__wasm_call_ctors();
      }
      const instMs = Math.round((performance.now() - tInst0) * 100) / 100;
      if (chunkTimings[chunkName]) chunkTimings[chunkName].instMs = instMs;
      const rec = { instance: inst, entryIdxMap: new Map() };
      chunkInstantiated.set(chunkName, rec);
      if (window.__igni) {
        window.__igni.loadedChunks = Array.from(chunkInstantiated.keys());
        window.__igni.chunkTimings = chunkTimings;
      }
      return rec;
    } catch (err) {
      if (rawPtr && wasm.free) wasm.free(rawPtr);
      throw err;
    }
  }

  function ensureChunkInstantiated(chunkName) {
    if (typeof chunkName !== "string" || !CHUNK_NAME_RE.test(chunkName)) {
      return Promise.reject(new Error(`Invalid chunk name '${String(chunkName)}'`));
    }
    if (chunkInstantiated.has(chunkName)) {
      return Promise.resolve(chunkInstantiated.get(chunkName));
    }
    if (chunkPendingLoad.has(chunkName)) {
      return chunkPendingLoad.get(chunkName);
    }
    const p = (async () => {
      const mod = chunkCompiledMod.get(chunkName) || await prefetchRouteChunk(chunkName);
      return instantiateChunkSync(chunkName, mod);
    })().finally(() => {
      chunkPendingLoad.delete(chunkName);
    });
    chunkPendingLoad.set(chunkName, p);
    return p;
  }

  function buildSharedEnv() {
    const env = {
      memory: mem,
      __indirect_function_table: wasm.__indirect_function_table,
      floorf: Math.floor, ceilf: Math.ceil, sqrtf: Math.sqrt, fabsf: Math.abs,
      fmaxf: Math.max, fminf: Math.min, roundf: Math.round,
      sinf: Math.sin, cosf: Math.cos, powf: Math.pow, expf: Math.exp, atan2f: Math.atan2,
      fmodf: (x, y) => (y === 0 ? 0 : x % y),
      sin: Math.sin, cos: Math.cos, sqrt: Math.sqrt, pow: Math.pow,
      floor: Math.floor, ceil: Math.ceil, round: Math.round, fabs: Math.abs,
      exp: Math.exp, log: Math.log, atan2: Math.atan2,
    };
    for (const [k, v] of Object.entries(extraEnv)) {
      env[k] = v;
    }
    for (const [k, v] of Object.entries(wasm)) {
      if (typeof v === "function") env[k] = v;
    }
    return env;
  }

  const imports = {
    env: {
      ...extraEnv,
      ig_wasm_sinf:   Math.sin,
      ig_wasm_cosf:   Math.cos,
      ig_wasm_atan2f: Math.atan2,
      ig_wasm_expf:   Math.exp,
      ig_wasm_powf:   Math.pow,
      ig_wasm_js_now_ms: () => performance.now(),
      ig_wasm_js_wall_clock_ms: () => Date.now(),
      ig_wasm_js_tz_offset_min: () => -new Date().getTimezoneOffset(),
      ig_wasm_js_clipboard_set: (ptr, len) => {
        const str = dec.decode(new Uint8Array(mem.buffer, ptr, len));
        clipWriteSeq++;
        window.__igniLastClipboard = str;
        if (!inNativeClipboardEvent && navigator.clipboard && typeof navigator.clipboard.writeText === "function") {
          navigator.clipboard.writeText(str).catch(() => {});
        }
      },
      ig_wasm_js_set_hash: (ptr, len) => {
        const next = dec.decode(new Uint8Array(mem.buffer, ptr, len)) || "#/";
        const cur = window.location.hash || "#/";
        if (cur !== next) {
          try {
            window.history.pushState(null, "", next);
          } catch {
            window.location.hash = next;
          }
        }
      },
      ig_wasm_js_set_title: (ptr, len) => {
        const t = dec.decode(new Uint8Array(mem.buffer, ptr, len));
        if (t) {
          document.title = t;
          a11yBridge.announce(t);
        }
      },
      ig_wasm_js_router_sync: (urlPtr, urlLen, titlePtr, titleLen, mode, replace) => {
        routerMode = mode | 0;
        const nextUrl = urlLen > 0 ? dec.decode(new Uint8Array(mem.buffer, urlPtr, urlLen)) : (routerMode === 1 ? "/" : "#/");
        const title   = titleLen > 0 ? dec.decode(new Uint8Array(mem.buffer, titlePtr, titleLen)) : "";
        if (title) {
          document.title = title;
          a11yBridge.announce(title);
        }
        if (routerMode === 1) {
          const cur = window.location.pathname + window.location.hash;
          if (cur !== nextUrl) {
            try {
              if (replace) window.history.replaceState(null, "", nextUrl);
              else         window.history.pushState(null, "", nextUrl);
            } catch { /* ignore SecurityError on opaque/file origins */ }
          }
        } else {
          const cur = window.location.hash || "#/";
          if (cur !== nextUrl) {
            try {
              if (replace) window.history.replaceState(null, "", nextUrl);
              else         window.history.pushState(null, "", nextUrl);
            } catch {
              window.location.hash = nextUrl;
            }
          }
        }
      },
      ig_wasm_js_chunk_prefetch: (chunkPtr, chunkLen, entryPtr, entryLen) => {
        (void 0, entryPtr, entryLen);
        const name = chunkLen > 0 ? dec.decode(new Uint8Array(mem.buffer, chunkPtr, chunkLen)) : "";
        if (CHUNK_NAME_RE.test(name)) prefetchRouteChunk(name).catch(() => {});
      },
      ig_wasm_js_chunk_request: (chunkPtr, chunkLen, entryPtr, entryLen) => {
        const name  = chunkLen > 0 ? dec.decode(new Uint8Array(mem.buffer, chunkPtr, chunkLen)) : "";
        const entry = entryLen > 0 ? dec.decode(new Uint8Array(mem.buffer, entryPtr, entryLen)) : `ig_chunk_${name}_mount`;
        if (!CHUNK_NAME_RE.test(name) || !CHUNK_ENTRY_RE.test(entry)) {
          console.error(`Igni chunk rejected invalid name/entry: '${name}' / '${entry}'`);
          if (name) {
            Promise.resolve().then(() => {
              if (wasm && wasm.ig_wasm_on_chunk_error) {
                const sp = wasm.ig_wasm_scratch_ptr();
                const nb = enc.encode(name);
                const n  = Math.min(nb.length, 95);
                const eb = enc.encode("Invalid chunk name or entry");
                const en = Math.min(eb.length, 250);
                const view = new Uint8Array(mem.buffer);
                view.set(nb.subarray(0, n), sp);
                view.set(eb.subarray(0, en), sp + 128);
                wasm.ig_wasm_on_chunk_error(sp, n, sp + 128, en);
                scheduleFn();
              }
            });
          }
          return 0;
        }
        const reportChunkErrorAsync = (err) => {
          Promise.resolve().then(() => {
            if (wasm && wasm.ig_wasm_on_chunk_error) {
              const sp = wasm.ig_wasm_scratch_ptr();
              const nb = enc.encode(name);
              const n  = Math.min(nb.length, 95);
              const eb = enc.encode(err && err.message ? err.message : String(err));
              const en = Math.min(eb.length, 250);
              const view = new Uint8Array(mem.buffer);
              view.set(nb.subarray(0, n), sp);
              view.set(eb.subarray(0, en), sp + 128);
              wasm.ig_wasm_on_chunk_error(sp, n, sp + 128, en);
              scheduleFn();
            }
          });
        };
        const cached = chunkInstantiated.get(name);
        if (cached) {
          try {
            return getChunkEntryIdx(cached, entry) >>> 0;
          } catch (err) {
            console.error(`Igni chunk '${name}' entry error:`, err);
            reportChunkErrorAsync(err);
            return 0;
          }
        }
        const compiledMod = chunkCompiledMod.get(name);
        if (compiledMod) {
          try {
            const rec = instantiateChunkSync(name, compiledMod);
            syncInstantiatedChunks++;
            if (window.__igni) window.__igni.syncInstantiatedChunks = syncInstantiatedChunks;
            return getChunkEntryIdx(rec, entry) >>> 0;
          } catch (err) {
            console.error(`Igni chunk '${name}' sync instantiate error:`, err);
            reportChunkErrorAsync(err);
            return 0;
          }
        }
        ensureChunkInstantiated(name)
          .then((rec) => {
            const idx = getChunkEntryIdx(rec, entry);
            if (wasm && wasm.ig_wasm_on_chunk_ready) {
              const sp = wasm.ig_wasm_scratch_ptr();
              const nb = enc.encode(name);
              const n  = Math.min(nb.length, 95);
              new Uint8Array(mem.buffer, sp, n).set(nb.subarray(0, n));
              wasm.ig_wasm_on_chunk_ready(sp, n, idx >>> 0);
              scheduleFn();
            }
          })
          .catch((err) => {
            console.error(`Igni chunk '${name}' load failed:`, err);
            if (wasm && wasm.ig_wasm_on_chunk_error) {
              const sp = wasm.ig_wasm_scratch_ptr();
              const nb = enc.encode(name);
              const n  = Math.min(nb.length, 95);
              const eb = enc.encode(err && err.message ? err.message : String(err));
              const en = Math.min(eb.length, 250);
              const view = new Uint8Array(mem.buffer);
              view.set(nb.subarray(0, n), sp);
              view.set(eb.subarray(0, en), sp + 128);
              wasm.ig_wasm_on_chunk_error(sp, n, sp + 128, en);
              scheduleFn();
            }
          });
        return 0;
      },
      ig_wasm_js_open_url: (ptr, len) => {
        const url = sanitizeHref(dec.decode(new Uint8Array(mem.buffer, ptr, len)));
        if (!url) return 0;
        const isMail = url.startsWith("mailto:");
        const isHash = url.startsWith("#");
        const isRel  = url.startsWith("/");
        let targetUrl = url;
        if (isHash || isRel) {
          try { targetUrl = new URL(url, window.location.href).href; } catch { return 0; }
        }
        window.__igniLastOpenedUrl = targetUrl;
        try {
          if (isMail) {
            const a = document.createElement("a");
            a.href = targetUrl;
            a.style.display = "none";
            document.body.appendChild(a);
            a.click();
            a.remove();
            return 1;
          }
          window.open(targetUrl, "_blank", "noopener,noreferrer");
          return 1;
        } catch {
          return 0;
        }
      },
      ig_wasm_js_resolve_url: (urlPtr, urlLen, outPtr, outCap) => {
        if (!urlPtr || urlLen === 0 || !outPtr || outCap === 0) return 0;
        const url = sanitizeHref(dec.decode(new Uint8Array(mem.buffer, urlPtr, urlLen)));
        if (!url) return 0;
        let resolved = url;
        if (url.startsWith("#") || url.startsWith("/")) {
          try { resolved = new URL(url, window.location.href).href; } catch { return 0; }
        }
        const bytes = enc.encode(resolved);
        if (bytes.length === 0 || bytes.length > outCap) return 0;
        new Uint8Array(mem.buffer, outPtr, bytes.length).set(bytes);
        return bytes.length >>> 0;
      },
      ig_wasm_js_measure_run: (slot, logicalPx, scale, lsEm, ptr, len) => {
        const str = dec.decode(new Uint8Array(mem.buffer, ptr, len));
        return atlas.measureRun(slot, logicalPx, scale, str, lsEm);
      },
      ig_wasm_js_emit_run: (slot, logicalPx, scale, lsEm, pxX, pxY, r, g, b, a, stemDark, ptr, len) => {
        const str = dec.decode(new Uint8Array(mem.buffer, ptr, len));
        const segs = splitEmojiRuns(str);
        if (!segs || segs.length <= 1) {
          const run = atlas.getRun(slot, logicalPx, scale, str, lsEm);
          wasm.ig_wasm_push_glyph_quad(
            Math.round(pxX) - run.padL, Math.round(pxY), run.w, run.h,
            run.u0, run.v0, run.u1, run.v1, r, g, b, a, run.hasColor ? 2.0 : stemDark
          );
          return;
        }
        const sc = (scale && scale >= 0.25) ? scale : 1;
        const physPx = Math.max(8, Math.round(logicalPx * sc));
        const lsPhys = clampLetterSpacingEm(lsEm) * physPx;
        let curX = pxX;
        for (let si = 0; si < segs.length; si++) {
          const seg = segs[si];
          const run = atlas.getRun(slot, logicalPx, scale, seg.text, lsEm);
          wasm.ig_wasm_push_glyph_quad(
            Math.round(curX) - run.padL, Math.round(pxY), run.w, run.h,
            run.u0, run.v0, run.u1, run.v1, r, g, b, a, run.hasColor ? 2.0 : stemDark
          );
          if (si + 1 < segs.length) {
            curX += atlas.measureRun(slot, logicalPx, scale, seg.text, lsEm) * sc + lsPhys;
          }
        }
      },
      ig_wasm_js_a11y_begin: (focusedRaw, kbMode) => {
        a11yBridge.begin(focusedRaw, kbMode);
      },
      ig_wasm_js_a11y_node: (nodeRaw, parentRaw, role, states, headingLevel, valNow, valMin, valMax, labelPtr, labelLen, valStrPtr, valStrLen, hrefPtr, hrefLen, x, y, w, h) => {
        const label  = labelLen > 0 ? dec.decode(new Uint8Array(mem.buffer, labelPtr, labelLen)) : "";
        const valStr = valStrLen > 0 ? dec.decode(new Uint8Array(mem.buffer, valStrPtr, valStrLen)) : "";
        const href   = hrefLen > 0 ? dec.decode(new Uint8Array(mem.buffer, hrefPtr, hrefLen)) : "";
        a11yBridge.pushNode(nodeRaw, parentRaw, role, states, headingLevel, valNow, valMin, valMax, label, valStr, href, x, y, w, h);
      },
      ig_wasm_js_a11y_end: () => {
        a11yBridge.end();
      },
      ig_wasm_js_a11y_focus: (focusedRaw, kbMode) => {
        a11yBridge.setFocus(focusedRaw, kbMode);
      },
      ig_wasm_js_on_theme_change: (preset, isDark) => {
        hasUserThemeOverride = true;
        storageSet("igni:theme-preset", String(preset >>> 0));
        if (document.body) {
          document.body.style.background = isDark ? "#0b0e13" : "#f5f7fa";
        }
      },
      ig_wasm_js_on_zoom_change: (zoom) => {
        if (!Number.isFinite(zoom)) return;
        if (Math.abs(zoom - 1.0) < 0.005) storageDel("igni:zoom");
        else storageSet("igni:zoom", zoom.toFixed(2));
      },
      ig_wasm_js_file_open: (reqId, acceptPtr, acceptLen, multi, directories) => {
        try {
          const accept = acceptLen > 0 ? dec.decode(new Uint8Array(mem.buffer, acceptPtr, acceptLen)) : "";
          const req = {
            reqId: reqId >>> 0,
            accept,
            multi: Boolean(multi),
            directories: Boolean(directories),
            getWasm: () => wasm,
            getMem: () => mem,
            enc,
            schedule: () => scheduleFn(),
          };
          if (webOsMod) return webOsMod.openFileDialog(req);
          loadWebOs()
            .then((os) => os.openFileDialog(req))
            .catch(() => {
              if (wasm && wasm.ig_wasm_on_file_dialog) {
                wasm.ig_wasm_on_file_dialog(req.reqId, 1, 0, 0);
                scheduleFn();
              }
            });
          return 1;
        } catch {
          return 0;
        }
      },
      ig_wasm_js_file_save: (reqId, namePtr, nameLen, acceptPtr, acceptLen) => {
        try {
          const suggested = nameLen > 0 ? dec.decode(new Uint8Array(mem.buffer, namePtr, nameLen)) : "untitled.txt";
          void acceptPtr; void acceptLen;
          const req = {
            reqId: reqId >>> 0,
            suggested,
            getWasm: () => wasm,
            getMem: () => mem,
            enc,
            schedule: () => scheduleFn(),
          };
          if (webOsMod) return webOsMod.saveFileDialog(req);
          loadWebOs()
            .then((os) => os.saveFileDialog(req))
            .catch(() => {
              if (wasm && wasm.ig_wasm_on_file_dialog) {
                wasm.ig_wasm_on_file_dialog(req.reqId, 1, 0, 0);
                scheduleFn();
              }
            });
          return 1;
        } catch {
          return 0;
        }
      },
      ig_wasm_js_set_fullscreen: (enabled) => {
        try {
          if (enabled) {
            const el = document.documentElement;
            if (el && typeof el.requestFullscreen === "function") {
              Promise.resolve(el.requestFullscreen()).catch(() => {});
              return 1;
            }
            return 0;
          }
          if (document.fullscreenElement && typeof document.exitFullscreen === "function") {
            Promise.resolve(document.exitFullscreen()).catch(() => {});
          }
          return 1;
        } catch {
          return 0;
        }
      },
      ig_wasm_js_is_fullscreen: () => (document.fullscreenElement ? 1 : 0),
      ig_wasm_js_notify: (titlePtr, titleLen, bodyPtr, bodyLen, tagPtr, tagLen) => {
        try {
          if (typeof window.Notification !== "function") return 0;
          if (Notification.permission === "denied") return 0;
          const title = titleLen > 0 ? dec.decode(new Uint8Array(mem.buffer, titlePtr, titleLen)) : "";
          if (!title) return 0;
          const body = bodyLen > 0 ? dec.decode(new Uint8Array(mem.buffer, bodyPtr, bodyLen)) : "";
          const tag  = tagLen  > 0 ? dec.decode(new Uint8Array(mem.buffer, tagPtr, tagLen))   : "";
          const args = { title, body, tag };
          if (webOsMod) return webOsMod.sendDesktopNotification(args);
          loadWebOs().then((os) => os.sendDesktopNotification(args)).catch(() => {});
          return 1;
        } catch {
          return 0;
        }
      },
      ig_wasm_js_prefs_load: (appPtr, appLen, outPtr, outCap) => {
        try {
          const appId = dec.decode(new Uint8Array(mem.buffer, appPtr, appLen));
          const prefix = "igni_prefs:" + appId + ":";
          const lines = [];
          for (let i = 0; i < window.localStorage.length; i++) {
            const fullKey = window.localStorage.key(i);
            if (!fullKey || !fullKey.startsWith(prefix)) continue;
            const k = fullKey.slice(prefix.length);
            const rawVal = window.localStorage.getItem(fullKey) || "";
            const esc = rawVal
              .replace(/\\/g, "\\\\")
              .replace(/\n/g, "\\n")
              .replace(/\r/g, "\\r")
              .replace(/\t/g, "\\t");
            lines.push(k + "=" + esc + "\n");
          }
          const joined = lines.join("");
          if (!joined) return 0;
          const bytes = enc.encode(joined);
          if (outPtr && outCap >= bytes.length) {
            new Uint8Array(mem.buffer, outPtr, bytes.length).set(bytes);
          }
          return bytes.length >>> 0;
        } catch {
          return 0;
        }
      },
      ig_wasm_js_prefs_save: (appPtr, appLen, dataPtr, dataLen) => {
        try {
          const appId = dec.decode(new Uint8Array(mem.buffer, appPtr, appLen));
          const prefix = "igni_prefs:" + appId + ":";
          const toDel = [];
          for (let i = 0; i < window.localStorage.length; i++) {
            const k = window.localStorage.key(i);
            if (k && k.startsWith(prefix)) toDel.push(k);
          }
          for (const k of toDel) window.localStorage.removeItem(k);
          if (dataPtr && dataLen > 0) {
            const text = dec.decode(new Uint8Array(mem.buffer, dataPtr, dataLen));
            const lines = text.split("\n");
            for (const rawLine of lines) {
              const line = rawLine.endsWith("\r") ? rawLine.slice(0, -1) : rawLine;
              if (!line || line.startsWith("#") || line.startsWith(";")) continue;
              const eq = line.indexOf("=");
              if (eq <= 0) continue;
              const k = line.slice(0, eq);
              const ev = line.slice(eq + 1);
              let out = "";
              for (let j = 0; j < ev.length; j++) {
                if (ev[j] === "\\" && j + 1 < ev.length) {
                  const nx = ev[++j];
                  if (nx === "n") out += "\n";
                  else if (nx === "r") out += "\r";
                  else if (nx === "t") out += "\t";
                  else if (nx === "\\") out += "\\";
                  else out += nx;
                } else {
                  out += ev[j];
                }
              }
              window.localStorage.setItem(prefix + k, out);
            }
          }
          return 1;
        } catch {
          return 0;
        }
      },
      ig_wasm_js_image_create: (id, ptr, w, h, flags) => {
        if (!renderer || !renderer.createImageRgba8 || !ptr || w <= 0 || h <= 0) return;
        const px = new Uint8Array(mem.buffer, ptr >>> 0, (w >>> 0) * (h >>> 0) * 4);
        renderer.createImageRgba8(id >>> 0, px, w >>> 0, h >>> 0, flags >>> 0);
      },
      ig_wasm_js_image_update: (id, ptr, w, h) => {
        if (!renderer || !renderer.updateImageRgba8 || !ptr || w <= 0 || h <= 0) return;
        const px = new Uint8Array(mem.buffer, ptr >>> 0, (w >>> 0) * (h >>> 0) * 4);
        renderer.updateImageRgba8(id >>> 0, px, w >>> 0, h >>> 0);
      },
      ig_wasm_js_image_external: (id, webHandleId, w, h, flags) => {
        if (!renderer || !renderer.createImageExternal) return;
        const rec = externalImages.get(webHandleId >>> 0);
        if (!rec || !rec.source) return;
        renderer.createImageExternal(id >>> 0, rec.source, w >>> 0, h >>> 0, flags >>> 0);
        if (rec.autoClose && typeof rec.source.close === "function") {
          try { rec.source.close(); } catch {}
          externalImages.delete(webHandleId >>> 0);
        }
      },
      ig_wasm_js_image_destroy: (id) => {
        if (renderer && renderer.destroyImage) renderer.destroyImage(id >>> 0);
      },
      ig_wasm_js_image_load_url: (reqId, urlPtr, urlLen, flags) => {
        (void 0, flags);
        const url = (urlPtr && urlLen > 0) ? dec.decode(new Uint8Array(mem.buffer, urlPtr >>> 0, urlLen >>> 0)) : "";
        if (!url || typeof createImageBitmap !== "function") {
          Promise.resolve().then(() => {
            if (wasm && wasm.ig_wasm_on_image_loaded) {
              wasm.ig_wasm_on_image_loaded(reqId >>> 0, 0, 0, 0, 0);
              scheduleFn();
            }
          });
          return;
        }
        fetch(url, { credentials: "same-origin" })
          .then((r) => { if (!r.ok) throw new Error(`HTTP ${r.status}`); return r.blob(); })
          .then((blob) => createImageBitmap(blob))
          .then((bmp) => {
            const handleId = registerExternalImage(bmp, true);
            if (wasm && wasm.ig_wasm_on_image_loaded) {
              wasm.ig_wasm_on_image_loaded(reqId >>> 0, handleId >>> 0, bmp.width >>> 0, bmp.height >>> 0, 1);
              scheduleFn();
            }
          })
          .catch(() => {
            if (wasm && wasm.ig_wasm_on_image_loaded) {
              wasm.ig_wasm_on_image_loaded(reqId >>> 0, 0, 0, 0, 0);
              scheduleFn();
            }
          });
      },
      ig_wasm_js_image_load_mem: (reqId, bytesPtr, bytesLen, flags) => {
        (void 0, flags);
        if (!bytesPtr || bytesLen <= 0 || typeof createImageBitmap !== "function") {
          Promise.resolve().then(() => {
            if (wasm && wasm.ig_wasm_on_image_loaded) {
              wasm.ig_wasm_on_image_loaded(reqId >>> 0, 0, 0, 0, 0);
              scheduleFn();
            }
          });
          return;
        }
        const copy = new Uint8Array(mem.buffer, bytesPtr >>> 0, bytesLen >>> 0).slice();
        const blob = new Blob([copy]);
        createImageBitmap(blob)
          .then((bmp) => {
            const handleId = registerExternalImage(bmp, true);
            if (wasm && wasm.ig_wasm_on_image_loaded) {
              wasm.ig_wasm_on_image_loaded(reqId >>> 0, handleId >>> 0, bmp.width >>> 0, bmp.height >>> 0, 1);
              scheduleFn();
            }
          })
          .catch(() => {
            if (wasm && wasm.ig_wasm_on_image_loaded) {
              wasm.ig_wasm_on_image_loaded(reqId >>> 0, 0, 0, 0, 0);
              scheduleFn();
            }
          });
      },
    },
  };

  const mod  = await wasmModulePromise;
  inst = await WebAssembly.instantiate(mod, imports);
  wasm = inst.exports;
  mem  = wasm.memory;
  if (typeof ext.onReady === "function") {
    ext.onReady(inst, wasm);
  }
  const readCString = (ptr) => {
    if (!ptr || !mem) return "";
    const maxLen = Math.min(128, mem.buffer.byteLength - ptr);
    if (maxLen <= 0) return "";
    const bytes = new Uint8Array(mem.buffer, ptr, maxLen);
    let end = 0;
    while (end < bytes.length && bytes[end] !== 0) end++;
    return end > 0 ? dec.decode(bytes.subarray(0, end)) : "";
  };
  const appVersion = wasm.ig_wasm_version ? readCString(wasm.ig_wasm_version()) : "";

  const maxTexDim = renderer.maxTexDim || 8192;
  const mainEl = document.getElementById("igni-main");
  let observedPhysW = 0;
  let observedPhysH = 0;
  let settledPinchScale = 1.0;
  let pinchSettleId = 0;
  let lastWatchedDpr = Math.max(0.25, window.devicePixelRatio || 1);
  const syncVisualViewport = () => {
    if (!mainEl || !window.visualViewport) return;
    const vv = window.visualViewport;
    const isPinchZoom = (vv.scale || 1) > 1.01;
    const vw = vv.width || 0;
    const vh = vv.height || 0;
    const layoutW = document.documentElement.clientWidth || window.innerWidth || vw;
    const layoutH = document.documentElement.clientHeight || window.innerHeight || vh;
    const top = Math.max(0, vv.offsetTop || 0);
    const left = Math.max(0, vv.offsetLeft || 0);
    if (!isPinchZoom && vw > 0 && vh > 0 && (vh < layoutH - 1.5 || vw < layoutW - 1.5 || top > 1 || left > 1)) {
      mainEl.style.top = `${top}px`;
      mainEl.style.left = `${left}px`;
      mainEl.style.right = "auto";
      mainEl.style.bottom = "auto";
      mainEl.style.width = `${vw}px`;
      mainEl.style.height = `${vh}px`;
    } else {
      mainEl.style.top = "";
      mainEl.style.left = "";
      mainEl.style.right = "";
      mainEl.style.bottom = "";
      mainEl.style.width = "";
      mainEl.style.height = "";
    }
  };
  const measureViewport = () => {
    syncVisualViewport();
    const r = canvas.getBoundingClientRect();
    const baseDpr = Math.max(0.25, window.devicePixelRatio || 1);
    const vv = window.visualViewport;
    const isPinchZoom = Boolean(vv && (vv.scale || 1) > 1.01);
    const vvW = (vv && !isPinchZoom && vv.width > 0) ? vv.width : 0;
    const vvH = (vv && !isPinchZoom && vv.height > 0) ? vv.height : 0;
    let cssW = r.width || canvas.clientWidth || vvW || window.innerWidth || 0;
    let cssH = r.height || canvas.clientHeight || vvH || window.innerHeight || 0;
    if (vvW > 0 && cssW > vvW + 1) cssW = vvW;
    if (vvH > 0 && cssH > vvH + 1) cssH = vvH;
    if (cssW < 1 || cssH < 1) {
      return { w: 0, h: 0, physW: 0, physH: 0, dpr: baseDpr };
    }
    const pinchScale = settledPinchScale > 1.01 ? settledPinchScale : 1.0;
    const maxDprForTex = Math.min(maxTexDim / Math.max(1, cssW), maxTexDim / Math.max(1, cssH));
    const maxSafeDpr = Math.max(baseDpr, Math.min(4.0, maxDprForTex));
    const curDpr = Math.max(0.25, pinchScale > 1.01
      ? Math.min(baseDpr * pinchScale, maxSafeDpr, maxDprForTex)
      : baseDpr);
    const fallbackPhysW = Math.round(cssW * curDpr);
    const fallbackPhysH = Math.round(cssH * curDpr);
    const useObserved = (pinchScale <= 1.01) &&
      observedPhysW > 0 && Math.abs(observedPhysW - fallbackPhysW) <= 2 &&
      observedPhysH > 0 && Math.abs(observedPhysH - fallbackPhysH) <= 2;
    const rawPhysW = useObserved ? observedPhysW : fallbackPhysW;
    const rawPhysH = useObserved ? observedPhysH : fallbackPhysH;
    const physW = Math.max(1, Math.min(maxTexDim, rawPhysW));
    const physH = Math.max(1, Math.min(maxTexDim, rawPhysH));
    /* Keep logical layout dimensions in exact CSS pixels (matching native Wayland logical_w/h)
     * while sizing the canvas backing store to exact device-pixel-content-box physical pixels. */
    return { w: cssW, h: cssH, physW, physH, dpr: curDpr };
  };

  let initVp = measureViewport();
  let dpr = initVp.dpr;
  let logicalW = initVp.w;
  let logicalH = initVp.h;
  let initPhysW = initVp.physW;
  let initPhysH = initVp.physH;
  if (logicalW < 1 || logicalH < 1 || initPhysW < 1 || initPhysH < 1) {
    logicalW = Math.max(1, window.innerWidth || 1280);
    logicalH = Math.max(1, window.innerHeight || 800);
    const rawW = Math.round(logicalW * dpr);
    const rawH = Math.round(logicalH * dpr);
    initPhysW = Math.max(1, Math.min(maxTexDim, rawW));
    initPhysH = Math.max(1, Math.min(maxTexDim, rawH));
  }
  canvas.width  = initPhysW;
  canvas.height = initPhysH;

  if (wasm.ig_wasm_on_hash_change) {
    const initHash = (routerMode === 1)
      ? (window.location.pathname + window.location.hash)
      : (window.location.hash || "#/");
    const hb = enc.encode(initHash);
    const n = Math.min(hb.length, 4095);
    const sp = wasm.ig_wasm_scratch_ptr();
    if (n > 0) new Uint8Array(mem.buffer, sp, n).set(hb.subarray(0, n));
    wasm.ig_wasm_on_hash_change(sp, n);
  }

  if (wasm.ig_wasm_set_gpu_tier) {
    wasm.ig_wasm_set_gpu_tier(currentGpuTier);
  }
  const rmQuery = window.matchMedia ? window.matchMedia("(prefers-reduced-motion: reduce)") : null;
  if (rmQuery && wasm.ig_wasm_set_reduced_motion) {
    wasm.ig_wasm_set_reduced_motion(rmQuery.matches ? 1 : 0);
  }
  const contrastMql = window.matchMedia ? window.matchMedia("(prefers-contrast: more)") : null;
  const forcedColorsMql = window.matchMedia ? window.matchMedia("(forced-colors: active)") : null;
  const queryHighContrast = () => Boolean((contrastMql && contrastMql.matches) || (forcedColorsMql && forcedColorsMql.matches));
  if (wasm.ig_wasm_set_high_contrast && queryHighContrast()) {
    wasm.ig_wasm_set_high_contrast(1);
  }
  const lightMql = window.matchMedia ? window.matchMedia("(prefers-color-scheme: light)") : null;
  const savedPresetRaw = storageGet("igni:theme-preset");
  const savedPreset = savedPresetRaw !== null ? Number.parseInt(savedPresetRaw, 10) : NaN;
  if (Number.isInteger(savedPreset) && savedPreset >= 0 && savedPreset <= 3 && wasm.ig_wasm_set_preset) {
    hasUserThemeOverride = true;
    wasm.ig_wasm_set_preset(savedPreset);
    if (document.body) {
      document.body.style.background = (savedPreset === 0 || savedPreset === 1) ? "#0b0e13" : "#f5f7fa";
    }
  } else if (lightMql && wasm.ig_wasm_set_color_scheme) {
    const isDark = !lightMql.matches;
    wasm.ig_wasm_set_color_scheme(isDark ? 1 : 0);
    if (document.body) {
      document.body.style.background = isDark ? "#0b0e13" : "#f5f7fa";
    }
  }
  const savedZoomRaw = storageGet("igni:zoom");
  const savedZoom = savedZoomRaw !== null ? Number.parseFloat(savedZoomRaw) : NaN;
  if (Number.isFinite(savedZoom) && savedZoom >= 0.6 && savedZoom <= 2.2 && wasm.ig_wasm_set_zoom) {
    wasm.ig_wasm_set_zoom(savedZoom);
  }
  if (!wasm.ig_wasm_init(logicalW, logicalH, dpr)) {
    throw new Error("ig_wasm_init failed");
  }

  const startMs = performance.now();
  let destroyed = false;
  let rafId = 0;
  let timerWakeId = 0;
  let resizeSettleId = 0;
  let preloadStartTimerId = 0;
  let preloadPauseTimerId = 0;
  let preloadIdleHandle = 0;
  let preloadUsingRic = false;
  let resizeDirty = false;
  let allowRtShrink = false;
  let gpuBusySinceMs = 0;
  let gpuBusyDeferrals = 0;
  let frameCount = 0;
  let presentedFrameCount = 0;
  let slowFrameScore = 0;
  let lastActiveFrameMs = 0;
  let lastInteractionMs = 0;
  let lastScrollInputMs = 0;
  let lastFrameAnim = false;

  function renderFrame(now) {
    rafId = 0;
    if (destroyed) return;
    if (resizeDirty) {
      resizeDirty = false;
      const vp = measureViewport();
      if (vp.w < 1 || vp.h < 1 || vp.physW < 1 || vp.physH < 1) {
        return; // Tab hidden / collapsed to 0x0 — skip work cleanly until visible
      }
      const changed = (Math.abs(vp.w - logicalW) > 1e-3 || Math.abs(vp.h - logicalH) > 1e-3 ||
                       Math.abs(vp.dpr - dpr) > 1e-4 ||
                       canvas.width !== vp.physW || canvas.height !== vp.physH);
      if (changed) {
        logicalW = vp.w;
        logicalH = vp.h;
        dpr = vp.dpr;
        canvas.width  = vp.physW;
        canvas.height = vp.physH;
        wasm.ig_wasm_resize(logicalW, logicalH, dpr);
        forcePresent = true;
        allowRtShrink = false;
        if (resizeSettleId) clearTimeout(resizeSettleId);
        resizeSettleId = setTimeout(() => {
          resizeSettleId = 0;
          allowRtShrink = true;
          schedule();
        }, 240);
      }
    }
    if (canvas.width < 1 || canvas.height < 1) return;

    frameCount++;
    if (window.__igni) window.__igni.frameCount = frameCount;
    const stepNow = Math.max(now, performance.now());
    flushPendingPtr();
    flushPendingTouch();
    if (atlas.beginFrame() && wasm.ig_wasm_force_redraw) {
      wasm.ig_wasm_force_redraw();
    }
    let anim = wasm.ig_wasm_step_frame(stepNow);
    if (atlas.overflowedThisFrame && wasm.ig_wasm_force_redraw) {
      atlas.overflowedThisFrame = false;
      wasm.ig_wasm_force_redraw();
      anim = wasm.ig_wasm_step_frame(stepNow) || anim;
    }
    const doShrink = allowRtShrink;
    allowRtShrink = false;
    const frameDirty = forcePresent || doShrink ||
      !wasm.ig_wasm_frame_dirty || (wasm.ig_wasm_frame_dirty() !== 0) ||
      Boolean(atlas && atlas.dirty);

    let renderMs = 0;
    let deferredPresent = false;
    if (frameDirty && renderer.isGpuBusy && renderer.isGpuBusy()) {
      gpuBusyDeferrals++;
      if (window.__igni) window.__igni.gpuBusyDeferrals = gpuBusyDeferrals;
      const busyNow = performance.now();
      if (!gpuBusySinceMs) gpuBusySinceMs = busyNow;
      if (busyNow - gpuBusySinceMs < 500.0) {
        forcePresent = true;
        deferredPresent = true;
        if (gpuTierOverride === null && currentGpuTier === 2) {
          slowFrameScore += 4;
          if (slowFrameScore >= 12) {
            currentGpuTier = 1;
            slowFrameScore = 0;
            if (wasm.ig_wasm_set_gpu_tier) wasm.ig_wasm_set_gpu_tier(1);
            if (renderer.setGpuTier) renderer.setGpuTier(1);
            if (window.__igni) window.__igni.gpuTier = 1;
          }
        }
      } else {
        gpuBusySinceMs = 0;
        if (renderer.dropOldestSync) renderer.dropOldestSync();
      }
    } else if (frameDirty) {
      gpuBusySinceMs = 0;
    }
    if (frameDirty && !deferredPresent) {
      forcePresent = false;
      const clearPtr = wasm.ig_wasm_clear_rgba_ptr();
      const clearRgba = new Float32Array(mem.buffer, clearPtr, 4);

      const shaderCtx = wasm.ig_wasm_shader_ubo_ptr ? {
        uboPtr:   wasm.ig_wasm_shader_ubo_ptr(),
        uboCount: wasm.ig_wasm_shader_ubo_count(),
        getVer:   (id) => wasm.ig_wasm_shader_ver(id),
        getWgsl:  (id) => {
          const p = wasm.ig_wasm_shader_wgsl_ptr(id);
          const l = wasm.ig_wasm_shader_wgsl_len(id);
          return (p && l > 0) ? dec.decode(new Uint8Array(mem.buffer, p, l)) : "";
        },
        getGlsl:  (id) => {
          const p = wasm.ig_wasm_shader_glsl_ptr(id);
          const l = wasm.ig_wasm_shader_glsl_len(id);
          return (p && l > 0) ? dec.decode(new Uint8Array(mem.buffer, p, l)) : "";
        },
      } : null;

      const rt0 = performance.now();
      renderer.render(
        atlas,
        canvas.width, canvas.height, dpr, (stepNow - startMs) * 0.001, clearRgba, mem,
        wasm.ig_wasm_quads_ptr(),     wasm.ig_wasm_quads_count(),
        wasm.ig_wasm_vec_verts_ptr(), wasm.ig_wasm_vec_verts_count(),
        wasm.ig_wasm_vec_idx_ptr(),   wasm.ig_wasm_vec_idx_count(),
        wasm.ig_wasm_ops_ptr(),       wasm.ig_wasm_ops_count(),
        shaderCtx,
        doShrink
      );
      renderMs = performance.now() - rt0;
      presentedFrameCount++;
      if (window.__igni) window.__igni.presentedFrameCount = presentedFrameCount;
    }

    const cur = wasm.ig_wasm_cursor();
    const curStr = CURSORS[cur] || "default";
    if (curStr !== lastCursorStr) {
      lastCursorStr = curStr;
      inputSurface.style.cursor = curStr;
    }
    syncVirtualKeyboard(false);
    const wantsFrame = wasm.ig_wasm_wants_frame ? (wasm.ig_wasm_wants_frame() !== 0) : false;
    lastFrameAnim = Boolean(anim || wantsFrame);

    // Report live animated / continuous drag-scroll frame interval to C11 DRS controller + LOW_POWER watchdog.
    // Skipped clean frames (e.g. 30 Hz throttled shaders) and idle/background frames must not inflate slowFrameScore.
    const isVisible = !document.hidden && (!document.visibilityState || document.visibilityState === "visible");
    const isScrollInteraction = lastScrollInputMs > 0 && (stepNow - lastScrollInputMs) < 150.0;
    const isContinuousFrame = Boolean(anim || wantsFrame || isScrollInteraction);
    if (frameDirty && isContinuousFrame && isVisible) {
      const activeGap = lastActiveFrameMs > 0 ? (now - lastActiveFrameMs) : 0;
      lastActiveFrameMs = now;
      const maxValidGap = (anim || wantsFrame) ? 1000.0 : 180.0;
      const validGap = (activeGap > 0 && activeGap < maxValidGap) ? activeGap : 0;
      const gpuMs = (renderer.consumeLastGpuMs) ? renderer.consumeLastGpuMs() : 0;
      if (gpuMs > 0 && window.__igni) window.__igni.lastGpuMs = Math.round(gpuMs * 100) / 100;
      if (wasm.ig_wasm_report_frame_ms) {
        const sampleMs = Math.max(renderMs, validGap > 0 ? validGap : 0, gpuMs);
        if (sampleMs > 0 && sampleMs < 1000.0) wasm.ig_wasm_report_frame_ms(sampleMs);
      }
      if (gpuTierOverride === null && currentGpuTier === 2) {
        const drsCanStep = Boolean(wasm.ig_wasm_drs_can_step_down && wasm.ig_wasm_drs_can_step_down() !== 0);
        const gpuOverBudget = gpuMs > 12.0;
        if (gpuOverBudget || validGap > 21.0 || renderMs > 21.0) {
          if (gpuOverBudget || isScrollInteraction || !drsCanStep) {
            slowFrameScore += gpuOverBudget ? 4 : 2;
            if (slowFrameScore >= 12) {
              currentGpuTier = 1;
              slowFrameScore = 0;
              if (wasm.ig_wasm_set_gpu_tier) wasm.ig_wasm_set_gpu_tier(1);
              if (renderer.setGpuTier) renderer.setGpuTier(1);
              if (window.__igni) window.__igni.gpuTier = 1;
              forcePresent = true;
            }
          }
        } else if (!deferredPresent && (gpuMs > 0 || !renderer.hasGpuTimer)) {
          slowFrameScore = Math.max(0, slowFrameScore - 1);
        }
      }
    } else if (!isVisible) {
      lastActiveFrameMs = 0;
      slowFrameScore = 0;
    } else if (!frameDirty) {
      lastActiveFrameMs = 0;
    } else {
      if (lastActiveFrameMs > 0 && slowFrameScore > 0) {
        slowFrameScore = Math.max(0, slowFrameScore - 1);
      }
      lastActiveFrameMs = 0;
    }
    const pendingShaders = Boolean(renderer.hasPendingShaders && renderer.hasPendingShaders());
    if (deferredPresent || anim || wantsFrame || pendingShaders) {
      schedule();
    } else if (wasm.ig_wasm_next_timer_ms) {
      const nextMs = wasm.ig_wasm_next_timer_ms();
      if (nextMs >= 0 && Number.isFinite(nextMs)) {
        const delay = Math.max(1, Math.ceil(nextMs - performance.now()));
        if (timerWakeId) clearTimeout(timerWakeId);
        timerWakeId = setTimeout(() => {
          timerWakeId = 0;
          schedule();
        }, delay);
      }
    }
  }

  function schedule() {
    if (destroyed) return;
    if (timerWakeId) {
      clearTimeout(timerWakeId);
      timerWakeId = 0;
    }
    if (!rafId) rafId = requestAnimationFrame(renderFrame);
  }
  scheduleFn = schedule;
  renderNowFn = () => renderFrame(performance.now());
  if (rmQuery && wasm.ig_wasm_set_reduced_motion) {
    const onRmChange = (ev) => {
      wasm.ig_wasm_set_reduced_motion(ev.matches ? 1 : 0);
      schedule();
    };
    if (rmQuery.addEventListener) {
      rmQuery.addEventListener("change", onRmChange);
    } else if (rmQuery.addListener) {
      rmQuery.addListener(onRmChange);
    }
  }
  if (lightMql && wasm.ig_wasm_set_color_scheme) {
    const onColorSchemeChange = (ev) => {
      if (hasUserThemeOverride) return;
      const isDark = !ev.matches;
      wasm.ig_wasm_set_color_scheme(isDark ? 1 : 0);
      if (document.body) {
        document.body.style.background = isDark ? "#0b0e13" : "#f5f7fa";
      }
      schedule();
    };
    if (lightMql.addEventListener) {
      lightMql.addEventListener("change", onColorSchemeChange);
    } else if (lightMql.addListener) {
      lightMql.addListener(onColorSchemeChange);
    }
  }
  if (wasm.ig_wasm_set_high_contrast && (contrastMql || forcedColorsMql)) {
    const onHighContrastChange = () => {
      wasm.ig_wasm_set_high_contrast(queryHighContrast() ? 1 : 0);
      schedule();
    };
    for (const mq of [contrastMql, forcedColorsMql]) {
      if (!mq) continue;
      if (mq.addEventListener) mq.addEventListener("change", onHighContrastChange);
      else if (mq.addListener) mq.addListener(onHighContrastChange);
    }
  }
  if (wasm.ig_wasm_set_print_mode) {
    let printModeActive = false;
    const setPrintMode = (on) => {
      const want = Boolean(on);
      if (want === printModeActive) return;
      printModeActive = want;
      wasm.ig_wasm_set_print_mode(want ? 1 : 0);
      if (webOsMod) webOsMod.syncPrintMode({ active: want, a11yRoot });
      else loadWebOs().then((os) => os.syncPrintMode({ active: want, a11yRoot })).catch(() => {});
      if (!want) schedule();
    };
    window.addEventListener("beforeprint", () => setPrintMode(true));
    window.addEventListener("afterprint", () => setPrintMode(false));
    const printMql = window.matchMedia ? window.matchMedia("print") : null;
    if (printMql) {
      const onPrintMql = (ev) => setPrintMode(ev.matches);
      if (printMql.addEventListener) printMql.addEventListener("change", onPrintMql);
      else if (printMql.addListener) printMql.addListener(onPrintMql);
    }
  }
  if (skipLink) {
    skipLink.addEventListener("click", (ev) => {
      ev.preventDefault();
      if (wasm.ig_wasm_skip_to_main) wasm.ig_wasm_skip_to_main();
      try { inputSurface.focus({ preventScroll: true }); } catch { inputSurface.focus(); }
      schedule();
    });
  }

  let cachedRect = null;
  let lastCursorStr = "";
  let pendingPtrDirty = false;
  let pendingPtrX = 0.0;
  let pendingPtrY = 0.0;
  let pendingPtrMs = 0.0;
  const MAX_PENDING_TOUCH = 16;
  const pendingTouchQueue = [];

  function queuePendingTouch(id, x, y, ms) {
    if (pendingTouchQueue.length >= MAX_PENDING_TOUCH) {
      pendingTouchQueue.splice(1, 1);
    }
    pendingTouchQueue.push({ id, x, y, ms });
  }

  function flushPendingPtr() {
    if (!pendingPtrDirty) return;
    pendingPtrDirty = false;
    wasm.ig_wasm_pointer_move(pendingPtrX, pendingPtrY, pendingPtrMs);
  }

  function flushPendingTouch() {
    const n = pendingTouchQueue.length;
    if (n === 0) return;
    if (wasm.ig_wasm_touch_move) {
      for (let i = 0; i < n; i++) {
        const s = pendingTouchQueue[i];
        wasm.ig_wasm_touch_move(s.id, s.x, s.y, s.ms);
      }
    }
    pendingTouchQueue.length = 0;
  }

  let watchDprFn = () => {};
  const markResize = () => {
    cachedRect = null;
    const nowDpr = Math.max(0.25, window.devicePixelRatio || 1);
    if (Math.abs(nowDpr - lastWatchedDpr) > 1e-4) {
      lastWatchedDpr = nowDpr;
      observedPhysW = 0;
      observedPhysH = 0;
      watchDprFn();
    }
    resizeDirty = true;
    schedule();
  };
  window.addEventListener("resize", markResize);
  document.addEventListener("visibilitychange", () => {
    if (document.visibilityState !== "visible") {
      lastActiveFrameMs = 0;
      slowFrameScore = 0;
      gpuBusySinceMs = 0;
    }
  });
  window.addEventListener("scroll", () => { cachedRect = null; }, { passive: true });
  if (window.visualViewport) {
    const readVvKey = (vv) => ({
      w: Number.isFinite(vv.width) ? Math.round(vv.width * 100) : 0,
      h: Number.isFinite(vv.height) ? Math.round(vv.height * 100) : 0,
      top: Number.isFinite(vv.offsetTop) ? Math.round(vv.offsetTop * 100) : 0,
      left: Number.isFinite(vv.offsetLeft) ? Math.round(vv.offsetLeft * 100) : 0,
      scale: Number.isFinite(vv.scale) ? Math.round(vv.scale * 1000) : 1000,
    });
    let lastVv = readVvKey(window.visualViewport);
    const onVisualViewport = () => {
      const vv = window.visualViewport;
      if (!vv) return;
      const nextVv = readVvKey(vv);
      if (nextVv.w === lastVv.w && nextVv.h === lastVv.h &&
          nextVv.top === lastVv.top && nextVv.left === lastVv.left &&
          nextVv.scale === lastVv.scale) {
        return;
      }
      lastVv = nextVv;
      cachedRect = null;
      const curScale = (Number.isFinite(vv.scale) && vv.scale > 1.01) ? vv.scale : 1.0;
      if (Math.abs(curScale - settledPinchScale) > 0.015) {
        if (pinchSettleId) clearTimeout(pinchSettleId);
        pinchSettleId = setTimeout(() => {
          pinchSettleId = 0;
          const latest = window.visualViewport;
          const nextScale = (latest && Number.isFinite(latest.scale) && latest.scale > 1.01) ? latest.scale : 1.0;
          if (Math.abs(nextScale - settledPinchScale) > 0.015) {
            settledPinchScale = nextScale;
            observedPhysW = 0;
            observedPhysH = 0;
            markResize();
          }
        }, 120);
      }
      markResize();
    };
    window.visualViewport.addEventListener("resize", onVisualViewport);
    window.visualViewport.addEventListener("scroll", onVisualViewport);
  }
  if (typeof window.matchMedia === "function") {
    let dprMql = null;
    const onDprChange = () => {
      watchDpr();
      markResize();
    };
    const watchDpr = () => {
      if (dprMql) {
        if (typeof dprMql.removeEventListener === "function") {
          dprMql.removeEventListener("change", onDprChange);
        } else if (typeof dprMql.removeListener === "function") {
          dprMql.removeListener(onDprChange);
        }
      }
      const cur = window.devicePixelRatio || 1;
      lastWatchedDpr = Math.max(0.25, cur);
      dprMql = window.matchMedia(`(resolution: ${cur}dppx)`);
      if (typeof dprMql.addEventListener === "function") {
        dprMql.addEventListener("change", onDprChange, { once: true });
      } else if (typeof dprMql.addListener === "function") {
        dprMql.addListener(onDprChange);
      }
    };
    watchDprFn = watchDpr;
    watchDpr();
  }
  if (typeof ResizeObserver === "function") {
    const ro = new ResizeObserver(markResize);
    ro.observe(canvas);
    try {
      const dpRo = new ResizeObserver((entries) => {
        for (const entry of entries) {
          const dpList = entry.devicePixelContentBoxSize;
          const dp = dpList && dpList[0];
          if (dp && Number.isFinite(dp.inlineSize) && dp.inlineSize > 0 &&
              Number.isFinite(dp.blockSize) && dp.blockSize > 0) {
            observedPhysW = Math.round(dp.inlineSize);
            observedPhysH = Math.round(dp.blockSize);
          }
        }
        markResize();
      });
      dpRo.observe(canvas, { box: "device-pixel-content-box" });
    } catch {
      /* Older WebKit/Safari throw TypeError on device-pixel-content-box; fallback uses unrounded CSS * DPR */
    }
  }

  const relPos = (ev) => {
    if (!cachedRect) cachedRect = canvas.getBoundingClientRect();
    return [ev.clientX - cachedRect.left, ev.clientY - cachedRect.top];
  };

  // ==================== Thin-Host Touch Forwarder & Desktop/Mobile IME Bridge ====================
  const isCoarsePointer = () => Boolean(window.matchMedia && window.matchMedia("(pointer: coarse)").matches);
  let lastInputWasTouch = false;
  let vkComposing = false;
  let vkWasFocused = false;
  let vkLastCss = "";

  function sendImePreeditToWasm(text, cursorByte) {
    if (!wasm.ig_wasm_ime_preedit) return;
    const now = performance.now();
    const bytes = text ? enc.encode(text) : new Uint8Array(0);
    const sp = wasm.ig_wasm_scratch_ptr();
    let n = Math.min(126, bytes.length);
    if (n < bytes.length) {
      while (n > 1 && (bytes[n] & 0xC0) === 0x80) n--;
    }
    const view = new Uint8Array(mem.buffer, sp, n + 1);
    if (n > 0) view.set(bytes.subarray(0, n));
    view[n] = 0;
    const cur = Number.isFinite(cursorByte) ? Math.min(n, Math.max(0, cursorByte | 0)) : n;
    wasm.ig_wasm_ime_preedit(sp, n, cur, now);
    schedule();
  }

  function sendTextToWasm(text) {
    if (!text) return;
    const now = performance.now();
    const bytes = enc.encode(text);
    const sp = wasm.ig_wasm_scratch_ptr();
    if (wasm.ig_wasm_input_text) {
      let off = 0;
      while (off < bytes.length) {
        let chunk = Math.min(3900, bytes.length - off);
        if (off + chunk < bytes.length) {
          while (chunk > 1 && (bytes[off + chunk] & 0xC0) === 0x80) chunk--;
        }
        new Uint8Array(mem.buffer, sp, chunk).set(bytes.subarray(off, off + chunk));
        wasm.ig_wasm_input_text(sp, chunk, now);
        off += chunk;
      }
    } else {
      for (const ch of text) {
        const b = enc.encode(ch);
        if (b.length > 0 && b.length <= 31) {
          new Uint8Array(mem.buffer, sp, b.length).set(b);
          wasm.ig_wasm_key(0x100 + ch.codePointAt(0), 0, 1, sp, b.length, now);
          wasm.ig_wasm_key(0x100 + ch.codePointAt(0), 0, 0, 0, 0, now);
        }
      }
    }
    schedule();
  }

  function sendSpecialKey(code, mods = 0) {
    const now = performance.now();
    wasm.ig_wasm_key(code, mods, 1, 0, 0, now);
    wasm.ig_wasm_key(code, mods, 0, 0, 0, now);
    schedule();
  }

  function positionVkProxy(active) {
    if (!active) {
      const hiddenCss =
        "position:fixed;left:0;top:0;width:1px;height:1px;opacity:0;pointer-events:none;" +
        "border:0;padding:0;margin:0;overflow:hidden;clip-path:inset(50%);font-size:16px;" +
        "color:#f1f3fa;background:#0b0e13;resize:none;";
      if (vkLastCss !== hiddenCss) {
        vkProxy.style.cssText = hiddenCss;
        vkLastCss = hiddenCss;
      }
      return;
    }
    let left = 0, top = 0, width = 2, height = 18;
    if (wasm.ig_wasm_update_caret_rect && wasm.ig_wasm_caret_rect_ptr && wasm.ig_wasm_update_caret_rect() !== 0) {
      const cr = new Float32Array(mem.buffer, wasm.ig_wasm_caret_rect_ptr(), 4);
      if (!cachedRect) cachedRect = canvas.getBoundingClientRect();
      const vw = window.innerWidth || 1280;
      const vh = window.innerHeight || 800;
      left = Math.max(0, Math.min(vw - 2, Math.round((cachedRect ? cachedRect.left : 0) + cr[0])));
      top  = Math.max(0, Math.min(vh - 2, Math.round((cachedRect ? cachedRect.top : 0) + cr[1])));
      width  = Math.max(2, Math.min(24, Math.round(cr[2] || 2)));
      height = Math.max(16, Math.min(48, Math.round(cr[3] || 18)));
    }
    const activeCss =
      `position:fixed;left:${left}px;top:${top}px;width:${width}px;height:${height}px;` +
      `opacity:0;pointer-events:none;border:0;padding:0;margin:0;overflow:hidden;` +
      `font-size:16px;line-height:1;color:#f1f3fa;background:#0b0e13;resize:none;`;
    if (vkLastCss !== activeCss) {
      vkProxy.style.cssText = activeCss;
      vkLastCss = activeCss;
    }
  }

  function syncVirtualKeyboard(allowFocus) {
    const wantVk = Boolean(wasm.ig_wasm_focus_is_text_input && wasm.ig_wasm_focus_is_text_input() !== 0);
    if (wantVk) {
      positionVkProxy(true);
      const transitioned = !vkWasFocused;
      vkWasFocused = true;
      if ((allowFocus || transitioned) && document.activeElement !== vkProxy) {
        if (!vkComposing) vkProxy.value = "";
        try { vkProxy.focus({ preventScroll: true }); } catch { vkProxy.focus(); }
      }
    } else {
      if (vkComposing) {
        vkComposing = false;
        sendImePreeditToWasm("", 0);
      }
      vkWasFocused = false;
      positionVkProxy(false);
      if (document.activeElement === vkProxy) {
        vkProxy.value = "";
        vkProxy.blur();
        try { inputSurface.focus({ preventScroll: true }); } catch { inputSurface.focus(); }
      }
    }
  }

  vkProxy.addEventListener("compositionstart", () => {
    vkComposing = true;
  });
  vkProxy.addEventListener("compositionupdate", (ev) => {
    vkComposing = true;
    const pre = (ev && typeof ev.data === "string") ? ev.data : vkProxy.value;
    sendImePreeditToWasm(pre || "", pre ? enc.encode(pre).length : 0);
  });
  vkProxy.addEventListener("compositionend", (ev) => {
    vkComposing = false;
    const txt = (ev && typeof ev.data === "string" && ev.data.length > 0) ? ev.data : vkProxy.value;
    vkProxy.value = "";
    if (txt) {
      sendTextToWasm(txt);
    } else {
      sendImePreeditToWasm("", 0);
    }
  });
  vkProxy.addEventListener("beforeinput", (ev) => {
    if (vkComposing || ev.isComposing) return;
    if (ev.inputType === "insertFromPaste") return;
    if (ev.inputType === "deleteContentBackward") {
      ev.preventDefault();
      sendSpecialKey(5); // IG_KEY_BACKSPACE
    } else if (ev.inputType === "deleteWordBackward") {
      ev.preventDefault();
      sendSpecialKey(5, 2); // Ctrl+Backspace
    } else if (ev.inputType === "deleteContentForward") {
      ev.preventDefault();
      sendSpecialKey(6); // IG_KEY_DELETE
    } else if (ev.inputType === "insertLineBreak" || ev.inputType === "insertParagraph") {
      ev.preventDefault();
      sendSpecialKey(2); // IG_KEY_ENTER
    }
  });
  vkProxy.addEventListener("input", (ev) => {
    if (vkComposing || (ev && ev.isComposing)) return;
    if (ev && ev.inputType === "insertFromPaste") {
      vkProxy.value = "";
      return;
    }
    if (ev && ev.inputType === "deleteContentBackward") {
      vkProxy.value = "";
      sendSpecialKey(5);
      return;
    }
    const txt = vkProxy.value || (ev && typeof ev.data === "string" ? ev.data : "");
    vkProxy.value = "";
    if (txt) sendTextToWasm(txt);
  });

  let activeTouchMode = "none"; // "none" | "pointer" | "touch"
  let activeTouchId = -1;

  inputSurface.addEventListener("pointerenter", () => {
    cachedRect = canvas.getBoundingClientRect();
  });
  inputSurface.addEventListener("dragover", (ev) => {
    if (!wasm.ig_wasm_file_drop) return;
    if (ev.dataTransfer && ev.dataTransfer.types &&
        Array.from(ev.dataTransfer.types).includes("Files")) {
      ev.preventDefault();
      ev.dataTransfer.dropEffect = "copy";
    }
  });
  inputSurface.addEventListener("drop", (ev) => {
    if (!wasm.ig_wasm_file_drop) return;
    const files = ev.dataTransfer && ev.dataTransfer.files;
    if (!files || files.length === 0) return;
    ev.preventDefault();
    cachedRect = canvas.getBoundingClientRect();
    const [x, y] = relPos(ev);
    const names = Array.from(files).map((f) => f.name).filter(Boolean).join("\n");
    if (!names) return;
    const payload = { x, y, names, timeMs: performance.now(), getWasm: () => wasm, getMem: () => mem, enc, schedule };
    if (webOsMod) webOsMod.dispatchFileDrop(payload);
    else loadWebOs().then((os) => os.dispatchFileDrop(payload)).catch(() => {});
  });
  inputSurface.addEventListener("pointermove", (ev) => {
    const [x, y] = relPos(ev);
    if (ev.pointerType === "touch") {
      if (activeTouchMode === "pointer" && ev.pointerId === activeTouchId) {
        const ts = performance.now();
        lastInteractionMs = ts;
        lastScrollInputMs = ts;
        /* Queue raw touchmove samples per frame for fling velocity while coalescing rendering to 1 rAF */
        queuePendingTouch(ev.pointerId, x, y, ts);
        schedule();
      }
      return;
    }
    /* Coalesce 1000Hz pointer bursts per rAF (identical to Wayland wl_flush_pending_motion) */
    pendingPtrX = x;
    pendingPtrY = y;
    pendingPtrMs = performance.now();
    pendingPtrDirty = true;
    schedule();
  });
  inputSurface.addEventListener("pointerleave", () => {
    pendingPtrDirty = false;
    if (wasm.ig_wasm_pointer_leave) {
      wasm.ig_wasm_pointer_leave(performance.now());
      schedule();
    }
  });
  inputSurface.addEventListener("pointerdown", (ev) => {
    flushPendingPtr();
    lastInteractionMs = performance.now();
    armIdleChunkPreloader();
    if (ev.pointerType === "touch") {
      if (activeTouchMode === "none") {
        pendingTouchQueue.length = 0;
        cachedRect = canvas.getBoundingClientRect();
        const [x, y] = relPos(ev);
        try { inputSurface.setPointerCapture(ev.pointerId); } catch {}
        activeTouchMode = "pointer";
        activeTouchId = ev.pointerId;
        lastInputWasTouch = true;
        if (wasm.ig_wasm_touch_down) wasm.ig_wasm_touch_down(ev.pointerId, x, y, performance.now());
        schedule();
      }
      return;
    }
    const [x, y] = relPos(ev);
    // Let browser native Back/Forward history own mouse side buttons (3/4) to avoid double-navigation!
    if (ev.button === 3 || ev.button === 4) return;
    lastInputWasTouch = false;
    if (wasm.ig_wasm_set_mods) wasm.ig_wasm_set_mods(domMods(ev));
    wasm.ig_wasm_pointer_button(x, y, ev.button, 1, performance.now());
    const wantVk = Boolean(wasm.ig_wasm_focus_is_text_input && wasm.ig_wasm_focus_is_text_input() !== 0);
    if (wantVk) {
      // Prevent default mousedown focus shift onto canvas so vkProxy keeps desktop IME focus!
      ev.preventDefault();
      syncVirtualKeyboard(true);
    } else {
      syncVirtualKeyboard(false);
      try { inputSurface.focus({ preventScroll: true }); } catch { inputSurface.focus(); }
    }
    schedule();
  });
  window.addEventListener("pointerup", (ev) => {
    flushPendingPtr();
    const [x, y] = relPos(ev);
    if (ev.pointerType === "touch") {
      if (activeTouchMode === "pointer" && ev.pointerId === activeTouchId) {
        flushPendingTouch();
        activeTouchMode = "none";
        activeTouchId = -1;
        lastInteractionMs = performance.now();
        if (wasm.ig_wasm_touch_up) wasm.ig_wasm_touch_up(ev.pointerId, x, y, performance.now());
        syncVirtualKeyboard(true);
        schedule();
      }
      return;
    }
    if (ev.button === 3 || ev.button === 4) return;
    if (wasm.ig_wasm_set_mods) wasm.ig_wasm_set_mods(domMods(ev));
    wasm.ig_wasm_pointer_button(x, y, ev.button, 0, performance.now());
    syncVirtualKeyboard(true);
    schedule();
  });
  window.addEventListener("pointercancel", (ev) => {
    if (ev.pointerType === "touch") {
      if (activeTouchMode === "pointer" && ev.pointerId === activeTouchId) {
        pendingTouchQueue.length = 0;
        activeTouchMode = "none";
        activeTouchId = -1;
        if (wasm.ig_wasm_touch_cancel) wasm.ig_wasm_touch_cancel(ev.pointerId, performance.now());
        schedule();
      }
      return;
    }
    pendingPtrDirty = false;
    if (wasm.ig_wasm_pointer_cancel) {
      wasm.ig_wasm_pointer_cancel(performance.now());
      schedule();
    }
  });
  const cancelActiveInput = () => {
    pendingPtrDirty = false;
    pendingTouchQueue.length = 0;
    activeTouchMode = "none";
    activeTouchId = -1;
    if (wasm.ig_wasm_pointer_cancel) {
      wasm.ig_wasm_pointer_cancel(performance.now());
      schedule();
    }
  };
  window.addEventListener("blur", cancelActiveInput);
  document.addEventListener("visibilitychange", () => {
    if (document.hidden) cancelActiveInput();
  });

  // Prevent synthetic touch-compatibility mousedown from stealing focus away from mobile virtual keyboard proxy,
  // and suppress Linux/Windows middle-click autoscroll icon when middle-clicking a link.
  inputSurface.addEventListener("mousedown", (ev) => {
    if (lastInputWasTouch && document.activeElement === vkProxy) {
      ev.preventDefault();
    }
    if (ev.button === 1 && wasm.ig_wasm_hovered_href_len && wasm.ig_wasm_hovered_href_len() > 0) {
      ev.preventDefault();
    }
  });

  // TouchEvent fallback (older Safari/WebKit & synthetic TouchEvents)
  inputSurface.addEventListener("touchstart", (ev) => {
    if (activeTouchMode !== "none" || !ev.touches || ev.touches.length !== 1) return;
    pendingTouchQueue.length = 0;
    cachedRect = canvas.getBoundingClientRect();
    const t = ev.touches[0];
    const [x, y] = relPos(t);
    activeTouchMode = "touch";
    activeTouchId = t.identifier;
    lastInputWasTouch = true;
    armIdleChunkPreloader();
    const ts = performance.now();
    lastInteractionMs = ts;
    if (wasm.ig_wasm_touch_down) wasm.ig_wasm_touch_down(t.identifier, x, y, ts);
    schedule();
  }, { passive: true });
  inputSurface.addEventListener("touchmove", (ev) => {
    if (activeTouchMode !== "none") ev.preventDefault();
    if (activeTouchMode !== "touch") return;
    for (let i = 0; i < ev.changedTouches.length; i++) {
      const t = ev.changedTouches[i];
      if (t.identifier === activeTouchId) {
        const [x, y] = relPos(t);
        const ts = performance.now();
        lastInteractionMs = ts;
        lastScrollInputMs = ts;
        queuePendingTouch(t.identifier, x, y, ts);
        schedule();
        break;
      }
    }
  }, { passive: false });
  inputSurface.addEventListener("touchend", (ev) => {
    if (activeTouchMode === "touch") {
      for (let i = 0; i < ev.changedTouches.length; i++) {
        const t = ev.changedTouches[i];
        if (t.identifier === activeTouchId) {
          flushPendingTouch();
          const [x, y] = relPos(t);
          activeTouchMode = "none";
          activeTouchId = -1;
          const ts = performance.now();
          lastInteractionMs = ts;
          if (wasm.ig_wasm_touch_up) wasm.ig_wasm_touch_up(t.identifier, x, y, ts);
          schedule();
          break;
        }
      }
    }
    // iOS Safari requires synchronous .focus() directly inside touchend (not pointerup) to open virtual keyboard!
    if (lastInputWasTouch || isCoarsePointer()) {
      syncVirtualKeyboard(true);
    }
    // Suppress browser compatibility mousedown/focus on inputSurface whenever vkProxy is active
    if (document.activeElement === vkProxy) {
      ev.preventDefault();
    }
  }, { passive: false });
  inputSurface.addEventListener("touchcancel", (ev) => {
    if (activeTouchMode !== "touch") return;
    for (let i = 0; i < ev.changedTouches.length; i++) {
      const t = ev.changedTouches[i];
      if (t.identifier === activeTouchId) {
        pendingTouchQueue.length = 0;
        activeTouchMode = "none";
        activeTouchId = -1;
        if (wasm.ig_wasm_touch_cancel) wasm.ig_wasm_touch_cancel(t.identifier, performance.now());
        schedule();
        break;
      }
    }
  }, { passive: true });

  let lastTrackpadMs = -1e9;
  inputSurface.addEventListener("wheel", (ev) => {
    if (ev.ctrlKey || ev.metaKey) return;
    ev.preventDefault();
    flushPendingPtr();
    const [x, y] = relPos(ev);
    const ts = performance.now();
    let dx = ev.deltaX, dy = ev.deltaY;
    const rawDx = dx, rawDy = dy;
    let v120x = 0, v120y = 0;
    let source = 1; // 0 = IG_WHEEL_MOUSE, 1 = IG_WHEEL_TOUCHPAD, 2 = IG_WHEEL_CONTINUOUS
    if (ev.deltaMode === 1) {
      source = 0;
      v120x = rawDx !== 0 ? (Math.round(rawDx / 3) * 120 || (rawDx > 0 ? 120 : -120)) : 0;
      v120y = rawDy !== 0 ? (Math.round(rawDy / 3) * 120 || (rawDy > 0 ? 120 : -120)) : 0;
      dx *= 32; dy *= 32;
    } else if (ev.deltaMode === 2) {
      source = 0;
      v120x = rawDx > 0 ? 120 : (rawDx < 0 ? -120 : 0);
      v120y = rawDy > 0 ? 120 : (rawDy < 0 ? -120 : 0);
      dx *= 400; dy *= 400;
    } else {
      const inTrackpadStream = (ts - lastTrackpadMs) < 220;
      const wdX = (typeof ev.wheelDeltaX === "number") ? ev.wheelDeltaX : 0;
      const wdY = (typeof ev.wheelDeltaY === "number") ? ev.wheelDeltaY : 0;
      const hasWheelDelta = (wdX !== 0 || wdY !== 0);
      const isAxisDiscrete = (d, wd) => {
        if (d === 0) return !hasWheelDelta || wd === 0;
        if (hasWheelDelta) {
          return wd !== 0 && (Math.abs(wd) % 120 === 0) && Math.abs(d) >= 40;
        }
        return Math.abs(d) >= 50;
      };
      const anyNonZero = (rawDx !== 0 || rawDy !== 0);
      if (!inTrackpadStream && anyNonZero &&
          isAxisDiscrete(rawDx, wdX) && isAxisDiscrete(rawDy, wdY)) {
        source = 0;
        if (rawDx !== 0) {
          const ux = (Math.abs(Math.round(rawDx)) % 120 === 0) ? 120 : 100;
          v120x = (hasWheelDelta && wdX !== 0 && (Math.abs(wdX) % 120 === 0))
            ? (Math.sign(rawDx) * Math.abs(Math.round(wdX)))
            : (Math.round(rawDx / ux) * 120);
        }
        if (rawDy !== 0) {
          const uy = (Math.abs(Math.round(rawDy)) % 120 === 0) ? 120 : 100;
          v120y = (hasWheelDelta && wdY !== 0 && (Math.abs(wdY) % 120 === 0))
            ? (Math.sign(rawDy) * Math.abs(Math.round(wdY)))
            : (Math.round(rawDy / uy) * 120);
        }
      } else {
        source = 1;
        lastTrackpadMs = ts;
      }
    }
    if (ev.shiftKey && Math.abs(dy) > 0.01 && Math.abs(dx) < 0.01) {
      dx = dy; dy = 0;
      v120x = v120y; v120y = 0;
    }
    const smooth = (source === 0) ? 1 : 0;
    lastInteractionMs = ts;
    lastScrollInputMs = ts;
    armIdleChunkPreloader();
    if (wasm.ig_wasm_wheel_ex) {
      wasm.ig_wasm_wheel_ex(x, y, dx, dy, v120x, v120y, source, smooth, ts);
    } else {
      wasm.ig_wasm_wheel(x, y, dx, dy, smooth, ts);
    }
    schedule();
  }, { passive: false });

  // Selective contextmenu pass-through: suppress browser menu ONLY when an Igni node/menu handles it.
  // Always schedule() so a stale Igni context menu dismissed on empty space repaints away immediately.
  inputSurface.addEventListener("contextmenu", (ev) => {
    flushPendingPtr();
    const [x, y] = relPos(ev);
    const handled = wasm.ig_wasm_context_menu
      ? wasm.ig_wasm_context_menu(x, y, domMods(ev), performance.now())
      : 0;
    if (handled !== 0) {
      ev.preventDefault();
    }
    schedule();
  });

  // Synchronous native clipboard bridge (zero permission prompts across Chrome, Firefox/Zen, Safari)
  const isAppTarget = (t) => {
    if (!t || t === window || t === document || t === document.body || t === document.documentElement) return true;
    if (t === canvas || t === inputSurface || t === vkProxy || t === a11yRoot) return true;
    return Boolean(a11yRoot && a11yRoot.contains(t));
  };
  const readWasmClipboardText = () => {
    if (!wasm.ig_wasm_clipboard_read_ptr || !wasm.ig_wasm_clipboard_read_len) return "";
    const ptr = wasm.ig_wasm_clipboard_read_ptr();
    const len = wasm.ig_wasm_clipboard_read_len();
    if (!ptr || len === 0) return "";
    return dec.decode(new Uint8Array(mem.buffer, ptr, len));
  };
  let lastKeyCopyMs = -1000;
  let lastKeyCopyWrote = false;
  let lastKeyCutMs = -1000;
  let lastKeyCutWrote = false;

  window.addEventListener("paste", (ev) => {
    if (!isAppTarget(ev.target)) return;
    const text = ev.clipboardData ? ev.clipboardData.getData("text/plain") : "";
    const bytes = enc.encode(text || "");
    if (wasm.ig_wasm_clipboard_alloc && wasm.ig_wasm_clipboard_set_incoming) {
      const MAX_CLIP_BYTES = 4 * 1024 * 1024;
      let n = bytes.length;
      if (n > MAX_CLIP_BYTES) {
        n = MAX_CLIP_BYTES;
        while (n > 0 && (bytes[n] & 0xC0) === 0x80) n--;
      }
      if (n > 0) {
        const ptr = wasm.ig_wasm_clipboard_alloc(n);
        if (ptr) {
          new Uint8Array(mem.buffer, ptr, n).set(bytes.subarray(0, n));
          wasm.ig_wasm_clipboard_set_incoming(ptr, n);
        }
      } else {
        wasm.ig_wasm_clipboard_set_incoming(0, 0);
      }
    }
    if (ev.target === vkProxy) vkProxy.value = "";
    const now = performance.now();
    wasm.ig_wasm_key(0x100 + 0x76, 2, 1, 0, 0, now);
    wasm.ig_wasm_key(0x100 + 0x76, 2, 0, 0, 0, now);
    ev.preventDefault();
    schedule();
  });

  window.addEventListener("copy", (ev) => {
    if (!isAppTarget(ev.target)) return;
    const now = performance.now();
    let wrote = (now - lastKeyCopyMs <= 50) && lastKeyCopyWrote;
    if (now - lastKeyCopyMs > 50) {
      const seqBefore = clipWriteSeq;
      inNativeClipboardEvent = true;
      wasm.ig_wasm_key(0x100 + 0x63, 2, 1, 0, 0, now);
      wasm.ig_wasm_key(0x100 + 0x63, 2, 0, 0, 0, now);
      inNativeClipboardEvent = false;
      wrote = clipWriteSeq !== seqBefore;
    }
    if (wrote && ev.clipboardData) {
      ev.clipboardData.setData("text/plain", readWasmClipboardText());
      ev.preventDefault();
    }
    schedule();
  });

  window.addEventListener("cut", (ev) => {
    if (!isAppTarget(ev.target)) return;
    const now = performance.now();
    let wrote = (now - lastKeyCutMs <= 50) && lastKeyCutWrote;
    if (now - lastKeyCutMs > 50) {
      const seqBefore = clipWriteSeq;
      inNativeClipboardEvent = true;
      wasm.ig_wasm_key(0x100 + 0x78, 2, 1, 0, 0, now);
      wasm.ig_wasm_key(0x100 + 0x78, 2, 0, 0, 0, now);
      inNativeClipboardEvent = false;
      wrote = clipWriteSeq !== seqBefore;
    }
    if (wrote && ev.clipboardData) {
      ev.clipboardData.setData("text/plain", readWasmClipboardText());
      ev.preventDefault();
    }
    schedule();
  });

  window.addEventListener("keydown", (ev) => {
    if (skipLink && ev.target === skipLink) return;
    if (!isAppTarget(ev.target)) return;
    lastInteractionMs = performance.now();
    armIdleChunkPreloader();
    const k = mapDomKey(ev);
    const m = domMods(ev);
    const keyLower = (ev.key && ev.key.length === 1) ? ev.key.toLowerCase() : "";
    const hasPrimary = (m & (2 | 8)) !== 0;

    // When IME / virtual-keyboard proxy is focused, let browser composition & input events own
    // dead keys, CJK IME preedit, and printable characters, while window.keydown owns shortcuts & nav!
    if (ev.target === vkProxy) {
      if (vkComposing || ev.isComposing || ev.key === "Dead" || ev.key === "Process" ||
          ev.key === "Unidentified" || ev.keyCode === 229) {
        return;
      }
      if (!(m & (2 | 4 | 8)) && ev.key && ev.key.length === 1) {
        return;
      }
    }

    // Native clipboard chords: never preventDefault so browser fires synchronous paste/copy/cut!
    if (hasPrimary && !(m & 4) && !(m & 1)) {
      if (keyLower === "v") {
        // Defer to synchronous native "paste" event so external system clipboard is read with 0 prompts
        return;
      }
      if (keyLower === "c" || keyLower === "x") {
        const now = performance.now();
        const seqBefore = clipWriteSeq;
        wasm.ig_wasm_key(k, m, 1, 0, 0, now);
        const wrote = clipWriteSeq !== seqBefore;
        if (keyLower === "c") { lastKeyCopyMs = now; lastKeyCopyWrote = wrote; }
        else                  { lastKeyCutMs  = now; lastKeyCutWrote  = wrote; }
        schedule();
        return;
      }
    }

    if (hasPrimary && k === 2) ev.preventDefault(); // Ctrl/Cmd+Enter -> submit / run action
    if (hasPrimary && !(m & 1) && !(m & 4) && keyLower === "k") {
      ev.preventDefault(); // Ctrl/Cmd+K -> Command Palette (never hijack Ctrl+J Downloads!)
    }
    if ((m & 4) && (m & 1) && !hasPrimary && keyLower === "i") {
      ev.preventDefault(); // Alt+Shift+I -> Web Element Inspector (leaves Ctrl+Shift+I for DevTools!)
    }
    if (hasPrimary && !(m & 1) && !(m & 4) && keyLower === "a") {
      ev.preventDefault(); // Prevent selecting hidden 1px #ig-a11y-root mirror nodes
    }
    if (hasPrimary && !(m & 4) && (keyLower === "z" || keyLower === "y")) {
      ev.preventDefault(); // Prevent <textarea>'s empty undo stack from swallowing Igni Undo/Redo
    }
    // Option 1 (Core-First Crisp Zoom): intercept Ctrl/Cmd++ and Ctrl/Cmd+- directly;
    // Ctrl/Cmd+0 conditionally prevents default via WASM bit 1 when Igni zoom != 100% (never traps saved browser zoom).
    if (hasPrimary && !(m & 4) && (k === 15 || k === 16)) {
      ev.preventDefault();
    }
    // When vkProxy is focused, prevent native <textarea> Enter/Backspace/Delete mutations so beforeinput won't double-fire
    if (ev.target === vkProxy && (k === 2 || k === 5 || k === 6)) {
      ev.preventDefault();
    }

    const scratchPtr = wasm.ig_wasm_scratch_ptr();
    let tlen = 0;
    if (ev.key && ev.key.length === 1 && !(m & (2 | 4 | 8))) {
      const b = enc.encode(ev.key);
      new Uint8Array(mem.buffer, scratchPtr, b.length).set(b);
      tlen = b.length;
    }
    const consumed = wasm.ig_wasm_key(k, m, 1, scratchPtr, tlen, performance.now());
    if ((consumed & 2) !== 0) {
      ev.preventDefault();
    }

    // Tab boundary escape: only preventDefault when WASM consumed Tab internally!
    if (k === 1 && !(m & (2 | 4 | 8))) {
      if ((consumed & 1) !== 0) {
        ev.preventDefault();
      } else if (ev.shiftKey && document.activeElement !== inputSurface) {
        a11yBridge.syncingFocus = true;
        try { inputSurface.focus({ preventScroll: true }); } catch { inputSurface.focus(); }
        a11yBridge.syncingFocus = false;
      }
    } else if ((consumed & 1) !== 0 && !(m & (2 | 4 | 8)) &&
               (k === 2 || k === 4 || k === 11 || k === 12 || k === 13 || k === 14)) {
      // Prevent native <a href>/<button> Enter/Space click synthesis so mirrored DOM links activate ONCE!
      ev.preventDefault();
    }
    syncVirtualKeyboard(true);
    schedule();
  });
  window.addEventListener("keyup", (ev) => {
    if (skipLink && ev.target === skipLink) return;
    if (!isAppTarget(ev.target)) return;
    if (ev.target === vkProxy && (vkComposing || ev.isComposing || ev.key === "Dead" ||
        ev.key === "Process" || ev.key === "Unidentified" || ev.keyCode === 229)) return;
    wasm.ig_wasm_key(mapDomKey(ev), domMods(ev), 0, 0, 0, performance.now());
    schedule();
  });

  const pushHashToWasm = () => {
    if (!wasm.ig_wasm_on_hash_change) return;
    const h = (routerMode === 1)
      ? (window.location.pathname + window.location.hash)
      : (window.location.hash || "#/");
    const hb = enc.encode(h);
    const n = Math.min(hb.length, 4095);
    const sp = wasm.ig_wasm_scratch_ptr();
    if (n > 0) new Uint8Array(mem.buffer, sp, n).set(hb.subarray(0, n));
    wasm.ig_wasm_on_hash_change(sp, n);
    schedule();
  };
  window.addEventListener("hashchange", pushHashToWasm);
  window.addEventListener("popstate", pushHashToWasm);

  // Generic connection-aware idle route-chunk preloader (100% app-agnostic via ig_wasm_router_chunk_at)
  function discoverRouterChunks() {
    if (!wasm || !wasm.ig_wasm_router_chunk_at || !wasm.ig_wasm_scratch_ptr) return [];
    const seen = new Set();
    const out = [];
    const sp = wasm.ig_wasm_scratch_ptr();
    for (let i = 0; i < 64; i++) {
      const n = wasm.ig_wasm_router_chunk_at(i, sp, 128) >>> 0;
      if (n === 0) break;
      const name = dec.decode(new Uint8Array(mem.buffer, sp, Math.min(n, 128)));
      if (CHUNK_NAME_RE.test(name) && !seen.has(name)) {
        seen.add(name);
        out.push(name);
      }
    }
    return out;
  }

  function shouldIdlePreloadChunks() {
    if (opts.idlePreload === false) return false;
    const conn = navigator.connection || navigator.mozConnection || navigator.webkitConnection;
    if (conn) {
      if (conn.saveData === true) return false;
      const et = String(conn.effectiveType || "").toLowerCase();
      if (et === "2g" || et === "slow-2g") return false;
    }
    return true;
  }

  let idlePreloadStarted = false;
  function startIdleChunkPreloader() {
    if (destroyed || idlePreloadStarted || !wasm || !wasm.ig_wasm_router_chunk_at) return;
    if (!shouldIdlePreloadChunks()) return;
    const queue = discoverRouterChunks();
    if (queue.length === 0) return;
    idlePreloadStarted = true;
    let cursor = 0;

    const scheduleNext = () => {
      if (destroyed || cursor >= queue.length || !shouldIdlePreloadChunks()) return;
      if (typeof window.requestIdleCallback === "function") {
        preloadUsingRic = true;
        preloadIdleHandle = window.requestIdleCallback(step, { timeout: 2500 });
      } else {
        preloadUsingRic = false;
        preloadIdleHandle = setTimeout(step, 120);
      }
    };

    const step = () => {
      preloadIdleHandle = 0;
      if (destroyed || !shouldIdlePreloadChunks()) return;
      const now = performance.now();
      if (document.hidden || (document.visibilityState && document.visibilityState !== "visible") ||
          activeTouchMode !== "none" || lastFrameAnim ||
          (lastInteractionMs > 0 && (now - lastInteractionMs) < 1000)) {
        if (preloadPauseTimerId) clearTimeout(preloadPauseTimerId);
        preloadPauseTimerId = setTimeout(() => {
          preloadPauseTimerId = 0;
          scheduleNext();
        }, 600);
        return;
      }
      while (cursor < queue.length) {
        const name = queue[cursor++];
        if (chunkInstantiated.has(name) || chunkCompiledMod.has(name) || chunkCompiled.has(name)) {
          continue;
        }
        prefetchRouteChunk(name)
          .catch(() => {})
          .finally(() => {
            if (destroyed || cursor >= queue.length) return;
            if (preloadPauseTimerId) clearTimeout(preloadPauseTimerId);
            preloadPauseTimerId = setTimeout(() => {
              preloadPauseTimerId = 0;
              scheduleNext();
            }, 900);
          });
        return;
      }
    };

    scheduleNext();
  }

  /* Arm idle background route-chunk preloading once the user engages (or immediately if opts.idlePreload === true),
   * keeping cold initial '/' load strictly lazy (0 eager chunk fetches on bounce visits) while warming routes on idle. */
  function armIdleChunkPreloader() {
    if (destroyed || idlePreloadStarted || preloadStartTimerId) return;
    if (!shouldIdlePreloadChunks()) return;
    preloadStartTimerId = setTimeout(() => {
      preloadStartTimerId = 0;
      startIdleChunkPreloader();
    }, 800);
  }

  function destroy() {
    if (destroyed) return;
    destroyed = true;
    if (rafId) { cancelAnimationFrame(rafId); rafId = 0; }
    if (timerWakeId) { clearTimeout(timerWakeId); timerWakeId = 0; }
    if (resizeSettleId) { clearTimeout(resizeSettleId); resizeSettleId = 0; }
    if (pinchSettleId) { clearTimeout(pinchSettleId); pinchSettleId = 0; }
    if (preloadStartTimerId) { clearTimeout(preloadStartTimerId); preloadStartTimerId = 0; }
    if (preloadPauseTimerId) { clearTimeout(preloadPauseTimerId); preloadPauseTimerId = 0; }
    if (preloadIdleHandle) {
      if (preloadUsingRic && typeof window.cancelIdleCallback === "function") {
        window.cancelIdleCallback(preloadIdleHandle);
      } else {
        clearTimeout(preloadIdleHandle);
      }
      preloadIdleHandle = 0;
    }
  }

  if (opts.idlePreload === true) {
    armIdleChunkPreloader();
  }

  schedule();
  window.__igni = {
    renderer: renderer.name,
    version: appVersion,
    wasm,
    registerExternalImage,
    unregisterExternalImage,
    frameCount,
    presentedFrameCount,
    gpuBusyDeferrals,
    gpuTier: currentGpuTier,
    detectedGpuTier: renderer.detectedGpuTier !== undefined ? renderer.detectedGpuTier : 2,
    loadedChunks: Array.from(chunkInstantiated.keys()),
    syncInstantiatedChunks,
    get compiledChunks() { return Array.from(chunkCompiledMod.keys()); },
    chunkTimings,
    get atlasStats() {
      return {
        uploadCount: atlas.uploadCount,
        uploadBytes: atlas.uploadBytes,
        resetCount: atlas.resetCount,
        cachedRuns: atlas.cache.size,
        penY: atlas.penY,
      };
    },
    get textCacheStats() {
      return {
        hits: wasm.ig_wasm_text_cache_hits ? (wasm.ig_wasm_text_cache_hits() >>> 0) : 0,
        misses: wasm.ig_wasm_text_cache_misses ? (wasm.ig_wasm_text_cache_misses() >>> 0) : 0,
      };
    },
    get shaderScale() {
      return wasm.ig_wasm_shader_render_scale ? wasm.ig_wasm_shader_render_scale() : 1.0;
    },
    get pendingShaders() {
      return Boolean(renderer.hasPendingShaders && renderer.hasPendingShaders());
    },
    vkProxy,
    inputSurface,
    isTextInputFocused: () => Boolean(wasm.ig_wasm_focus_is_text_input && wasm.ig_wasm_focus_is_text_input() !== 0),
    isHighContrast: () => Boolean(wasm.ig_wasm_get_high_contrast && wasm.ig_wasm_get_high_contrast() !== 0),
    setHighContrast: (on) => {
      if (wasm.ig_wasm_set_high_contrast) {
        wasm.ig_wasm_set_high_contrast(on ? 1 : 0);
        schedule();
      }
    },
    get effectiveDpr() { return dpr; },
    get pinchScale() { return settledPinchScale; },
    setGpuTier: (t) => {
      currentGpuTier = Math.max(0, Math.min(2, t | 0));
      slowFrameScore = 0;
      if (wasm.ig_wasm_set_gpu_tier) wasm.ig_wasm_set_gpu_tier(currentGpuTier);
      if (renderer.setGpuTier) renderer.setGpuTier(currentGpuTier);
      window.__igni.gpuTier = currentGpuTier;
      forcePresent = true;
      schedule();
    },
    toggleTheme: () => { wasm.ig_wasm_toggle_theme(); schedule(); },
    setHash: (h) => { window.location.hash = h; pushHashToWasm(); },
    prefetchRouteChunk,
    destroy,
  };
  Object.assign(window.__igni, pendingDebug);
  if (typeof ext.onDebug === "function") {
    const dbg = ext.onDebug();
    if (dbg && typeof dbg === "object") Object.assign(window.__igni, dbg);
  }
  return { renderer: renderer.name, version: appVersion, wasm, gpuTier: currentGpuTier, destroy };
}
