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

HOST_ARCH         := $(shell uname -m)
ARM64_PAGE_LDFLAG :=
X86_NOSEP_LDFLAG  :=
ifneq ($(filter aarch64 arm64,$(HOST_ARCH)),)
ARM64_PAGE_LDFLAG := -Wl,-z,max-page-size=65536
else ifneq ($(filter x86_64 amd64,$(HOST_ARCH)),)
X86_NOSEP_LDFLAG  := -Wl,-z,noseparate-code
endif

# Per-toolchain object dir for $(CC) so gcc / clang / musl / asan / wasm NEVER clobber each other
CC_TAG       := $(notdir $(CC))
CORE_OBJ_DIR := $(BUILD_DIR)/$(CC_TAG)

OPT ?= -O2 -g
STRICT_C11 := -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes
CORE_CFLAGS := $(STRICT_C11) $(OPT) -fPIC -Iinclude -Iinclude/igni/core $(CFLAGS)
ASAN_CFLAGS := $(STRICT_C11) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
               -Iinclude -Iinclude/igni/core

CORE_LIB       := $(BUILD_DIR)/libigni_core.a
NATIVE_LIB     := $(BUILD_DIR)/libigni_native.a
FULL_LIB       := $(BUILD_DIR)/libigni.a
RELEASE_LIB    := $(BUILD_DIR)/libigni_release.a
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
TEST_AGENT_BIN       := $(BIN_DIR)/test_agent
TEST_AGENT_CLANG     := $(BIN_DIR)/test_agent_clang
TEST_AGENT_MUSL      := $(BIN_DIR)/test_agent_musl
TEST_AGENT_ASAN      := $(BIN_DIR)/test_agent_asan
TEST_V5_M1A_BIN      := $(BIN_DIR)/test_v5_m1a
TEST_V5_M1A_CLANG    := $(BIN_DIR)/test_v5_m1a_clang
TEST_V5_M1A_MUSL     := $(BIN_DIR)/test_v5_m1a_musl
TEST_V5_M1A_ASAN     := $(BIN_DIR)/test_v5_m1a_asan
TEST_V5_M1B_BIN      := $(BIN_DIR)/test_v5_m1b
TEST_V5_M1B_CLANG    := $(BIN_DIR)/test_v5_m1b_clang
TEST_V5_M1B_MUSL     := $(BIN_DIR)/test_v5_m1b_musl
TEST_V5_M1B_ASAN     := $(BIN_DIR)/test_v5_m1b_asan
TEST_V5_M2_SL_BIN    := $(BIN_DIR)/test_v5_m2_slider
TEST_V5_M2_SL_CLANG  := $(BIN_DIR)/test_v5_m2_slider_clang
TEST_V5_M2_SL_MUSL   := $(BIN_DIR)/test_v5_m2_slider_musl
TEST_V5_M2_SL_ASAN   := $(BIN_DIR)/test_v5_m2_slider_asan
TEST_V5_M2_DUAL_BIN   := $(BIN_DIR)/test_v5_m2_dual_tex
TEST_V5_M2_DUAL_CLANG := $(BIN_DIR)/test_v5_m2_dual_tex_clang
TEST_V5_M2_DUAL_MUSL  := $(BIN_DIR)/test_v5_m2_dual_tex_musl
TEST_V5_M2_DUAL_ASAN  := $(BIN_DIR)/test_v5_m2_dual_tex_asan
TEST_V5_M2_DUAL_VK    := $(BIN_DIR)/test_v5_m2_dual_tex_vk
TEST_V5_M2C_BIN      := $(BIN_DIR)/test_v5_m2_canvas
TEST_V5_M2C_CLANG    := $(BIN_DIR)/test_v5_m2_canvas_clang
TEST_V5_M2C_MUSL     := $(BIN_DIR)/test_v5_m2_canvas_musl
TEST_V5_M2C_ASAN     := $(BIN_DIR)/test_v5_m2_canvas_asan
TEST_V5_M2_LI_BIN    := $(BIN_DIR)/test_v5_m2_listitem
TEST_V5_M2_LI_CLANG  := $(BIN_DIR)/test_v5_m2_listitem_clang
TEST_V5_M2_LI_MUSL   := $(BIN_DIR)/test_v5_m2_listitem_musl
TEST_V5_M2_LI_ASAN   := $(BIN_DIR)/test_v5_m2_listitem_asan
TEST_V5_M2_IC_BIN    := $(BIN_DIR)/test_v5_m2_icons
TEST_V5_M2_IC_CLANG  := $(BIN_DIR)/test_v5_m2_icons_clang
TEST_V5_M2_IC_MUSL   := $(BIN_DIR)/test_v5_m2_icons_musl
TEST_V5_M2_IC_ASAN   := $(BIN_DIR)/test_v5_m2_icons_asan
TEST_V5_M2_DND_BIN   := $(BIN_DIR)/test_v5_m2_dnd
TEST_V5_M2_DND_CLANG := $(BIN_DIR)/test_v5_m2_dnd_clang
TEST_V5_M2_DND_MUSL  := $(BIN_DIR)/test_v5_m2_dnd_musl
TEST_V5_M2_DND_ASAN  := $(BIN_DIR)/test_v5_m2_dnd_asan
TEST_V5_M3_ASSET_BIN   := $(BIN_DIR)/test_v5_m3_asset_load
TEST_V5_M3_ASSET_CLANG := $(BIN_DIR)/test_v5_m3_asset_load_clang
TEST_V5_M3_ASSET_ASAN  := $(BIN_DIR)/test_v5_m3_asset_load_asan
TEST_V5_M3_ARC_BIN   := $(BIN_DIR)/test_v5_m3_arctext
TEST_V5_M3_ARC_CLANG := $(BIN_DIR)/test_v5_m3_arctext_clang
TEST_V5_M3_ARC_MUSL  := $(BIN_DIR)/test_v5_m3_arctext_musl
TEST_V5_M3_ARC_ASAN  := $(BIN_DIR)/test_v5_m3_arctext_asan
TEST_V5_M3_TYPO_BIN   := $(BIN_DIR)/test_v5_m3_typography
TEST_V5_M3_TYPO_CLANG := $(BIN_DIR)/test_v5_m3_typography_clang
TEST_V5_M3_TYPO_MUSL  := $(BIN_DIR)/test_v5_m3_typography_musl
TEST_V5_M3_TYPO_ASAN  := $(BIN_DIR)/test_v5_m3_typography_asan
TEST_V5_M3_TYPO_VK    := $(BIN_DIR)/test_v5_m3_typography_vk
TEST_V5_M3_OLED_BIN   := $(BIN_DIR)/test_v5_m3_oled_text
TEST_V5_M3_OLED_ASAN  := $(BIN_DIR)/test_v5_m3_oled_text_asan
TEST_V5_M3_IN_BIN    := $(BIN_DIR)/test_v5_m3_input
TEST_V5_M3_IN_CLANG  := $(BIN_DIR)/test_v5_m3_input_clang
TEST_V5_M3_IN_MUSL   := $(BIN_DIR)/test_v5_m3_input_musl
TEST_V5_M3_IN_ASAN   := $(BIN_DIR)/test_v5_m3_input_asan
TEST_V5_M4_LINT_BIN    := $(BIN_DIR)/test_v5_m4_lint
TEST_V5_M4_LINT_CLANG  := $(BIN_DIR)/test_v5_m4_lint_clang
TEST_V5_M4_LINT_ASAN   := $(BIN_DIR)/test_v5_m4_lint_asan
TEST_V5_M4_WB_BIN    := $(BIN_DIR)/test_v5_m4_wb
TEST_V5_M5_SM_BIN    := $(BIN_DIR)/test_v5_m5_smooth_menus
TEST_V5_M5_SM_CLANG  := $(BIN_DIR)/test_v5_m5_smooth_menus_clang
TEST_V5_M5_SM_MUSL   := $(BIN_DIR)/test_v5_m5_smooth_menus_musl
TEST_V5_M5_SM_ASAN   := $(BIN_DIR)/test_v5_m5_smooth_menus_asan
TEST_V5_M5_CH_BIN    := $(BIN_DIR)/test_v5_m5_channel
TEST_V5_M5_CH_CLANG  := $(BIN_DIR)/test_v5_m5_channel_clang
TEST_V5_M5_CH_MUSL   := $(BIN_DIR)/test_v5_m5_channel_musl
TEST_V5_M5_CH_ASAN   := $(BIN_DIR)/test_v5_m5_channel_asan
TEST_V5_M5_AUI_BIN   := $(BIN_DIR)/test_v5_m5_async_ui
TEST_V5_M5_AUI_CLANG := $(BIN_DIR)/test_v5_m5_async_ui_clang
TEST_V5_M5_AUI_MUSL  := $(BIN_DIR)/test_v5_m5_async_ui_musl
TEST_V5_M5_AUI_ASAN  := $(BIN_DIR)/test_v5_m5_async_ui_asan
TEST_V5_M5_AS_BIN    := $(BIN_DIR)/test_v5_m5_antislop
TEST_V5_M5_AS_CLANG  := $(BIN_DIR)/test_v5_m5_antislop_clang
TEST_V5_M5_AS_ASAN   := $(BIN_DIR)/test_v5_m5_antislop_asan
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
	include/igni/core/ig_gesture.h \
	include/igni/core/ig_anim.h \
	include/igni/core/ig_async.h \
	include/igni/core/ig_a11y.h \
	include/igni/core/ig_vector.h \
	include/igni/core/ig_image.h \
	include/igni/core/ig_canvas.h \
	include/igni/core/ig_arctext.h \
	include/igni/core/ig_temporal.h \
	include/igni/core/ig_render_plan.h \
	include/igni/core/ig_os.h \
	include/igni/core/ig_backend.h \
	include/igni/core/ig_builder.h \
	include/igni/core/ig_doc.h \
	include/igni/core/ig_shader.h \
	include/igni/core/ig_shader_transpile.h \
	include/igni/core/ig_components.h \
	include/igni/core/ig_keymap.h \
	include/igni/core/ig_collections.h \
	include/igni/core/ig_listitem.h \
	include/igni/core/ig_datagrid.h \
	include/igni/core/ig_resource.h \
	include/igni/core/ig_widgets_v4.h \
	include/igni/core/ig_agent.h \
	include/igni/core/ig_find.h \
	include/igni/core/ig_router.h \
	include/igni/core/ig_trace.h \
	include/igni/core/ig_app.h \
	include/igni/core/ig_workbench.h \
	include/igni/core/ig_smooth.h \
	include/igni/core/ig_channel.h \
	include/igni/core/ig_action.h

CORE_INTERNAL := src/core/ig_internal.h src/core/ig_layout_baseline.h src/core/ig_comp_internal.h src/core/ig_canvas_internal.h src/core/ig_canvas_tess.h src/core/ig_agent_parse.h src/core/ig_agent_stream.h src/core/ig_layout_fit.h src/core/ig_channel_json.h src/core/ig_channel_replay.h src/core/ig_resource_view.h
WORKBENCH_SRCS := src/workbench/ig_workbench_ui.c $(sort $(wildcard src/workbench/wb_*.h))

CORE_SRCS := \
	src/core/ig_types.c \
	src/core/ig_theme.c \
	src/core/ig_scene.c \
	src/core/ig_signal.c \
	src/core/ig_layout.c \
	src/core/ig_event.c \
	src/core/ig_gesture.c \
	src/core/ig_anim.c \
	src/core/ig_async.c \
	src/core/ig_a11y.c \
	src/core/ig_vector.c \
	src/core/ig_vector_icons.c \
	src/core/ig_image.c \
	src/core/ig_temporal.c \
	src/core/ig_render_plan.c \
	src/core/ig_builder.c \
	src/core/ig_interactive.c \
	src/core/ig_doc.c \
	src/core/ig_shader.c \
	src/core/ig_shader_transpile.c \
	src/core/ig_comp_shared.c \
	src/core/ig_comp_buttons.c \
	src/core/ig_comp_rich.c \
	src/core/ig_comp_inputs.c \
	src/core/ig_comp_textarea_view.c \
	src/core/ig_comp_textarea.c \
	src/core/ig_comp_sliders.c \
	src/core/ig_comp_nav.c \
	src/core/ig_comp_nav_menu.c \
	src/core/ig_comp_lists.c \
	src/core/ig_comp_tree.c \
	src/core/ig_comp_dnd.c \
	src/core/ig_comp_overlays.c \
	src/core/ig_comp_menus.c \
	src/core/ig_comp_palette.c \
	src/core/ig_comp_inspector.c \
	src/core/ig_keymap.c \
	src/core/ig_collections.c \
	src/core/ig_vgrid.c \
	src/core/ig_comp_listitem.c \
	src/core/ig_datagrid.c \
	src/core/ig_resource.c \
	src/core/ig_widgets_v4.c \
	src/core/ig_agent.c \
	src/core/ig_agent_ui.c \
	src/core/ig_find.c \
	src/core/ig_shader_playground.c \
	src/core/ig_router.c \
	src/core/ig_trace.c \
	src/core/ig_os.c \
	src/core/ig_psig.c \
	src/core/ig_canvas.c \
	src/core/ig_canvas_viewport.c \
	src/core/ig_comp_arctext.c \
	src/core/ig_smooth.c \
	src/core/ig_channel.c \
	src/core/ig_action.c

CORE_BASES      := $(notdir $(CORE_SRCS:.c=.o))
CORE_OBJS       := $(addprefix $(CORE_OBJ_DIR)/,$(CORE_BASES))
GCC_CORE_OBJS   := $(addprefix $(GCC_DIR)/,$(CORE_BASES))
CLANG_CORE_OBJS := $(addprefix $(CLANG_DIR)/,$(CORE_BASES))

WASM_ISA_CFLAGS  := -mbulk-memory -msign-ext -mnontrapping-fptoint -mmutable-globals -msimd128
WASM_SDK_CFLAGS  := --target=wasm32 -std=c11 -Oz $(WASM_ISA_CFLAGS) -ffunction-sections -fdata-sections \
                    -fmerge-all-constants -nostdlib -fno-builtin-powf -fno-builtin-exp2f -fno-builtin-bcmp \
                    -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes \
                    -Isrc/backends/wasm/wasm_libc -Iinclude -Iinclude/igni/core
WASM_CORE_CFLAGS := $(WASM_SDK_CFLAGS) -flto
WASM_OPT_LDFLAGS := --no-entry --allow-undefined --gc-sections --strip-all \
                    --compress-relocations --merge-data-segments -O2 --lto-O3
WASM_OPT_FLAGS   := -Oz --enable-bulk-memory --enable-sign-ext --enable-nontrapping-float-to-int \
                    --enable-mutable-globals --enable-multivalue --enable-reference-types --enable-simd

.PHONY: all core core-musl core-wasm wasm-core shaders tools musl-tools tools-musl bench-tools \
        update-api-docs update-benchmarks update-benchmarks-ci examples release release-pgo flagship-mod \
        wasm wasm-hello wasm-m2 wasm-m3 wasm-site _wasm-hello-internal _wasm-site-internal \
        wasm-sdk-objs site-data studio-sdk workbench-wasm-obj \
        test-m1 bench-m1 check-m1 check-drift check-fast check-explore \
        check-explore-hello check-explore-notes check-explore-sysmon check-explore-site \
        m2 test-m2 test-wayland-layer test-wayland-session-lock test-v5-m3-wayland test-v5-m3-emoji-ime test-m3 test-m3-unit test-m3-journeys test-find test-os-plumbing test-images test-browser-polish test-datagrid-async test-widgets-v4 test-agent test-v5-m1a test-v5-m1b test-v5-m2-slider test-v5-m2-dual-tex test-v5-m2-canvas test-v5-m2-listitem test-v5-m2-icons test-v5-m2-dnd test-v5-m3-asset test-v5-m3-arctext test-v5-m3-typography test-v5-m3-oled-text test-v5-m3-input test-v5-m4-wb test-workbench-shared \
        test-m4 test-m10 test-v5-m4-blueprints test-build-transforms test-igni-check test-v5-m4-check test-igni-index test-text-stress test-v5-m4-lint test-v5-m5-smooth-menus test-v5-m5-channel test-v5-m5-async-ui test-v5-m5-antislop pkgconfig install check clean clean-core

