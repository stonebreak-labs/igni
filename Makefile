CC              ?= gcc
PKG_CONF        ?= pkg-config
WAYLAND_SCANNER ?= wayland-scanner
GLSLC           ?= glslc
CLANG           ?= clang
MUSL_CC         ?= musl-gcc
WASM_LD         ?= $(shell command -v wasm-ld || { S=$$(rustc --print sysroot 2>/dev/null); [ -x "$$S/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld" ] && echo "$$S/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld -flavor wasm"; })
PREFIX          ?= /usr/local
VERSION         := 1.0.0

BUILD_DIR  := build
BIN_DIR    := bin
SHADER_OUT := $(BUILD_DIR)/shaders
PROTO_OUT  := $(BUILD_DIR)/protocols

OPT ?= -O2 -g
STRICT_C11 := -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes
CORE_CFLAGS := $(STRICT_C11) $(OPT) -fPIC -Iinclude -Iinclude/igniteui/core $(CFLAGS)

CORE_LIB      := $(BUILD_DIR)/libigniteui_core.a
WASM_CORE_OUT := $(BUILD_DIR)/igniteui_core.wasm
MUSL_CORE_OBJ := $(BUILD_DIR)/musl_core_unity.o
TEST_M1_BIN   := $(BIN_DIR)/test_m1_core
BENCH_M1_BIN  := $(BIN_DIR)/bench_m1_core

CORE_HEADERS := \
	include/igniteui/igniteui.h \
	include/igniteui/core/iui_types.h \
	include/igniteui/core/iui_theme.h \
	include/igniteui/core/iui_scene.h \
	include/igniteui/core/iui_signal.h \
	include/igniteui/core/iui_layout.h \
	include/igniteui/core/iui_event.h \
	include/igniteui/core/iui_anim.h \
	include/igniteui/core/iui_async.h \
	include/igniteui/core/iui_a11y.h \
	include/igniteui/core/iui_vector.h \
	include/igniteui/core/iui_render_plan.h \
	include/igniteui/core/iui_backend.h \
	include/igniteui/core/iui_builder.h

CORE_INTERNAL := src/core/iui_internal.h

CORE_SRCS := \
	src/core/iui_types.c \
	src/core/iui_theme.c \
	src/core/iui_scene.c \
	src/core/iui_signal.c \
	src/core/iui_layout.c \
	src/core/iui_event.c \
	src/core/iui_anim.c \
	src/core/iui_async.c \
	src/core/iui_a11y.c \
	src/core/iui_vector.c \
	src/core/iui_render_plan.c \
	src/core/iui_builder.c

CORE_OBJS := \
	$(BUILD_DIR)/iui_types.o \
	$(BUILD_DIR)/iui_theme.o \
	$(BUILD_DIR)/iui_scene.o \
	$(BUILD_DIR)/iui_signal.o \
	$(BUILD_DIR)/iui_layout.o \
	$(BUILD_DIR)/iui_event.o \
	$(BUILD_DIR)/iui_anim.o \
	$(BUILD_DIR)/iui_async.o \
	$(BUILD_DIR)/iui_a11y.o \
	$(BUILD_DIR)/iui_vector.o \
	$(BUILD_DIR)/iui_render_plan.o \
	$(BUILD_DIR)/iui_builder.o

WASM_CORE_CFLAGS := --target=wasm32 -std=c11 -Os -nostdlib -fno-builtin -ffreestanding \
                    -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes \
                    -Isrc/backends/wasm/wasm_libc -Iinclude -Iinclude/igniteui/core

.PHONY: all core core-musl core-wasm test-m1 bench-m1 check-m1 m2 test-m2 wasm-m2 clean

all: core

core: $(CORE_LIB)

$(BUILD_DIR) $(BIN_DIR) $(SHADER_OUT) $(PROTO_OUT):
	@mkdir -p $@

# ── M1: Pure ISO C11 DOD Retained Core (zero OS/POSIX/GPU/font/image/Clay) ──
$(BUILD_DIR)/%.o: src/core/%.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(BUILD_DIR)
	$(CC) $(CORE_CFLAGS) -c $< -o $@

$(CORE_LIB): $(CORE_OBJS) | $(BUILD_DIR)
	rm -f $@ && ar rcs $@ $(CORE_OBJS)

# ── M1: Static musl-gcc Single-TU Unity Build ───────────────────────────────
core-musl: $(MUSL_CORE_OBJ)

$(MUSL_CORE_OBJ): src/core/iui_core_unity.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BUILD_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -Iinclude -Iinclude/igniteui/core -c src/core/iui_core_unity.c -o $@
	@ls -lh $@

# ── M1: Freestanding wasm32 Core Build + Link (rust-lld / wasm-ld) ──────────
core-wasm: $(WASM_CORE_OUT)

