CC       ?= gcc
PKG_CONF ?= pkg-config
WAYLAND_SCANNER ?= wayland-scanner
GLSLC    ?= glslc
CLANG    ?= clang
WASM_LD  ?= $(shell command -v wasm-ld || { S=$$(rustc --print sysroot 2>/dev/null); [ -x "$$S/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld" ] && echo "$$S/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld -flavor wasm"; })
PREFIX   ?= /usr/local
VERSION  := 0.3.0

BUILD_DIR  := build
BIN_DIR    := bin
SHADER_OUT := $(BUILD_DIR)/shaders
PROTO_OUT  := $(BUILD_DIR)/protocols

OPT ?= -O2 -g
COMMON_WARN := -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -Wno-unused-parameter

CORE_CFLAGS := $(COMMON_WARN) $(OPT) -fPIC -Iinclude -Iinclude/igniteui/core $(CFLAGS)

WL_PKGS := wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig libpng libwebpdecoder
HOST_CFLAGS := $(COMMON_WARN) $(OPT) -D_POSIX_C_SOURCE=200809L -fPIC \
               -Iinclude -Iinclude/igniteui -Iinclude/igniteui/core \
               -Iinclude/igniteui/backends/wayland -Iinclude/igniteui/backends/vulkan \
               -I$(BUILD_DIR) -I$(PROTO_OUT) \
               $(shell $(PKG_CONF) --cflags $(WL_PKGS)) $(CFLAGS)
HOST_LIBS   := $(shell $(PKG_CONF) --libs $(WL_PKGS)) -ljpeg -lpthread -ldl -lm $(LDFLAGS)

WL_PROTO_DIR := $(shell $(PKG_CONF) --variable=pkgdatadir wayland-protocols)

CORE_LIB      := $(BUILD_DIR)/libigniteui_core.a
FULL_LIB      := $(BUILD_DIR)/libigniteui.a
PC_FILE       := $(BUILD_DIR)/igniteui.pc
LINT_BIN      := $(BIN_DIR)/ignite-ui-lint
VERIFY_BIN    := $(BIN_DIR)/ignite-ui-verify
SCHEMA_BIN    := $(BIN_DIR)/ignite-ui-schema
WORKBENCH_BIN := $(BIN_DIR)/ignite-ui-workbench
CTL_BIN       := $(BIN_DIR)/ignite-ui-ctl
HELLO_BIN     := $(BIN_DIR)/ignite-ui-hello
GALLERY_BIN   := $(BIN_DIR)/ignite-ui-gallery
DEMO_MOD_SO   := $(BUILD_DIR)/demo_mod.so
TEST_BIN      := $(BIN_DIR)/test_ignite_ui

CORE_HEADERS := \
	include/igniteui/igniteui.h \
	include/igniteui/core/clay.h \
	include/igniteui/core/iui_types.h \
	include/igniteui/core/iui_draw.h \
	include/igniteui/core/iui_theme.h \
	include/igniteui/core/iui_color.h \
	include/igniteui/core/iui_anim.h \
	include/igniteui/core/iui_input.h \
	include/igniteui/core/iui_clay.h \
	include/igniteui/core/iui_nav.h \
	include/igniteui/core/iui_state.h \
	include/igniteui/core/iui_tokens.h \
	include/igniteui/core/iui_widgets.h \
	include/igniteui/core/iui_containers.h \
	include/igniteui/core/iui_overlays.h \
	include/igniteui/core/iui_controls.h \
	include/igniteui/core/iui_data.h \
	include/igniteui/core/iui_layer3.h \
	include/igniteui/core/iui_audit.h \
	include/igniteui/core/iui_app.h \
	include/igniteui/core/iui_workbench.h

BACKEND_HEADERS := \
	include/igniteui/backends/wayland/iui_wayland.h \
	include/igniteui/backends/vulkan/iui_text_atlas.h \
	include/igniteui/backends/vulkan/iui_icon_atlas.h \
	include/igniteui/backends/vulkan/iui_image_cache.h \
	include/igniteui/backends/vulkan/iui_vk.h

ALL_HEADERS := $(CORE_HEADERS) $(BACKEND_HEADERS)

