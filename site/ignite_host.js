// Ignite UI v0.1.0 — Minimal Browser Host for Freestanding WebAssembly (Stonebreak Labs)
// Full Post-FX & Vector parity: WebGPU (WGSL primary) + automatic WebGL2 (GLSL ES 3.00 fallback).
// Zero npm dependencies; runs the exact same pure-C11 app as native Wayland+Vulkan.

const ATLAS_W = 2048;
const ATLAS_H = 2048;
const QUAD_BYTES = 256; // 16 x vec4 std430
const OP_BYTES   = 80;  // 20 x f32/u32

const CURSORS = [
  "default", "default", "pointer", "text", "move",
  "ew-resize", "ns-resize", "grab", "grabbing", "not-allowed"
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

class AriaBridge {
  constructor(canvas, rootEl) {
    this.canvas = canvas;
    this.root = rootEl;
    this.staged = [];
    this.stagedById = new Map();
    this.liveIds = new Set();
    this.pendingFocus = 0;
    this.synthSeq = 1;
  }

  begin(focusedRaw) {
    this.staged.length = 0;
    this.stagedById.clear();
    this.pendingFocus = focusedRaw >>> 0;
    this.synthSeq = 1;
  }

  pushNode(nodeRaw, parentRaw, roleIdx, states, headingLevel, valNow, valMin, valMax, label, valStr, x, y, w, h) {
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
    el.style.cssText =
      `position:fixed;left:${left}px;top:${top}px;width:${width}px;height:${height}px;` +
      `opacity:0;pointer-events:none;overflow:hidden;margin:0;padding:0;border:0;font-size:1px;line-height:1;`;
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
        // Keep as menuitem temporarily if sibling menuitems will be grouped below, else demote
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
      } else if ((r === "alert" || r === "tooltip") && !node.label) {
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
        // If a dialog/region/group directly contains menuitem children (e.g. Command Palette / Theme Popover),
        // group those menuitems inside a semantic role="menu" wrapper!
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

  _buildDomNode(node, ctx) {
    const r = node.role;

    // Plain text leaf (never role="paragraph" + aria-label!)
    if (r === "text" || (r === "" && node.children.length === 0)) {
      if (!node.label) return null;
      const span = document.createElement("span");
      if (node.id) {
        span.id = `iui-node-${node.id}`;
        this.liveIds.add(node.id);
      }
      this._applyRect(span, node, ctx);
      span.textContent = node.label;
      return span;
    }

    const el = document.createElement("div");
    if (node.id) {
      el.id = `iui-node-${node.id}`;
      this.liveIds.add(node.id);
    }
    this._applyRect(el, node, ctx);

    let finalRole = r;

    // Landmark uniqueness: unnamed or duplicate region/toolbar -> group
    if (finalRole === "region") {
      const key = node.label.toLowerCase();
      if (!key || ctx.seenRegions.has(key)) {
        finalRole = "group";
      } else {
        ctx.seenRegions.add(key);
      }
    } else if (finalRole === "toolbar") {
      const lbl = node.label || "Toolbar";
      const key = lbl.toLowerCase();
      if (ctx.seenToolbars.has(key)) {
        finalRole = "group";
      } else {
        ctx.seenToolbars.add(key);
        node.label = lbl;
      }
    }

    // Alert -> status/polite live region
    if (finalRole === "alert") {
      el.setAttribute("role", "status");
      el.setAttribute("aria-live", "polite");
      el.textContent = node.label;
      return el;
    }

    if (finalRole) {
      el.setAttribute("role", finalRole);
    }

    // Heading: aria-level (1..6) + textContent
    if (finalRole === "heading") {
      el.setAttribute("aria-level", String(node.effectiveHeadingLevel || 2));
      el.textContent = node.label;
      return el;
    }

    // Role-specific required ARIA attributes
    if (finalRole === "checkbox" || finalRole === "switch" || finalRole === "radio") {
      const checked = (node.states & (A11Y_STATE_CHECKED | A11Y_STATE_SELECTED)) !== 0;
      el.setAttribute("aria-checked", checked ? "true" : "false");
    } else if (finalRole === "tab") {
      const selected = (node.states & A11Y_STATE_SELECTED) !== 0;
      el.setAttribute("aria-selected", selected ? "true" : "false");
    } else if (finalRole === "slider" || finalRole === "progressbar") {
      const mn = Number.isFinite(node.valMin) ? node.valMin : 0;
      const mx = (Number.isFinite(node.valMax) && node.valMax > mn) ? node.valMax : (mn + 100);
      const nw = Number.isFinite(node.valNow) ? Math.min(mx, Math.max(mn, node.valNow)) : mn;
      el.setAttribute("aria-valuemin", String(Math.round(mn * 100) / 100));
      el.setAttribute("aria-valuemax", String(Math.round(mx * 100) / 100));
      el.setAttribute("aria-valuenow", String(Math.round(nw * 100) / 100));
    } else if (finalRole === "combobox") {
      const expanded = (node.states & A11Y_STATE_EXPANDED) !== 0;
      el.setAttribute("aria-expanded", expanded ? "true" : "false");
      const lbId = `iui-cb-list-${node.id || node.synthId}`;
      el.setAttribute("aria-controls", lbId);
      const lb = document.createElement("div");
      lb.id = lbId;
      lb.setAttribute("role", "listbox");
      lb.setAttribute("aria-label", `${node.label || "Select"} options`);
      lb.hidden = true;
      ctx.auxElements.push(lb);
    } else if (finalRole === "dialog") {
      if (node.states & A11Y_STATE_MODAL) {
        el.setAttribute("aria-modal", "true");
      }
    } else if (finalRole === "button") {
      if (node.states & A11Y_STATE_PRESSED) {
        el.setAttribute("aria-pressed", "true");
      }
    }

    if ((node.states & A11Y_STATE_DISABLED) && A11Y_DISABLED_ALLOWED.has(finalRole)) {
      el.setAttribute("aria-disabled", "true");
    }

    // Accessible name vs child content
    const hasKids = node.children.length > 0;
    if (finalRole === "cell" || finalRole === "columnheader" || finalRole === "listitem") {
      if (hasKids) {
        for (const ch of node.children) {
          const domCh = this._buildDomNode(ch, ctx);
          if (domCh) el.appendChild(domCh);
        }
      } else if (node.label) {
        el.textContent = node.label;
      }
      return el;
    }

    if (node.label && finalRole) {
      el.setAttribute("aria-label", node.label);
    }
    if (finalRole === "textbox" && node.valStr && !hasKids) {
      el.textContent = node.valStr;
    }

    for (const ch of node.children) {
      const domCh = this._buildDomNode(ch, ctx);
      if (domCh) el.appendChild(domCh);
    }
    return el;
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
      auxElements: [],
      canvasLeft: cRect.left || 0,
      canvasTop: cRect.top || 0,
      canvasWidth: cRect.width || window.innerWidth || 1280,
      canvasHeight: cRect.height || window.innerHeight || 800,
    };
    this.liveIds.clear();
    const frag = document.createDocumentFragment();
    if (!hasH1) {
      const h1 = document.createElement("h1");
      h1.id = "iui-page-h1";
      h1.textContent = document.title || "Ignite UI";
      this._applyRect(h1, { x: 0, y: 0, w: 1, h: 1 }, ctx);
      frag.appendChild(h1);
    }
    for (const r of tree) {
      const dom = this._buildDomNode(r, ctx);
      if (dom) frag.appendChild(dom);
    }
    for (const aux of ctx.auxElements) {
      frag.appendChild(aux);
    }

    this.root.replaceChildren(frag);
    this.setFocus(this.pendingFocus);
  }

  setFocus(focusedRaw) {
    const id = focusedRaw >>> 0;
    if (id !== 0 && this.liveIds.has(id)) {
      this.canvas.setAttribute("aria-activedescendant", `iui-node-${id}`);
    } else {
      this.canvas.removeAttribute("aria-activedescendant");
    }
  }
}

const KEY_MAP = {
  Tab: 1, Enter: 2, Escape: 3, " ": 4, Backspace: 5, Delete: 6,
  ArrowLeft: 7, ArrowRight: 8, ArrowUp: 9, ArrowDown: 10,
  Home: 11, End: 12, PageUp: 13, PageDown: 14,
  "+": 15, "=": 15, "-": 16, "0": 17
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
    this.cache = new Map();
    this.measureCache = new Map();
  }

  measureRun(slot, logicalPx, scale, str) {
    const key = `${slot}:${logicalPx}:${str}`;
    let w = this.measureCache.get(key);
    if (w !== undefined) return w;
    this.ctx.font = fontCss(slot, logicalPx);
    w = this.ctx.measureText(str).width;
    if (this.measureCache.size > 8192) this.measureCache.clear();
    this.measureCache.set(key, w);
    return w;
  }

  getRun(slot, logicalPx, scale, str) {
    const physPx = Math.max(8, Math.round(logicalPx * scale));
    const key = `${slot}:${physPx}:${str}`;
    let g = this.cache.get(key);
    if (g) return g;

    this.ctx.font = fontCss(slot, physPx);
    const tm = this.ctx.measureText(str);
    const w = Math.min(ATLAS_W - 4, Math.max(1, Math.ceil(tm.width) + 4));
    const lineH = Math.max(6, Math.round(Math.ceil(logicalPx * 1.38) * scale));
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
    }

    const x = this.penX;
    const y = this.penY;
    this.penX += w + 2;
    if (h > this.rowH) this.rowH = h;

    this.ctx.fillStyle = "#ffffff";
    this.ctx.textBaseline = "alphabetic";
    this.ctx.fillText(str, x + 2, y + baselineOff);
    this.dirty = true;

    g = {
      w, h,
      u0: x / ATLAS_W, v0: y / ATLAS_H,
      u1: (x + w) / ATLAS_W, v1: (y + h) / ATLAS_H,
    };
    this.cache.set(key, g);
    return g;
  }

  getDirtySlice() {
    const usedH = Math.min(ATLAS_H, Math.max(4, this.penY + this.rowH + 4));
    const pixels = this.ctx.getImageData(0, 0, ATLAS_W, usedH).data;
    return { usedH, pixels };
  }
}

