ifeq ($(origin CC),default)
CC              := gcc
endif
PKG_CONF        ?= pkg-config
WAYLAND_SCANNER ?= wayland-scanner
GLSLC           ?= glslc
CLANG           ?= clang
MUSL_CC         ?= musl-gcc
WASM_LD         ?= $(shell command -v wasm-ld || { S=$$(rustc --print sysroot 2>/dev/null); [ -x "$$S/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld" ] && echo "$$S/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld -flavor wasm"; })
PREFIX          ?= /usr/local
DESTDIR         ?=
VERSION         := $(shell awk '/define IGNI_VERSION_MAJOR/{M=$$3}/define IGNI_VERSION_MINOR/{m=$$3}/define IGNI_VERSION_PATCH/{p=$$3}END{printf "%s.%s.%s",M,m,p}' include/igni/core/ig_version.h)

BUILD_DIR  := build
BIN_DIR    := bin
GCC_DIR    := $(BUILD_DIR)/gcc
CLANG_DIR  := $(BUILD_DIR)/clang
MUSL_DIR   := $(BUILD_DIR)/musl
ASAN_DIR   := $(BUILD_DIR)/asan
WASM_DIR     := $(BUILD_DIR)/wasm
WASM_SDK_DIR := $(WASM_DIR)/sdk
SHADER_OUT   := $(BUILD_DIR)/shaders
PROTO_OUT  := $(BUILD_DIR)/protocols

# Per-toolchain object dir for $(CC) so gcc / clang / musl / asan / wasm NEVER clobber each other
CC_TAG       := $(notdir $(CC))
CORE_OBJ_DIR := $(BUILD_DIR)/$(CC_TAG)

OPT ?= -O2 -g
STRICT_C11 := -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes
CORE_CFLAGS := $(STRICT_C11) $(OPT) -fPIC -Iinclude -Iinclude/igni/core $(CFLAGS)
ASAN_CFLAGS := $(STRICT_C11) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
               -Iinclude -Iinclude/igni/core

CORE_LIB       := $(BUILD_DIR)/libigni_core.a
GCC_CORE_LIB   := $(GCC_DIR)/libigni_core.a
CLANG_CORE_LIB := $(CLANG_DIR)/libigni_core.a
MUSL_CORE_OBJ  := $(MUSL_DIR)/musl_core_unity.o
ASAN_CORE_OBJ  := $(ASAN_DIR)/asan_core_unity.o
WASM_CORE_OUT  := $(BUILD_DIR)/igni_core.wasm
WASM_CORE_MAX_BYTES := 81920

TEST_M1_BIN    := $(BIN_DIR)/test_m1_core
TEST_M1_CLANG  := $(BIN_DIR)/test_m1_core_clang
TEST_M1_MUSL   := $(BIN_DIR)/test_m1_core_musl
TEST_M1_ASAN   := $(BIN_DIR)/test_m1_core_asan
TEST_WASM_ALLOC_BIN  := $(BIN_DIR)/test_wasm_alloc
TEST_WASM_ALLOC_ASAN := $(BIN_DIR)/test_wasm_alloc_asan
TEST_IMAGES_BIN      := $(BIN_DIR)/test_images
TEST_IMAGES_CLANG    := $(BIN_DIR)/test_images_clang
TEST_IMAGES_MUSL     := $(BIN_DIR)/test_images_musl
TEST_IMAGES_ASAN     := $(BIN_DIR)/test_images_asan
TEST_IMAGES_VK_BIN   := $(BIN_DIR)/test_images_vk
TEST_DG_BIN          := $(BIN_DIR)/test_datagrid_async
TEST_DG_CLANG        := $(BIN_DIR)/test_datagrid_async_clang
TEST_DG_MUSL         := $(BIN_DIR)/test_datagrid_async_musl
TEST_DG_ASAN         := $(BIN_DIR)/test_datagrid_async_asan
TEST_W4_BIN          := $(BIN_DIR)/test_widgets_v4
TEST_W4_CLANG        := $(BIN_DIR)/test_widgets_v4_clang
TEST_W4_MUSL         := $(BIN_DIR)/test_widgets_v4_musl
TEST_W4_ASAN         := $(BIN_DIR)/test_widgets_v4_asan
BENCH_M1_BIN         := $(BIN_DIR)/bench_m1_core

CORE_HEADERS := \
	include/igni/igni.h \
	include/igni/short.h \
	include/igni/core/ig_version.h \
	include/igni/core/ig_types.h \
	include/igni/core/ig_theme.h \
	include/igni/core/ig_scene.h \
	include/igni/core/ig_signal.h \
	include/igni/core/ig_layout.h \
	include/igni/core/ig_event.h \
	include/igni/core/ig_anim.h \
	include/igni/core/ig_async.h \
	include/igni/core/ig_a11y.h \
	include/igni/core/ig_vector.h \
	include/igni/core/ig_image.h \
	include/igni/core/ig_temporal.h \
	include/igni/core/ig_render_plan.h \
	include/igni/core/ig_os.h \
	include/igni/core/ig_backend.h \
	include/igni/core/ig_builder.h \
	include/igni/core/ig_doc.h \
	include/igni/core/ig_shader.h \
	include/igni/core/ig_shader_transpile.h \
	include/igni/core/ig_components.h \
	include/igni/core/ig_datagrid.h \
	include/igni/core/ig_resource.h \
	include/igni/core/ig_widgets_v4.h \
	include/igni/core/ig_find.h \
	include/igni/core/ig_router.h \
	include/igni/core/ig_trace.h \
	include/igni/core/ig_app.h \
	include/igni/core/ig_workbench.h

CORE_INTERNAL := src/core/ig_internal.h

CORE_SRCS := \
	src/core/ig_types.c \
	src/core/ig_theme.c \
	src/core/ig_scene.c \
	src/core/ig_signal.c \
	src/core/ig_layout.c \
	src/core/ig_event.c \
	src/core/ig_anim.c \
	src/core/ig_async.c \
	src/core/ig_a11y.c \
	src/core/ig_vector.c \
	src/core/ig_image.c \
	src/core/ig_temporal.c \
	src/core/ig_render_plan.c \
	src/core/ig_builder.c \
	src/core/ig_doc.c \
	src/core/ig_shader.c \
	src/core/ig_shader_transpile.c \
	src/core/ig_components.c \
	src/core/ig_datagrid.c \
	src/core/ig_resource.c \
	src/core/ig_widgets_v4.c \
	src/core/ig_find.c \
	src/core/ig_shader_playground.c \
	src/core/ig_router.c \
	src/core/ig_trace.c \
	src/core/ig_os.c

CORE_BASES      := $(notdir $(CORE_SRCS:.c=.o))
CORE_OBJS       := $(addprefix $(CORE_OBJ_DIR)/,$(CORE_BASES))
GCC_CORE_OBJS   := $(addprefix $(GCC_DIR)/,$(CORE_BASES))
CLANG_CORE_OBJS := $(addprefix $(CLANG_DIR)/,$(CORE_BASES))

WASM_SDK_CFLAGS  := --target=wasm32 -std=c11 -Oz -ffunction-sections -fdata-sections \
                    -fmerge-all-constants -nostdlib -fno-builtin -ffreestanding \
                    -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes \
                    -Isrc/backends/wasm/wasm_libc -Iinclude -Iinclude/igni/core
WASM_CORE_CFLAGS := $(WASM_SDK_CFLAGS) -flto
WASM_OPT_LDFLAGS := --no-entry --allow-undefined --gc-sections --strip-all \
                    --compress-relocations --merge-data-segments -O2 --lto-O2
WASM_OPT_FLAGS   := -Oz --enable-bulk-memory --enable-sign-ext --enable-nontrapping-float-to-int \
                    --enable-mutable-globals --enable-multivalue --enable-reference-types

.PHONY: all core core-musl core-wasm tools musl-tools tools-musl bench-tools \
        update-api-docs update-benchmarks update-benchmarks-ci examples release flagship-mod \
        wasm wasm-hello wasm-m2 wasm-m3 wasm-site wasm-sdk-objs studio-sdk workbench-wasm-obj \
        test-m1 bench-m1 check-m1 check-fast check-explore \
        check-explore-hello check-explore-notes check-explore-sysmon check-explore-site \
        m2 test-m2 test-wayland-layer test-m3 test-m3-unit test-m3-journeys test-find test-os-plumbing test-images test-browser-polish test-datagrid-async test-widgets-v4 test-workbench-shared \
        test-m4 test-m10 test-build-transforms test-igni-check test-igni-index pkgconfig install check clean clean-core

all: core tools examples $(FULL_LIB) pkgconfig

core: $(CORE_LIB)

$(BUILD_DIR) $(BIN_DIR) $(GCC_DIR) $(CLANG_DIR) $(MUSL_DIR) $(ASAN_DIR) $(WASM_DIR) $(WASM_SDK_DIR) $(SHADER_OUT) $(PROTO_OUT):
	@mkdir -p $@

# ── M1: Pure ISO C11 DOD Retained Core (per-toolchain isolated object dirs) ─
$(GCC_DIR)/%.o: src/core/%.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(GCC_DIR)
	gcc $(CORE_CFLAGS) -c $< -o $@

$(GCC_CORE_LIB): $(GCC_CORE_OBJS) | $(GCC_DIR)
	rm -f $@ && ar rcs $@ $(GCC_CORE_OBJS)

$(CLANG_DIR)/%.o: src/core/%.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(CLANG_DIR)
	$(CLANG) $(CORE_CFLAGS) -c $< -o $@

$(CLANG_CORE_LIB): $(CLANG_CORE_OBJS) | $(CLANG_DIR)
	rm -f $@ && ar rcs $@ $(CLANG_CORE_OBJS)

# Support arbitrary custom CC (e.g. CC=cc) seamlessly if different from gcc/clang
ifneq ($(filter-out gcc clang,$(CC_TAG)),)
$(CORE_OBJ_DIR):
	@mkdir -p $@
$(CORE_OBJ_DIR)/%.o: src/core/%.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(CORE_OBJ_DIR)
	$(CC) $(CORE_CFLAGS) -c $< -o $@
$(CORE_OBJ_DIR)/libigni_core.a: $(CORE_OBJS) | $(CORE_OBJ_DIR)
	rm -f $@ && ar rcs $@ $(CORE_OBJS)
endif

$(CORE_LIB): $(CORE_OBJ_DIR)/libigni_core.a | $(BUILD_DIR)
	cp -f $< $@

# ── M1: Static musl-gcc Single-TU Unity Build ───────────────────────────────
core-musl: $(MUSL_CORE_OBJ)