all: core tools examples $(FULL_LIB) $(RELEASE_LIB) pkgconfig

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
wasm-core: core-wasm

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

$(WASM_DIR)/wasm_agent.o: src/core/ig_agent.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_agent_ui.o: src/core/ig_agent_ui.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_keymap.o: src/core/ig_keymap.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_collections.o: src/core/ig_collections.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_vgrid.o: src/core/ig_vgrid.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_psig.o: src/core/ig_psig.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_interactive.o: src/core/ig_interactive.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_canvas.o: src/core/ig_canvas.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_canvas_viewport.o: src/core/ig_canvas_viewport.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_comp_listitem.o: src/core/ig_comp_listitem.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_dnd.o: src/core/ig_comp_dnd.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_arctext.o: src/core/ig_comp_arctext.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_gesture.o: src/core/ig_gesture.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_smooth.o: src/core/ig_smooth.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_channel.o: src/core/ig_channel.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/wasm_action.o: src/core/ig_action.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/libigni_wasm_os.a: $(WASM_DIR)/wasm_os.o $(WASM_DIR)/wasm_psig.o $(WASM_DIR)/wasm_keymap.o $(WASM_DIR)/wasm_collections.o $(WASM_DIR)/wasm_vgrid.o $(WASM_DIR)/wasm_temporal.o $(WASM_DIR)/wasm_widgets_v4.o $(WASM_DIR)/wasm_agent.o $(WASM_DIR)/wasm_agent_ui.o $(WASM_DIR)/wasm_interactive.o $(WASM_DIR)/wasm_canvas.o $(WASM_DIR)/wasm_canvas_viewport.o $(WASM_DIR)/wasm_comp_listitem.o $(WASM_DIR)/wasm_dnd.o $(WASM_DIR)/wasm_arctext.o $(WASM_DIR)/wasm_gesture.o $(WASM_DIR)/wasm_smooth.o $(WASM_DIR)/wasm_channel.o $(WASM_DIR)/wasm_action.o $(WASM_DIR)/wasm_image_load.o | $(WASM_DIR)
	rm -f $@ && ar rcs $@ $^

$(WASM_DIR)/wasm_backend.o: src/backends/wasm/ig_wasm.c $(wildcard src/backends/wasm/ig_wasm_*.h) include/igni/backends/wasm/ig_wasm.h $(CORE_HEADERS) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -c $< -o $@

$(WASM_DIR)/wasm_image_load.o: src/backends/ig_image_load.c include/igni/backends/ig_image_load.h $(CORE_HEADERS) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -c $< -o $@

# Dedicated ABI-stable non-LTO wasm32 relocatable objects for `make install` SDK tarballs & fast dev builds
# (true WebAssembly binary modules, NOT LLVM-version-locked IR bitcode), plus LTO objects for `--wasm --release`.
WASM_SDK_PIC_CFLAGS := $(WASM_SDK_CFLAGS) -fPIC -fvisibility=hidden
WASM_SDK_PIC_OBJS   := \
	$(WASM_SDK_DIR)/chunk_keymap.o \
	$(WASM_SDK_DIR)/chunk_collections.o \
	$(WASM_SDK_DIR)/chunk_vgrid.o \
	$(WASM_SDK_DIR)/chunk_psig.o \
	$(WASM_SDK_DIR)/chunk_datagrid.o \
	$(WASM_SDK_DIR)/chunk_resource.o \
	$(WASM_SDK_DIR)/chunk_temporal.o \
	$(WASM_SDK_DIR)/chunk_widgets_v4.o \
	$(WASM_SDK_DIR)/chunk_agent.o \
	$(WASM_SDK_DIR)/chunk_agent_ui.o \
	$(WASM_SDK_DIR)/chunk_interactive.o \
	$(WASM_SDK_DIR)/chunk_canvas.o \
	$(WASM_SDK_DIR)/chunk_canvas_viewport.o \
	$(WASM_SDK_DIR)/chunk_comp_listitem.o \
	$(WASM_SDK_DIR)/chunk_dnd.o \
	$(WASM_SDK_DIR)/chunk_arctext.o \
	$(WASM_SDK_DIR)/chunk_gesture.o \
	$(WASM_SDK_DIR)/chunk_smooth.o \
	$(WASM_SDK_DIR)/chunk_action.o \
	$(WASM_SDK_DIR)/chunk_shader_transpile.o \
	$(WASM_SDK_DIR)/chunk_shader_playground.o \
	$(WASM_SDK_DIR)/chunk_workbench_ui.o \
	$(WASM_SDK_DIR)/chunk_channel.o
WASM_SDK_OBJS := $(WASM_SDK_DIR)/wasm_libc.o $(WASM_SDK_DIR)/wasm_core_unity.o $(WASM_SDK_DIR)/wasm_backend.o \
                 $(WASM_SDK_DIR)/libigni_wasm_os.a $(WASM_SDK_DIR)/libigni_wasm_pic.a $(WASM_SDK_DIR)/wasm_image_load.o
WASM_PIC_LIB  := $(WASM_DIR)/libigni_wasm_pic.a
WASM_LTO_SDK_OBJS := $(WASM_DIR)/wasm_libc.o $(WASM_DIR)/wasm_core_unity.o $(WASM_DIR)/wasm_backend.o \
                     $(WASM_DIR)/libigni_wasm_os.a $(WASM_PIC_LIB)

wasm-sdk-objs: $(WASM_SDK_OBJS) $(WASM_LTO_SDK_OBJS)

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

$(WASM_SDK_DIR)/wasm_agent.o: src/core/ig_agent.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_agent_ui.o: src/core/ig_agent_ui.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_keymap.o: src/core/ig_keymap.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_collections.o: src/core/ig_collections.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_vgrid.o: src/core/ig_vgrid.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_psig.o: src/core/ig_psig.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_interactive.o: src/core/ig_interactive.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_canvas.o: src/core/ig_canvas.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_canvas_viewport.o: src/core/ig_canvas_viewport.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_comp_listitem.o: src/core/ig_comp_listitem.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_dnd.o: src/core/ig_comp_dnd.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_arctext.o: src/core/ig_comp_arctext.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_gesture.o: src/core/ig_gesture.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_smooth.o: src/core/ig_smooth.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_channel.o: src/core/ig_channel.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/wasm_action.o: src/core/ig_action.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/libigni_wasm_os.a: $(WASM_SDK_DIR)/wasm_os.o $(WASM_SDK_DIR)/wasm_psig.o $(WASM_SDK_DIR)/wasm_keymap.o $(WASM_SDK_DIR)/wasm_collections.o $(WASM_SDK_DIR)/wasm_vgrid.o $(WASM_SDK_DIR)/wasm_temporal.o $(WASM_SDK_DIR)/wasm_widgets_v4.o $(WASM_SDK_DIR)/wasm_agent.o $(WASM_SDK_DIR)/wasm_agent_ui.o $(WASM_SDK_DIR)/wasm_interactive.o $(WASM_SDK_DIR)/wasm_canvas.o $(WASM_SDK_DIR)/wasm_canvas_viewport.o $(WASM_SDK_DIR)/wasm_comp_listitem.o $(WASM_SDK_DIR)/wasm_dnd.o $(WASM_SDK_DIR)/wasm_arctext.o $(WASM_SDK_DIR)/wasm_gesture.o $(WASM_SDK_DIR)/wasm_smooth.o $(WASM_SDK_DIR)/wasm_channel.o $(WASM_SDK_DIR)/wasm_action.o $(WASM_SDK_DIR)/wasm_image_load.o | $(WASM_SDK_DIR)
	rm -f $@ && ar rcs $@ $^

$(WASM_SDK_DIR)/chunk_keymap.o: src/core/ig_keymap.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_collections.o: src/core/ig_collections.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_vgrid.o: src/core/ig_vgrid.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_psig.o: src/core/ig_psig.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_datagrid.o: src/core/ig_datagrid.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_resource.o: src/core/ig_resource.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_temporal.o: src/core/ig_temporal.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_widgets_v4.o: src/core/ig_widgets_v4.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_agent.o: src/core/ig_agent.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_agent_ui.o: src/core/ig_agent_ui.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_interactive.o: src/core/ig_interactive.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_canvas.o: src/core/ig_canvas.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_canvas_viewport.o: src/core/ig_canvas_viewport.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_comp_listitem.o: src/core/ig_comp_listitem.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_dnd.o: src/core/ig_comp_dnd.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_arctext.o: src/core/ig_comp_arctext.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_gesture.o: src/core/ig_gesture.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_smooth.o: src/core/ig_smooth.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_channel.o: src/core/ig_channel.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_action.o: src/core/ig_action.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_SDK_DIR)/chunk_shader_transpile.o: src/core/ig_shader_transpile.c include/igni/core/ig_shader_transpile.h | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -c $< -o $@

$(WASM_SDK_DIR)/chunk_shader_playground.o: src/core/ig_shader_playground.c $(CORE_HEADERS) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -c $< -o $@

$(WASM_SDK_DIR)/chunk_workbench_ui.o: $(WORKBENCH_SRCS) include/igni/workbench/ig_workbench.h $(CORE_HEADERS) | $(WASM_SDK_DIR)
	$(CLANG) $(WASM_SDK_PIC_CFLAGS) -c $< -o $@

$(WASM_SDK_DIR)/libigni_wasm_pic.a: $(WASM_SDK_PIC_OBJS) | $(WASM_SDK_DIR)
	rm -f $@ && ar rcs $@ $^

$(WASM_SDK_DIR)/wasm_backend.o: src/backends/wasm/ig_wasm.c $(wildcard src/backends/wasm/ig_wasm_*.h) include/igni/backends/wasm/ig_wasm.h $(CORE_HEADERS) | $(WASM_SDK_DIR)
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
	$(SHADER_OUT)/ui_sdf_nodual.frag.spv.h \
	$(SHADER_OUT)/ui_vector.vert.spv.h \
	$(SHADER_OUT)/ui_vector.frag.spv.h \
	$(SHADER_OUT)/ui_blur.vert.spv.h \
	$(SHADER_OUT)/ui_blur.frag.spv.h \
	$(SHADER_OUT)/ui_shader.vert.spv.h

PACK_SPV_BIN := $(BIN_DIR)/pack_spv

$(PACK_SPV_BIN): tools/pack_spv.c tools/ig_deflate.c tools/ig_deflate.h tools/ig_minipng.c tools/ig_minipng.h src/backends/vulkan/ig_vk_spv_delta.h | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 tools/pack_spv.c tools/ig_deflate.c tools/ig_minipng.c -o $@

$(SHADER_OUT)/ui_sdf_nodual.frag.spv.h: shaders/ui_sdf.frag $(SHADER_OUT)/ui_sdf.frag.spv.h $(PACK_SPV_BIN) | $(SHADER_OUT)
	$(GLSLC) -Os -DIG_NO_DUAL_SRC -fshader-stage=frag $< -o $(SHADER_OUT)/ui_sdf_nodual.frag.spv
	./$(PACK_SPV_BIN) --delta $(SHADER_OUT)/ui_sdf.frag.spv $(SHADER_OUT)/ui_sdf_nodual.frag.spv $@ k_ui_sdf_nodual_frag_spv

$(SHADER_OUT)/%.spv.h: shaders/% $(PACK_SPV_BIN) | $(SHADER_OUT)
	$(GLSLC) -Os $< -o $(SHADER_OUT)/$*.spv
	./$(PACK_SPV_BIN) $(SHADER_OUT)/$*.spv $@ k_$(subst .,_,$*)_spv

shaders: $(M2_SPV_HEADERS)

PROTO_HDRS := \
	$(PROTO_OUT)/xdg-shell-client-protocol.h \
	$(PROTO_OUT)/viewporter-client-protocol.h \
	$(PROTO_OUT)/fractional-scale-v1-client-protocol.h \
	$(PROTO_OUT)/cursor-shape-v1-client-protocol.h \
	$(PROTO_OUT)/tablet-unstable-v2-client-protocol.h \
	$(PROTO_OUT)/text-input-unstable-v3-client-protocol.h \
	$(PROTO_OUT)/xdg-decoration-unstable-v1-client-protocol.h \
	$(PROTO_OUT)/wlr-layer-shell-unstable-v1-client-protocol.h \
	$(PROTO_OUT)/ext-session-lock-v1-client-protocol.h \
	$(PROTO_OUT)/linux-dmabuf-v1-client-protocol.h

PROTO_SRCS := \
	$(PROTO_OUT)/xdg-shell-protocol.c \
	$(PROTO_OUT)/viewporter-protocol.c \
	$(PROTO_OUT)/fractional-scale-v1-protocol.c \
	$(PROTO_OUT)/cursor-shape-v1-protocol.c \
	$(PROTO_OUT)/tablet-unstable-v2-protocol.c \
	$(PROTO_OUT)/text-input-unstable-v3-protocol.c \
	$(PROTO_OUT)/xdg-decoration-unstable-v1-protocol.c \
	$(PROTO_OUT)/wlr-layer-shell-unstable-v1-protocol.c \
	$(PROTO_OUT)/ext-session-lock-v1-protocol.c \
	$(PROTO_OUT)/linux-dmabuf-v1-protocol.c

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

$(PROTO_OUT)/ext-session-lock-v1-client-protocol.h: protocols/ext-session-lock-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/ext-session-lock-v1-protocol.c: protocols/ext-session-lock-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(PROTO_OUT)/linux-dmabuf-v1-client-protocol.h: protocols/linux-dmabuf-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) client-header $< $@
$(PROTO_OUT)/linux-dmabuf-v1-protocol.c: protocols/linux-dmabuf-v1.xml | $(PROTO_OUT)
	$(WAYLAND_SCANNER) private-code $< $@

$(CORE_OBJ_DIR)/%-protocol.o: $(PROTO_OUT)/%-protocol.c $(PROTO_HDRS) | $(CORE_OBJ_DIR)
	$(CC) -std=c11 $(OPT) -fPIC -I$(PROTO_OUT) $(WL_CFLAGS) -c $< -o $@

NATIVE_CFLAGS := $(STRICT_C11) $(OPT) -fPIC -Iinclude -Iinclude/igni/core \
                 -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland \
                 -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS) $(CFLAGS)

$(CORE_OBJ_DIR)/ig_text_atlas.o: src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_text_fallback.h include/igni/backends/vulkan/ig_text_atlas.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(CORE_OBJ_DIR)/ig_vk.o: src/backends/vulkan/ig_vk.c $(wildcard src/backends/vulkan/ig_vk_*.h) include/igni/backends/vulkan/ig_vk.h include/igni/backends/vulkan/ig_text_atlas.h $(M2_SPV_HEADERS) $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(CORE_OBJ_DIR)/ig_wayland.o: src/backends/wayland/ig_wayland.c src/backends/wayland/ig_wayland_fit.h src/backends/wayland/ig_wayland_subpixel.h src/backends/wayland/ig_wayland_pacing.h src/backends/wayland/ig_wayland_ime.h src/backends/wayland/ig_wayland_chaos.h src/backends/wayland/ig_linux_os.h include/igni/backends/wayland/ig_wayland.h include/igni/backends/vulkan/ig_vk.h include/igni/backends/vulkan/ig_text_atlas.h $(PROTO_HDRS) $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(CORE_OBJ_DIR)/ig_linux_os.o: src/backends/wayland/ig_linux_os.c src/backends/wayland/ig_linux_os.h include/igni/backends/wayland/ig_wayland.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(CORE_OBJ_DIR)/ig_image_load.o: src/backends/ig_image_load.c include/igni/backends/ig_image_load.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) $(IMG_LOAD_OPT_CFLAGS) -c $< -o $@

