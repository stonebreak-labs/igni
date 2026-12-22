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
VERSION         := $(shell awk '/define IGNITE_UI_VERSION_MAJOR/{M=$$3}/define IGNITE_UI_VERSION_MINOR/{m=$$3}/define IGNITE_UI_VERSION_PATCH/{p=$$3}END{printf "%s.%s.%s",M,m,p}' include/igniteui/core/iui_version.h)

BUILD_DIR  := build
BIN_DIR    := bin
GCC_DIR    := $(BUILD_DIR)/gcc
CLANG_DIR  := $(BUILD_DIR)/clang
MUSL_DIR   := $(BUILD_DIR)/musl
ASAN_DIR   := $(BUILD_DIR)/asan
WASM_DIR   := $(BUILD_DIR)/wasm
SHADER_OUT := $(BUILD_DIR)/shaders
PROTO_OUT  := $(BUILD_DIR)/protocols

# Per-toolchain object dir for $(CC) so gcc / clang / musl / asan / wasm NEVER clobber each other
CC_TAG       := $(notdir $(CC))
CORE_OBJ_DIR := $(BUILD_DIR)/$(CC_TAG)

OPT ?= -O2 -g
STRICT_C11 := -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes
CORE_CFLAGS := $(STRICT_C11) $(OPT) -fPIC -Iinclude -Iinclude/igniteui/core $(CFLAGS)
ASAN_CFLAGS := $(STRICT_C11) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
               -Iinclude -Iinclude/igniteui/core

CORE_LIB       := $(BUILD_DIR)/libigniteui_core.a
GCC_CORE_LIB   := $(GCC_DIR)/libigniteui_core.a
CLANG_CORE_LIB := $(CLANG_DIR)/libigniteui_core.a
MUSL_CORE_OBJ  := $(MUSL_DIR)/musl_core_unity.o
ASAN_CORE_OBJ  := $(ASAN_DIR)/asan_core_unity.o
WASM_CORE_OUT  := $(BUILD_DIR)/igniteui_core.wasm
WASM_CORE_MAX_BYTES := 81920

TEST_M1_BIN    := $(BIN_DIR)/test_m1_core
TEST_M1_CLANG  := $(BIN_DIR)/test_m1_core_clang
TEST_M1_MUSL   := $(BIN_DIR)/test_m1_core_musl
TEST_M1_ASAN   := $(BIN_DIR)/test_m1_core_asan
TEST_WASM_ALLOC_BIN  := $(BIN_DIR)/test_wasm_alloc
TEST_WASM_ALLOC_ASAN := $(BIN_DIR)/test_wasm_alloc_asan
BENCH_M1_BIN   := $(BIN_DIR)/bench_m1_core

CORE_HEADERS := \
	include/igniteui/igniteui.h \
	include/igniteui/core/iui_version.h \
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
	include/igniteui/core/iui_builder.h \
	include/igniteui/core/iui_doc.h \
	include/igniteui/core/iui_shader.h \
	include/igniteui/core/iui_components.h \
	include/igniteui/core/iui_trace.h \
	include/igniteui/core/iui_app.h \
	include/igniteui/core/iui_workbench.h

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
	src/core/iui_builder.c \
	src/core/iui_doc.c \
	src/core/iui_shader.c \
	src/core/iui_components.c \
	src/core/iui_trace.c

CORE_BASES      := $(notdir $(CORE_SRCS:.c=.o))
CORE_OBJS       := $(addprefix $(CORE_OBJ_DIR)/,$(CORE_BASES))
GCC_CORE_OBJS   := $(addprefix $(GCC_DIR)/,$(CORE_BASES))
CLANG_CORE_OBJS := $(addprefix $(CLANG_DIR)/,$(CORE_BASES))

WASM_CORE_CFLAGS := --target=wasm32 -std=c11 -Oz -ffunction-sections -fdata-sections -flto \
                    -fmerge-all-constants -nostdlib -fno-builtin -ffreestanding \
                    -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes \
                    -Isrc/backends/wasm/wasm_libc -Iinclude -Iinclude/igniteui/core
WASM_OPT_LDFLAGS := --no-entry --allow-undefined --gc-sections --strip-all \
                    --compress-relocations --merge-data-segments -O2 --lto-O2
WASM_OPT_FLAGS   := -Oz --enable-bulk-memory --enable-sign-ext --enable-nontrapping-float-to-int \
                    --enable-mutable-globals --enable-multivalue --enable-reference-types

.PHONY: all core core-musl core-wasm tools musl-tools tools-musl bench-tools \
        update-api-docs update-benchmarks update-benchmarks-ci examples release flagship-mod \
        wasm wasm-hello wasm-m2 wasm-m3 wasm-site studio-sdk \
        test-m1 bench-m1 check-m1 check-fast check-explore \
        check-explore-hello check-explore-notes check-explore-sysmon check-explore-site \
        m2 test-m2 test-m3 test-m3-unit test-m3-journeys \
        test-m4 test-m10 pkgconfig install check clean clean-core

all: core tools examples

core: $(CORE_LIB)

$(BUILD_DIR) $(BIN_DIR) $(GCC_DIR) $(CLANG_DIR) $(MUSL_DIR) $(ASAN_DIR) $(WASM_DIR) $(SHADER_OUT) $(PROTO_OUT):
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
$(CORE_OBJ_DIR)/libigniteui_core.a: $(CORE_OBJS) | $(CORE_OBJ_DIR)
	rm -f $@ && ar rcs $@ $(CORE_OBJS)
endif

$(CORE_LIB): $(CORE_OBJ_DIR)/libigniteui_core.a | $(BUILD_DIR)
	cp -f $< $@

# ── M1: Static musl-gcc Single-TU Unity Build ───────────────────────────────
core-musl: $(MUSL_CORE_OBJ)

