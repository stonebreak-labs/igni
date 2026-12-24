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
  "+": 15, "=": 15, "-": 16, "0": 17, F3: 18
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

// 0..3: proportional system UI sans (400/500/600/700), 4..7: system monospace (400/500/600/700)
function fontCss(slot, px) {
  const mono = slot >= 4;
  const weights = [400, 500, 600, 700];
  const w = weights[slot & 3];
  const fam = mono
    ? '"JetBrains Mono", "Adwaita Mono", ui-monospace, SFMono-Regular, Menlo, monospace'
    : '"Adwaita Sans", "Inter", system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif';
  return `${w} ${px}px ${fam}`;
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
    this.dirty = true;
    this.dirtyY0 = 0;
    this.dirtyY1 = 4;
    this.overflowedThisFrame = false;
    this.cache = new Map();
    this.measureCache = new Map();
  }

  beginFrame() {
    this.overflowedThisFrame = false;
    if (this.penY > ATLAS_H - 128) {
      this.ctx.clearRect(0, 0, ATLAS_W, ATLAS_H);
      this.cache.clear();
      this.penX = 2;
      this.penY = 2;
      this.rowH = 0;
      this.dirtyY0 = 0;
      this.dirtyY1 = ATLAS_H;
      this.dirty = true;
      return true;
    }
    return false;
  }

  measureRun(slot, logicalPx, scale, str) {
    const sc = (scale && scale >= 0.25) ? scale : 1;
    const physPx = Math.max(8, Math.round(logicalPx * sc));
    const key = `${slot}:${physPx}:${str}`;
    let physW = this.measureCache.get(key);
    if (physW === undefined) {
      this.ctx.font = fontCss(slot, physPx);
      physW = this.ctx.measureText(str).width;
      if (this.measureCache.size > 8192) this.measureCache.clear();
      this.measureCache.set(key, physW);
    }
    return physW / sc;
  }

  getRun(slot, logicalPx, scale, str) {
    const sc = (scale && scale >= 0.25) ? scale : 1;
    const physPx = Math.max(8, Math.round(logicalPx * sc));
    const key = `${slot}:${physPx}:${str}`;
    let g = this.cache.get(key);
    if (g) return g;

    this.ctx.font = fontCss(slot, physPx);
    const tm = this.ctx.measureText(str);
    const bbL = Number.isFinite(tm.actualBoundingBoxLeft) ? Math.max(0, tm.actualBoundingBoxLeft) : 0;
    const bbR = Number.isFinite(tm.actualBoundingBoxRight) ? Math.max(tm.width, tm.actualBoundingBoxRight) : tm.width;
    const padL = Math.max(2, Math.min(16, Math.ceil(bbL) + 1));
    const padR = Math.max(2, Math.min(16, Math.ceil(Math.max(0, bbR - tm.width)) + 1));
    const w = Math.min(ATLAS_W - 4, Math.max(1, Math.ceil(tm.width) + padL + padR));
    const lineH = Math.max(6, Math.round(Math.ceil(logicalPx * 1.38) * sc));
    const asc = (tm.fontBoundingBoxAscent > 0) ? tm.fontBoundingBoxAscent : (physPx * 0.78);
    const desc = (tm.fontBoundingBoxDescent > 0) ? tm.fontBoundingBoxDescent : (physPx * 0.22);
    const halfLead = Math.max(0, (lineH - (asc + desc)) * 0.5);
    const baselineOff = Math.round(halfLead) + Math.round(asc);
    const h = Math.max(lineH, Math.ceil(baselineOff + desc + 2));

    if (this.penX + w + 2 > ATLAS_W) {
      this.penX = 2;
      this.penY += this.rowH + 2;
      this.rowH = 0;
    }
    if (this.penY + h + 2 > ATLAS_H) {
      this.ctx.clearRect(0, 0, ATLAS_W, ATLAS_H);
      this.cache.clear();
      this.penX = 2;
      this.penY = 2;
      this.rowH = 0;
      this.dirtyY0 = 0;
      this.dirtyY1 = ATLAS_H;
      this.overflowedThisFrame = true;
    }

    const x = this.penX;
    const y = this.penY;
    this.penX += w + 2;
    if (h > this.rowH) this.rowH = h;

    this.ctx.fillStyle = "#ffffff";
    this.ctx.textBaseline = "alphabetic";
    this.ctx.fillText(str, x + padL, y + baselineOff);
    this.dirtyY0 = Math.min(this.dirtyY0, y);
    this.dirtyY1 = Math.max(this.dirtyY1, Math.min(ATLAS_H, y + h + 2));
    this.dirty = true;

    g = {
      w, h, padL,
      u0: x / ATLAS_W, v0: y / ATLAS_H,
      u1: (x + w) / ATLAS_W, v1: (y + h) / ATLAS_H,
    };
    this.cache.set(key, g);
    return g;
  }

  getDirtySlice() {
    const y0 = Math.max(0, Math.min(ATLAS_H - 1, this.dirtyY0));
    const y1 = Math.max(y0 + 1, Math.min(ATLAS_H, this.dirtyY1));
    const h = y1 - y0;
    const pixels = this.ctx.getImageData(0, y0, ATLAS_W, h).data;
    this.dirtyY0 = ATLAS_H;
    this.dirtyY1 = 0;
    this.dirty = false;
    return { y0, h, pixels };
  }

  markFullDirty() {
    this.dirtyY0 = 0;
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

// ==================== WebGPU Renderer (WGSL Primary, Linear RGBA16F + Kawase Blur) ====================

async function createWebGPURenderer(canvas, baseUrl, skipProbe = false, gpuTierOverride = null) {
  if (!("gpu" in navigator)) return null;
  let adapter = null;
  try { adapter = await navigator.gpu.requestAdapter(); } catch { return null; }
  if (!adapter) return null;
  // Start WGSL shader fetches immediately in parallel with requestDevice() + swapchain probe
  const wgslPromise = Promise.all([
    fetchText(`${baseUrl}/webgpu/ui_sdf.wgsl`),
    fetchText(`${baseUrl}/webgpu/ui_vector.wgsl`),
    fetchText(`${baseUrl}/webgpu/ui_blur.wgsl`),
  ]);
  wgslPromise.catch(() => {});
  const adapterInfo = adapter.info || {};
  const isFallbackAdapter = Boolean(
    adapterInfo.isFallbackAdapter ||
    adapter.isFallbackAdapter ||
    isSoftwareRendererStr(adapterInfo.description) ||
    isSoftwareRendererStr(adapterInfo.architecture) ||
    isSoftwareRendererStr(adapterInfo.vendor)
  );
  const detectedGpuTier = isFallbackAdapter ? 0 : 2;
  let gpuTier = (gpuTierOverride !== null) ? gpuTierOverride : detectedGpuTier;
  let sceneSampleCount = (gpuTier >= 2) ? 4 : 1;
  let device = null;
  try { device = await adapter.requestDevice(); } catch { return null; }
  const swapFormat = navigator.gpu.getPreferredCanvasFormat();
  const failWebGpu = (pCtx) => {
    try { if (pCtx) pCtx.unconfigure(); } catch {}
    try { device.destroy(); } catch {}
    return null;
  };

  // Probe swapchain backing & actual pixel presentation on a throwaway canvas first
  // so main canvas stays clean for deterministic WebGL2 fallback if WebGPU fails or presents black.
  if (!skipProbe) {
    const probe = document.createElement("canvas");
    probe.width = 16; probe.height = 16;
    const probeCtx = probe.getContext("webgpu");
    if (!probeCtx) return failWebGpu(null);
    const safePopScope = async () => {
      try { return await device.popErrorScope(); } catch { return new Error("webgpu device lost"); }
    };
    try {
      device.pushErrorScope("validation");
      probeCtx.configure({ device, format: swapFormat, alphaMode: "premultiplied" });
      const pt = probeCtx.getCurrentTexture();
      if (!pt || pt.width === 0) { await safePopScope(); return failWebGpu(probeCtx); }
      const penc = device.createCommandEncoder();
      const pp = penc.beginRenderPass({
        colorAttachments: [{
          view: pt.createView(),
          loadOp: "clear",
          storeOp: "store",
          clearValue: { r: 0.0, g: 1.0, b: 0.0, a: 1.0 },
        }],
      });
      pp.end();
      device.queue.submit([penc.finish()]);
      await device.queue.onSubmittedWorkDone();
    } catch {
      await safePopScope();
      return failWebGpu(probeCtx);
    }
    const probeErr = await safePopScope();
    if (probeErr) return failWebGpu(probeCtx);

    try {
      const readback = document.createElement("canvas");
      readback.width = 4; readback.height = 4;
      const rctx = readback.getContext("2d", { willReadFrequently: true });
      if (!rctx) return failWebGpu(probeCtx);
      rctx.clearRect(0, 0, 4, 4);
      rctx.drawImage(probe, 0, 0, 4, 4);
      const px = rctx.getImageData(2, 2, 1, 1).data;
      if (!(px[1] > 128 && px[3] > 128)) return failWebGpu(probeCtx);
    } catch {
      return failWebGpu(probeCtx);
    }
    try { probeCtx.unconfigure(); } catch {}
  }

  let deviceLost = false;
  device.addEventListener("uncapturederror", (ev) => {
    console.error("WebGPU uncaptured error:", ev && ev.error ? ev.error.message : ev);
  });
  device.lost.then(() => { deviceLost = true; }).catch(() => { deviceLost = true; });

  const ctx = canvas.getContext("webgpu");
  if (!ctx) return failWebGpu(null);
  ctx.configure({ device, format: swapFormat, alphaMode: "premultiplied" });

  const [sdfSrc, vecSrc, blurSrc] = await wgslPromise;

  const sdfMod  = device.createShaderModule({ code: sdfSrc });
  const vecMod  = device.createShaderModule({ code: vecSrc });
  const blurMod = device.createShaderModule({ code: blurSrc });

  const shaderMods = [["ui_sdf.wgsl", sdfMod], ["ui_vector.wgsl", vecMod], ["ui_blur.wgsl", blurMod]];
  const compInfos = await Promise.all(shaderMods.map(([, mod]) => mod.getCompilationInfo ? mod.getCompilationInfo() : null));
  for (let i = 0; i < shaderMods.length; i++) {
    const info = compInfos[i];
    if (!info) continue;
    const errs = info.messages.filter(m => m.type === "error");
    if (errs.length > 0) {
      console.error(`WGSL compile error in ${shaderMods[i][0]}:`, errs.map(e => `${e.lineNum}:${e.linePos} ${e.message}`).join("\n"));
      return failWebGpu(ctx);
    }
  }

  const premulBlend = {
    color: { srcFactor: "one", dstFactor: "one-minus-src-alpha", operation: "add" },
    alpha: { srcFactor: "one", dstFactor: "one-minus-src-alpha", operation: "add" },
  };
  const sceneFormat = "rgba16float";

  const blurBGL = device.createBindGroupLayout({
    entries: [
      { binding: 0, visibility: GPUShaderStage.FRAGMENT, buffer: { type: "uniform" } },
      { binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "float" } },
      { binding: 2, visibility: GPUShaderStage.FRAGMENT, sampler: { type: "filtering" } },
    ],
  });
  const blurPL = device.createPipelineLayout({ bindGroupLayouts: [blurBGL] });

  const sdfBGL0 = device.createBindGroupLayout({
    entries: [
      { binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { type: "uniform" } },
      { binding: 1, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { type: "read-only-storage" } },
      { binding: 2, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "float" } },
      { binding: 3, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "float" } },
      { binding: 4, visibility: GPUShaderStage.FRAGMENT, sampler: { type: "filtering" } },
    ],
  });
  const sdfBGL1 = device.createBindGroupLayout({
    entries: [
      { binding: 0, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "float" } },
      { binding: 1, visibility: GPUShaderStage.FRAGMENT, sampler: { type: "filtering" } },
    ],
  });
  const sdfPL = device.createPipelineLayout({ bindGroupLayouts: [sdfBGL0, sdfBGL1] });

  let sdfPipe = null;
  let vecPipe = null;
  let drsBlitPipe = null;
  const vecBGCache = new Array(512).fill(null);

  function buildScenePipelines(samples) {
    sceneSampleCount = samples;
    sdfPipe = device.createRenderPipeline({
      layout: sdfPL,
      vertex: { module: sdfMod, entryPoint: "vs_main" },
      fragment: { module: sdfMod, entryPoint: "fs_main", targets: [{ format: sceneFormat, blend: premulBlend }] },
      primitive: { topology: "triangle-list" },
      multisample: { count: sceneSampleCount },
    });

    vecPipe = device.createRenderPipeline({
      layout: "auto",
      vertex: {
        module: vecMod,
        entryPoint: "vs_main",
        buffers: [{
          arrayStride: 24,
          attributes: [
            { shaderLocation: 0, offset: 0, format: "float32x2" },
            { shaderLocation: 1, offset: 8, format: "float32x4" },
          ],
        }],
      },
      fragment: { module: vecMod, entryPoint: "fs_main", targets: [{ format: sceneFormat, blend: premulBlend }] },
      primitive: { topology: "triangle-list" },
      multisample: { count: sceneSampleCount },
    });

    drsBlitPipe = device.createRenderPipeline({
      layout: blurPL,
      vertex: { module: blurMod, entryPoint: "vs_main" },
      fragment: { module: blurMod, entryPoint: "fs_main", targets: [{ format: sceneFormat, blend: premulBlend }] },
      primitive: { topology: "triangle-list" },
      multisample: { count: sceneSampleCount },
    });
    vecBGCache.fill(null);
  }

  buildScenePipelines(sceneSampleCount);

  const blurPipe = device.createRenderPipeline({
    layout: blurPL,
    vertex: { module: blurMod, entryPoint: "vs_main" },
    fragment: { module: blurMod, entryPoint: "fs_main", targets: [{ format: sceneFormat }] },
    primitive: { topology: "triangle-list" },
  });

  const presentPipe = device.createRenderPipeline({
    layout: blurPL,
    vertex: { module: blurMod, entryPoint: "vs_main" },
    fragment: { module: blurMod, entryPoint: "fs_main", targets: [{ format: swapFormat }] },
    primitive: { topology: "triangle-list" },
  });

  const sdfUniBuf  = device.createBuffer({ size: 32, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
  const quadBuf    = device.createBuffer({ size: 16384 * QUAD_BYTES, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
  const vecVtxBuf  = device.createBuffer({ size: 65536 * 24, usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST });
  const vecIdxBuf  = device.createBuffer({ size: 196608 * 4, usage: GPUBufferUsage.INDEX | GPUBufferUsage.COPY_DST });
  const vecUniPool = device.createBuffer({ size: 512 * 256, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
  const blurUniPool = device.createBuffer({ size: 128 * 256, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
  const shaderUboPool = device.createBuffer({ size: 128 * 512, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
  const shaderPcPool  = device.createBuffer({ size: 128 * 256, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });

  const shaderBGL = device.createBindGroupLayout({
    entries: [
      { binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { type: "uniform" } },
      { binding: 1, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { type: "uniform" } },
      { binding: 2, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: "float" } },
      { binding: 3, visibility: GPUShaderStage.FRAGMENT, sampler: { type: "filtering" } },
    ],
  });
  const shaderPL = device.createPipelineLayout({ bindGroupLayouts: [shaderBGL] });
  const WGSL_SHADER_VS = `
struct IgShaderUbo {
  u_rect_px:      vec4<f32>,
  u_clip_rect:    vec4<f32>,
  u_clip_radii:   vec4<f32>,
  u_radii:        vec4<f32>,
  u_time_dpi:     vec4<f32>,
  u_flags:        vec4<f32>,
  u_theme_bg:     vec4<f32>,
  u_theme_accent: vec4<f32>,
  u_params:       array<vec4<f32>, 24>,
};
struct IgShaderPC {
  viewport_extra: vec4<f32>,
  xform_mat:      vec4<f32>,
  xform_t:        vec4<f32>,
};
@group(0) @binding(0) var<uniform> ubo: IgShaderUbo;
@group(0) @binding(1) var<uniform> pc:  IgShaderPC;

struct IgShaderOut {
  @builtin(position) pos: vec4<f32>,
  @location(0) v_uv:        vec2<f32>,
  @location(1) v_local_px:  vec2<f32>,
  @location(2) v_screen_px: vec2<f32>,
};

@vertex fn vs_main(@builtin(vertex_index) vi: u32) -> IgShaderOut {
  var corners = array<vec2<f32>, 6>(
    vec2<f32>(0.0, 0.0), vec2<f32>(1.0, 0.0), vec2<f32>(0.0, 1.0),
    vec2<f32>(0.0, 1.0), vec2<f32>(1.0, 0.0), vec2<f32>(1.0, 1.0)
  );
  let c = corners[vi];
  let local_px = c * ubo.u_rect_px.zw;
  let world_px = ubo.u_rect_px.xy + local_px;
  let screen_px = vec2<f32>(
    pc.xform_mat.x * world_px.x + pc.xform_mat.y * world_px.y + pc.xform_t.x,
    pc.xform_mat.z * world_px.x + pc.xform_mat.w * world_px.y + pc.xform_t.y
  );
  let vp = max(pc.viewport_extra.xy, vec2<f32>(1.0));
  let ndc = vec2<f32>((screen_px.x / vp.x) * 2.0 - 1.0, 1.0 - (screen_px.y / vp.y) * 2.0);
  var out: IgShaderOut;
  out.pos = vec4<f32>(ndc, 0.0, 1.0);
  out.v_uv = c;
  out.v_local_px = local_px;
  out.v_screen_px = select(screen_px, world_px, pc.xform_t.w > 0.5);
  return out;
}
`;
  const shaderPipes = new Map();
  function getShaderPipe(shaderId, shaderCtx, forDrs1x = false) {
    if (!shaderCtx || !shaderId) return null;
    const ver = shaderCtx.getVer(shaderId);
    if (!ver) return null;
    const cached = shaderPipes.get(shaderId);
    if (cached && cached.ver === ver) {
      if (cached.failed) return null;
      const existing = forDrs1x ? cached.pipe1x : cached.pipe;
      if (existing) return existing;
    }
    if (!cached && shaderPipes.size >= 64) {
      for (const [k] of shaderPipes) {
        if (shaderCtx.getVer(k) === 0) shaderPipes.delete(k);
      }
      if (shaderPipes.size >= 64) {
        const oldest = shaderPipes.keys().next().value;
        if (oldest !== undefined) shaderPipes.delete(oldest);
      }
    }
    const src = shaderCtx.getWgsl(shaderId);
    if (!src) return null;
    let pushedScope = false;
    try {
      if (typeof device.pushErrorScope === "function") {
        device.pushErrorScope("validation");
        pushedScope = true;
      }
      const mod = (cached && cached.ver === ver && cached.mod)
        ? cached.mod
        : device.createShaderModule({ code: WGSL_SHADER_VS + "\n" + src });
      const pipe = device.createRenderPipeline({
        layout: shaderPL,
        vertex: { module: mod, entryPoint: "vs_main" },
        fragment: { module: mod, entryPoint: "fs_main", targets: [{ format: sceneFormat, blend: premulBlend }] },
        primitive: { topology: "triangle-list" },
        multisample: { count: forDrs1x ? 1 : sceneSampleCount },
      });
      if (pushedScope) {
        pushedScope = false;
        device.popErrorScope().then((gpuErr) => {
          if (gpuErr) {
            console.error("WebGPU custom shader validation error:", gpuErr.message || gpuErr);
            const cur = shaderPipes.get(shaderId);
            if (cur && cur.ver === ver) shaderPipes.set(shaderId, { ver, mod: null, pipe: null, pipe1x: null, failed: true });
          }
        }).catch(() => {});
      }
      const entry = (cached && cached.ver === ver)
        ? cached
        : { ver, mod, pipe: null, pipe1x: null, failed: false };
      entry.mod = mod;
      if (forDrs1x) entry.pipe1x = pipe;
      else entry.pipe = pipe;
      shaderPipes.set(shaderId, entry);
      return pipe;
    } catch (err) {
      if (pushedScope) {
        device.popErrorScope().catch(() => {});
      }
      console.error("WebGPU custom shader error:", err);
      shaderPipes.set(shaderId, { ver, mod: null, pipe: null, pipe1x: null, failed: true });
      return null;
    }
  }

  const atlasTex = device.createTexture({
    size: [ATLAS_W, ATLAS_H, 1],
    format: "rgba8unorm",
    usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT,
  });
  const atlasView = atlasTex.createView();
  const sampler = device.createSampler({ magFilter: "linear", minFilter: "linear" });

  // 1x1 white fallback texture + cached image samplers + GPU mipmap blit pipelines
  const whiteTex = device.createTexture({
    size: [1, 1, 1],
    format: "rgba8unorm",
    usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST,
  });
  device.queue.writeTexture({ texture: whiteTex }, new Uint8Array([255, 255, 255, 255]), { bytesPerRow: 4, rowsPerImage: 1 }, [1, 1, 1]);
  const whiteView = whiteTex.createView();
  const whiteImgBG = device.createBindGroup({
    layout: sdfBGL1,
    entries: [
      { binding: 0, resource: whiteView },
      { binding: 1, resource: sampler },
    ],
  });

  const imgSamplers = [
    device.createSampler({ magFilter: "linear",  minFilter: "linear",  mipmapFilter: "linear",  addressModeU: "clamp-to-edge", addressModeV: "clamp-to-edge" }),
    device.createSampler({ magFilter: "linear",  minFilter: "linear",  mipmapFilter: "linear",  addressModeU: "repeat",        addressModeV: "repeat" }),
    device.createSampler({ magFilter: "nearest", minFilter: "nearest", mipmapFilter: "nearest", addressModeU: "clamp-to-edge", addressModeV: "clamp-to-edge" }),
    device.createSampler({ magFilter: "nearest", minFilter: "nearest", mipmapFilter: "nearest", addressModeU: "repeat",        addressModeV: "repeat" }),
  ];
  function pickImgSampler(flags) {
    const isNear = (flags & 4) !== 0;
    const isRep  = (flags & 16) !== 0;
    return imgSamplers[(isNear ? 2 : 0) + (isRep ? 1 : 0)];
  }

  const mipMod = device.createShaderModule({
    code: `
struct MipOut { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> };
@vertex fn vs_mip(@builtin(vertex_index) vi: u32) -> MipOut {
  var p = array<vec2<f32>, 3>(vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));
  var u = array<vec2<f32>, 3>(vec2<f32>(0.0, 1.0), vec2<f32>(2.0, 1.0), vec2<f32>(0.0, -1.0));
  var o: MipOut; o.pos = vec4<f32>(p[vi], 0.0, 1.0); o.uv = u[vi]; return o;
}
@group(0) @binding(0) var mip_src: texture_2d<f32>;
@group(0) @binding(1) var mip_smp: sampler;
@fragment fn fs_mip(in: MipOut) -> @location(0) vec4<f32> {
  return textureSample(mip_src, mip_smp, in.uv);
}
`,
  });
  const mipPipeSrgb = device.createRenderPipeline({
    layout: "auto",
    vertex: { module: mipMod, entryPoint: "vs_mip" },
    fragment: { module: mipMod, entryPoint: "fs_mip", targets: [{ format: "rgba8unorm-srgb" }] },
    primitive: { topology: "triangle-list" },
  });
  const mipPipeUnorm = device.createRenderPipeline({
    layout: "auto",
    vertex: { module: mipMod, entryPoint: "vs_mip" },
    fragment: { module: mipMod, entryPoint: "fs_mip", targets: [{ format: "rgba8unorm" }] },
    primitive: { topology: "triangle-list" },
  });
  const webgpuImages = new Map();
  let imgGenCounter = 1;

  function generateWebGPUMips(tex, format, mipLevels) {
    if (mipLevels <= 1) return;
    const pipe = (format === "rgba8unorm-srgb") ? mipPipeSrgb : mipPipeUnorm;
    const bgl = pipe.getBindGroupLayout(0);
    const enc = device.createCommandEncoder();
    for (let lvl = 1; lvl < mipLevels; lvl++) {
      const srcView = tex.createView({ baseMipLevel: lvl - 1, mipLevelCount: 1 });
      const dstView = tex.createView({ baseMipLevel: lvl, mipLevelCount: 1 });
      const bg = device.createBindGroup({
        layout: bgl,
        entries: [{ binding: 0, resource: srcView }, { binding: 1, resource: sampler }],
      });
      const mp = enc.beginRenderPass({
        colorAttachments: [{ view: dstView, loadOp: "clear", storeOp: "store", clearValue: { r: 0, g: 0, b: 0, a: 0 } }],
      });
      mp.setPipeline(pipe);
      mp.setBindGroup(0, bg);
      mp.draw(3, 1, 0, 0);
      mp.end();
    }
    device.queue.submit([enc.finish()]);
  }

  function createOrReplaceWebGPUImage(id, w, h, flags, uploadFn) {
    const prev = webgpuImages.get(id);
    if (prev) {
      try { prev.tex.destroy(); } catch {}
      webgpuImages.delete(id);
    }
    const cw = Math.max(1, Math.min(maxTexDim, w | 0));
    const ch = Math.max(1, Math.min(maxTexDim, h | 0));
    const wantMip = (flags & 1) !== 0 && (cw > 1 || ch > 1);
    const mipLevels = wantMip ? Math.min(16, Math.floor(Math.log2(Math.max(cw, ch))) + 1) : 1;
    const fmt = (flags & 64) !== 0 ? "rgba8unorm" : "rgba8unorm-srgb";
    const usage = GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT;
    const tex = device.createTexture({ size: [cw, ch, 1], mipLevelCount: mipLevels, format: fmt, usage });
    uploadFn(tex, cw, ch);
    if (mipLevels > 1) generateWebGPUMips(tex, fmt, mipLevels);
    const view = tex.createView();
    const imgSamp = pickImgSampler(flags);
    const imgBG = device.createBindGroup({
      layout: sdfBGL1,
      entries: [{ binding: 0, resource: view }, { binding: 1, resource: imgSamp }],
    });
    webgpuImages.set(id, { tex, view, w: cw, h: ch, fmt, mipLevels, flags, imgSamp, imgBG, gen: ++imgGenCounter });
    shaderBGCache.clear();
  }

  const maxTexDim = Math.min(8192, (device.limits && device.limits.maxTextureDimension2D) || 8192);
  const RT_QUANT = 256;
  let allocW = 0, allocH = 0, allocHW = 0, allocHH = 0, allocQW = 0, allocQH = 0;
  let sceneMsaaTex = null, sceneTex = null, halfTex = null, quarterTex = null, drsTex = null;
  let sceneMsaaView = null, sceneView = null, halfView = null, quarterView = null, drsView = null;
  let sdfBG = null;
  let presentBG = null;
  const blurBGCache = new Map();
  const shaderBGCache = new Map();

  function getVecBG(slotIdx) {
    let bg = vecBGCache[slotIdx];
    if (!bg) {
      bg = device.createBindGroup({
        layout: vecPipe.getBindGroupLayout(0),
        entries: [{ binding: 0, resource: { buffer: vecUniPool, offset: slotIdx * 256, size: 64 } }],
      });
      vecBGCache[slotIdx] = bg;
    }
    return bg;
  }

  function getShaderBG(uboSlot, pcSlot, imgId = 0) {
    const imgEntry = imgId ? webgpuImages.get(imgId) : null;
    const imgTag = imgEntry ? imgEntry.gen : 0;
    const key = `${uboSlot}:${pcSlot}:${imgTag}`;
    let bg = shaderBGCache.get(key);
    if (!bg) {
      if (shaderBGCache.size > 512) shaderBGCache.clear();
      bg = device.createBindGroup({
        layout: shaderBGL,
        entries: [
          { binding: 0, resource: { buffer: shaderUboPool, offset: uboSlot * 512, size: 512 } },
          { binding: 1, resource: { buffer: shaderPcPool,  offset: pcSlot * 256,  size: 48  } },
          { binding: 2, resource: imgEntry ? imgEntry.view : whiteView },
          { binding: 3, resource: imgEntry ? imgEntry.imgSamp : sampler },
        ],
      });
      shaderBGCache.set(key, bg);
    }
    return bg;
  }

  function getBlurBG(slotIdx, srcTag, srcView) {
    const key = `${slotIdx}:${srcTag}`;
    let bg = blurBGCache.get(key);
    if (!bg) {
      bg = device.createBindGroup({
        layout: blurBGL,
        entries: [
          { binding: 0, resource: { buffer: blurUniPool, offset: slotIdx * 256, size: 32 } },
          { binding: 1, resource: srcView },
          { binding: 2, resource: sampler },
        ],
      });
      blurBGCache.set(key, bg);
    }
    return bg;
  }

  function ensureTargets(w, h, allowShrink) {
    const cw = Math.max(1, Math.min(maxTexDim, w));
    const ch = Math.max(1, Math.min(maxTexDim, h));
    const needW = Math.min(maxTexDim, Math.max(RT_QUANT, Math.ceil(cw / RT_QUANT) * RT_QUANT));
    const needH = Math.min(maxTexDim, Math.max(RT_QUANT, Math.ceil(ch / RT_QUANT) * RT_QUANT));
    const mustGrow = !sceneTex || cw > allocW || ch > allocH;
    const canShrink = allowShrink && sceneTex && (allocW > needW + RT_QUANT || allocH > needH + RT_QUANT);
    if (!mustGrow && !canShrink) return;
    if (sceneMsaaTex) sceneMsaaTex.destroy();
    if (sceneTex) sceneTex.destroy();
    if (halfTex) halfTex.destroy();
    if (quarterTex) quarterTex.destroy();
    if (drsTex) drsTex.destroy();
    blurBGCache.clear();
    allocW = needW; allocH = needH;
    allocHW = Math.max(1, Math.floor(allocW / 2)); allocHH = Math.max(1, Math.floor(allocH / 2));
    allocQW = Math.max(1, Math.floor(allocHW / 2)); allocQH = Math.max(1, Math.floor(allocHH / 2));
    const u = GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING;
    if (sceneSampleCount > 1) {
      sceneMsaaTex  = device.createTexture({ size: [allocW, allocH, 1], sampleCount: sceneSampleCount, format: sceneFormat, usage: GPUTextureUsage.RENDER_ATTACHMENT });
      sceneMsaaView = sceneMsaaTex.createView();
    } else {
      sceneMsaaTex  = null;
      sceneMsaaView = null;
    }
    sceneTex     = device.createTexture({ size: [allocW, allocH, 1], format: sceneFormat, usage: u });
    halfTex      = device.createTexture({ size: [allocHW, allocHH, 1], format: sceneFormat, usage: u });
    quarterTex   = device.createTexture({ size: [allocQW, allocQH, 1], format: sceneFormat, usage: u });
    drsTex       = device.createTexture({ size: [allocW, allocH, 1], format: sceneFormat, usage: u });
    sceneView     = sceneTex.createView();
    halfView      = halfTex.createView();
    quarterView   = quarterTex.createView();
    drsView       = drsTex.createView();
    sdfBG = device.createBindGroup({
      layout: sdfBGL0,
      entries: [
        { binding: 0, resource: { buffer: sdfUniBuf } },
        { binding: 1, resource: { buffer: quadBuf } },
        { binding: 2, resource: atlasView },
        { binding: 3, resource: halfView },
        { binding: 4, resource: sampler },
      ],
    });
    presentBG = device.createBindGroup({
      layout: blurBGL,
      entries: [
        { binding: 0, resource: { buffer: blurUniPool, offset: 127 * 256, size: 32 } },
        { binding: 1, resource: sceneView },
        { binding: 2, resource: sampler },
      ],
    });
  }

  const sdfUniArr = new Float32Array(8);
  const blurUniArr = new Float32Array(8);
  let inFlight = 0;

  return {
    name: "WebGPU",
    maxTexDim,
    detectedGpuTier,
    get gpuTier() { return gpuTier; },
    setGpuTier(t) {
      gpuTier = t;
      const wantSamples = (gpuTier >= 2) ? 4 : 1;
      if (wantSamples !== sceneSampleCount) {
        buildScenePipelines(wantSamples);
        shaderPipes.clear();
        if (sceneMsaaTex) { sceneMsaaTex.destroy(); sceneMsaaTex = null; sceneMsaaView = null; }
        if (sceneTex) { sceneTex.destroy(); sceneTex = null; }
        if (halfTex) { halfTex.destroy(); halfTex = null; }
        if (quarterTex) { quarterTex.destroy(); quarterTex = null; }
        if (drsTex) { drsTex.destroy(); drsTex = null; drsView = null; }
        allocW = 0; allocH = 0;
        sdfBG = null; presentBG = null;
        blurBGCache.clear();
      }
    },
    isGpuBusy() {
      return !deviceLost && inFlight >= 2;
    },
    createImageRgba8(id, pixels, w, h, flags) {
      if (deviceLost) return;
      const copy = new Uint8Array(pixels);
      createOrReplaceWebGPUImage(id, w, h, flags, (tex, cw, ch) => {
        device.queue.writeTexture({ texture: tex, mipLevel: 0 }, copy, { bytesPerRow: cw * 4, rowsPerImage: ch }, [cw, ch, 1]);
      });
    },
    updateImageRgba8(id, pixels, w, h) {
      if (deviceLost) return;
      const cur = webgpuImages.get(id);
      const copy = new Uint8Array(pixels);
      if (cur && cur.w === w && cur.h === h) {
        device.queue.writeTexture({ texture: cur.tex, mipLevel: 0 }, copy, { bytesPerRow: w * 4, rowsPerImage: h }, [w, h, 1]);
        if (cur.mipLevels > 1) generateWebGPUMips(cur.tex, cur.fmt, cur.mipLevels);
      } else {
        createOrReplaceWebGPUImage(id, w, h, cur ? cur.flags : 0, (tex, cw, ch) => {
          device.queue.writeTexture({ texture: tex, mipLevel: 0 }, copy, { bytesPerRow: cw * 4, rowsPerImage: ch }, [cw, ch, 1]);
        });
      }
    },
    createImageExternal(id, source, w, h, flags) {
      if (deviceLost || !source) return;
      createOrReplaceWebGPUImage(id, w, h, flags, (tex, cw, ch) => {
        try {
          device.queue.copyExternalImageToTexture({ source }, { texture: tex }, [cw, ch]);
        } catch (err) {
          console.error("WebGPU copyExternalImageToTexture failed:", err);
        }
      });
    },
    destroyImage(id) {
      const cur = webgpuImages.get(id);
      if (cur) {
        try { cur.tex.destroy(); } catch {}
        webgpuImages.delete(id);
        shaderBGCache.clear();
      }
    },
    render(atlas, w, h, scale, timeSec, clearRgba, mem, quadPtr, quadCount, vtxPtr, vtxCount, idxPtr, idxCount, opsPtr, opsCount, shaderCtx, allowShrink = false) {
      if (deviceLost || w < 1 || h < 1) return;
      let swapTex = null;
      try { swapTex = ctx.getCurrentTexture(); } catch { return; }
      if (!swapTex || swapTex.width < 1 || swapTex.height < 1) return;

      const drawW = Math.max(1, Math.min(maxTexDim, w, swapTex.width));
      const drawH = Math.max(1, Math.min(maxTexDim, h, swapTex.height));
      ensureTargets(drawW, drawH, allowShrink);

      if (atlas && atlas.dirty) {
        const { y0, h: dh, pixels } = atlas.getDirtySlice();
        device.queue.writeTexture(
          { texture: atlasTex, origin: [0, y0, 0] },
          pixels,
          { bytesPerRow: ATLAS_W * 4, rowsPerImage: dh },
          [ATLAS_W, dh, 1]
        );
      }

      const hw = Math.max(1, Math.floor(drawW / 2)), hh = Math.max(1, Math.floor(drawH / 2));
      const qw = Math.max(1, Math.floor(hw / 2)),    qh = Math.max(1, Math.floor(hh / 2));
      const sceneUvX = drawW / allocW, sceneUvY = drawH / allocH;
      const halfUvX  = hw / allocHW,   halfUvY  = hh / allocHH;
      const qtrUvX   = qw / allocQW,   qtrUvY   = qh / allocQH;

      sdfUniArr[0] = drawW; sdfUniArr[1] = drawH;
      sdfUniArr[2] = halfUvX; sdfUniArr[3] = halfUvY;
      sdfUniArr[4] = scale; sdfUniArr[5] = timeSec;
      sdfUniArr[6] = 0; sdfUniArr[7] = 0;
      device.queue.writeBuffer(sdfUniBuf, 0, sdfUniArr);

      const safeQuads = Math.min(16384, quadCount);
      const safeVtx   = Math.min(65536, vtxCount);
      const safeIdx   = Math.min(196608, idxCount);
      if (safeQuads > 0) {
        device.queue.writeBuffer(quadBuf, 0, new Uint8Array(mem.buffer, quadPtr, safeQuads * QUAD_BYTES));
      }
      if (safeVtx > 0 && safeIdx > 0) {
        device.queue.writeBuffer(vecVtxBuf, 0, new Uint8Array(mem.buffer, vtxPtr, safeVtx * 24));
        device.queue.writeBuffer(vecIdxBuf, 0, new Uint8Array(mem.buffer, idxPtr, safeIdx * 4));
      }
      if (shaderCtx && shaderCtx.uboCount > 0 && shaderCtx.uboPtr) {
        const cnt = Math.min(128, shaderCtx.uboCount);
        device.queue.writeBuffer(shaderUboPool, 0, new Uint8Array(mem.buffer, shaderCtx.uboPtr, cnt * 512));
      }

      const opView = new DataView(mem.buffer, opsPtr, opsCount * OP_BYTES);
      const enc = device.createCommandEncoder();

      let vecSlot = 0;
      let blurSlot = 0;
      let shaderSlot = 0;

      const writeBlurSlot = (slotIdx, tx, ty, off, mode, uvx, uvy) => {
        blurUniArr[0] = tx; blurUniArr[1] = ty; blurUniArr[2] = off; blurUniArr[3] = mode;
        blurUniArr[4] = uvx; blurUniArr[5] = uvy; blurUniArr[6] = 0; blurUniArr[7] = 0;
        device.queue.writeBuffer(blurUniPool, slotIdx * 256, blurUniArr);
        return slotIdx * 256;
      };

      const scaleBlurScissor = (bx0, by0, bx1, by1, dstW, dstH) => {
        if (!(bx1 > bx0 && by1 > by0)) return [0, 0, dstW, dstH];
        const sx = dstW / drawW, sy = dstH / drawH;
        const x0 = Math.max(0, Math.min(dstW - 1, Math.floor(bx0 * sx)));
        const y0 = Math.max(0, Math.min(dstH - 1, Math.floor(by0 * sy)));
        const x1 = Math.max(x0 + 1, Math.min(dstW, Math.ceil(bx1 * sx)));
        const y1 = Math.max(y0 + 1, Math.min(dstH, Math.ceil(by1 * sy)));
        return [x0, y0, x1 - x0, y1 - y0];
      };

      const runBlurPass = (pipe, dstView, dstW, dstH, bg, scissor = null) => {
        const bp = enc.beginRenderPass({
          colorAttachments: [{ view: dstView, loadOp: "clear", storeOp: "store", clearValue: { r: 0, g: 0, b: 0, a: 0 } }],
        });
        bp.setViewport(0, 0, dstW, dstH, 0, 1);
        if (scissor) {
          bp.setScissorRect(scissor[0], scissor[1], scissor[2], scissor[3]);
        } else {
          bp.setScissorRect(0, 0, dstW, dstH);
        }
        bp.setPipeline(pipe);
        bp.setBindGroup(0, bg);
        bp.draw(3, 1, 0, 0);
        bp.end();
      };

      let lastSplitIdx = -1;
      for (let i = 0; i < opsCount; i++) {
        const k = opView.getUint32(i * OP_BYTES, true);
        if (k === 2 && gpuTier >= 2) {
          lastSplitIdx = i;
        } else if (k === 3 && opView.getFloat32(i * OP_BYTES + 12, true) > 0.5) {
          lastSplitIdx = i;
        }
      }

      const beginScenePass = (loadOp, isFinal) => {
        const attachment = sceneMsaaView ? {
          view: sceneMsaaView,
          resolveTarget: sceneView,
          loadOp,
          storeOp: isFinal ? "discard" : "store",
          clearValue: { r: srgbToLin(clearRgba[0]), g: srgbToLin(clearRgba[1]), b: srgbToLin(clearRgba[2]), a: 1.0 },
        } : {
          view: sceneView,
          loadOp,
          storeOp: "store",
          clearValue: { r: srgbToLin(clearRgba[0]), g: srgbToLin(clearRgba[1]), b: srgbToLin(clearRgba[2]), a: 1.0 },
        };
        const p = enc.beginRenderPass({ colorAttachments: [attachment] });
        p.setViewport(0, 0, drawW, drawH, 0, 1);
        p.setScissorRect(0, 0, drawW, drawH);
        return p;
      };

      let pass = beginScenePass("clear", lastSplitIdx < 0);
      let drewSinceBlur = true;

      for (let i = 0; i < opsCount; i++) {
        const base = i * OP_BYTES;
        const kind  = opView.getUint32(base + 0, true);
        const first = opView.getUint32(base + 4, true);
        const count = opView.getUint32(base + 8, true);
        const blurPx = opView.getFloat32(base + 12, true);

        if (kind === 0 && count > 0 && first + count <= safeQuads) {
          pass.setPipeline(sdfPipe);
          pass.setBindGroup(0, sdfBG);
          pass.setBindGroup(1, whiteImgBG);
          pass.draw(6, count, 0, first);
          drewSinceBlur = true;
        } else if (kind === 4 && first < safeQuads) {
          const imgEnt = webgpuImages.get(count);
          pass.setPipeline(sdfPipe);
          pass.setBindGroup(0, sdfBG);
          pass.setBindGroup(1, imgEnt ? imgEnt.imgBG : whiteImgBG);
          pass.draw(6, 1, 0, first);
          drewSinceBlur = true;
        } else if (kind === 1 && count > 0 && first + count <= safeIdx && vecSlot < 512) {
          const curSlot = vecSlot++;
          const pcFloats = new Float32Array(mem.buffer, opsPtr + base + 16, 16);
          device.queue.writeBuffer(vecUniPool, curSlot * 256, pcFloats);
          pass.setPipeline(vecPipe);
          pass.setBindGroup(0, getVecBG(curSlot));
          pass.setVertexBuffer(0, vecVtxBuf);
          pass.setIndexBuffer(vecIdxBuf, "uint32");
          pass.drawIndexed(count, 1, first, 0, 0);
          drewSinceBlur = true;
        } else if (kind === 2 && gpuTier >= 2 && blurSlot + 3 <= 127) {
          if (!drewSinceBlur) continue;
          pass.end();
          const bx0 = opView.getFloat32(base + 32, true);
          const by0 = opView.getFloat32(base + 36, true);
          const bx1 = opView.getFloat32(base + 40, true);
          const by1 = opView.getFloat32(base + 44, true);
          const scH = scaleBlurScissor(bx0, by0, bx1, by1, hw, hh);
          const scQ = scaleBlurScissor(bx0, by0, bx1, by1, qw, qh);
          const rad = Math.min(3.0, Math.max(0.75, blurPx / 10.0));
          const s0 = blurSlot++, s1 = blurSlot++, s2 = blurSlot++;
          writeBlurSlot(s0, 1 / allocW,  1 / allocH,  rad,        0, sceneUvX, sceneUvY);
          writeBlurSlot(s1, 1 / allocHW, 1 / allocHH, rad * 1.15, 0, halfUvX,  halfUvY);
          writeBlurSlot(s2, 1 / allocQW, 1 / allocQH, rad * 1.25, 1, qtrUvX,   qtrUvY);
          runBlurPass(blurPipe, halfView,    hw, hh, getBlurBG(s0, "scene",   sceneView),   scH);
          runBlurPass(blurPipe, quarterView, qw, qh, getBlurBG(s1, "half",    halfView),    scQ);
          runBlurPass(blurPipe, halfView,    hw, hh, getBlurBG(s2, "quarter", quarterView), scH);
          pass = beginScenePass("load", i >= lastSplitIdx);
          drewSinceBlur = false;
        } else if (kind === 3 && count > 0 && first < 128 && shaderSlot < 128) {
          const isDrs = blurPx > 0.5 && drsView && blurSlot < 127;
          const sp = getShaderPipe(count, shaderCtx, isDrs);
          if (sp) {
            const curShSlot = shaderSlot++;
            const shImgId = opView.getUint32(base + 32, true);
            const pcBuf = new Float32Array(12);
            const rawOp = new Float32Array(mem.buffer, opsPtr + base + 16, 16);
            pcBuf[0] = rawOp[0]; pcBuf[1] = rawOp[1]; pcBuf[2] = rawOp[2]; pcBuf[3] = rawOp[3];
            pcBuf[4] = rawOp[8]; pcBuf[5] = rawOp[9]; pcBuf[6] = rawOp[10]; pcBuf[7] = rawOp[11];
            pcBuf[8] = rawOp[12]; pcBuf[9] = rawOp[13]; pcBuf[10] = rawOp[14]; pcBuf[11] = rawOp[15];
            device.queue.writeBuffer(shaderPcPool, curShSlot * 256, pcBuf);
            if (isDrs) {
              const drsW = Math.max(1, Math.min(drawW, Math.round(rawOp[0])));
              const drsH = Math.max(1, Math.min(drawH, Math.round(rawOp[1])));
              pass.end();
              const dp = enc.beginRenderPass({
                colorAttachments: [{ view: drsView, loadOp: "clear", storeOp: "store", clearValue: { r: 0, g: 0, b: 0, a: 0 } }],
              });
              dp.setViewport(0, 0, drsW, drsH, 0, 1);
              dp.setScissorRect(0, 0, drsW, drsH);
              dp.setPipeline(sp);
              dp.setBindGroup(0, getShaderBG(first, curShSlot, shImgId));
              dp.draw(6, 1, 0, 0);
              dp.end();

              pass = beginScenePass("load", i >= lastSplitIdx);
              const sDrs = blurSlot++;
              writeBlurSlot(sDrs, 1 / allocW, 1 / allocH, 0.0, 3, drsW / allocW, drsH / allocH);
              pass.setPipeline(drsBlitPipe);
              pass.setBindGroup(0, getBlurBG(sDrs, "drs", drsView));
              pass.draw(3, 1, 0, 0);
            } else {
              pass.setPipeline(sp);
              pass.setBindGroup(0, getShaderBG(first, curShSlot, shImgId));
              pass.draw(6, 1, 0, 0);
            }
            drewSinceBlur = true;
          }
        }
      }
      pass.end();

      // Single final Present pass (always uses reserved slot 127): linear RGBA16F -> sRGB OETF + Blue-Noise Dither
      writeBlurSlot(127, 1 / allocW, 1 / allocH, 1.0, 2, sceneUvX, sceneUvY);
      runBlurPass(presentPipe, swapTex.createView(), drawW, drawH, presentBG);

      device.queue.submit([enc.finish()]);
      inFlight++;
      device.queue.onSubmittedWorkDone()
        .then(() => { inFlight = Math.max(0, inFlight - 1); })
        .catch(() => { inFlight = 0; });
    },
  };
}

// ==================== WebGL2 Fallback Renderer (GLSL ES 3.00, Full Post-FX Parity) ====================

async function createWebGL2Renderer(canvas, baseUrl, onRestored = null, gpuTierOverride = null) {
  // Overlap GLSL shader fetches in parallel with the software-caveat probe and WebGL2 context creation
  const glslPromise = Promise.all([
    fetchText(`${baseUrl}/webgl2/ui_sdf.vert`),
    fetchText(`${baseUrl}/webgl2/ui_sdf.frag`),
    fetchText(`${baseUrl}/webgl2/ui_vector.vert`),
    fetchText(`${baseUrl}/webgl2/ui_vector.frag`),
    fetchText(`${baseUrl}/webgl2/ui_blur.vert`),
    fetchText(`${baseUrl}/webgl2/ui_blur.frag`),
  ]);
  glslPromise.catch(() => {});

  // Probe failIfMajorPerformanceCaveat on a tiny throwaway canvas to detect CPU software WebGL2
  let majorCaveat = false;
  try {
    const probe = document.createElement("canvas");
    probe.width = 1; probe.height = 1;
    const pgl = probe.getContext("webgl2", { failIfMajorPerformanceCaveat: true });
    if (!pgl) {
      majorCaveat = true;
    } else {
      const loseExt = pgl.getExtension("WEBGL_lose_context");
      if (loseExt) loseExt.loseContext();
    }
  } catch {
    majorCaveat = true;
  }

  const gl = canvas.getContext("webgl2", { alpha: false, antialias: false, premultipliedAlpha: true });
  let glRendererStr = "";
  if (gl) {
    try {
      const dbg = gl.getExtension("WEBGL_debug_renderer_info");
      if (dbg) glRendererStr = String(gl.getParameter(dbg.UNMASKED_RENDERER_WEBGL) || "");
      if (!glRendererStr) glRendererStr = String(gl.getParameter(gl.RENDERER) || "");
    } catch {
      glRendererStr = "";
    }
  }
  const detectedGpuTier = (majorCaveat || isSoftwareRendererStr(glRendererStr)) ? 0 : 2;
  let gpuTier = (gpuTierOverride !== null) ? gpuTierOverride : detectedGpuTier;
  if (!gl) throw new Error("Neither WebGPU nor WebGL2 is available");

  const [sdfVs, sdfFs, vecVs, vecFs, blVs, blFs] = await glslPromise;

  function link(vsSrc, fsSrc) {
    const compile = (type, src) => {
      const s = gl.createShader(type);
      gl.shaderSource(s, src);
      gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) {
        const log = gl.getShaderInfoLog(s) || "shader compile failed";
        gl.deleteShader(s);
        throw new Error(log);
      }
      return s;
    };
    let vs = null, fs = null, p = null;
    try {
      vs = compile(gl.VERTEX_SHADER, vsSrc);
      fs = compile(gl.FRAGMENT_SHADER, fsSrc);
      p = gl.createProgram();
      gl.attachShader(p, vs);
      gl.attachShader(p, fs);
      gl.linkProgram(p);
      if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
        const log = gl.getProgramInfoLog(p) || "program link failed";
        gl.deleteProgram(p);
        throw new Error(log);
      }
      return p;
    } finally {
      if (vs) gl.deleteShader(vs);
      if (fs) gl.deleteShader(fs);
    }
  }

  let linearRt = 0;
  let maxTexDim = 4096;
  const RT_QUANT = 256;
  let sdfProg = null, vecProg = null, blurProg = null;
  let emptyVao = null, vecVao = null, vecVbo = null, vecIbo = null;
  let quadTex = null, atlasTex = null, whiteTex = null;
  const glImages = new Map();
  const quadTexData = new Float32Array(1024 * 256 * 4);
  let allocW = 0, allocH = 0;
  let sceneRT = null, halfRT = null, quarterRT = null, drsRT = null;
  let sceneMsaaFbo = null, sceneMsaaRb = null;
  let msaaSamples = 0;
  let msaaProbed = false;
  let uSdfVp, uSdfBm, uSdfBq, uSdfQt, uSdfAt, uSdfBl, uSdfIm, uSdfLn;
  let uVecVp, uVecXm, uVecXt, uVecCl, uVecLn;
  let uBlSrc, uBlTs, uBlUm, uBlOff, uBlMod, uBlLn;
  const glShaderProgs = new Map();
  let resourcesReady = false;

  function initGlResources() {
    if (gl.isContextLost()) {
      resourcesReady = false;
      return false;
    }
    const useFloat = Boolean(gl.getExtension("EXT_color_buffer_float") || gl.getExtension("EXT_color_buffer_half_float"));
    linearRt = useFloat ? 1 : 0;
    maxTexDim = Math.min(8192, gl.getParameter(gl.MAX_TEXTURE_SIZE) || 4096);

    sdfProg  = link(sdfVs, sdfFs);
    vecProg  = link(vecVs, vecFs);
    blurProg = link(blVs, blFs);

    emptyVao = gl.createVertexArray();
    vecVao   = gl.createVertexArray();
    vecVbo   = gl.createBuffer();
    vecIbo   = gl.createBuffer();
    gl.bindVertexArray(vecVao);
    gl.bindBuffer(gl.ARRAY_BUFFER, vecVbo);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 24, 0);
    gl.enableVertexAttribArray(1);
    gl.vertexAttribPointer(1, 4, gl.FLOAT, false, 24, 8);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, vecIbo);
    gl.bindVertexArray(null);

    quadTex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, quadTex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, 1024, 256, 0, gl.RGBA, gl.FLOAT, quadTexData);

    atlasTex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, atlasTex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, ATLAS_W, ATLAS_H, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(ATLAS_W * ATLAS_H * 4));

    whiteTex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, whiteTex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([255, 255, 255, 255]));
    glImages.clear();

    allocW = 0; allocH = 0;
    sceneRT = null; halfRT = null; quarterRT = null; drsRT = null;
    sceneMsaaFbo = null; sceneMsaaRb = null;
    msaaProbed = false;
    msaaSamples = 0;
    if (gpuTier >= 2) {
      try {
        const rtFmt = linearRt ? gl.RGBA16F : gl.RGBA8;
        const supported = gl.getInternalformatParameter(gl.RENDERBUFFER, rtFmt, gl.SAMPLES);
        if (supported && supported.length > 0) {
          for (let i = 0; i < supported.length; i++) {
            if (supported[i] === 4) { msaaSamples = 4; break; }
          }
        }
      } catch {
        msaaSamples = 0;
      }
    }

    uSdfVp = gl.getUniformLocation(sdfProg, "u_viewport");
    uSdfBm = gl.getUniformLocation(sdfProg, "u_blur_uv_max");
    uSdfBq = gl.getUniformLocation(sdfProg, "u_base_quad");
    uSdfQt = gl.getUniformLocation(sdfProg, "u_quad_tex");
    uSdfAt = gl.getUniformLocation(sdfProg, "u_atlas");
    uSdfBl = gl.getUniformLocation(sdfProg, "u_blur");
    uSdfIm = gl.getUniformLocation(sdfProg, "u_image");
    uSdfLn = gl.getUniformLocation(sdfProg, "u_linear_rt");

    uVecVp = gl.getUniformLocation(vecProg, "u_vp_scale_op");
    uVecXm = gl.getUniformLocation(vecProg, "u_xform_mat");
    uVecXt = gl.getUniformLocation(vecProg, "u_xform_t");
    uVecCl = gl.getUniformLocation(vecProg, "u_clip_rect");
    uVecLn = gl.getUniformLocation(vecProg, "u_linear_rt");

    uBlSrc = gl.getUniformLocation(blurProg, "u_src");
    uBlTs  = gl.getUniformLocation(blurProg, "u_texel_size");
    uBlUm  = gl.getUniformLocation(blurProg, "u_uv_max");
    uBlOff = gl.getUniformLocation(blurProg, "u_offset");
    uBlMod = gl.getUniformLocation(blurProg, "u_mode");
    uBlLn  = gl.getUniformLocation(blurProg, "u_linear_rt");

    glShaderProgs.clear();
    resourcesReady = true;
    return true;
  }

  canvas.addEventListener("webglcontextlost", (ev) => {
    ev.preventDefault();
    resourcesReady = false;
  });
  canvas.addEventListener("webglcontextrestored", () => {
    try {
      if (initGlResources() && onRestored) onRestored();
    } catch (err) {
      console.error("WebGL2 context restore failed:", err);
    }
  });

  if (!gl.isContextLost()) {
    initGlResources();
  }

  function makeRT(w, h) {
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    if (linearRt) {
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, w, h, 0, gl.RGBA, gl.HALF_FLOAT, null);
    } else {
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    }
    const fbo = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);
    gl.disable(gl.SCISSOR_TEST);
    gl.colorMask(true, true, true, true);
    gl.clearColor(0, 0, 0, 0);
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    return { tex, fbo, w, h };
  }

  function ensureRTs(w, h, allowShrink) {
    const cw = Math.max(1, Math.min(maxTexDim, w));
    const ch = Math.max(1, Math.min(maxTexDim, h));
    const needW = Math.min(maxTexDim, Math.max(RT_QUANT, Math.ceil(cw / RT_QUANT) * RT_QUANT));
    const needH = Math.min(maxTexDim, Math.max(RT_QUANT, Math.ceil(ch / RT_QUANT) * RT_QUANT));
    const mustGrow = !sceneRT || cw > allocW || ch > allocH;
    const canShrink = allowShrink && sceneRT && (allocW > needW + RT_QUANT || allocH > needH + RT_QUANT);
    if (!mustGrow && !canShrink) return;

    for (const r of [sceneRT, halfRT, quarterRT, drsRT]) {
      if (r) { gl.deleteFramebuffer(r.fbo); gl.deleteTexture(r.tex); }
    }
    if (sceneMsaaFbo) { gl.deleteFramebuffer(sceneMsaaFbo); sceneMsaaFbo = null; }
    if (sceneMsaaRb)  { gl.deleteRenderbuffer(sceneMsaaRb); sceneMsaaRb = null; }

    allocW = needW; allocH = needH;
    const ahw = Math.max(1, Math.floor(allocW / 2)), ahh = Math.max(1, Math.floor(allocH / 2));
    const aqw = Math.max(1, Math.floor(ahw / 2)),    aqh = Math.max(1, Math.floor(ahh / 2));
    sceneRT   = makeRT(allocW, allocH);
    halfRT    = makeRT(ahw, ahh);
    quarterRT = makeRT(aqw, aqh);
    drsRT     = makeRT(allocW, allocH);

    if (msaaSamples >= 4) {
      const rb = gl.createRenderbuffer();
      gl.bindRenderbuffer(gl.RENDERBUFFER, rb);
      gl.renderbufferStorageMultisample(gl.RENDERBUFFER, msaaSamples, linearRt ? gl.RGBA16F : gl.RGBA8, allocW, allocH);
      const mfbo = gl.createFramebuffer();
      gl.bindFramebuffer(gl.FRAMEBUFFER, mfbo);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, rb);
      if (!msaaProbed) {
        msaaProbed = true;
        if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) {
          msaaSamples = 0;
        }
      }
      if (msaaSamples >= 4) {
        gl.disable(gl.SCISSOR_TEST);
        gl.colorMask(true, true, true, true);
        gl.clearColor(0, 0, 0, 0);
        gl.clear(gl.COLOR_BUFFER_BIT);
        sceneMsaaFbo = mfbo;
        sceneMsaaRb  = rb;
      } else {
        gl.deleteFramebuffer(mfbo);
        gl.deleteRenderbuffer(rb);
      }
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    }
  }

  function resolveMsaa(w, h) {
    if (!sceneMsaaFbo) return;
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, sceneMsaaFbo);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, sceneRT.fbo);
    gl.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl.COLOR_BUFFER_BIT, gl.NEAREST);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  }

  const GLSL_SHADER_VS = `#version 300 es
precision highp float;
uniform vec4 u_ubo[32];
uniform vec4 u_vp_extra;
uniform vec4 u_xform_mat;
uniform vec4 u_xform_t;
out vec2 v_uv;
out vec2 v_local_px;
out vec2 v_screen_px;
void main() {
  const vec2 corners[6] = vec2[6](
    vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
    vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(1.0, 1.0)
  );
  vec2 c = corners[gl_VertexID];
  vec2 local_px = c * u_ubo[0].zw;
  vec2 world_px = u_ubo[0].xy + local_px;
  vec2 screen_px = vec2(
    u_xform_mat.x * world_px.x + u_xform_mat.y * world_px.y + u_xform_t.x,
    u_xform_mat.z * world_px.x + u_xform_mat.w * world_px.y + u_xform_t.y
  );
  vec2 vp = max(u_vp_extra.xy, vec2(1.0));
  vec2 ndc = vec2((screen_px.x / vp.x) * 2.0 - 1.0, 1.0 - (screen_px.y / vp.y) * 2.0);
  gl_Position = vec4(ndc, 0.0, 1.0);
  v_uv = c;
  v_local_px = local_px;
  v_screen_px = (u_xform_t.w > 0.5) ? world_px : screen_px;
}
`;
  function getGlShaderProg(shaderId, shaderCtx) {
    if (!shaderCtx || !shaderId) return null;
    const ver = shaderCtx.getVer(shaderId);
    if (!ver) return null;
    const cached = glShaderProgs.get(shaderId);
    if (cached && cached.ver === ver) return cached.prog ? cached : null;
    if (glShaderProgs.size >= 64) {
      for (const [k, v] of glShaderProgs) {
        if (shaderCtx.getVer(k) === 0) {
          if (v && v.prog) gl.deleteProgram(v.prog);
          glShaderProgs.delete(k);
        }
      }
      if (glShaderProgs.size >= 64) {
        const oldest = glShaderProgs.keys().next().value;
        if (oldest !== undefined) {
          const ov = glShaderProgs.get(oldest);
          if (ov && ov.prog) gl.deleteProgram(ov.prog);
          glShaderProgs.delete(oldest);
        }
      }
    }
    const fsSrc = shaderCtx.getGlsl(shaderId);
    if (!fsSrc) return null;
    if (cached && cached.prog) gl.deleteProgram(cached.prog);
    try {
      const prog = link(GLSL_SHADER_VS, fsSrc);
      const entry = {
        ver,
        prog,
        uUbo: gl.getUniformLocation(prog, "u_ubo"),
        uVp:  gl.getUniformLocation(prog, "u_vp_extra"),
        uXm:  gl.getUniformLocation(prog, "u_xform_mat"),
        uXt:  gl.getUniformLocation(prog, "u_xform_t"),
        uLn:  gl.getUniformLocation(prog, "u_linear_rt"),
        uImg: gl.getUniformLocation(prog, "u_image"),
      };
      glShaderProgs.set(shaderId, entry);
      return entry;
    } catch (err) {
      console.error("WebGL2 custom shader error:", err);
      glShaderProgs.set(shaderId, { ver, prog: null });
      return null;
    }
  }

  function scaleBlurScissor(bx0, by0, bx1, by1, drawW, drawH, dstW, dstH) {
    if (!(bx1 > bx0 && by1 > by0)) return null;
    const sx = dstW / drawW, sy = dstH / drawH;
    const x0 = Math.max(0, Math.min(dstW - 1, Math.floor(bx0 * sx)));
    const y0 = Math.max(0, Math.min(dstH - 1, Math.floor(by0 * sy)));
    const x1 = Math.max(x0 + 1, Math.min(dstW, Math.ceil(bx1 * sx)));
    const y1 = Math.max(y0 + 1, Math.min(dstH, Math.ceil(by1 * sy)));
    return [x0, y0, x1 - x0, y1 - y0];
  }

  function runBlur(dstFbo, dstW, dstH, srcTex, srcAllocW, srcAllocH, uvMaxX, uvMaxY, offset, mode, scissor = null) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, dstFbo);
    gl.viewport(0, 0, dstW, dstH);
    if (scissor) {
      gl.enable(gl.SCISSOR_TEST);
      // WebGL2 Y=0 is at the bottom; scissor is top-down [x0, y0, w, h]
      gl.scissor(scissor[0], dstH - (scissor[1] + scissor[3]), scissor[2], scissor[3]);
    } else {
      gl.disable(gl.SCISSOR_TEST);
    }
    gl.disable(gl.BLEND);
    gl.useProgram(blurProg);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, srcTex);
    gl.uniform1i(uBlSrc, 0);
    gl.uniform2f(uBlTs, 1 / srcAllocW, 1 / srcAllocH);
    gl.uniform2f(uBlUm, uvMaxX, uvMaxY);
    gl.uniform1f(uBlOff, offset);
    gl.uniform1i(uBlMod, mode);
    gl.uniform1i(uBlLn, linearRt);
    gl.bindVertexArray(emptyVao);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    if (scissor) {
      gl.disable(gl.SCISSOR_TEST);
    }
  }

  return {
    name: "WebGL2",
    get maxTexDim() { return maxTexDim; },
    detectedGpuTier,
    get gpuTier() { return gpuTier; },
    setGpuTier(t) {
      gpuTier = t;
      if (gpuTier < 2) {
        msaaSamples = 0;
        if (sceneMsaaFbo) { gl.deleteFramebuffer(sceneMsaaFbo); sceneMsaaFbo = null; }
        if (sceneMsaaRb)  { gl.deleteRenderbuffer(sceneMsaaRb); sceneMsaaRb = null; }
      }
    },
    // WebGL2 is naturally backpressured by requestAnimationFrame + browser compositor swapchain;
    // manual gl.fenceSync / getSyncParameter polling triggers 50-90ms cross-process IPC stalls on
    // Chromium and freezes high-refresh (120-360 Hz) displays.
    createImageRgba8(id, pixels, w, h, flags) {
      if (gl.isContextLost() || !resourcesReady) return;
      const prev = glImages.get(id);
      if (prev) { gl.deleteTexture(prev.tex); glImages.delete(id); }
      const tex = gl.createTexture();
      const wantMip = (flags & 1) !== 0 && (w > 1 || h > 1);
      const isNear  = (flags & 4) !== 0;
      const isRep   = (flags & 16) !== 0;
      const wrap    = isRep ? gl.REPEAT : gl.CLAMP_TO_EDGE;
      gl.bindTexture(gl.TEXTURE_2D, tex);
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, wrap);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, wrap);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, isNear ? gl.NEAREST : gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, wantMip
        ? (isNear ? gl.NEAREST_MIPMAP_NEAREST : gl.LINEAR_MIPMAP_LINEAR)
        : (isNear ? gl.NEAREST : gl.LINEAR));
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(pixels));
      if (wantMip) gl.generateMipmap(gl.TEXTURE_2D);
      glImages.set(id, { tex, w, h, flags, wantMip });
    },
    updateImageRgba8(id, pixels, w, h) {
      if (gl.isContextLost() || !resourcesReady) return;
      const cur = glImages.get(id);
      if (cur && cur.w === w && cur.h === h) {
        gl.bindTexture(gl.TEXTURE_2D, cur.tex);
        gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(pixels));
        if (cur.wantMip) gl.generateMipmap(gl.TEXTURE_2D);
      } else {
        this.createImageRgba8(id, pixels, w, h, cur ? cur.flags : 0);
      }
    },
    createImageExternal(id, source, w, h, flags) {
      if (gl.isContextLost() || !resourcesReady || !source) return;
      const prev = glImages.get(id);
      if (prev) { gl.deleteTexture(prev.tex); glImages.delete(id); }
      const tex = gl.createTexture();
      const wantMip = (flags & 1) !== 0 && (w > 1 || h > 1);
      const isNear  = (flags & 4) !== 0;
      const isRep   = (flags & 16) !== 0;
      const wrap    = isRep ? gl.REPEAT : gl.CLAMP_TO_EDGE;
      gl.bindTexture(gl.TEXTURE_2D, tex);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, wrap);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, wrap);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, isNear ? gl.NEAREST : gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, wantMip
        ? (isNear ? gl.NEAREST_MIPMAP_NEAREST : gl.LINEAR_MIPMAP_LINEAR)
        : (isNear ? gl.NEAREST : gl.LINEAR));
      try {
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, source);
        if (wantMip) gl.generateMipmap(gl.TEXTURE_2D);
      } catch (err) {
        console.error("WebGL2 external image upload failed:", err);
      }
      glImages.set(id, { tex, w, h, flags, wantMip });
    },
    destroyImage(id) {
      const cur = glImages.get(id);
      if (cur) {
        if (!gl.isContextLost()) gl.deleteTexture(cur.tex);
        glImages.delete(id);
      }
    },
    render(atlas, w, h, scale, timeSec, clearRgba, mem, quadPtr, quadCount, vtxPtr, vtxCount, idxPtr, idxCount, opsPtr, opsCount, shaderCtx, allowShrink = false) {
      if (gl.isContextLost() || !resourcesReady || w < 1 || h < 1) return;
      const drawW = Math.max(1, Math.min(maxTexDim, w));
      const drawH = Math.max(1, Math.min(maxTexDim, h));
      ensureRTs(drawW, drawH, allowShrink);

      if (atlas && atlas.dirty) {
        const { y0, h: dh, pixels } = atlas.getDirtySlice();
        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_2D, atlasTex);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, y0, ATLAS_W, dh, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
      }
      const safeQuads = Math.min(16384, quadCount);
      if (safeQuads > 0) {
        const src = new Float32Array(mem.buffer, quadPtr, safeQuads * 64);
        const rows = Math.ceil(safeQuads / 64);
        quadTexData.set(src, 0);
        gl.activeTexture(gl.TEXTURE0);
        gl.bindTexture(gl.TEXTURE_2D, quadTex);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 1024, rows, gl.RGBA, gl.FLOAT, quadTexData.subarray(0, rows * 1024 * 4));
      }
      if (vtxCount > 0 && idxCount > 0) {
        gl.bindBuffer(gl.ARRAY_BUFFER, vecVbo);
        gl.bufferData(gl.ARRAY_BUFFER, new Uint8Array(mem.buffer, vtxPtr, vtxCount * 24), gl.STREAM_DRAW);
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, vecIbo);
        gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint8Array(mem.buffer, idxPtr, idxCount * 4), gl.STREAM_DRAW);
      }

      const hw = Math.max(1, Math.floor(drawW / 2)), hh = Math.max(1, Math.floor(drawH / 2));
      const qw = Math.max(1, Math.floor(hw / 2)),    qh = Math.max(1, Math.floor(hh / 2));
      const sceneUvX = drawW / sceneRT.w, sceneUvY = drawH / sceneRT.h;
      const halfUvX  = hw / halfRT.w,     halfUvY  = hh / halfRT.h;
      const qtrUvX   = qw / quarterRT.w,  qtrUvY   = qh / quarterRT.h;

      gl.bindFramebuffer(gl.FRAMEBUFFER, sceneMsaaFbo || sceneRT.fbo);
      gl.viewport(0, 0, drawW, drawH);
      gl.enable(gl.SCISSOR_TEST);
      gl.scissor(0, 0, drawW, drawH);
      gl.clearColor(
        linearRt ? srgbToLin(clearRgba[0]) : clearRgba[0],
        linearRt ? srgbToLin(clearRgba[1]) : clearRgba[1],
        linearRt ? srgbToLin(clearRgba[2]) : clearRgba[2],
        1.0
      );
      gl.clear(gl.COLOR_BUFFER_BIT);
      gl.disable(gl.SCISSOR_TEST);
      gl.enable(gl.BLEND);
      gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);

      const opView = new DataView(mem.buffer, opsPtr, opsCount * OP_BYTES);
      let glDrewSinceBlur = true;
      for (let i = 0; i < opsCount; i++) {
        const base = i * OP_BYTES;
        const kind   = opView.getUint32(base + 0, true);
        const first  = opView.getUint32(base + 4, true);
        const count  = opView.getUint32(base + 8, true);
        const blurPx = opView.getFloat32(base + 12, true);

        if (kind === 0 && count > 0 && first + count <= safeQuads) {
          gl.useProgram(sdfProg);
          gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, quadTex);
          gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, atlasTex);
          gl.activeTexture(gl.TEXTURE2); gl.bindTexture(gl.TEXTURE_2D, halfRT.tex);
          gl.activeTexture(gl.TEXTURE3); gl.bindTexture(gl.TEXTURE_2D, whiteTex);
          gl.uniform2f(uSdfVp, drawW, drawH);
          gl.uniform2f(uSdfBm, halfUvX, halfUvY);
          gl.uniform1i(uSdfBq, first);
          gl.uniform1i(uSdfQt, 0);
          gl.uniform1i(uSdfAt, 1);
          gl.uniform1i(uSdfBl, 2);
          gl.uniform1i(uSdfIm, 3);
          gl.uniform1i(uSdfLn, linearRt);
          gl.bindVertexArray(emptyVao);
          gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, count);
          glDrewSinceBlur = true;
        } else if (kind === 4 && first < safeQuads) {
          const imgEnt = glImages.get(count);
          gl.useProgram(sdfProg);
          gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, quadTex);
          gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, atlasTex);
          gl.activeTexture(gl.TEXTURE2); gl.bindTexture(gl.TEXTURE_2D, halfRT.tex);
          gl.activeTexture(gl.TEXTURE3); gl.bindTexture(gl.TEXTURE_2D, imgEnt ? imgEnt.tex : whiteTex);
          gl.uniform2f(uSdfVp, drawW, drawH);
          gl.uniform2f(uSdfBm, halfUvX, halfUvY);
          gl.uniform1i(uSdfBq, first);
          gl.uniform1i(uSdfQt, 0);
          gl.uniform1i(uSdfAt, 1);
          gl.uniform1i(uSdfBl, 2);
          gl.uniform1i(uSdfIm, 3);
          gl.uniform1i(uSdfLn, linearRt);
          gl.bindVertexArray(emptyVao);
          gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, 1);
          glDrewSinceBlur = true;
        } else if (kind === 1 && count > 0) {
          const pc = new Float32Array(mem.buffer, opsPtr + base + 16, 16);
          gl.useProgram(vecProg);
          gl.uniform4f(uVecVp, pc[0], pc[1], pc[2], pc[3]);
          gl.uniform4f(uVecCl, pc[4], pc[5], pc[6], pc[7]);
          gl.uniform4f(uVecXm, pc[8], pc[9], pc[10], pc[11]);
          gl.uniform4f(uVecXt, pc[12], pc[13], pc[14], pc[15]);
          gl.uniform1i(uVecLn, linearRt);
          gl.bindVertexArray(vecVao);
          gl.drawElements(gl.TRIANGLES, count, gl.UNSIGNED_INT, first * 4);
          glDrewSinceBlur = true;
        } else if (kind === 2 && gpuTier >= 2) {
          if (!glDrewSinceBlur) continue;
          resolveMsaa(drawW, drawH);
          const bx0 = opView.getFloat32(base + 32, true);
          const by0 = opView.getFloat32(base + 36, true);
          const bx1 = opView.getFloat32(base + 40, true);
          const by1 = opView.getFloat32(base + 44, true);
          const scH = scaleBlurScissor(bx0, by0, bx1, by1, drawW, drawH, hw, hh);
          const scQ = scaleBlurScissor(bx0, by0, bx1, by1, drawW, drawH, qw, qh);
          const rad = Math.min(3.0, Math.max(0.75, blurPx / 10.0));
          runBlur(halfRT.fbo,    hw, hh, sceneRT.tex,   sceneRT.w,   sceneRT.h,   sceneUvX, sceneUvY, rad,        0, scH);
          runBlur(quarterRT.fbo, qw, qh, halfRT.tex,    halfRT.w,    halfRT.h,    halfUvX,  halfUvY,  rad * 1.15, 0, scQ);
          runBlur(halfRT.fbo,    hw, hh, quarterRT.tex, quarterRT.w, quarterRT.h, qtrUvX,   qtrUvY,   rad * 1.25, 1, scH);
          gl.bindFramebuffer(gl.FRAMEBUFFER, sceneMsaaFbo || sceneRT.fbo);
          gl.viewport(0, 0, drawW, drawH);
          gl.enable(gl.BLEND);
          gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
          glDrewSinceBlur = false;
        } else if (kind === 3 && count > 0 && shaderCtx && shaderCtx.uboPtr && first < shaderCtx.uboCount) {
          const sp = getGlShaderProg(count, shaderCtx);
          if (sp) {
            const pc = new Float32Array(mem.buffer, opsPtr + base + 16, 16);
            const shImgId = opView.getUint32(base + 32, true);
            const shImgEnt = shImgId ? glImages.get(shImgId) : null;
            const ubo = new Float32Array(mem.buffer, shaderCtx.uboPtr + first * 512, 128);
            const isDrs = blurPx > 0.5 && drsRT;
            if (isDrs) {
              const drsW = Math.max(1, Math.min(drawW, Math.round(pc[0])));
              const drsH = Math.max(1, Math.min(drawH, Math.round(pc[1])));
              gl.bindFramebuffer(gl.FRAMEBUFFER, drsRT.fbo);
              gl.viewport(0, 0, drsW, drsH);
              gl.enable(gl.SCISSOR_TEST);
              gl.scissor(0, 0, drsW, drsH);
              gl.clearColor(0.0, 0.0, 0.0, 0.0);
              gl.clear(gl.COLOR_BUFFER_BIT);
              gl.disable(gl.SCISSOR_TEST);
              gl.enable(gl.BLEND);
              gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
              gl.useProgram(sp.prog);
              if (sp.uUbo !== null) gl.uniform4fv(sp.uUbo, ubo);
              if (sp.uVp  !== null) gl.uniform4f(sp.uVp, pc[0], pc[1], pc[2], pc[3]);
              if (sp.uXm  !== null) gl.uniform4f(sp.uXm, pc[8], pc[9], pc[10], pc[11]);
              if (sp.uXt  !== null) gl.uniform4f(sp.uXt, pc[12], pc[13], pc[14], pc[15]);
              if (sp.uLn  !== null) gl.uniform1i(sp.uLn, linearRt);
              if (sp.uImg !== null) {
                gl.activeTexture(gl.TEXTURE0);
                gl.bindTexture(gl.TEXTURE_2D, shImgEnt ? shImgEnt.tex : whiteTex);
                gl.uniform1i(sp.uImg, 0);
              }
              gl.bindVertexArray(emptyVao);
              gl.drawArrays(gl.TRIANGLES, 0, 6);

              gl.bindFramebuffer(gl.FRAMEBUFFER, sceneMsaaFbo || sceneRT.fbo);
              gl.viewport(0, 0, drawW, drawH);
              gl.enable(gl.BLEND);
              gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
              gl.useProgram(blurProg);
              gl.activeTexture(gl.TEXTURE0);
              gl.bindTexture(gl.TEXTURE_2D, drsRT.tex);
              gl.uniform1i(uBlSrc, 0);
              gl.uniform2f(uBlTs, 1 / drsRT.w, 1 / drsRT.h);
              gl.uniform2f(uBlUm, drsW / drsRT.w, drsH / drsRT.h);
              gl.uniform1f(uBlOff, 0.0);
              gl.uniform1i(uBlMod, 3);
              gl.uniform1i(uBlLn, linearRt);
              gl.bindVertexArray(emptyVao);
              gl.drawArrays(gl.TRIANGLES, 0, 3);
            } else {
              gl.useProgram(sp.prog);
              if (sp.uUbo !== null) gl.uniform4fv(sp.uUbo, ubo);
              if (sp.uVp  !== null) gl.uniform4f(sp.uVp, pc[0], pc[1], pc[2], pc[3]);
              if (sp.uXm  !== null) gl.uniform4f(sp.uXm, pc[8], pc[9], pc[10], pc[11]);
              if (sp.uXt  !== null) gl.uniform4f(sp.uXt, pc[12], pc[13], pc[14], pc[15]);
              if (sp.uLn  !== null) gl.uniform1i(sp.uLn, linearRt);
              if (sp.uImg !== null) {
                gl.activeTexture(gl.TEXTURE0);
                gl.bindTexture(gl.TEXTURE_2D, shImgEnt ? shImgEnt.tex : whiteTex);
                gl.uniform1i(sp.uImg, 0);
              }
              gl.bindVertexArray(emptyVao);
              gl.drawArrays(gl.TRIANGLES, 0, 6);
            }
            glDrewSinceBlur = true;
          }
        }
      }

      // Final Present pass -> canvas backbuffer
      resolveMsaa(drawW, drawH);
      runBlur(null, drawW, drawH, sceneRT.tex, sceneRT.w, sceneRT.h, sceneUvX, sceneUvY, 1.0, 2);
    },
  };
}