$(MUSL_CORE_OBJ): src/core/ig_core_unity.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(MUSL_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -Iinclude -Iinclude/igni/core -c src/core/ig_core_unity.c -o $@
	@ls -lh $@

# ── M1: Clang ASan+UBSan+LSan Core Unity Object (shared by ASan test suites) ──
$(ASAN_CORE_OBJ): src/core/ig_core_unity.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(ASAN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -c src/core/ig_core_unity.c -o $@

# ── M1: Freestanding wasm32 Core Build + Link + 90 KB Size Budget ───────────
core-wasm: $(WASM_CORE_OUT)

$(WASM_DIR)/wasm_libc.o: src/backends/wasm/wasm_libc.c | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -c $< -o $@

$(WASM_DIR)/wasm_core_full.o: src/core/ig_core_unity.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -c $< -o $@

$(WASM_DIR)/wasm_core_unity.o: src/backends/wasm/wasm_core_base.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_os.o: src/backends/wasm/ig_wasm_os.c src/core/ig_os.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_temporal.o: src/backends/wasm/ig_wasm_temporal.c src/core/ig_temporal.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_widgets_v4.o: src/core/ig_widgets_v4.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/libigni_wasm_os.a: $(WASM_DIR)/wasm_os.o $(WASM_DIR)/wasm_temporal.o $(WASM_DIR)/wasm_widgets_v4.o | $(WASM_DIR)
	rm -f $@ && ar rcs $@ $^

$(WASM_DIR)/wasm_backend.o: src/backends/wasm/ig_wasm.c include/igni/backends/wasm/ig_wasm.h $(CORE_HEADERS) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -c $< -o $@

# Dedicated ABI-stable non-LTO wasm32 relocatable objects for `make install` SDK tarballs
# (true WebAssembly binary modules, NOT LLVM-version-locked IR bitcode)
WASM_SDK_OBJS := $(WASM_SDK_DIR)/wasm_libc.o $(WASM_SDK_DIR)/wasm_core_unity.o $(WASM_SDK_DIR)/wasm_backend.o $(WASM_SDK_DIR)/libigni_wasm_os.a $(WASM_SDK_DIR)/wasm_image_load.o

wasm-sdk-objs: $(WASM_SDK_OBJS)

$(WASM_SDK_DIR)/wasm_libc.o: src/backends/wasm/wasm_libc.c | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -c $< -o $@

$(WASM_SDK_DIR)/wasm_core_unity.o: src/backends/wasm/wasm_core_base.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_os.o: src/backends/wasm/ig_wasm_os.c src/core/ig_os.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_temporal.o: src/backends/wasm/ig_wasm_temporal.c src/core/ig_temporal.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_widgets_v4.o: src/core/ig_widgets_v4.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/libigni_wasm_os.a: $(WASM_SDK_DIR)/wasm_os.o $(WASM_SDK_DIR)/wasm_temporal.o $(WASM_SDK_DIR)/wasm_widgets_v4.o | $(WASM_SDK_DIR)
	rm -f $@ && ar rcs $@ $^

$(WASM_SDK_DIR)/wasm_backend.o: src/backends/wasm/ig_wasm.c include/igni/backends/wasm/ig_wasm.h $(CORE_HEADERS) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -c $< -o $@

$(WASM_SDK_DIR)/wasm_image_load.o: src/backends/ig_image_load.c include/igni/backends/ig_image_load.h $(CORE_HEADERS) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -c $< -o $@

$(WASM_CORE_OUT): $(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_full.o tests/wasm_core_smoke.c | $(WASM_DIR) $(BUILD_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -c tests/wasm_core_smoke.c -o $(WASM_DIR)/wasm_core_smoke.o
	$(WASM_LD) $(WASM_OPT_LDFLAGS) \
		-z stack-size=1048576 --initial-memory=16777216 --max-memory=33554432 \
		$(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_full.o $(WASM_DIR)/wasm_core_smoke.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi
	@SZ=$$(stat -c%s $@); echo "core-wasm size: $$SZ bytes (budget <= $(WASM_CORE_MAX_BYTES) bytes)"; \
		test $$SZ -le $(WASM_CORE_MAX_BYTES) || { echo "FAIL: $@ exceeds 80 KB budget ($$SZ > $(WASM_CORE_MAX_BYTES))"; exit 1; }

# ── M1: Pure-C11 Unit Tests & 100k-Node TigerStyle Budget Benchmark ─────────
$(TEST_M1_BIN): tests/test_m1_core.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_M1_CLANG): tests/test_m1_core.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_M1_MUSL): tests/test_m1_core.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_M1_ASAN): tests/test_m1_core.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-m1: $(TEST_M1_BIN)
	./$(TEST_M1_BIN)

$(BENCH_M1_BIN): tests/bench_m1_core.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) -O2 -D_POSIX_C_SOURCE=200809L -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

bench-m1: $(BENCH_M1_BIN)
	./$(BENCH_M1_BIN) --check-budgets

$(TEST_WASM_ALLOC_BIN): tests/test_wasm_alloc.c src/backends/wasm/wasm_libc.c | $(BIN_DIR)
	gcc $(STRICT_C11) -O2 tests/test_wasm_alloc.c -o $@

$(TEST_WASM_ALLOC_ASAN): tests/test_wasm_alloc.c src/backends/wasm/wasm_libc.c | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) tests/test_wasm_alloc.c -o $@

check-m1: $(TEST_M1_BIN) $(TEST_M1_CLANG) $(TEST_M1_MUSL) $(TEST_M1_ASAN) $(TEST_WASM_ALLOC_BIN) $(TEST_WASM_ALLOC_ASAN) $(BENCH_M1_BIN) $(WASM_CORE_OUT)
	./$(TEST_M1_BIN)
	./$(TEST_WASM_ALLOC_BIN)
	./$(BENCH_M1_BIN) --check-budgets
	./$(TEST_M1_CLANG)
	./$(TEST_M1_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_M1_ASAN)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_WASM_ALLOC_ASAN)

# ── M2: Native Wayland + Vulkan Full Post-FX & Vector Backend ─────────────────
# Optional image decoder libs (JPEG / WebP) detected dynamically via pkg-config;
# libpng16 is already in WL_PKGS and always enabled for native builds.
IMG_LOAD_OPT_CFLAGS := \
	$(if $(shell $(PKG_CONF) --exists libjpeg 2>/dev/null && echo 1),-DIG_IMAGE_HAS_JPEG $(shell $(PKG_CONF) --cflags libjpeg 2>/dev/null),) \
	$(if $(shell $(PKG_CONF) --exists libwebp 2>/dev/null && echo 1),-DIG_IMAGE_HAS_WEBP $(shell $(PKG_CONF) --cflags libwebp 2>/dev/null),)
IMG_LOAD_OPT_LIBS := \
	$(if $(shell $(PKG_CONF) --exists libjpeg 2>/dev/null && echo 1),$(shell $(PKG_CONF) --libs libjpeg 2>/dev/null),) \
	$(if $(shell $(PKG_CONF) --exists libwebp 2>/dev/null && echo 1),$(shell $(PKG_CONF) --libs libwebp 2>/dev/null),)

WL_PKGS        := wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig libpng
WL_PKGS_NO_PNG := wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig
WL_PROTO_DIR   := $(shell $(PKG_CONF) --variable=pkgdatadir wayland-protocols 2>/dev/null)
WL_CFLAGS      := $(shell $(PKG_CONF) --cflags $(WL_PKGS) 2>/dev/null)
WL_LIBS        := $(shell $(PKG_CONF) --libs $(WL_PKGS) 2>/dev/null) $(IMG_LOAD_OPT_LIBS) -lm -ldl
WL_NO_PNG_CFLAGS := $(shell $(PKG_CONF) --cflags $(WL_PKGS_NO_PNG) 2>/dev/null)
WL_NO_PNG_LIBS   := $(shell $(PKG_CONF) --libs $(WL_PKGS_NO_PNG) 2>/dev/null) -lm -ldl
PNG_CFLAGS     := $(shell $(PKG_CONF) --cflags libpng 2>/dev/null)
PNG_LIBS       := $(shell $(PKG_CONF) --libs libpng 2>/dev/null)

M2_SPV_HEADERS := \
	$(SHADER_OUT)/ui_sdf.vert.spv.h \
	$(SHADER_OUT)/ui_sdf.frag.spv.h \
	$(SHADER_OUT)/ui_vector.vert.spv.h \
	$(SHADER_OUT)/ui_vector.frag.spv.h \
	$(SHADER_OUT)/ui_blur.vert.spv.h \
	$(SHADER_OUT)/ui_blur.frag.spv.h \
	$(SHADER_OUT)/ui_shader.vert.spv.h

PACK_SPV_BIN := $(BIN_DIR)/pack_spv

$(PACK_SPV_BIN): tools/pack_spv.c tools/ig_deflate.c tools/ig_deflate.h tools/ig_minipng.c tools/ig_minipng.h | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 tools/pack_spv.c tools/ig_deflate.c tools/ig_minipng.c -o $@

$(SHADER_OUT)/%.spv.h: shaders/% $(PACK_SPV_BIN) | $(SHADER_OUT)
	$(GLSLC) -Os $< -o $(SHADER_OUT)/$*.spv
	./$(PACK_SPV_BIN) $(SHADER_OUT)/$*.spv $@ k_$(subst .,_,$*)_spv

PROTO_HDRS := \
	$(PROTO_OUT)/xdg-shell-client-protocol.h \
	$(PROTO_OUT)/viewporter-client-protocol.h \
	$(PROTO_OUT)/fractional-scale-v1-client-protocol.h \
	$(PROTO_OUT)/cursor-shape-v1-client-protocol.h \
	$(PROTO_OUT)/tablet-unstable-v2-client-protocol.h \
	$(PROTO_OUT)/text-input-unstable-v3-client-protocol.h \
	$(PROTO_OUT)/xdg-decoration-unstable-v1-client-protocol.h \
	$(PROTO_OUT)/wlr-layer-shell-unstable-v1-client-protocol.h

PROTO_SRCS := \
	$(PROTO_OUT)/xdg-shell-protocol.c \
	$(PROTO_OUT)/viewporter-protocol.c \
	$(PROTO_OUT)/fractional-scale-v1-protocol.c \
	$(PROTO_OUT)/cursor-shape-v1-protocol.c \
	$(PROTO_OUT)/tablet-unstable-v2-protocol.c \
	$(PROTO_OUT)/text-input-unstable-v3-protocol.c \
	$(PROTO_OUT)/xdg-decoration-unstable-v1-protocol.c \
	$(PROTO_OUT)/wlr-layer-shell-unstable-v1-protocol.c

PROTO_OBJS := $(patsubst $(PROTO_OUT)/%.c,$(CORE_OBJ_DIR)/%.o,$(PROTO_SRCS))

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

$(PROTO_OUT)/xdg-decoration-unstable-v1-client-protocol.h: protocols/xdg-decoration-unstable-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/xdg-decoration-unstable-v1-protocol.c: protocols/xdg-decoration-unstable-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(PROTO_OUT)/wlr-layer-shell-unstable-v1-client-protocol.h: protocols/wlr-layer-shell-unstable-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/wlr-layer-shell-unstable-v1-protocol.c: protocols/wlr-layer-shell-unstable-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(CORE_OBJ_DIR)/%-protocol.o: $(PROTO_OUT)/%-protocol.c $(PROTO_HDRS) | $(CORE_OBJ_DIR)
	$(CC) -std=c11 $(OPT) -fPIC -I$(PROTO_OUT) $(WL_CFLAGS) -c $< -o $@

NATIVE_CFLAGS := $(STRICT_C11) $(OPT) -fPIC -Iinclude -Iinclude/igni/core \
                 -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland \
                 -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS) $(CFLAGS)

$(CORE_OBJ_DIR)/ig_text_atlas.o: src/backends/vulkan/ig_text_atlas.c include/igni/backends/vulkan/ig_text_atlas.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(CORE_OBJ_DIR)/ig_vk.o: src/backends/vulkan/ig_vk.c include/igni/backends/vulkan/ig_vk.h include/igni/backends/vulkan/ig_text_atlas.h $(M2_SPV_HEADERS) $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(CORE_OBJ_DIR)/ig_wayland.o: src/backends/wayland/ig_wayland.c src/backends/wayland/ig_linux_os.h include/igni/backends/wayland/ig_wayland.h include/igni/backends/vulkan/ig_vk.h include/igni/backends/vulkan/ig_text_atlas.h $(PROTO_HDRS) $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(CORE_OBJ_DIR)/ig_linux_os.o: src/backends/wayland/ig_linux_os.c src/backends/wayland/ig_linux_os.h include/igni/backends/wayland/ig_wayland.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(CORE_OBJ_DIR)/ig_image_load.o: src/backends/ig_image_load.c include/igni/backends/ig_image_load.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) $(IMG_LOAD_OPT_CFLAGS) -c $< -o $@

NATIVE_LIB          := $(BUILD_DIR)/libigni_native.a
FULL_LIB            := $(BUILD_DIR)/libigni.a
PC_FILE             := $(BUILD_DIR)/igni.pc
PC_UNINSTALLED_FILE := $(BUILD_DIR)/igni-uninstalled.pc
NATIVE_OBJS         := $(CORE_OBJ_DIR)/ig_text_atlas.o $(CORE_OBJ_DIR)/ig_vk.o $(CORE_OBJ_DIR)/ig_wayland.o $(CORE_OBJ_DIR)/ig_linux_os.o $(CORE_OBJ_DIR)/ig_image_load.o $(PROTO_OBJS)

$(NATIVE_LIB): $(NATIVE_OBJS) | $(BUILD_DIR)
	rm -f $@ && ar rcs $@ $(NATIVE_OBJS)

$(FULL_LIB): $(NATIVE_OBJS) $(CORE_OBJS) | $(BUILD_DIR)
	rm -f $@ && ar rcs $@ $(NATIVE_OBJS) $(CORE_OBJS)

$(PC_FILE): Makefile include/igni/core/ig_version.h | $(BUILD_DIR)
	@printf '%s\n' \
		'prefix=$(PREFIX)' \
		'exec_prefix=$${prefix}' \
		'libdir=$${exec_prefix}/lib' \
		'includedir=$${prefix}/include' \
		'' \
		'Name: igni' \
		'Description: Pure ISO C11 Data-Oriented Retained UI Framework (Stonebreak Labs)' \
		'Version: $(VERSION)' \
		'Requires: $(WL_PKGS)' \
		'Libs: -L$${libdir} -ligni -lm -ldl $(IMG_LOAD_OPT_LIBS)' \
		'Cflags: -I$${includedir}' > $@

$(PC_UNINSTALLED_FILE): Makefile include/igni/core/ig_version.h | $(BUILD_DIR)
	@printf '%s\n' \
		'prefix=$${pcfiledir}/..' \
		'exec_prefix=$${prefix}' \
		'libdir=$${pcfiledir}' \
		'includedir=$${pcfiledir}/../include' \
		'' \
		'Name: igni' \
		'Description: Pure ISO C11 Data-Oriented Retained UI Framework (Stonebreak Labs, uninstalled)' \
		'Version: $(VERSION)' \
		'Requires: $(WL_PKGS)' \
		'Libs: -L$${libdir} -ligni -lm -ldl $(IMG_LOAD_OPT_LIBS)' \
		'Cflags: -I$${includedir}' > $@