CORE_OBJS := \
	$(BUILD_DIR)/iui_theme.o \
	$(BUILD_DIR)/iui_color.o \
	$(BUILD_DIR)/iui_anim.o \
	$(BUILD_DIR)/iui_input.o \
	$(BUILD_DIR)/iui_clay.o \
	$(BUILD_DIR)/iui_nav.o \
	$(BUILD_DIR)/iui_state.o \
	$(BUILD_DIR)/iui_tokens.o \
	$(BUILD_DIR)/iui_widgets.o \
	$(BUILD_DIR)/iui_containers.o \
	$(BUILD_DIR)/iui_overlays.o \
	$(BUILD_DIR)/iui_controls.o \
	$(BUILD_DIR)/iui_data.o \
	$(BUILD_DIR)/iui_layer3.o \
	$(BUILD_DIR)/iui_audit.o \
	$(BUILD_DIR)/iui_app.o

UI_SHADER_HEADERS := \
	$(SHADER_OUT)/ui_sdf.vert.spv.h \
	$(SHADER_OUT)/ui_sdf.frag.spv.h \
	$(SHADER_OUT)/topo_flow.vert.spv.h \
	$(SHADER_OUT)/topo_flow.frag.spv.h

WL_PROTO_FILES := \
	$(PROTO_OUT)/xdg-shell-client-protocol.h \
	$(PROTO_OUT)/xdg-shell-protocol.c \
	$(PROTO_OUT)/wlr-layer-shell-unstable-v1-client-protocol.h \
	$(PROTO_OUT)/wlr-layer-shell-unstable-v1-protocol.c \
	$(PROTO_OUT)/viewporter-client-protocol.h \
	$(PROTO_OUT)/viewporter-protocol.c \
	$(PROTO_OUT)/fractional-scale-v1-client-protocol.h \
	$(PROTO_OUT)/fractional-scale-v1-protocol.c \
	$(PROTO_OUT)/cursor-shape-v1-client-protocol.h \
	$(PROTO_OUT)/cursor-shape-v1-protocol.c \
	$(PROTO_OUT)/text-input-unstable-v3-client-protocol.h \
	$(PROTO_OUT)/text-input-unstable-v3-protocol.c \
	$(PROTO_OUT)/tablet-v2-client-protocol.h \
	$(PROTO_OUT)/tablet-v2-protocol.c

BACKEND_OBJS := \
	$(BUILD_DIR)/iui_wayland.o \
	$(BUILD_DIR)/iui_app_wayland.o \
	$(BUILD_DIR)/iui_text_atlas.o \
	$(BUILD_DIR)/iui_icon_atlas.o \
	$(BUILD_DIR)/iui_image_cache.o \
	$(BUILD_DIR)/iui_vk.o \
	$(BUILD_DIR)/iui_proto_xdg.o \
	$(BUILD_DIR)/iui_proto_layer.o \
	$(BUILD_DIR)/iui_proto_vp.o \
	$(BUILD_DIR)/iui_proto_frac.o \
	$(BUILD_DIR)/iui_proto_cursor.o \
	$(BUILD_DIR)/iui_proto_text_input.o \
	$(BUILD_DIR)/iui_proto_tablet.o

.PHONY: all core tools examples wasm check install clean

all: $(CORE_LIB) $(FULL_LIB) $(PC_FILE) tools

core: $(CORE_LIB)

tools: $(LINT_BIN) $(VERIFY_BIN) $(SCHEMA_BIN) $(WORKBENCH_BIN) $(CTL_BIN)

examples: $(HELLO_BIN) $(GALLERY_BIN) $(DEMO_MOD_SO)

WASM_OUT := site/ignite_gallery.wasm
WASM_CFLAGS := --target=wasm32 -std=c11 -Os -nostdlib -fno-builtin -ffreestanding \
               -Wall -Wextra -Werror -Wshadow -Wno-unused-parameter -Wno-missing-field-initializers \
               -Isrc/backends/wasm/wasm_libc -Iinclude -Iinclude/igniteui/core

wasm: $(WASM_OUT)

