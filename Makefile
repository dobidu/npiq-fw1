# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - host build, tests and target compile of core/ (docs/CORE.md).
#
#   make test       core/ + tests + renderer with gcc AND clang; both must give the golden hash
#   make sanitize   tests under ASan + UBSan (incl. float-cast-overflow), gcc and clang
#   make target     core/ with JieLi clang 4.0.1 (fm1-base target flags) + symbol check
#   make cost       static cycle estimate of the render path per frame (tools/cost/target_cost.py)
#   make golden     regenerate tests/golden/ (refuses to overwrite without GOLDEN_UPDATE=1 REASON="...")
#   make clean

CFLAGS_HOST := -std=c99 -pedantic -Wall -Wextra -Werror -O2 -ffp-contract=off
SAN_FLAGS   := -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all

CORE_SRC := core/engine.c core/voice/probe.c core/mix/out.c core/util/fixed.c
CORE_HDR := $(wildcard core/*.h core/*/*.h)
HOST_SRC := host/wav.c

GOLDEN_SHA := tests/golden/fixture.sha256
GOLDEN_WAV := tests/golden/fixture.wav
GOLDEN_LOG := tests/golden/README.md
SEED       := 0x6E706971
PYTHON     := python3 -I

# JieLi toolchain (docs/BUILDING.md); flags from platform/fm1-base/tools/build.py, at -O2
JIELI      ?= $(HOME)/.jieli/toolchain/pi32v2/bin
TARGET_CC  := $(JIELI)/clang
TARGET_NM  := $(JIELI)/nm
TARGET_OBJDUMP := $(JIELI)/objdump
TARGET_LD  := $(JIELI)/ld
CFLAGS_TARGET := -target pi32v2 -mcpu=r3 -mfprev1 -ffp-contract=off -O2 -std=c99 -Wall -Wextra -Werror

.PHONY: all test sanitize target cost golden clean check-one sanitize-one

all: test

# ---- one host compiler: make check-one HCC=gcc ----------------------------------------------------
B := build/$(HCC)
CORE_OBJ := $(patsubst core/%.c,$(B)/core/%.o,$(CORE_SRC))

$(B)/core/%.o: core/%.c $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) -c $< -o $@

$(B)/test_core: tests/test_core.c tests/t.h $(HOST_SRC) host/wav.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_core.c $(HOST_SRC) $(CORE_OBJ) -lm -o $@

$(B)/npiq_render: host/render.c $(HOST_SRC) host/wav.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/render.c $(HOST_SRC) $(CORE_OBJ) -o $@

check-one: $(B)/test_core $(B)/npiq_render
	sh tests/check_core_symbols.sh nm $(CORE_OBJ)
	$(B)/test_core $(GOLDEN_SHA)
	$(B)/npiq_render --seed $(SEED) --seconds 10 --out $(B)/fixture.wav
	$(PYTHON) tests/check_wav.py $(B)/fixture.wav 10
	@want=$$(cut -c1-64 $(GOLDEN_SHA)); got=$$(sha256sum $(B)/fixture.wav | cut -c1-64); \
	 echo "$$got" > $(B)/fixture.sha256; \
	 if [ "$$got" = "$$want" ]; then echo "golden ok ($(HCC)): $$got"; \
	 else echo "FAIL golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 1000; do \
	   $(B)/npiq_render --seed $(SEED) --seconds 10 --block $$b --out $(B)/split.wav || exit 1; \
	   cmp -s $(B)/split.wav $(B)/fixture.wav || { echo "FAIL renderer --block $$b differs"; exit 1; }; \
	 done; \
	 $(B)/npiq_render --seed $(SEED) --seconds 10 --random-blocks --out $(B)/split.wav || exit 1; \
	 cmp -s $(B)/split.wav $(B)/fixture.wav || { echo "FAIL renderer --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/split.wav; echo "renderer block independence ok ($(HCC))"

sanitize-one: $(B)/test_core
	$(B)/test_core $(GOLDEN_SHA)