pkgconfig: $(PC_FILE) $(PC_UNINSTALLED_FILE)

# ── M12c: Unified Pure-C11 `igni` CLI (All 11 Commands in ONE Executable) ────
IGNI_BIN       := $(BIN_DIR)/igni
IGNI_OBJ_DIR   := $(CORE_OBJ_DIR)/tools
IGNI_HDR       := tools/igni_cmds.h tools/igni_cli_catalog.h include/igni/core/ig_version.h

GEN_DOC_BLOB_BIN := $(BIN_DIR)/gen_doc_blob
DOC_BLOB_HDR     := $(BUILD_DIR)/igni_doc_blob_z.h
INIT_BLOB_HDR    := $(BUILD_DIR)/igni_init_blob_z.h
DOC_BLOB_DEPS    := examples/flagship_site/site_docs_data.h \
                    examples/flagship_site/site_components_data.h \
                    examples/flagship_site/site_api_data.h \
                    examples/flagship_site/site_benchmarks_data.h \
                    tools/ig_doc_blob.h tools/ig_minipng.h tools/igni_init_templates.h

$(GEN_DOC_BLOB_BIN): tools/gen_doc_blob.c tools/ig_deflate.c tools/ig_deflate.h tools/ig_minipng.c $(DOC_BLOB_DEPS) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 -Iinclude -Iinclude/igni/core tools/gen_doc_blob.c tools/ig_deflate.c tools/ig_minipng.c -o $@

$(DOC_BLOB_HDR): $(GEN_DOC_BLOB_BIN) | $(BUILD_DIR)
	./$(GEN_DOC_BLOB_BIN) $@

$(INIT_BLOB_HDR): $(GEN_DOC_BLOB_BIN) | $(BUILD_DIR)
	./$(GEN_DOC_BLOB_BIN) --init-blob $@

IGNI_OBJS := \
	$(IGNI_OBJ_DIR)/igni.o \
	$(IGNI_OBJ_DIR)/ig_deflate.o \
	$(IGNI_OBJ_DIR)/ig_minipng.o \
	$(IGNI_OBJ_DIR)/igni_init.o \
	$(IGNI_OBJ_DIR)/igni_build.o \
	$(IGNI_OBJ_DIR)/igni_lint.o \
	$(IGNI_OBJ_DIR)/igni_shader.o \
	$(IGNI_OBJ_DIR)/igni_verify.o \
	$(IGNI_OBJ_DIR)/igni_audit.o \
	$(IGNI_OBJ_DIR)/igni_check.o \
	$(IGNI_OBJ_DIR)/igni_ctl.o \
	$(IGNI_OBJ_DIR)/igni_doc.o \
	$(IGNI_OBJ_DIR)/igni_schema.o \
	$(IGNI_OBJ_DIR)/igni_doctor.o \
	$(IGNI_OBJ_DIR)/igni_learn.o \
	$(IGNI_OBJ_DIR)/igni_index.o \
	$(IGNI_OBJ_DIR)/ig_workbench_ui.o \
	$(IGNI_OBJ_DIR)/igni_workbench.o

$(IGNI_OBJ_DIR):
	@mkdir -p $@

$(IGNI_OBJ_DIR)/igni.o: tools/igni.c $(IGNI_HDR) examples/flagship_site/site_benchmarks_data.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/ig_deflate.o: tools/ig_deflate.c tools/ig_deflate.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/ig_minipng.o: tools/ig_minipng.c tools/ig_minipng.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_init.o: tools/igni_init.c $(IGNI_HDR) tools/ig_minipng.h $(INIT_BLOB_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -I$(BUILD_DIR) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_build.o: tools/igni_build.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_lint.o: tools/igni_lint.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_shader.o: tools/igni_shader.c $(IGNI_HDR) include/igni/core/ig_shader_transpile.h tools/ig_deflate.h tools/ig_minipng.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core -c $< -o $@

$(IGNI_OBJ_DIR)/igni_verify.o: tools/igni_verify.c $(IGNI_HDR) tools/ig_minipng.h tools/ig_cdp_bridge.h tools/ig_wasm_verify.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -pthread -c $< -o $@

$(IGNI_OBJ_DIR)/igni_audit.o: tools/igni_audit.c $(IGNI_HDR) tools/ig_minipng.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) $(PNG_CFLAGS) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_check.o: tools/igni_check.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_ctl.o: tools/igni_ctl.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) $(PNG_CFLAGS) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_doc.o: tools/igni_doc.c $(IGNI_HDR) tools/ig_doc_blob.h tools/ig_minipng.h $(DOC_BLOB_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -I$(BUILD_DIR) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_schema.o: tools/igni_schema.c $(IGNI_HDR) examples/flagship_site/site_benchmarks_data.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_doctor.o: tools/igni_doctor.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_learn.o: tools/igni_learn.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_index.o: tools/igni_index.c | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

NATIVE_HEADERS := \
	include/igni/backends/wayland/ig_wayland.h \
	include/igni/backends/vulkan/ig_vk.h \
	include/igni/backends/vulkan/ig_text_atlas.h

WORKBENCH_HDR := include/igni/workbench/ig_workbench.h

$(IGNI_OBJ_DIR)/ig_workbench_ui.o: src/workbench/ig_workbench_ui.c $(WORKBENCH_HDR) $(CORE_HEADERS) | $(IGNI_OBJ_DIR)
	$(CC) $(CORE_CFLAGS) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_workbench.o: tools/igni_workbench.c $(IGNI_HDR) $(WORKBENCH_HDR) $(CORE_HEADERS) $(NATIVE_HEADERS) | $(IGNI_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(IGNI_BIN): $(IGNI_OBJS) $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) -pthread -rdynamic $(IGNI_OBJS) \
		-Wl,--whole-archive $(CORE_LIB) -Wl,--no-whole-archive \
		$(NATIVE_LIB) -o $@ $(WL_LIBS) -ldl

tools: $(IGNI_BIN)

# ── M12c: Single Portable Static musl `igni` CLI (10 Headless Commands, 0 .so) ─
MUSL_BIN_DIR      := $(BIN_DIR)/musl
MUSL_TOOL_OBJ_DIR := $(MUSL_DIR)/tools
MUSL_IGNI_BIN     := $(MUSL_BIN_DIR)/igni
MUSL_OPT          := $(shell echo 'int main(void){return 0;}' | $(MUSL_CC) -x c - -Oz -o /dev/null 2>/dev/null && echo -Oz || echo -Os)
MUSL_TOOL_CFLAGS  := $(STRICT_C11) $(MUSL_OPT) -flto=auto -ffunction-sections -fdata-sections \
                     -fno-asynchronous-unwind-tables -fno-unwind-tables \
                     -fmerge-all-constants -fomit-frame-pointer -fno-ident \
                     -falign-functions=1 -falign-jumps=1 -falign-loops=1
HOST_ARCH         := $(shell uname -m)
ARM64_PAGE_LDFLAG :=
ifneq ($(filter aarch64 arm64,$(HOST_ARCH)),)
ARM64_PAGE_LDFLAG := -Wl,-z,max-page-size=65536
endif
MUSL_TOOL_LDFLAGS := $(MUSL_OPT) -flto=auto -static -pthread -Wl,--gc-sections -Wl,--build-id=none -Wl,-z,noseparate-code $(ARM64_PAGE_LDFLAG) -s

MUSL_IGNI_OBJS := \
	$(MUSL_TOOL_OBJ_DIR)/igni.o \
	$(MUSL_TOOL_OBJ_DIR)/ig_deflate.o \
	$(MUSL_TOOL_OBJ_DIR)/ig_minipng.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_init.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_build.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_lint.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_shader.o \
	$(MUSL_TOOL_OBJ_DIR)/ig_shader_transpile.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_verify.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_audit.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_check.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_ctl.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_doc.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_schema.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_doctor.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_learn.o \
	$(MUSL_TOOL_OBJ_DIR)/igni_index.o

$(MUSL_BIN_DIR) $(MUSL_TOOL_OBJ_DIR):
	@mkdir -p $@

$(MUSL_TOOL_OBJ_DIR)/igni.o: tools/igni.c $(IGNI_HDR) examples/flagship_site/site_benchmarks_data.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -DIGNI_HEADLESS_ONLY -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ig_deflate.o: tools/ig_deflate.c tools/ig_deflate.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ig_minipng.o: tools/ig_minipng.c tools/ig_minipng.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_init.o: tools/igni_init.c $(IGNI_HDR) tools/ig_minipng.h $(INIT_BLOB_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -I$(BUILD_DIR) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_build.o: tools/igni_build.c $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_lint.o: tools/igni_lint.c $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_shader.o: tools/igni_shader.c $(IGNI_HDR) include/igni/core/ig_shader_transpile.h tools/ig_deflate.h tools/ig_minipng.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -Iinclude -Iinclude/igni/core -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ig_shader_transpile.o: src/core/ig_shader_transpile.c include/igni/core/ig_shader_transpile.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -DIGNI_SHADER_TRANSPILE_ONLY -Iinclude -Iinclude/igni/core -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_verify.o: tools/igni_verify.c $(IGNI_HDR) tools/ig_minipng.h tools/ig_cdp_bridge.h tools/ig_wasm_verify.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -pthread -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_audit.o: tools/igni_audit.c $(IGNI_HDR) tools/ig_minipng.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -DIG_MINIPNG -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_check.o: tools/igni_check.c $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_ctl.o: tools/igni_ctl.c $(IGNI_HDR) tools/ig_minipng.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -DIG_MINIPNG -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_doc.o: tools/igni_doc.c $(IGNI_HDR) tools/ig_doc_blob.h tools/ig_minipng.h $(DOC_BLOB_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -I$(BUILD_DIR) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_schema.o: tools/igni_schema.c $(IGNI_HDR) examples/flagship_site/site_benchmarks_data.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_doctor.o: tools/igni_doctor.c $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_learn.o: tools/igni_learn.c $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_index.o: tools/igni_index.c | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_IGNI_BIN): $(MUSL_IGNI_OBJS) | $(MUSL_BIN_DIR)
	$(MUSL_CC) $(MUSL_IGNI_OBJS) $(MUSL_TOOL_LDFLAGS) -o $@ -lm

MUSL_IGNI_MAX_BYTES := 524288
ifneq ($(filter aarch64 arm64,$(HOST_ARCH)),)
MUSL_IGNI_MAX_BYTES := 671744
endif

musl-tools: $(MUSL_IGNI_BIN)
	@SZ=$$(stat -c%s $(MUSL_IGNI_BIN)); echo "musl-igni size: $$SZ bytes (budget <= $(MUSL_IGNI_MAX_BYTES) bytes)"; \
		test $$SZ -le $(MUSL_IGNI_MAX_BYTES) || { echo "FAIL: $(MUSL_IGNI_BIN) exceeds budget ($$SZ > $(MUSL_IGNI_MAX_BYTES))"; exit 1; }
	@ls -lh $(MUSL_IGNI_BIN)

tools-musl: musl-tools

# ── M12c: Pure-C11 CLI Latency Benchmark & Budget Gate ───────────────────────
BENCH_TOOLS_BIN := $(BIN_DIR)/bench_tools

$(BENCH_TOOLS_BIN): tools/bench_tools.c | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 $< -o $@

bench-tools: tools $(HELLO_APP_BIN) $(SITE_APP_BIN) $(BENCH_TOOLS_BIN)
	./$(BENCH_TOOLS_BIN)

# ── M2 & M3: Native Examples & Hot-Reload Workbench Module ────────────────────
HELLO_APP_BIN   := $(BIN_DIR)/igni-hello
SYSMON_APP_BIN  := $(BIN_DIR)/igni-sysmon
NOTES_APP_BIN   := $(BIN_DIR)/igni-notes
DEMO_MOD_SO     := $(BUILD_DIR)/demo_mod.so
FLAGSHIP_MOD_SO := $(BUILD_DIR)/flagship_site_mod.so
M2_SHOWCASE_BIN := $(BIN_DIR)/igni-m2-showcase
M3_SHOWCASE_BIN := $(BIN_DIR)/igni-m3-showcase
SITE_APP_BIN    := $(BIN_DIR)/igni-site
TEST_M2_BIN     := $(BIN_DIR)/test_m2_render
TEST_M3_BIN     := $(BIN_DIR)/test_m3_components
TEST_M3_CLANG   := $(BIN_DIR)/test_m3_components_clang
TEST_M3_MUSL    := $(BIN_DIR)/test_m3_components_musl
TEST_M3_ASAN    := $(BIN_DIR)/test_m3_components_asan
TEST_FIND_BIN   := $(BIN_DIR)/test_find
TEST_FIND_CLANG := $(BIN_DIR)/test_find_clang
TEST_FIND_MUSL  := $(BIN_DIR)/test_find_musl
TEST_FIND_ASAN  := $(BIN_DIR)/test_find_asan
TEST_BP_BIN     := $(BIN_DIR)/test_browser_polish
TEST_BP_CLANG   := $(BIN_DIR)/test_browser_polish_clang
TEST_BP_MUSL    := $(BIN_DIR)/test_browser_polish_musl
TEST_BP_ASAN    := $(BIN_DIR)/test_browser_polish_asan
TEST_M3_J_BIN   := $(BIN_DIR)/test_m3_journeys
TEST_M4_BIN     := $(BIN_DIR)/test_m4_site
TEST_SITE_ASAN  := $(BIN_DIR)/test_site_churn_asan

SHADER_TOOL_BIN := $(BIN_DIR)/ig-shader
HAS_GLSLC       := $(shell command -v $(GLSLC) >/dev/null 2>&1 && echo 1 || echo 0)
SHADER_SPV_FLAG := $(if $(filter 1,$(HAS_GLSLC)),,--no-spv)

$(SHADER_TOOL_BIN): tools/igni_shader.c src/core/ig_shader_transpile.c include/igni/core/ig_shader_transpile.h tools/ig_deflate.c tools/ig_deflate.h tools/ig_minipng.c tools/ig_minipng.h $(IGNI_HDR) | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 -DIGNI_SHADER_STANDALONE -Iinclude -Iinclude/igni/core tools/igni_shader.c src/core/ig_shader_transpile.c tools/ig_deflate.c tools/ig_minipng.c -o $@

SITE_SHADER_HDRS := \
	$(SHADER_OUT)/music_viz.h \
	$(SHADER_OUT)/stonebreak_bg.h \
	$(SHADER_OUT)/stage_dots.h \
	$(SHADER_OUT)/scale_blackhole.h \
	$(SHADER_OUT)/playground_waves.h

M2_TEST_SHADER_HDRS := \
	$(SHADER_OUT)/music_viz.h \
	$(SHADER_OUT)/nocturne_hero.h

$(SHADER_OUT)/playground_waves.h: examples/flagship_site/shaders/playground_waves.frag $(SHADER_TOOL_BIN) | $(SHADER_OUT)
	./$(SHADER_TOOL_BIN) compile $< --out $@ --prefix playground_waves --wasm-from-glsl $(SHADER_SPV_FLAG)

$(SHADER_OUT)/%.h: examples/flagship_site/shaders/%.frag $(SHADER_TOOL_BIN) | $(SHADER_OUT)
	./$(SHADER_TOOL_BIN) compile $< --out $@ --prefix $* $(SHADER_SPV_FLAG)

SITE_DATA_DIR      := $(BUILD_DIR)/site_data
GEN_SITE_DATA_BIN  := $(BIN_DIR)/gen_site_data_blob
SITE_DATA_BLOB_HDRS := \
	$(SITE_DATA_DIR)/site_docs_blob_z.h \
	$(SITE_DATA_DIR)/site_api_blob_z.h \
	$(SITE_DATA_DIR)/site_components_blob_z.h \
	$(SITE_DATA_DIR)/site_studio_blob_z.h
SITE_DATA_DEPS := \
	examples/flagship_site/site_docs_data.h \
	examples/flagship_site/site_api_data.h \
	examples/flagship_site/site_components_data.h \
	examples/flagship_site/site_studio_templates.h \
	examples/flagship_site/site_benchmarks_data.h \
	tools/ig_deflate.h tools/ig_minipng.h

$(SITE_DATA_DIR):
	@mkdir -p $@

$(GEN_SITE_DATA_BIN): tools/gen_site_data_blob.c tools/ig_deflate.c tools/ig_minipng.c $(SITE_DATA_DEPS) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 -Iinclude -Iinclude/igni/core tools/gen_site_data_blob.c tools/ig_deflate.c tools/ig_minipng.c -o $@

$(SITE_DATA_DIR)/.stamp: $(GEN_SITE_DATA_BIN) | $(SITE_DATA_DIR)
	./$(GEN_SITE_DATA_BIN) $(SITE_DATA_DIR)
	@touch $@

$(SITE_DATA_BLOB_HDRS): $(SITE_DATA_DIR)/.stamp
	@test -f $@ || { ./$(GEN_SITE_DATA_BIN) $(SITE_DATA_DIR) && touch $(SITE_DATA_DIR)/.stamp; }

SITE_SRCS := \
	examples/flagship_site/main.c \
	examples/flagship_site/site_nav_meta.h \
	examples/flagship_site/site_chunk_loading.h \
	examples/flagship_site/site_state.h \
	examples/flagship_site/site_art_gen.h \
	examples/flagship_site/site_music_viz.h \
	examples/flagship_site/site_stonebreak_bg.h \
	examples/flagship_site/site_stage_dots.h \
	examples/flagship_site/site_scale_blackhole.h \
	examples/flagship_site/site_docs_data.h \
	examples/flagship_site/site_api_data.h \
	examples/flagship_site/site_components_data.h \
	examples/flagship_site/site_studio_templates.h \
	examples/flagship_site/site_studio_demos.h \
	examples/flagship_site/site_studio_ai.h \
	examples/flagship_site/site_studio_compiler.h \
	examples/flagship_site/site_home_playground.h \
	examples/flagship_site/site_home_agents.h \
	examples/flagship_site/site_widget_blackhole.h \
	examples/flagship_site/site_widget_peer_table.h \
	examples/flagship_site/site_view_home.h \
	tools/igni_cli_catalog.h \
	examples/flagship_site/site_view_manifesto.h \
	examples/flagship_site/site_view_components_v4.h \
	examples/flagship_site/site_view_components.h \
	examples/flagship_site/site_view_examples.h \
	examples/flagship_site/site_view_docs_v4.h \
	examples/flagship_site/site_view_docs.h \
	examples/flagship_site/site_benchmarks_data.h \
	examples/flagship_site/site_view_benchmarks.h \
	examples/flagship_site/site_view_studio.h \
	examples/flagship_site/site_scene.h

examples: $(HELLO_APP_BIN) $(SYSMON_APP_BIN) $(NOTES_APP_BIN) $(DEMO_MOD_SO) $(FLAGSHIP_MOD_SO) $(M2_SHOWCASE_BIN) $(M3_SHOWCASE_BIN) $(SITE_APP_BIN)

flagship-mod: $(FLAGSHIP_MOD_SO)

$(HELLO_APP_BIN): examples/hello_app/main.c $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $< $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(SYSMON_APP_BIN): examples/sysmon/main.c $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $< $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(NOTES_APP_BIN): examples/notes/main.c $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $< $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(DEMO_MOD_SO): examples/workbench_demo/demo_mod.c $(CORE_HEADERS) | $(BUILD_DIR)
	$(CC) $(STRICT_C11) $(OPT) -fPIC -shared -Iinclude -Iinclude/igni/core $< -o $@

$(FLAGSHIP_MOD_SO): examples/flagship_site/flagship_mod.c $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(CORE_HEADERS) $(WORKBENCH_HDR) $(IGNI_OBJ_DIR)/ig_workbench_ui.o | $(BUILD_DIR)
	$(CC) $(STRICT_C11) $(OPT) -fPIC -shared -Iinclude -Iinclude/igni/core -I$(BUILD_DIR) $< $(IGNI_OBJ_DIR)/ig_workbench_ui.o -o $@ -lm -ldl

$(M2_SHOWCASE_BIN): examples/m2_showcase.c examples/m2_showcase_scene.h $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) examples/m2_showcase.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(M3_SHOWCASE_BIN): examples/m3_showcase.c examples/m3_showcase_scene.h $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) examples/m3_showcase.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(BIN_DIR)/test_v4_widgets_audit: tests/v4_widgets_audit_app.c $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $< $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(SITE_APP_BIN): $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(WORKBENCH_HDR) $(IGNI_OBJ_DIR)/ig_workbench_ui.o $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) -rdynamic examples/flagship_site/main.c $(IGNI_OBJ_DIR)/ig_workbench_ui.o \
		-Wl,--whole-archive $(CORE_LIB) -Wl,--no-whole-archive \
		$(NATIVE_LIB) -o $@ $(WL_LIBS) -ldl