$(CORE_OBJ_DIR)/ig_asset_svg_geom.o: src/backends/ig_asset_svg_geom.c src/backends/ig_asset_svg_internal.h include/igni/backends/ig_asset_load.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -Wpedantic -Wstrict-aliasing=2 -c $< -o $@

$(CORE_OBJ_DIR)/ig_asset_svg_parse.o: src/backends/ig_asset_svg_parse.c src/backends/ig_asset_svg_internal.h include/igni/backends/ig_asset_load.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -Wpedantic -Wstrict-aliasing=2 -c $< -o $@

$(CORE_OBJ_DIR)/ig_asset_svg_raster.o: src/backends/ig_asset_svg_raster.c src/backends/ig_asset_svg_internal.h include/igni/backends/ig_asset_load.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -Wpedantic -Wstrict-aliasing=2 -c $< -o $@

$(CORE_OBJ_DIR)/ig_asset_svg.o: src/backends/ig_asset_svg.c src/backends/ig_asset_svg_internal.h include/igni/backends/ig_asset_load.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -Wpedantic -Wstrict-aliasing=2 -c $< -o $@

$(CORE_OBJ_DIR)/ig_asset_font.o: src/backends/ig_asset_font.c include/igni/backends/ig_asset_load.h $(CORE_HEADERS) | $(CORE_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -Wpedantic -Wstrict-aliasing=2 -c $< -o $@

PC_FILE             := $(BUILD_DIR)/igni.pc
PC_UNINSTALLED_FILE := $(BUILD_DIR)/igni-uninstalled.pc
NATIVE_OBJS         := $(CORE_OBJ_DIR)/ig_text_atlas.o $(CORE_OBJ_DIR)/ig_vk.o $(CORE_OBJ_DIR)/ig_wayland.o $(CORE_OBJ_DIR)/ig_linux_os.o $(CORE_OBJ_DIR)/ig_image_load.o $(CORE_OBJ_DIR)/ig_asset_svg_geom.o $(CORE_OBJ_DIR)/ig_asset_svg_parse.o $(CORE_OBJ_DIR)/ig_asset_svg_raster.o $(CORE_OBJ_DIR)/ig_asset_svg.o $(CORE_OBJ_DIR)/ig_asset_font.o $(PROTO_OBJS)

$(NATIVE_LIB): $(NATIVE_OBJS) | $(BUILD_DIR)
	rm -f $@ && ar rcs $@ $(NATIVE_OBJS)

$(FULL_LIB): $(NATIVE_OBJS) $(CORE_OBJS) | $(BUILD_DIR)
	rm -f $@ && ar rcs $@ $(NATIVE_OBJS) $(CORE_OBJS)

# Dedicated release static archive for `igni build --release` (links cleanly under BOTH clang & gcc;
# uses Clang FatLTO when available so Clang+LLD performs full cross-TU LTO while GCC links ELF .text.*).
HAS_CLANG_FATLTO := $(shell echo 'int f(void){return 0;}' | $(CLANG) -x c - -Oz -flto -ffat-lto-objects -c -o /dev/null 2>/dev/null && echo 1 || echo 0)
ifeq ($(HAS_CLANG_FATLTO),1)
RELLIB_CC        := $(CLANG)
RELLIB_OPT       := -Oz
RELLIB_LTO       := -flto -ffat-lto-objects
else
RELLIB_CC        := $(CC)
RELLIB_OPT       := -Os
RELLIB_LTO       :=
endif
RELLIB_DIR       := $(BUILD_DIR)/release-lib
RELLIB_COMMON    := $(RELLIB_OPT) $(RELLIB_LTO) -fPIC -ffunction-sections -fdata-sections \
                    -fno-unwind-tables -fno-asynchronous-unwind-tables \
                    -fstack-protector -fno-plt -fmerge-all-constants \
                    -fvisibility=hidden -fomit-frame-pointer
RELLIB_CORE_FLAGS := $(STRICT_C11) $(RELLIB_COMMON) -Iinclude -Iinclude/igni/core
RELLIB_NAT_FLAGS  := $(STRICT_C11) $(RELLIB_COMMON) -DIG_NO_CTL -DIG_OPTIN_LINUX_OS \
                     -Iinclude -Iinclude/igni/core \
                     -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland \
                     -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS)
RELLIB_CORE_SRCS  := $(filter-out src/core/ig_os.c src/core/ig_psig.c,$(CORE_SRCS))
RELLIB_CORE_OBJS  := $(addprefix $(RELLIB_DIR)/,$(notdir $(RELLIB_CORE_SRCS:.c=.o)))
RELLIB_PROTO_OBJS := $(patsubst $(PROTO_OUT)/%.c,$(RELLIB_DIR)/%.o,$(PROTO_SRCS))
RELLIB_NAT_OBJS   := \
	$(RELLIB_DIR)/ig_text_atlas.o \
	$(RELLIB_DIR)/ig_vk.o \
	$(RELLIB_DIR)/ig_wayland.o \
	$(RELLIB_DIR)/ig_linux_os_rel.o \
	$(RELLIB_DIR)/ig_image_load.o \
	$(RELLIB_DIR)/ig_asset_svg_geom.o \
	$(RELLIB_DIR)/ig_asset_svg_parse.o \
	$(RELLIB_DIR)/ig_asset_svg_raster.o \
	$(RELLIB_DIR)/ig_asset_svg.o \
	$(RELLIB_DIR)/ig_asset_font.o \
	$(RELLIB_PROTO_OBJS)

$(RELLIB_DIR):
	@mkdir -p $@

$(RELLIB_DIR)/%.o: src/core/%.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(RELLIB_DIR)
	$(RELLIB_CC) $(RELLIB_CORE_FLAGS) -c $< -o $@

$(RELLIB_DIR)/%-protocol.o: $(PROTO_OUT)/%-protocol.c $(PROTO_HDRS) | $(RELLIB_DIR)
	$(RELLIB_CC) -std=c11 $(RELLIB_COMMON) -I$(PROTO_OUT) $(WL_CFLAGS) -c $< -o $@

$(RELLIB_DIR)/ig_text_atlas.o: src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_text_fallback.h include/igni/backends/vulkan/ig_text_atlas.h $(CORE_HEADERS) | $(RELLIB_DIR)
	$(RELLIB_CC) $(RELLIB_NAT_FLAGS) -c $< -o $@

$(RELLIB_DIR)/ig_vk.o: src/backends/vulkan/ig_vk.c $(wildcard src/backends/vulkan/ig_vk_*.h) include/igni/backends/vulkan/ig_vk.h include/igni/backends/vulkan/ig_text_atlas.h $(M2_SPV_HEADERS) $(CORE_HEADERS) | $(RELLIB_DIR)
	$(RELLIB_CC) $(RELLIB_NAT_FLAGS) -c $< -o $@

$(RELLIB_DIR)/ig_wayland.o: src/backends/wayland/ig_wayland.c src/backends/wayland/ig_wayland_fit.h src/backends/wayland/ig_wayland_subpixel.h src/backends/wayland/ig_wayland_pacing.h src/backends/wayland/ig_wayland_ime.h src/backends/wayland/ig_wayland_chaos.h src/backends/wayland/ig_linux_os.h include/igni/backends/wayland/ig_wayland.h include/igni/backends/vulkan/ig_vk.h include/igni/backends/vulkan/ig_text_atlas.h $(PROTO_HDRS) $(CORE_HEADERS) | $(RELLIB_DIR)
	$(RELLIB_CC) $(RELLIB_NAT_FLAGS) -c $< -o $@

$(RELLIB_DIR)/ig_linux_os_rel.o: src/backends/wayland/ig_linux_os_rel.c src/backends/wayland/ig_linux_os.c src/backends/wayland/ig_linux_os.h src/core/ig_os.c src/core/ig_psig.c include/igni/backends/wayland/ig_wayland.h $(CORE_HEADERS) $(CORE_INTERNAL) | $(RELLIB_DIR)
	$(RELLIB_CC) $(RELLIB_NAT_FLAGS) -Isrc/core -c $< -o $@

$(RELLIB_DIR)/ig_image_load.o: src/backends/ig_image_load.c include/igni/backends/ig_image_load.h $(CORE_HEADERS) | $(RELLIB_DIR)
	$(RELLIB_CC) $(RELLIB_NAT_FLAGS) $(IMG_LOAD_OPT_CFLAGS) -c $< -o $@

$(RELLIB_DIR)/ig_asset_svg_geom.o: src/backends/ig_asset_svg_geom.c src/backends/ig_asset_svg_internal.h include/igni/backends/ig_asset_load.h $(CORE_HEADERS) | $(RELLIB_DIR)
	$(RELLIB_CC) $(RELLIB_NAT_FLAGS) -Wpedantic -Wstrict-aliasing=2 -c $< -o $@

$(RELLIB_DIR)/ig_asset_svg_parse.o: src/backends/ig_asset_svg_parse.c src/backends/ig_asset_svg_internal.h include/igni/backends/ig_asset_load.h $(CORE_HEADERS) | $(RELLIB_DIR)
	$(RELLIB_CC) $(RELLIB_NAT_FLAGS) -Wpedantic -Wstrict-aliasing=2 -c $< -o $@

$(RELLIB_DIR)/ig_asset_svg_raster.o: src/backends/ig_asset_svg_raster.c src/backends/ig_asset_svg_internal.h include/igni/backends/ig_asset_load.h $(CORE_HEADERS) | $(RELLIB_DIR)
	$(RELLIB_CC) $(RELLIB_NAT_FLAGS) -Wpedantic -Wstrict-aliasing=2 -c $< -o $@

$(RELLIB_DIR)/ig_asset_svg.o: src/backends/ig_asset_svg.c src/backends/ig_asset_svg_internal.h include/igni/backends/ig_asset_load.h $(CORE_HEADERS) | $(RELLIB_DIR)
	$(RELLIB_CC) $(RELLIB_NAT_FLAGS) -Wpedantic -Wstrict-aliasing=2 -c $< -o $@

$(RELLIB_DIR)/ig_asset_font.o: src/backends/ig_asset_font.c include/igni/backends/ig_asset_load.h $(CORE_HEADERS) | $(RELLIB_DIR)
	$(RELLIB_CC) $(RELLIB_NAT_FLAGS) -Wpedantic -Wstrict-aliasing=2 -c $< -o $@

$(RELEASE_LIB): $(RELLIB_NAT_OBJS) $(RELLIB_CORE_OBJS) | $(BUILD_DIR)
	rm -f $@ && ar rcs $@ $(RELLIB_NAT_OBJS) $(RELLIB_CORE_OBJS)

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

# ── M12c: Unified Pure-C11 `igni` CLI (All 15 Commands in ONE Executable) ────
IGNI_BIN       := $(BIN_DIR)/igni
IGNI_OBJ_DIR   := $(CORE_OBJ_DIR)/tools
IGNI_HDR       := tools/igni_cmds.h tools/igni_cli_catalog.h include/igni/core/ig_version.h

GEN_DOC_BLOB_BIN := $(BIN_DIR)/gen_doc_blob
DOC_BLOB_HDR     := $(BUILD_DIR)/igni_doc_blob_z.h
INIT_BLOB_HDR    := $(BUILD_DIR)/igni_init_blob_z.h
DOC_BLOB_DEPS    := examples/flagship_site/site_nav_meta.h \
                    examples/flagship_site/site_docs_data.h \
                    examples/flagship_site/site_components_data.h \
                    examples/flagship_site/site_api_data.h \
                    examples/flagship_site/site_benchmarks_data.h \
                    tools/ig_doc_blob.h tools/ig_minipng.h tools/igni_init_templates.h \
                    tools/igni_blueprints.h $(sort $(wildcard tools/igni_bp_*.h))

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

IGNI_BUILD_HDRS := tools/igni_build_common.h tools/igni_build_deps.h tools/igni_build_wasm.h tools/igni_build_mod_wrap.h

$(IGNI_OBJ_DIR)/igni_build.o: tools/igni_build.c $(IGNI_BUILD_HDRS) $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_lint.o: tools/igni_lint.c tools/igni_lint_offroad.h tools/igni_lint_antislop.h $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_shader.o: tools/igni_shader.c $(IGNI_HDR) include/igni/core/ig_shader_transpile.h tools/ig_deflate.h tools/ig_minipng.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core -c $< -o $@

$(IGNI_OBJ_DIR)/igni_verify.o: tools/igni_verify.c $(IGNI_HDR) tools/ig_minipng.h tools/ig_cdp_bridge.h tools/ig_wasm_verify.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -pthread -c $< -o $@

IGNI_AUDIT_HDRS := tools/igni_audit_common.h tools/igni_check_dynamic.h tools/igni_check_chaos.h tools/igni_audit_pixels.h tools/igni_audit_explore.h tools/igni_audit_sheet.h

$(IGNI_OBJ_DIR)/igni_audit.o: tools/igni_audit.c $(IGNI_AUDIT_HDRS) $(IGNI_HDR) tools/ig_minipng.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) $(PNG_CFLAGS) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_check.o: tools/igni_check.c tools/igni_check_refdiff.h tools/ig_minipng.h $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_ctl.o: tools/igni_ctl.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) $(PNG_CFLAGS) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_doc.o: tools/igni_doc.c tools/igni_doc_bp.h $(IGNI_HDR) tools/ig_doc_blob.h tools/ig_minipng.h $(DOC_BLOB_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -I$(BUILD_DIR) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_schema.o: tools/igni_schema.c $(IGNI_HDR) examples/flagship_site/site_benchmarks_data.h | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

IGNI_DOCTOR_HDRS := tools/igni_doctor_common.h tools/igni_doctor_web.h tools/igni_doctor_wasm.h

$(IGNI_OBJ_DIR)/igni_doctor.o: tools/igni_doctor.c $(IGNI_DOCTOR_HDRS) $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

CHECK_SDK_DRIFT_BIN := $(BIN_DIR)/check_sdk_drift
SDK_DRIFT_HDRS      := $(IGNI_DOCTOR_HDRS) tools/igni_doctor_drift.h tools/igni_doctor_docs.h tools/igni_doctor_ubo.h tools/igni_drift_sdk_headers.h tools/igni_drift_native.h

$(CHECK_SDK_DRIFT_BIN): tools/check_sdk_drift.c $(SDK_DRIFT_HDRS) $(IGNI_HDR) | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) tools/check_sdk_drift.c -o $@

check-drift: $(CHECK_SDK_DRIFT_BIN)
	./$(CHECK_SDK_DRIFT_BIN)

$(IGNI_OBJ_DIR)/igni_learn.o: tools/igni_learn.c $(IGNI_HDR) | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_index.o: tools/igni_index.c | $(IGNI_OBJ_DIR)
	$(CC) $(STRICT_C11) $(OPT) -c $< -o $@