$(WASM_OUT): src/core/iui_core_unity.c src/backends/wasm/wasm_libc.c src/backends/wasm/iui_wasm.c \
             examples/gallery/gallery_app.c examples/gallery/wasm_entry.c $(CORE_HEADERS) | $(BUILD_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found (install lld)"; exit 1; }
	$(CLANG) $(WASM_CFLAGS) -c src/backends/wasm/wasm_libc.c -o $(BUILD_DIR)/wasm_libc.o
	$(CLANG) $(WASM_CFLAGS) -c src/core/iui_core_unity.c -o $(BUILD_DIR)/wasm_core.o
	$(CLANG) $(WASM_CFLAGS) -c src/backends/wasm/iui_wasm.c -o $(BUILD_DIR)/wasm_be.o
	$(CLANG) $(WASM_CFLAGS) -c examples/gallery/gallery_app.c -o $(BUILD_DIR)/wasm_gallery.o
	$(CLANG) $(WASM_CFLAGS) -c examples/gallery/wasm_entry.c -o $(BUILD_DIR)/wasm_entry.o
	$(WASM_LD) --no-entry --export-dynamic --allow-undefined --gc-sections --strip-all \
		-z stack-size=1048576 --initial-memory=16777216 --max-memory=33554432 \
		$(BUILD_DIR)/wasm_libc.o $(BUILD_DIR)/wasm_core.o $(BUILD_DIR)/wasm_be.o \
		$(BUILD_DIR)/wasm_gallery.o $(BUILD_DIR)/wasm_entry.o -o $@
	@cp shaders/webgpu/ui_sdf.wgsl shaders/webgl2/ui_sdf.vert shaders/webgl2/ui_sdf.frag site/
	@ls -lh $@

$(BUILD_DIR) $(BIN_DIR) $(SHADER_OUT) $(PROTO_OUT):
	@mkdir -p $@

# ── Embedded SPIR-V UI shaders (pure glslc, zero Python) ────────────────────
$(SHADER_OUT)/%.spv.h: shaders/% | $(SHADER_OUT)
	$(GLSLC) -O -mfmt=c $< -o $@

# ── Wayland protocol bindings ───────────────────────────────────────────────
$(PROTO_OUT)/xdg-shell-client-protocol.h: $(WL_PROTO_DIR)/stable/xdg-shell/xdg-shell.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/xdg-shell-protocol.c: $(WL_PROTO_DIR)/stable/xdg-shell/xdg-shell.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(PROTO_OUT)/wlr-layer-shell-unstable-v1-client-protocol.h: protocols/wlr-layer-shell-unstable-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/wlr-layer-shell-unstable-v1-protocol.c: protocols/wlr-layer-shell-unstable-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(PROTO_OUT)/viewporter-client-protocol.h: $(WL_PROTO_DIR)/stable/viewporter/viewporter.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/viewporter-protocol.c: $(WL_PROTO_DIR)/stable/viewporter/viewporter.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(PROTO_OUT)/fractional-scale-v1-client-protocol.h: $(WL_PROTO_DIR)/staging/fractional-scale/fractional-scale-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/fractional-scale-v1-protocol.c: $(WL_PROTO_DIR)/staging/fractional-scale/fractional-scale-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(PROTO_OUT)/cursor-shape-v1-client-protocol.h: $(WL_PROTO_DIR)/staging/cursor-shape/cursor-shape-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/cursor-shape-v1-protocol.c: $(WL_PROTO_DIR)/staging/cursor-shape/cursor-shape-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(PROTO_OUT)/text-input-unstable-v3-client-protocol.h: $(WL_PROTO_DIR)/unstable/text-input/text-input-unstable-v3.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/text-input-unstable-v3-protocol.c: $(WL_PROTO_DIR)/unstable/text-input/text-input-unstable-v3.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(PROTO_OUT)/tablet-v2-client-protocol.h: $(WL_PROTO_DIR)/stable/tablet/tablet-v2.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/tablet-v2-protocol.c: $(WL_PROTO_DIR)/stable/tablet/tablet-v2.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

# ── Pure ISO C11 Core (zero OS/GPU/font/image headers) ──────────────────────
$(BUILD_DIR)/%.o: src/core/%.c $(CORE_HEADERS) | $(BUILD_DIR)
	$(CC) $(CORE_CFLAGS) -c $< -o $@

# ── Wayland + Vulkan Backends ───────────────────────────────────────────────
$(BUILD_DIR)/iui_wayland.o: src/backends/wayland/iui_wayland.c $(ALL_HEADERS) $(WL_PROTO_FILES) | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@

$(BUILD_DIR)/iui_app_wayland.o: src/backends/wayland/iui_app_wayland.c $(ALL_HEADERS) $(WL_PROTO_FILES) | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@

$(BUILD_DIR)/iui_text_atlas.o: src/backends/vulkan/iui_text_atlas.c $(ALL_HEADERS) | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@

$(BUILD_DIR)/iui_icon_atlas.o: src/backends/vulkan/iui_icon_atlas.c $(ALL_HEADERS) | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@

$(BUILD_DIR)/iui_image_cache.o: src/backends/vulkan/iui_image_cache.c $(ALL_HEADERS) | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@

$(BUILD_DIR)/iui_vk.o: src/backends/vulkan/iui_vk.c $(ALL_HEADERS) $(UI_SHADER_HEADERS) | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@

$(BUILD_DIR)/iui_proto_xdg.o: $(PROTO_OUT)/xdg-shell-protocol.c | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@
$(BUILD_DIR)/iui_proto_layer.o: $(PROTO_OUT)/wlr-layer-shell-unstable-v1-protocol.c | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@
$(BUILD_DIR)/iui_proto_vp.o: $(PROTO_OUT)/viewporter-protocol.c | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@
$(BUILD_DIR)/iui_proto_frac.o: $(PROTO_OUT)/fractional-scale-v1-protocol.c | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@
$(BUILD_DIR)/iui_proto_cursor.o: $(PROTO_OUT)/cursor-shape-v1-protocol.c | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@
$(BUILD_DIR)/iui_proto_text_input.o: $(PROTO_OUT)/text-input-unstable-v3-protocol.c | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@
$(BUILD_DIR)/iui_proto_tablet.o: $(PROTO_OUT)/tablet-v2-protocol.c | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) -c $< -o $@