# ── Size-Optimized LTO Dead-Code-Stripped Native Linux Release Binaries ───────
REL_BIN_DIR    := $(BIN_DIR)/release
REL_OPT        := -Oz
HAS_CLANG_LLD  := $(shell echo 'int main(void){return 0;}' | $(CLANG) -x c - $(REL_OPT) -flto -fuse-ld=lld -Wl,--icf=safe -mllvm -enable-machine-outliner -Wl,-mllvm,-enable-machine-outliner -o /dev/null 2>/dev/null && echo 1 || echo 0)
ifeq ($(HAS_CLANG_LLD),1)
REL_CC         := $(CLANG)
REL_LTO        := -flto
REL_XCFLAGS    := -mllvm -enable-machine-outliner
REL_XLDFLAGS   := -fuse-ld=lld -Wl,--icf=safe -Wl,-mllvm,-enable-machine-outliner
else
REL_CC         := $(CC)
REL_LTO        := -flto=auto
REL_XCFLAGS    :=
REL_XLDFLAGS   :=
endif
REL_DIR        := $(BUILD_DIR)/release-$(notdir $(REL_CC))
REL_CORE_FLAGS := $(STRICT_C11) $(REL_OPT) $(REL_LTO) -ffunction-sections -fdata-sections \
                  -fno-asynchronous-unwind-tables -fno-unwind-tables -fmerge-all-constants -fomit-frame-pointer \
                  $(REL_XCFLAGS) -Iinclude -Iinclude/igni/core
REL_NAT_FLAGS  := $(STRICT_C11) $(REL_OPT) $(REL_LTO) -ffunction-sections -fdata-sections -fvisibility=hidden \
                  -fno-asynchronous-unwind-tables -fno-unwind-tables -fmerge-all-constants -fomit-frame-pointer -DIG_NO_CTL -DIG_OPTIN_LINUX_OS \
                  $(REL_XCFLAGS) -Iinclude -Iinclude/igni/core \
                  -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland \
                  -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_NO_PNG_CFLAGS)
HAS_PACK_RELR  := $(shell echo 'int main(void){return 0;}' | $(REL_CC) -x c - $(REL_XLDFLAGS) -Wl,-z,pack-relative-relocs -o /dev/null 2>/dev/null && echo 1 || echo 0)
REL_RELR_FLAG  :=
ifeq ($(HAS_PACK_RELR),1)
REL_RELR_FLAG  := -Wl,-z,pack-relative-relocs
endif
REL_LDFLAGS    := $(REL_OPT) $(REL_LTO) $(REL_XLDFLAGS) -Wl,--gc-sections -Wl,--as-needed -Wl,--build-id=none $(REL_RELR_FLAG) $(ARM64_PAGE_LDFLAG) -s

REL_PROTO_OBJS := $(patsubst $(PROTO_OUT)/%.c,$(REL_DIR)/%.o,$(PROTO_SRCS))
REL_CORE_OBJ   := $(REL_DIR)/ig_core_unity.o
REL_OS_LIB     := $(REL_DIR)/libigni_rel_os.a
REL_NAT_OBJS   := $(REL_DIR)/ig_text_atlas.o $(REL_DIR)/ig_vk.o $(REL_DIR)/ig_wayland.o $(REL_PROTO_OBJS)

REL_HELLO_BIN  := $(REL_BIN_DIR)/igni-hello
REL_SITE_BIN   := $(REL_BIN_DIR)/igni-site
REL_NOTES_BIN  := $(REL_BIN_DIR)/igni-notes
REL_SYSMON_BIN := $(REL_BIN_DIR)/igni-sysmon

WASM_SITE_EXPORTS := $(WASM_DIR)/site_exports.rsp

$(REL_DIR) $(REL_BIN_DIR):
	@mkdir -p $@

$(REL_DIR)/%-protocol.o: $(PROTO_OUT)/%-protocol.c $(PROTO_HDRS) | $(REL_DIR)
	$(REL_CC) -std=c11 $(REL_OPT) $(REL_LTO) -ffunction-sections -fdata-sections -fvisibility=hidden -fno-asynchronous-unwind-tables -fno-unwind-tables $(REL_XCFLAGS) -I$(PROTO_OUT) $(WL_NO_PNG_CFLAGS) -c $< -o $@

$(REL_CORE_OBJ): src/backends/wasm/wasm_core_base.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(REL_DIR)
	$(REL_CC) $(REL_CORE_FLAGS) -Isrc/core -c $< -o $@

$(REL_DIR)/ig_rel_os.o: src/backends/wayland/ig_linux_os_rel.c src/backends/wayland/ig_linux_os.c src/backends/wayland/ig_linux_os.h src/core/ig_os.c include/igni/backends/wayland/ig_wayland.h $(CORE_HEADERS) $(CORE_INTERNAL) | $(REL_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) -Isrc/core -c $< -o $@

$(REL_OS_LIB): $(REL_DIR)/ig_rel_os.o | $(REL_DIR)
	rm -f $@ && ar rcs $@ $<

$(REL_DIR)/ig_text_atlas.o: src/backends/vulkan/ig_text_atlas.c include/igni/backends/vulkan/ig_text_atlas.h $(CORE_HEADERS) | $(REL_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) -c $< -o $@