$(MUSL_CORE_OBJ): src/core/iui_core_unity.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(MUSL_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -Iinclude -Iinclude/igniteui/core -c src/core/iui_core_unity.c -o $@
	@ls -lh $@

# ── M1: Clang ASan+UBSan+LSan Core Unity Object (shared by ASan test suites) ──
$(ASAN_CORE_OBJ): src/core/iui_core_unity.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(ASAN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -c src/core/iui_core_unity.c -o $@

# ── M1: Freestanding wasm32 Core Build + Link + 90 KB Size Budget ───────────
core-wasm: $(WASM_CORE_OUT)

$(WASM_DIR)/wasm_libc.o: src/backends/wasm/wasm_libc.c | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -c $< -o $@

$(WASM_DIR)/wasm_core_unity.o: src/core/iui_core_unity.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -c $< -o $@

$(WASM_DIR)/wasm_backend.o: src/backends/wasm/iui_wasm.c include/igniteui/backends/wasm/iui_wasm.h $(CORE_HEADERS) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -c $< -o $@

$(WASM_CORE_OUT): $(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o tests/wasm_core_smoke.c | $(WASM_DIR) $(BUILD_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -c tests/wasm_core_smoke.c -o $(WASM_DIR)/wasm_core_smoke.o
	$(WASM_LD) $(WASM_OPT_LDFLAGS) \
		-z stack-size=1048576 --initial-memory=16777216 --max-memory=33554432 \
		$(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o $(WASM_DIR)/wasm_core_smoke.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi
	@SZ=$$(stat -c%s $@); echo "core-wasm size: $$SZ bytes (budget <= $(WASM_CORE_MAX_BYTES) bytes)"; \
		test $$SZ -le $(WASM_CORE_MAX_BYTES) || { echo "FAIL: $@ exceeds 80 KB budget ($$SZ > $(WASM_CORE_MAX_BYTES))"; exit 1; }

# ── M1: Pure-C11 Unit Tests & 100k-Node TigerStyle Budget Benchmark ─────────
$(TEST_M1_BIN): tests/test_m1_core.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igniteui/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_M1_CLANG): tests/test_m1_core.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igniteui/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_M1_MUSL): tests/test_m1_core.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igniteui/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_M1_ASAN): tests/test_m1_core.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-m1: $(TEST_M1_BIN)
	./$(TEST_M1_BIN)

$(BENCH_M1_BIN): tests/bench_m1_core.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) -O2 -D_POSIX_C_SOURCE=200809L -Iinclude -Iinclude/igniteui/core $< $(GCC_CORE_LIB) -o $@ -lm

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
WL_PKGS        := wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig libpng
WL_PKGS_NO_PNG := wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig
WL_PROTO_DIR   := $(shell $(PKG_CONF) --variable=pkgdatadir wayland-protocols 2>/dev/null)
WL_CFLAGS      := $(shell $(PKG_CONF) --cflags $(WL_PKGS) 2>/dev/null)
WL_LIBS        := $(shell $(PKG_CONF) --libs $(WL_PKGS) 2>/dev/null) -lm
WL_NO_PNG_CFLAGS := $(shell $(PKG_CONF) --cflags $(WL_PKGS_NO_PNG) 2>/dev/null)
WL_NO_PNG_LIBS   := $(shell $(PKG_CONF) --libs $(WL_PKGS_NO_PNG) 2>/dev/null) -lm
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

$(SHADER_OUT)/%.spv.h: shaders/% | $(SHADER_OUT)
	$(GLSLC) -Os -mfmt=c $< -o $@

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

$(CORE_OBJ_DIR)/%-protocol.o: $(PROTO_OUT)/%-protocol.c $(PROTO_HDRS) | $(CORE_OBJ_DIR)
	$(CC) -std=c11 $(OPT) -fPIC -I$(PROTO_OUT) $(WL_CFLAGS) -c $< -o $@

NATIVE_CFLAGS := $(STRICT_C11) $(OPT) -fPIC -Iinclude -Iinclude/igniteui/core \
                 -Iinclude/igniteui/backends/vulkan -Iinclude/igniteui/backends/wayland \
                 -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS) $(CFLAGS)

$(CORE_OBJ_DIR)/iui_text_atlas.o: src/backends/vulkan/iui_text_atlas.c include/igniteui/backends/vulkan/iui_text_atlas.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(CORE_OBJ_DIR)/iui_vk.o: src/backends/vulkan/iui_vk.c include/igniteui/backends/vulkan/iui_vk.h include/igniteui/backends/vulkan/iui_text_atlas.h $(M2_SPV_HEADERS) $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(CORE_OBJ_DIR)/iui_wayland.o: src/backends/wayland/iui_wayland.c include/igniteui/backends/wayland/iui_wayland.h include/igniteui/backends/vulkan/iui_vk.h include/igniteui/backends/vulkan/iui_text_atlas.h $(PROTO_HDRS) $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

NATIVE_LIB := $(BUILD_DIR)/libigniteui_native.a
FULL_LIB   := $(BUILD_DIR)/libigniteui.a
PC_FILE    := $(BUILD_DIR)/igniteui.pc
NATIVE_OBJS := $(CORE_OBJ_DIR)/iui_text_atlas.o $(CORE_OBJ_DIR)/iui_vk.o $(CORE_OBJ_DIR)/iui_wayland.o $(PROTO_OBJS)

$(NATIVE_LIB): $(NATIVE_OBJS) | $(BUILD_DIR)
	rm -f $@ && ar rcs $@ $(NATIVE_OBJS)

$(FULL_LIB): $(NATIVE_OBJS) $(CORE_OBJS) | $(BUILD_DIR)
	rm -f $@ && ar rcs $@ $(NATIVE_OBJS) $(CORE_OBJS)

$(PC_FILE): Makefile include/igniteui/core/iui_version.h | $(BUILD_DIR)
	@printf '%s\n' \
		'prefix=$(PREFIX)' \
		'exec_prefix=$${prefix}' \
		'libdir=$${exec_prefix}/lib' \
		'includedir=$${prefix}/include' \
		'' \
		'Name: igniteui' \
		'Description: Pure ISO C11 Data-Oriented Retained UI Framework (Stonebreak Labs)' \
		'Version: $(VERSION)' \
		'Requires.private: $(WL_PKGS)' \
		'Libs: -L$${libdir} -ligniteui -lm' \
		'Cflags: -I$${includedir}' > $@

pkgconfig: $(PC_FILE)