NATIVE_HEADERS := \
	include/igni/backends/wayland/ig_wayland.h \
	include/igni/backends/vulkan/ig_vk.h \
	include/igni/backends/vulkan/ig_text_atlas.h

WORKBENCH_HDR := include/igni/workbench/ig_workbench.h

$(IGNI_OBJ_DIR)/ig_workbench_ui.o: $(WORKBENCH_SRCS) $(WORKBENCH_HDR) $(CORE_HEADERS) | $(IGNI_OBJ_DIR)
	$(CC) $(CORE_CFLAGS) -c $< -o $@

$(IGNI_OBJ_DIR)/igni_workbench.o: tools/igni_workbench.c tools/igni_workbench_build.h tools/igni_workbench_detach.h $(IGNI_HDR) $(WORKBENCH_HDR) $(CORE_HEADERS) $(NATIVE_HEADERS) | $(IGNI_OBJ_DIR)
	$(CC) $(NATIVE_CFLAGS) -c $< -o $@

$(IGNI_BIN): $(IGNI_OBJS) $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) -pthread -rdynamic $(IGNI_OBJS) \
		-Wl,--whole-archive $(CORE_LIB) -Wl,--no-whole-archive \
		$(NATIVE_LIB) -o $@ $(WL_LIBS) -ldl

tools: $(IGNI_BIN) $(GEN_API_DOCS_BIN)

# ── M12c: Single Portable Static musl `igni` CLI (14 Headless Commands, 0 .so) ─
MUSL_BIN_DIR      := $(BIN_DIR)/musl
MUSL_TOOL_OBJ_DIR := $(MUSL_DIR)/tools
MUSL_IGNI_BIN     := $(MUSL_BIN_DIR)/igni
MUSL_OPT          := $(shell echo 'int main(void){return 0;}' | $(MUSL_CC) -x c - -Oz -o /dev/null 2>/dev/null && echo -Oz || echo -Os)
MUSL_TOOL_CFLAGS  := $(STRICT_C11) $(MUSL_OPT) -flto=auto -ffunction-sections -fdata-sections \
                     -fno-asynchronous-unwind-tables -fno-unwind-tables \
                     -fstack-protector -fno-plt \
                     -fmerge-all-constants -fomit-frame-pointer -fno-ident \
                     -falign-functions=1 -falign-jumps=1 -falign-loops=1
MUSL_TOOL_LDFLAGS := $(MUSL_OPT) -flto=auto -static -pthread -Wl,--gc-sections -Wl,--build-id=none $(X86_NOSEP_LDFLAG) $(ARM64_PAGE_LDFLAG) -s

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

$(MUSL_TOOL_OBJ_DIR)/igni_build.o: tools/igni_build.c $(IGNI_BUILD_HDRS) $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_lint.o: tools/igni_lint.c tools/igni_lint_offroad.h tools/igni_lint_antislop.h $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_shader.o: tools/igni_shader.c $(IGNI_HDR) include/igni/core/ig_shader_transpile.h tools/ig_deflate.h tools/ig_minipng.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -Iinclude -Iinclude/igni/core -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/ig_shader_transpile.o: src/core/ig_shader_transpile.c include/igni/core/ig_shader_transpile.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -DIGNI_SHADER_TRANSPILE_ONLY -Iinclude -Iinclude/igni/core -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_verify.o: tools/igni_verify.c $(IGNI_HDR) tools/ig_minipng.h tools/ig_cdp_bridge.h tools/ig_wasm_verify.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -pthread -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_audit.o: tools/igni_audit.c $(IGNI_AUDIT_HDRS) $(IGNI_HDR) tools/ig_minipng.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -DIG_MINIPNG -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_check.o: tools/igni_check.c tools/igni_check_refdiff.h tools/ig_minipng.h $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_ctl.o: tools/igni_ctl.c $(IGNI_HDR) tools/ig_minipng.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -DIG_MINIPNG -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_doc.o: tools/igni_doc.c tools/igni_doc_bp.h $(IGNI_HDR) tools/ig_doc_blob.h tools/ig_minipng.h $(DOC_BLOB_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -I$(BUILD_DIR) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_schema.o: tools/igni_schema.c $(IGNI_HDR) examples/flagship_site/site_benchmarks_data.h | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_doctor.o: tools/igni_doctor.c $(IGNI_DOCTOR_HDRS) $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_learn.o: tools/igni_learn.c $(IGNI_HDR) | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_TOOL_OBJ_DIR)/igni_index.o: tools/igni_index.c | $(MUSL_TOOL_OBJ_DIR)
	$(MUSL_CC) $(MUSL_TOOL_CFLAGS) -c $< -o $@

$(MUSL_IGNI_BIN): $(MUSL_IGNI_OBJS) | $(MUSL_BIN_DIR)
	$(MUSL_CC) $(MUSL_IGNI_OBJS) $(MUSL_TOOL_LDFLAGS) -o $@ -lm

MUSL_IGNI_MAX_BYTES := 688128
ifneq ($(filter aarch64 arm64,$(HOST_ARCH)),)
MUSL_IGNI_MAX_BYTES := 737280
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

bench-tools: tools $(BIN_DIR)/igni-hello $(BIN_DIR)/igni-site $(BENCH_TOOLS_BIN)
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
	$(SHADER_OUT)/nocturne_hero.h \
	$(SHADER_OUT)/stonebreak_bg.h \
	$(SHADER_OUT)/stage_dots.h \
	$(SHADER_OUT)/scale_blackhole.h \
	$(SHADER_OUT)/dual_crossfade.h \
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
	$(SITE_DATA_DIR)/site_studio_blob_z.h \
	$(SITE_DATA_DIR)/site_studio_demos_blob_z.h
SITE_DATA_DEPS := \
	examples/flagship_site/site_nav_meta.h \
	examples/flagship_site/site_docs_data.h \
	examples/flagship_site/site_api_data.h \
	examples/flagship_site/site_components_data.h \
	examples/flagship_site/site_studio_templates.h \
	examples/flagship_site/site_studio_demos.h \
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

site-data: $(SITE_DATA_BLOB_HDRS)

# Ensure `make bin/igni` / `make musl-tools` also keeps in-repo site data blobs fresh for `igni build examples/flagship_site`
$(IGNI_BIN) $(MUSL_IGNI_BIN): $(SITE_DATA_BLOB_HDRS)

SITE_SRCS := \
	examples/flagship_site/main.c \
	tools/igni_cli_catalog.h \
	$(sort $(wildcard examples/flagship_site/site_*.h))

examples: $(HELLO_APP_BIN) $(SYSMON_APP_BIN) $(NOTES_APP_BIN) $(DEMO_MOD_SO) $(FLAGSHIP_MOD_SO) $(M2_SHOWCASE_BIN) $(M3_SHOWCASE_BIN) $(SITE_APP_BIN)

flagship-mod: $(FLAGSHIP_MOD_SO)

$(HELLO_APP_BIN): examples/hello_app/main.c $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $< $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(SYSMON_APP_BIN): examples/sysmon/main.c $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $< $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(NOTES_APP_BIN): examples/notes/main.c $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $< $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(DEMO_MOD_SO): examples/workbench_demo/demo_mod.c $(CORE_HEADERS) $(IGNI_BIN) | $(BUILD_DIR)
	./$(IGNI_BIN) build examples/workbench_demo --mod --out $@ --force

$(FLAGSHIP_MOD_SO): examples/flagship_site/flagship_mod.c $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(CORE_HEADERS) $(WORKBENCH_HDR) $(IGNI_OBJ_DIR)/ig_workbench_ui.o $(IGNI_BIN) | $(BUILD_DIR)
	./$(IGNI_BIN) build examples/flagship_site --mod --out $@ --force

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

# ── Size- & Speed-Optimized LTO Dead-Code-Stripped Native Linux Release Binaries ─
REL_BIN_DIR    := $(BIN_DIR)/release
HAS_CLANG_LLD  := $(shell echo 'int main(void){return 0;}' | $(CLANG) -x c - -Oz -flto -fuse-ld=lld -Wl,--icf=safe -o /dev/null 2>/dev/null && echo 1 || echo 0)
ifeq ($(HAS_CLANG_LLD),1)
REL_CC             := $(CLANG)
REL_OPT            := -Oz
REL_LTO            := -flto
REL_XCFLAGS        :=
REL_XLDFLAGS       := -fuse-ld=lld -Wl,-O2 -Wl,--lto-O3 -Wl,--icf=safe
REL_OUTLINE_LDFLAG := -Wl,-mllvm,-enable-machine-outliner
else
REL_CC             := $(CC)
REL_OPT            := -Os
REL_LTO            := -flto=auto
REL_XCFLAGS        :=
REL_XLDFLAGS       :=
REL_OUTLINE_LDFLAG :=
endif
REL_DIR        := $(BUILD_DIR)/release-$(notdir $(REL_CC))
REL_CORE_FLAGS := $(STRICT_C11) $(REL_OPT) $(REL_LTO) -ffunction-sections -fdata-sections -fvisibility=hidden \
                  -fno-asynchronous-unwind-tables -fno-unwind-tables -fstack-protector -fno-plt \
                  -fmerge-all-constants -fomit-frame-pointer \
                  $(REL_XCFLAGS) -Iinclude -Iinclude/igni/core
REL_CORE_SITE_FLAGS := $(filter-out -fvisibility=hidden,$(REL_CORE_FLAGS))
REL_NAT_FLAGS  := $(STRICT_C11) $(REL_OPT) $(REL_LTO) -ffunction-sections -fdata-sections -fvisibility=hidden \
                  -fno-asynchronous-unwind-tables -fno-unwind-tables -fstack-protector -fno-plt \
                  -fmerge-all-constants -fomit-frame-pointer -DIG_NO_CTL -DIG_OPTIN_LINUX_OS \
                  $(REL_XCFLAGS) -Iinclude -Iinclude/igni/core \
                  -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland \
                  -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_NO_PNG_CFLAGS)
HAS_PACK_RELR  := $(shell echo 'int main(void){return 0;}' | $(REL_CC) -x c - $(REL_XLDFLAGS) -Wl,-z,pack-relative-relocs -o /dev/null 2>/dev/null && echo 1 || echo 0)
REL_RELR_FLAG  :=
ifeq ($(HAS_PACK_RELR),1)
REL_RELR_FLAG  := -Wl,-z,pack-relative-relocs
endif
REL_LDFLAGS    := $(REL_OPT) $(REL_LTO) $(REL_XLDFLAGS) -Wl,--gc-sections -Wl,--as-needed -Wl,--build-id=none $(REL_RELR_FLAG) $(X86_NOSEP_LDFLAG) $(ARM64_PAGE_LDFLAG) -s

REL_PROTO_OBJS    := $(patsubst $(PROTO_OUT)/%.c,$(REL_DIR)/%.o,$(PROTO_SRCS))
REL_CORE_OBJ      := $(REL_DIR)/ig_core_unity.o
REL_CORE_SITE_OBJ := $(REL_DIR)/ig_core_site_unity.o
REL_OS_LIB        := $(REL_DIR)/libigni_rel_os.a
REL_NAT_OBJS      := $(REL_DIR)/ig_text_atlas.o $(REL_DIR)/ig_vk.o $(REL_DIR)/ig_wayland.o $(REL_PROTO_OBJS)

REL_HELLO_BIN  := $(REL_BIN_DIR)/igni-hello
REL_SITE_BIN   := $(REL_BIN_DIR)/igni-site
REL_NOTES_BIN  := $(REL_BIN_DIR)/igni-notes
REL_SYSMON_BIN := $(REL_BIN_DIR)/igni-sysmon

$(REL_DIR) $(REL_BIN_DIR):
	@mkdir -p $@

$(REL_DIR)/%-protocol.o: $(PROTO_OUT)/%-protocol.c $(PROTO_HDRS) | $(REL_DIR)
	$(REL_CC) -std=c11 $(REL_OPT) $(REL_LTO) -ffunction-sections -fdata-sections -fvisibility=hidden -fno-asynchronous-unwind-tables -fno-unwind-tables -fstack-protector -fno-plt -fmerge-all-constants $(REL_XCFLAGS) -I$(PROTO_OUT) $(WL_NO_PNG_CFLAGS) -c $< -o $@

$(REL_CORE_OBJ): src/backends/wasm/wasm_core_base.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(REL_DIR)
	$(REL_CC) $(REL_CORE_FLAGS) -Isrc/core -c $< -o $@

$(REL_CORE_SITE_OBJ): src/backends/wasm/wasm_core_base.c $(CORE_SRCS) $(CORE_HEADERS) $(CORE_INTERNAL) | $(REL_DIR)
	$(REL_CC) $(REL_CORE_SITE_FLAGS) -Isrc/core -c $< -o $@

$(REL_DIR)/ig_rel_os.o: src/backends/wayland/ig_linux_os_rel.c src/backends/wayland/ig_linux_os.c src/backends/wayland/ig_linux_os.h src/core/ig_os.c src/core/ig_psig.c include/igni/backends/wayland/ig_wayland.h $(CORE_HEADERS) $(CORE_INTERNAL) | $(REL_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) -Isrc/core -c $< -o $@

$(REL_OS_LIB): $(REL_DIR)/ig_rel_os.o | $(REL_DIR)
	rm -f $@ && ar rcs $@ $<

$(REL_DIR)/ig_text_atlas.o: src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_text_fallback.h include/igni/backends/vulkan/ig_text_atlas.h $(CORE_HEADERS) | $(REL_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) -c $< -o $@

$(REL_DIR)/ig_vk.o: src/backends/vulkan/ig_vk.c $(wildcard src/backends/vulkan/ig_vk_*.h) include/igni/backends/vulkan/ig_vk.h include/igni/backends/vulkan/ig_text_atlas.h $(M2_SPV_HEADERS) $(CORE_HEADERS) | $(REL_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) -c $< -o $@

$(REL_DIR)/ig_wayland.o: src/backends/wayland/ig_wayland.c src/backends/wayland/ig_wayland_fit.h src/backends/wayland/ig_wayland_subpixel.h src/backends/wayland/ig_wayland_pacing.h src/backends/wayland/ig_wayland_ime.h src/backends/wayland/ig_wayland_chaos.h src/backends/wayland/ig_linux_os.h include/igni/backends/wayland/ig_wayland.h include/igni/backends/vulkan/ig_vk.h include/igni/backends/vulkan/ig_text_atlas.h $(PROTO_HDRS) $(CORE_HEADERS) | $(REL_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) -c $< -o $@

$(REL_HELLO_BIN): examples/hello_app/main.c $(REL_CORE_OBJ) $(REL_NAT_OBJS) $(REL_OS_LIB) | $(REL_BIN_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) $< $(REL_NAT_OBJS) $(REL_CORE_OBJ) $(REL_OS_LIB) $(REL_LDFLAGS) -o $@ $(WL_NO_PNG_LIBS)

REL_SITE_DYNSYM := $(REL_DIR)/site_dynsym.list

$(REL_SITE_DYNSYM): examples/flagship_site/wasm_exports.rsp | $(REL_DIR)
	@sed -n 's/^--export-if-defined=\(ig_[a-zA-Z0-9_]*\)$$/  \1;/p' $< > $@.syms && \
		test -s $@.syms && \
		{ echo '{'; cat $@.syms; echo '};'; } > $@.tmp && \
		mv $@.tmp $@ && rm -f $@.syms

$(REL_DIR)/ig_workbench_ui.o: $(WORKBENCH_SRCS) $(WORKBENCH_HDR) $(CORE_HEADERS) | $(REL_DIR)
	$(REL_CC) $(REL_CORE_FLAGS) -DIG_NO_CTL -c $< -o $@