$(REL_DIR)/ig_vk.o: src/backends/vulkan/ig_vk.c include/igni/backends/vulkan/ig_vk.h include/igni/backends/vulkan/ig_text_atlas.h $(M2_SPV_HEADERS) $(CORE_HEADERS) | $(REL_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) -c $< -o $@

$(REL_DIR)/ig_wayland.o: src/backends/wayland/ig_wayland.c src/backends/wayland/ig_linux_os.h include/igni/backends/wayland/ig_wayland.h include/igni/backends/vulkan/ig_vk.h include/igni/backends/vulkan/ig_text_atlas.h $(PROTO_HDRS) $(CORE_HEADERS) | $(REL_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) -c $< -o $@

$(REL_HELLO_BIN): examples/hello_app/main.c $(REL_CORE_OBJ) $(REL_NAT_OBJS) $(REL_OS_LIB) | $(REL_BIN_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) $< $(REL_NAT_OBJS) $(REL_CORE_OBJ) $(REL_OS_LIB) $(REL_LDFLAGS) -o $@ $(WL_NO_PNG_LIBS)

REL_SITE_DYNSYM := $(REL_DIR)/site_dynsym.list

$(REL_SITE_DYNSYM): $(WASM_SITE_EXPORTS) | $(REL_DIR)
	@{ \
		echo '{'; \
		sed -n 's/^--export=\(ig_[a-zA-Z0-9_]*\)$$/  \1;/p' $(WASM_SITE_EXPORTS) \
			| grep -vE '  (ig_ab_(active_idx|begin_reload|clear_picks|count|enable|end_reload|is_enabled|item_info|node_visual_hash|pick_option|preview_set_now|set_active_idx|set_option|version_signal)|ig_inspector_(enabled_signal|is_enabled|pin|pinned|set_enabled|set_ignore_root)|ig_ctx_(inspector|backend|set_pointer_intercept)|ig_shader_(count|get_info|set_source_path|set_status|set_frame_time_us|render_scale|set_render_scale)|ig_frame_(begin|end)|ig_a11y_role_name|ig_focus_is_text_input);'; \
		echo '};'; \
	} > $@.tmp && mv $@.tmp $@

$(REL_DIR)/ig_workbench_ui.o: src/workbench/ig_workbench_ui.c $(WORKBENCH_HDR) $(CORE_HEADERS) | $(REL_DIR)
	$(REL_CC) $(REL_CORE_FLAGS) -fvisibility=hidden -c $< -o $@

$(REL_SITE_BIN): $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(WORKBENCH_HDR) $(REL_DIR)/ig_workbench_ui.o $(REL_SITE_DYNSYM) $(REL_CORE_OBJ) $(REL_NAT_OBJS) $(REL_OS_LIB) | $(REL_BIN_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) examples/flagship_site/main.c $(REL_DIR)/ig_workbench_ui.o $(REL_NAT_OBJS) $(REL_CORE_OBJ) $(REL_OS_LIB) $(REL_LDFLAGS) -Wl,--dynamic-list=$(REL_SITE_DYNSYM) -o $@ $(WL_NO_PNG_LIBS) -ldl

$(REL_NOTES_BIN): examples/notes/main.c $(REL_CORE_OBJ) $(REL_NAT_OBJS) $(REL_OS_LIB) | $(REL_BIN_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) $< $(REL_NAT_OBJS) $(REL_CORE_OBJ) $(REL_OS_LIB) $(REL_LDFLAGS) -o $@ $(WL_NO_PNG_LIBS)

$(REL_SYSMON_BIN): examples/sysmon/main.c $(REL_CORE_OBJ) $(REL_NAT_OBJS) $(REL_OS_LIB) | $(REL_BIN_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) $< $(REL_NAT_OBJS) $(REL_CORE_OBJ) $(REL_OS_LIB) $(REL_LDFLAGS) -o $@ $(WL_NO_PNG_LIBS)

REL_HELLO_MAX_BYTES := 358400
REL_SITE_MAX_BYTES  := 1433600
ifneq ($(filter aarch64 arm64,$(HOST_ARCH)),)
REL_HELLO_MAX_BYTES := 555008
REL_SITE_MAX_BYTES  := 1648640
endif

release: $(REL_HELLO_BIN) $(REL_SITE_BIN) $(REL_NOTES_BIN) $(REL_SYSMON_BIN)
	@HSZ=$$(stat -c%s $(REL_HELLO_BIN)); SSZ=$$(stat -c%s $(REL_SITE_BIN)); \
		echo "release sizes: igni-hello=$$HSZ B (<= $(REL_HELLO_MAX_BYTES)), igni-site=$$SSZ B (<= $(REL_SITE_MAX_BYTES))"; \
		test $$HSZ -le $(REL_HELLO_MAX_BYTES) || { echo "FAIL: $(REL_HELLO_BIN) exceeds budget"; exit 1; }; \
		test $$SSZ -le $(REL_SITE_MAX_BYTES)  || { echo "FAIL: $(REL_SITE_BIN) exceeds budget"; exit 1; }
	@ls -lh $(REL_HELLO_BIN) $(REL_SITE_BIN) $(REL_NOTES_BIN) $(REL_SYSMON_BIN)

# ── Pure-C11 Auto-Generated API Reference (`make update-api-docs`) ───────────
GEN_API_DOCS_BIN := $(BIN_DIR)/gen_api_docs

$(GEN_API_DOCS_BIN): tools/gen_api_docs.c | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 $< -o $@

update-api-docs: $(GEN_API_DOCS_BIN)
	./$(GEN_API_DOCS_BIN)

# ── Programmatic Benchmark & Telemetry Generator (`make update-benchmarks`) ──
GEN_BENCH_BIN := $(BIN_DIR)/gen_benchmarks

$(GEN_BENCH_BIN): tools/gen_benchmarks.c | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 $< -o $@ -lm

update-benchmarks: $(GEN_BENCH_BIN) $(BENCH_M1_BIN) $(IGNI_BIN) $(MUSL_IGNI_BIN) \
                   core-wasm wasm-hello wasm-site release $(HELLO_APP_BIN) $(SITE_APP_BIN)
	./$(GEN_BENCH_BIN) --local

update-benchmarks-ci: $(GEN_BENCH_BIN) $(BENCH_M1_BIN) $(MUSL_IGNI_BIN) \
                      core-wasm wasm-hello wasm-site
	./$(GEN_BENCH_BIN) --ci

$(TEST_M4_BIN): tests/test_m4_site.c $(CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $(PNG_CFLAGS) $< $(CORE_LIB) -o $@ $(PNG_LIBS) -lm

$(ASAN_DIR)/ig_workbench_ui.o: src/workbench/ig_workbench_ui.c $(WORKBENCH_HDR) $(CORE_HEADERS) | $(ASAN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -c $< -o $@

$(TEST_SITE_ASAN): tests/test_site_churn_asan.c $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(WORKBENCH_HDR) $(ASAN_DIR)/ig_workbench_ui.o $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -I$(BUILD_DIR) -rdynamic tests/test_site_churn_asan.c $(ASAN_DIR)/ig_workbench_ui.o $(ASAN_CORE_OBJ) -o $@ -lm -ldl

test-m4: tools examples flagship-mod $(TEST_M4_BIN) $(TEST_SITE_ASAN)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_SITE_ASAN)
	./$(TEST_M4_BIN)

WL_SERVER_CFLAGS := $(shell $(PKG_CONF) --cflags wayland-server 2>/dev/null)
WL_SERVER_LIBS   := $(shell $(PKG_CONF) --libs wayland-server 2>/dev/null)
TEST_WL_LAYER_BIN  := $(BIN_DIR)/test_wayland_layer
TEST_WL_LAYER_ASAN := $(BIN_DIR)/test_wayland_layer_asan

$(TEST_M2_BIN): tests/test_m2_render.c examples/m2_showcase_scene.h examples/flagship_site/site_music_viz.h examples/flagship_site/site_nocturne.h $(M2_TEST_SHADER_HDRS) $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) tests/test_m2_render.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(TEST_WL_LAYER_BIN): tests/test_wayland_layer.c $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $(WL_SERVER_CFLAGS) -pthread tests/test_wayland_layer.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS) $(WL_SERVER_LIBS)

$(TEST_WL_LAYER_ASAN): tests/test_wayland_layer.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_vk.c src/backends/wayland/ig_wayland.c src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(M2_SPV_HEADERS) $(ASAN_CORE_OBJ) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS) $(WL_SERVER_CFLAGS) -pthread \
		tests/test_wayland_layer.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_vk.c src/backends/wayland/ig_wayland.c src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(ASAN_CORE_OBJ) \
		-o $@ $(WL_LIBS) $(WL_SERVER_LIBS)

m2: $(M2_SHOWCASE_BIN)

test-wayland-layer: $(TEST_WL_LAYER_BIN)
	./$(TEST_WL_LAYER_BIN)

test-m2: $(TEST_M2_BIN) $(TEST_WL_LAYER_BIN)
	./$(TEST_M2_BIN)
	./$(TEST_WL_LAYER_BIN)

# ── M3: Pure-C11 Unit Tests (gcc, clang, static musl-gcc, ASan+UBSan+LSan) ───
$(TEST_M3_BIN): tests/test_m3_components.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_M3_CLANG): tests/test_m3_components.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_M3_MUSL): tests/test_m3_components.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_M3_ASAN): tests/test_m3_components.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

$(TEST_M3_J_BIN): tests/test_m3_journeys.c include/igni/core/ig_version.h | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) -Iinclude $(PNG_CFLAGS) $< -o $@ $(PNG_LIBS) -lm

test-m3-unit: $(TEST_M3_BIN) $(TEST_M3_CLANG) $(TEST_M3_MUSL) $(TEST_M3_ASAN)
	./$(TEST_M3_BIN)
	./$(TEST_M3_CLANG)
	./$(TEST_M3_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_M3_ASAN)

test-m3-journeys: tools examples $(TEST_M3_J_BIN)
	./$(TEST_M3_J_BIN)

test-m3: test-m3-unit test-m3-journeys

# ── Core-First Find-in-Page (`ig_win_find`) Suite (gcc, clang, musl, ASan) ───
$(TEST_FIND_BIN): tests/test_find.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_FIND_CLANG): tests/test_find.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_FIND_MUSL): tests/test_find.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_FIND_ASAN): tests/test_find.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-find: $(TEST_FIND_BIN) $(TEST_FIND_CLANG) $(TEST_FIND_MUSL) $(TEST_FIND_ASAN)
	./$(TEST_FIND_BIN)
	./$(TEST_FIND_CLANG)
	./$(TEST_FIND_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_FIND_ASAN)

# ── Phase 1B: Everyday OS Plumbing Suite (gcc, clang, musl, ASan, Native Linux) ─
TEST_OS_BIN         := $(BIN_DIR)/test_os_plumbing
TEST_OS_CLANG       := $(BIN_DIR)/test_os_plumbing_clang
TEST_OS_MUSL        := $(BIN_DIR)/test_os_plumbing_musl
TEST_OS_ASAN        := $(BIN_DIR)/test_os_plumbing_asan
TEST_OS_NATIVE_BIN  := $(BIN_DIR)/test_os_plumbing_native
TEST_OS_NATIVE_ASAN := $(BIN_DIR)/test_os_plumbing_native_asan

$(TEST_OS_BIN): tests/test_os_plumbing.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_OS_CLANG): tests/test_os_plumbing.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_OS_MUSL): tests/test_os_plumbing.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_OS_ASAN): tests/test_os_plumbing.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

$(TEST_OS_NATIVE_BIN): tests/test_os_plumbing.c $(CORE_LIB) $(NATIVE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) -DIG_TEST_LINUX_OS $< $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(TEST_OS_NATIVE_ASAN): tests/test_os_plumbing.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_vk.c src/backends/wayland/ig_wayland.c src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(M2_SPV_HEADERS) $(ASAN_CORE_OBJ) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -DIG_TEST_LINUX_OS -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS) \
		tests/test_os_plumbing.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_vk.c src/backends/wayland/ig_wayland.c src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(ASAN_CORE_OBJ) \
		-o $@ $(WL_LIBS)

test-os-plumbing: $(TEST_OS_BIN) $(TEST_OS_CLANG) $(TEST_OS_MUSL) $(TEST_OS_ASAN) $(TEST_OS_NATIVE_BIN) $(TEST_OS_NATIVE_ASAN)
	./$(TEST_OS_BIN)
	./$(TEST_OS_CLANG)
	./$(TEST_OS_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_OS_ASAN)
	./$(TEST_OS_NATIVE_BIN)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_OS_NATIVE_ASAN) --no-vulkan
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_OS_NATIVE_ASAN)

# ── Phase 1A: GPU Image Pipeline & External Surfaces Suite ──────────────────
$(TEST_IMAGES_BIN): tests/test_images.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_IMAGES_CLANG): tests/test_images.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_IMAGES_MUSL): tests/test_images.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_IMAGES_ASAN): tests/test_images.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