# ── M12c: Unified Pure-C11 `igni` CLI (All 10 Commands in ONE Executable) ────
IGNI_BIN       := $(BIN_DIR)/igni
IGNI_OBJ_DIR   := $(CORE_OBJ_DIR)/tools
IGNI_HDR       := tools/igni_cmds.h include/igniteui/core/iui_version.h

GEN_DOC_BLOB_BIN := $(BIN_DIR)/gen_doc_blob
DOC_BLOB_HDR     := $(BUILD_DIR)/igni_doc_blob_z.h
DOC_BLOB_DEPS    := examples/flagship_site/site_docs_data.h \
                    examples/flagship_site/site_components_data.h \
                    examples/flagship_site/site_api_data.h \
                    examples/flagship_site/site_benchmarks_data.h \
                    tools/iui_doc_blob.h tools/iui_minipng.h

$(GEN_DOC_BLOB_BIN): tools/gen_doc_blob.c tools/iui_minipng.c $(DOC_BLOB_DEPS) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 -Iinclude -Iinclude/igniteui/core tools/gen_doc_blob.c tools/iui_minipng.c -o $@

$(DOC_BLOB_HDR): $(GEN_DOC_BLOB_BIN) | $(BUILD_DIR)
	./$(GEN_DOC_BLOB_BIN) $@

IGNI_OBJS := \
	$(IGNI_OBJ_DIR)/igni.o \
	$(IGNI_OBJ_DIR)/iui_minipng.o \
	$(IGNI_OBJ_DIR)/ignite_ui_init.o \
	$(IGNI_OBJ_DIR)/ignite_ui_lint.o \
	$(IGNI_OBJ_DIR)/ignite_ui_verify.o \
	$(IGNI_OBJ_DIR)/ignite_ui_audit.o \
	$(IGNI_OBJ_DIR)/ignite_ui_ctl.o \
	$(IGNI_OBJ_DIR)/ignite_ui_doc.o \
	$(IGNI_OBJ_DIR)/ignite_ui_schema.o \
	$(IGNI_OBJ_DIR)/ignite_ui_doctor.o \
	$(IGNI_OBJ_DIR)/ignite_ui_learn.o \
	$(IGNI_OBJ_DIR)/ignite_ui_workbench.o

$(IGNI_OBJ_DIR):
	@mkdir -p $@

$(IGNI_OBJ_DIR)/igni.o: tools/igni.c $(IGNI_HDR) examples/flagship_site/site_benchmarks_data.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/iui_minipng.o: tools/iui_minipng.c tools/iui_minipng.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/ignite_ui_init.o: tools/ignite_ui_init.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/ignite_ui_lint.o: tools/ignite_ui_lint.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/ignite_ui_verify.o: tools/ignite_ui_verify.c $(IGNI_HDR) tools/iui_minipng.h tools/iui_cdp_bridge.h tools/iui_wasm_verify.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -pthread -c $< -o $@

$(IGNI_OBJ_DIR)/ignite_ui_audit.o: tools/ignite_ui_audit.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) $(PNG_CFLAGS) -c $< -o $@

$(IGNI_OBJ_DIR)/ignite_ui_ctl.o: tools/ignite_ui_ctl.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) $(PNG_CFLAGS) -c $< -o $@

