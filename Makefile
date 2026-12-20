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
	$(BUILD_DIR)/iui_render_plan.o \
	$(BUILD_DIR)/iui_builder.o

WASM_CORE_CFLAGS := --target=wasm32 -std=c11 -Os -nostdlib -fno-builtin -ffreestanding \
                    -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes \
                    -Isrc/backends/wasm/wasm_libc -Iinclude -Iinclude/igniteui/core

.PHONY: all core core-musl core-wasm test-m1 bench-m1 check-m1 clean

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

# ── Staged for M2/M3 Upgrade (Wayland+Vulkan Post-FX, WASM WebGPU, Tools) ───
# Legacy v0.3.0 Clay snapshot is preserved at git tag `v0.3.0`.
# M2 wires src/backends/{wayland,vulkan,wasm}/* to the v1.0 iui_backend_vtable_t
# and iui_render_plan_t ABI. M3 upgrades tools/* and examples/*.

WL_PKGS := wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig libpng libwebpdecoder
WL_PROTO_DIR := $(shell $(PKG_CONF) --variable=pkgdatadir wayland-protocols 2>/dev/null)

$(SHADER_OUT)/%.spv.h: shaders/% | $(SHADER_OUT)
	$(GLSLC) -O -mfmt=c $< -o $@

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)