# ── Static archives & pkg-config ────────────────────────────────────────────
$(CORE_LIB): $(CORE_OBJS) | $(BUILD_DIR)
	rm -f $@ && ar rcs $@ $(CORE_OBJS)

$(FULL_LIB): $(CORE_OBJS) $(BACKEND_OBJS) | $(BUILD_DIR)
	rm -f $@ && ar rcs $@ $(CORE_OBJS) $(BACKEND_OBJS)

$(PC_FILE): Makefile | $(BUILD_DIR)
	@printf '%s\n' \
		'prefix=$(PREFIX)' \
		'exec_prefix=$${prefix}' \
		'libdir=$${exec_prefix}/lib' \
		'includedir=$${prefix}/include' \
		'' \
		'Name: igniteui' \
		'Description: Ignite UI — Cross-Platform Pure C11 Clay + SDF UI Framework' \
		'Version: $(VERSION)' \
		'Requires.private: $(WL_PKGS)' \
		'Libs: -L$${libdir} -ligniteui -ljpeg -lpthread -ldl -lm' \
		'Cflags: -I$${includedir} -I$${includedir}/igniteui -I$${includedir}/igniteui/core' \
		> $@

# ── Pure-C11 Design-System CLI Tools ────────────────────────────────────────
$(LINT_BIN): tools/ignite_ui_lint.c | $(BIN_DIR)
	$(CC) $(COMMON_WARN) $(OPT) -D_POSIX_C_SOURCE=200809L $< -o $@ -lm

$(VERIFY_BIN): tools/ignite_ui_verify.c | $(BIN_DIR)
	$(CC) $(COMMON_WARN) $(OPT) -D_POSIX_C_SOURCE=200809L $< -o $@

$(SCHEMA_BIN): tools/ignite_ui_schema.c | $(BIN_DIR)
	$(CC) $(COMMON_WARN) $(OPT) $< -o $@

$(CTL_BIN): tools/ignite_ui_ctl.c | $(BIN_DIR)
	$(CC) $(COMMON_WARN) $(OPT) -D_POSIX_C_SOURCE=200809L $< -o $@ -lpng

$(WORKBENCH_BIN): tools/ignite_ui_workbench.c $(FULL_LIB) $(ALL_HEADERS) | $(BIN_DIR)
	$(CC) $(HOST_CFLAGS) -rdynamic tools/ignite_ui_workbench.c \
		-Wl,--whole-archive $(FULL_LIB) -Wl,--no-whole-archive -o $@ $(HOST_LIBS)