$(REL_SITE_BIN): $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(WORKBENCH_HDR) $(REL_DIR)/ig_workbench_ui.o $(REL_SITE_DYNSYM) $(REL_CORE_SITE_OBJ) $(REL_NAT_OBJS) $(REL_OS_LIB) | $(REL_BIN_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) examples/flagship_site/main.c $(REL_DIR)/ig_workbench_ui.o $(REL_NAT_OBJS) $(REL_CORE_SITE_OBJ) $(REL_OS_LIB) $(REL_LDFLAGS) $(REL_OUTLINE_LDFLAG) -Wl,--dynamic-list=$(REL_SITE_DYNSYM) -o $@ $(WL_NO_PNG_LIBS) -ldl

$(REL_NOTES_BIN): examples/notes/main.c $(REL_CORE_OBJ) $(REL_NAT_OBJS) $(REL_OS_LIB) | $(REL_BIN_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) $< $(REL_NAT_OBJS) $(REL_CORE_OBJ) $(REL_OS_LIB) $(REL_LDFLAGS) -o $@ $(WL_NO_PNG_LIBS)

$(REL_SYSMON_BIN): examples/sysmon/main.c $(REL_CORE_OBJ) $(REL_NAT_OBJS) $(REL_OS_LIB) | $(REL_BIN_DIR)
	$(REL_CC) $(REL_NAT_FLAGS) $< $(REL_NAT_OBJS) $(REL_CORE_OBJ) $(REL_OS_LIB) $(REL_LDFLAGS) -o $@ $(WL_NO_PNG_LIBS)

REL_HELLO_MAX_BYTES := 434176
REL_SITE_MAX_BYTES  := 1720320
ifneq ($(filter aarch64 arm64,$(HOST_ARCH)),)
REL_HELLO_MAX_BYTES := 585728
REL_SITE_MAX_BYTES  := 1753088
endif

release: $(REL_HELLO_BIN) $(REL_SITE_BIN) $(REL_NOTES_BIN) $(REL_SYSMON_BIN)
	@HSZ=$$(stat -c%s $(REL_HELLO_BIN)); SSZ=$$(stat -c%s $(REL_SITE_BIN)); \
		echo "release sizes: igni-hello=$$HSZ B (<= $(REL_HELLO_MAX_BYTES)), igni-site=$$SSZ B (<= $(REL_SITE_MAX_BYTES))"; \
		test $$HSZ -le $(REL_HELLO_MAX_BYTES) || { echo "FAIL: $(REL_HELLO_BIN) exceeds budget"; exit 1; }; \
		test $$SSZ -le $(REL_SITE_MAX_BYTES)  || { echo "FAIL: $(REL_SITE_BIN) exceeds budget"; exit 1; }
	@ls -lh $(REL_HELLO_BIN) $(REL_SITE_BIN) $(REL_NOTES_BIN) $(REL_SYSMON_BIN)