$(IGNI_OBJ_DIR)/ignite_ui_doc.o: tools/ignite_ui_doc.c $(IGNI_HDR) tools/iui_doc_blob.h tools/iui_minipng.h $(DOC_BLOB_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -I$(BUILD_DIR) -c $< -o $@

$(IGNI_OBJ_DIR)/ignite_ui_schema.o: tools/ignite_ui_schema.c $(IGNI_HDR) examples/flagship_site/site_benchmarks_data.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/ignite_ui_doctor.o: tools/ignite_ui_doctor.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/ignite_ui_learn.o: tools/ignite_ui_learn.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

NATIVE_HEADERS := \
	include/igniteui/backends/wayland/iui_wayland.h \
	include/igniteui/backends/vulkan/iui_vk.h \
	include/igniteui/backends/vulkan/iui_text_atlas.h

$(IGNI_OBJ_DIR)/ignite_ui_workbench.o: tools/ignite_ui_workbench.c $(IGNI_HDR) $(CORE_HEADERS) $(NATIVE_HEADERS) | $(IGNI_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(IGNI_BIN): $(IGNI_OBJS) $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) -pthread -rdynamic $(IGNI_OBJS) \
		-Wl,--whole-archive $(CORE_LIB) -Wl,--no-whole-archive \
		$(NATIVE_LIB) -o $@ $(WL_LIBS) -ldl

tools: $(IGNI_BIN)

# ── M12c: Single Portable Static musl `igni` CLI (9 Headless Commands, 0 .so) ─
MUSL_BIN_DIR      := $(BIN_DIR)/musl
MUSL_TOOL_OBJ_DIR := $(MUSL_DIR)/tools
MUSL_IGNI_BIN     := $(MUSL_BIN_DIR)/igni
MUSL_TOOL_CFLAGS  := $(STRICT_C11) -Os -ffunction-sections -fdata-sections \
                     -fno-asynchronous-unwind-tables -fno-unwind-tables \
                     -fmerge-all-constants -fomit-frame-pointer -fno-ident
HOST_ARCH         := $(shell uname -m)
ARM64_PAGE_LDFLAG :=
ifneq ($(filter aarch64 arm64,$(HOST_ARCH)),)
ARM64_PAGE_LDFLAG := -Wl,-z,max-page-size=65536
endif
MUSL_TOOL_LDFLAGS := -static -pthread -Wl,--gc-sections -Wl,--build-id=none $(ARM64_PAGE_LDFLAG) -s

MUSL_IGNI_OBJS := \
	$(MUSL_TOOL_OBJ_DIR)/igni.o \
	$(MUSL_TOOL_OBJ_DIR)/iui_minipng.o \
	$(MUSL_TOOL_OBJ_DIR)/ignite_ui_init.o \
	$(MUSL_TOOL_OBJ_DIR)/ignite_ui_lint.o \
	$(MUSL_TOOL_OBJ_DIR)/ignite_ui_verify.o \
	$(MUSL_TOOL_OBJ_DIR)/ignite_ui_audit.o \
	$(MUSL_TOOL_OBJ_DIR)/ignite_ui_ctl.o \
	$(MUSL_TOOL_OBJ_DIR)/ignite_ui_doc.o \
	$(MUSL_TOOL_OBJ_DIR)/ignite_ui_schema.o \
	$(MUSL_TOOL_OBJ_DIR)/ignite_ui_doctor.o \
	$(MUSL_TOOL_OBJ_DIR)/ignite_ui_learn.o

$(MUSL_BIN_DIR) $(MUSL_TOOL_OBJ_DIR):
	@mkdir -p $@

$(MUSL_TOOL_OBJ_DIR)/igni.o: tools/igni.c $(IGNI_HDR) examples/flagship_site/site_benchmarks_data.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -DIGNI_HEADLESS_ONLY -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/iui_minipng.o: tools/iui_minipng.c tools/iui_minipng.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ignite_ui_init.o: tools/ignite_ui_init.c $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ignite_ui_lint.o: tools/ignite_ui_lint.c $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ignite_ui_verify.o: tools/ignite_ui_verify.c $(IGNI_HDR) tools/iui_minipng.h tools/iui_cdp_bridge.h tools/iui_wasm_verify.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -pthread -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ignite_ui_audit.o: tools/ignite_ui_audit.c $(IGNI_HDR) tools/iui_minipng.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -DIUI_MINIPNG -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ignite_ui_ctl.o: tools/ignite_ui_ctl.c $(IGNI_HDR) tools/iui_minipng.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -DIUI_MINIPNG -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ignite_ui_doc.o: tools/ignite_ui_doc.c $(IGNI_HDR) tools/iui_doc_blob.h tools/iui_minipng.h $(DOC_BLOB_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -I$(BUILD_DIR) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ignite_ui_schema.o: tools/ignite_ui_schema.c $(IGNI_HDR) examples/flagship_site/site_benchmarks_data.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ignite_ui_doctor.o: tools/ignite_ui_doctor.c $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ignite_ui_learn.o: tools/ignite_ui_learn.c $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_IGNI_BIN): $(MUSL_IGNI_OBJS) | $(MUSL_BIN_DIR)
	$(MUSL_CC) $(MUSL_IGNI_OBJS) $(MUSL_TOOL_LDFLAGS) -o $@ -lm

musl-tools: $(MUSL_IGNI_BIN)
	@ls -lh $(MUSL_IGNI_BIN)

tools-musl: musl-tools

# ── M12c: Pure-C11 CLI Latency Benchmark & Budget Gate ───────────────────────
BENCH_TOOLS_BIN := $(BIN_DIR)/bench_tools

$(BENCH_TOOLS_BIN): tools/bench_tools.c | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 $< -o $@

bench-tools: tools $(HELLO_APP_BIN) $(SITE_APP_BIN) $(BENCH_TOOLS_BIN)
	./$(BENCH_TOOLS_BIN)

# ── M2 & M3: Native Examples & Hot-Reload Workbench Module ────────────────────
HELLO_APP_BIN   := $(BIN_DIR)/ignite-ui-hello
SYSMON_APP_BIN  := $(BIN_DIR)/ignite-ui-sysmon
NOTES_APP_BIN   := $(BIN_DIR)/ignite-ui-notes
DEMO_MOD_SO     := $(BUILD_DIR)/demo_mod.so
FLAGSHIP_MOD_SO := $(BUILD_DIR)/flagship_site_mod.so
M2_SHOWCASE_BIN := $(BIN_DIR)/ignite-m2-showcase
M3_SHOWCASE_BIN := $(BIN_DIR)/ignite-m3-showcase
SITE_APP_BIN    := $(BIN_DIR)/ignite-ui-site
TEST_M2_BIN     := $(BIN_DIR)/test_m2_render
TEST_M3_BIN     := $(BIN_DIR)/test_m3_components
TEST_M3_CLANG   := $(BIN_DIR)/test_m3_components_clang
TEST_M3_MUSL    := $(BIN_DIR)/test_m3_components_musl
TEST_M3_ASAN    := $(BIN_DIR)/test_m3_components_asan
TEST_M3_J_BIN   := $(BIN_DIR)/test_m3_journeys
TEST_M4_BIN     := $(BIN_DIR)/test_m4_site
TEST_SITE_ASAN  := $(BIN_DIR)/test_site_churn_asan

EMBED_STR_BIN := $(BIN_DIR)/iui-embed-str
$(EMBED_STR_BIN): tools/iui_embed_str.c | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) $< -o $@

SITE_NATIVE_SHADER_HDRS := \
	$(SHADER_OUT)/music_viz.frag.spv.h \
	$(SHADER_OUT)/stonebreak_bg.frag.spv.h \
	$(SHADER_OUT)/stage_dots.frag.spv.h

SITE_WASM_SHADER_HDRS := \
	$(SHADER_OUT)/music_viz_web.h \
	$(SHADER_OUT)/stonebreak_bg_web.h \
	$(SHADER_OUT)/stage_dots_web.h

M2_TEST_SHADER_HDRS := \
	$(SHADER_OUT)/music_viz.frag.spv.h \
	$(SHADER_OUT)/nocturne_hero.frag.spv.h

$(SHADER_OUT)/music_viz.frag.spv.h: examples/flagship_site/shaders/music_viz.frag | $(SHADER_OUT)
	$(GLSLC) -Os -mfmt=c $< -o $@

$(SHADER_OUT)/music_viz_web.h: $(EMBED_STR_BIN) examples/flagship_site/shaders/music_viz.wgsl examples/flagship_site/shaders/music_viz_webgl2.frag | $(SHADER_OUT)
	./$(EMBED_STR_BIN) $@ k_music_viz_wgsl examples/flagship_site/shaders/music_viz.wgsl k_music_viz_webgl2 examples/flagship_site/shaders/music_viz_webgl2.frag

$(SHADER_OUT)/nocturne_hero.frag.spv.h: examples/flagship_site/shaders/nocturne_hero.frag | $(SHADER_OUT)
	$(GLSLC) -Os -mfmt=c $< -o $@