$(TEST_IMAGES_VK_BIN): tests/test_images.c $(FULL_LIB) $(CORE_HEADERS) include/igni/backends/ig_image_load.h | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) -DIG_TEST_IMAGES_VK $< $(FULL_LIB) -o $@ $(WL_LIBS) -ldl

test-images: $(TEST_IMAGES_BIN) $(TEST_IMAGES_CLANG) $(TEST_IMAGES_MUSL) $(TEST_IMAGES_ASAN) $(TEST_IMAGES_VK_BIN)
	./$(TEST_IMAGES_BIN)
	./$(TEST_IMAGES_CLANG)
	./$(TEST_IMAGES_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_IMAGES_ASAN)
	./$(TEST_IMAGES_VK_BIN)

# ── Phase 1C Browser & Input Polish Suite (gcc, clang, musl, ASan) ───────────
$(TEST_BP_BIN): tests/test_browser_polish.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_BP_CLANG): tests/test_browser_polish.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_BP_MUSL): tests/test_browser_polish.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_BP_ASAN): tests/test_browser_polish.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-browser-polish: $(TEST_BP_BIN) $(TEST_BP_CLANG) $(TEST_BP_MUSL) $(TEST_BP_ASAN)
	./$(TEST_BP_BIN)
	./$(TEST_BP_CLANG)
	./$(TEST_BP_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_BP_ASAN)

# ── Phase 2A-1: Zero-Churn Reactive DataGrid, Async Resource & DX Suite ──────
$(TEST_DG_BIN): tests/test_datagrid_async.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_DG_CLANG): tests/test_datagrid_async.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_DG_MUSL): tests/test_datagrid_async.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_DG_ASAN): tests/test_datagrid_async.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-datagrid-async: $(TEST_DG_BIN) $(TEST_DG_CLANG) $(TEST_DG_MUSL) $(TEST_DG_ASAN)
	./$(TEST_DG_BIN)
	./$(TEST_DG_CLANG)
	./$(TEST_DG_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_DG_ASAN)

# ── Phase 2A-2: Pure-C11 Widgets v4 & Temporal Suite (gcc, clang, musl, ASan) ─
$(TEST_W4_BIN): tests/test_widgets_v4.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_W4_CLANG): tests/test_widgets_v4.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_W4_MUSL): tests/test_widgets_v4.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_W4_ASAN): tests/test_widgets_v4.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-widgets-v4: $(TEST_W4_BIN) $(TEST_W4_CLANG) $(TEST_W4_MUSL) $(TEST_W4_ASAN)
	./$(TEST_W4_BIN)
	./$(TEST_W4_CLANG)
	./$(TEST_W4_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_W4_ASAN)

# ── Freestanding wasm32 Showcases (WebGPU WGSL + WebGL2 GLSL ES 3.00) ────────
WASM_HELLO_OUT := site/igni_hello.wasm
WASM_M2_OUT    := site/igni_m2.wasm
WASM_M3_OUT    := site/igni_m3.wasm
WASM_SITE_OUT  := site/igni_site.wasm

WASM_HELLO_MAX_BYTES := 230400

wasm-hello: $(WASM_HELLO_OUT)
	@SZ=$$(stat -c%s $(WASM_HELLO_OUT)); echo "hello-wasm size: $$SZ bytes (budget <= $(WASM_HELLO_MAX_BYTES) bytes)"; \
		test $$SZ -le $(WASM_HELLO_MAX_BYTES) || { echo "FAIL: $(WASM_HELLO_OUT) exceeds budget"; exit 1; }
	@ls -lh $(WASM_HELLO_OUT)