$(DEMO_MOD_SO): examples/workbench_demo/demo_mod.c $(ALL_HEADERS) | $(BUILD_DIR)
	$(CC) $(COMMON_WARN) $(OPT) -fPIC -shared -Iinclude $< -o $@ -lm

$(HELLO_BIN): examples/hello_app/main.c $(FULL_LIB) $(ALL_HEADERS) | $(BIN_DIR)
	$(CC) $(HOST_CFLAGS) examples/hello_app/main.c $(FULL_LIB) -o $@ $(HOST_LIBS)

$(GALLERY_BIN): examples/gallery/main.c examples/gallery/gallery_app.c examples/gallery/gallery_app.h $(FULL_LIB) $(ALL_HEADERS) | $(BIN_DIR)
	$(CC) $(HOST_CFLAGS) examples/gallery/main.c examples/gallery/gallery_app.c $(FULL_LIB) -o $@ $(HOST_LIBS)

$(TEST_BIN): tests/test_ignite_ui.c $(FULL_LIB) $(ALL_HEADERS) | $(BIN_DIR)
	$(CC) $(HOST_CFLAGS) tests/test_ignite_ui.c $(FULL_LIB) -o $@ $(HOST_LIBS)

check: all examples wasm $(TEST_BIN)
	./$(LINT_BIN) src/core/iui_*.c examples/hello_app/main.c examples/gallery/gallery_app.c examples/workbench_demo/demo_mod.c
	@if command -v musl-gcc >/dev/null 2>&1; then \
		musl-gcc $(COMMON_WARN) -O2 -Iinclude/igniteui/core -c src/core/iui_core_unity.c -o $(BUILD_DIR)/musl_core_unity.o && \
		echo "musl-gcc core unity: PASS"; \
	fi
	./$(TEST_BIN)
	./$(VERIFY_BIN) --quiet --bin ./$(GALLERY_BIN) --view "gallery:" \
		--viewports 310x620,450x540,760x620,1040x700,1280x760 --fonts 12,16,20 --themes dark,light --out-dir /tmp/iui_check_gal
	./$(VERIFY_BIN) --quiet --bin ./$(HELLO_BIN) --view "hello:" \
		--viewports 310x420,560x420,960x640 --fonts 12,16,20 --themes dark,light --out-dir /tmp/iui_check_hello

install: all
	install -Dm644 include/igniteui/igniteui.h "$(DESTDIR)$(PREFIX)/include/igniteui/igniteui.h"
	for h in include/igniteui/core/*.h; do install -Dm644 "$$h" "$(DESTDIR)$(PREFIX)/include/igniteui/core/$$(basename "$$h")"; done
	for h in include/igniteui/backends/wayland/*.h; do install -Dm644 "$$h" "$(DESTDIR)$(PREFIX)/include/igniteui/backends/wayland/$$(basename "$$h")"; done
	for h in include/igniteui/backends/vulkan/*.h; do install -Dm644 "$$h" "$(DESTDIR)$(PREFIX)/include/igniteui/backends/vulkan/$$(basename "$$h")"; done
	install -Dm644 $(CORE_LIB) "$(DESTDIR)$(PREFIX)/lib/libigniteui_core.a"
	install -Dm644 $(FULL_LIB) "$(DESTDIR)$(PREFIX)/lib/libigniteui.a"
	install -Dm644 $(PC_FILE) "$(DESTDIR)$(PREFIX)/lib/pkgconfig/igniteui.pc"
	install -Dm755 $(LINT_BIN) "$(DESTDIR)$(PREFIX)/bin/ignite-ui-lint"
	install -Dm755 $(VERIFY_BIN) "$(DESTDIR)$(PREFIX)/bin/ignite-ui-verify"
	install -Dm755 $(SCHEMA_BIN) "$(DESTDIR)$(PREFIX)/bin/ignite-ui-schema"
	install -Dm755 $(WORKBENCH_BIN) "$(DESTDIR)$(PREFIX)/bin/ignite-ui-workbench"
	install -Dm755 $(CTL_BIN) "$(DESTDIR)$(PREFIX)/bin/ignite-ui-ctl"

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)
