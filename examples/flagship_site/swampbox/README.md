# Swampbox Verbatim UI Showcase

The UI modules in this directory (`swampbox_{client,signals,ui,drawers,library,menus,offline,palette,settings,viz_shader}.{h,c}`) are verbatim copies from `../ogreland/src/shell/plugins/swampbox/`, wired to `site_swampbox_mock.h` + `site_swampbox_catalog.h` (pure ISO C11 in-memory backend + procedural GPU artwork) so the full native desktop music player runs unchanged in both Vulkan and browser WASM.

Quick resync from Ogreland:
```bash
cp ../ogreland/src/shell/plugins/swampbox/swampbox_{client.h,signals.h,ui.h,drawers.h,library.h,menus.h,offline.h,palette.h,settings.h,viz_shader.h} examples/flagship_site/swampbox/ && cp ../ogreland/src/shell/plugins/swampbox/swampbox_ui.c examples/flagship_site/swampbox/swampbox_ui_impl.h
```