// ==================== WebGPU Renderer (WGSL Primary, Linear RGBA16F + Kawase Blur) ====================

async function createWebGPURenderer(canvas, baseUrl) {
  if (!("gpu" in navigator)) return null;
  let adapter = null;
  try { adapter = await navigator.gpu.requestAdapter(); } catch { return null; }
  if (!adapter) return null;
  let device = null;
  try { device = await adapter.requestDevice(); } catch { return null; }
  const swapFormat = navigator.gpu.getPreferredCanvasFormat();

  // Probe swapchain backing & actual pixel presentation on a throwaway canvas first
  // so main canvas stays clean for deterministic WebGL2 fallback if WebGPU fails or presents black.
  const probe = document.createElement("canvas");
  probe.width = 16; probe.height = 16;
  const probeCtx = probe.getContext("webgpu");
  if (!probeCtx) return null;
  const safePopScope = async () => {
    try { return await device.popErrorScope(); } catch { return new Error("webgpu device lost"); }
  };
  try {
    device.pushErrorScope("validation");
    probeCtx.configure({ device, format: swapFormat, alphaMode: "premultiplied" });
    const pt = probeCtx.getCurrentTexture();
    if (!pt || pt.width === 0) { await safePopScope(); return null; }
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
    return null;
  }
  const probeErr = await safePopScope();
  if (probeErr) return null;

  try {
    const readback = document.createElement("canvas");
    readback.width = 4; readback.height = 4;
    const rctx = readback.getContext("2d", { willReadFrequently: true });
    if (!rctx) return null;
    rctx.clearRect(0, 0, 4, 4);
    rctx.drawImage(probe, 0, 0, 4, 4);
    const px = rctx.getImageData(2, 2, 1, 1).data;
    if (!(px[1] > 128 && px[3] > 128)) return null;
  } catch {
    return null;
  }

  const ctx = canvas.getContext("webgpu");
  if (!ctx) return null;
  ctx.configure({ device, format: swapFormat, alphaMode: "premultiplied" });

  const [sdfSrc, vecSrc, blurSrc] = await Promise.all([
    fetch(`${baseUrl}/webgpu/ui_sdf.wgsl`).then(r => r.text()),
    fetch(`${baseUrl}/webgpu/ui_vector.wgsl`).then(r => r.text()),
    fetch(`${baseUrl}/webgpu/ui_blur.wgsl`).then(r => r.text()),
  ]);

  const sdfMod  = device.createShaderModule({ code: sdfSrc });
  const vecMod  = device.createShaderModule({ code: vecSrc });
  const blurMod = device.createShaderModule({ code: blurSrc });

  for (const [name, mod] of [["ui_sdf.wgsl", sdfMod], ["ui_vector.wgsl", vecMod], ["ui_blur.wgsl", blurMod]]) {
    if (mod.getCompilationInfo) {
      const info = await mod.getCompilationInfo();
      const errs = info.messages.filter(m => m.type === "error");
      if (errs.length > 0) {
        console.error(`WGSL compile error in ${name}:`, errs.map(e => `${e.lineNum}:${e.linePos} ${e.message}`).join("\n"));
        return null;
      }
    }
  }

  const premulBlend = {
    color: { srcFactor: "one", dstFactor: "one-minus-src-alpha", operation: "add" },
    alpha: { srcFactor: "one", dstFactor: "one-minus-src-alpha", operation: "add" },
  };
  const sceneFormat = "rgba16float";

  const sdfPipe = device.createRenderPipeline({
    layout: "auto",
    vertex: { module: sdfMod, entryPoint: "vs_main" },
    fragment: { module: sdfMod, entryPoint: "fs_main", targets: [{ format: sceneFormat, blend: premulBlend }] },
    primitive: { topology: "triangle-list" },
    multisample: { count: 4 },
  });

  const vecPipe = device.createRenderPipeline({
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
    multisample: { count: 4 },
  });

  const blurPipe = device.createRenderPipeline({
    layout: "auto",
    vertex: { module: blurMod, entryPoint: "vs_main" },
    fragment: { module: blurMod, entryPoint: "fs_main", targets: [{ format: sceneFormat }] },
    primitive: { topology: "triangle-list" },
  });

  const presentPipe = device.createRenderPipeline({
    layout: "auto",
    vertex: { module: blurMod, entryPoint: "vs_main" },
    fragment: { module: blurMod, entryPoint: "fs_main", targets: [{ format: swapFormat }] },
    primitive: { topology: "triangle-list" },
  });

  const sdfUniBuf  = device.createBuffer({ size: 16, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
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
    ],
  });
  const shaderPL = device.createPipelineLayout({ bindGroupLayouts: [shaderBGL] });
  const WGSL_SHADER_VS = `
struct IuiShaderUbo {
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
struct IuiShaderPC {
  viewport_extra: vec4<f32>,
  xform_mat:      vec4<f32>,
  xform_t:        vec4<f32>,
};
@group(0) @binding(0) var<uniform> ubo: IuiShaderUbo;
@group(0) @binding(1) var<uniform> pc:  IuiShaderPC;

struct IuiShaderOut {
  @builtin(position) pos: vec4<f32>,
  @location(0) v_uv:        vec2<f32>,
  @location(1) v_local_px:  vec2<f32>,
  @location(2) v_screen_px: vec2<f32>,
};

@vertex fn vs_main(@builtin(vertex_index) vi: u32) -> IuiShaderOut {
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
  var out: IuiShaderOut;
  out.pos = vec4<f32>(ndc, 0.0, 1.0);
  out.v_uv = c;
  out.v_local_px = local_px;
  out.v_screen_px = screen_px;
  return out;
}
`;
  const shaderPipes = new Map();
  function getShaderPipe(shaderId, shaderCtx) {
    if (!shaderCtx || !shaderId) return null;
    const ver = shaderCtx.getVer(shaderId);
    if (!ver) return null;
    const cached = shaderPipes.get(shaderId);
    if (cached && cached.ver === ver) return cached.pipe;
    if (shaderPipes.size >= 64) {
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
    try {
      if (typeof device.pushErrorScope === "function") device.pushErrorScope("validation");
      const mod = device.createShaderModule({ code: WGSL_SHADER_VS + "\n" + src });
      const pipe = device.createRenderPipeline({
        layout: shaderPL,
        vertex: { module: mod, entryPoint: "vs_main" },
        fragment: { module: mod, entryPoint: "fs_main", targets: [{ format: sceneFormat, blend: premulBlend }] },
        primitive: { topology: "triangle-list" },
        multisample: { count: 4 },
      });
      if (typeof device.popErrorScope === "function") {
        device.popErrorScope().then((gpuErr) => {
          if (gpuErr) {
            console.error("WebGPU custom shader validation error:", gpuErr.message || gpuErr);
            const cur = shaderPipes.get(shaderId);
            if (cur && cur.ver === ver) shaderPipes.set(shaderId, { ver, pipe: null });
          }
        }).catch(() => {});
      }
      shaderPipes.set(shaderId, { ver, pipe });
      return pipe;
    } catch (err) {
      console.error("WebGPU custom shader error:", err);
      shaderPipes.set(shaderId, { ver, pipe: null });
      return null;
    }
  }

  const atlasTex = device.createTexture({
    size: [ATLAS_W, ATLAS_H, 1],
    format: "rgba8unorm",
    usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST | GPUTextureUsage.RENDER_ATTACHMENT,
  });
  const sampler = device.createSampler({ magFilter: "linear", minFilter: "linear" });

  let rtW = 0, rtH = 0;
  let sceneMsaaTex = null, sceneTex = null, halfTex = null, quarterTex = null;
  let sdfBG = null;

  function ensureTargets(w, h) {
    if (rtW === w && rtH === h && sceneTex) return;
    if (sceneMsaaTex) sceneMsaaTex.destroy();
    if (sceneTex) sceneTex.destroy();
    if (halfTex) halfTex.destroy();
    if (quarterTex) quarterTex.destroy();
    rtW = Math.max(1, w); rtH = Math.max(1, h);
    const hw = Math.max(1, Math.floor(rtW / 2)), hh = Math.max(1, Math.floor(rtH / 2));
    const qw = Math.max(1, Math.floor(hw / 2)),  qh = Math.max(1, Math.floor(hh / 2));
    const u = GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING;
    sceneMsaaTex = device.createTexture({ size: [rtW, rtH, 1], sampleCount: 4, format: sceneFormat, usage: GPUTextureUsage.RENDER_ATTACHMENT });
    sceneTex     = device.createTexture({ size: [rtW, rtH, 1], format: sceneFormat, usage: u });
    halfTex      = device.createTexture({ size: [hw, hh, 1],   format: sceneFormat, usage: u });
    quarterTex   = device.createTexture({ size: [qw, qh, 1],   format: sceneFormat, usage: u });
    sdfBG = device.createBindGroup({
      layout: sdfPipe.getBindGroupLayout(0),
      entries: [
        { binding: 0, resource: { buffer: sdfUniBuf } },
        { binding: 1, resource: { buffer: quadBuf } },
        { binding: 2, resource: atlasTex.createView() },
        { binding: 3, resource: halfTex.createView() },
        { binding: 4, resource: sampler },
      ],
    });
  }

  return {
    name: "WebGPU",
    render(atlas, w, h, scale, timeSec, clearRgba, mem, quadPtr, quadCount, vtxPtr, vtxCount, idxPtr, idxCount, opsPtr, opsCount, shaderCtx) {
      ensureTargets(w, h);
      if (atlas && atlas.dirty) {
        const { usedH, pixels } = atlas.getDirtySlice();
        device.queue.writeTexture(
          { texture: atlasTex, origin: [0, 0, 0] },
          pixels,
          { bytesPerRow: ATLAS_W * 4, rowsPerImage: usedH },
          [ATLAS_W, usedH, 1]
        );
        atlas.dirty = false;
      }
      device.queue.writeBuffer(sdfUniBuf, 0, new Float32Array([w, h, scale, timeSec]));
      if (quadCount > 0) {
        device.queue.writeBuffer(quadBuf, 0, new Uint8Array(mem.buffer, quadPtr, quadCount * QUAD_BYTES));
      }
      if (vtxCount > 0 && idxCount > 0) {
        device.queue.writeBuffer(vecVtxBuf, 0, new Uint8Array(mem.buffer, vtxPtr, vtxCount * 24));
        device.queue.writeBuffer(vecIdxBuf, 0, new Uint8Array(mem.buffer, idxPtr, idxCount * 4));
      }
      if (shaderCtx && shaderCtx.uboCount > 0 && shaderCtx.uboPtr) {
        const cnt = Math.min(128, shaderCtx.uboCount);
        device.queue.writeBuffer(shaderUboPool, 0, new Uint8Array(mem.buffer, shaderCtx.uboPtr, cnt * 512));
      }

      const opView = new DataView(mem.buffer, opsPtr, opsCount * OP_BYTES);
      const enc = device.createCommandEncoder();
      const hw = Math.max(1, Math.floor(w / 2)), hh = Math.max(1, Math.floor(h / 2));
      const qw = Math.max(1, Math.floor(hw / 2)), qh = Math.max(1, Math.floor(hh / 2));

      let vecSlot = 0;
      let blurSlot = 0;
      let shaderSlot = 0;

      const writeBlurSlot = (tx, ty, off, mode) => {
        const s = blurSlot++;
        device.queue.writeBuffer(blurUniPool, s * 256, new Float32Array([tx, ty, off, mode]));
        return s * 256;
      };

      const runBlurPass = (pipe, dstView, srcView, uOff) => {
        const bg = device.createBindGroup({
          layout: pipe.getBindGroupLayout(0),
          entries: [
            { binding: 0, resource: { buffer: blurUniPool, offset: uOff, size: 16 } },
            { binding: 1, resource: srcView },
            { binding: 2, resource: sampler },
          ],
        });
        const bp = enc.beginRenderPass({
          colorAttachments: [{ view: dstView, loadOp: "clear", storeOp: "store", clearValue: { r: 0, g: 0, b: 0, a: 0 } }],
        });
        bp.setPipeline(pipe);
        bp.setBindGroup(0, bg);
        bp.draw(3, 1, 0, 0);
        bp.end();
      };

      let pass = enc.beginRenderPass({
        colorAttachments: [{
          view: sceneMsaaTex.createView(),
          resolveTarget: sceneTex.createView(),
          loadOp: "clear",
          storeOp: "store",
          clearValue: { r: srgbToLin(clearRgba[0]), g: srgbToLin(clearRgba[1]), b: srgbToLin(clearRgba[2]), a: 1.0 },
        }],
      });

      for (let i = 0; i < opsCount; i++) {
        const base = i * OP_BYTES;
        const kind  = opView.getUint32(base + 0, true);
        const first = opView.getUint32(base + 4, true);
        const count = opView.getUint32(base + 8, true);
        const blurPx = opView.getFloat32(base + 12, true);

        if (kind === 0 && count > 0) {
          pass.setPipeline(sdfPipe);
          pass.setBindGroup(0, sdfBG);
          pass.draw(6, count, 0, first);
        } else if (kind === 1 && count > 0 && vecSlot < 512) {
          const uOff = (vecSlot++) * 256;
          const pcFloats = new Float32Array(mem.buffer, opsPtr + base + 16, 16);
          device.queue.writeBuffer(vecUniPool, uOff, pcFloats);
          const vbg = device.createBindGroup({
            layout: vecPipe.getBindGroupLayout(0),
            entries: [{ binding: 0, resource: { buffer: vecUniPool, offset: uOff, size: 64 } }],
          });
          pass.setPipeline(vecPipe);
          pass.setBindGroup(0, vbg);
          pass.setVertexBuffer(0, vecVtxBuf);
          pass.setIndexBuffer(vecIdxBuf, "uint32");
          pass.drawIndexed(count, 1, first, 0, 0);
        } else if (kind === 2 && blurSlot + 3 < 128) {
          pass.end();
          const rad = Math.min(3.0, Math.max(0.75, blurPx / 10.0));
          runBlurPass(blurPipe, halfTex.createView(),    sceneTex.createView(),   writeBlurSlot(1 / w,  1 / h,  rad, 0));
          runBlurPass(blurPipe, quarterTex.createView(), halfTex.createView(),    writeBlurSlot(1 / hw, 1 / hh, rad * 1.15, 0));
          runBlurPass(blurPipe, halfTex.createView(),    quarterTex.createView(), writeBlurSlot(1 / qw, 1 / qh, rad * 1.25, 1));
          pass = enc.beginRenderPass({
            colorAttachments: [{ view: sceneMsaaTex.createView(), resolveTarget: sceneTex.createView(), loadOp: "load", storeOp: "store" }],
          });
        } else if (kind === 3 && count > 0 && first < 128 && shaderSlot < 128) {
          const sp = getShaderPipe(count, shaderCtx);
          if (sp) {
            const pcOff = (shaderSlot++) * 256;
            const pcBuf = new Float32Array(12);
            const rawOp = new Float32Array(mem.buffer, opsPtr + base + 16, 16);
            pcBuf[0] = rawOp[0]; pcBuf[1] = rawOp[1]; pcBuf[2] = rawOp[2]; pcBuf[3] = rawOp[3];
            pcBuf[4] = rawOp[8]; pcBuf[5] = rawOp[9]; pcBuf[6] = rawOp[10]; pcBuf[7] = rawOp[11];
            pcBuf[8] = rawOp[12]; pcBuf[9] = rawOp[13]; pcBuf[10] = rawOp[14]; pcBuf[11] = rawOp[15];
            device.queue.writeBuffer(shaderPcPool, pcOff, pcBuf);
            const sbg = device.createBindGroup({
              layout: shaderBGL,
              entries: [
                { binding: 0, resource: { buffer: shaderUboPool, offset: first * 512, size: 512 } },
                { binding: 1, resource: { buffer: shaderPcPool,  offset: pcOff,       size: 48  } },
              ],
            });
            pass.setPipeline(sp);
            pass.setBindGroup(0, sbg);
            pass.draw(6, 1, 0, 0);
          }
        }
      }
      pass.end();

      // Single final Present pass: linear RGBA16F -> sRGB OETF + 2D Laplacian Blue-Noise Dither
      runBlurPass(presentPipe, ctx.getCurrentTexture().createView(), sceneTex.createView(),
                  writeBlurSlot(1 / w, 1 / h, 1.0, 2));

      device.queue.submit([enc.finish()]);
    },
  };
}

