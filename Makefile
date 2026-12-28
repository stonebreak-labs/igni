# Igni — Thin Compatibility Shim to Pure-C11 Parallel Build Driver (build.c)
#
# All build logic, 8-shard core unity compilation, -MMD header tracking, 5-toolchain
# verification, WASM/release pipelines, and SDK installation live in build.c + tools/build_*.h.
# This shim forwards all Make goals in ONE invocation to ./build/igni-build so
# `make -j$(nproc) t1 t2 ...` never races and runs inside one native parallel pool.

BOOT_BIN  := build/igni-build
BOOT_DEPS := build.c tools/build_engine.h tools/build_cfg.h tools/build_targets.h tools/build_tests.h
BOOT_CC   := $(shell command -v clang 2>/dev/null || command -v gcc 2>/dev/null || echo cc)
GOALS     := $(if $(MAKECMDGOALS),$(MAKECMDGOALS),all)
RUN_GOALS := $(filter-out clean,$(GOALS))

FWD_ENV :=
ifneq ($(origin CC),default)
FWD_ENV += CC="$(CC)"
endif
ifdef OPT
FWD_ENV += OPT="$(OPT)"
endif
ifdef CFLAGS
FWD_ENV += CFLAGS="$(CFLAGS)"
endif
ifdef PREFIX
FWD_ENV += PREFIX="$(PREFIX)"
endif
ifdef DESTDIR
FWD_ENV += DESTDIR="$(DESTDIR)"
endif
ifdef WASM_LD
FWD_ENV += WASM_LD="$(WASM_LD)"
endif
ifdef IGNI_CLI_BIN
FWD_ENV += IGNI_CLI_BIN="$(IGNI_CLI_BIN)"
endif
ifdef CLANG
FWD_ENV += CLANG="$(CLANG)"
endif
ifdef MUSL_CC
FWD_ENV += MUSL_CC="$(MUSL_CC)"
endif
ifdef GLSLC
FWD_ENV += GLSLC="$(GLSLC)"
endif

.PHONY: all clean __run $(RUN_GOALS)
.DEFAULT_GOAL := all

$(BOOT_BIN): $(BOOT_DEPS)
	@mkdir -p build
	@$(BOOT_CC) -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes -O0 build.c -o $(BOOT_BIN)

clean:
	@rm -rf build bin

ifneq ($(strip $(RUN_GOALS)),)
__run: $(BOOT_BIN)
	@$(FWD_ENV) ./$(BOOT_BIN) $(RUN_GOALS)

$(RUN_GOALS): __run
	@:
endif