# ---- top-level targets ------------------------------------------------------------------------------
test:
	$(MAKE) --no-print-directory check-one HCC=gcc
	$(MAKE) --no-print-directory check-one HCC=clang
	@if cmp -s build/gcc/fixture.sha256 build/clang/fixture.sha256; then \
	   echo "gcc and clang agree: $$(cat build/gcc/fixture.sha256)"; \
	 else echo "FAIL gcc and clang differ: $$(cat build/gcc/fixture.sha256) vs $$(cat build/clang/fixture.sha256)"; exit 1; fi
	$(PYTHON) tools/cost/check_budget_doc.py core/budget.h docs/BUDGETS.md
	$(PYTHON) tools/cost/check_budget_doc.py --self-test core/budget.h docs/BUDGETS.md
	$(PYTHON) -m unittest discover -s tools/cost -p 'test_*.py' -q
	$(PYTHON) tools/cost/check_store_map.py docs/FLASH-MAP.md
	$(PYTHON) tools/cost/check_store_map.py --self-test docs/FLASH-MAP.md

sanitize:
	$(MAKE) --no-print-directory sanitize-one HCC=gcc B=build/san-gcc EXTRA="$(SAN_FLAGS)"
	$(MAKE) --no-print-directory sanitize-one HCC=clang B=build/san-clang EXTRA="$(SAN_FLAGS)"

TARGET_OBJ := $(patsubst core/%.c,build/target/core/%.o,$(CORE_SRC))

build/target/core/%.o: core/%.c $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(TARGET_CC) $(CFLAGS_TARGET) -c $< -o $@

build/target/sizeof_engine.o: tests/sizeof_engine.c $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(TARGET_CC) $(CFLAGS_TARGET) -c $< -o $@

target: $(TARGET_OBJ) build/target/sizeof_engine.o
	sh tests/check_core_symbols.sh $(TARGET_NM) $(TARGET_OBJ)
	@echo "sizeof(npiq_engine) on target: $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_engine_size_probe/ { print $$2 }') ))"

# core/'s target objects linked into one ELF so every call names its target (no libraries: core/ needs none)
build/target/cost.elf: $(TARGET_OBJ)
	$(TARGET_LD) -e npiq_render -o $@ $(TARGET_OBJ)

cost: target build/target/cost.elf
	$(PYTHON) tools/cost/target_cost.py $(TARGET_OBJDUMP) build/target/cost.elf --per-frame npiq_render \
	  --budget core/budget.h --objects $(TARGET_OBJ) > build/target/cost.txt; s=$$?; cat build/target/cost.txt; exit $$s

golden:
	@if [ -f $(GOLDEN_SHA) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(GOLDEN_SHA) exists. Regenerate only on purpose: make golden GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(GOLDEN_SHA) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	@mkdir -p tests/golden
	build/gcc/npiq_render --seed $(SEED) --seconds 10 --out build/gcc/golden10.wav
	build/gcc/npiq_render --seed $(SEED) --seconds 2 --out $(GOLDEN_WAV)
	@old=$$( [ -f $(GOLDEN_SHA) ] && cut -c1-64 $(GOLDEN_SHA) || echo none ); \
	 new=$$(sha256sum build/gcc/golden10.wav | cut -c1-64); \
	 printf '%s  fixture seed=%s seconds=10 rate=44118 block=256 master=4096\n' "$$new" "$(SEED)" > $(GOLDEN_SHA); \
	 [ -f $(GOLDEN_LOG) ] || printf '%s\n' "# Golden files" "" "Bit-exact references for core/ on the host (docs/CORE.md). \`make test\` checks them and never" "rewrites them; \`make golden\` refuses to overwrite without \`GOLDEN_UPDATE=1 REASON=\"...\"\`." "" "- \`fixture.sha256\`: sha256 of the 10 s render (seed 0x6E706971, block 256, master 4096), checked by gcc and clang." "- \`fixture.wav\`: the first 2 s of the same render, for listening." "" "## History" "" "| Date (UTC) | Old sha256 | New sha256 | Compiler | Reason |" "|---|---|---|---|---|" > $(GOLDEN_LOG); \
	 printf '| %s | %s | %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial golden)" >> $(GOLDEN_LOG); \
	 rm -f build/gcc/golden10.wav; echo "golden: $$old -> $$new"

clean:
	rm -rf build