$(SHADER_OUT)/nocturne_hero_web.h: $(EMBED_STR_BIN) examples/flagship_site/shaders/nocturne_hero.wgsl examples/flagship_site/shaders/nocturne_hero_webgl2.frag | $(SHADER_OUT)
	./$(EMBED_STR_BIN) $@ k_nocturne_hero_wgsl examples/flagship_site/shaders/nocturne_hero.wgsl k_nocturne_hero_webgl2 examples/flagship_site/shaders/nocturne_hero_webgl2.frag

$(SHADER_OUT)/stonebreak_bg.frag.spv.h: examples/flagship_site/shaders/stonebreak_bg.frag | $(SHADER_OUT)
	$(GLSLC) -Os -mfmt=c $< -o $@

$(SHADER_OUT)/stonebreak_bg_web.h: $(EMBED_STR_BIN) examples/flagship_site/shaders/stonebreak_bg.wgsl examples/flagship_site/shaders/stonebreak_bg_webgl2.frag | $(SHADER_OUT)
	./$(EMBED_STR_BIN) $@ k_stonebreak_bg_wgsl examples/flagship_site/shaders/stonebreak_bg.wgsl k_stonebreak_bg_webgl2 examples/flagship_site/shaders/stonebreak_bg_webgl2.frag

$(SHADER_OUT)/stage_dots.frag.spv.h: examples/flagship_site/shaders/stage_dots.frag | $(SHADER_OUT)
	$(GLSLC) -Os -mfmt=c $< -o $@

$(SHADER_OUT)/stage_dots_web.h: $(EMBED_STR_BIN) examples/flagship_site/shaders/stage_dots.wgsl examples/flagship_site/shaders/stage_dots_webgl2.frag | $(SHADER_OUT)
	./$(EMBED_STR_BIN) $@ k_stage_dots_wgsl examples/flagship_site/shaders/stage_dots.wgsl k_stage_dots_webgl2 examples/flagship_site/shaders/stage_dots_webgl2.frag

SITE_SRCS := \
	examples/flagship_site/main.c \
	examples/flagship_site/site_state.h \
	examples/flagship_site/site_music_viz.h \
	examples/flagship_site/site_nocturne.h \
	examples/flagship_site/site_stonebreak_bg.h \
	examples/flagship_site/site_stage_dots.h \
	examples/flagship_site/site_docs_data.h \
	examples/flagship_site/site_api_data.h \
	examples/flagship_site/site_components_data.h \
	examples/flagship_site/site_studio_templates.h \
	examples/flagship_site/site_studio_compiler.h \
	examples/flagship_site/site_view_home.h \
	examples/flagship_site/site_view_manifesto.h \
	examples/flagship_site/site_view_components.h \
	examples/flagship_site/site_view_examples.h \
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
	$(CC) $(STRICT_C11) $(OPT) -fPIC -shared -Iinclude -Iinclude/igniteui/core $< -o $@

$(FLAGSHIP_MOD_SO): examples/flagship_site/flagship_mod.c $(SITE_SRCS) $(SITE_NATIVE_SHADER_HDRS) $(CORE_HEADERS) | $(BUILD_DIR)
	$(CC) $(STRICT_C11) $(OPT) -fPIC -shared -Iinclude -Iinclude/igniteui/core -I$(BUILD_DIR) $< -o $@ -lm -ldl

$(M2_SHOWCASE_BIN): examples/m2_showcase.c examples/m2_showcase_scene.h $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) examples/m2_showcase.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(M3_SHOWCASE_BIN): examples/m3_showcase.c examples/m3_showcase_scene.h $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) examples/m3_showcase.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(SITE_APP_BIN): $(SITE_SRCS) $(SITE_NATIVE_SHADER_HDRS) $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) -rdynamic examples/flagship_site/main.c \
		-Wl,--whole-archive $(CORE_LIB) -Wl,--no-whole-archive \
		$(NATIVE_LIB) -o $@ $(WL_LIBS) -ldl

# ── Size-Optimized LTO Dead-Code-Stripped Native Linux Release Binaries ───────
REL_DIR        := $(BUILD_DIR)/release
REL_BIN_DIR    := $(BIN_DIR)/release
REL_CORE_FLAGS := $(STRICT_C11) -Os -flto=auto -ffunction-sections -fdata-sections \
                  -fno-asynchronous-unwind-tables -fno-unwind-tables -fmerge-all-constants -fomit-frame-pointer \
                  -Iinclude -Iinclude/igniteui/core
REL_NAT_FLAGS  := $(STRICT_C11) -Os -flto=auto -ffunction-sections -fdata-sections \
                  -fno-asynchronous-unwind-tables -fno-unwind-tables -fmerge-all-constants -fomit-frame-pointer -DIUI_NO_CTL \
                  -Iinclude -Iinclude/igniteui/core \
                  -Iinclude/igniteui/backends/vulkan -Iinclude/igniteui/backends/wayland \
                  -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_NO_PNG_CFLAGS)
REL_LDFLAGS    := -Os -flto=auto -Wl,--gc-sections -Wl,--as-needed -Wl,--build-id=none $(ARM64_PAGE_LDFLAG) -s

REL_PROTO_OBJS := $(patsubst $(PROTO_OUT)/%.c,$(REL_DIR)/%.o,$(PROTO_SRCS))
REL_CORE_OBJ   := $(REL_DIR)/iui_core_unity.o
REL_NAT_OBJS   := $(REL_DIR)/iui_text_atlas.o $(REL_DIR)/iui_vk.o $(REL_DIR)/iui_wayland.o $(REL_PROTO_OBJS)

REL_HELLO_BIN  := $(REL_BIN_DIR)/ignite-ui-hello
REL_SITE_BIN   := $(REL_BIN_DIR)/ignite-ui-site
REL_NOTES_BIN  := $(REL_BIN_DIR)/ignite-ui-notes
REL_SYSMON_BIN := $(REL_BIN_DIR)/ignite-ui-sysmon

$(REL_DIR) $(REL_BIN_DIR):
	@mkdir -p $@

$(REL_DIR)/%-protocol.o: $(PROTO_OUT)/%-protocol.c $(PROTO_HDRS) | $(REL_DIR)
	$(CC) -std=c11 -Os -flto=auto -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables -fno-unwind-tables -I$(PROTO_OUT) $(WL_NO_PNG_CFLAGS) -c $< -o $@