$(WASM_CORE_OUT): src/core/iui_core_unity.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) \
                  src/backends/wasm/wasm_libc.c tests/wasm_core_smoke.c | $(BUILD_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -c src/backends/wasm/wasm_libc.c -o $(BUILD_DIR)/wasm_libc.o
	$(CLANG) $(WASM_CORE_CFLAGS) -c src/core/iui_core_unity.c -o $(BUILD_DIR)/wasm_core_unity.o
	$(CLANG) $(WASM_CORE_CFLAGS) -c tests/wasm_core_smoke.c -o $(BUILD_DIR)/wasm_core_smoke.o
	$(WASM_LD) --no-entry --export-dynamic --allow-undefined --gc-sections --strip-all \
		-z stack-size=1048576 --initial-memory=16777216 --max-memory=33554432 \
		$(BUILD_DIR)/wasm_libc.o $(BUILD_DIR)/wasm_core_unity.o $(BUILD_DIR)/wasm_core_smoke.o -o $@
	@ls -lh $@

# ── M1: Pure-C11 Unit Tests & 100k-Node Benchmark ───────────────────────────
$(TEST_M1_BIN): tests/test_m1_core.c $(CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igniteui/core $< $(CORE_LIB) -o $@ -lm

test-m1: $(TEST_M1_BIN)
	./$(TEST_M1_BIN)

$(BENCH_M1_BIN): tests/bench_m1_core.c $(CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 -D_POSIX_C_SOURCE=200809L -Iinclude -Iinclude/igniteui/core $< $(CORE_LIB) -o $@ -lm

bench-m1: $(BENCH_M1_BIN)
	./$(BENCH_M1_BIN)

check-m1:
	$(MAKE) clean
	$(MAKE) core CC=gcc
	$(MAKE) test-m1 CC=gcc
	$(MAKE) bench-m1 CC=gcc
	$(MAKE) clean
	$(MAKE) core CC=clang
	$(MAKE) test-m1 CC=clang
	$(MAKE) core-musl
	$(MAKE) core-wasm

# ── M2: Native Wayland + Vulkan Full Post-FX & Vector Backend ─────────────────
WL_PKGS := wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig libpng
WL_PROTO_DIR := $(shell $(PKG_CONF) --variable=pkgdatadir wayland-protocols 2>/dev/null)
WL_CFLAGS := $(shell $(PKG_CONF) --cflags $(WL_PKGS) 2>/dev/null)
WL_LIBS   := $(shell $(PKG_CONF) --libs $(WL_PKGS) 2>/dev/null) -lm

M2_SPV_HEADERS := \
	$(SHADER_OUT)/ui_sdf.vert.spv.h \
	$(SHADER_OUT)/ui_sdf.frag.spv.h \
	$(SHADER_OUT)/ui_vector.vert.spv.h \
	$(SHADER_OUT)/ui_vector.frag.spv.h \
	$(SHADER_OUT)/ui_blur.vert.spv.h \
	$(SHADER_OUT)/ui_blur.frag.spv.h

$(SHADER_OUT)/%.spv.h: shaders/% | $(SHADER_OUT)
	$(GLSLC) -O -mfmt=c $< -o $@

PROTO_HDRS := \
	$(PROTO_OUT)/xdg-shell-client-protocol.h \
	$(PROTO_OUT)/viewporter-client-protocol.h \
	$(PROTO_OUT)/fractional-scale-v1-client-protocol.h \
	$(PROTO_OUT)/cursor-shape-v1-client-protocol.h \
	$(PROTO_OUT)/tablet-unstable-v2-client-protocol.h \
	$(PROTO_OUT)/text-input-unstable-v3-client-protocol.h

PROTO_SRCS := \
	$(PROTO_OUT)/xdg-shell-protocol.c \
	$(PROTO_OUT)/viewporter-protocol.c \
	$(PROTO_OUT)/fractional-scale-v1-protocol.c \
	$(PROTO_OUT)/cursor-shape-v1-protocol.c \
	$(PROTO_OUT)/tablet-unstable-v2-protocol.c \
	$(PROTO_OUT)/text-input-unstable-v3-protocol.c

PROTO_OBJS := $(patsubst $(PROTO_OUT)/%.c,$(BUILD_DIR)/%.o,$(PROTO_SRCS))

$(PROTO_OUT)/xdg-shell-client-protocol.h: $(WL_PROTO_DIR)/stable/xdg-shell/xdg-shell.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/xdg-shell-protocol.c: $(WL_PROTO_DIR)/stable/xdg-shell/xdg-shell.xml | $(PROTO_OUT)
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

$(PROTO_OUT)/tablet-unstable-v2-client-protocol.h: $(WL_PROTO_DIR)/unstable/tablet/tablet-unstable-v2.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/tablet-unstable-v2-protocol.c: $(WL_PROTO_DIR)/unstable/tablet/tablet-unstable-v2.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(PROTO_OUT)/text-input-unstable-v3-client-protocol.h: $(WL_PROTO_DIR)/unstable/text-input/text-input-unstable-v3.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/text-input-unstable-v3-protocol.c: $(WL_PROTO_DIR)/unstable/text-input/text-input-unstable-v3.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(BUILD_DIR)/%-protocol.o: $(PROTO_OUT)/%-protocol.c $(PROTO_HDRS) | $(BUILD_DIR)
	$(CC) -std=c11 $(OPT) -fPIC -I$(PROTO_OUT) $(WL_CFLAGS) -c $< -o $@

NATIVE_CFLAGS := $(STRICT_C11) $(OPT) -fPIC -Iinclude -Iinclude/igniteui/core \
                 -Iinclude/igniteui/backends/vulkan -Iinclude/igniteui/backends/wayland \
                 -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS) $(CFLAGS)

$(BUILD_DIR)/iui_text_atlas.o: src/backends/vulkan/iui_text_atlas.c include/igniteui/backends/vulkan/iui_text_atlas.h $(CORE_HEADERS) | $(BUILD_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(BUILD_DIR)/iui_vk.o: src/backends/vulkan/iui_vk.c include/igniteui/backends/vulkan/iui_vk.h $(M2_SPV_HEADERS) $(CORE_HEADERS) | $(BUILD_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(BUILD_DIR)/iui_wayland.o: src/backends/wayland/iui_wayland.c include/igniteui/backends/wayland/iui_wayland.h $(PROTO_HDRS) $(CORE_HEADERS) | $(BUILD_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

NATIVE_LIB := $(BUILD_DIR)/libigniteui_native.a
NATIVE_OBJS := $(BUILD_DIR)/iui_text_atlas.o $(BUILD_DIR)/iui_vk.o $(BUILD_DIR)/iui_wayland.o $(PROTO_OBJS)

$(NATIVE_LIB): $(NATIVE_OBJS) | $(BUILD_DIR)
	rm -f $@ && ar rcs $@ $(NATIVE_OBJS)

M2_SHOWCASE_BIN := $(BIN_DIR)/ignite-m2-showcase
TEST_M2_BIN     := $(BIN_DIR)/test_m2_render

$(M2_SHOWCASE_BIN): examples/m2_showcase.c examples/m2_showcase_scene.h $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) examples/m2_showcase.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(TEST_M2_BIN): tests/test_m2_render.c examples/m2_showcase_scene.h $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) tests/test_m2_render.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

m2: $(M2_SHOWCASE_BIN)

test-m2: $(TEST_M2_BIN)
	./$(TEST_M2_BIN)

# ── M2: Freestanding wasm32 Showcase (WebGPU WGSL + WebGL2 GLSL ES 3.00) ────
WASM_M2_OUT := site/ignite_m2.wasm

wasm-m2: $(WASM_M2_OUT)
	@mkdir -p site/shaders/webgpu site/shaders/webgl2
	@cp -f shaders/webgpu/*.wgsl site/shaders/webgpu/
	@cp -f shaders/webgl2/*.vert shaders/webgl2/*.frag site/shaders/webgl2/
	@ls -lh $(WASM_M2_OUT)

$(WASM_M2_OUT): src/core/iui_core_unity.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) \
                src/backends/wasm/wasm_libc.c src/backends/wasm/iui_wasm.c \
                include/igniteui/backends/wasm/iui_wasm.h \
                examples/m2_showcase.c examples/m2_showcase_scene.h | $(BUILD_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -c src/backends/wasm/wasm_libc.c -o $(BUILD_DIR)/wasm_libc.o
	$(CLANG) $(WASM_CORE_CFLAGS) -c src/core/iui_core_unity.c -o $(BUILD_DIR)/wasm_core_unity.o
	$(CLANG) $(WASM_CORE_CFLAGS) -c src/backends/wasm/iui_wasm.c -o $(BUILD_DIR)/wasm_backend.o
	$(CLANG) $(WASM_CORE_CFLAGS) -c examples/m2_showcase.c -o $(BUILD_DIR)/wasm_m2_showcase.o
	$(WASM_LD) --no-entry --export-dynamic --allow-undefined --gc-sections --strip-all \
		-z stack-size=1048576 --initial-memory=25165824 --max-memory=67108864 \
		$(BUILD_DIR)/wasm_libc.o $(BUILD_DIR)/wasm_core_unity.o \
		$(BUILD_DIR)/wasm_backend.o $(BUILD_DIR)/wasm_m2_showcase.o -o $@

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)
