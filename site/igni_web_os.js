// Igni — Lazy Optional Browser OS Plumbing Module
// Dynamically imported by site/igni_host.js ONLY when an app invokes File Open/Save dialogs,
// Desktop Notifications, external File Drop, or browser Print / Reader Mode.
// 100% generic across every Igni app; zero app-specific logic.

function deliverDialogResult(reqId, cancelled, payloadText, getWasm, getMem, enc, schedule) {
  const wasm = getWasm();
  const mem = getMem();
  if (!wasm || !mem || !wasm.ig_wasm_on_file_dialog) return;
  if (cancelled || !payloadText) {
    wasm.ig_wasm_on_file_dialog(reqId >>> 0, 1, 0, 0);
    schedule();
    return;
  }
  const bytes = enc.encode(payloadText);
  const ptr = wasm.ig_wasm_os_alloc ? wasm.ig_wasm_os_alloc(bytes.length) : 0;
  if (!ptr) {
    wasm.ig_wasm_on_file_dialog(reqId >>> 0, 1, 0, 0);
  } else {
    new Uint8Array(mem.buffer, ptr, bytes.length).set(bytes);
    wasm.ig_wasm_on_file_dialog(reqId >>> 0, 0, ptr, bytes.length);
  }
  schedule();
}

export function openFileDialog({ reqId, accept, multi, directories, getWasm, getMem, enc, schedule }) {
  try {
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
      const joined = (!cancelled && names && names.length > 0) ? names.join("\n") : "";
      deliverDialogResult(reqId, cancelled || !joined, joined, getWasm, getMem, enc, schedule);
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
    deliverDialogResult(reqId, true, "", getWasm, getMem, enc, schedule);
    return 0;
  }
}

export function saveFileDialog({ reqId, suggested, getWasm, getMem, enc, schedule }) {
  try {
    const targetName = suggested || "untitled.txt";
    if (typeof window.showSaveFilePicker === "function") {
      window.showSaveFilePicker({ suggestedName: targetName })
        .then((handle) => {
          const chosen = (handle && handle.name) ? handle.name : targetName;
          deliverDialogResult(reqId, false, chosen, getWasm, getMem, enc, schedule);
        })
        .catch(() => {
          deliverDialogResult(reqId, true, "", getWasm, getMem, enc, schedule);
        });
      return 1;
    }
    const blob = new Blob([], { type: "application/octet-stream" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = targetName;
    a.style.display = "none";
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
    setTimeout(() => deliverDialogResult(reqId, false, targetName, getWasm, getMem, enc, schedule), 0);
    return 1;
  } catch {
    deliverDialogResult(reqId, true, "", getWasm, getMem, enc, schedule);
    return 0;
  }
}

export function sendDesktopNotification({ title, body, tag }) {
  try {
    if (typeof window.Notification !== "function" || !title) return 0;
    const opts = {};
    if (body) opts.body = body;
    if (tag) opts.tag = tag;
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
}

export function dispatchFileDrop({ x, y, names, timeMs, getWasm, getMem, enc, schedule }) {
  const wasm = getWasm();
  const mem = getMem();
  if (!wasm || !mem || !wasm.ig_wasm_file_drop || !names) return;
  const bytes = enc.encode(names);
  const ptr = wasm.ig_wasm_os_alloc ? wasm.ig_wasm_os_alloc(bytes.length) : 0;
  if (!ptr) return;
  new Uint8Array(mem.buffer, ptr, bytes.length).set(bytes);
  wasm.ig_wasm_file_drop(x, y, ptr, bytes.length, timeMs);
  schedule();
}

export function syncPrintMode({ active, a11yRoot }) {
  if (!a11yRoot) return;
  if (active) {
    a11yRoot.setAttribute("data-ig-print", "1");
  } else {
    a11yRoot.removeAttribute("data-ig-print");
  }
}