$(REL_CORE_OBJ): src/core/iui_core_unity.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(REL_DIR)
	$(CC) $(REL_CORE_FLAGS) -c $< -o $@

$(REL_DIR)/iui_text_atlas.o: src/backends/vulkan/iui_text_atlas.c include/igniteui/backends/vulkan/iui_text_atlas.h $(CORE_HEADERS) | $(REL_DIR)
	$(CC) $(REL_NAT_FLAGS) -c $< -o $@

$(REL_DIR)/iui_vk.o: src/backends/vulkan/iui_vk.c include/igniteui/backends/vulkan/iui_vk.h include/igniteui/backends/vulkan/iui_text_atlas.h $(M2_SPV_HEADERS) $(CORE_HEADERS) | $(REL_DIR)
	$(CC) $(REL_NAT_FLAGS) -c $< -o $@

$(REL_DIR)/iui_wayland.o: src/backends/wayland/iui_wayland.c include/igniteui/backends/wayland/iui_wayland.h include/igniteui/backends/vulkan/iui_vk.h include/igniteui/backends/vulkan/iui_text_atlas.h $(PROTO_HDRS) $(CORE_HEADERS) | $(REL_DIR)
	$(CC) $(REL_NAT_FLAGS) -c $< -o $@

$(REL_HELLO_BIN): examples/hello_app/main.c $(REL_CORE_OBJ) $(REL_NAT_OBJS) | $(REL_BIN_DIR)
	$(CC) $(REL_NAT_FLAGS) $< $(REL_NAT_OBJS) $(REL_CORE_OBJ) $(REL_LDFLAGS) -o $@ $(WL_NO_PNG_LIBS)

$(REL_SITE_BIN): $(SITE_SRCS) $(SITE_NATIVE_SHADER_HDRS) $(REL_CORE_OBJ) $(REL_NAT_OBJS) | $(REL_BIN_DIR)
	$(CC) $(REL_NAT_FLAGS) -rdynamic examples/flagship_site/main.c $(REL_NAT_OBJS) $(REL_CORE_OBJ) $(REL_LDFLAGS) -o $@ $(WL_NO_PNG_LIBS) -ldl

$(REL_NOTES_BIN): examples/notes/main.c $(REL_CORE_OBJ) $(REL_NAT_OBJS) | $(REL_BIN_DIR)
	$(CC) $(REL_NAT_FLAGS) $< $(REL_NAT_OBJS) $(REL_CORE_OBJ) $(REL_LDFLAGS) -o $@ $(WL_NO_PNG_LIBS)

$(REL_SYSMON_BIN): examples/sysmon/main.c $(REL_CORE_OBJ) $(REL_NAT_OBJS) | $(REL_BIN_DIR)
	$(CC) $(REL_NAT_FLAGS) $< $(REL_NAT_OBJS) $(REL_CORE_OBJ) $(REL_LDFLAGS) -o $@ $(WL_NO_PNG_LIBS)

release: $(REL_HELLO_BIN) $(REL_SITE_BIN) $(REL_NOTES_BIN) $(REL_SYSMON_BIN)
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
	$(CC) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igniteui/core $(PNG_CFLAGS) $< $(CORE_LIB) -o $@ $(PNG_LIBS) -lm

$(TEST_SITE_ASAN): tests/test_site_churn_asan.c $(SITE_SRCS) $(SITE_NATIVE_SHADER_HDRS) $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -I$(BUILD_DIR) -rdynamic tests/test_site_churn_asan.c $(ASAN_CORE_OBJ) -o $@ -lm -ldl

test-m4: tools examples flagship-mod $(TEST_M4_BIN) $(TEST_SITE_ASAN)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_SITE_ASAN)
	./$(TEST_M4_BIN)

$(TEST_M2_BIN): tests/test_m2_render.c examples/m2_showcase_scene.h examples/flagship_site/site_music_viz.h examples/flagship_site/site_nocturne.h $(M2_TEST_SHADER_HDRS) $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) tests/test_m2_render.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

m2: $(M2_SHOWCASE_BIN)

test-m2: $(TEST_M2_BIN)
	./$(TEST_M2_BIN)

# ── M3: Pure-C11 Unit Tests (gcc, clang, static musl-gcc, ASan+UBSan+LSan) ───
$(TEST_M3_BIN): tests/test_m3_components.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igniteui/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_M3_CLANG): tests/test_m3_components.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igniteui/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_M3_MUSL): tests/test_m3_components.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igniteui/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_M3_ASAN): tests/test_m3_components.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

$(TEST_M3_J_BIN): tests/test_m3_journeys.c include/igniteui/core/iui_version.h | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) -Iinclude $(PNG_CFLAGS) $< -o $@ $(PNG_LIBS) -lm

test-m3-unit: $(TEST_M3_BIN) $(TEST_M3_CLANG) $(TEST_M3_MUSL) $(TEST_M3_ASAN)
	./$(TEST_M3_BIN)
	./$(TEST_M3_CLANG)
	./$(TEST_M3_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_M3_ASAN)

test-m3-journeys: tools examples $(TEST_M3_J_BIN)
	./$(TEST_M3_J_BIN)

test-m3: test-m3-unit test-m3-journeys

# ── Freestanding wasm32 Showcases (WebGPU WGSL + WebGL2 GLSL ES 3.00) ────────
WASM_HELLO_OUT := site/ignite_hello.wasm
WASM_M2_OUT    := site/ignite_m2.wasm
WASM_M3_OUT    := site/ignite_m3.wasm
WASM_SITE_OUT  := site/ignite_site.wasm