wasm-m2: $(WASM_M2_OUT)
	@mkdir -p site/shaders/webgpu site/shaders/webgl2
	@cp -f shaders/webgpu/*.wgsl site/shaders/webgpu/
	@cp -f shaders/webgl2/*.vert shaders/webgl2/*.frag site/shaders/webgl2/
	@ls -lh $(WASM_M2_OUT)

wasm-m3: $(WASM_M3_OUT)
	@mkdir -p site/shaders/webgpu site/shaders/webgl2
	@cp -f shaders/webgpu/*.wgsl site/shaders/webgpu/
	@cp -f shaders/webgl2/*.vert shaders/webgl2/*.frag site/shaders/webgl2/
	@ls -lh $(WASM_M3_OUT)

STUDIO_PACK_BIN := $(BIN_DIR)/studio-pack-sdk
STUDIO_SDK_JSON := site/studio/sdk_headers.json
STUDIO_INC_HDRS := $(wildcard src/backends/wasm/studio_inc/*.h) src/backends/wasm/studio_inc/sys/types.h

$(STUDIO_PACK_BIN): tools/studio_pack_sdk.c | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) $< -o $@

$(STUDIO_SDK_JSON): $(STUDIO_PACK_BIN) $(CORE_HEADERS) $(STUDIO_INC_HDRS)
	@mkdir -p site/studio
	./$(STUDIO_PACK_BIN) $@ \
		usr/include/igni/igni.h=include/igni/igni.h \
		usr/include/igni/short.h=include/igni/short.h \
		$(foreach f,$(wildcard include/igni/core/*.h),usr/include/igni/core/$(notdir $(f))=$(f)) \
		$(foreach f,$(wildcard src/backends/wasm/studio_inc/*.h),usr/include/$(notdir $(f))=$(f)) \
		usr/include/sys/types.h=src/backends/wasm/studio_inc/sys/types.h

studio-sdk: $(STUDIO_SDK_JSON)

WASM_SITE_CHUNK_NAMES := manifesto components shader_pg examples docs benchmarks studio
WASM_SITE_CHUNKS      := $(addprefix site/chunks/igni_site_,$(addsuffix .wasm,$(WASM_SITE_CHUNK_NAMES)))
WASM_CHUNK_CFLAGS     := --target=wasm32 -std=c11 -Oz -flto -fPIC -fvisibility=hidden \
                         -ffunction-sections -fdata-sections -fmerge-all-constants \
                         -nostdlib -fno-builtin -ffreestanding \
                         -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes \
                         -Isrc/backends/wasm/wasm_libc -Iinclude -Iinclude/igni/core -I$(BUILD_DIR)
WASM_CHUNK_LDFLAGS    := --experimental-pic --shared --no-entry --allow-undefined \
                         --gc-sections --strip-all --compress-relocations --merge-data-segments -O2 --lto-O2

wasm-site: $(WASM_SITE_OUT) $(WASM_SITE_CHUNKS) $(STUDIO_SDK_JSON)
	@mkdir -p site/shaders/webgpu site/shaders/webgl2
	@cp -f shaders/webgpu/*.wgsl site/shaders/webgpu/
	@cp -f shaders/webgl2/*.vert shaders/webgl2/*.frag site/shaders/webgl2/
	@if [ -x ./$(IGNI_BIN) ]; then ./$(IGNI_BIN) doctor --check-wasm-chunks; \
	elif [ -x ./$(MUSL_IGNI_BIN) ]; then ./$(MUSL_IGNI_BIN) doctor --check-wasm-chunks; fi
	@ls -lh $(WASM_SITE_OUT) $(WASM_SITE_CHUNKS) $(STUDIO_SDK_JSON) site/studio/cc.wasm

wasm: core-wasm wasm-hello wasm-m2 wasm-m3 wasm-site

$(WASM_HELLO_OUT): $(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o $(WASM_DIR)/wasm_backend.o \
                   $(WASM_DIR)/libigni_wasm_os.a examples/hello_app/main.c | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -c examples/hello_app/main.c -o $(WASM_DIR)/wasm_hello.o
	$(WASM_LD) $(WASM_OPT_LDFLAGS) \
		-z stack-size=1048576 --initial-memory=25165824 --max-memory=67108864 \
		$(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o \
		$(WASM_DIR)/wasm_backend.o $(WASM_DIR)/wasm_hello.o $(WASM_DIR)/libigni_wasm_os.a -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

$(WASM_M2_OUT): $(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o $(WASM_DIR)/wasm_backend.o \
                $(WASM_DIR)/libigni_wasm_os.a examples/m2_showcase.c examples/m2_showcase_scene.h | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -c examples/m2_showcase.c -o $(WASM_DIR)/wasm_m2_showcase.o
	$(WASM_LD) $(WASM_OPT_LDFLAGS) \
		-z stack-size=1048576 --initial-memory=25165824 --max-memory=67108864 \
		$(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o \
		$(WASM_DIR)/wasm_backend.o $(WASM_DIR)/wasm_m2_showcase.o $(WASM_DIR)/libigni_wasm_os.a -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

$(WASM_M3_OUT): $(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o $(WASM_DIR)/wasm_backend.o \
                $(WASM_DIR)/libigni_wasm_os.a examples/m3_showcase.c examples/m3_showcase_scene.h | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -c examples/m3_showcase.c -o $(WASM_DIR)/wasm_m3_showcase.o
	$(WASM_LD) $(WASM_OPT_LDFLAGS) \
		-z stack-size=1048576 --initial-memory=25165824 --max-memory=67108864 \
		$(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o \
		$(WASM_DIR)/wasm_backend.o $(WASM_DIR)/wasm_m3_showcase.o $(WASM_DIR)/libigni_wasm_os.a -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

# Explicit export list for site/igni_site.wasm: enables --gc-sections dead-code stripping
# while preserving 100% of public Studio SDK C11 APIs + freestanding libc (host ig_wasm_*
# entry points are already exported via __attribute__((export_name(...))) in ig_wasm.c).
WASM_STUDIO_LIBC_EXPORTS := \
	abs atoi calloc free getenv malloc memchr memcmp memcpy memmove memset \
	qsort realloc roundf snprintf strchr strcmp strlen strncmp strstr strtoul vsnprintf
WASM_EMPTY :=
WASM_SPACE := $(WASM_EMPTY) $(WASM_EMPTY)
WASM_SITE_EXCLUDE_REGEX := $(subst $(WASM_SPACE),,^(\
ig_app_run|\
ig_ctx_has_router|ig_ctx_router_dispatch_.*|\
ig_ctx_has_find_win|ig_ctx_find_is_open|ig_find_.*|ig_win_find_peek|\
ig_ctx_has_images|ig_image_update_rgba8|ig_image_create_external|ig_image_flags|ig_image_version|ig_image_is_external|ig_image_compute_fit|ig_image_drain_pending|ig_focus_caret_rect|\
ig_router_handle_external|ig_router_on_chunk_ready|ig_router_on_chunk_error|ig_router_can_back|ig_router_can_forward|ig_router_can_back_sig|ig_router_can_forward_sig|ig_router_scroll_to_anchor|\
ig_a11y_dump_json|ig_a11y_dump_locators_json|ig_a11y_dump_scroll_info_json|\
ig_a11y_find_by_label|ig_a11y_find_by_label_exact|ig_a11y_find_focusable_by_label|\
ig_a11y_pending_changes|ig_a11y_drain_changes|\
ig_a11y_check_focus_obscured|ig_a11y_find_landmark|ig_a11y_perform_action|\
ig_inspector_dump_json|ig_inspector_create|ig_inspector_hovered|\
ig_hints_close|ig_hints_count|ig_hints_create|ig_hints_is_open|ig_hints_key_for_index|ig_hints_open|\
ig_palette_create|ig_palette_match_count|ig_palette_set_query|\
ig_ctx_host_owns_nav_shortcuts|ig_ctx_set_host_owns_nav_shortcuts|ig_ctx_set_shortcut_flags|ig_ctx_set_tab_yield_at_boundary|ig_ctx_shortcut_flags|ig_ctx_tab_yield_at_boundary|\
ig_input_context_menu|ig_input_key_consumed|ig_input_set_mods|ig_event_dispatch|\
ig_w_nav_menu|ig_vec_mesh_.*|ig_icon_tessellate|ig_gpu_tier_name|ig_cursor_name|\
ig_affine_apply_rect|ig_affine_invert_rect|ig_focus_trap_current|ig_focus_step_ex|ig_focus_skip_to_main|ig_focus_is_keyboard_mode|\
ig_trace_write_json|ig_trace_kind_name|ig_trace_set_enabled|ig_trace_is_enabled|\
ig_trace_clear|ig_trace_count|ig_trace_total|ig_trace_get|\
ig_render_plan_init|ig_render_plan_free|ig_render_plan_compile|\
ig_ctx_create|ig_ctx_create_with_alloc|ig_ctx_destroy|ig_ctx_set_backend|\
ig_win_create|ig_win_create_popup|ig_win_destroy|\
ig_input_pointer_move|ig_input_pointer_leave|ig_input_pointer_button|ig_input_wheel|ig_input_wheel_ex|ig_input_key|ig_input_ime_preedit|ig_input_text|ig_input_pointer_down|ig_input_pointer_up|ig_input_nav|ig_input_touch_.*|ig_input_file_drop|\
ig_os_.*|ig_prefs_.*|ig_uri_list_.*|\
ig_date_.*|ig_time_.*|ig_datetime_.*|ig_instant_.*|ig_temporal_.*|\
ig_build_form_field.*|ig_build_combobox|ig_build_number_input|ig_build_date_picker|\
ig_build_menu_bar|ig_build_color_picker|ig_build_avatar|ig_build_chart|ig_color_.*|\
ig_win_set_decoration|ig_win_get_decoration|ig_win_begin_.*|ig_win_minimize|ig_win_set_maximized|ig_win_toggle_maximize|ig_win_set_fullscreen|ig_win_request_close|ig_win_is_maximized|ig_win_is_fullscreen|ig_win_has_ssd|ig_win_sync_os_state|\
ig_async_set_hooks|ig_async_drain|ig_timers_tick|ig_timers_next_wake_ms|ig_anim_tick|\
ig_ctx_has_active_frame_cbs|ig_ctx_report_frame_ms|ig_ctx_tick_frames|ig_ctx_set_gpu_tier|\
ig_layout_set_measurer|ig_layout_set_measurer_w|\
ig_shader_dynamic_scale_can_step_down|ig_shader_get_version|ig_ctx_has_shaders|\
ig_shader_transpile_.*|ig_shader_register_glsl|ig_build_shader_playground.*|\
ig_win_resize|\
ig_theme_commit_pending|ig_theme_set_loader|ig_theme_load_with|ig_theme_init_defaults|ig_theme_high_contrast|ig_theme_set_high_contrast|\
ig_doc_set_preedit|ig_doc_clear_preedit|ig_doc_commit_preedit|ig_doc_preedit|ig_doc_move_.*|ig_doc_backspace|ig_doc_delete_forward|ig_doc_select_word_at|ig_doc_select_line_at|ig_a11y_get_href|ig_ctx_get_selected_text|ig_ctx_has_text_selection|ig_image_info|ig_image_destroy|\
ig_doc_anchor|ig_doc_can_redo|ig_doc_can_undo|ig_doc_copy|ig_doc_copy_range|ig_doc_cut|ig_doc_delete|ig_doc_get_selection|ig_doc_has_selection|ig_doc_insert|ig_doc_insert_at_cursor|ig_doc_line_copy|ig_doc_line_range|ig_doc_loc_to_pos|ig_doc_paste|ig_doc_select_all|\
ig_palette_add_cmd|ig_palette_clear_cmds|ig_palette_close|ig_palette_is_open|\
ig_context_menu_create|ig_context_menu_close|ig_context_menu_is_open|\
ig_tooltip_mgr_create|ig_tooltip_mgr_set_delay_ms|ig_toast_mgr_create|ig_toast_active_count|\
ig_virtual_list_create|ig_virtual_list_last_visible|ig_virtual_list_sync|\
ig_router|ig_router_anchor|ig_router_back|ig_router_forward|ig_router_param|ig_router_path|ig_router_path_signal|ig_router_prefetch|ig_router_set_title|ig_build_router|\
ig_ctx_history|ig_ctx_history_back|ig_ctx_history_can_back_sig|ig_ctx_history_can_forward_sig|ig_ctx_history_forward|ig_ctx_history_push|ig_history_count|\
ig_syntax_highlight_line_by_name|ig_syntax_register_lang|\
ig_tokens_build|ig_tok_font_px|ig_url_is_safe|ig_url_is_safe_href|ig_wcag_luma|\
ig_win_find|ig_win_hints|ig_win_menu|ig_win_palette|ig_win_tooltips|ig_win_dpi_scale|ig_win_is_alive|\
ig_theme_reload|ig_theme_init_preset|ig_theme_preset_name|ig_theme_set_base_font|ig_theme_set_corner_radius|ig_theme_set_reduced_motion|\
ig_node_bp_width_px|ig_node_child_count|ig_node_dirty_mask|ig_node_effective_cursor|ig_node_get_doc|ig_node_get_selected_text|ig_node_get_text_selection|ig_node_insert_before|ig_node_is_text_truncated|ig_node_is_visible|ig_node_prev_sibling|ig_node_remove|ig_node_scope|ig_node_set_text_n|ig_node_set_text_n_paint_only|ig_node_set_text_selectable|ig_node_set_text_selection|ig_node_set_user_id|ig_node_user_id|ig_node_window|\
ig_focus_next|ig_focus_prev|ig_focus_trap_push|ig_focus_trap_pop|ig_hovered_node|ig_is_dragging|ig_effective_cursor|ig_nodes_reserve|ig_reactive_flush|ig_untrack_call|ig_layout_pass_count|ig_layout_stats_reset|ig_timer_active_count|ig_timer_is_alive|ig_anim_active_count|ig_anim_cancel|ig_anim_is_active|ig_async_pending_count|ig_effect_is_alive|ig_gpu_tier_signal|ig_clipboard_get|ig_shader_canvas_set_image|ig_build_icon_button|ig_scroll_by|ig_scroll_by_smooth|ig_scroll_into_view|ig_len_resolve|ig_clamp_rem_px|ig_icon_build_path|ig_calm_motion|ig_set_calm_motion|ig_hash_bytes|ig_str_buf_clear|ig_str_buf_reserve|ig_str_buf_set|ig_str_vfmt|\
ig_find_primary_scroll_y|ig_find_primary_scroll_rec|\
ig_win_tooltips_peek|ig_tooltip_is_visible|ig_tooltip_active_text|ig_tooltip_active_rect|ig_tooltip_active_target|\
ig_build_button_dispatch_|ig_build_icon_button_dispatch_|ig_build_table_dispatch_|\
ig_build_table|ig_table_set_cell_sig|\
ig_build_data_grid|ig_data_grid_.*|\
ig_resource_.*|ig_build_skeleton|ig_build_spinner|ig_build_alert|ig_build_empty_state|\
ig_memo_fmt_.*|ig_fmt_sig|ig_doc_create_in_scope|ig_bind_icon|\
ig_vec_tessellate_fill|ig_vec_tessellate_stroke\
)$$)

$(WASM_SITE_EXPORTS): $(CORE_HEADERS) Makefile | $(WASM_DIR)
	@{ \
		grep -hE '^[a-zA-Z_][a-zA-Z0-9_ *]*ig_[a-zA-Z0-9_]+[[:space:]]*\(' $(CORE_HEADERS) \
			| grep -vE '^[[:space:]]*(static|#|typedef|/\*|\*)' \
			| grep -oE 'ig_[a-zA-Z0-9_]+[[:space:]]*\(' \
			| sed 's/[[:space:]]*($$//' \
			| grep -vE '$(WASM_SITE_EXCLUDE_REGEX)'; \
		for fn in $(WASM_STUDIO_LIBC_EXPORTS) ig_node_layout_ext_ensure ig_strdup_alloc ig_focus_enter_keyboard_mode; do echo "$$fn"; done; \
	} | sort -u | sed 's/^/--export=/' > $@.tmp && mv $@.tmp $@

$(WASM_SITE_OUT): $(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o $(WASM_DIR)/wasm_backend.o \
                  $(WASM_DIR)/libigni_wasm_os.a $(WASM_SITE_EXPORTS) $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -I$(BUILD_DIR) -c examples/flagship_site/main.c -o $(WASM_DIR)/wasm_site.o
	$(WASM_LD) --no-entry --gc-sections @$(WASM_SITE_EXPORTS) --export=__stack_pointer --export-table --growable-table --allow-undefined \
		--strip-all --compress-relocations --merge-data-segments -O2 --lto-O2 \
		-z stack-size=1048576 --initial-memory=33554432 --max-memory=67108864 \
		$(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o \
		$(WASM_DIR)/wasm_backend.o $(WASM_DIR)/wasm_site.o $(WASM_DIR)/libigni_wasm_os.a -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

$(WASM_DIR)/ig_workbench_ui.o: src/workbench/ig_workbench_ui.c $(WORKBENCH_HDR) $(CORE_HEADERS) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -c $< -o $@

$(WASM_DIR)/chunk_workbench_ui.o: src/workbench/ig_workbench_ui.c $(WORKBENCH_HDR) $(CORE_HEADERS) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $@

workbench-wasm-obj: $(WASM_DIR)/ig_workbench_ui.o $(WASM_DIR)/chunk_workbench_ui.o
	@ls -lh $(WASM_DIR)/ig_workbench_ui.o $(WASM_DIR)/chunk_workbench_ui.o

$(WASM_DIR)/chunk_shader_transpile.o: src/core/ig_shader_transpile.c include/igni/core/ig_shader_transpile.h | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $@

$(WASM_DIR)/chunk_shader_playground.o: src/core/ig_shader_playground.c $(CORE_HEADERS) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $@

$(WASM_DIR)/chunk_datagrid.o: src/core/ig_datagrid.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_resource.o: src/core/ig_resource.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_temporal.o: src/core/ig_temporal.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_widgets_v4.o: src/core/ig_widgets_v4.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

site/chunks/igni_site_components.wasm: examples/flagship_site/chunks/chunk_components.c \
                                       $(WASM_DIR)/chunk_datagrid.o $(WASM_DIR)/chunk_resource.o \
                                       $(WASM_DIR)/chunk_temporal.o $(WASM_DIR)/chunk_widgets_v4.o \
                                       $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(CORE_HEADERS) | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	@mkdir -p site/chunks
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $(WASM_DIR)/chunk_components.o
	$(WASM_LD) $(WASM_CHUNK_LDFLAGS) $(WASM_DIR)/chunk_components.o \
		$(WASM_DIR)/chunk_datagrid.o $(WASM_DIR)/chunk_resource.o \
		$(WASM_DIR)/chunk_temporal.o $(WASM_DIR)/chunk_widgets_v4.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

site/chunks/igni_site_shader_pg.wasm: examples/flagship_site/chunks/chunk_shader_pg.c \
                                      $(WASM_DIR)/chunk_shader_transpile.o $(WASM_DIR)/chunk_shader_playground.o \
                                      $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(CORE_HEADERS) | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	@mkdir -p site/chunks
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $(WASM_DIR)/chunk_shader_pg.o
	$(WASM_LD) $(WASM_CHUNK_LDFLAGS) $(WASM_DIR)/chunk_shader_pg.o \
		$(WASM_DIR)/chunk_shader_transpile.o $(WASM_DIR)/chunk_shader_playground.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

site/chunks/igni_site_docs.wasm: examples/flagship_site/chunks/chunk_docs.c \
                                 $(WASM_DIR)/chunk_resource.o $(WASM_DIR)/chunk_temporal.o \
                                 $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(CORE_HEADERS) | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	@mkdir -p site/chunks
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $(WASM_DIR)/chunk_docs.o
	$(WASM_LD) $(WASM_CHUNK_LDFLAGS) $(WASM_DIR)/chunk_docs.o \
		$(WASM_DIR)/chunk_resource.o $(WASM_DIR)/chunk_temporal.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

site/chunks/igni_site_examples.wasm: examples/flagship_site/chunks/chunk_examples.c \
                                     $(WASM_DIR)/chunk_widgets_v4.o \
                                     $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(CORE_HEADERS) | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	@mkdir -p site/chunks
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $(WASM_DIR)/chunk_examples.o
	$(WASM_LD) $(WASM_CHUNK_LDFLAGS) $(WASM_DIR)/chunk_examples.o \
		$(WASM_DIR)/chunk_widgets_v4.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

site/chunks/igni_site_studio.wasm: examples/flagship_site/chunks/chunk_studio.c \
                                   $(WASM_DIR)/chunk_workbench_ui.o $(WASM_DIR)/chunk_shader_transpile.o \
                                   $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(CORE_HEADERS) $(WORKBENCH_HDR) | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	@mkdir -p site/chunks
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $(WASM_DIR)/chunk_studio.o
	$(WASM_LD) $(WASM_CHUNK_LDFLAGS) $(WASM_DIR)/chunk_studio.o \
		$(WASM_DIR)/chunk_workbench_ui.o $(WASM_DIR)/chunk_shader_transpile.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

site/chunks/igni_site_%.wasm: examples/flagship_site/chunks/chunk_%.c $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(CORE_HEADERS) | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	@mkdir -p site/chunks
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $(WASM_DIR)/chunk_$*.o
	$(WASM_LD) $(WASM_CHUNK_LDFLAGS) $(WASM_DIR)/chunk_$*.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

# ── M10: SDK Packaging (make install PREFIX=... DESTDIR=...) ──────────────────
install: $(CORE_LIB) $(NATIVE_LIB) $(FULL_LIB) $(PC_FILE) $(IGNI_BIN)
	@install -d $(DESTDIR)$(PREFIX)/include/igni/core \
		$(DESTDIR)$(PREFIX)/include/igni/backends/vulkan \
		$(DESTDIR)$(PREFIX)/include/igni/backends/wayland \
		$(DESTDIR)$(PREFIX)/include/igni/backends/wasm \
		$(DESTDIR)$(PREFIX)/lib/pkgconfig \
		$(DESTDIR)$(PREFIX)/bin \
		$(DESTDIR)$(PREFIX)/share/igni/skills/igni-craft \
		$(DESTDIR)$(PREFIX)/share/igni/skills/igni-testing \
		$(DESTDIR)$(PREFIX)/share/igni/skills/igni-components \
		$(DESTDIR)$(PREFIX)/share/igni/skills/igni-shaders \
		$(DESTDIR)$(PREFIX)/share/igni/skills/igni-backends \
		$(DESTDIR)$(PREFIX)/share/igni/wasm/wasm_libc \
		$(DESTDIR)$(PREFIX)/share/igni/wasm/shaders/webgpu \
		$(DESTDIR)$(PREFIX)/share/igni/wasm/shaders/webgl2
	@install -m 644 include/igni/igni.h include/igni/short.h $(DESTDIR)$(PREFIX)/include/igni/
	@install -m 644 include/igni/core/*.h $(DESTDIR)$(PREFIX)/include/igni/core/
	@install -m 644 include/igni/backends/*.h $(DESTDIR)$(PREFIX)/include/igni/backends/
	@install -m 644 include/igni/backends/vulkan/*.h $(DESTDIR)$(PREFIX)/include/igni/backends/vulkan/
	@install -m 644 include/igni/backends/wayland/*.h $(DESTDIR)$(PREFIX)/include/igni/backends/wayland/
	@install -m 644 include/igni/backends/wasm/*.h $(DESTDIR)$(PREFIX)/include/igni/backends/wasm/
	@install -m 644 $(CORE_LIB) $(NATIVE_LIB) $(FULL_LIB) $(DESTDIR)$(PREFIX)/lib/
	@sed 's|^prefix=.*|prefix=$(PREFIX)|' $(PC_FILE) > $(DESTDIR)$(PREFIX)/lib/pkgconfig/igni.pc && chmod 644 $(DESTDIR)$(PREFIX)/lib/pkgconfig/igni.pc
	@install -m 755 $(IGNI_BIN) $(DESTDIR)$(PREFIX)/bin/
	@install -m 644 skills/igni-craft/SKILL.md $(DESTDIR)$(PREFIX)/share/igni/skills/igni-craft/
	@install -m 644 skills/igni-testing/SKILL.md $(DESTDIR)$(PREFIX)/share/igni/skills/igni-testing/
	@install -m 644 skills/igni-components/SKILL.md $(DESTDIR)$(PREFIX)/share/igni/skills/igni-components/
	@install -m 644 skills/igni-shaders/SKILL.md $(DESTDIR)$(PREFIX)/share/igni/skills/igni-shaders/
	@install -m 644 skills/igni-backends/SKILL.md $(DESTDIR)$(PREFIX)/share/igni/skills/igni-backends/
	@install -m 644 src/backends/wasm/wasm_libc/*.h $(DESTDIR)$(PREFIX)/share/igni/wasm/wasm_libc/
	@install -m 644 site/igni_host.js $(DESTDIR)$(PREFIX)/share/igni/wasm/
	@install -m 644 shaders/webgpu/*.wgsl $(DESTDIR)$(PREFIX)/share/igni/wasm/shaders/webgpu/
	@install -m 644 shaders/webgl2/*.vert shaders/webgl2/*.frag $(DESTDIR)$(PREFIX)/share/igni/wasm/shaders/webgl2/
	@for obj in wasm_libc.o wasm_core_unity.o wasm_backend.o libigni_wasm_os.a wasm_image_load.o; do \
		if [ -f "$(WASM_SDK_DIR)/$$obj" ]; then \
			install -m 644 "$(WASM_SDK_DIR)/$$obj" "$(DESTDIR)$(PREFIX)/share/igni/wasm/"; \
		fi; \
	done

# ── M10: Comprehensive Pure-C11 CLI Toolchain & SDK Packaging Suite ───────────
TEST_M10_BIN := $(BIN_DIR)/test_m10_tools

$(TEST_M10_BIN): tests/test_m10_tools.c tools/ig_minipng.c tools/ig_minipng.h tools/ig_cdp_bridge.h $(CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) -pthread -Iinclude -Iinclude/igni/core tests/test_m10_tools.c tools/ig_minipng.c $(CORE_LIB) -o $@ -lm

test-m10: tools examples $(FULL_LIB) $(PC_FILE) $(PC_UNINSTALLED_FILE) $(GEN_API_DOCS_BIN) $(GEN_BENCH_BIN) $(TEST_M10_BIN)
	./$(TEST_M10_BIN)

# ── Shared Pure-C11 Workbench UI Suite (gcc, clang, musl, ASan, freestanding wasm32) ─
TEST_WB_BIN   := $(BIN_DIR)/test_workbench_shared
TEST_WB_CLANG := $(BIN_DIR)/test_workbench_shared_clang
TEST_WB_MUSL  := $(BIN_DIR)/test_workbench_shared_musl
TEST_WB_ASAN  := $(BIN_DIR)/test_workbench_shared_asan

$(TEST_WB_BIN): tests/test_workbench_shared.c src/workbench/ig_workbench_ui.c $(WORKBENCH_HDR) $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core tests/test_workbench_shared.c src/workbench/ig_workbench_ui.c $(GCC_CORE_LIB) -o $@ -lm

$(TEST_WB_CLANG): tests/test_workbench_shared.c src/workbench/ig_workbench_ui.c $(WORKBENCH_HDR) $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core tests/test_workbench_shared.c src/workbench/ig_workbench_ui.c $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_WB_MUSL): tests/test_workbench_shared.c src/workbench/ig_workbench_ui.c $(WORKBENCH_HDR) $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core tests/test_workbench_shared.c src/workbench/ig_workbench_ui.c $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_WB_ASAN): tests/test_workbench_shared.c src/workbench/ig_workbench_ui.c $(WORKBENCH_HDR) $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) tests/test_workbench_shared.c src/workbench/ig_workbench_ui.c $(ASAN_CORE_OBJ) -o $@ -lm

test-workbench-shared: $(TEST_WB_BIN) $(TEST_WB_CLANG) $(TEST_WB_MUSL) $(TEST_WB_ASAN) $(WASM_DIR)/ig_workbench_ui.o $(WASM_DIR)/chunk_workbench_ui.o
	./$(TEST_WB_BIN)
	./$(TEST_WB_CLANG)
	./$(TEST_WB_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_WB_ASAN)

# ── Phase 2B: Unified CLI `igni build`/`run`, Workbench Shader Studio & 2D Transforms ─
TEST_P2B_BIN := $(BIN_DIR)/test_build_and_transforms

$(TEST_P2B_BIN): tests/test_build_and_transforms.c $(CORE_LIB) $(NATIVE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $< $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

test-build-transforms: tools musl-tools $(FULL_LIB) $(FLAGSHIP_MOD_SO) wasm-sdk-objs $(TEST_P2B_BIN)
	./$(TEST_P2B_BIN)

# ── Unified `igni check` + `igni audit --explore` Overlay & Contact-Sheet Suite ─
TEST_CHECK_BIN := $(BIN_DIR)/test_igni_check

$(TEST_CHECK_BIN): tests/test_igni_check.c tools/ig_minipng.c tools/ig_minipng.h | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) tests/test_igni_check.c tools/ig_minipng.c -o $@

test-igni-check: tools $(FULL_LIB) $(SITE_APP_BIN) $(TEST_CHECK_BIN)
	./$(TEST_CHECK_BIN)

# ── Pure-C11 Codebase & UI Indexer (`igni index`) Suite (gcc, clang, musl, ASan) ─
TEST_INDEX_BIN   := $(BIN_DIR)/test_igni_index
TEST_INDEX_CLANG := $(BIN_DIR)/test_igni_index_clang
TEST_INDEX_ASAN  := $(BIN_DIR)/test_igni_index_asan

$(TEST_INDEX_BIN): tests/test_igni_index.c tools/igni_index.c | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) tests/test_igni_index.c tools/igni_index.c -o $@

$(TEST_INDEX_CLANG): tests/test_igni_index.c tools/igni_index.c | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) tests/test_igni_index.c tools/igni_index.c -o $@

$(TEST_INDEX_ASAN): tests/test_igni_index.c tools/igni_index.c | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) tests/test_igni_index.c tools/igni_index.c -o $@

test-igni-index: $(IGNI_BIN) $(MUSL_IGNI_BIN) $(TEST_INDEX_BIN) $(TEST_INDEX_CLANG) $(TEST_INDEX_ASAN)
	./$(TEST_INDEX_BIN)
	./$(TEST_INDEX_CLANG)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_INDEX_ASAN)

# ── M12: Blazing-Fast (<10s incremental) Parallel Developer Feedback Loop ────
LINT_FAST_FILES := \
	$(CORE_HEADERS) $(CORE_SRCS) \
	examples/hello_app/main.c examples/sysmon/main.c examples/notes/main.c \
	$(SITE_SRCS)

check-fast: core $(NATIVE_LIB) tools $(SITE_APP_BIN) $(TEST_M1_BIN) $(TEST_WASM_ALLOC_BIN) $(BENCH_M1_BIN) $(TEST_M3_BIN) $(TEST_FIND_BIN) $(TEST_OS_BIN) $(TEST_OS_NATIVE_BIN) $(TEST_IMAGES_BIN) $(TEST_BP_BIN) $(TEST_DG_BIN) $(TEST_W4_BIN)
	./$(TEST_M1_BIN)
	./$(TEST_WASM_ALLOC_BIN)
	./$(BENCH_M1_BIN) --check-budgets
	./$(TEST_M3_BIN)
	./$(TEST_FIND_BIN)
	./$(TEST_OS_BIN)
	./$(TEST_OS_NATIVE_BIN)
	./$(TEST_IMAGES_BIN)
	./$(TEST_BP_BIN)
	./$(TEST_DG_BIN)
	./$(TEST_W4_BIN)
	./$(IGNI_BIN) lint $(LINT_FAST_FILES)
	./$(IGNI_BIN) doctor --check-drift
	./$(IGNI_BIN) verify --bin ./$(SITE_APP_BIN) \
		--view "home:" --view "components:--route #/components" \
		--view "examples:--route #/examples" \
		--view "docs:--route #/docs" --view "studio:--route #/studio" \
		--viewports 310x620,1280x760 --dpi 1.0,1.25 --fonts 14 --themes dark,light

check-explore-hello: $(IGNI_BIN) $(HELLO_APP_BIN)
	./$(IGNI_BIN) audit --bin ./$(HELLO_APP_BIN) --explore --json

check-explore-notes: $(IGNI_BIN) $(NOTES_APP_BIN)
	./$(IGNI_BIN) audit --bin ./$(NOTES_APP_BIN) --explore --json

check-explore-sysmon: $(IGNI_BIN) $(SYSMON_APP_BIN)
	./$(IGNI_BIN) audit --bin ./$(SYSMON_APP_BIN) --paused --explore --json

check-explore-site: $(IGNI_BIN) $(SITE_APP_BIN)
	./$(IGNI_BIN) audit --bin ./$(SITE_APP_BIN) --explore --routes "/,#/manifesto,#/components,#/components/buttons,#/components/selection,#/components/sliders,#/components/text-inputs,#/components/prose,#/components/textarea,#/components/layout-nav,#/components/data-views,#/components/overlays-nav,#/components/shader-canvas,#/components/shader-playground,#/examples,#/examples/topology,#/examples/music-player,#/docs,#/docs/short-syntax,#/benchmarks,#/studio" --json

check-explore: check-explore-hello check-explore-notes check-explore-sysmon check-explore-site

check: check-m1 test-m2 test-m3 test-find test-os-plumbing test-images test-browser-polish test-datagrid-async test-widgets-v4 test-m4 test-m10 check-explore wasm

clean-core:
	rm -rf $(GCC_DIR) $(CLANG_DIR) $(MUSL_DIR) $(ASAN_DIR) $(CORE_LIB) \
		$(TEST_M1_BIN) $(TEST_M1_CLANG) $(TEST_M1_MUSL) $(TEST_M1_ASAN) \
		$(TEST_M3_BIN) $(TEST_M3_CLANG) $(TEST_M3_MUSL) $(TEST_M3_ASAN) \
		$(TEST_FIND_BIN) $(TEST_FIND_CLANG) $(TEST_FIND_MUSL) $(TEST_FIND_ASAN) \
		$(TEST_OS_BIN) $(TEST_OS_CLANG) $(TEST_OS_MUSL) $(TEST_OS_ASAN) \
		$(TEST_OS_NATIVE_BIN) $(TEST_OS_NATIVE_ASAN) \
		$(TEST_IMAGES_BIN) $(TEST_IMAGES_CLANG) $(TEST_IMAGES_MUSL) $(TEST_IMAGES_ASAN) $(TEST_IMAGES_VK_BIN) \
		$(TEST_BP_BIN) $(TEST_BP_CLANG) $(TEST_BP_MUSL) $(TEST_BP_ASAN) \
		$(TEST_DG_BIN) $(TEST_DG_CLANG) $(TEST_DG_MUSL) $(TEST_DG_ASAN) \
		$(TEST_W4_BIN) $(TEST_W4_CLANG) $(TEST_W4_MUSL) $(TEST_W4_ASAN)

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)