// ==================== WebGL2 Fallback Renderer (GLSL ES 3.00, Full Post-FX Parity) ====================

async function createWebGL2Renderer(canvas, baseUrl) {
  const gl = canvas.getContext("webgl2", { alpha: false, antialias: false, premultipliedAlpha: true });
  if (!gl) throw new Error("Neither WebGPU nor WebGL2 is available");

  const useFloat = Boolean(gl.getExtension("EXT_color_buffer_float") || gl.getExtension("EXT_color_buffer_half_float"));
  const linearRt = useFloat ? 1 : 0;

  const [sdfVs, sdfFs, vecVs, vecFs, blVs, blFs] = await Promise.all([
    fetch(`${baseUrl}/webgl2/ui_sdf.vert`).then(r => r.text()),
    fetch(`${baseUrl}/webgl2/ui_sdf.frag`).then(r => r.text()),
    fetch(`${baseUrl}/webgl2/ui_vector.vert`).then(r => r.text()),
    fetch(`${baseUrl}/webgl2/ui_vector.frag`).then(r => r.text()),
    fetch(`${baseUrl}/webgl2/ui_blur.vert`).then(r => r.text()),
    fetch(`${baseUrl}/webgl2/ui_blur.frag`).then(r => r.text()),
  ]);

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

  const sdfProg  = link(sdfVs, sdfFs);
  const vecProg  = link(vecVs, vecFs);
  const blurProg = link(blVs, blFs);

  const emptyVao = gl.createVertexArray();
  const vecVao   = gl.createVertexArray();
  const vecVbo   = gl.createBuffer();
  const vecIbo   = gl.createBuffer();
  gl.bindVertexArray(vecVao);
  gl.bindBuffer(gl.ARRAY_BUFFER, vecVbo);
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 24, 0);
  gl.enableVertexAttribArray(1);
  gl.vertexAttribPointer(1, 4, gl.FLOAT, false, 24, 8);
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, vecIbo);
  gl.bindVertexArray(null);

  // Quad data texture: 1024 x 128 RGBA32F holds 8192 quads * 16 vec4s
  const quadTex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, quadTex);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  const quadTexData = new Float32Array(1024 * 256 * 4);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, 1024, 256, 0, gl.RGBA, gl.FLOAT, quadTexData);

  const atlasTex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, atlasTex);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, ATLAS_W, ATLAS_H, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);

  let rtW = 0, rtH = 0;
  let sceneRT = null, halfRT = null, quarterRT = null;
  let sceneMsaaFbo = null, sceneMsaaRb = null;
  const maxSamples = gl.getParameter(gl.MAX_SAMPLES) || 0;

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
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    return { tex, fbo, w, h };
  }

  function ensureRTs(w, h) {
    if (rtW === w && rtH === h && sceneRT) return;
    for (const r of [sceneRT, halfRT, quarterRT]) {
      if (r) { gl.deleteFramebuffer(r.fbo); gl.deleteTexture(r.tex); }
    }
    if (sceneMsaaFbo) { gl.deleteFramebuffer(sceneMsaaFbo); sceneMsaaFbo = null; }
    if (sceneMsaaRb)  { gl.deleteRenderbuffer(sceneMsaaRb); sceneMsaaRb = null; }
    rtW = Math.max(1, w); rtH = Math.max(1, h);
    const hw = Math.max(1, Math.floor(rtW / 2)), hh = Math.max(1, Math.floor(rtH / 2));
    const qw = Math.max(1, Math.floor(hw / 2)),  qh = Math.max(1, Math.floor(hh / 2));
    sceneRT   = makeRT(rtW, rtH);
    halfRT    = makeRT(hw, hh);
    quarterRT = makeRT(qw, qh);

    if (maxSamples >= 4) {
      const rb = gl.createRenderbuffer();
      gl.bindRenderbuffer(gl.RENDERBUFFER, rb);
      gl.renderbufferStorageMultisample(gl.RENDERBUFFER, 4, linearRt ? gl.RGBA16F : gl.RGBA8, rtW, rtH);
      const mfbo = gl.createFramebuffer();
      gl.bindFramebuffer(gl.FRAMEBUFFER, mfbo);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, rb);
      if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE) {
        sceneMsaaFbo = mfbo;
        sceneMsaaRb  = rb;
      } else {
        gl.deleteFramebuffer(mfbo);
        gl.deleteRenderbuffer(rb);
      }
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    }
  }

  function resolveMsaa() {
    if (!sceneMsaaFbo) return;
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, sceneMsaaFbo);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, sceneRT.fbo);
    gl.blitFramebuffer(0, 0, rtW, rtH, 0, 0, rtW, rtH, gl.COLOR_BUFFER_BIT, gl.NEAREST);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  }

  const uSdfVp = gl.getUniformLocation(sdfProg, "u_viewport");
  const uSdfBq = gl.getUniformLocation(sdfProg, "u_base_quad");
  const uSdfQt = gl.getUniformLocation(sdfProg, "u_quad_tex");
  const uSdfAt = gl.getUniformLocation(sdfProg, "u_atlas");
  const uSdfBl = gl.getUniformLocation(sdfProg, "u_blur");
  const uSdfLn = gl.getUniformLocation(sdfProg, "u_linear_rt");

  const uVecVp = gl.getUniformLocation(vecProg, "u_vp_scale_op");
  const uVecXm = gl.getUniformLocation(vecProg, "u_xform_mat");
  const uVecXt = gl.getUniformLocation(vecProg, "u_xform_t");
  const uVecCl = gl.getUniformLocation(vecProg, "u_clip_rect");
  const uVecLn = gl.getUniformLocation(vecProg, "u_linear_rt");

  const uBlSrc = gl.getUniformLocation(blurProg, "u_src");
  const uBlTs  = gl.getUniformLocation(blurProg, "u_texel_size");
  const uBlOff = gl.getUniformLocation(blurProg, "u_offset");
  const uBlMod = gl.getUniformLocation(blurProg, "u_mode");
  const uBlLn  = gl.getUniformLocation(blurProg, "u_linear_rt");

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
  v_screen_px = screen_px;
}
`;
  const glShaderProgs = new Map();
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
      };
      glShaderProgs.set(shaderId, entry);
      return entry;
    } catch (err) {
      console.error("WebGL2 custom shader error:", err);
      glShaderProgs.set(shaderId, { ver, prog: null });
      return null;
    }
  }

  function runBlur(dstFbo, dstW, dstH, srcTex, srcW, srcH, offset, mode) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, dstFbo);
    gl.viewport(0, 0, dstW, dstH);
    gl.disable(gl.BLEND);
    gl.useProgram(blurProg);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, srcTex);
    gl.uniform1i(uBlSrc, 0);
    gl.uniform2f(uBlTs, 1 / srcW, 1 / srcH);
    gl.uniform1f(uBlOff, offset);
    gl.uniform1i(uBlMod, mode);
    gl.uniform1i(uBlLn, linearRt);
    gl.bindVertexArray(emptyVao);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }

  return {
    name: "WebGL2",
    render(atlas, w, h, scale, timeSec, clearRgba, mem, quadPtr, quadCount, vtxPtr, vtxCount, idxPtr, idxCount, opsPtr, opsCount, shaderCtx) {
      ensureRTs(w, h);
      if (atlas && atlas.dirty) {
        const { usedH, pixels } = atlas.getDirtySlice();
        gl.activeTexture(gl.TEXTURE1);
        gl.bindTexture(gl.TEXTURE_2D, atlasTex);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, ATLAS_W, usedH, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
        atlas.dirty = false;
      }
      if (quadCount > 0) {
        const src = new Float32Array(mem.buffer, quadPtr, quadCount * 64);
        const rows = Math.ceil(quadCount / 64);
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

      gl.bindFramebuffer(gl.FRAMEBUFFER, sceneMsaaFbo || sceneRT.fbo);
      gl.viewport(0, 0, w, h);
      gl.clearColor(
        linearRt ? srgbToLin(clearRgba[0]) : clearRgba[0],
        linearRt ? srgbToLin(clearRgba[1]) : clearRgba[1],
        linearRt ? srgbToLin(clearRgba[2]) : clearRgba[2],
        1.0
      );
      gl.clear(gl.COLOR_BUFFER_BIT);
      gl.enable(gl.BLEND);
      gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);

      const opView = new DataView(mem.buffer, opsPtr, opsCount * OP_BYTES);
      for (let i = 0; i < opsCount; i++) {
        const base = i * OP_BYTES;
        const kind   = opView.getUint32(base + 0, true);
        const first  = opView.getUint32(base + 4, true);
        const count  = opView.getUint32(base + 8, true);
        const blurPx = opView.getFloat32(base + 12, true);

        if (kind === 0 && count > 0) {
          gl.useProgram(sdfProg);
          gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, quadTex);
          gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, atlasTex);
          gl.activeTexture(gl.TEXTURE2); gl.bindTexture(gl.TEXTURE_2D, halfRT.tex);
          gl.uniform2f(uSdfVp, w, h);
          gl.uniform1i(uSdfBq, first);
          gl.uniform1i(uSdfQt, 0);
          gl.uniform1i(uSdfAt, 1);
          gl.uniform1i(uSdfBl, 2);
          gl.uniform1i(uSdfLn, linearRt);
          gl.bindVertexArray(emptyVao);
          gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, count);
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
        } else if (kind === 2) {
          resolveMsaa();
          const rad = Math.min(3.0, Math.max(0.75, blurPx / 10.0));
          runBlur(halfRT.fbo,    halfRT.w,    halfRT.h,    sceneRT.tex,   sceneRT.w,   sceneRT.h,   rad, 0);
          runBlur(quarterRT.fbo, quarterRT.w, quarterRT.h, halfRT.tex,    halfRT.w,    halfRT.h,    rad * 1.15, 0);
          runBlur(halfRT.fbo,    halfRT.w,    halfRT.h,    quarterRT.tex, quarterRT.w, quarterRT.h, rad * 1.25, 1);
          gl.bindFramebuffer(gl.FRAMEBUFFER, sceneMsaaFbo || sceneRT.fbo);
          gl.viewport(0, 0, w, h);
          gl.enable(gl.BLEND);
          gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
        } else if (kind === 3 && count > 0 && shaderCtx && shaderCtx.uboPtr && first < shaderCtx.uboCount) {
          const sp = getGlShaderProg(count, shaderCtx);
          if (sp) {
            const pc = new Float32Array(mem.buffer, opsPtr + base + 16, 16);
            const ubo = new Float32Array(mem.buffer, shaderCtx.uboPtr + first * 512, 128);
            gl.useProgram(sp.prog);
            if (sp.uUbo !== null) gl.uniform4fv(sp.uUbo, ubo);
            if (sp.uVp  !== null) gl.uniform4f(sp.uVp, pc[0], pc[1], pc[2], pc[3]);
            if (sp.uXm  !== null) gl.uniform4f(sp.uXm, pc[8], pc[9], pc[10], pc[11]);
            if (sp.uXt  !== null) gl.uniform4f(sp.uXt, pc[12], pc[13], pc[14], pc[15]);
            if (sp.uLn  !== null) gl.uniform1i(sp.uLn, linearRt);
            gl.bindVertexArray(emptyVao);
            gl.drawArrays(gl.TRIANGLES, 0, 6);
          }
        }
      }

      // Final Present pass -> canvas backbuffer
      resolveMsaa();
      runBlur(null, w, h, sceneRT.tex, sceneRT.w, sceneRT.h, 1.0, 2);
    },
  };
}

// ==================== Main Ignite UI WASM Bootloader ====================

export async function mountIgniteUI(canvas, opts = {}) {
  const wasmUrl    = opts.wasmUrl    || "./ignite_site.wasm";
  const shadersUrl = opts.shadersUrl || "./shaders";
  const forceGl2   = new URLSearchParams(location.search).get("renderer") === "webgl2";
  const dec        = new TextDecoder();
  const enc        = new TextEncoder();

  // Hidden hierarchical WAI-ARIA accessibility mirror synced from C11 core
  let a11yRoot = document.getElementById("iui-a11y-root");
  if (!a11yRoot) {
    a11yRoot = document.createElement("div");
    a11yRoot.id = "iui-a11y-root";
    a11yRoot.className = "iui-a11y-overlay";
    a11yRoot.style.cssText = "position:fixed;left:0;top:0;width:100vw;height:100vh;pointer-events:none;overflow:hidden;margin:0;padding:0;border:0;";
    const hostParent = canvas.closest("main") || canvas.parentElement || document.body;
    hostParent.appendChild(a11yRoot);
  }
  const a11yBridge = new AriaBridge(canvas, a11yRoot);

  let renderer = null;
  if (!forceGl2) {
    try {
      renderer = await createWebGPURenderer(canvas, shadersUrl);
    } catch {
      renderer = null;
    }
  }
  if (!renderer) {
    renderer = await createWebGL2Renderer(canvas, shadersUrl);
  }

  // Construct software-backed GlyphAtlas strictly AFTER GPU renderer selection
  // so no probe or fallback can poison Canvas2D SharedImage state.
  const atlas = new GlyphAtlas();

  let wasm = null;
  let mem  = null;
  let studioTableBase = 0;
  let studioWorker = null;
  let studioSeq = 0;
  let scheduleFn = () => {};
  const studioBaseUrl = opts.studioUrl || new URL("./studio", new URL(wasmUrl, window.location.href)).href.replace(/\/$/, "");

  function sendStudioFinish(ok, compileMs, wasmBytesLen, diagStr) {
    if (!wasm || !wasm.iui_wasm_studio_finish_remount) return;
    const sp = wasm.iui_wasm_scratch_ptr();
    const db = enc.encode((diagStr || "").slice(0, 3800));
    const n = Math.min(db.length, 3900);
    if (n > 0) new Uint8Array(mem.buffer, sp, n).set(db.subarray(0, n));
    wasm.iui_wasm_studio_finish_remount(ok ? 1 : 0, compileMs || 0, wasmBytesLen || 0, sp, n);
    if (window.__ignite) {
      window.__ignite.studioLastResult = { ok: !!ok, compileMs: compileMs || 0, wasmBytes: wasmBytesLen || 0, diagnostics: diagStr || "" };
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
      if (msg.type !== "compiled" || msg.id !== studioSeq) return;
      if (!msg.ok) {
        sendStudioFinish(false, msg.compileMs, 0, msg.diagnostics || "Compilation failed");
        return;
      }
      try {
        const guestBytes = msg.wasmBytes instanceof Uint8Array ? msg.wasmBytes : new Uint8Array(msg.wasmBytes);
        const mod = await WebAssembly.compile(guestBytes);
        /* Re-verify sequence AFTER async compile so superseded compiles never touch live guest scope */
        if (msg.id !== studioSeq) return;

        const infoPtr = wasm.iui_wasm_studio_sandbox_info();
        const infoView = new Uint32Array(mem.buffer, infoPtr, 4);
        const ctxPtr = infoView[2];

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
        if (tbl && msg.maxTableEnd > tbl.length) {
          tbl.grow(msg.maxTableEnd - tbl.length);
        }

        /* Synchronous remount with ZERO await while studio_guest_scope is pushed on g_ctx */
        const rootRaw = wasm.iui_wasm_studio_prepare_remount();
        if (!rootRaw) return; // user navigated away from #/studio mid-compile

        const inst = new WebAssembly.Instance(mod, { env: guestEnv });
        if (typeof inst.exports.studio_mount !== "function") {
          sendStudioFinish(false, msg.compileMs, 0, "Missing entry point: void studio_mount(iui_ctx_t *ctx, iui_node_t root)");
          return;
        }
        inst.exports.studio_mount(ctxPtr, rootRaw);
        sendStudioFinish(true, msg.compileMs, guestBytes.length, msg.diagnostics || "");
      } catch (err) {
        sendStudioFinish(false, msg.compileMs, 0, `Runtime error in studio_mount: ${err && err.message ? err.message : String(err)}`);
      }
    };
    studioWorker.onerror = (err) => {
      sendStudioFinish(false, 0, 0, `Studio worker error: ${err && err.message ? err.message : "unknown"}`);
    };
    return studioWorker;
  }

  const imports = {
    env: {
      iui_studio_compile_run: (srcPtr, srcLen) => {
        if (!wasm || !wasm.iui_wasm_studio_sandbox_info) return;
        const source = dec.decode(new Uint8Array(mem.buffer, srcPtr, srcLen));
        const infoPtr = wasm.iui_wasm_studio_sandbox_info();
        const infoView = new Uint32Array(mem.buffer, infoPtr, 4);
        const sandboxBase = infoView[0];
        const sandboxSize = infoView[1];
        const id = ++studioSeq;
        const w = ensureStudioWorker();
        w.postMessage({
          id,
          type: "compile",
          baseUrl: studioBaseUrl,
          source,
          sandboxBase,
          sandboxSize,
          tableBase: studioTableBase,
        });
      },
      iui_wasm_sinf:   Math.sin,
      iui_wasm_cosf:   Math.cos,
      iui_wasm_atan2f: Math.atan2,
      iui_wasm_expf:   Math.exp,
      iui_wasm_powf:   Math.pow,
      iui_wasm_js_now_ms: () => performance.now(),
      iui_wasm_js_clipboard_set: (ptr, len) => {
        const str = dec.decode(new Uint8Array(mem.buffer, ptr, len));
        window.__igniteLastClipboard = str;
        if (navigator.clipboard && typeof navigator.clipboard.writeText === "function") {
          navigator.clipboard.writeText(str).catch(() => {});
        }
      },
      iui_wasm_js_set_hash: (ptr, len) => {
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
      iui_wasm_js_set_title: (ptr, len) => {
        const t = dec.decode(new Uint8Array(mem.buffer, ptr, len));
        if (t) document.title = t;
      },
      iui_wasm_js_open_url: (ptr, len) => {
        const url = dec.decode(new Uint8Array(mem.buffer, ptr, len));
        if (!/^https?:\/\/[^\s"'<>`\\]+$/.test(url)) return 0;
        window.__igniteLastOpenedUrl = url;
        try {
          window.open(url, "_blank", "noopener,noreferrer");
          return 1;
        } catch {
          return 0;
        }
      },
      iui_wasm_js_measure_run: (slot, logicalPx, scale, ptr, len) => {
        const str = dec.decode(new Uint8Array(mem.buffer, ptr, len));
        return atlas.measureRun(slot, logicalPx, scale, str);
      },
      iui_wasm_js_emit_run: (slot, logicalPx, scale, pxX, pxY, r, g, b, a, stemDark, ptr, len) => {
        const str = dec.decode(new Uint8Array(mem.buffer, ptr, len));
        const run = atlas.getRun(slot, logicalPx, scale, str);
        wasm.iui_wasm_push_glyph_quad(
          Math.round(pxX) - 2, Math.round(pxY), run.w, run.h,
          run.u0, run.v0, run.u1, run.v1, r, g, b, a, stemDark
        );
      },
      iui_wasm_js_a11y_begin: (focusedRaw) => {
        a11yBridge.begin(focusedRaw);
      },
      iui_wasm_js_a11y_node: (nodeRaw, parentRaw, role, states, headingLevel, valNow, valMin, valMax, labelPtr, labelLen, valStrPtr, valStrLen, x, y, w, h) => {
        const label = labelLen > 0 ? dec.decode(new Uint8Array(mem.buffer, labelPtr, labelLen)) : "";
        const valStr = valStrLen > 0 ? dec.decode(new Uint8Array(mem.buffer, valStrPtr, valStrLen)) : "";
        a11yBridge.pushNode(nodeRaw, parentRaw, role, states, headingLevel, valNow, valMin, valMax, label, valStr, x, y, w, h);
      },
      iui_wasm_js_a11y_end: () => {
        a11yBridge.end();
      },
      iui_wasm_js_a11y_focus: (focusedRaw) => {
        a11yBridge.setFocus(focusedRaw);
      },
    },
  };

  const resp = await fetch(wasmUrl);
  const bytes = await resp.arrayBuffer();
  const inst = await WebAssembly.instantiate(bytes, imports);
  wasm = inst.instance.exports;
  mem  = wasm.memory;
  studioTableBase = wasm.__indirect_function_table ? wasm.__indirect_function_table.length : 512;

  let dpr = Math.max(1, window.devicePixelRatio || 1);
  let logicalW = Math.max(320, canvas.clientWidth || window.innerWidth);
  let logicalH = Math.max(240, canvas.clientHeight || window.innerHeight);
  canvas.width  = Math.round(logicalW * dpr);
  canvas.height = Math.round(logicalH * dpr);

  if (wasm.iui_wasm_on_hash_change) {
    const initHash = window.location.hash || "#/";
    const hb = enc.encode(initHash);
    const n = Math.min(hb.length, 4095);
    const sp = wasm.iui_wasm_scratch_ptr();
    if (n > 0) new Uint8Array(mem.buffer, sp, n).set(hb.subarray(0, n));
    wasm.iui_wasm_on_hash_change(sp, n);
  }

  if (!wasm.iui_wasm_init(logicalW, logicalH, dpr)) {
    throw new Error("iui_wasm_init failed");
  }

  const startMs = performance.now();
  let rafId = 0;
  let timerWakeId = 0;
  let frameCount = 0;

  function renderFrame(now) {
    rafId = 0;
    frameCount++;
    if (window.__ignite) window.__ignite.frameCount = frameCount;
    const stepNow = Math.max(now, performance.now());
    const anim = wasm.iui_wasm_step_frame(stepNow);
    const clearPtr = wasm.iui_wasm_clear_rgba_ptr();
    const clearRgba = new Float32Array(mem.buffer, clearPtr, 4);

    const shaderCtx = wasm.iui_wasm_shader_ubo_ptr ? {
      uboPtr:   wasm.iui_wasm_shader_ubo_ptr(),
      uboCount: wasm.iui_wasm_shader_ubo_count(),
      getVer:   (id) => wasm.iui_wasm_shader_ver(id),
      getWgsl:  (id) => {
        const p = wasm.iui_wasm_shader_wgsl_ptr(id);
        const l = wasm.iui_wasm_shader_wgsl_len(id);
        return (p && l > 0) ? dec.decode(new Uint8Array(mem.buffer, p, l)) : "";
      },
      getGlsl:  (id) => {
        const p = wasm.iui_wasm_shader_glsl_ptr(id);
        const l = wasm.iui_wasm_shader_glsl_len(id);
        return (p && l > 0) ? dec.decode(new Uint8Array(mem.buffer, p, l)) : "";
      },
    } : null;

    renderer.render(
      atlas,
      canvas.width, canvas.height, dpr, (stepNow - startMs) * 0.001, clearRgba, mem,
      wasm.iui_wasm_quads_ptr(),     wasm.iui_wasm_quads_count(),
      wasm.iui_wasm_vec_verts_ptr(), wasm.iui_wasm_vec_verts_count(),
      wasm.iui_wasm_vec_idx_ptr(),   wasm.iui_wasm_vec_idx_count(),
      wasm.iui_wasm_ops_ptr(),       wasm.iui_wasm_ops_count(),
      shaderCtx
    );

    const cur = wasm.iui_wasm_cursor();
    canvas.style.cursor = CURSORS[cur] || "default";
    const wantsFrame = wasm.iui_wasm_wants_frame ? (wasm.iui_wasm_wants_frame() !== 0) : false;
    if (anim || wantsFrame) {
      schedule();
    } else if (wasm.iui_wasm_next_timer_ms) {
      const nextMs = wasm.iui_wasm_next_timer_ms();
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

  window.addEventListener("resize", () => {
    dpr = Math.max(1, window.devicePixelRatio || 1);
    logicalW = Math.max(320, canvas.clientWidth || window.innerWidth);
    logicalH = Math.max(240, canvas.clientHeight || window.innerHeight);
    canvas.width  = Math.round(logicalW * dpr);
    canvas.height = Math.round(logicalH * dpr);
    wasm.iui_wasm_resize(logicalW, logicalH, dpr);
    schedule();
  });

  const relPos = (ev) => {
    const r = canvas.getBoundingClientRect();
    return [ev.clientX - r.left, ev.clientY - r.top];
  };

  canvas.addEventListener("pointermove", (ev) => {
    const [x, y] = relPos(ev);
    wasm.iui_wasm_pointer_move(x, y, performance.now());
    schedule();
  });
  canvas.addEventListener("pointerdown", (ev) => {
    canvas.focus();
    const [x, y] = relPos(ev);
    wasm.iui_wasm_pointer_button(x, y, ev.button, 1, performance.now());
    schedule();
  });
  window.addEventListener("pointerup", (ev) => {
    const [x, y] = relPos(ev);
    wasm.iui_wasm_pointer_button(x, y, ev.button, 0, performance.now());
    schedule();
  });
  canvas.addEventListener("wheel", (ev) => {
    ev.preventDefault();
    const [x, y] = relPos(ev);
    let dx = ev.deltaX, dy = ev.deltaY;
    if (ev.deltaMode === 1) { dx *= 32; dy *= 32; }
    else if (ev.deltaMode === 2) { dx *= 400; dy *= 400; }
    if (ev.shiftKey && Math.abs(dy) > 0.01 && Math.abs(dx) < 0.01) {
      dx = dy; dy = 0;
    }
    const smooth = (ev.deltaMode !== 0 || Math.abs(dy) >= 50 || Math.abs(dx) >= 50) ? 1 : 0;
    wasm.iui_wasm_wheel(x, y, dx, dy, smooth, performance.now());
    schedule();
  }, { passive: false });

  canvas.addEventListener("contextmenu", (ev) => {
    ev.preventDefault();
  });

  window.addEventListener("keydown", (ev) => {
    const k = mapDomKey(ev);
    const m = domMods(ev);
    if ((m & 2) && (k === 15 || k === 16 || k === 17)) ev.preventDefault();
    if ((m & 2) && k === 2) ev.preventDefault(); // Ctrl+Enter -> Studio Compile & Run
    if ((m & 2) && !(m & 1) && (ev.key === "k" || ev.key === "K" || ev.key === "j" || ev.key === "J")) {
      ev.preventDefault();
    }
    if (k === 1) ev.preventDefault();
    const scratchPtr = wasm.iui_wasm_scratch_ptr();
    let tlen = 0;
    if (ev.key && ev.key.length === 1 && !(m & (2 | 4 | 8))) {
      const b = enc.encode(ev.key);
      new Uint8Array(mem.buffer, scratchPtr, b.length).set(b);
      tlen = b.length;
    }
    wasm.iui_wasm_key(k, m, 1, scratchPtr, tlen, performance.now());
    schedule();
  });
  window.addEventListener("keyup", (ev) => {
    wasm.iui_wasm_key(mapDomKey(ev), domMods(ev), 0, 0, 0, performance.now());
    schedule();
  });

  const pushHashToWasm = () => {
    if (!wasm.iui_wasm_on_hash_change) return;
    const h = window.location.hash || "#/";
    const hb = enc.encode(h);
    const n = Math.min(hb.length, 4095);
    const sp = wasm.iui_wasm_scratch_ptr();
    if (n > 0) new Uint8Array(mem.buffer, sp, n).set(hb.subarray(0, n));
    wasm.iui_wasm_on_hash_change(sp, n);
    schedule();
  };
  window.addEventListener("hashchange", pushHashToWasm);
  window.addEventListener("popstate", pushHashToWasm);

  schedule();
  window.__ignite = {
    renderer: renderer.name,
    wasm,
    frameCount,
    toggleTheme: () => { wasm.iui_wasm_toggle_theme(); schedule(); },
    setHash: (h) => { window.location.hash = h; pushHashToWasm(); },
  };
  return { renderer: renderer.name, wasm };
}