// ==================== Main Igni WASM Bootloader ====================

export async function mountIgni(canvas, opts = {}) {
  const wasmUrl       = opts.wasmUrl    || "./igni_site.wasm";
  const shadersUrl    = opts.shadersUrl || "./shaders";
  // Start WASM fetch + streaming compilation immediately in parallel with GPU adapter/shader init
  const wasmModulePromise = loadWasmModule(wasmUrl);
  wasmModulePromise.catch(() => {});
  const rendererParam = new URLSearchParams(location.search).get("renderer");
  const forceGl2      = rendererParam === "webgl2";
  const forceWebGpu   = rendererParam === "webgpu";
  const gpuTierOverride = parseGpuTierParam();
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
  let scheduleFn = () => {};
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
  if (!forceGl2) {
    try {
      renderer = await createWebGPURenderer(canvas, shadersUrl, forceWebGpu, gpuTierOverride);
    } catch (err) {
      if (forceWebGpu) {
        console.error("WebGPU init failed:", err && err.message ? err.message : String(err));
      }
      renderer = null;
    }
  }
  if (!renderer) {
    renderer = await createWebGL2Renderer(canvas, shadersUrl, () => {
      if (atlas) atlas.markFullDirty();
      forcePresent = true;
      scheduleFn();
    }, gpuTierOverride);
  }
  let currentGpuTier = (gpuTierOverride !== null)
    ? gpuTierOverride
    : (renderer.detectedGpuTier !== undefined ? renderer.detectedGpuTier : 2);

  // Construct software-backed GlyphAtlas strictly AFTER GPU renderer selection
  // so no probe or fallback can poison Canvas2D SharedImage state.
  atlas = new GlyphAtlas();

  let mem  = null;
  let studioTableBase = 0;
  const studioTableReserve = 512;
  let studioWorker = null;
  let studioSeq = 0;
  let studioBusy = false;
  let pendingStudioJob = null;
  let routerMode = (opts.routeMode === "history") ? 1 : 0;
  const resolvedWasmUrl = new URL(wasmUrl, window.location.href);
  const wasmFileName = resolvedWasmUrl.pathname.split("/").pop() || "app.wasm";
  const chunkFilePrefix = wasmFileName.replace(/\.wasm$/i, "");
  const chunksBaseUrl = opts.chunksUrl || new URL("./chunks", resolvedWasmUrl).href.replace(/\/$/, "");
  const studioBaseUrl = opts.studioUrl || new URL("./studio", resolvedWasmUrl).href.replace(/\/$/, "");

  const chunkCompiled = new Map();      // chunkName -> Promise<WebAssembly.Module>
  const chunkInstantiated = new Map();  // chunkName -> { instance, entryIdxMap: Map<string, number> }
  const chunkPendingLoad = new Map();   // chunkName -> Promise<{ instance, entryIdxMap }>
  const chunkTimings = {};              // chunkName -> { fetchMs, instMs, bytes }
  const hostGotFuncIdx = new Map();     // fnName -> tableIdx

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
      return mod;
    })().catch((err) => {
      chunkCompiled.delete(chunkName);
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
      const mod = await prefetchRouteChunk(chunkName);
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

        const env = buildGuestEnv();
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
              gotMem[imp.name] = g;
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
    })().finally(() => {
      chunkPendingLoad.delete(chunkName);
    });
    chunkPendingLoad.set(chunkName, p);
    return p;
  }

  function flushNextStudioCompile() {
    if (studioBusy || !pendingStudioJob) return;
    const job = pendingStudioJob;
    pendingStudioJob = null;
    studioBusy = true;
    const w = ensureStudioWorker();
    w.postMessage(job);
  }

  function sendStudioFinish(ok, compileMs, wasmBytesLen, diagStr) {
    if (!wasm || !wasm.ig_wasm_studio_finish_remount) return;
    const sp = wasm.ig_wasm_scratch_ptr();
    const db = enc.encode((diagStr || "").slice(0, 3800));
    const n = Math.min(db.length, 3900);
    if (n > 0) new Uint8Array(mem.buffer, sp, n).set(db.subarray(0, n));
    wasm.ig_wasm_studio_finish_remount(ok ? 1 : 0, compileMs || 0, wasmBytesLen || 0, sp, n);
    if (window.__igni) {
      window.__igni.studioLastResult = { ok: !!ok, compileMs: compileMs || 0, wasmBytes: wasmBytesLen || 0, diagnostics: diagStr || "" };
    }
    scheduleFn();
  }

  function buildGuestEnv() {
    const ge = {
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
    for (const [k, v] of Object.entries(wasm)) {
      if (typeof v === "function") ge[k] = v;
    }
    return ge;
  }

  function ensureStudioWorker() {
    if (studioWorker) return studioWorker;
    studioWorker = new Worker(`${studioBaseUrl}/studio_worker.js`);
    studioWorker.onmessage = async (ev) => {
      const msg = ev.data || {};
      if (msg.type !== "compiled") return;
      studioBusy = false;
      if (pendingStudioJob) {
        flushNextStudioCompile();
        return;
      }
      if (msg.id !== studioSeq) return;
      if (!msg.ok) {
        sendStudioFinish(false, msg.compileMs, 0, msg.diagnostics || "Compilation failed");
        return;
      }
      try {
        const guestBytes = msg.wasmBytes instanceof Uint8Array ? msg.wasmBytes : new Uint8Array(msg.wasmBytes);
        const mod = await WebAssembly.compile(guestBytes);
        /* Re-verify sequence AFTER async compile so superseded compiles never touch live guest scope */
        if (msg.id !== studioSeq) return;

        const infoPtr = wasm.ig_wasm_studio_sandbox_info();
        const infoView = new Uint32Array(mem.buffer, infoPtr, 5);
        const ctxPtr = infoView[2];
        const winRaw = infoView[4];

        const guestEnv = buildGuestEnv();
        const missing = [];
        for (const imp of WebAssembly.Module.imports(mod)) {
          if (imp.module !== "env" || guestEnv[imp.name] === undefined) {
            missing.push(`${imp.module}.${imp.name}`);
          }
        }
        if (missing.length > 0) {
          sendStudioFinish(false, msg.compileMs, 0, `Undefined symbol(s): ${missing.join(", ")}`);
          return;
        }

        const tbl = wasm.__indirect_function_table;
        if (tbl && msg.maxTableEnd > studioTableBase + studioTableReserve) {
          sendStudioFinish(
            false,
            msg.compileMs,
            0,
            `Studio module requires ${msg.maxTableEnd - studioTableBase} function-table slots (max reserved: ${studioTableReserve})`
          );
          return;
        }
        if (tbl && msg.maxTableEnd > tbl.length) {
          tbl.grow(msg.maxTableEnd - tbl.length);
        }

        /* Synchronous remount with ZERO await while studio_guest_scope is pushed on g_ctx */
        const rootRaw = wasm.ig_wasm_studio_prepare_remount();
        if (!rootRaw) return; // user navigated away from #/studio mid-compile

        const inst = new WebAssembly.Instance(mod, { env: guestEnv });
        if (typeof inst.exports.on_mount !== "function") {
          sendStudioFinish(false, msg.compileMs, 0, "Missing entry point: void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)");
          return;
        }
        inst.exports.on_mount(ctxPtr, winRaw, rootRaw, 0);
        sendStudioFinish(true, msg.compileMs, guestBytes.length, msg.diagnostics || "");
      } catch (err) {
        sendStudioFinish(false, msg.compileMs, 0, `Runtime error in on_mount: ${err && err.message ? err.message : String(err)}`);
      }
    };
    studioWorker.onerror = (err) => {
      studioBusy = false;
      pendingStudioJob = null;
      sendStudioFinish(false, 0, 0, `Studio worker error: ${err && err.message ? err.message : "unknown"}`);
    };
    return studioWorker;
  }

  /* ==================== Isolated On-Demand Studio Local Server AI Bridge ====================
   * ZERO network fetches on initial page load.
   * Activated ONLY when the user explicitly clicks Send to their local OpenAI-compatible server
   * (Ollama, llama.cpp, or LM Studio).
   */
  const STUDIO_AI_SHORT_CHEATSHEET = [
    "Igni Pure ISO C11 (<igni/short.h>) Exact API Cheat Sheet:",
    "- Required header: `#include <igni/short.h>` (ZERO OS/POSIX/stdio/stdlib headers!).",
    "- Required entry point: `void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)`.",
    "- State allocation: `my_t *s = STATE(ctx, my_t);` (never mutable static UI globals).",
    "- Typed signals: `ig_sig_f32_t temp = ig_tsig_f32(ctx, 75.0f);`, `ig_sig_bool_t on = ig_tsig_bool(ctx, true);`, `ig_sig_i32_t n = ig_tsig_i32(ctx, 0);`.",
    "- Read/write typed signals: `ig_get(ctx, s->temp)` and `ig_set(ctx, s->temp, v)`. Pass `.sig` to widget fields (e.g. `.value = s->temp.sig`, `.checked = s->on.sig`).",
    "- Computed reactive strings/values: `ig_sig_t lbl = ig_memo_str(ctx, fmt_fn, s);` (`static void fmt_fn(ig_ctx_t *c, ig_str_buf_t *b, void *u) { ig_str_fmt(b, \"...\"); }`), `ig_sig_t frac = ig_memo_f32(ctx, frac_fn, s);`, `ig_sig_t tone = ig_memo_i32(ctx, tone_fn, s);`. Memos are ALREADY `ig_sig_t` (pass `s->lbl`, NOT `s->lbl.sig`!).",
    "- CRITICAL: Every widget macro takes NAMED C11 designated initializers (`.field = val`), NEVER positional args (except `TEXT(\"literal\", ...)` and `TEXT_BIND(sig, ...)` where arg 1 is the string/signal):",
    "  * `MOUNT(ctx, root) { ... }`",
    "  * `CARD(.title = \"...\", .elev = IG_ELEV_1, .gap = rem(0.6f)) { ... }`",
    "  * `BOX(.layout = { .dir = IG_DIR_COL, .gap = rem(0.5f), .pad = pad_rem(0.75f), .w = pct(100.0f) }, .style = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.5f }) { ... }`",
    "  * `ROW(.gap = rem(0.5f), .wrap = true, .align_y = IG_CENTER) { ... }`",
    "  * `COL(.gap = rem(0.5f)) { ... }`",
    "  * `TEXT(\"Static text\", .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true)`",
    "  * `TEXT_BIND(s->lbl, .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS)` (or `.wrap = true`)",
    "  * `SLIDER(.label = \"CPU Temp\", .value = s->temp.sig, .min_val = 30.0f, .max_val = 100.0f, .step = 1.0f)` (fields are `.min_val`/`.max_val`, NOT `.min`/`.max`!)",
    "  * `TOGGLE(.label = \"Fan Boost\", .checked = s->on.sig)` / `CHECKBOX(.label = \"...\", .checked = s->ok.sig)`",
    "  * `BUTTON(.label = \"Reset\", .variant = IG_BTN_SOLID, .on_click = on_reset, .ud = s)` (variants: `IG_BTN_SOLID`, `IG_BTN_SURFACE`, `IG_BTN_GHOST`, `IG_BTN_DANGER`)",
    "  * `BADGE(.text = \"Nominal\", .tone = IG_TONE_SUCCESS)` or `BADGE(.label_sig = s->b_txt, .tone_sig = s->b_tone)` (static label field is `.text`! tones: `IG_TONE_DEFAULT`, `IG_TONE_ACCENT`, `IG_TONE_SUCCESS`, `IG_TONE_WARNING`, `IG_TONE_DANGER`)",
    "  * `PROGRESS_BAR(.label = \"Thermal Load\", .value = s->norm_sig, .tone = IG_TONE_ACCENT)` (`.value` MUST be normalized `[0.0f..1.0f]`; there is NO `.max` field!)",
    "- Use ONLY standard ASCII (`->`, NOT unicode arrows, NO degree symbol — write `C`), define all `static` callbacks/helpers BEFORE `on_mount`, and use semantic tokens (`IG_TOK_SURFACE_CARD`, `IG_TOK_SURFACE_ELEVATED`, `IG_TOK_SURFACE_TINTED`, `IG_TOK_FG_PRIMARY`, `IG_TOK_FG_SECONDARY`).",
    "- Minimal compiling example:",
    "```c",
    "#include <igni/short.h>",
    "typedef struct {",
    "    ig_sig_f32_t  temp;",
    "    ig_sig_bool_t boost;",
    "    ig_sig_t      readout;",
    "    ig_sig_t      norm;",
    "    ig_sig_t      b_txt;",
    "    ig_sig_t      b_tone;",
    "} cpu_card_t;",
    "static void on_reset(ig_ev_t *ev, void *ud) {",
    "    cpu_card_t *s = (cpu_card_t *)ud;",
    "    BATCH(ev->ctx) { ig_set(ev->ctx, s->temp, 55.0f); ig_set(ev->ctx, s->boost, false); }",
    "}",
    "static void fmt_ro(ig_ctx_t *c, ig_str_buf_t *b, void *u) {",
    "    cpu_card_t *s = (cpu_card_t *)u;",
    "    ig_str_fmt(b, \"CPU: %d C | Fan Boost: %s\", (int)(ig_get(c, s->temp) + 0.5f), ig_get(c, s->boost) ? \"On\" : \"Off\");",
    "}",
    "static float calc_norm(ig_ctx_t *c, void *u) {",
    "    float t = ig_get(c, ((cpu_card_t *)u)->temp);",
    "    float n = (t - 30.0f) / 70.0f;",
    "    return n < 0.0f ? 0.0f : (n > 1.0f ? 1.0f : n);",
    "}",
    "static void fmt_badge(ig_ctx_t *c, ig_str_buf_t *b, void *u) {",
    "    float t = ig_get(c, ((cpu_card_t *)u)->temp);",
    "    ig_str_fmt(b, t >= 80.0f ? \"Hot\" : \"Nominal\");",
    "}",
    "static int32_t calc_tone(ig_ctx_t *c, void *u) {",
    "    return ig_get(c, ((cpu_card_t *)u)->temp) >= 80.0f ? (int32_t)IG_TONE_WARNING : (int32_t)IG_TONE_SUCCESS;",
    "}",
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {",
    "    (void)win; (void)ud;",
    "    cpu_card_t *s = STATE(ctx, cpu_card_t);",
    "    s->temp    = ig_tsig_f32(ctx, 55.0f);",
    "    s->boost   = ig_tsig_bool(ctx, false);",
    "    s->readout = ig_memo_str(ctx, fmt_ro, s);",
    "    s->norm    = ig_memo_f32(ctx, calc_norm, s);",
    "    s->b_txt   = ig_memo_str(ctx, fmt_badge, s);",
    "    s->b_tone  = ig_memo_i32(ctx, calc_tone, s);",
    "    MOUNT(ctx, root) {",
    "        CARD(.title = \"CPU Thermal Monitor\", .elev = IG_ELEV_1, .gap = rem(0.6f)) {",
    "            ROW(.gap = rem(0.5f), .wrap = true, .align_y = IG_CENTER) {",
    "                TEXT_BIND(s->readout, .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);",
    "                BADGE(.label_sig = s->b_txt, .tone_sig = s->b_tone);",
    "            }",
    "            SLIDER(.label = \"Temperature (30-100 C)\", .value = s->temp.sig, .min_val = 30.0f, .max_val = 100.0f, .step = 1.0f);",
    "            PROGRESS_BAR(.label = \"Thermal Load\", .value = s->norm, .tone = IG_TONE_ACCENT);",
    "            ROW(.gap = rem(0.6f), .wrap = true, .align_y = IG_CENTER) {",
    "                TOGGLE(.label = \"Fan Boost\", .checked = s->boost.sig);",
    "                BUTTON(.label = \"Reset\", .variant = IG_BTN_SOLID, .on_click = on_reset, .ud = s);",
    "            }",
    "        }",
    "    }",
    "}",
    "```",
  ].join("\n");

  const STUDIO_AI_SYSTEM_PROMPT = [
    "You are an Igni pure-ISO-C11 UI coding agent paired with the live Igni Workbench.",
    "Write 1 concise sentence followed by a fenced ```c ... ``` block defining `void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud)`.",
    STUDIO_AI_SHORT_CHEATSHEET,
  ].join("\n");

  const STUDIO_AI_AGENT_SYSTEM_PROMPT = [
    "You are an Igni pure-ISO-C11 UI coding agent paired with the live Igni Workbench.",
    "You have real Workbench tools: read_studio_code, write_studio_code, patch_studio_code, workbench_set_breakpoint, workbench_get_pins, workbench_resolve_pin, and workbench_open_ab.",
    "Workflow (STRICT):",
    "- ALWAYS use the Workbench tools: call write_studio_code({ code }) for new cards/widgets, or read_studio_code() then patch_studio_code({ search, replace }) for targeted edits.",
    "- NEVER paste raw ```c code blocks or raw JSON in chat replies; always use the Workbench tools and keep chat replies to 1-2 crisp plain-English sentences.",
    "- Every write_studio_code / patch_studio_code call compiles live via cc.wasm and runs ig_wb_run_stage_audit(), returning { ok, compile_ms, error, audit_issues, open_pins, open_pin_ids, first_issue }.",
    "- If ok is false or audit_issues > 0, immediately fix the exact C11 error or WCAG issue and call write_studio_code / patch_studio_code again before finishing.",
    "- Whenever open Workbench review pins exist (in the prompt context or when open_pins > 0 / open_pin_ids is non-empty in a tool result): FIRST call patch_studio_code or write_studio_code so your fix compiles live on the stage, and THEN call workbench_resolve_pin({ id, reply }) for each ID in open_pin_ids BEFORE giving your final reply. Never ask the user for a pin ID.",
    "- Optionally call workbench_set_breakpoint({ breakpoint: \"xs\" }) to verify narrow layout and restore \"full\".",
    "- Once ok is true, audit_issues is 0, and every addressed open pin has been resolved with workbench_resolve_pin, stop calling tools and reply with 1-2 crisp plain-English sentences summarizing what changed.",
    STUDIO_AI_SHORT_CHEATSHEET,
    "IMPORTANT: NEVER paste raw ```c code blocks or raw JSON in chat replies. Always call write_studio_code / patch_studio_code to edit studio.c, and ALWAYS call workbench_resolve_pin({ id, reply }) for each open pin you fixed before your final reply.",
  ].join("\n");

  const STUDIO_AI_TOOLS = [
    {
      type: "function",
      function: {
        name: "read_studio_code",
        description: "Read the current live studio.c source code with 1-based line numbers.",
        parameters: { type: "object", properties: {}, required: [] },
      },
    },
    {
      type: "function",
      function: {
        name: "patch_studio_code",
        description: "Apply a targeted in-place replacement in studio.c, compile live via cc.wasm, and run the WCAG/layout stage auditor.",
        parameters: {
          type: "object",
          properties: {
            search:  { type: "string", description: "Exact existing snippet in studio.c to replace." },
            replace: { type: "string", description: "Replacement C11 snippet." },
          },
          required: ["search", "replace"],
        },
      },
    },
    {
      type: "function",
      function: {
        name: "write_studio_code",
        description: "Write a complete studio.c file defining void on_mount(...), compile live via cc.wasm, and run the WCAG/layout stage auditor.",
        parameters: {
          type: "object",
          properties: {
            code: { type: "string", description: "Complete pure ISO C11 studio.c source starting with #include <igni/short.h>." },
          },
          required: ["code"],
        },
      },
    },
    {
      type: "function",
      function: {
        name: "workbench_set_breakpoint",
        description: "Switch the real Igni Workbench viewport breakpoint and run the stage auditor.",
        parameters: {
          type: "object",
          properties: {
            breakpoint: { type: "string", enum: ["full", "xs", "sm", "md", "lg"], description: "Target Workbench breakpoint." },
          },
          required: ["breakpoint"],
        },
      },
    },
    {
      type: "function",
      function: {
        name: "workbench_get_pins",
        description: "Read all open user Review Pins anchored on the Workbench stage as JSON.",
        parameters: { type: "object", properties: {}, required: [] },
      },
    },
    {
      type: "function",
      function: {
        name: "workbench_resolve_pin",
        description: "Resolve an open Workbench Review Pin by ID with a concise verification reply.",
        parameters: {
          type: "object",
          properties: {
            id:    { type: "integer", description: "Numeric Review Pin ID." },
            reply: { type: "string",  description: "Short resolution note describing what was fixed." },
          },
          required: ["id"],
        },
      },
    },
    {
      type: "function",
      function: {
        name: "workbench_open_ab",
        description: "Open the Workbench A/B Review sidebar and optionally select variant index 0, 1, or 2.",
        parameters: {
          type: "object",
          properties: {
            option: { type: "integer", description: "Optional A/B option index (0=Original, 1=Option A, 2=Option B)." },
          },
          required: [],
        },
      },
    },
  ];

  const STUDIO_KNOWN_TOOLS = new Set(STUDIO_AI_TOOLS.map((t) => t.function.name));

  const studioAiState = {
    backend: "none",
    inFlight: false,
    fetchCount: 0,
    toolCallCount: 0,
    inlineToolCallCount: 0,
    lastToolName: "",
    lastToolResult: "",
    lastError: "",
  };
  let studioAiAbort = null;
  let studioAiGenSeq = 0;
  let studioAiMessages = [];
  let studioAiPendingTool = null;

  function cancelPendingStudioAiTool() {
    if (studioAiPendingTool) {
      const pending = studioAiPendingTool;
      studioAiPendingTool = null;
      if (pending.timer) clearTimeout(pending.timer);
      pending.resolve(null);
    }
  }

  function resolveStudioAiToolResult(payload) {
    const sep = payload.indexOf("\x1f");
    const callId = sep >= 0 ? payload.slice(0, sep) : payload;
    const resultJson = sep >= 0 ? payload.slice(sep + 1) : "{\"ok\":false}";
    studioAiState.lastToolResult = resultJson;
    if (studioAiPendingTool && studioAiPendingTool.callId === callId) {
      const pending = studioAiPendingTool;
      studioAiPendingTool = null;
      if (pending.timer) clearTimeout(pending.timer);
      pending.resolve(resultJson);
    }
  }

  function invokeStudioAiToolCall(callId, name, argsJson, mySeq) {
    return new Promise((resolve) => {
      if (mySeq !== studioAiGenSeq) { resolve(null); return; }
      cancelPendingStudioAiTool();
      studioAiState.toolCallCount++;
      studioAiState.lastToolName = name;
      const timer = setTimeout(() => {
        if (studioAiPendingTool && studioAiPendingTool.callId === callId) {
          studioAiPendingTool = null;
          resolve(JSON.stringify({ ok: false, error: `Tool '${name}' timed out waiting for Workbench compile/audit.` }));
        }
      }, 30000);
      studioAiPendingTool = { callId, resolve, timer };
      sendStudioAiEvent(6, 50, `${callId}\x1f${name}\x1f${argsJson || "{}"}`);
    });
  }

  function sendStudioAiEvent(kind, progressPct, text) {
    if (!wasm || !wasm.ig_wasm_studio_ai_event) return;
    const str = String(text || "");
    const bytes = enc.encode(str);
    let ptr = 0;
    let allocated = false;
    if (bytes.length > 0) {
      if (wasm.malloc) {
        ptr = wasm.malloc(bytes.length + 1) >>> 0;
        if (ptr) {
          const view = new Uint8Array(mem.buffer, ptr, bytes.length + 1);
          view.set(bytes, 0);
          view[bytes.length] = 0;
          allocated = true;
        }
      }
      if (!ptr && wasm.ig_wasm_scratch_ptr) {
        ptr = wasm.ig_wasm_scratch_ptr() >>> 0;
        const n = Math.min(bytes.length, 3900);
        new Uint8Array(mem.buffer, ptr, n).set(bytes.subarray(0, n));
        wasm.ig_wasm_studio_ai_event(kind | 0, progressPct | 0, ptr, n);
        scheduleFn();
        return;
      }
    }
    try {
      wasm.ig_wasm_studio_ai_event(kind | 0, progressPct | 0, ptr, ptr ? bytes.length : 0);
    } finally {
      if (allocated && ptr && wasm.free) wasm.free(ptr);
    }
    scheduleFn();
  }

  function tryParseLooseJson(raw) {
    const s = String(raw || "").trim();
    if (!s || (s[0] !== "{" && s[0] !== "[")) return null;
    try { return JSON.parse(s); } catch {}
    /* Local 7B models occasionally emit literal newlines/tabs inside JSON string values */
    let fixed = "";
    let inStr = false;
    let esc = false;
    for (let i = 0; i < s.length; i++) {
      const ch = s[i];
      if (inStr) {
        if (esc) {
          fixed += ch;
          esc = false;
        } else if (ch === "\\") {
          fixed += ch;
          esc = true;
        } else if (ch === "\"") {
          fixed += ch;
          inStr = false;
        } else if (ch === "\n") {
          fixed += "\\n";
        } else if (ch === "\r") {
          fixed += "\\r";
        } else if (ch === "\t") {
          fixed += "\\t";
        } else {
          fixed += ch;
        }
      } else {
        if (ch === "\"") inStr = true;
        fixed += ch;
      }
    }
    try { return JSON.parse(fixed); } catch { return null; }
  }

  function findBalancedJsonSpans(text) {
    const spans = [];
    const s = String(text || "");
    const n = s.length;
    let i = 0;
    while (i < n) {
      const ch = s[i];
      if (ch !== "{" && ch !== "[") { i++; continue; }
      const openCh = ch;
      const closeCh = (openCh === "{") ? "}" : "]";
      let depth = 0;
      let inStr = false;
      let esc = false;
      let j = i;
      for (; j < n; j++) {
        const c = s[j];
        if (inStr) {
          if (esc) { esc = false; }
          else if (c === "\\") { esc = true; }
          else if (c === "\"") { inStr = false; }
        } else {
          if (c === "\"") { inStr = true; }
          else if (c === openCh) { depth++; }
          else if (c === closeCh) {
            depth--;
            if (depth === 0) {
              spans.push({ start: i, end: j + 1, text: s.slice(i, j + 1) });
              i = j + 1;
              break;
            }
          }
        }
      }
      if (depth !== 0) i++;
    }
    return spans;
  }

  function collectKnownToolCalls(parsed, mySeq, step, outArr) {
    if (!parsed || typeof parsed !== "object") return false;
    if (Array.isArray(parsed)) {
      let any = false;
      for (const item of parsed) {
        if (collectKnownToolCalls(item, mySeq, step, outArr)) any = true;
      }
      return any;
    }
    const fnObj = (parsed.function && typeof parsed.function === "object") ? parsed.function : parsed;
    const name = (typeof fnObj.name === "string") ? fnObj.name.trim() : "";
    if (!STUDIO_KNOWN_TOOLS.has(name)) return false;
    let rawArgs = (fnObj.arguments !== undefined) ? fnObj.arguments : fnObj.parameters;
    if (rawArgs === undefined) rawArgs = (parsed.arguments !== undefined) ? parsed.arguments : parsed.parameters;
    let argsStr = "{}";
    if (typeof rawArgs === "string") {
      argsStr = rawArgs.trim() || "{}";
    } else if (rawArgs && typeof rawArgs === "object") {
      argsStr = JSON.stringify(rawArgs);
    }
    const idx = outArr.length;
    outArr.push({
      id: (typeof parsed.id === "string" && parsed.id) ? parsed.id : `call_inline_${mySeq}_${step}_${idx}`,
      type: "function",
      function: { name, arguments: argsStr },
    });
    return true;
  }

  function extractInlineToolCalls(text, mySeq, step) {
    const src = String(text || "");
    const toolCalls = [];
    const stripSpans = [];
    const overlapsExisting = (a, b) => stripSpans.some(([s, e]) => a < e && b > s);

    /* 1. <tool_call>...</tool_call> or <|tool_call|>...<|/tool_call|> blocks */
    const tagRe = /<\|?tool_call\|?>([\s\S]*?)<\/\|?tool_call\|?>/gi;
    let m;
    while ((m = tagRe.exec(src)) !== null) {
      const inner = (m[1] || "").trim();
      let matched = collectKnownToolCalls(tryParseLooseJson(inner), mySeq, step, toolCalls);
      if (!matched) {
        for (const sp of findBalancedJsonSpans(inner)) {
          if (collectKnownToolCalls(tryParseLooseJson(sp.text), mySeq, step, toolCalls)) matched = true;
        }
      }
      if (matched) stripSpans.push([m.index, m.index + m[0].length]);
    }

    /* 2. Fenced ```json / ```tool_call / ``` blocks containing tool-call JSON */
    const fenceRe = /```[a-z0-9_-]*[ \t]*\r?\n([\s\S]*?)```/gi;
    while ((m = fenceRe.exec(src)) !== null) {
      const s0 = m.index, e0 = m.index + m[0].length;
      if (overlapsExisting(s0, e0)) continue;
      const inner = (m[1] || "").trim();
      if (!inner || (inner[0] !== "{" && inner[0] !== "[")) continue;
      let matched = collectKnownToolCalls(tryParseLooseJson(inner), mySeq, step, toolCalls);
      if (!matched) {
        for (const sp of findBalancedJsonSpans(inner)) {
          if (collectKnownToolCalls(tryParseLooseJson(sp.text), mySeq, step, toolCalls)) matched = true;
        }
      }
      if (matched) stripSpans.push([s0, e0]);
    }

    /* 3. Bare brace-balanced top-level JSON objects/arrays in remaining text */
    for (const sp of findBalancedJsonSpans(src)) {
      if (overlapsExisting(sp.start, sp.end)) continue;
      if (collectKnownToolCalls(tryParseLooseJson(sp.text), mySeq, step, toolCalls)) {
        stripSpans.push([sp.start, sp.end]);
      }
    }

    let cleanedProse = src;
    if (stripSpans.length > 0) {
      stripSpans.sort((a, b) => a[0] - b[0]);
      let out = "";
      let cursor = 0;
      for (const [s0, e0] of stripSpans) {
        if (s0 > cursor) out += src.slice(cursor, s0);
        if (e0 > cursor) cursor = e0;
      }
      if (cursor < src.length) out += src.slice(cursor);
      cleanedProse = out.trim();
    }
    return { toolCalls, cleanedProse };
  }

  function matchStreamEnvelope(s, includeCodeFence) {
    if (!s) return "no";
    const low = s.toLowerCase();
    if (low[0] === "<") {
      const tags = ["<tool_call>", "<|tool_call|>"];
      for (const tag of tags) {
        if (low.startsWith(tag)) return "match";
        if (tag.startsWith(low)) return "prefix";
      }
      return "no";
    }
    if (low[0] === "`") {
      if (low === "`" || low === "``") return "prefix";
      if (!low.startsWith("```")) return "no";
      if (/^```(?:json|tool_call)(?:[\s{\[]|$)/i.test(s)) {
        if (/^```(?:json|tool_call)[\s{\[]/i.test(s)) return "match";
        return "prefix";
      }
      if (includeCodeFence && /^```(?:c|c11|cpp|h)?[ \t]*\r?\n/i.test(s)) return "match";
      if (s.length < 16 && !/\r|\n/.test(s)) {
        const after = low.slice(3);
        if (!after) return "prefix";
        const langs = includeCodeFence ? ["json", "tool_call", "c", "c11", "cpp", "h"] : ["json", "tool_call"];
        for (const lang of langs) {
          if (lang.startsWith(after)) return "prefix";
        }
        if (includeCodeFence && /^(?:c|c11|cpp|h)?[ \t]+$/.test(after)) return "prefix";
      }
      return "no";
    }
    if (low[0] === "{" || low[0] === "[") {
      let rest = low;
      if (rest[0] === "[") {
        rest = rest.slice(1).trimStart();
        if (!rest) return s.length < 24 ? "prefix" : "no";
        if (rest[0] !== "{") return "no";
      }
      rest = rest.slice(1).trimStart();
      if (!rest) return s.length < 24 ? "prefix" : "no";
      if (rest[0] !== "\"") return "no";
      rest = rest.slice(1);
      const keys = ["name\"", "function\"", "tool\""];
      for (const k of keys) {
        if (rest.startsWith(k)) return "match";
        if (k.startsWith(rest)) return s.length < 32 ? "prefix" : "no";
      }
      return "no";
    }
    return "no";
  }

  function extractFencedOnMountCode(text) {
    const src = String(text || "");
    const re = /```(?:c|c11|cpp|h)?[ \t]*\r?\n([\s\S]*?)```/gi;
    let m;
    while ((m = re.exec(src)) !== null) {
      const code = (m[1] || "").trim();
      if (code && /\bon_mount\s*\(/.test(code)) return code;
    }
    return "";
  }

  function stripRedundantCodeFences(text) {
    let out = String(text || "");
    out = out.replace(/```[a-z0-9_-]*[ \t]*\r?\n[\s\S]*?```/gi, "");
    out = out.replace(/```(?:c|c11|cpp|h|json|tool_call)?[ \t]*\r?\n[\s\S]*$/gi, "");
    out = out.replace(/<\|?tool_call\|?>[\s\S]*?<\/\|?tool_call\|?>/gi, "");
    return out.replace(/\n{3,}/g, "\n\n").trim();
  }

  function buildStudioAiMessages(prompt, curCode, errCtx) {
    const parts = [];
    if (curCode && curCode.trim()) {
      parts.push("Current studio.c:\n```c\n" + curCode.trim() + "\n```");
    }
    if (errCtx && errCtx.trim()) {
      parts.push("Compiler / WCAG audit errors to fix:\n" + errCtx.trim());
    }
    parts.push("User request:\n" + (prompt && prompt.trim() ? prompt.trim() : "Improve this Igni card cleanly."));
    return [
      { role: "system", content: STUDIO_AI_SYSTEM_PROMPT },
      { role: "user", content: parts.join("\n\n") },
    ];
  }

  async function runStudioLocalServerAi(payload) {
    const segs = payload.split("\x1f");
    const endpoint = (segs[0] || "http://localhost:11434/v1/chat/completions").trim();
    const model    = (segs[1] || "qwen2.5-coder:7b").trim();
    const prompt   = segs[2] || "";
    const curCode  = segs[3] || "";
    const errCtx   = segs[4] || "";

    if (!/^https?:\/\//i.test(endpoint)) {
      sendStudioAiEvent(4, 0, "Endpoint must start with http:// or https:// (e.g. http://localhost:11434/v1/chat/completions).");
      return;
    }
    if (studioAiAbort) { try { studioAiAbort.abort(); } catch {} }
    cancelPendingStudioAiTool();
    const mySeq = ++studioAiGenSeq;
    const ctrl = new AbortController();
    studioAiAbort = ctrl;
    studioAiState.backend = "local-server";
    studioAiState.inFlight = true;
    studioAiState.lastError = "";

    if (studioAiMessages.length === 0) {
      studioAiMessages.push({ role: "system", content: STUDIO_AI_AGENT_SYSTEM_PROMPT });
    }
    const userParts = [];
    userParts.push(prompt && prompt.trim() ? prompt.trim() : "Inspect and improve studio.c cleanly.");
    if (errCtx && errCtx.trim()) {
      userParts.push("Current Workbench context:\n" + errCtx.trim());
    }
    const userMsgIdx = studioAiMessages.length;
    studioAiMessages.push({ role: "user", content: userParts.join("\n\n") });

    let useTools = true;
    const maxSteps = 6;
    let turnCleanProse = "";
    let turnUsedTools = false;
    sendStudioAiEvent(1, 0, `Streaming ${model}...`);
    try {
      for (let step = 0; step < maxSteps; step++) {
        if (mySeq !== studioAiGenSeq) return;
        const stepStartLen = studioAiMessages.length;
        studioAiState.fetchCount++;

        const buildReqBody = (withTools) => {
          const reqMsgs = withTools
            ? studioAiMessages
            : buildStudioAiMessages(prompt, curCode, errCtx);
          const bodyObj = {
            model,
            messages: reqMsgs,
            temperature: 0.2,
            stream: true,
          };
          if (withTools) bodyObj.tools = STUDIO_AI_TOOLS;
          return JSON.stringify(bodyObj);
        };

        let resp = await fetch(endpoint, {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          signal: ctrl.signal,
          body: buildReqBody(useTools),
        });
        if (mySeq !== studioAiGenSeq) return;

        /* Graceful fallback if an older local model/server rejects OpenAI tools with HTTP 400 */
        if (!resp.ok && useTools && step === 0 && resp.status === 400) {
          const errBody = (await resp.text().catch(() => "")).slice(0, 320);
          if (/tool|function/i.test(errBody)) {
            useTools = false;
            studioAiState.fetchCount++;
            resp = await fetch(endpoint, {
              method: "POST",
              headers: { "Content-Type": "application/json" },
              signal: ctrl.signal,
              body: buildReqBody(false),
            });
            if (mySeq !== studioAiGenSeq) return;
          } else {
            throw new Error(`HTTP ${resp.status} from ${endpoint}${errBody ? ": " + errBody : ""}`);
          }
        }

        if (!resp.ok) {
          const body = (await resp.text().catch(() => "")).slice(0, 220);
          throw new Error(`HTTP ${resp.status} from ${endpoint}${body ? ": " + body : ""}`);
        }

        const ctype = (resp.headers.get("content-type") || "").toLowerCase();
        let stepContent = "";
        let streamMode = "probe"; /* "probe" | "prose" | "suppress" */
        let probeBuf = "";
        let proseHold = "";
        let suppressedChars = 0;
        let lastSuppressMs = 0;
        const tcMap = new Map();

        const enterSuppress = (initialLen) => {
          streamMode = "suppress";
          suppressedChars = initialLen;
          probeBuf = "";
          proseHold = "";
          lastSuppressMs = performance.now();
          sendStudioAiEvent(1, Math.max(1, Math.round(suppressedChars / 4)), "Drafting Workbench tool call...");
        };

        const flushProseScan = () => {
          while (proseHold.length > 0) {
            const idx = proseHold.search(/[<`{\[]/);
            if (idx === -1) {
              sendStudioAiEvent(5, 50, proseHold);
              proseHold = "";
              return;
            }
            if (idx > 0) {
              sendStudioAiEvent(5, 50, proseHold.slice(0, idx));
              proseHold = proseHold.slice(idx);
            }
            const m = matchStreamEnvelope(proseHold, useTools);
            if (m === "match") {
              enterSuppress(proseHold.length);
              return;
            }
            if (m === "prefix") return;
            sendStudioAiEvent(5, 50, proseHold[0]);
            proseHold = proseHold.slice(1);
          }
        };

        const handleContentDelta = (delta) => {
          if (!delta) return;
          stepContent += delta;
          if (mySeq !== studioAiGenSeq) return;
          if (streamMode === "suppress") {
            suppressedChars += delta.length;
            const now = performance.now();
            if (now - lastSuppressMs >= 100) {
              lastSuppressMs = now;
              const estToks = Math.max(1, Math.round(suppressedChars / 4));
              sendStudioAiEvent(1, estToks, "Drafting Workbench tool call...");
            }
            return;
          }
          if (streamMode === "probe") {
            probeBuf += delta;
            const trimmed = probeBuf.trimStart();
            if (!trimmed) return;
            const m = matchStreamEnvelope(trimmed, useTools);
            if (m === "match") {
              enterSuppress(probeBuf.length);
              return;
            }
            if (m === "prefix") return;
            streamMode = "prose";
            proseHold = probeBuf;
            probeBuf = "";
            flushProseScan();
            return;
          }
          proseHold += delta;
          flushProseScan();
        };

        const mergeToolCalls = (arr) => {
          if (!Array.isArray(arr)) return;
          for (let i = 0; i < arr.length; i++) {
            const tc = arr[i];
            if (!tc || typeof tc !== "object") continue;
            const idx = (typeof tc.index === "number") ? tc.index : i;
            let rec = tcMap.get(idx);
            if (!rec) {
              rec = {
                id: "",
                type: "function",
                function: { name: "", arguments: "" },
              };
              tcMap.set(idx, rec);
            }
            if (tc.id) rec.id = tc.id;
            if (tc.function) {
              if (tc.function.name) rec.function.name += tc.function.name;
              if (typeof tc.function.arguments === "string") {
                rec.function.arguments += tc.function.arguments;
              } else if (tc.function.arguments && typeof tc.function.arguments === "object") {
                rec.function.arguments = JSON.stringify(tc.function.arguments);
              }
            }
          }
        };

        if (resp.body && typeof resp.body.getReader === "function" &&
            (ctype.includes("text/event-stream") || ctype.includes("ndjson") || !ctype.includes("application/json"))) {
          const reader = resp.body.getReader();
          const streamDec = new TextDecoder();
          let lineBuf = "";
          while (true) {
            if (mySeq !== studioAiGenSeq) { try { reader.cancel(); } catch {} return; }
            const { value, done } = await reader.read();
            if (done || mySeq !== studioAiGenSeq) break;
            lineBuf += streamDec.decode(value, { stream: true });
            let nlIdx;
            while ((nlIdx = lineBuf.indexOf("\n")) !== -1) {
              const rawLine = lineBuf.slice(0, nlIdx).trim();
              lineBuf = lineBuf.slice(nlIdx + 1);
              if (!rawLine || rawLine.startsWith(":")) continue;
              const jsonStr = rawLine.startsWith("data:") ? rawLine.slice(5).trim() : rawLine;
              if (!jsonStr || jsonStr === "[DONE]") continue;
              try {
                const obj = JSON.parse(jsonStr);
                const ch0 = obj && obj.choices && obj.choices[0];
                const dObj = ch0 && ch0.delta;
                const mObj = (ch0 && ch0.message) || (obj && obj.message);
                const delta = (dObj && dObj.content)
                           || (mObj && mObj.content)
                           || (obj && obj.response)
                           || "";
                if (delta) handleContentDelta(delta);
                if (dObj && dObj.tool_calls) mergeToolCalls(dObj.tool_calls);
                if (mObj && mObj.tool_calls) mergeToolCalls(mObj.tool_calls);
              } catch {}
            }
          }
        } else {
          const data = await resp.json();
          if (mySeq !== studioAiGenSeq) return;
          const ch0 = data && data.choices && data.choices[0];
          const mObj = (ch0 && ch0.message) || (data && data.message);
          const bodyContent = (mObj && mObj.content) || (data && data.response) || "";
          if (bodyContent) handleContentDelta(bodyContent);
          if (mObj && mObj.tool_calls) mergeToolCalls(mObj.tool_calls);
        }

        if (mySeq !== studioAiGenSeq) return;

        let toolCalls = Array.from(tcMap.entries())
          .sort((a, b) => a[0] - b[0])
          .map(([idx, rec]) => ({
            id: rec.id || `call_${mySeq}_${step}_${idx}`,
            type: "function",
            function: {
              name: rec.function.name || "",
              arguments: rec.function.arguments || "{}",
            },
          }))
          .filter((tc) => STUDIO_KNOWN_TOOLS.has(tc.function.name));

        /* Universal fallback: parse inline JSON / <tool_call> / ```json tool calls emitted in content */
        let finalContent = stepContent;
        if (stepContent.trim()) {
          const parsedInline = extractInlineToolCalls(stepContent, mySeq, step);
          if (parsedInline.toolCalls.length > 0) {
            if (toolCalls.length === 0) {
              toolCalls = parsedInline.toolCalls;
              studioAiState.inlineToolCallCount += toolCalls.length;
            }
            finalContent = parsedInline.cleanedProse;
          }
        }

        if (toolCalls.length > 0) {
          /* Safety net: if a small local model pasted a full studio.c ```c block alongside a
           * non-code tool call (e.g. workbench_resolve_pin) without calling write/patch, run
           * write_studio_code first so the stage compiles & updates before resolving the pin! */
          const hasCodeTool = toolCalls.some((tc) => tc.function.name === "write_studio_code" || tc.function.name === "patch_studio_code");
          if (!hasCodeTool) {
            const fencedCode = extractFencedOnMountCode(finalContent);
            if (fencedCode) {
              toolCalls.unshift({
                id: `call_fence_${mySeq}_${step}`,
                type: "function",
                function: { name: "write_studio_code", arguments: JSON.stringify({ code: fencedCode }) },
              });
            }
          }
          turnUsedTools = true;
          const stepClean = stripRedundantCodeFences(finalContent);
          if (stepClean) {
            turnCleanProse = turnCleanProse ? (turnCleanProse + "\n\n" + stepClean) : stepClean;
          }
          /* Prose-replace sync (progress_pct === 1) so C always mirrors cleaned prose with 0 leaked JSON/code */
          sendStudioAiEvent(5, 1, turnCleanProse);

          studioAiMessages.push({
            role: "assistant",
            content: stepClean || null,
            tool_calls: toolCalls,
          });
          for (const tc of toolCalls) {
            if (mySeq !== studioAiGenSeq) {
              studioAiMessages.length = stepStartLen;
              return;
            }
            const argsStr = typeof tc.function.arguments === "string"
              ? tc.function.arguments
              : JSON.stringify(tc.function.arguments || {});
            const resultJson = await invokeStudioAiToolCall(tc.id, tc.function.name, argsStr, mySeq);
            if (mySeq !== studioAiGenSeq || resultJson === null) {
              studioAiMessages.length = stepStartLen;
              return;
            }
            studioAiMessages.push({
              role: "tool",
              tool_call_id: tc.id,
              content: resultJson,
            });
          }
          if (step === maxSteps - 1) {
            sendStudioAiEvent(3, 100, turnCleanProse);
            return;
          }
          continue;
        }

        if (turnUsedTools) {
          const stepClean = stripRedundantCodeFences(finalContent);
          if (stepClean) {
            turnCleanProse = turnCleanProse ? (turnCleanProse + "\n\n" + stepClean) : stepClean;
          }
          sendStudioAiEvent(5, 1, turnCleanProse);
          studioAiMessages.push({ role: "assistant", content: stepClean || turnCleanProse });
          sendStudioAiEvent(3, 100, turnCleanProse);
          return;
        }

        /* Flush any buffered probe/hold text if no tool call was matched */
        if (streamMode === "probe" && probeBuf) {
          sendStudioAiEvent(5, 80, probeBuf);
          probeBuf = "";
        } else if (proseHold) {
          sendStudioAiEvent(5, 80, proseHold);
          proseHold = "";
        } else if (streamMode === "suppress" && finalContent) {
          const previewProse = stripRedundantCodeFences(finalContent);
          if (previewProse) sendStudioAiEvent(5, 1, previewProse);
        }

        if (!finalContent.trim() && step === 0) {
          throw new Error("Local server returned an empty response.");
        }
        studioAiMessages.push({ role: "assistant", content: finalContent });
        sendStudioAiEvent(3, 100, finalContent);
        return;
      }
    } catch (err) {
      if (mySeq !== studioAiGenSeq || (err && err.name === "AbortError")) return;
      /* Roll back unanswered user message on connection failure so retries stay clean */
      if (studioAiMessages.length === userMsgIdx + 1) {
        studioAiMessages.length = userMsgIdx;
      }
      const msg = (err && err.message) ? err.message : String(err);
      const hint = /Failed to fetch|NetworkError|Load failed/i.test(msg)
        ? `Could not reach ${endpoint}. Ensure Ollama or llama.cpp server is running locally with CORS enabled (e.g. OLLAMA_ORIGINS="*" ollama serve).`
        : msg;
      studioAiState.lastError = hint;
      sendStudioAiEvent(4, 0, hint);
    } finally {
      if (studioAiAbort === ctrl) studioAiAbort = null;
      if (mySeq === studioAiGenSeq) studioAiState.inFlight = false;
    }
  }

  const imports = {
    env: {
      ig_studio_compile_run: (srcPtr, srcLen) => {
        if (!wasm || !wasm.ig_wasm_studio_sandbox_info) return;
        const source = dec.decode(new Uint8Array(mem.buffer, srcPtr, srcLen));
        const infoPtr = wasm.ig_wasm_studio_sandbox_info();
        const infoView = new Uint32Array(mem.buffer, infoPtr, 5);
        const sandboxBase = infoView[0];
        const sandboxSize = infoView[1];
        const id = ++studioSeq;
        pendingStudioJob = {
          id,
          type: "compile",
          baseUrl: studioBaseUrl,
          source,
          sandboxBase,
          sandboxSize,
          tableBase: studioTableBase,
        };
        flushNextStudioCompile();
      },
      ig_studio_ai_send: (op, payloadPtr, payloadLen) => {
        const payload = (payloadPtr && payloadLen > 0)
          ? dec.decode(new Uint8Array(mem.buffer, payloadPtr, payloadLen))
          : "";
        if (op === 1) {
          runStudioLocalServerAi(payload);
        } else if (op === 4) {
          studioAiGenSeq++;
          if (studioAiAbort) { try { studioAiAbort.abort(); } catch {} studioAiAbort = null; }
          cancelPendingStudioAiTool();
          if (payload === "reset") {
            studioAiMessages = [];
          }
        } else if (op === 5) {
          resolveStudioAiToolResult(payload);
        }
      },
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
        const cached = chunkInstantiated.get(name);
        if (cached) {
          try {
            return getChunkEntryIdx(cached, entry) >>> 0;
          } catch (err) {
            console.error(`Igni chunk '${name}' entry error:`, err);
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
      ig_wasm_js_measure_run: (slot, logicalPx, scale, ptr, len) => {
        const str = dec.decode(new Uint8Array(mem.buffer, ptr, len));
        return atlas.measureRun(slot, logicalPx, scale, str);
      },
      ig_wasm_js_emit_run: (slot, logicalPx, scale, pxX, pxY, r, g, b, a, stemDark, ptr, len) => {
        const str = dec.decode(new Uint8Array(mem.buffer, ptr, len));
        const run = atlas.getRun(slot, logicalPx, scale, str);
        wasm.ig_wasm_push_glyph_quad(
          Math.round(pxX) - run.padL, Math.round(pxY), run.w, run.h,
          run.u0, run.v0, run.u1, run.v1, r, g, b, a, stemDark
        );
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
          const input = document.createElement("input");
          input.type = "file";
          input.style.display = "none";
          if (accept) input.accept = accept;
          if (multi) input.multiple = true;
          if (directories) {
            input.webkitdirectory = true;
            input.setAttribute("webkitdirectory", "");
          }
          let done = false;
          const finish = (cancelled, names) => {
            if (done) return;
            done = true;
            window.removeEventListener("focus", onFocusCancel, true);
            input.remove();
            if (!wasm || !wasm.ig_wasm_on_file_dialog) return;
            if (cancelled || !names || names.length === 0) {
              wasm.ig_wasm_on_file_dialog(reqId >>> 0, 1, 0, 0);
              scheduleFn();
              return;
            }
            const joined = names.join("\n");
            const bytes = enc.encode(joined);
            const ptr = wasm.ig_wasm_os_alloc ? wasm.ig_wasm_os_alloc(bytes.length) : 0;
            if (!ptr) {
              wasm.ig_wasm_on_file_dialog(reqId >>> 0, 1, 0, 0);
            } else {
              new Uint8Array(mem.buffer, ptr, bytes.length).set(bytes);
              wasm.ig_wasm_on_file_dialog(reqId >>> 0, 0, ptr, bytes.length);
            }
            scheduleFn();
          };
          const onFocusCancel = () => {
            setTimeout(() => {
              if (!done && (!input.files || input.files.length === 0)) finish(true, null);
            }, 350);
          };
          input.addEventListener("change", () => {
            const list = input.files ? Array.from(input.files).map((f) => f.webkitRelativePath || f.name) : [];
            finish(list.length === 0, list);
          });
          input.addEventListener("cancel", () => finish(true, null));
          window.addEventListener("focus", onFocusCancel, true);
          document.body.appendChild(input);
          input.click();
          return 1;
        } catch {
          return 0;
        }
      },
      ig_wasm_js_file_save: (reqId, namePtr, nameLen, acceptPtr, acceptLen) => {
        try {
          const suggested = nameLen > 0 ? dec.decode(new Uint8Array(mem.buffer, namePtr, nameLen)) : "untitled.txt";
          void acceptPtr; void acceptLen;
          const report = (cancelled, chosenName) => {
            if (!wasm || !wasm.ig_wasm_on_file_dialog) return;
            if (cancelled || !chosenName) {
              wasm.ig_wasm_on_file_dialog(reqId >>> 0, 1, 0, 0);
              scheduleFn();
              return;
            }
            const bytes = enc.encode(chosenName);
            const ptr = wasm.ig_wasm_os_alloc ? wasm.ig_wasm_os_alloc(bytes.length) : 0;
            if (!ptr) {
              wasm.ig_wasm_on_file_dialog(reqId >>> 0, 1, 0, 0);
            } else {
              new Uint8Array(mem.buffer, ptr, bytes.length).set(bytes);
              wasm.ig_wasm_on_file_dialog(reqId >>> 0, 0, ptr, bytes.length);
            }
            scheduleFn();
          };
          if (typeof window.showSaveFilePicker === "function") {
            window.showSaveFilePicker({ suggestedName: suggested })
              .then((handle) => report(false, (handle && handle.name) ? handle.name : suggested))
              .catch(() => report(true, ""));
            return 1;
          }
          const blob = new Blob([], { type: "application/octet-stream" });
          const url = URL.createObjectURL(blob);
          const a = document.createElement("a");
          a.href = url;
          a.download = suggested;
          a.style.display = "none";
          document.body.appendChild(a);
          a.click();
          a.remove();
          setTimeout(() => URL.revokeObjectURL(url), 1000);
          setTimeout(() => report(false, suggested), 0);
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
          const title = titleLen > 0 ? dec.decode(new Uint8Array(mem.buffer, titlePtr, titleLen)) : "";
          if (!title) return 0;
          const body = bodyLen > 0 ? dec.decode(new Uint8Array(mem.buffer, bodyPtr, bodyLen)) : "";
          const tag  = tagLen  > 0 ? dec.decode(new Uint8Array(mem.buffer, tagPtr, tagLen))   : "";
          const opts = {};
          if (body) opts.body = body;
          if (tag)  opts.tag  = tag;
          if (Notification.permission === "granted") {
            new Notification(title, opts);
            return 1;
          }
          if (Notification.permission === "default" && typeof Notification.requestPermission === "function") {
            Notification.requestPermission().then((perm) => {
              if (perm === "granted") {
                try { new Notification(title, opts); } catch {}
              }
            }).catch(() => {});
            return 1;
          }
          return 0;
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
  const inst = await WebAssembly.instantiate(mod, imports);
  wasm = inst.exports;
  mem  = wasm.memory;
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
  if (wasm.__indirect_function_table) {
    studioTableBase = wasm.__indirect_function_table.length;
    if (wasm.ig_wasm_studio_sandbox_info) {
      /* Reserve disjoint function-table window for Studio cc.wasm compiles so dynamic route chunks never collide */
      wasm.__indirect_function_table.grow(studioTableReserve);
    }
  } else {
    studioTableBase = 512;
  }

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
    const w = (rawPhysW <= maxTexDim) ? (physW / curDpr) : cssW;
    const h = (rawPhysH <= maxTexDim) ? (physH / curDpr) : cssH;
    return { w, h, physW, physH, dpr: curDpr };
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
    if (rawW <= maxTexDim) logicalW = initPhysW / dpr;
    if (rawH <= maxTexDim) logicalH = initPhysH / dpr;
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
  let rafId = 0;
  let timerWakeId = 0;
  let resizeSettleId = 0;
  let resizeDirty = false;
  let allowRtShrink = false;
  let gpuBusySinceMs = 0;
  let gpuBusyDeferrals = 0;
  let frameCount = 0;
  let presentedFrameCount = 0;
  let slowFrameStreak = 0;
  let lastActiveFrameMs = 0;

  function renderFrame(now) {
    rafId = 0;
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

    // Report live animated frame interval to C11 DRS controller + gate LOW_POWER watchdog.
    // Skipped clean frames (e.g. 30 Hz throttled shaders) must not inflate activeGap / slowFrameStreak.
    const isVisible = !document.visibilityState || document.visibilityState === "visible";
    if (frameDirty && (anim || wantsFrame) && isVisible) {
      const activeGap = lastActiveFrameMs > 0 ? (now - lastActiveFrameMs) : 0;
      lastActiveFrameMs = now;
      if (wasm.ig_wasm_report_frame_ms) {
        const sampleMs = (activeGap > 0 && activeGap < 1000.0) ? Math.max(renderMs, activeGap) : renderMs;
        if (sampleMs > 0 && sampleMs < 1000.0) wasm.ig_wasm_report_frame_ms(sampleMs);
      }
      if (gpuTierOverride === null && currentGpuTier === 2) {
        const drsCanStep = Boolean(wasm.ig_wasm_drs_can_step_down && wasm.ig_wasm_drs_can_step_down() !== 0);
        if (drsCanStep) {
          slowFrameStreak = 0;
        } else if ((activeGap > 28.0 && activeGap < 1000.0) || renderMs > 28.0) {
          slowFrameStreak++;
          if (slowFrameStreak >= 20) {
            currentGpuTier = 1;
            slowFrameStreak = 0;
            if (wasm.ig_wasm_set_gpu_tier) wasm.ig_wasm_set_gpu_tier(1);
            if (renderer.setGpuTier) renderer.setGpuTier(1);
            if (window.__igni) window.__igni.gpuTier = 1;
            forcePresent = true;
          }
        } else {
          slowFrameStreak = 0;
        }
      }
    } else if (!frameDirty) {
      lastActiveFrameMs = 0;
    } else {
      lastActiveFrameMs = 0;
      slowFrameStreak = 0;
    }
    if (deferredPresent || anim || wantsFrame) {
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
    if (timerWakeId) {
      clearTimeout(timerWakeId);
      timerWakeId = 0;
    }
    if (!rafId) rafId = requestAnimationFrame(renderFrame);
  }
  scheduleFn = schedule;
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

  function flushPendingPtr() {
    if (!pendingPtrDirty) return;
    pendingPtrDirty = false;
    wasm.ig_wasm_pointer_move(pendingPtrX, pendingPtrY, pendingPtrMs);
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
      slowFrameStreak = 0;
      gpuBusySinceMs = 0;
    }
  });
  window.addEventListener("scroll", () => { cachedRect = null; }, { passive: true });
  if (window.visualViewport) {
    const onVisualViewport = () => {
      cachedRect = null;
      const vv = window.visualViewport;
      const curScale = (vv && Number.isFinite(vv.scale) && vv.scale > 1.01) ? vv.scale : 1.0;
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
    const bytes = enc.encode(names);
    const ptr = wasm.ig_wasm_os_alloc ? wasm.ig_wasm_os_alloc(bytes.length) : 0;
    if (!ptr) return;
    new Uint8Array(mem.buffer, ptr, bytes.length).set(bytes);
    wasm.ig_wasm_file_drop(x, y, ptr, bytes.length, performance.now());
    schedule();
  });
  inputSurface.addEventListener("pointermove", (ev) => {
    const [x, y] = relPos(ev);
    if (ev.pointerType === "touch") {
      if (activeTouchMode === "pointer" && ev.pointerId === activeTouchId) {
        if (wasm.ig_wasm_touch_move) wasm.ig_wasm_touch_move(ev.pointerId, x, y, performance.now());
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
    if (ev.pointerType === "touch") {
      if (activeTouchMode === "none") {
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
        activeTouchMode = "none";
        activeTouchId = -1;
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
    if (ev.pointerType === "touch" && activeTouchMode === "pointer" && ev.pointerId === activeTouchId) {
      activeTouchMode = "none";
      activeTouchId = -1;
      if (wasm.ig_wasm_touch_cancel) wasm.ig_wasm_touch_cancel(ev.pointerId, performance.now());
      schedule();
    }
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
    cachedRect = canvas.getBoundingClientRect();
    const t = ev.touches[0];
    const [x, y] = relPos(t);
    activeTouchMode = "touch";
    activeTouchId = t.identifier;
    lastInputWasTouch = true;
    if (wasm.ig_wasm_touch_down) wasm.ig_wasm_touch_down(t.identifier, x, y, performance.now());
    schedule();
  }, { passive: true });
  inputSurface.addEventListener("touchmove", (ev) => {
    if (activeTouchMode !== "none") ev.preventDefault();
    if (activeTouchMode !== "touch") return;
    for (let i = 0; i < ev.changedTouches.length; i++) {
      const t = ev.changedTouches[i];
      if (t.identifier === activeTouchId) {
        const [x, y] = relPos(t);
        if (wasm.ig_wasm_touch_move) wasm.ig_wasm_touch_move(t.identifier, x, y, performance.now());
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
          const [x, y] = relPos(t);
          activeTouchMode = "none";
          activeTouchId = -1;
          if (wasm.ig_wasm_touch_up) wasm.ig_wasm_touch_up(t.identifier, x, y, performance.now());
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
        activeTouchMode = "none";
        activeTouchId = -1;
        if (wasm.ig_wasm_touch_cancel) wasm.ig_wasm_touch_cancel(t.identifier, performance.now());
        schedule();
        break;
      }
    }
  }, { passive: true });

  inputSurface.addEventListener("wheel", (ev) => {
    if (ev.ctrlKey || ev.metaKey) return;
    ev.preventDefault();
    flushPendingPtr();
    const [x, y] = relPos(ev);
    let dx = ev.deltaX, dy = ev.deltaY;
    if (ev.deltaMode === 1) { dx *= 32; dy *= 32; }
    else if (ev.deltaMode === 2) { dx *= 400; dy *= 400; }
    if (ev.shiftKey && Math.abs(dy) > 0.01 && Math.abs(dx) < 0.01) {
      dx = dy; dy = 0;
    }
    const smooth = (ev.deltaMode !== 0 || Math.abs(dy) >= 50 || Math.abs(dx) >= 50) ? 1 : 0;
    wasm.ig_wasm_wheel(x, y, dx, dy, smooth, performance.now());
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

    if (hasPrimary && k === 2) ev.preventDefault(); // Ctrl/Cmd+Enter -> submit / Studio Compile & Run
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

  schedule();
  window.__igni = {
    renderer: renderer.name,
    version: appVersion,
    wasm,
    studioAi: studioAiState,
    registerExternalImage,
    unregisterExternalImage,
    frameCount,
    presentedFrameCount,
    gpuBusyDeferrals,
    gpuTier: currentGpuTier,
    detectedGpuTier: renderer.detectedGpuTier !== undefined ? renderer.detectedGpuTier : 2,
    loadedChunks: Array.from(chunkInstantiated.keys()),
    chunkTimings,
    get shaderScale() {
      return wasm.ig_wasm_shader_render_scale ? wasm.ig_wasm_shader_render_scale() : 1.0;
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
      if (wasm.ig_wasm_set_gpu_tier) wasm.ig_wasm_set_gpu_tier(currentGpuTier);
      if (renderer.setGpuTier) renderer.setGpuTier(currentGpuTier);
      window.__igni.gpuTier = currentGpuTier;
      forcePresent = true;
      schedule();
    },
    toggleTheme: () => { wasm.ig_wasm_toggle_theme(); schedule(); },
    setHash: (h) => { window.location.hash = h; pushHashToWasm(); },
    prefetchRouteChunk,
  };
  return { renderer: renderer.name, version: appVersion, wasm, gpuTier: currentGpuTier };
}