# Opt-in Profile-Guided Optimization (`make release-pgo`, requires clang + llvm-profdata)
PGO_DIR     := $(BUILD_DIR)/release-pgo
PGO_BIN_DIR := $(BIN_DIR)/release-pgo
release-pgo: shaders $(PROTO_HDRS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS)
	@command -v $(CLANG) >/dev/null 2>&1 || { echo "ERROR: release-pgo requires $(CLANG)"; exit 1; }
	@command -v llvm-profdata >/dev/null 2>&1 || { echo "ERROR: release-pgo requires llvm-profdata"; exit 1; }
	@mkdir -p $(PGO_DIR)/prof $(PGO_BIN_DIR)
	@rm -f $(PGO_DIR)/prof/*.profraw $(PGO_DIR)/igni.profdata
	$(CLANG) $(STRICT_C11) -O3 -fprofile-generate=$(PGO_DIR)/prof -fno-math-errno -fno-trapping-math -D_POSIX_C_SOURCE=200809L \
		-Iinclude -Iinclude/igni/core tests/bench_m1_core.c src/core/ig_core_unity.c \
		-o $(PGO_DIR)/bench_m1_core_gen -lm
	./$(PGO_DIR)/bench_m1_core_gen
	llvm-profdata merge -output=$(PGO_DIR)/igni.profdata $(PGO_DIR)/prof/*.profraw
	$(CLANG) $(STRICT_C11) -O3 -flto $(REL_XLDFLAGS) \
		-fprofile-use=$(PGO_DIR)/igni.profdata -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date -Wno-backend-plugin \
		-fno-math-errno -fno-trapping-math -D_POSIX_C_SOURCE=200809L \
		-Iinclude -Iinclude/igni/core tests/bench_m1_core.c src/core/ig_core_unity.c \
		-o $(PGO_BIN_DIR)/bench_m1_core -lm
	$(MAKE) REL_DIR=$(PGO_DIR)/objs REL_BIN_DIR=$(PGO_BIN_DIR) \
		REL_XCFLAGS="-fprofile-use=$(PGO_DIR)/igni.profdata -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date -Wno-backend-plugin" \
		$(PGO_BIN_DIR)/igni-hello $(PGO_BIN_DIR)/igni-notes $(PGO_BIN_DIR)/igni-sysmon $(PGO_BIN_DIR)/igni-site
	./$(PGO_BIN_DIR)/bench_m1_core --check-budgets
	@ls -lh $(PGO_BIN_DIR)/bench_m1_core $(PGO_BIN_DIR)/igni-hello $(PGO_BIN_DIR)/igni-notes $(PGO_BIN_DIR)/igni-sysmon $(PGO_BIN_DIR)/igni-site

# ── Pure-C11 Auto-Generated API Reference (`make update-api-docs`) ───────────
GEN_API_DOCS_BIN := $(BIN_DIR)/gen_api_docs

$(GEN_API_DOCS_BIN): tools/gen_api_docs.c tools/gen_api_docs_catalog.h tools/gen_api_docs_params.h tools/gen_api_docs_parse.h | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 $< -o $@

update-api-docs: $(GEN_API_DOCS_BIN)
	./$(GEN_API_DOCS_BIN)

# ── Programmatic Benchmark & Telemetry Generator (`make update-benchmarks`) ──
GEN_BENCH_BIN := $(BIN_DIR)/gen_benchmarks

$(GEN_BENCH_BIN): tools/gen_benchmarks.c | $(BIN_DIR)
	$(CC) $(STRICT_C11) -O2 $< -o $@ -lm

update-benchmarks: $(GEN_BENCH_BIN) $(BENCH_M1_BIN) $(IGNI_BIN) $(MUSL_IGNI_BIN) \
                   core-wasm _wasm-hello-internal _wasm-site-internal release $(HELLO_APP_BIN) $(SITE_APP_BIN)
	./$(GEN_BENCH_BIN) --local

update-benchmarks-ci: $(GEN_BENCH_BIN) $(BENCH_M1_BIN) $(MUSL_IGNI_BIN)
	$(MAKE) IGNI_CLI_BIN=$(MUSL_IGNI_BIN) core-wasm _wasm-hello-internal _wasm-site-internal
	./$(GEN_BENCH_BIN) --ci

$(TEST_M4_BIN): tests/test_m4_site.c $(CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $(PNG_CFLAGS) $< $(CORE_LIB) -o $@ $(PNG_LIBS) -lm

$(ASAN_DIR)/ig_workbench_ui.o: $(WORKBENCH_SRCS) $(WORKBENCH_HDR) $(CORE_HEADERS) | $(ASAN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -c $< -o $@

$(TEST_SITE_ASAN): tests/test_site_churn_asan.c $(SITE_SRCS) $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(WORKBENCH_HDR) $(ASAN_DIR)/ig_workbench_ui.o $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -pthread -I$(BUILD_DIR) -rdynamic tests/test_site_churn_asan.c $(ASAN_DIR)/ig_workbench_ui.o $(ASAN_CORE_OBJ) -o $@ -lm -ldl

test-m4: tools examples flagship-mod $(TEST_M4_BIN) $(TEST_SITE_ASAN)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_SITE_ASAN)
	./$(TEST_M4_BIN)

WL_SERVER_CFLAGS := $(shell $(PKG_CONF) --cflags wayland-server 2>/dev/null)
WL_SERVER_LIBS   := $(shell $(PKG_CONF) --libs wayland-server 2>/dev/null)
TEST_WL_LAYER_BIN    := $(BIN_DIR)/test_wayland_layer
TEST_WL_LAYER_ASAN   := $(BIN_DIR)/test_wayland_layer_asan
TEST_WL_LOCK_BIN     := $(BIN_DIR)/test_wayland_session_lock
TEST_WL_LOCK_ASAN    := $(BIN_DIR)/test_wayland_session_lock_asan
TEST_V5_M3_WL_BIN    := $(BIN_DIR)/test_v5_m3_wayland
TEST_V5_M3_WL_ASAN   := $(BIN_DIR)/test_v5_m3_wayland_asan
TEST_V5_M3_IME_BIN   := $(BIN_DIR)/test_v5_m3_emoji_ime
TEST_V5_M3_IME_ASAN  := $(BIN_DIR)/test_v5_m3_emoji_ime_asan

$(TEST_M2_BIN): tests/test_m2_render.c examples/m2_showcase_scene.h examples/flagship_site/site_music_viz.h examples/flagship_site/site_nocturne.h $(M2_TEST_SHADER_HDRS) $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) tests/test_m2_render.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)

$(TEST_WL_LAYER_BIN): tests/test_wayland_layer.c $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $(WL_SERVER_CFLAGS) -pthread tests/test_wayland_layer.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS) $(WL_SERVER_LIBS)

$(TEST_WL_LAYER_ASAN): tests/test_wayland_layer.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_text_fallback.h src/backends/vulkan/ig_vk.c $(wildcard src/backends/vulkan/ig_vk_*.h) src/backends/wayland/ig_wayland.c src/backends/wayland/ig_wayland_fit.h src/backends/wayland/ig_wayland_subpixel.h src/backends/wayland/ig_wayland_pacing.h src/backends/wayland/ig_wayland_ime.h src/backends/wayland/ig_wayland_chaos.h src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(M2_SPV_HEADERS) $(ASAN_CORE_OBJ) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS) $(WL_SERVER_CFLAGS) -pthread \
		tests/test_wayland_layer.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_vk.c src/backends/wayland/ig_wayland.c src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(ASAN_CORE_OBJ) \
		-o $@ $(WL_LIBS) $(WL_SERVER_LIBS)

$(TEST_WL_LOCK_BIN): tests/test_wayland_session_lock.c $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $(WL_SERVER_CFLAGS) -pthread tests/test_wayland_session_lock.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS) $(WL_SERVER_LIBS)

$(TEST_WL_LOCK_ASAN): tests/test_wayland_session_lock.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_text_fallback.h src/backends/vulkan/ig_vk.c $(wildcard src/backends/vulkan/ig_vk_*.h) src/backends/wayland/ig_wayland.c src/backends/wayland/ig_wayland_fit.h src/backends/wayland/ig_wayland_subpixel.h src/backends/wayland/ig_wayland_pacing.h src/backends/wayland/ig_wayland_ime.h src/backends/wayland/ig_wayland_chaos.h src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(M2_SPV_HEADERS) $(ASAN_CORE_OBJ) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS) $(WL_SERVER_CFLAGS) -pthread \
		tests/test_wayland_session_lock.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_vk.c src/backends/wayland/ig_wayland.c src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(ASAN_CORE_OBJ) \
		-o $@ $(WL_LIBS) $(WL_SERVER_LIBS)

$(TEST_V5_M3_WL_BIN): tests/test_v5_m3_wayland.c tests/test_v5_m3_wayland_mock.h tests/test_v5_m3_wayland_extra.h $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $(WL_SERVER_CFLAGS) -pthread tests/test_v5_m3_wayland.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS) $(WL_SERVER_LIBS)

$(TEST_V5_M3_WL_ASAN): tests/test_v5_m3_wayland.c tests/test_v5_m3_wayland_mock.h tests/test_v5_m3_wayland_extra.h src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_text_fallback.h src/backends/vulkan/ig_vk.c $(wildcard src/backends/vulkan/ig_vk_*.h) src/backends/wayland/ig_wayland.c src/backends/wayland/ig_wayland_fit.h src/backends/wayland/ig_wayland_subpixel.h src/backends/wayland/ig_wayland_pacing.h src/backends/wayland/ig_wayland_ime.h src/backends/wayland/ig_wayland_chaos.h src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(M2_SPV_HEADERS) $(ASAN_CORE_OBJ) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS) $(WL_SERVER_CFLAGS) -pthread \
		tests/test_v5_m3_wayland.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_vk.c src/backends/wayland/ig_wayland.c src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(ASAN_CORE_OBJ) \
		-o $@ $(WL_LIBS) $(WL_SERVER_LIBS)

$(TEST_V5_M3_IME_BIN): tests/test_v5_m3_emoji_ime.c tests/test_v5_m3_ime_mock.h $(CORE_LIB) $(NATIVE_LIB) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) $(WL_SERVER_CFLAGS) -pthread tests/test_v5_m3_emoji_ime.c $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS) $(WL_SERVER_LIBS)

$(TEST_V5_M3_IME_ASAN): tests/test_v5_m3_emoji_ime.c tests/test_v5_m3_ime_mock.h src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_text_fallback.h src/backends/vulkan/ig_vk.c $(wildcard src/backends/vulkan/ig_vk_*.h) src/backends/wayland/ig_wayland.c src/backends/wayland/ig_wayland_fit.h src/backends/wayland/ig_wayland_subpixel.h src/backends/wayland/ig_wayland_pacing.h src/backends/wayland/ig_wayland_ime.h src/backends/wayland/ig_wayland_chaos.h src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(M2_SPV_HEADERS) $(ASAN_CORE_OBJ) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS) $(WL_SERVER_CFLAGS) -pthread \
		tests/test_v5_m3_emoji_ime.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_vk.c src/backends/wayland/ig_wayland.c src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(ASAN_CORE_OBJ) \
		-o $@ $(WL_LIBS) $(WL_SERVER_LIBS)

m2: $(M2_SHOWCASE_BIN)

test-wayland-layer: $(TEST_WL_LAYER_BIN)
	./$(TEST_WL_LAYER_BIN)

test-wayland-session-lock: $(TEST_WL_LOCK_BIN)
	./$(TEST_WL_LOCK_BIN)

test-v5-m3-wayland: $(TEST_V5_M3_WL_BIN) $(TEST_V5_M3_WL_ASAN)
	./$(TEST_V5_M3_WL_BIN)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M3_WL_ASAN)

test-v5-m3-emoji-ime: $(TEST_V5_M3_IME_BIN) $(TEST_V5_M3_IME_ASAN)
	./$(TEST_V5_M3_IME_BIN)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M3_IME_ASAN)

test-m2: $(TEST_M2_BIN) $(TEST_WL_LAYER_BIN) $(TEST_WL_LOCK_BIN)
	./$(TEST_M2_BIN)
	./$(TEST_WL_LAYER_BIN)
	./$(TEST_WL_LOCK_BIN)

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

$(TEST_OS_NATIVE_ASAN): tests/test_os_plumbing.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_text_fallback.h src/backends/vulkan/ig_vk.c $(wildcard src/backends/vulkan/ig_vk_*.h) src/backends/wayland/ig_wayland.c src/backends/wayland/ig_wayland_fit.h src/backends/wayland/ig_wayland_subpixel.h src/backends/wayland/ig_wayland_pacing.h src/backends/wayland/ig_wayland_ime.h src/backends/wayland/ig_wayland_chaos.h src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(M2_SPV_HEADERS) $(ASAN_CORE_OBJ) | $(BIN_DIR)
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

# ── Pure-C11 AI & Agent Engine + UI Components Suite (gcc, clang, musl, ASan) ─
$(TEST_AGENT_BIN): tests/test_agent.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_AGENT_CLANG): tests/test_agent.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_AGENT_MUSL): tests/test_agent.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_AGENT_ASAN): tests/test_agent.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-agent: $(TEST_AGENT_BIN) $(TEST_AGENT_CLANG) $(TEST_AGENT_MUSL) $(TEST_AGENT_ASAN)
	./$(TEST_AGENT_BIN)
	./$(TEST_AGENT_CLANG)
	./$(TEST_AGENT_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_AGENT_ASAN)

# ── v0.5.0-M1A: Formatted/Persistent Signals, Keymap, Collections & VGRID ────
$(TEST_V5_M1A_BIN): tests/test_v5_m1a.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -D_POSIX_C_SOURCE=200809L -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M1A_CLANG): tests/test_v5_m1a.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -D_POSIX_C_SOURCE=200809L -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M1A_MUSL): tests/test_v5_m1a.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -D_POSIX_C_SOURCE=200809L -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M1A_ASAN): tests/test_v5_m1a.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -D_POSIX_C_SOURCE=200809L $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m1a: $(TEST_V5_M1A_BIN) $(TEST_V5_M1A_CLANG) $(TEST_V5_M1A_MUSL) $(TEST_V5_M1A_ASAN)
	./$(TEST_V5_M1A_BIN)
	./$(TEST_V5_M1A_CLANG)
	./$(TEST_V5_M1A_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M1A_ASAN)

# ── Freestanding wasm32 Showcases (WebGPU WGSL + WebGL2 GLSL ES 3.00) ────────
WASM_HELLO_OUT := site/igni_hello.wasm
WASM_M2_OUT    := site/igni_m2.wasm
WASM_M3_OUT    := site/igni_m3.wasm
WASM_SITE_OUT  := site/igni_site.wasm

WASM_HELLO_MAX_BYTES := 249856

wasm-hello:
	@echo "ERROR: Use \`./bin/igni build examples/hello_app --wasm --release --out site/igni_hello.wasm\` (make is SDK & tests only)." >&2; exit 2

_wasm-hello-internal: $(WASM_HELLO_OUT)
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
		$(foreach f,$(sort $(wildcard include/igni/core/*.h)),usr/include/igni/core/$(notdir $(f))=$(f)) \
		$(foreach f,$(sort $(wildcard src/backends/wasm/studio_inc/*.h)),usr/include/$(notdir $(f))=$(f)) \
		usr/include/sys/types.h=src/backends/wasm/studio_inc/sys/types.h

studio-sdk: $(STUDIO_SDK_JSON)

IGNI_CLI_BIN       ?= $(if $(wildcard $(IGNI_BIN)),$(IGNI_BIN),$(if $(wildcard $(MUSL_IGNI_BIN)),$(MUSL_IGNI_BIN),$(IGNI_BIN)))
WASM_CHUNK_CFLAGS  := $(WASM_CORE_CFLAGS) -fPIC -fvisibility=hidden -I$(BUILD_DIR)
WASM_PIC_OBJS      := \
	$(WASM_DIR)/chunk_keymap.o \
	$(WASM_DIR)/chunk_collections.o \
	$(WASM_DIR)/chunk_vgrid.o \
	$(WASM_DIR)/chunk_psig.o \
	$(WASM_DIR)/chunk_datagrid.o \
	$(WASM_DIR)/chunk_resource.o \
	$(WASM_DIR)/chunk_temporal.o \
	$(WASM_DIR)/chunk_widgets_v4.o \
	$(WASM_DIR)/chunk_agent.o \
	$(WASM_DIR)/chunk_agent_ui.o \
	$(WASM_DIR)/chunk_interactive.o \
	$(WASM_DIR)/chunk_canvas.o \
	$(WASM_DIR)/chunk_canvas_viewport.o \
	$(WASM_DIR)/chunk_comp_listitem.o \
	$(WASM_DIR)/chunk_dnd.o \
	$(WASM_DIR)/chunk_arctext.o \
	$(WASM_DIR)/chunk_gesture.o \
	$(WASM_DIR)/chunk_smooth.o \
	$(WASM_DIR)/chunk_action.o \
	$(WASM_DIR)/chunk_shader_transpile.o \
	$(WASM_DIR)/chunk_shader_playground.o \
	$(WASM_DIR)/chunk_workbench_ui.o \
	$(WASM_DIR)/chunk_channel.o

wasm-site:
	@echo "ERROR: Use \`./bin/igni build examples/flagship_site --wasm --release --out site/igni_site.wasm\` (make is SDK & tests only)." >&2; exit 2

_wasm-site-internal: $(WASM_SITE_OUT) $(STUDIO_SDK_JSON) $(CHECK_SDK_DRIFT_BIN)
	@mkdir -p site/shaders/webgpu site/shaders/webgl2
	@cp -f shaders/webgpu/*.wgsl site/shaders/webgpu/
	@cp -f shaders/webgl2/*.vert shaders/webgl2/*.frag site/shaders/webgl2/
	./$(CHECK_SDK_DRIFT_BIN) --check-wasm-chunks
	@ls -lh $(WASM_SITE_OUT) site/chunks/igni_site_*.wasm $(STUDIO_SDK_JSON) site/studio/cc.wasm

wasm: core-wasm _wasm-hello-internal wasm-m2 wasm-m3 _wasm-site-internal

$(WASM_HELLO_OUT): $(IGNI_CLI_BIN) $(WASM_LTO_SDK_OBJS) examples/hello_app/main.c | $(WASM_DIR)
	./$(IGNI_CLI_BIN) build examples/hello_app --wasm --release --out $@ --force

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

$(WASM_DIR)/ig_workbench_ui.o: $(WORKBENCH_SRCS) $(WORKBENCH_HDR) $(CORE_HEADERS) | $(WASM_DIR)
	$(CLANG) $(WASM_CORE_CFLAGS) -c $< -o $@

$(WASM_DIR)/chunk_workbench_ui.o: $(WORKBENCH_SRCS) $(WORKBENCH_HDR) $(CORE_HEADERS) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $@

workbench-wasm-obj: $(WASM_DIR)/ig_workbench_ui.o $(WASM_DIR)/chunk_workbench_ui.o
	@ls -lh $(WASM_DIR)/ig_workbench_ui.o $(WASM_DIR)/chunk_workbench_ui.o

$(WASM_DIR)/chunk_shader_transpile.o: src/core/ig_shader_transpile.c include/igni/core/ig_shader_transpile.h | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $@

$(WASM_DIR)/chunk_shader_playground.o: src/core/ig_shader_playground.c $(CORE_HEADERS) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -c $< -o $@

$(WASM_DIR)/chunk_datagrid.o: src/core/ig_datagrid.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_keymap.o: src/core/ig_keymap.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_gesture.o: src/core/ig_gesture.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_smooth.o: src/core/ig_smooth.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_channel.o: src/core/ig_channel.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_action.o: src/core/ig_action.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_collections.o: src/core/ig_collections.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_vgrid.o: src/core/ig_vgrid.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_psig.o: src/core/ig_psig.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_resource.o: src/core/ig_resource.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_temporal.o: src/core/ig_temporal.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_widgets_v4.o: src/core/ig_widgets_v4.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_agent.o: src/core/ig_agent.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_agent_ui.o: src/core/ig_agent_ui.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_interactive.o: src/core/ig_interactive.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_canvas.o: src/core/ig_canvas.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_canvas_viewport.o: src/core/ig_canvas_viewport.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_comp_listitem.o: src/core/ig_comp_listitem.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_dnd.o: src/core/ig_comp_dnd.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_DIR)/chunk_arctext.o: src/core/ig_comp_arctext.c $(CORE_HEADERS) $(CORE_INTERNAL) | $(WASM_DIR)
	$(CLANG) $(WASM_CHUNK_CFLAGS) -Isrc/core -c $< -o $@

$(WASM_PIC_LIB): $(WASM_PIC_OBJS) | $(WASM_DIR)
	rm -f $@ && ar rcs $@ $^

$(WASM_SITE_OUT): $(IGNI_CLI_BIN) $(WASM_LTO_SDK_OBJS) \
                  $(SITE_SRCS) $(wildcard examples/flagship_site/chunks/*.c) examples/flagship_site/wasm_exports.rsp \
                  $(SITE_SHADER_HDRS) $(SITE_DATA_BLOB_HDRS) $(WORKBENCH_HDR) | $(WASM_DIR)
	./$(IGNI_CLI_BIN) build examples/flagship_site --wasm --release --out $@
	@touch $@

# ── M10: SDK Packaging (make install PREFIX=... DESTDIR=...) ──────────────────
install: $(CORE_LIB) $(NATIVE_LIB) $(FULL_LIB) $(RELEASE_LIB) $(PC_FILE) $(IGNI_BIN)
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
	@install -m 644 $(CORE_LIB) $(NATIVE_LIB) $(FULL_LIB) $(RELEASE_LIB) $(DESTDIR)$(PREFIX)/lib/
	@sed 's|^prefix=.*|prefix=$(PREFIX)|' $(PC_FILE) > $(DESTDIR)$(PREFIX)/lib/pkgconfig/igni.pc && chmod 644 $(DESTDIR)$(PREFIX)/lib/pkgconfig/igni.pc
	@install -m 755 $(IGNI_BIN) $(DESTDIR)$(PREFIX)/bin/
	@install -m 644 skills/igni-craft/SKILL.md $(DESTDIR)$(PREFIX)/share/igni/skills/igni-craft/
	@install -m 644 skills/igni-testing/SKILL.md $(DESTDIR)$(PREFIX)/share/igni/skills/igni-testing/
	@install -m 644 skills/igni-components/SKILL.md $(DESTDIR)$(PREFIX)/share/igni/skills/igni-components/
	@install -m 644 skills/igni-shaders/SKILL.md $(DESTDIR)$(PREFIX)/share/igni/skills/igni-shaders/
	@install -m 644 skills/igni-backends/SKILL.md $(DESTDIR)$(PREFIX)/share/igni/skills/igni-backends/
	@install -m 644 src/backends/wasm/wasm_libc/*.h $(DESTDIR)$(PREFIX)/share/igni/wasm/wasm_libc/
	@install -m 644 site/igni_host.js site/igni_webgpu.js site/igni_webgl2.js site/igni_web_os.js $(DESTDIR)$(PREFIX)/share/igni/wasm/
	@install -m 644 shaders/webgpu/*.wgsl $(DESTDIR)$(PREFIX)/share/igni/wasm/shaders/webgpu/
	@install -m 644 shaders/webgl2/*.vert shaders/webgl2/*.frag $(DESTDIR)$(PREFIX)/share/igni/wasm/shaders/webgl2/
	@for obj in wasm_libc.o wasm_core_unity.o wasm_backend.o libigni_wasm_os.a libigni_wasm_pic.a wasm_image_load.o; do \
		if [ -f "$(WASM_SDK_DIR)/$$obj" ]; then \
			install -m 644 "$(WASM_SDK_DIR)/$$obj" "$(DESTDIR)$(PREFIX)/share/igni/wasm/"; \
		fi; \
	done

# ── M10: Comprehensive Pure-C11 CLI Toolchain & SDK Packaging Suite ───────────
TEST_M10_BIN := $(BIN_DIR)/test_m10_tools

$(TEST_M10_BIN): tests/test_m10_tools.c tools/ig_minipng.c tools/ig_minipng.h tools/ig_cdp_bridge.h $(CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) -pthread -Iinclude -Iinclude/igni/core tests/test_m10_tools.c tools/ig_minipng.c $(CORE_LIB) -o $@ -lm

test-m10: tools $(CHECK_SDK_DRIFT_BIN) examples $(FULL_LIB) $(PC_FILE) $(PC_UNINSTALLED_FILE) $(GEN_API_DOCS_BIN) $(GEN_BENCH_BIN) $(TEST_M10_BIN)
	./$(TEST_M10_BIN)

# ── v0.5.0-M4 Item 28: <igni/short.h> Default & 5 App Blueprints Suite ───────
TEST_V5_M4_BP_BIN := $(BIN_DIR)/test_v5_m4_blueprints

$(TEST_V5_M4_BP_BIN): tests/test_v5_m4_blueprints.c | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) tests/test_v5_m4_blueprints.c -o $@

test-v5-m4-blueprints: tools musl-tools $(FULL_LIB) wasm-sdk-objs $(TEST_V5_M4_BP_BIN)
	./$(TEST_V5_M4_BP_BIN)

# ── Shared Pure-C11 Workbench UI Suite (gcc, clang, musl, ASan, freestanding wasm32) ─
TEST_WB_BIN   := $(BIN_DIR)/test_workbench_shared
TEST_WB_CLANG := $(BIN_DIR)/test_workbench_shared_clang
TEST_WB_MUSL  := $(BIN_DIR)/test_workbench_shared_musl
TEST_WB_ASAN  := $(BIN_DIR)/test_workbench_shared_asan

$(TEST_WB_BIN): tests/test_workbench_shared.c $(WORKBENCH_SRCS) $(WORKBENCH_HDR) $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core tests/test_workbench_shared.c src/workbench/ig_workbench_ui.c $(GCC_CORE_LIB) -o $@ -lm

$(TEST_WB_CLANG): tests/test_workbench_shared.c $(WORKBENCH_SRCS) $(WORKBENCH_HDR) $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core tests/test_workbench_shared.c src/workbench/ig_workbench_ui.c $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_WB_MUSL): tests/test_workbench_shared.c $(WORKBENCH_SRCS) $(WORKBENCH_HDR) $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core tests/test_workbench_shared.c src/workbench/ig_workbench_ui.c $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_WB_ASAN): tests/test_workbench_shared.c $(WORKBENCH_SRCS) $(WORKBENCH_HDR) $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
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

test-build-transforms: tools musl-tools $(FULL_LIB) $(RELEASE_LIB) $(FLAGSHIP_MOD_SO) wasm-sdk-objs $(TEST_P2B_BIN)
	./$(TEST_P2B_BIN)

# ── Unified `igni check` + `igni audit --explore` Overlay & Contact-Sheet Suite ─
TEST_CHECK_BIN := $(BIN_DIR)/test_igni_check

$(TEST_CHECK_BIN): tests/test_igni_check.c tools/ig_minipng.c tools/ig_minipng.h | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) tests/test_igni_check.c tools/ig_minipng.c -o $@

test-igni-check: tools $(FULL_LIB) $(SITE_APP_BIN) $(TEST_CHECK_BIN)
	./$(TEST_CHECK_BIN)

# ── v0.5.0-M4 Items 25 & 27: Dynamic Tick Gate, Pixel Shader/Vector Audit & --ref Diff ─
TEST_V5_M4_CHK_BIN := $(BIN_DIR)/test_v5_m4_check

$(TEST_V5_M4_CHK_BIN): tests/test_v5_m4_check.c tools/ig_minipng.c tools/ig_minipng.h | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) tests/test_v5_m4_check.c tools/ig_minipng.c -o $@

test-v5-m4-check: tools musl-tools $(FULL_LIB) $(HELLO_APP_BIN) $(NOTES_APP_BIN) $(SYSMON_APP_BIN) $(SITE_APP_BIN) $(TEST_V5_M4_CHK_BIN)
	./$(TEST_V5_M4_CHK_BIN)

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

# ── Break-Word, .max_lines, IG_ICON_BUTTON Tooltips, Stress-Text & Lint Hygiene ─
TEST_TXT_BIN   := $(BIN_DIR)/test_text_stress_and_lint
TEST_TXT_CLANG := $(BIN_DIR)/test_text_stress_and_lint_clang
TEST_TXT_MUSL  := $(BIN_DIR)/test_text_stress_and_lint_musl
TEST_TXT_ASAN  := $(BIN_DIR)/test_text_stress_and_lint_asan

$(TEST_TXT_BIN): tests/test_text_stress_and_lint.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_TXT_CLANG): tests/test_text_stress_and_lint.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_TXT_MUSL): tests/test_text_stress_and_lint.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_TXT_ASAN): tests/test_text_stress_and_lint.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-text-stress: tools $(TEST_TXT_BIN) $(TEST_TXT_CLANG) $(TEST_TXT_MUSL) $(TEST_TXT_ASAN)
	./$(TEST_TXT_BIN)
	./$(TEST_TXT_CLANG)
	./$(TEST_TXT_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_TXT_ASAN)

# ── Deterministic Input & Placeholder Overflow Auditing Suite ─────────────────
TEST_IN_OV_BIN   := $(BIN_DIR)/test_input_overflow_audit
TEST_IN_OV_CLANG := $(BIN_DIR)/test_input_overflow_audit_clang
TEST_IN_OV_MUSL  := $(BIN_DIR)/test_input_overflow_audit_musl
TEST_IN_OV_ASAN  := $(BIN_DIR)/test_input_overflow_audit_asan

$(TEST_IN_OV_BIN): tests/test_input_overflow_audit.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_IN_OV_CLANG): tests/test_input_overflow_audit.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_IN_OV_MUSL): tests/test_input_overflow_audit.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_IN_OV_ASAN): tests/test_input_overflow_audit.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-input-overflow: tools $(FULL_LIB) $(TEST_IN_OV_BIN) $(TEST_IN_OV_CLANG) $(TEST_IN_OV_MUSL) $(TEST_IN_OV_ASAN)
	./$(TEST_IN_OV_BIN)
	./$(TEST_IN_OV_CLANG)
	./$(TEST_IN_OV_MUSL)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_IN_OV_ASAN)

# ── v0.5.0-M1B: Declarative Positioning, Sticky, Interactive States, Hover Reveal & FLIP ─
$(TEST_V5_M1B_BIN): tests/test_v5_m1b.c $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M1B_CLANG): tests/test_v5_m1b.c $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M1B_MUSL): tests/test_v5_m1b.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M1B_ASAN): tests/test_v5_m1b.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m1b: $(TEST_V5_M1B_BIN) $(TEST_V5_M1B_CLANG) $(TEST_V5_M1B_MUSL) $(TEST_V5_M1B_ASAN)
	./$(TEST_V5_M1B_BIN)
	./$(TEST_V5_M1B_CLANG)
	./$(TEST_V5_M1B_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M1B_ASAN)

# ── v0.5.0-M2: Media- & Inline-Ready IG_SLIDER / IG_SLIDER_V Suite ───────────
$(TEST_V5_M2_SL_BIN): tests/test_v5_m2_slider.c $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M2_SL_CLANG): tests/test_v5_m2_slider.c $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M2_SL_MUSL): tests/test_v5_m2_slider.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M2_SL_ASAN): tests/test_v5_m2_slider.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m2-slider: $(TEST_V5_M2_SL_BIN) $(TEST_V5_M2_SL_CLANG) $(TEST_V5_M2_SL_MUSL) $(TEST_V5_M2_SL_ASAN)
	./$(TEST_V5_M2_SL_BIN)
	./$(TEST_V5_M2_SL_CLANG)
	./$(TEST_V5_M2_SL_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M2_SL_ASAN)

# ── v0.5.0-M2 Slice W3: Multi-Texture Custom Shaders (u_image + u_image_b) ──
$(TEST_V5_M2_DUAL_BIN): tests/test_v5_m2_dual_tex.c $(GCC_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M2_DUAL_CLANG): tests/test_v5_m2_dual_tex.c $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M2_DUAL_MUSL): tests/test_v5_m2_dual_tex.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M2_DUAL_ASAN): tests/test_v5_m2_dual_tex.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

$(TEST_V5_M2_DUAL_VK): tests/test_v5_m2_dual_tex.c $(FULL_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) -DIG_TEST_DUAL_TEX_VK $< $(FULL_LIB) -o $@ $(WL_LIBS) -ldl

test-v5-m2-dual-tex: tools $(TEST_V5_M2_DUAL_BIN) $(TEST_V5_M2_DUAL_CLANG) $(TEST_V5_M2_DUAL_MUSL) $(TEST_V5_M2_DUAL_ASAN) $(TEST_V5_M2_DUAL_VK)
	./$(TEST_V5_M2_DUAL_BIN)
	./$(TEST_V5_M2_DUAL_CLANG)
	./$(TEST_V5_M2_DUAL_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M2_DUAL_ASAN)
	./$(TEST_V5_M2_DUAL_VK)

# ── v0.5.0-M2: Immediate-Inside-Retained IG_CANVAS_2D Painter & Pan/Zoom Viewport ─
$(TEST_V5_M2C_BIN): tests/test_v5_m2_canvas.c $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M2C_CLANG): tests/test_v5_m2_canvas.c $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M2C_MUSL): tests/test_v5_m2_canvas.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M2C_ASAN): tests/test_v5_m2_canvas.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m2-canvas: $(TEST_V5_M2C_BIN) $(TEST_V5_M2C_CLANG) $(TEST_V5_M2C_MUSL) $(TEST_V5_M2C_ASAN)
	./$(TEST_V5_M2C_BIN)
	./$(TEST_V5_M2C_CLANG)
	./$(TEST_V5_M2C_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M2C_ASAN)

# ── v0.5.0-M2: Rich Multi-Slot IG_LIST_ITEM & IG_INLINE_EDIT Suite ───────────
$(TEST_V5_M2_LI_BIN): tests/test_v5_m2_listitem.c $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M2_LI_CLANG): tests/test_v5_m2_listitem.c $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M2_LI_MUSL): tests/test_v5_m2_listitem.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M2_LI_ASAN): tests/test_v5_m2_listitem.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m2-listitem: $(TEST_V5_M2_LI_BIN) $(TEST_V5_M2_LI_CLANG) $(TEST_V5_M2_LI_MUSL) $(TEST_V5_M2_LI_ASAN)
	./$(TEST_V5_M2_LI_BIN)
	./$(TEST_V5_M2_LI_CLANG)
	./$(TEST_V5_M2_LI_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M2_LI_ASAN)

# ── v0.5.0-M2: Expanded Icons, Circular/Custom-Vec Icon Button & IG_STROKE_VIEWBOX ─
$(TEST_V5_M2_IC_BIN): tests/test_v5_m2_icons.c $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M2_IC_CLANG): tests/test_v5_m2_icons.c $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M2_IC_MUSL): tests/test_v5_m2_icons.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M2_IC_ASAN): tests/test_v5_m2_icons.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m2-icons: $(TEST_V5_M2_IC_BIN) $(TEST_V5_M2_IC_CLANG) $(TEST_V5_M2_IC_MUSL) $(TEST_V5_M2_IC_ASAN)
	./$(TEST_V5_M2_IC_BIN)
	./$(TEST_V5_M2_IC_CLANG)
	./$(TEST_V5_M2_IC_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M2_IC_ASAN)

# ── v0.5.0-M2: Custom-Row 64-Bit Keyed IG_DND_LIST Suite ─────────────────────
$(TEST_V5_M2_DND_BIN): tests/test_v5_m2_dnd.c $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M2_DND_CLANG): tests/test_v5_m2_dnd.c $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M2_DND_MUSL): tests/test_v5_m2_dnd.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M2_DND_ASAN): tests/test_v5_m2_dnd.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m2-dnd: $(TEST_V5_M2_DND_BIN) $(TEST_V5_M2_DND_CLANG) $(TEST_V5_M2_DND_MUSL) $(TEST_V5_M2_DND_ASAN)
	./$(TEST_V5_M2_DND_BIN)
	./$(TEST_V5_M2_DND_CLANG)
	./$(TEST_V5_M2_DND_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M2_DND_ASAN)

# ── v0.5.0-M3 Slice W2: Opt-In Theme-Aware SVG & Fontconfig PUA Loader Suite ─
FC_CFLAGS := $(shell $(PKG_CONF) --cflags fontconfig 2>/dev/null)
FC_LIBS   := $(shell $(PKG_CONF) --libs fontconfig 2>/dev/null)

ASSET_SRCS := src/backends/ig_asset_svg_geom.c src/backends/ig_asset_svg_parse.c src/backends/ig_asset_svg_raster.c src/backends/ig_asset_svg.c src/backends/ig_asset_font.c

$(TEST_V5_M3_ASSET_BIN): tests/test_v5_m3_asset_load.c $(NATIVE_LIB) $(CORE_LIB) include/igni/backends/ig_asset_load.h $(CORE_HEADERS) | $(BIN_DIR)
	gcc $(STRICT_C11) -Wpedantic -Wstrict-aliasing=2 $(OPT) -Iinclude -Iinclude/igni/core $(FC_CFLAGS) $< $(NATIVE_LIB) $(CORE_LIB) -o $@ $(FC_LIBS) -lm

$(TEST_V5_M3_ASSET_CLANG): tests/test_v5_m3_asset_load.c $(ASSET_SRCS) src/backends/ig_asset_svg_internal.h include/igni/backends/ig_asset_load.h $(CLANG_CORE_LIB) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) -Wpedantic -Wstrict-aliasing=2 $(OPT) -Iinclude -Iinclude/igni/core $(FC_CFLAGS) tests/test_v5_m3_asset_load.c $(ASSET_SRCS) $(CLANG_CORE_LIB) -o $@ $(FC_LIBS) -lm

$(TEST_V5_M3_ASSET_ASAN): tests/test_v5_m3_asset_load.c $(ASSET_SRCS) src/backends/ig_asset_svg_internal.h include/igni/backends/ig_asset_load.h $(ASAN_CORE_OBJ) $(CORE_HEADERS) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -Wpedantic -Wstrict-aliasing=2 $(FC_CFLAGS) tests/test_v5_m3_asset_load.c $(ASSET_SRCS) $(ASAN_CORE_OBJ) -o $@ $(FC_LIBS) -lm

test-v5-m3-asset: $(TEST_V5_M3_ASSET_BIN) $(TEST_V5_M3_ASSET_CLANG) $(TEST_V5_M3_ASSET_ASAN)
	./$(TEST_V5_M3_ASSET_BIN)
	./$(TEST_V5_M3_ASSET_CLANG)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M3_ASSET_ASAN)

# ── v0.5.0-M3 Slice W1: Opt-In Curved / Arched Text Primitive (IG_ARC_TEXT) ──
$(TEST_V5_M3_ARC_BIN): tests/test_v5_m3_arctext.c $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M3_ARC_CLANG): tests/test_v5_m3_arctext.c $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M3_ARC_MUSL): tests/test_v5_m3_arctext.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M3_ARC_ASAN): tests/test_v5_m3_arctext.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m3-arctext: $(TEST_V5_M3_ARC_BIN) $(TEST_V5_M3_ARC_CLANG) $(TEST_V5_M3_ARC_MUSL) $(TEST_V5_M3_ARC_ASAN)
	./$(TEST_V5_M3_ARC_BIN)
	./$(TEST_V5_M3_ARC_CLANG)
	./$(TEST_V5_M3_ARC_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M3_ARC_ASAN)

# ── v0.5.0-M4 Item 26: `igni lint` Anti-Off-Road & Modular Split Guidance Suite ─
$(TEST_V5_M4_LINT_BIN): tests/test_v5_m4_lint.c | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) $< -o $@

$(TEST_V5_M4_LINT_CLANG): tests/test_v5_m4_lint.c | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) $< -o $@

$(TEST_V5_M4_LINT_ASAN): tests/test_v5_m4_lint.c | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< -o $@

test-v5-m4-lint: tools musl-tools $(TEST_V5_M4_LINT_BIN) $(TEST_V5_M4_LINT_CLANG) $(TEST_V5_M4_LINT_ASAN)
	./$(TEST_V5_M4_LINT_BIN)
	./$(TEST_V5_M4_LINT_CLANG)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M4_LINT_ASAN)

# ── v0.5.0-M3 Slice W3: Baseline Alignment, Tabular Nums, Letter-Spacing & Weights ─
$(TEST_V5_M3_TYPO_BIN): tests/test_v5_m3_typography.c $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M3_TYPO_CLANG): tests/test_v5_m3_typography.c $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M3_TYPO_MUSL): tests/test_v5_m3_typography.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M3_TYPO_ASAN): tests/test_v5_m3_typography.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

$(TEST_V5_M3_TYPO_VK): tests/test_v5_m3_typography.c $(FULL_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) include/igni/backends/vulkan/ig_text_atlas.h | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) -DIG_TEST_TYPO_VK $< $(FULL_LIB) -o $@ $(WL_LIBS) -ldl

test-v5-m3-typography: $(TEST_V5_M3_TYPO_BIN) $(TEST_V5_M3_TYPO_CLANG) $(TEST_V5_M3_TYPO_MUSL) $(TEST_V5_M3_TYPO_ASAN) $(TEST_V5_M3_TYPO_VK)
	./$(TEST_V5_M3_TYPO_BIN)
	./$(TEST_V5_M3_TYPO_CLANG)
	./$(TEST_V5_M3_TYPO_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M3_TYPO_ASAN)
	./$(TEST_V5_M3_TYPO_VK)

# ── v0.5.0-M3 Item 15: Native & OLED Text Clarity Quantitative & Visual Regression Suite ─
$(TEST_V5_M3_OLED_BIN): tests/test_v5_m3_oled_text.c tools/ig_minipng.c tools/ig_minipng.h src/backends/vulkan/ig_vk_spv_delta.h $(M2_SPV_HEADERS) $(FULL_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) include/igni/backends/vulkan/ig_text_atlas.h include/igni/backends/wayland/ig_wayland.h | $(BIN_DIR)
	$(CC) $(NATIVE_CFLAGS) tests/test_v5_m3_oled_text.c tools/ig_minipng.c $(FULL_LIB) -o $@ $(WL_LIBS) -ldl

$(TEST_V5_M3_OLED_ASAN): tests/test_v5_m3_oled_text.c tools/ig_minipng.c tools/ig_minipng.h src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_text_fallback.h src/backends/vulkan/ig_vk.c $(wildcard src/backends/vulkan/ig_vk_*.h) src/backends/wayland/ig_wayland.c src/backends/wayland/ig_wayland_fit.h src/backends/wayland/ig_wayland_subpixel.h src/backends/wayland/ig_wayland_pacing.h src/backends/wayland/ig_wayland_ime.h src/backends/wayland/ig_wayland_chaos.h src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(M2_SPV_HEADERS) $(ASAN_CORE_OBJ) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -Iinclude/igni/backends/vulkan -Iinclude/igni/backends/wayland -I$(BUILD_DIR) -I$(PROTO_OUT) $(WL_CFLAGS) tests/test_v5_m3_oled_text.c tools/ig_minipng.c src/backends/vulkan/ig_text_atlas.c src/backends/vulkan/ig_vk.c src/backends/wayland/ig_wayland.c src/backends/wayland/ig_linux_os.c $(PROTO_SRCS) $(ASAN_CORE_OBJ) -o $@ $(WL_LIBS) -ldl

test-v5-m3-oled-text: $(TEST_V5_M3_OLED_BIN) $(TEST_V5_M3_OLED_ASAN)
	./$(TEST_V5_M3_OLED_BIN)
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M3_OLED_ASAN)

# ── v0.5.0-M3: Discrete Wheel v120, Core Gestures, Key/Multi-Click & POINTER_CANCEL ─
$(TEST_V5_M3_IN_BIN): tests/test_v5_m3_input.c $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M3_IN_CLANG): tests/test_v5_m3_input.c $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M3_IN_MUSL): tests/test_v5_m3_input.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M3_IN_ASAN): tests/test_v5_m3_input.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m3-input: $(TEST_V5_M3_IN_BIN) $(TEST_V5_M3_IN_CLANG) $(TEST_V5_M3_IN_MUSL) $(TEST_V5_M3_IN_ASAN)
	./$(TEST_V5_M3_IN_BIN)
	./$(TEST_V5_M3_IN_CLANG)
	./$(TEST_V5_M3_IN_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M3_IN_ASAN)

# ── v0.5.0-M4 Item 29: Detached Workbench (--detach) & SHADER_UBO_DRIFT Gate ─
$(TEST_V5_M4_WB_BIN): tests/test_v5_m4_wb.c | $(BIN_DIR)
	$(CC) $(STRICT_C11) $(OPT) $< -o $@

test-v5-m4-wb: tools $(CHECK_SDK_DRIFT_BIN) $(FULL_LIB) $(TEST_V5_M4_WB_BIN)
	./$(TEST_V5_M4_WB_BIN)

# ── v0.5.0-M5 Slice A (Items 34 & 35): ig_smooth, Menu Toggle/Survival & Toast Dedup ─
$(TEST_V5_M5_SM_BIN): tests/test_v5_m5_smooth_menus.c $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M5_SM_CLANG): tests/test_v5_m5_smooth_menus.c $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M5_SM_MUSL): tests/test_v5_m5_smooth_menus.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M5_SM_ASAN): tests/test_v5_m5_smooth_menus.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m5-smooth-menus: $(TEST_V5_M5_SM_BIN) $(TEST_V5_M5_SM_CLANG) $(TEST_V5_M5_SM_MUSL) $(TEST_V5_M5_SM_ASAN)
	./$(TEST_V5_M5_SM_BIN)
	./$(TEST_V5_M5_SM_CLANG)
	./$(TEST_V5_M5_SM_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M5_SM_ASAN)

# ── v0.5.0-M5 Item 33: Transport-Agnostic Wire Channel, POSIX FD & Chaos Replay ─
$(TEST_V5_M5_CH_BIN): tests/test_v5_m5_channel.c include/igni/backends/ig_channel_posix.h $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -D_POSIX_C_SOURCE=200809L -Iinclude -Iinclude/igni/core -Isrc/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M5_CH_CLANG): tests/test_v5_m5_channel.c include/igni/backends/ig_channel_posix.h $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -D_POSIX_C_SOURCE=200809L -Iinclude -Iinclude/igni/core -Isrc/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M5_CH_MUSL): tests/test_v5_m5_channel.c include/igni/backends/ig_channel_posix.h $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -D_POSIX_C_SOURCE=200809L -Iinclude -Iinclude/igni/core -Isrc/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M5_CH_ASAN): tests/test_v5_m5_channel.c include/igni/backends/ig_channel_posix.h $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) -D_POSIX_C_SOURCE=200809L -Isrc/core $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m5-channel: $(TEST_V5_M5_CH_BIN) $(TEST_V5_M5_CH_CLANG) $(TEST_V5_M5_CH_MUSL) $(TEST_V5_M5_CH_ASAN)
	./$(TEST_V5_M5_CH_BIN)
	./$(TEST_V5_M5_CH_CLANG)
	./$(TEST_V5_M5_CH_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M5_CH_ASAN)

# ── v0.5.0-M5 Items 31-32: Async Actions, IG_RESOURCE_VIEW & Debounced Inputs ─
$(TEST_V5_M5_AUI_BIN): tests/test_v5_m5_async_ui.c $(GCC_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(GCC_CORE_LIB) -o $@ -lm

$(TEST_V5_M5_AUI_CLANG): tests/test_v5_m5_async_ui.c $(CLANG_CORE_LIB) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) -Iinclude -Iinclude/igni/core $< $(CLANG_CORE_LIB) -o $@ -lm

$(TEST_V5_M5_AUI_MUSL): tests/test_v5_m5_async_ui.c $(MUSL_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(MUSL_CC) $(STRICT_C11) -O2 -static -Iinclude -Iinclude/igni/core $< $(MUSL_CORE_OBJ) -o $@ -lm

$(TEST_V5_M5_AUI_ASAN): tests/test_v5_m5_async_ui.c $(ASAN_CORE_OBJ) $(CORE_HEADERS) $(CORE_INTERNAL) | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< $(ASAN_CORE_OBJ) -o $@ -lm

test-v5-m5-async-ui: $(TEST_V5_M5_AUI_BIN) $(TEST_V5_M5_AUI_CLANG) $(TEST_V5_M5_AUI_MUSL) $(TEST_V5_M5_AUI_ASAN)
	./$(TEST_V5_M5_AUI_BIN)
	./$(TEST_V5_M5_AUI_CLANG)
	./$(TEST_V5_M5_AUI_MUSL)
	ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M5_AUI_ASAN)

# ── v0.5.0-M5 Items 37-38: Anti-Slop Lint, SH011 Shader Check & Chaos Gate ───
$(TEST_V5_M5_AS_BIN): tests/test_v5_m5_antislop.c | $(BIN_DIR)
	gcc $(STRICT_C11) $(OPT) $< -o $@

$(TEST_V5_M5_AS_CLANG): tests/test_v5_m5_antislop.c | $(BIN_DIR)
	$(CLANG) $(STRICT_C11) $(OPT) $< -o $@

$(TEST_V5_M5_AS_ASAN): tests/test_v5_m5_antislop.c | $(BIN_DIR)
	$(CLANG) $(ASAN_CFLAGS) $< -o $@

test-v5-m5-antislop: tools musl-tools $(FULL_LIB) $(TEST_V5_M5_AS_BIN) $(TEST_V5_M5_AS_CLANG) $(TEST_V5_M5_AS_ASAN)
	./$(TEST_V5_M5_AS_BIN)
	./$(TEST_V5_M5_AS_CLANG)
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ./$(TEST_V5_M5_AS_ASAN)

# ── M12: Blazing-Fast (<10s incremental) Parallel Developer Feedback Loop ────
LINT_FAST_FILES := \
	$(CORE_HEADERS) $(CORE_SRCS) \
	examples/hello_app/main.c examples/sysmon/main.c examples/notes/main.c \
	$(SITE_SRCS)

check-fast: core $(NATIVE_LIB) tools $(CHECK_SDK_DRIFT_BIN) $(SITE_APP_BIN) $(TEST_M1_BIN) $(TEST_WASM_ALLOC_BIN) $(BENCH_M1_BIN) $(TEST_M3_BIN) $(TEST_FIND_BIN) $(TEST_OS_BIN) $(TEST_OS_NATIVE_BIN) $(TEST_WL_LOCK_BIN) $(TEST_V5_M3_WL_BIN) $(TEST_IMAGES_BIN) $(TEST_BP_BIN) $(TEST_DG_BIN) $(TEST_W4_BIN) $(TEST_AGENT_BIN) $(TEST_V5_M1A_BIN) $(TEST_V5_M1B_BIN) $(TEST_V5_M2_SL_BIN) $(TEST_V5_M2_DUAL_BIN) $(TEST_V5_M2_DUAL_VK) $(TEST_V5_M2C_BIN) $(TEST_V5_M2_LI_BIN) $(TEST_V5_M2_IC_BIN) $(TEST_V5_M2_DND_BIN) $(TEST_V5_M3_ASSET_BIN) $(TEST_V5_M3_ARC_BIN) $(TEST_V5_M3_TYPO_BIN) $(TEST_V5_M3_TYPO_VK) $(TEST_V5_M3_OLED_BIN) $(TEST_V5_M3_IN_BIN) $(TEST_V5_M5_SM_BIN) $(TEST_V5_M5_CH_BIN) $(TEST_V5_M5_AUI_BIN) $(TEST_V5_M5_AS_BIN) $(TEST_IN_OV_BIN) $(FULL_LIB)
	./$(TEST_M1_BIN)
	./$(TEST_WASM_ALLOC_BIN)
	./$(BENCH_M1_BIN) --check-budgets
	./$(TEST_M3_BIN)
	./$(TEST_FIND_BIN)
	./$(TEST_OS_BIN)
	./$(TEST_OS_NATIVE_BIN)
	./$(TEST_WL_LOCK_BIN)
	./$(TEST_V5_M3_WL_BIN)
	./$(TEST_IMAGES_BIN)
	./$(TEST_BP_BIN)
	./$(TEST_DG_BIN)
	./$(TEST_W4_BIN)
	./$(TEST_AGENT_BIN)
	./$(TEST_V5_M1A_BIN)
	./$(TEST_V5_M1B_BIN)
	./$(TEST_V5_M2_SL_BIN)
	./$(TEST_V5_M2_DUAL_BIN)
	./$(TEST_V5_M2_DUAL_VK)
	./$(TEST_V5_M2C_BIN)
	./$(TEST_V5_M2_LI_BIN)
	./$(TEST_V5_M2_IC_BIN)
	./$(TEST_V5_M2_DND_BIN)
	./$(TEST_V5_M3_ASSET_BIN)
	./$(TEST_V5_M3_ARC_BIN)
	./$(TEST_V5_M3_TYPO_BIN)
	./$(TEST_V5_M3_TYPO_VK)
	./$(TEST_V5_M3_OLED_BIN)
	./$(TEST_V5_M3_IN_BIN)
	./$(TEST_V5_M5_SM_BIN)
	./$(TEST_V5_M5_CH_BIN)
	./$(TEST_V5_M5_AUI_BIN)
	./$(TEST_V5_M5_AS_BIN)
	./$(TEST_IN_OV_BIN)
	./$(IGNI_BIN) lint $(LINT_FAST_FILES)
	./$(CHECK_SDK_DRIFT_BIN)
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
	./$(IGNI_BIN) audit --bin ./$(SITE_APP_BIN) --explore --routes "/,#/manifesto,#/components,#/components/buttons,#/components/selection,#/components/sliders,#/components/text-inputs,#/components/prose,#/components/textarea,#/components/layout-nav,#/components/data-views,#/components/overlays-nav,#/components/shader-canvas,#/components/shader-playground,#/components/lists-collections,#/components/canvas-2d,#/examples,#/examples/topology,#/examples/music-player,#/docs,#/docs/short-syntax,#/benchmarks,#/studio" --json

check-explore: check-explore-hello check-explore-notes check-explore-sysmon check-explore-site

check: check-m1 test-m2 test-v5-m3-wayland test-v5-m3-emoji-ime test-m3 test-find test-os-plumbing test-images test-browser-polish test-datagrid-async test-widgets-v4 test-agent test-v5-m1a test-v5-m1b test-v5-m2-slider test-v5-m2-dual-tex test-v5-m2-canvas test-v5-m2-listitem test-v5-m2-icons test-v5-m2-dnd test-v5-m3-asset test-v5-m3-arctext test-v5-m3-typography test-v5-m3-oled-text test-v5-m3-input test-v5-m4-lint test-v5-m4-wb test-v5-m4-check test-v5-m4-blueprints test-v5-m5-smooth-menus test-v5-m5-channel test-v5-m5-async-ui test-v5-m5-antislop test-input-overflow test-m4 test-m10 test-igni-index check-drift check-explore wasm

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
		$(TEST_W4_BIN) $(TEST_W4_CLANG) $(TEST_W4_MUSL) $(TEST_W4_ASAN) \
		$(TEST_AGENT_BIN) $(TEST_AGENT_CLANG) $(TEST_AGENT_MUSL) $(TEST_AGENT_ASAN) \
		$(TEST_V5_M1A_BIN) $(TEST_V5_M1A_CLANG) $(TEST_V5_M1A_MUSL) $(TEST_V5_M1A_ASAN) \
		$(TEST_V5_M1B_BIN) $(TEST_V5_M1B_CLANG) $(TEST_V5_M1B_MUSL) $(TEST_V5_M1B_ASAN) \
		$(TEST_V5_M2_SL_BIN) $(TEST_V5_M2_SL_CLANG) $(TEST_V5_M2_SL_MUSL) $(TEST_V5_M2_SL_ASAN) \
		$(TEST_V5_M2_DUAL_BIN) $(TEST_V5_M2_DUAL_CLANG) $(TEST_V5_M2_DUAL_MUSL) $(TEST_V5_M2_DUAL_ASAN) $(TEST_V5_M2_DUAL_VK) \
		$(TEST_V5_M2C_BIN) $(TEST_V5_M2C_CLANG) $(TEST_V5_M2C_MUSL) $(TEST_V5_M2C_ASAN) \
		$(TEST_V5_M2_LI_BIN) $(TEST_V5_M2_LI_CLANG) $(TEST_V5_M2_LI_MUSL) $(TEST_V5_M2_LI_ASAN) \
		$(TEST_V5_M2_IC_BIN) $(TEST_V5_M2_IC_CLANG) $(TEST_V5_M2_IC_MUSL) $(TEST_V5_M2_IC_ASAN) \
		$(TEST_V5_M2_DND_BIN) $(TEST_V5_M2_DND_CLANG) $(TEST_V5_M2_DND_MUSL) $(TEST_V5_M2_DND_ASAN) \
		$(TEST_V5_M3_ASSET_BIN) $(TEST_V5_M3_ASSET_CLANG) $(TEST_V5_M3_ASSET_ASAN) \
		$(TEST_V5_M3_ARC_BIN) $(TEST_V5_M3_ARC_CLANG) $(TEST_V5_M3_ARC_MUSL) $(TEST_V5_M3_ARC_ASAN) \
		$(TEST_V5_M3_TYPO_BIN) $(TEST_V5_M3_TYPO_CLANG) $(TEST_V5_M3_TYPO_MUSL) $(TEST_V5_M3_TYPO_ASAN) $(TEST_V5_M3_TYPO_VK) \
		$(TEST_V5_M3_IN_BIN) $(TEST_V5_M3_IN_CLANG) $(TEST_V5_M3_IN_MUSL) $(TEST_V5_M3_IN_ASAN) \
		$(TEST_V5_M4_LINT_BIN) $(TEST_V5_M4_LINT_CLANG) $(TEST_V5_M4_LINT_ASAN) \
		$(TEST_V5_M4_WB_BIN) \
		$(TEST_V5_M5_SM_BIN) $(TEST_V5_M5_SM_CLANG) $(TEST_V5_M5_SM_MUSL) $(TEST_V5_M5_SM_ASAN) \
		$(TEST_V5_M5_CH_BIN) $(TEST_V5_M5_CH_CLANG) $(TEST_V5_M5_CH_MUSL) $(TEST_V5_M5_CH_ASAN) \
		$(TEST_V5_M5_AUI_BIN) $(TEST_V5_M5_AUI_CLANG) $(TEST_V5_M5_AUI_MUSL) $(TEST_V5_M5_AUI_ASAN) \
		$(TEST_V5_M5_AS_BIN) $(TEST_V5_M5_AS_CLANG) $(TEST_V5_M5_AS_ASAN) \
		$(TEST_TXT_BIN) $(TEST_TXT_CLANG) $(TEST_TXT_MUSL) $(TEST_TXT_ASAN) \
		$(TEST_IN_OV_BIN) $(TEST_IN_OV_CLANG) $(TEST_IN_OV_MUSL) $(TEST_IN_OV_ASAN)

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)