wasm-hello: $(WASM_HELLO_OUT)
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
		usr/include/igniteui/igniteui.h=include/igniteui/igniteui.h \
		$(foreach f,$(wildcard include/igniteui/core/*.h),usr/include/igniteui/core/$(notdir $(f))=$(f)) \
		$(foreach f,$(wildcard src/backends/wasm/studio_inc/*.h),usr/include/$(notdir $(f))=$(f)) \
		usr/include/sys/types.h=src/backends/wasm/studio_inc/sys/types.h

studio-sdk: $(STUDIO_SDK_JSON)

wasm-site: $(WASM_SITE_OUT) $(STUDIO_SDK_JSON)
	@mkdir -p site/shaders/webgpu site/shaders/webgl2
	@cp -f shaders/webgpu/*.wgsl site/shaders/webgpu/
	@cp -f shaders/webgl2/*.vert shaders/webgl2/*.frag site/shaders/webgl2/
	@ls -lh $(WASM_SITE_OUT) $(STUDIO_SDK_JSON) site/studio/cc.wasm

wasm: core-wasm wasm-hello wasm-m2 wasm-m3 wasm-site

$(WASM_HELLO_OUT): $(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o $(WASM_DIR)/wasm_backend.o \
                   examples/hello_app/main.c | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -c examples/hello_app/main.c -o $(WASM_DIR)/wasm_hello.o
	$(WASM_LD) $(WASM_OPT_LDFLAGS) \
		-z stack-size=1048576 --initial-memory=25165824 --max-memory=67108864 \
		$(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o \
		$(WASM_DIR)/wasm_backend.o $(WASM_DIR)/wasm_hello.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

$(WASM_M2_OUT): $(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o $(WASM_DIR)/wasm_backend.o \
                examples/m2_showcase.c examples/m2_showcase_scene.h | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -c examples/m2_showcase.c -o $(WASM_DIR)/wasm_m2_showcase.o
	$(WASM_LD) $(WASM_OPT_LDFLAGS) \
		-z stack-size=1048576 --initial-memory=25165824 --max-memory=67108864 \
		$(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o \
		$(WASM_DIR)/wasm_backend.o $(WASM_DIR)/wasm_m2_showcase.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

$(WASM_M3_OUT): $(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o $(WASM_DIR)/wasm_backend.o \
                examples/m3_showcase.c examples/m3_showcase_scene.h | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -c examples/m3_showcase.c -o $(WASM_DIR)/wasm_m3_showcase.o
	$(WASM_LD) $(WASM_OPT_LDFLAGS) \
		-z stack-size=1048576 --initial-memory=25165824 --max-memory=67108864 \
		$(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o \
		$(WASM_DIR)/wasm_backend.o $(WASM_DIR)/wasm_m3_showcase.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

# Explicit export list for site/ignite_site.wasm: enables --gc-sections dead-code stripping
# while preserving 100% of public Studio SDK C11 APIs + freestanding libc (host iui_wasm_*
# entry points are already exported via __attribute__((export_name(...))) in iui_wasm.c).
WASM_SITE_EXPORTS := $(WASM_DIR)/site_exports.rsp
WASM_STUDIO_LIBC_EXPORTS := \
	abs atoi calloc free getenv malloc memchr memcmp memcpy memmove memset \
	qsort realloc snprintf strchr strcmp strlen strncmp strstr strtoul vsnprintf
WASM_SITE_EXCLUDE_REGEX := ^(\
iui_app_run|\
iui_a11y_dump_json|iui_a11y_dump_locators_json|iui_a11y_dump_scroll_info_json|\
iui_a11y_find_by_label|iui_a11y_find_by_label_exact|iui_a11y_find_focusable_by_label|\
iui_a11y_pending_changes|iui_a11y_drain_changes|\
iui_inspector_dump_json|\
iui_trace_write_json|iui_trace_kind_name|iui_trace_set_enabled|iui_trace_is_enabled|\
iui_trace_clear|iui_trace_count|iui_trace_total|iui_trace_get|\
iui_render_plan_init|iui_render_plan_free|iui_render_plan_compile|\
iui_ctx_create|iui_ctx_create_with_alloc|iui_ctx_destroy|iui_ctx_set_backend|iui_ctx_backend|iui_ctx_set_pointer_intercept|\
iui_win_create|iui_win_create_popup|iui_win_destroy|\
iui_input_pointer_move|iui_input_pointer_leave|iui_input_pointer_button|iui_input_wheel|iui_input_key|iui_input_ime_preedit|\
iui_frame_begin|iui_frame_end|\
iui_async_set_hooks|iui_async_drain|iui_timers_tick|iui_timers_next_wake_ms|iui_anim_tick|\
iui_layout_set_measurer|\
iui_theme_commit_pending|iui_theme_set_loader|iui_theme_load_with|iui_theme_init_defaults|\
iui_find_primary_scroll_y|iui_find_primary_scroll_rec|\
iui_win_tooltips_peek|iui_tooltip_is_visible|iui_tooltip_active_text|iui_tooltip_active_rect|iui_tooltip_active_target|\
iui_vec_tessellate_fill|iui_vec_tessellate_stroke|\
iui_history_init|iui_history_free|iui_history_push|iui_history_back|iui_history_forward|\
iui_history_current|iui_history_can_back|iui_history_can_forward|iui_history_count|\
iui_ctx_history|iui_ctx_history_push|iui_ctx_history_back|iui_ctx_history_forward|\
iui_ctx_history_current|iui_ctx_history_can_back_sig|iui_ctx_history_can_forward_sig\
)$$

$(WASM_SITE_EXPORTS): $(CORE_HEADERS) Makefile | $(WASM_DIR)
	@{ \
		grep -hE '^[a-zA-Z_][a-zA-Z0-9_ *]*iui_[a-zA-Z0-9_]+[[:space:]]*\(' $(CORE_HEADERS) \
			| grep -vE '^[[:space:]]*(static|#|typedef|/\*|\*)' \
			| grep -oE 'iui_[a-zA-Z0-9_]+[[:space:]]*\(' \
			| sed 's/[[:space:]]*($$//' \
			| grep -vE '$(WASM_SITE_EXCLUDE_REGEX)'; \
		for fn in $(WASM_STUDIO_LIBC_EXPORTS); do echo "$$fn"; done; \
	} | sort -u | sed 's/^/--export=/' > $@.tmp && mv $@.tmp $@

$(WASM_SITE_OUT): $(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o $(WASM_DIR)/wasm_backend.o \
                  $(WASM_SITE_EXPORTS) $(SITE_SRCS) $(SITE_WASM_SHADER_HDRS) | $(WASM_DIR)
	@test -n "$(WASM_LD)" || { echo "ERROR: wasm-ld / rust-lld not found"; exit 1; }
	$(CLANG) $(WASM_CORE_CFLAGS) -I$(BUILD_DIR) -c examples/flagship_site/main.c -o $(WASM_DIR)/wasm_site.o
	$(WASM_LD) --no-entry --gc-sections @$(WASM_SITE_EXPORTS) --export-table --growable-table --allow-undefined \
		--strip-all --compress-relocations --merge-data-segments -O2 --lto-O2 \
		-z stack-size=1048576 --initial-memory=33554432 --max-memory=67108864 \
		$(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o \
		$(WASM_DIR)/wasm_backend.o $(WASM_DIR)/wasm_site.o -o $@
	@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) "$@" -o "$@.opt" && mv "$@.opt" "$@"; fi

# ── M10: SDK Packaging (make install PREFIX=... DESTDIR=...) ──────────────────
install: $(CORE_LIB) $(NATIVE_LIB) $(FULL_LIB) $(PC_FILE) $(IGNI_BIN)
	@install -d $(DESTDIR)$(PREFIX)/include/igniteui/core \
		$(DESTDIR)$(PREFIX)/include/igniteui/backends/vulkan \
		$(DESTDIR)$(PREFIX)/include/igniteui/backends/wayland \
		$(DESTDIR)$(PREFIX)/include/igniteui/backends/wasm \
		$(DESTDIR)$(PREFIX)/lib/pkgconfig \
		$(DESTDIR)$(PREFIX)/bin \
		$(DESTDIR)$(PREFIX)/share/ignite-ui/skills/ignite-ui-craft \
		$(DESTDIR)$(PREFIX)/share/ignite-ui/skills/ignite-ui-testing \
		$(DESTDIR)$(PREFIX)/share/ignite-ui/skills/ignite-ui-components \
		$(DESTDIR)$(PREFIX)/share/ignite-ui/skills/ignite-ui-backends
	@install -m 644 include/igniteui/igniteui.h $(DESTDIR)$(PREFIX)/include/igniteui/
	@install -m 644 include/igniteui/core/*.h $(DESTDIR)$(PREFIX)/include/igniteui/core/
	@install -m 644 include/igniteui/backends/vulkan/*.h $(DESTDIR)$(PREFIX)/include/igniteui/backends/vulkan/
	@install -m 644 include/igniteui/backends/wayland/*.h $(DESTDIR)$(PREFIX)/include/igniteui/backends/wayland/
	@install -m 644 include/igniteui/backends/wasm/*.h $(DESTDIR)$(PREFIX)/include/igniteui/backends/wasm/
	@install -m 644 $(CORE_LIB) $(NATIVE_LIB) $(FULL_LIB) $(DESTDIR)$(PREFIX)/lib/
	@install -m 644 $(PC_FILE) $(DESTDIR)$(PREFIX)/lib/pkgconfig/igniteui.pc
	@install -m 755 $(IGNI_BIN) $(DESTDIR)$(PREFIX)/bin/
	@install -m 644 skills/ignite-ui-craft/SKILL.md $(DESTDIR)$(PREFIX)/share/ignite-ui/skills/ignite-ui-craft/
	@install -m 644 skills/ignite-ui-testing/SKILL.md $(DESTDIR)$(PREFIX)/share/ignite-ui/skills/ignite-ui-testing/
	@install -m 644 skills/ignite-ui-components/SKILL.md $(DESTDIR)$(PREFIX)/share/ignite-ui/skills/ignite-ui-components/
	@install -m 644 skills/ignite-ui-backends/SKILL.md $(DESTDIR)$(PREFIX)/share/ignite-ui/skills/ignite-ui-backends/

# ── M10: Comprehensive Pure-C11 CLI Toolchain & SDK Packaging Suite ───────────
TEST_M10_BIN := $(BIN_DIR)/test_m10_tools

$(TEST_M10_BIN): tests/test_m10_tools.c tools/iui_minipng.c tools/iui_minipng.h tools/iui_cdp_bridge.h $(CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) -pthread -Iinclude -Iinclude/igniteui/core tests/test_m10_tools.c tools/iui_minipng.c $(CORE_LIB) -o $@ -lm

test-m10: tools examples $(FULL_LIB) $(PC_FILE) $(GEN_API_DOCS_BIN) $(GEN_BENCH_BIN) $(TEST_M10_BIN)
	./$(TEST_M10_BIN)

# ── M12: Blazing-Fast (<10s incremental) Parallel Developer Feedback Loop ────
LINT_FAST_FILES := \
	$(CORE_HEADERS) $(CORE_SRCS) \
	examples/hello_app/main.c examples/sysmon/main.c examples/notes/main.c \
	$(SITE_SRCS)

check-fast: core $(NATIVE_LIB) tools $(SITE_APP_BIN) $(TEST_M1_BIN) $(TEST_WASM_ALLOC_BIN) $(BENCH_M1_BIN) $(TEST_M3_BIN)
	./$(TEST_M1_BIN)
	./$(TEST_WASM_ALLOC_BIN)
	./$(BENCH_M1_BIN) --check-budgets
	./$(TEST_M3_BIN)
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
	./$(IGNI_BIN) audit --bin ./$(SITE_APP_BIN) --explore --routes "/,#/manifesto,#/components,#/components/buttons,#/components/selection,#/components/sliders,#/components/text-inputs,#/components/prose,#/components/textarea,#/components/layout-nav,#/components/data-views,#/components/overlays-nav,#/components/shader-canvas,#/examples,#/examples/topology,#/examples/music-player,#/docs,#/benchmarks,#/studio" --json

check-explore: check-explore-hello check-explore-notes check-explore-sysmon check-explore-site

check: check-m1 test-m2 test-m3 test-m4 test-m10 check-explore wasm

clean-core:
	rm -rf $(GCC_DIR) $(CLANG_DIR) $(MUSL_DIR) $(ASAN_DIR) $(CORE_LIB) \
		$(TEST_M1_BIN) $(TEST_M1_CLANG) $(TEST_M1_MUSL) $(TEST_M1_ASAN) \
		$(TEST_M3_BIN) $(TEST_M3_CLANG) $(TEST_M3_MUSL) $(TEST_M3_ASAN)

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)
