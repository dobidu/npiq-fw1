# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - host build, tests and target compile of core/ (docs/CORE.md).
#
#   make test       core/ + tests + renderer with gcc AND clang; both must give the golden hash
#   make sanitize   tests under ASan + UBSan (incl. float-cast-overflow), gcc and clang
#   make target     core/ with JieLi clang 4.0.1 (fm1-base target flags) + symbol check
#   make cost       static cycle estimate of the render path per frame (tools/cost/target_cost.py)
#   make golden     regenerate tests/golden/ (refuses to overwrite without GOLDEN_UPDATE=1 REASON="...")
#   make golden-ui  regenerate tests/golden/ui/ (same protection)
#   make demo-pitch the pitch core heard through a sine probe (build/pitch/, plan 04-01)
#   make demo-fm    the FM voice through its pool (build/fm/, plan 04-02)
#   make demo-cloud the CLOUD voice through its pool (build/cloud/, plan 04-04)
#   make app-test   the npiq app (app/npiq) in fm1-base's host simulator: audio, STAGE and controls (part of make test)
#   make app-device the npiq firmware package for the FM-1 (build only: installing waits for M0, docs/M0-CHECKLIST.md)
#   make font       regenerate ui/font_npiq.h from ui/font/*.txt
#   make ui-views   3x copies of the STAGE scenes in build/ui/ for looking at
#   make clean

CFLAGS_HOST := -std=c99 -pedantic -Wall -Wextra -Werror -O2 -ffp-contract=off
SAN_FLAGS   := -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all

CORE_SRC := core/engine.c core/voice/probe.c core/mix/out.c core/mix/mix.c core/mix/limiter.c core/wear/wear.c core/fx/fx.c core/fx/echo.c core/fx/reverb.c core/pump/pump.c core/util/fixed.c core/clock/clock.c core/seq/seq.c core/seq/demo.c core/voice/kit.c core/voice/fm.c core/voice/fm_sine.c core/voice/fm_patches.c \
            core/pitch/tuning.c core/pitch/pmod.c core/pitch/mts.c core/voice/cloud.c core/voice/cloud_saw.c core/voice/cloud_patches.c \
            core/tape/tape.c core/seq/scene.c core/seq/sanitize.c
CORE_HDR := $(wildcard core/*.h core/*/*.h)
HOST_SRC := host/wav.c
UI_SRC   := ui/draw.c ui/font.c ui/stage.c ui/strings.c ui/wear.c ui/opening.c
UI_HDR   := $(wildcard ui/*.h)
UI_HOST  := host/png.c host/ui_fixtures.c
UI_HOST_HDR := host/png.h host/ui_fixtures.h
UI_SCENES := basic drag20 states editing rec stage2-morph stage-scenes time-kit time-fm time2-kit time2-fm pitch-fm pitch-cloud pitch2-cloud pitch-kit sound-fm sound2-fm sound-cloud sound2-cloud sound-kit signal-p1 signal-p1-wear signal-p1-sel signal-p2 signal-p2-sel signal-off stage-wear50 stage-wear100 time-wear100 pitch-wear100 signal-p1-wear100 stage-clean sound-tape sound-tape-glitch stage-tape time-tape stage-clk-usb stage-clk-trs stage-clk-lost stage-clk-ext sound2-tape-usb \
  legend-arp legend-save legend-copy legend-fx legend-rec-keys legend-rec-steps legend-sel-keys legend-sel-steps \
  help-stage help-stage2 help-time help-time2 help-pitch help-pitch2 help-sound help-sound2 help-signal help-signal2 \
  opening-0 opening-bidu-half opening-npiq opening-fm-half opening-end setup setup-cursor2 help-setup
UI_GOLDEN := tests/golden/ui
FONT_SRC := ui/font/label.txt ui/font/digits.txt

GOLDEN_SHA := tests/golden/fixture.sha256
GOLDEN_WAV := tests/golden/fixture.wav
GOLDEN_LOG := tests/golden/README.md
KIT_GOLDEN := tests/golden/kit_beat.sha256
FM_GOLDEN := tests/golden/fm_beat.sha256
CLOUD_BEAT_GOLDEN := tests/golden/cloud_beat.sha256
# the CLOUD golden's render (plan 04-06): the demo beat, FM patch 4, CLOUD patch 1 (WARM)
CLOUD_BEAT_ARGS := --instrument --fm-patch 4 --cloud-patch 1 --seconds 10
PITCH_BEAT_GOLDEN := tests/golden/pitch_beat.sha256
PITCH_BEAT_ARGS := --instrument --pitch-demo --fm-patch 4 --cloud-patch 1 --seconds 10
SOUND_BEAT_GOLDEN := tests/golden/sound_beat.sha256
# the SOUND golden's render (plan 04-08): the patches in the pattern (own 1), a second edit handed over mid-beat
SOUND_BEAT_ARGS := --instrument --sound-demo --seconds 10
MIX_BEAT_GOLDEN := tests/golden/mix_beat.sha256
# the MIX golden's render (plan 05-01): SIGNAL blocks per TRACK, a second edit handed over at a call boundary
MIX_BEAT_ARGS := --instrument --mix-demo --fm-patch 4 --cloud-patch 1 --seconds 10
WEAR_BEAT_GOLDEN := tests/golden/wear_beat.sha256
# the WEAR golden's render (plan 05-02): the MIX demo with WEAR's macro at 60 %, then 100 % with the rate held at 30 %,
# then off, each edit handed over at a call boundary that is not a tick
WEAR_BEAT_ARGS := --instrument --wear-demo --fm-patch 4 --cloud-patch 1 --seconds 10
FX_BEAT_GOLDEN := tests/golden/fx_beat.sha256
# the FX golden's render (plan 05-03): the MIX demo with sends, the echo (1/8D, 70 %) and the reverb (2.5 s), then the
# echo at 1/4 with feedback 115 %, then both returns at 0, each edit handed over at a call boundary that is not a tick
FX_BEAT_ARGS := --instrument --fx-demo --fm-patch 4 --cloud-patch 1 --seconds 10
PUMP_BEAT_GOLDEN := tests/golden/pump_beat.sha256
SCENE_BEAT_GOLDEN := tests/golden/scene_beat.sha256
SCENE_BEAT_ARGS := --instrument --scene-beat --fm-patch 4 --cloud-patch 1 --seconds 16
# the PUMP golden's render (plan 05-04): the MIX demo with the kick pumping the FM and the CLOUD (depth 80 %), then the
# snare as the key with a shorter release, then depth 0, each edit handed over at a call boundary not on a multiple of 32
PUMP_BEAT_ARGS := --instrument --pump-demo --fm-patch 4 --cloud-patch 1 --seconds 10
TAPE_BEAT_GOLDEN := tests/golden/tape_beat.sha256
# the TAPE golden's render (plan 06-01): the demo beat with WEAR 30 %, the TAPE armed: the first bar recorded, the
# second overdubbed at 50 %, then disarmed at 50 % speed, then reversed, each edit handed over at a call boundary
TAPE_BEAT_ARGS := --instrument --tape-demo --seconds 10
TAPE_SLICES_GOLDEN := tests/golden/tape_slices.sha256
TAPE_GLITCH_GOLDEN := tests/golden/tape_glitch.sha256
# the slices golden's render (plan 06-02): the TAPE demo's first pass and overdub, then disarmed with TRACK 4 playing
# slices (DRAG, JITTER, chance, a RICOCHET step), then reversed, each edit handed over at a call boundary
TAPE_SLICES_ARGS := --instrument --tape-slices --seconds 12
TAPE_GLITCH_ARGS := --instrument --tape-glitch --seconds 14
CLOUD_GOLDEN := tests/golden/cloud_demo.sha256
SEED       := 0x6E706971
PYTHON     := python3 -I

# JieLi toolchain (docs/BUILDING.md); flags from platform/fm1-base/tools/build.py, at -O2
JIELI      ?= $(HOME)/.jieli/toolchain/pi32v2/bin
TARGET_CC  := $(JIELI)/clang
TARGET_NM  := $(JIELI)/nm
TARGET_OBJDUMP := $(JIELI)/objdump
TARGET_LD  := $(JIELI)/ld
CFLAGS_TARGET := -target pi32v2 -mcpu=r3 -mfprev1 -ffp-contract=off -O2 -std=c99 -Wall -Wextra -Werror

.PHONY: emu-nav all test sanitize target cost golden golden-ui golden-kit golden-fm golden-cloud golden-cloud-beat golden-pitch-beat golden-sound-beat golden-mix-beat golden-wear-beat golden-fx-beat golden-pump-beat golden-scene-beat golden-tape-beat golden-tape-slices golden-tape-glitch demo-tape alias-tape alias-phase6 demo-phase6 demo-phase7 demo-kit demo-app demo-steps demo-keys demo-time demo-rico demo-pitch demo-fm demo-cloud font ui-views ui-rules app-host app-test app-device clean check-one sanitize-one alias-fm alias-cloud alias-audit alias-limiter demo-mix alias-wear demo-wear alias-fx demo-fx demo-pump alias-pump alias-phase5 demo-close emu-smoke

all: test

# ---- one host compiler: make check-one HCC=gcc ----------------------------------------------------
B := build/$(HCC)
CORE_OBJ := $(patsubst core/%.c,$(B)/core/%.o,$(CORE_SRC))
UI_OBJ   := $(patsubst ui/%.c,$(B)/ui/%.o,$(UI_SRC))

$(B)/ui/%.o: ui/%.c $(UI_HDR)
	@mkdir -p $(dir $@)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) -c $< -o $@

$(B)/test_ui: tests/test_ui.c tests/t.h $(UI_HOST) $(UI_HOST_HDR) $(UI_OBJ) app/npiq/layers.c app/npiq/layers.h
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_ui.c $(UI_HOST) $(UI_OBJ) app/npiq/layers.c -lm -o $@

LIVE := app/npiq/live.c
LAYERS := app/npiq/layers.c   # the LAYERS' legends and the help (plan 07-05)
$(B)/test_strobe: tests/test_strobe.c tests/t.h app/npiq/strobe.c app/npiq/strobe.h
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_strobe.c app/npiq/strobe.c -o $@

$(B)/test_wear_ui: tests/test_wear_ui.c tests/t.h $(UI_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_wear_ui.c $(UI_OBJ) -o $@

$(B)/ui_render: host/ui_render.c $(UI_HOST) $(UI_HOST_HDR) $(UI_OBJ) $(LIVE) app/npiq/live.h $(LAYERS) app/npiq/layers.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/ui_render.c $(UI_HOST) $(LIVE) $(LAYERS) $(UI_OBJ) $(CORE_OBJ) -o $@

$(B)/test_live: tests/test_live.c tests/t.h $(LIVE) app/npiq/live.h $(UI_OBJ) $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_live.c $(LIVE) $(UI_OBJ) $(CORE_OBJ) -lm -o $@

STEPS := app/npiq/steps.c
KEYS := app/npiq/keys.c
$(B)/test_steps: tests/test_steps.c tests/t.h $(STEPS) app/npiq/steps.h $(LIVE) app/npiq/live.h $(UI_OBJ) $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_steps.c $(STEPS) $(LIVE) $(UI_OBJ) $(CORE_OBJ) -o $@

$(B)/test_keys: tests/test_keys.c tests/t.h $(KEYS) app/npiq/keys.h $(STEPS) app/npiq/steps.h $(LIVE) app/npiq/live.h $(UI_OBJ) $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_keys.c $(KEYS) $(STEPS) $(LIVE) $(UI_OBJ) $(CORE_OBJ) -o $@

$(B)/core/%.o: core/%.c $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) -c $< -o $@

$(B)/test_core: tests/test_core.c tests/t.h $(HOST_SRC) host/wav.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_core.c $(HOST_SRC) $(CORE_OBJ) -lm -o $@

SEQ_HOST := host/seq_scenarios.c host/wav.c
$(B)/test_seq: tests/test_seq.c tests/t.h $(SEQ_HOST) host/seq_scenarios.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_seq.c $(SEQ_HOST) $(CORE_OBJ) -o $@

$(B)/test_kit: tests/test_kit.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_kit.c $(CORE_OBJ) -lm -o $@

$(B)/test_pitch: tests/test_pitch.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_pitch.c $(CORE_OBJ) -lm -o $@

$(B)/test_fm: tests/test_fm.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_fm.c $(CORE_OBJ) -lm -o $@

$(B)/test_cloud: tests/test_cloud.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_cloud.c $(CORE_OBJ) -lm -o $@

$(B)/cloud_demo: host/cloud_demo.c $(HOST_SRC) host/wav.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/cloud_demo.c $(HOST_SRC) $(CORE_OBJ) -lm -o $@

$(B)/fm_tone: host/fm_tone.c $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/fm_tone.c $(CORE_OBJ) -o $@

$(B)/fm_demo: host/fm_demo.c $(HOST_SRC) host/wav.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/fm_demo.c $(HOST_SRC) $(CORE_OBJ) -lm -o $@

$(B)/pitch_demo: host/pitch_demo.c $(HOST_SRC) host/wav.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/pitch_demo.c $(HOST_SRC) $(CORE_OBJ) -o $@

$(B)/test_engine: tests/test_engine.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_engine.c $(CORE_OBJ) -o $@
$(B)/test_engine_fm: tests/test_engine_fm.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_engine_fm.c $(CORE_OBJ) -o $@
$(B)/test_engine_cloud: tests/test_engine_cloud.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_engine_cloud.c $(CORE_OBJ) -o $@
$(B)/test_pitch_track: tests/test_pitch_track.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_pitch_track.c $(CORE_OBJ) -lm -o $@
$(B)/test_mts: tests/test_mts.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_mts.c $(CORE_OBJ) -lm -o $@
$(B)/test_sound_track: tests/test_sound_track.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_sound_track.c $(CORE_OBJ) -o $@

$(B)/test_mix: tests/test_mix.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_mix.c $(CORE_OBJ) -lm -o $@

$(B)/test_scene: tests/test_scene.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_scene.c $(CORE_OBJ) -lm -o $@

$(B)/test_sanitize: tests/test_sanitize.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_sanitize.c $(CORE_OBJ) -lm -o $@

# fm1-base's A/B file code (device/companion.c, unchanged) on the NOR model of both flash parts (plan 07-02 AC-3)
$(B)/test_project_flash: tests/test_project_flash.c tests/flash_nor.c tests/flash_nor.h tests/t.h app/npiq/project.c $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) -Wno-unused-function -Iapp/npiq -Iplatform/fm1-base/include -Iplatform/fm1-base/device -Itests \
	    tests/test_project_flash.c tests/flash_nor.c app/npiq/project.c $(CORE_OBJ) -lm -o $@

$(B)/test_project: tests/test_project.c tests/t.h app/npiq/project.c app/npiq/project.h app/npiq/project_layout.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_project.c app/npiq/project.c $(CORE_OBJ) -lm -o $@

$(B)/test_wear: tests/test_wear.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_wear.c $(CORE_OBJ) -lm -o $@

$(B)/test_echo: tests/test_echo.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_echo.c $(CORE_OBJ) -lm -o $@

$(B)/test_reverb: tests/test_reverb.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_reverb.c $(CORE_OBJ) -lm -o $@

$(B)/test_pump: tests/test_pump.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_pump.c $(CORE_OBJ) -lm -o $@

$(B)/test_tape: tests/test_tape.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_tape.c $(CORE_OBJ) -lm -o $@

$(B)/test_scope: tests/test_scope.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_scope.c $(CORE_OBJ) -o $@

$(B)/test_midi_tap: tests/test_midi_tap.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_midi_tap.c $(CORE_OBJ) -o $@

$(B)/test_start: tests/test_start.c tests/t.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_start.c $(CORE_OBJ) -lm -o $@

# the MIDI clock in (plan 07-04): the follower against a simulated sample clock
$(B)/test_clockin: tests/test_clockin.c tests/t.h app/npiq/clockin.c app/npiq/clockin.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_clockin.c app/npiq/clockin.c $(CORE_OBJ) -lm -o $@

$(B)/test_midi: tests/test_midi.c tests/t.h app/npiq/midi.c app/npiq/midi.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) tests/test_midi.c app/npiq/midi.c $(CORE_OBJ) -o $@

$(B)/seq_render: host/seq_render.c $(SEQ_HOST) host/seq_scenarios.h host/wav.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/seq_render.c $(SEQ_HOST) $(CORE_OBJ) -o $@

$(B)/npiq_render: host/render.c $(HOST_SRC) host/wav.h $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/render.c $(HOST_SRC) $(CORE_OBJ) -o $@

check-one: $(B)/test_core $(B)/npiq_render $(B)/test_ui $(B)/test_wear_ui $(B)/test_strobe $(B)/ui_render $(B)/test_seq $(B)/seq_render $(B)/test_kit $(B)/test_pitch $(B)/test_fm $(B)/pitch_demo $(B)/fm_demo $(B)/test_cloud $(B)/cloud_demo $(B)/test_engine $(B)/test_engine_fm $(B)/test_engine_cloud $(B)/test_pitch_track $(B)/test_sound_track $(B)/test_mts $(B)/test_mix $(B)/test_scene $(B)/test_sanitize $(B)/test_project $(B)/test_project_flash $(B)/test_wear $(B)/test_echo $(B)/test_reverb $(B)/test_pump $(B)/test_tape $(B)/test_scope $(B)/test_midi_tap $(B)/test_start $(B)/test_clockin $(B)/test_midi $(B)/test_live $(B)/test_steps $(B)/test_keys
	sh tests/check_core_symbols.sh nm $(CORE_OBJ)
	sh tests/check_core_symbols.sh nm $(UI_OBJ)
	$(B)/test_core $(GOLDEN_SHA)
	$(B)/test_ui
	$(B)/test_wear_ui
	$(B)/test_strobe
	$(B)/test_seq
	$(B)/test_kit
	$(B)/test_pitch
	@mkdir -p $(B)/pitch
	$(B)/pitch_demo $(B)/pitch --short
	$(PYTHON) tests/check_pitch_wav.py $(B)/pitch
	$(B)/test_fm $(B)/fm.hash
	@mkdir -p $(B)/fm
	$(B)/fm_demo $(B)/fm --short
	$(PYTHON) tests/check_fm_wav.py $(B)/fm
	$(B)/test_cloud $(B)/cloud.hash
	@mkdir -p $(B)/cloud
	$(B)/cloud_demo $(B)/cloud --short
	$(PYTHON) tests/check_cloud_wav.py $(B)/cloud
	@want=$$(cut -c1-64 $(CLOUD_GOLDEN)); got=$$(sha256sum $(B)/cloud/golden.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "cloud golden ok ($(HCC)): $$got"; \
	 else echo "FAIL cloud golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	$(B)/test_engine
	$(B)/test_engine_fm
	$(B)/test_engine_cloud
	$(B)/test_pitch_track
	$(B)/test_sound_track
	$(B)/test_mts
	$(B)/test_mix
	$(B)/test_scene
	$(B)/test_sanitize
	$(B)/test_project
	$(B)/test_project_flash
	$(B)/test_wear
	$(B)/test_echo
	$(B)/test_reverb
	$(B)/test_pump
	$(B)/test_tape
	$(B)/test_scope
	$(B)/test_midi_tap
	$(B)/test_start
	$(B)/test_clockin
	$(B)/test_midi
	$(B)/test_live
	$(B)/test_steps
	$(B)/test_keys
	$(B)/seq_render --scenario beat --seconds 10 --audio $(B)/kit_beat.wav
	@want=$$(cut -c1-64 $(KIT_GOLDEN)); got=$$(sha256sum $(B)/kit_beat.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "kit golden ok ($(HCC)): $$got"; \
	 else echo "FAIL kit golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 256 1000 4096; do \
	   $(B)/npiq_render --instrument --seconds 10 --block $$b --out $(B)/engine.wav || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/kit_beat.wav || { echo "FAIL engine (instrument) --block $$b differs from the kit golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render --instrument --seconds 10 --random-blocks --out $(B)/engine.wav || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/kit_beat.wav || { echo "FAIL engine (instrument) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "engine instrument mode = kit golden ($(HCC)): blocks 1 7 64 256 1000 4096 random"
	$(B)/npiq_render --instrument --fm-patch 4 --seconds 10 --out $(B)/fm_beat.wav
	@want=$$(cut -c1-64 $(FM_GOLDEN)); got=$$(sha256sum $(B)/fm_beat.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "fm golden ok ($(HCC)): $$got"; \
	 else echo "FAIL fm golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 1000; do \
	   $(B)/npiq_render --instrument --fm-patch 4 --seconds 10 --block $$b --out $(B)/engine.wav || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/fm_beat.wav || { echo "FAIL engine (FM) --block $$b differs from the fm golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render --instrument --fm-patch 4 --seconds 10 --random-blocks --out $(B)/engine.wav || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/fm_beat.wav || { echo "FAIL engine (FM) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "fm golden at blocks 1 7 64 128 1000 random ($(HCC))"
	$(B)/npiq_render $(CLOUD_BEAT_ARGS) --out $(B)/cloud_beat.wav
	@want=$$(cut -c1-64 $(CLOUD_BEAT_GOLDEN)); got=$$(sha256sum $(B)/cloud_beat.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "cloud_beat golden ok ($(HCC)): $$got"; \
	 else echo "FAIL cloud_beat golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 256 1000; do \
	   $(B)/npiq_render $(CLOUD_BEAT_ARGS) --block $$b --out $(B)/engine.wav || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/cloud_beat.wav || { echo "FAIL engine (CLOUD) --block $$b differs from the cloud_beat golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render $(CLOUD_BEAT_ARGS) --random-blocks --out $(B)/engine.wav || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/cloud_beat.wav || { echo "FAIL engine (CLOUD) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "cloud_beat golden at blocks 1 7 64 128 256 1000 random ($(HCC))"
	$(B)/npiq_render $(PITCH_BEAT_ARGS) --out $(B)/pitch_beat.wav
	@want=$$(cut -c1-64 $(PITCH_BEAT_GOLDEN)); got=$$(sha256sum $(B)/pitch_beat.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "pitch_beat golden ok ($(HCC)): $$got"; \
	 else echo "FAIL pitch_beat golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 256 1000; do \
	   $(B)/npiq_render $(PITCH_BEAT_ARGS) --block $$b --out $(B)/engine.wav || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/pitch_beat.wav || { echo "FAIL engine (PITCH) --block $$b differs from the pitch_beat golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render $(PITCH_BEAT_ARGS) --random-blocks --out $(B)/engine.wav || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/pitch_beat.wav || { echo "FAIL engine (PITCH) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "pitch_beat golden at blocks 1 7 64 128 256 1000 random ($(HCC))"
	$(B)/npiq_render $(SOUND_BEAT_ARGS) --out $(B)/sound_beat.wav
	@want=$$(cut -c1-64 $(SOUND_BEAT_GOLDEN)); got=$$(sha256sum $(B)/sound_beat.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "sound_beat golden ok ($(HCC)): $$got"; \
	 else echo "FAIL sound_beat golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 256 1000; do \
	   $(B)/npiq_render $(SOUND_BEAT_ARGS) --block $$b --out $(B)/engine.wav || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/sound_beat.wav || { echo "FAIL engine (SOUND) --block $$b differs from the sound_beat golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render $(SOUND_BEAT_ARGS) --random-blocks --out $(B)/engine.wav || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/sound_beat.wav || { echo "FAIL engine (SOUND) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "sound_beat golden at blocks 1 7 64 128 256 1000 random ($(HCC))"
	$(B)/npiq_render $(MIX_BEAT_ARGS) --out $(B)/mix_beat.wav
	@want=$$(cut -c1-64 $(MIX_BEAT_GOLDEN)); got=$$(sha256sum $(B)/mix_beat.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "mix_beat golden ok ($(HCC)): $$got"; \
	 else echo "FAIL mix_beat golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 256 1000; do \
	   $(B)/npiq_render $(MIX_BEAT_ARGS) --block $$b --out $(B)/engine.wav || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/mix_beat.wav || { echo "FAIL engine (MIX) --block $$b differs from the mix_beat golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render $(MIX_BEAT_ARGS) --random-blocks --out $(B)/engine.wav || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/mix_beat.wav || { echo "FAIL engine (MIX) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "mix_beat golden at blocks 1 7 64 128 256 1000 random ($(HCC))"
	$(B)/npiq_render $(WEAR_BEAT_ARGS) --out $(B)/wear_beat.wav
	@want=$$(cut -c1-64 $(WEAR_BEAT_GOLDEN)); got=$$(sha256sum $(B)/wear_beat.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "wear_beat golden ok ($(HCC)): $$got"; \
	 else echo "FAIL wear_beat golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 256 1000; do \
	   $(B)/npiq_render $(WEAR_BEAT_ARGS) --block $$b --out $(B)/engine.wav || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/wear_beat.wav || { echo "FAIL engine (WEAR) --block $$b differs from the wear_beat golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render $(WEAR_BEAT_ARGS) --random-blocks --out $(B)/engine.wav || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/wear_beat.wav || { echo "FAIL engine (WEAR) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "wear_beat golden at blocks 1 7 64 128 256 1000 random ($(HCC))"
	$(B)/npiq_render $(FX_BEAT_ARGS) --out $(B)/fx_beat.wav
	@want=$$(cut -c1-64 $(FX_BEAT_GOLDEN)); got=$$(sha256sum $(B)/fx_beat.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "fx_beat golden ok ($(HCC)): $$got"; \
	 else echo "FAIL fx_beat golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 256 1000; do \
	   $(B)/npiq_render $(FX_BEAT_ARGS) --block $$b --out $(B)/engine.wav || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/fx_beat.wav || { echo "FAIL engine (FX) --block $$b differs from the fx_beat golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render $(FX_BEAT_ARGS) --random-blocks --out $(B)/engine.wav || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/fx_beat.wav || { echo "FAIL engine (FX) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "fx_beat golden at blocks 1 7 64 128 256 1000 random ($(HCC))"
	$(B)/npiq_render $(PUMP_BEAT_ARGS) --out $(B)/pump_beat.wav
	@want=$$(cut -c1-64 $(PUMP_BEAT_GOLDEN)); got=$$(sha256sum $(B)/pump_beat.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "pump_beat golden ok ($(HCC)): $$got"; \
	 else echo "FAIL pump_beat golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 256 1000; do \
	   $(B)/npiq_render $(PUMP_BEAT_ARGS) --block $$b --out $(B)/engine.wav || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/pump_beat.wav || { echo "FAIL engine (PUMP) --block $$b differs from the pump_beat golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render $(PUMP_BEAT_ARGS) --random-blocks --out $(B)/engine.wav || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/pump_beat.wav || { echo "FAIL engine (PUMP) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "pump_beat golden at blocks 1 7 64 128 256 1000 random ($(HCC))"
	$(B)/npiq_render $(SCENE_BEAT_ARGS) --out $(B)/scene_beat.wav
	@want=$$(cut -c1-64 $(SCENE_BEAT_GOLDEN)); got=$$(sha256sum $(B)/scene_beat.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "scene_beat golden ok ($(HCC)): $$got"; \
	 else echo "FAIL scene_beat golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 256 1000; do \
	   $(B)/npiq_render $(SCENE_BEAT_ARGS) --block $$b --out $(B)/engine.wav || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/scene_beat.wav || { echo "FAIL engine (SCENE) --block $$b differs from the scene_beat golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render $(SCENE_BEAT_ARGS) --random-blocks --out $(B)/engine.wav || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/scene_beat.wav || { echo "FAIL engine (SCENE) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "scene_beat golden at blocks 1 7 64 128 256 1000 random ($(HCC))"
	$(B)/npiq_render $(TAPE_BEAT_ARGS) --out $(B)/tape_beat.wav > /dev/null
	@want=$$(cut -c1-64 $(TAPE_BEAT_GOLDEN)); got=$$(sha256sum $(B)/tape_beat.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "tape_beat golden ok ($(HCC)): $$got"; \
	 else echo "FAIL tape_beat golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 256 1000; do \
	   $(B)/npiq_render $(TAPE_BEAT_ARGS) --block $$b --out $(B)/engine.wav > /dev/null || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/tape_beat.wav || { echo "FAIL engine (TAPE) --block $$b differs from the tape_beat golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render $(TAPE_BEAT_ARGS) --random-blocks --out $(B)/engine.wav > /dev/null || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/tape_beat.wav || { echo "FAIL engine (TAPE) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "tape_beat golden at blocks 1 7 64 128 256 1000 random ($(HCC))"
	$(B)/npiq_render $(TAPE_SLICES_ARGS) --out $(B)/tape_slices.wav > /dev/null
	@want=$$(cut -c1-64 $(TAPE_SLICES_GOLDEN)); got=$$(sha256sum $(B)/tape_slices.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "tape_slices golden ok ($(HCC)): $$got"; \
	 else echo "FAIL tape_slices golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 256 1000; do \
	   $(B)/npiq_render $(TAPE_SLICES_ARGS) --block $$b --out $(B)/engine.wav > /dev/null || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/tape_slices.wav || { echo "FAIL engine (TAPE slices) --block $$b differs from the tape_slices golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render $(TAPE_SLICES_ARGS) --random-blocks --out $(B)/engine.wav > /dev/null || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/tape_slices.wav || { echo "FAIL engine (TAPE slices) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "tape_slices golden at blocks 1 7 64 128 256 1000 random ($(HCC))"
	$(B)/npiq_render $(TAPE_GLITCH_ARGS) --out $(B)/tape_glitch.wav > /dev/null
	@want=$$(cut -c1-64 $(TAPE_GLITCH_GOLDEN)); got=$$(sha256sum $(B)/tape_glitch.wav | cut -c1-64); \
	 if [ "$$got" = "$$want" ]; then echo "tape_glitch golden ok ($(HCC)): $$got"; \
	 else echo "FAIL tape_glitch golden ($(HCC)): renderer $$got, golden $$want"; exit 1; fi
	@for b in 1 7 64 128 256 1000; do \
	   $(B)/npiq_render $(TAPE_GLITCH_ARGS) --block $$b --out $(B)/engine.wav > /dev/null || exit 1; \
	   cmp -s $(B)/engine.wav $(B)/tape_glitch.wav || { echo "FAIL engine (TAPE glitch) --block $$b differs from the tape_glitch golden"; exit 1; }; \
	 done; \
	 $(B)/npiq_render $(TAPE_GLITCH_ARGS) --random-blocks --out $(B)/engine.wav > /dev/null || exit 1; \
	 cmp -s $(B)/engine.wav $(B)/tape_glitch.wav || { echo "FAIL engine (TAPE glitch) --random-blocks differs"; exit 1; }; \
	 rm -f $(B)/engine.wav; echo "tape_glitch golden at blocks 1 7 64 128 256 1000 random ($(HCC))"
	@$(B)/npiq_render $(CLOUD_BEAT_ARGS) --own-copy --out $(B)/own_copy.wav || exit 1; \
	 cmp -s $(B)/own_copy.wav $(B)/cloud_beat.wav || { echo "FAIL own 1 with the factory patches copied differs from cloud_beat"; exit 1; }; \
	 $(B)/npiq_render --instrument --fm-patch 4 --seconds 10 --own-copy --out $(B)/own_copy.wav || exit 1; \
	 cmp -s $(B)/own_copy.wav $(B)/fm_beat.wav || { echo "FAIL own 1 with the FM factory patch copied differs from fm_beat"; exit 1; }; \
	 rm -f $(B)/own_copy.wav; echo "own 1 with factory copies = fm_beat and cloud_beat bit for bit ($(HCC))"
	$(B)/seq_render --scenario drag --seconds 30 --wav $(B)/onsets.wav --csv $(B)/onsets.csv
	$(PYTHON) tests/check_onsets.py $(B)/onsets.wav 30
	$(B)/seq_render --scenario rico --seconds 20 --wav $(B)/rico.wav --csv $(B)/rico.csv
	$(PYTHON) tests/check_onsets.py $(B)/rico.wav 20 --rico
	sh tests/check_seq_blocks.sh $(B)/seq_render $(B)
	@mkdir -p $(B)/ui
	@for s in $(UI_SCENES); do $(B)/ui_render --scene $$s --out $(B)/ui/$$s.png --text $(B)/ui/$$s.txt || exit 1; done
	$(PYTHON) tests/check_stage_png.py $(B)/ui
	$(B)/ui_render --status-sweep
	$(B)/ui_render --knob-step
	@for s in $(UI_SCENES); do v=0; [ $$s = stage-wear100 ] && v=15; \
	   $(B)/ui_render --scene $$s --sweep --visible $$v > $(B)/ui/$$s.sweep || { cat $(B)/ui/$$s.sweep; exit 1; }; done; \
	 echo "AC-15 wear sweep ok ($(HCC)): $(words $(UI_SCENES)) scenes x WEAR 33/50/66/83/100 x tick 0..15, measure identical, no new red, CLEAN SCREEN = WEAR 0"
	@cd $(B)/ui && sha256sum -c --quiet $(CURDIR)/$(UI_GOLDEN)/ui.sha256 \
	   && echo "ui golden ok ($(HCC)): $(words $(UI_SCENES)) scenes" || { echo "FAIL ui golden ($(HCC))"; exit 1; }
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

sanitize-one: $(B)/test_core $(B)/test_ui $(B)/test_wear_ui $(B)/test_strobe $(B)/ui_render $(B)/test_seq $(B)/test_kit $(B)/test_pitch $(B)/test_fm $(B)/test_cloud $(B)/test_engine $(B)/test_engine_fm $(B)/test_engine_cloud $(B)/test_pitch_track $(B)/test_sound_track $(B)/test_mts $(B)/test_mix $(B)/test_scene $(B)/test_sanitize $(B)/test_project $(B)/test_project_flash $(B)/test_wear $(B)/test_pump $(B)/test_tape $(B)/test_scope $(B)/test_midi_tap $(B)/test_start $(B)/test_clockin $(B)/test_midi $(B)/test_live $(B)/test_steps $(B)/test_keys
	$(B)/test_core $(GOLDEN_SHA)
	$(B)/test_ui
	$(B)/test_wear_ui
	$(B)/test_strobe
	$(B)/ui_render --scene stage-wear100 --sweep --visible 15
	$(B)/test_seq
	$(B)/test_kit
	$(B)/test_pitch
	$(B)/test_fm
	$(B)/test_cloud
	$(B)/test_engine
	$(B)/test_engine_fm
	$(B)/test_engine_cloud
	$(B)/test_pitch_track
	$(B)/test_sound_track
	$(B)/test_mts
	$(B)/test_mix
	$(B)/test_scene
	NPIQ_SAN_RENDERS=1000 $(B)/test_sanitize
	$(B)/test_project
	$(B)/test_project_flash
	$(B)/test_wear
	$(B)/test_pump
	$(B)/test_tape
	$(B)/test_scope
	$(B)/test_midi_tap
	$(B)/test_start
	$(B)/test_clockin
	$(B)/test_midi
	$(B)/test_live
	$(B)/test_steps
	$(B)/test_keys

# the FM voice's aliasing, without and with the band cap (plan 04-02; numpy; not part of make test)
alias-fm:
	$(MAKE) --no-print-directory build/gcc/fm_tone HCC=gcc
	$(PYTHON) tools/alias/fm_aliasing.py build/gcc/fm_tone --out build/gcc/fm_alias.txt
	$(PYTHON) tools/alias/fm_aliasing.py build/gcc/fm_tone --bandlimit --out build/gcc/fm_alias_capped.txt

# the CLOUD voice's aliasing, both band-limiting methods (plan 04-04; numpy; not part of make test)
alias-cloud:
	$(MAKE) --no-print-directory build/gcc/cloud_tone HCC=gcc
	$(PYTHON) tools/alias/cloud_aliasing.py build/gcc/cloud_tone --out build/gcc/cloud_alias.txt

# the phase 4 aliasing audit (plan 04-09, docs/ALIASING.md): the 04-02 / 04-04 reports again, the phase 4 grid, the
# clamped extremes, the KIT by predicted partials. numpy; not part of make test; reports in build/gcc/
alias-audit: alias-fm alias-cloud
	$(MAKE) --no-print-directory build/gcc/kit_tone HCC=gcc
	$(PYTHON) tools/alias/fm_aliasing.py build/gcc/fm_tone --audit --out build/gcc/fm_audit.txt
	$(PYTHON) tools/alias/cloud_aliasing.py build/gcc/cloud_tone --audit --out build/gcc/cloud_audit.txt
	$(PYTHON) tools/alias/kit_aliasing.py build/gcc/kit_tone --out build/gcc/kit_audit.txt

$(B)/limiter_tone: host/limiter_tone.c $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/limiter_tone.c $(CORE_OBJ) -lm -o $@

# the master limiter's aliasing (plan 05-01, docs/MIX.md "Limiter aliasing"; numpy; not part of make test)
alias-limiter:
	$(MAKE) --no-print-directory build/gcc/limiter_tone HCC=gcc
	$(PYTHON) tools/alias/limiter_aliasing.py build/gcc/limiter_tone --out build/gcc/limiter_alias.txt

# the mix bus heard (plan 05-01): defaults, then levelled and panned, then pushed into the limiter; the same without
# the limiter (the output stage's hard clip) for the comparison
demo-mix:
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	@mkdir -p build/demo-mix
	build/gcc/npiq_render --instrument --mix-tour --fm-patch 4 --cloud-patch 1 --seconds 30 --out build/demo-mix/mix_demo.wav
	build/gcc/npiq_render --instrument --mix-tour --no-limiter --fm-patch 4 --cloud-patch 1 --seconds 30 --out build/demo-mix/mix_demo_clip.wav
	@echo "build/demo-mix/mix_demo.wav: 0-10 s defaults, 10-20 s levelled and panned, 20-30 s pushed into the limiter"
	@echo "build/demo-mix/mix_demo_clip.wav: the same without the limiter (hard clip)"

$(B)/wear_tone: host/wear_tone.c $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/wear_tone.c $(CORE_OBJ) -lm -o $@

# WEAR's aliasing (plan 05-02, docs/WEAR.md "Aliasing"; numpy; not part of make test)
alias-wear:
	$(MAKE) --no-print-directory build/gcc/wear_tone HCC=gcc
	$(PYTHON) tools/alias/wear_aliasing.py build/gcc/wear_tone --out build/gcc/wear_alias.txt

# WEAR heard (plan 05-02): the MIX demo with the macro swept 0 -> 100 % over 20 s, then each stage alone at 100 %
# for 3 s, in chain order
demo-wear:
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	@mkdir -p build/demo-wear
	build/gcc/npiq_render --instrument --wear-tour --fm-patch 4 --cloud-patch 1 --seconds 40 --out build/demo-wear/wear_demo.wav
	@echo "build/demo-wear/wear_demo.wav: 0-20 s the macro 0 -> 100 %; then 3 s each alone at 100 %: saturation, rate, bits, wow/flutter, noise/crackle, compressor; 38-40 s off"

$(B)/fx_tone: host/fx_tone.c $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/fx_tone.c $(CORE_OBJ) -lm -o $@

# the FX's aliasing (plan 05-03, docs/FX.md "Aliasing"; numpy; not part of make test)
alias-fx:
	$(MAKE) --no-print-directory build/gcc/fx_tone HCC=gcc
	$(PYTHON) tools/alias/fx_aliasing.py build/gcc/fx_tone --out build/gcc/fx_alias.txt

# PUMP's gain alone, for its sidebands (plan 05-04; numpy; not part of make test; reported, not gated)
$(B)/pump_tone: host/pump_tone.c $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/pump_tone.c $(CORE_OBJ) -o $@

# the TAPE alone (plan 06-01; numpy; not part of make test): docs/ALIASING.md "Phase 6"
$(B)/tape_tone: host/tape_tone.c $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/tape_tone.c $(CORE_OBJ) -lm -o $@

alias-tape:
	$(MAKE) --no-print-directory build/gcc/tape_tone HCC=gcc
	$(PYTHON) tools/alias/tape_aliasing.py build/gcc/tape_tone --out build/gcc/tape_alias.txt

# the phase 6 aliasing close (plan 06-05, docs/ALIASING.md "Phase 6"): alias-tape (R1-R3, P1), then P2 (half speed
# under a slow TAPE) and J1 (slice and window jumps, gated on 06-01's restart bound). numpy; not part of make test
alias-phase6: alias-tape
	$(PYTHON) tools/alias/tape_aliasing.py build/gcc/tape_tone --phase6 --out build/gcc/tape_alias6.txt

alias-pump:
	$(MAKE) --no-print-directory build/gcc/pump_tone HCC=gcc
	$(PYTHON) tools/alias/pump_aliasing.py build/gcc/pump_tone --out build/gcc/pump_alias.txt

# the WEAR saturation options of plan 05-07 (docs/ALIASING.md "Phase 5"), compiled for the target only to be costed
build/target/alias/wear_options_kernels.o: tools/alias/wear_options_kernels.c $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(TARGET_CC) $(CFLAGS_TARGET) -c $< -o $@

# the phase 5 aliasing audit (plan 05-07, docs/ALIASING.md "Phase 5"): the limiter (05-01 grid, with the hold), the
# FX (05-03 grid, the echo loop with ADAA1), PUMP (05-04, re-confirmed), WEAR (05-02) and its saturation options.
# numpy; not part of make test; reports in build/gcc/
alias-phase5: alias-limiter alias-fx alias-pump alias-wear build/target/cost.elf build/target/alias/wear_options_kernels.o
	$(PYTHON) tools/alias/wear_options.py build/gcc/wear_tone --objdump $(TARGET_OBJDUMP) \
	  --kernels build/target/alias/wear_options_kernels.o --cost-elf build/target/cost.elf --out build/gcc/wear_options.txt

# the phase 5 close heard (plan 05-07): the limiter (mix tour) and the echo (FX tour) before / after, built from
# CLOSE_BEFORE (the commit before 05-07) in a scratch worktree; WEAR saturation 100 % (the C, and the options' models);
# the SIGNAL screen at WEAR 40 before (point sample) / after (D2). Host only.
CLOSE_BEFORE ?= 5d06d38
demo-close:
	$(MAKE) --no-print-directory build/gcc/npiq_render build/gcc/ui_render build/gcc/wear_tone build/gcc/fx_tone HCC=gcc
	rm -rf build/close-before; git worktree prune
	git worktree add --detach build/close-before $(CLOSE_BEFORE)
	cp host/ui_render.c host/fx_tone.c build/close-before/host/
	$(MAKE) --no-print-directory -C build/close-before build/gcc/npiq_render build/gcc/ui_render build/gcc/fx_tone HCC=gcc
	@mkdir -p build/demo-close
	build/close-before/build/gcc/npiq_render --instrument --mix-tour --fm-patch 4 --cloud-patch 1 --seconds 30 --out build/demo-close/mix_before.wav
	build/gcc/npiq_render --instrument --mix-tour --fm-patch 4 --cloud-patch 1 --seconds 30 --out build/demo-close/mix_after.wav
	build/gcc/npiq_render --instrument --mix-tour --no-limiter --fm-patch 4 --cloud-patch 1 --seconds 10 --out build/demo-close/mix_after_nolim.wav
	build/close-before/build/gcc/npiq_render --instrument --fx-tour --fm-patch 4 --cloud-patch 1 --seconds 40 --out build/demo-close/fx_before.wav
	build/gcc/npiq_render --instrument --fx-tour --fm-patch 4 --cloud-patch 1 --seconds 40 --out build/demo-close/fx_after.wav
	build/close-before/build/gcc/ui_render --scene signal-p1-wear40 --scale 3 --out build/demo-close/signal_wear40_before.png
	build/gcc/ui_render --scene signal-p1-wear40 --scale 3 --out build/demo-close/signal_wear40_after.png
	cp build/close-before/build/gcc/fx_tone build/demo-close/fx_tone_before
	git worktree remove --force build/close-before
	$(PYTHON) tools/alias/close_demo.py build/demo-close build/gcc/wear_tone build/demo-close/fx_tone_before build/gcc/fx_tone

# the FX heard (plan 05-03): dub on the FX demo, feedback 40 -> 120 % until it self-oscillates, a time glide, the
# echo cut, the reverb's tail
demo-fx:
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	@mkdir -p build/demo-fx
	build/gcc/npiq_render --instrument --fx-tour --fm-patch 4 --cloud-patch 1 --seconds 40 --out build/demo-fx/fx_demo.wav
	@echo "build/demo-fx/fx_demo.wav: 0-8 s feedback 40 %; 8-24 s rising to 120 % (self-oscillation); 24 s glide 1/8D -> 1/2; 30 s echo return cut; 32 s stop: the reverb's tail"

# PUMP heard (plan 05-04): the kick pumping the FM and the CLOUD, off, an eighth, a quarter at 90 %, the snare as the
# key, then manual hits on every beat with the kick muted; peak, RMS and the mean depth x env every 2 s
demo-pump:
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	@mkdir -p build/demo-pump
	build/gcc/npiq_render --instrument --pump-tour --fm-patch 4 --cloud-patch 1 --seconds 32 --out build/demo-pump/pump_demo.wav
	@echo "build/demo-pump/pump_demo.wav: 0-8 s off; 8-16 s depth 50 %, release 1/8; 16-24 s depth 90 %, release 1/4; 24-28 s the snare as the key; 28-32 s manual hits on every beat, the kick muted"

# the phase 6 close heard and seen (plan 06-05): demo-tape's four WAVs, the P2 case (half speed under a TAPE at 35 %,
# --tape-glitch-slow, demo only), the four TAPE screens at x3, and a README. Host only; not part of make test
TAPE_SCENES6 := sound-tape sound-tape-glitch stage-tape time-tape
demo-phase6: demo-tape ui-views
	@mkdir -p build/demo-phase6
	cp build/demo-tape/tape_stages.wav build/demo-tape/tape_hold.wav build/demo-tape/tape_slices.wav build/demo-tape/tape_glitch.wav build/demo-phase6/
	build/gcc/npiq_render --instrument --tape-glitch-slow --seconds 10 --out build/demo-phase6/tape_half_slow.wav
	@for s in $(TAPE_SCENES6); do cp build/ui/$$s-x3.png build/demo-phase6/ || exit 1; done
	@printf '%s\n' \
	  "npiq FW-1 phase 6 (the TAPE and its glitch), plan 06-05: what each file shows" "" \
	  "tape_stages.wav  0-1.94 s the first pass (TRACK 4 silent), then the overdub at dub 50 %; from 4.08 s disarmed at 50 % speed; from 6.80 s reversed at 100 %" \
	  "tape_hold.wav    60 s armed at dub 100 %, input 100 %: the bus re-recorded on itself until the clamp holds it (T5)" \
	  "tape_slices.wav  0-3.88 s the first pass and an overdub; from 4.08 s TRACK 4 chops the loop in 8 slices (a re-ordered bar, DRAG +4 ms, JITTER 30, chance 70 % on two steps, a RICOCHET on step 9); from 8.16 s reversed" \
	  "tape_glitch.wav  from 4.08 s the loop at 100 %; 4.53 s freeze (1 s); 6.03-8.53 s repeat 1/4 .. 1/64; 9.03 s reverse (1 s); 10.53 s half speed (1 s); 12.03 s repeat 1/16 reversed with the TAPE armed (7a, printed into the loop: the arm at 12.03 s is a punch-in, R4)" \
	  "tape_half_slow.wav  P2, for decision 1: from 4.08 s the loop at 35 %; 5.53-7.53 s half speed held (the read at 17.5 %); then 35 % again. Listen for the images under the slowed loop (docs/ALIASING.md P2)" \
	  "sound-tape-x3.png, sound-tape-glitch-x3.png  the SOUND TAPE figure: reels on the speed ruler, the dub/input bars, the loop's wave with its slices and heads; and with a gesture's window" \
	  "stage-tape-x3.png  the STAGE with LANE 4 as the loop's wave on the steps' axis; time-tape-x3.png  the TIME view of TRACK 4" \
	  > build/demo-phase6/README.txt
	@echo "build/demo-phase6/: README.txt says what each file shows"

# plan 07-07: the phase 7 demo. demo7.txt's recording (SCENES morph, a mute, a save and a load back), the USB TAPE
# and tempo knob recordings from app-test, and the phase's screens at x3 (host/ui_render)
DEMO7_SCENES := app-legend-arp app-help-stage setup opening-bidu-half opening-npiq opening-fm-half stage-clk-usb
demo-phase7: app-test
	@mkdir -p build/demo-phase7
	$(APP_SIM) $(APP_DIR)/tests/demo7.txt build/demo-phase7 > build/demo-phase7/demo7.log 2>&1 \
	  || { cat build/demo-phase7/demo7.log; echo "FAIL simulator script demo7"; exit 1; }
	cp build/app/usbtape.wav build/app/tempo_knob.wav build/demo-phase7/
	@for s in $(DEMO7_SCENES); do build/gcc/ui_render --scene $$s --scale 3 --out build/demo-phase7/$$s-x3.png || exit 1; done
	@printf '%s\n' \
	  "npiq FW-1 phase 7 (persistence, MIDI and finish), plan 07-07: what each file shows" "" \
	  "demo7.wav  the demo beat. 0-2 s SCENE A; 2-6 s the morph sweeps A to B (B: FM dragged late, more cents, WEAR 60 %); about 7-11 s back to A; about 11-13 s the CLOUD muted (REC + OP3); then morph 40 until the stop near 16 s; stopped, a SAVE tap saves slot 1, the morph is put back to 0, and a load of slot 1 brings morph 40 back: the last 4 s must sound as the 2 s before the stop" \
	  "usbtape.wav  the TAPE recording the computer's USB audio (SOUND p2 source usb), then played back (plan 07-04)" \
	  "tempo_knob.wav  the tempo moved by the STAGE p2 KNOB 2 (2 BPM, then 0.5 with SEL), sample-equal to the bpm command (plan 07-06)" \
	  "app-legend-arp-x3.png  ARP held 300 ms: the LAYER legend lists only the keys that act (AC-17)" \
	  "app-help-stage-x3.png  HOME held on the STAGE: the help block (plan 07-05)" \
	  "setup-x3.png  SETUP on GLO: clean, tempo, clock, midi, about (plan 07-06)" \
	  "opening-bidu-half-x3.png, opening-npiq-x3.png, opening-fm-half-x3.png  the opening: bidu turning into npiq, npiq held, the m of fm-1 turning into the w" \
	  "stage-clk-usb-x3.png  the status band following a USB clock (plan 07-04)" \
	  > build/demo-phase7/README.txt
	@echo "build/demo-phase7/: README.txt says what each file shows"

demo-tape:
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	@mkdir -p build/demo-tape
	build/gcc/npiq_render --instrument --tape-demo --seconds 12 --out build/demo-tape/tape_stages.wav
	build/gcc/npiq_render --instrument --tape-hold --seconds 60 --out build/demo-tape/tape_hold.wav
	build/gcc/npiq_render $(TAPE_SLICES_ARGS) --out build/demo-tape/tape_slices.wav
	build/gcc/npiq_render --instrument --tape-glitch-armed --seconds 14 --out build/demo-tape/tape_glitch.wav
	@echo "build/demo-tape/tape_stages.wav: 0-1.94 s the first pass (TRACK 4 silent), then the overdub at dub 50 %; from 4.08 s disarmed at 50 % speed; from 6.80 s reversed at 100 %"
	@echo "build/demo-tape/tape_hold.wav: 60 s armed at dub 100 %, input 100 %: the bus re-recorded on itself until the clamp holds it"
	@echo "build/demo-tape/tape_slices.wav: 0-3.88 s the first pass and an overdub (the beat); from 4.08 s disarmed, TRACK 4 chops the loop in 8 slices (a re-ordered bar, DRAG +4 ms, JITTER 30, chance 70 % on two steps, a RICOCHET on step 9); from 8.16 s reversed"
	@echo "build/demo-tape/tape_glitch.wav: 0-4.08 s the first pass and an overdub; then the loop fixed at 100 %; 4.53 s freeze (1 s); 6.03-8.53 s repeat 1/4, 1/8, 1/16, 1/32, 1/64 (a fresh press each half second); 9.03 s reverse (1 s); 10.53 s half speed (1 s); 12.03 s repeat 1/16 reversed (1 s) with the TAPE armed (7a: printed into the loop, heard on the passes after; not in the golden); the flow between them"

$(B)/kit_tone: host/kit_tone.c $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/kit_tone.c $(CORE_OBJ) -o $@

$(B)/cloud_tone: host/cloud_tone.c $(CORE_OBJ)
	$(HCC) $(CFLAGS_HOST) $(EXTRA) host/cloud_tone.c $(CORE_OBJ) -o $@

# ---- top-level targets ------------------------------------------------------------------------------
test:
	$(MAKE) --no-print-directory check-one HCC=gcc
	$(MAKE) --no-print-directory check-one HCC=clang
	@if cmp -s build/gcc/fixture.sha256 build/clang/fixture.sha256; then \
	   echo "gcc and clang agree: $$(cat build/gcc/fixture.sha256)"; \
	 else echo "FAIL gcc and clang differ: $$(cat build/gcc/fixture.sha256) vs $$(cat build/clang/fixture.sha256)"; exit 1; fi
	@if cmp -s build/gcc/fm.hash build/clang/fm.hash; then echo "fm: gcc and clang agree: $$(cat build/gcc/fm.hash)"; \
	 else echo "FAIL fm: gcc and clang differ: $$(cat build/gcc/fm.hash) vs $$(cat build/clang/fm.hash)"; exit 1; fi
	@if cmp -s build/gcc/cloud.hash build/clang/cloud.hash; then echo "cloud: gcc and clang agree: $$(cat build/gcc/cloud.hash)"; \
	 else echo "FAIL cloud: gcc and clang differ: $$(cat build/gcc/cloud.hash) vs $$(cat build/clang/cloud.hash)"; exit 1; fi
	$(PYTHON) tools/cost/check_budget_doc.py core/budget.h docs/BUDGETS.md
	$(PYTHON) tools/cost/check_budget_doc.py --self-test core/budget.h docs/BUDGETS.md
	$(PYTHON) -m unittest discover -s tools/cost -p 'test_*.py' -q
	$(PYTHON) tools/cost/check_store_map.py docs/FLASH-MAP.md
	$(PYTHON) tools/cost/check_store_map.py --self-test docs/FLASH-MAP.md
	$(MAKE) --no-print-directory ui-rules
	$(MAKE) --no-print-directory app-test

# ui/'s source rules (plan 02-03 AC-1, AC-2)
ui-rules:
	@mkdir -p build
	$(PYTHON) tools/font/gen_font.py $(FONT_SRC) > build/font_npiq.h
	@cmp -s build/font_npiq.h ui/font_npiq.h && echo "font ok: ui/font_npiq.h matches ui/font/" \
	   || { echo "FAIL ui/font_npiq.h is stale: run make font"; exit 1; }
	@bad=$$(grep -n '"' ui/*.c | grep -v '^[^:]*:[0-9]*:#include "' || true); \
	 if [ -n "$$bad" ]; then echo "FAIL string literals outside ui/strings.h:"; echo "$$bad"; exit 1; fi; \
	 bad=$$(grep -hn '#include <' ui/*.c ui/*.h | grep -v -E '<(stdint|stddef|stdbool)\.h>' || true); \
	 if [ -n "$$bad" ]; then echo "FAIL ui/ includes beyond stdint/stddef/stdbool:"; echo "$$bad"; exit 1; fi; \
	 bad=$$(grep -n -E 'UI_BANDS *\*|\* *UI_BANDS|240 *\* *240|57600' ui/*.c ui/*.h || true); \
	 if [ -n "$$bad" ]; then echo "FAIL a full-screen buffer in ui/:"; echo "$$bad"; exit 1; fi; \
	 echo "ui rules ok: strings only in strings.h, no SDK/libc headers, no full-screen buffer"

sanitize:
	$(MAKE) --no-print-directory sanitize-one HCC=gcc B=build/san-gcc EXTRA="$(SAN_FLAGS)"
	$(MAKE) --no-print-directory sanitize-one HCC=clang B=build/san-clang EXTRA="$(SAN_FLAGS)"

TARGET_OBJ := $(patsubst core/%.c,build/target/core/%.o,$(CORE_SRC))
TARGET_UI_OBJ := $(patsubst ui/%.c,build/target/ui/%.o,$(UI_SRC))

build/target/ui/%.o: ui/%.c $(UI_HDR)
	@mkdir -p $(dir $@)
	$(TARGET_CC) $(CFLAGS_TARGET) -c $< -o $@

build/target/core/%.o: core/%.c $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(TARGET_CC) $(CFLAGS_TARGET) -c $< -o $@

build/target/sizeof_engine.o: tests/sizeof_engine.c app/npiq/project_layout.h $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(TARGET_CC) $(CFLAGS_TARGET) -c $< -o $@

target: $(TARGET_OBJ) build/target/sizeof_engine.o $(TARGET_UI_OBJ)
	sh tests/check_core_symbols.sh $(TARGET_NM) $(TARGET_OBJ)
	sh tests/check_core_symbols.sh $(TARGET_NM) $(TARGET_UI_OBJ)
	@echo "ui/ on target, section bytes (objdump -h):"; for o in $(TARGET_UI_OBJ); do \
	   $(TARGET_OBJDUMP) -h $$o | awk -v o=$$o '$$2 ~ /^\.(text|rodata|data|bss)/ { t[$$2] += strtonum("0x" $$3) } \
	     END { s = ""; tot = 0; for (k in t) { s = s " " k "=" t[k]; tot += t[k] } printf "    %-28s %6d %s\n", o, tot, s }'; done
	@echo "sizeof(npiq_engine) on target: $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_engine_size_probe/ { print $$2 }') ))"
	@echo "sizeof(npiq_pattern) on target: $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_pattern_size_probe/ { print $$2 }') ))"
	@echo "sizeof(npiq_pmod) on target: $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_pmod_size_probe/ { print $$2 }') )); sizeof(npiq_tuning_bank): $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_tuning_bank_size_probe/ { print $$2 }') )); tuning.o rodata: $$($(TARGET_OBJDUMP) -h build/target/core/pitch/tuning.o | awk '$$2 ~ /^[.]rodata/ { t += strtonum("0x" $$3) } END { print t + 0 }')"
	@echo "sizeof(npiq_cloud_voice) on target: $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_cloud_voice_size_probe/ { print $$2 }') )); sizeof(npiq_cloud): $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_cloud_size_probe/ { print $$2 }') )); cloud.o text/rodata: $$($(TARGET_OBJDUMP) -h build/target/core/voice/cloud.o | awk '$$2 ~ /^[.](text|rodata)/ { printf "%s=%d ", $$2, strtonum("0x" $$3) }'); cloud_saw.o rodata: $$($(TARGET_OBJDUMP) -h build/target/core/voice/cloud_saw.o | awk '$$2 ~ /^[.]rodata/ { t += strtonum("0x" $$3) } END { print t + 0 }')"
	@echo "mix.o / limiter.o text and rodata (plan 05-01): $$($(TARGET_OBJDUMP) -h build/target/core/mix/mix.o | awk '$$2 ~ /^[.](text|rodata)/ { printf "mix %s=%d ", $$2, strtonum("0x" $$3) }')$$($(TARGET_OBJDUMP) -h build/target/core/mix/limiter.o | awk '$$2 ~ /^[.](text|rodata)/ { printf "limiter %s=%d ", $$2, strtonum("0x" $$3) }')"
	@echo "sizeof(npiq_wear) on target (plan 05-02): $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_wear_size_probe/ { print $$2 }') )) of 900; npiq_engine leaves $$(( 24576 - 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_engine_size_probe/ { print $$2 }') )) B of 24 576 for 05-03 / 05-04; wear.o $$($(TARGET_OBJDUMP) -h build/target/core/wear/wear.o | awk '$$2 ~ /^[.](text|rodata)/ { printf "%s=%d ", $$2, strtonum("0x" $$3) }')"
	@echo "sizeof(npiq_fm_voice) on target:$$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_fm_voice_size_probe/ { print $$2 }') )); sizeof(npiq_fm): $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_fm_size_probe/ { print $$2 }') )); fm.o text/rodata: $$($(TARGET_OBJDUMP) -h build/target/core/voice/fm.o | awk '$$2 ~ /^[.](text|rodata)/ { printf "%s=%d ", $$2, strtonum("0x" $$3) }')"
	@echo "sizeof(npiq_fx) on target (plan 05-03): $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_fx_size_probe/ { print $$2 }') )) (+ 8 B block, <= 360); npiq_engine leaves $$(( 24576 - 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_engine_size_probe/ { print $$2 }') )) B of 24 576 for 05-04; fx/echo/reverb.o $$(for o in fx echo reverb; do $(TARGET_OBJDUMP) -h build/target/core/fx/$$o.o | awk -v o=$$o '$$2 ~ /^[.](text|rodata)/ { printf "%s%s=%d ", o, $$2, strtonum("0x" $$3) }'; done)"
	@echo "sizeof(npiq_pump) on target (plan 05-04): $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_pump_size_probe/ { print $$2 }') )) (+ 8 B block + 32 B mask on the render's stack, <= 128); npiq_engine $$(( 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_engine_size_probe/ { print $$2 }') )), leaves $$(( 24576 - 0x$$($(TARGET_NM) -S build/target/sizeof_engine.o | awk '/npiq_engine_size_probe/ { print $$2 }') )) B of 24 576; pump.o $$($(TARGET_OBJDUMP) -h build/target/core/pump/pump.o | awk '$$2 ~ /^[.](text|rodata)/ { printf "%s=%d ", $$2, strtonum("0x" $$3) }')"

# core/'s target objects linked into one ELF so every call names its target (no libraries: core/ needs none)
build/target/cost.elf: $(TARGET_OBJ)
	$(TARGET_LD) -e npiq_render -o $@ $(TARGET_OBJ)

# MIDI out's app side (plan 07-03, RT-02): midi_take alone, for tools/cost/midi_cost.py (memset of midi_out_init left
# unresolved: not on midi_take's path)
build/target/app/midi.o: app/npiq/midi.c app/npiq/midi.h $(wildcard core/*.h core/*/*.h)
	@mkdir -p $(dir $@)
	$(TARGET_CC) $(CFLAGS_TARGET) -c app/npiq/midi.c -o $@

build/target/app/midi.elf: build/target/app/midi.o
	$(TARGET_LD) --unresolved-symbols=ignore-all -e midi_take -o $@ $<

cost: target build/target/cost.elf build/target/alias/wear_options_kernels.o build/target/app/midi.elf
	$(PYTHON) tools/cost/target_cost.py $(TARGET_OBJDUMP) build/target/cost.elf --per-block npiq_seq_block --block 256 \
	  --loop-trips $(SEQ_LOOP_TRIPS) --trips npiq_clock_advance=$(SEQ_CLOCK_TRIPS) --budget core/budget.h \
	  --budget-name NPIQ_CYC_SEQ > build/target/cost_seq.txt; s=$$?; cat build/target/cost_seq.txt; [ $$s -eq 0 ] || exit $$s
	$(PYTHON) tools/cost/render_cost.py $(TARGET_OBJDUMP) build/target/cost.elf --seq-trips $(SEQ_LOOP_TRIPS) \
	  --clock-trips $(SEQ_CLOCK_TRIPS) --kind-trips $(KIND_LOOP_TRIPS) --kit-voices $(KIT_VOICES) \
	  --render-trips $(RENDER_LOOP_TRIPS) --probe-trips $(PROBE_LOOP_TRIPS) $(RENDER_CALL_BOUNDS) \
	  --budget core/budget.h --wear-options build/target/alias/wear_options_kernels.o > build/target/cost.txt; s=$$?; \
	  cat build/target/cost.txt; [ $$s -eq 0 ] || exit $$s
	@echo "--- one voice's pitch modulation (plan 04-01; an input to the FM and CLOUD voice counts, no line of its own):"
	$(PYTHON) tools/cost/target_cost.py $(TARGET_OBJDUMP) build/target/cost.elf --per-block npiq_pmod_run_inc --block 256 \
	  --loop-trips $(PITCH_LOOP_TRIPS) --budget core/budget.h --budget-name NPIQ_CYC_FM > build/target/cost_pitch.txt; \
	  s=$$?; tail -3 build/target/cost_pitch.txt; exit $$s
	@echo "--- MIDI out's app side (plan 07-03; reported against the reserve with the core's tap, not a gate):"
	$(PYTHON) tools/cost/midi_cost.py $(TARGET_OBJDUMP) build/target/app/midi.elf > build/target/cost_midi.txt; \
	  s=$$?; cat build/target/cost_midi.txt; exit $$s
	@echo "--- the FM voice and pool (plan 04-02; the voice count is the 04-02 checkpoint's, so this reports, it does not gate):"
	$(PYTHON) tools/cost/fm_cost.py $(TARGET_OBJDUMP) build/target/cost.elf --events $(FM_EVENTS) --budget core/budget.h \
	  > build/target/cost_fm.txt; s=$$?; cat build/target/cost_fm.txt; exit $$s
	@echo "--- the CLOUD voice and pool (plan 04-04; fails if the pool grows past its waiver, Carlos 2026-12-19):"
	$(PYTHON) tools/cost/cloud_cost.py $(TARGET_OBJDUMP) build/target/cost.elf --budget core/budget.h --core core \
	  > build/target/cost_cloud.txt; s=$$?; cat build/target/cost_cloud.txt; exit $$s

# the sequencer's loop bounds for one 256-frame block at the worst case (docs/BUDGETS.md, "Sequencer"), in the
# order of the loops' headers (@ = a total per block): chunk, TRACKS, steps, locks, KIT instruments, insertion,
# merge's entry and bounce writes (03-06 layout), merge rounds that end in a queue event (and the exit), every merge
# round, ball scan, gaps thrown, gaps reversed
SEQ_LOOP_TRIPS := 1,4,2,@64,@11,@39,@34,@12,@45,@495,@176,@88
SEQ_CLOCK_TRIPS := 13
# a KIT voice's function for one 256-frame block (docs/BUDGETS.md, "KIT"): the chunk, the crossfade (at most
# FADE_N = 32 frames a call), the rest; one function a voice
KIND_LOOP_TRIPS := 32,256
KIT_VOICES := npiq_kit_kick=1,npiq_kit_snare=1,npiq_kit_chat=1,npiq_kit_ohat=1,npiq_kit_clap=1,npiq_kit_ltom=1,npiq_kit_htom=1,npiq_kit_click=1
# npiq_render in instrument mode (tools/cost/render_cost.py; docs/BUDGETS.md "The render"), loops in header order:
# the probe's 0; one chunk (a block of 256); the KIT events counted by voice, at most NPIQ_ENGINE_EV_MAX (55); the
# runs' starts (8; 9 kept); the events sorted by voice (55); then each voice's run, kick to click: a voice gets at
# most 2 steps and 3 bounces of its ball in a chunk (NPIQ_ENGINE_VOICE_EV_MAX = 5), the open hat also the closed
# hat's 5 as chokes (10). The choke's call sits in every run, so it counts 8 x 5 (it runs 5 at most): over, by
# about 600 cycles a block. npiq_kit_silence (a panic) loops over 8 voices. The probe mode: its loop 256, the rest 0.
# Plan 03-05 (live notes): take_notes after the probe's loop (NPIQ_NOTE_PER_CALL = 8 a call), the events and the sort
# + 8 (63), each voice's run + 1 (6), the open hat's + 2 (its own and the closed hat's choke: 12).
RENDER_LOOP_TRIPS := 0,8,1,@63,9,@63,@6,@6,@6,@12,@6,@6,@6,@6
PROBE_LOOP_TRIPS := 256,0,0,0,0,0,0,0,0,0,0,0,0,0
# npiq_seq_restart_at (plan 07-04, a start at a tick: once a start, XIP): its loop over the 4 TRACKS
RENDER_CALL_BOUNDS := --trips npiq_kit_silence=8 --trips npiq_seq_restart_at=4
# npiq_pmod_run_inc for one 256-frame block: the tick loop (at most 256 / 32 + 1 entries: the block may start mid-tick)
# and the samples (256 in all)
PITCH_LOOP_TRIPS := @9,@256
# events a block the FM pool takes at most (NPIQ_FM_EV_MAX, core/voice/fm.h): the cost's worst case
FM_EVENTS := 12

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

# the KIT golden (plan 03-02): the "beat" scenario's KIT sound, 10 s; gcc and clang must agree before it is written
golden-kit:
	@if [ -f $(KIT_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(KIT_GOLDEN) exists. Regenerate only on purpose: make golden-kit GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(KIT_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/seq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/seq_render HCC=clang
	build/gcc/seq_render --scenario beat --seconds 10 --audio build/gcc/kit_golden.wav
	build/clang/seq_render --scenario beat --seconds 10 --audio build/clang/kit_golden.wav
	@cmp -s build/gcc/kit_golden.wav build/clang/kit_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(KIT_GOLDEN) ] && cut -c1-64 $(KIT_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/kit_golden.wav | cut -c1-64); \
	 printf '%s  kit_beat scenario=beat seconds=10 rate=44118 block=256 kit_seed=0x6B697431\n' "$$new" > $(KIT_GOLDEN); \
	 printf '| %s | kit %s | kit %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial kit golden)" >> $(GOLDEN_LOG); \
	 echo "kit golden: $$old -> $$new"

golden-fm:
	@if [ -f $(FM_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(FM_GOLDEN) exists. Regenerate only on purpose: make golden-fm GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(FM_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render --instrument --fm-patch 4 --seconds 10 --out build/gcc/fm_golden.wav
	build/clang/npiq_render --instrument --fm-patch 4 --seconds 10 --out build/clang/fm_golden.wav
	@cmp -s build/gcc/fm_golden.wav build/clang/fm_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(FM_GOLDEN) ] && cut -c1-64 $(FM_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/fm_golden.wav | cut -c1-64); \
	 printf '%s  fm_beat npiq_render --instrument --fm-patch 4 seconds=10 rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(FM_GOLDEN); \
	 printf '| %s | fm %s | fm %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial fm golden (plan 04-03))" >> $(GOLDEN_LOG); \
	 echo "fm golden: $$old -> $$new"

golden-cloud-beat:
	@if [ -f $(CLOUD_BEAT_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(CLOUD_BEAT_GOLDEN) exists. Regenerate only on purpose: make golden-cloud-beat GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(CLOUD_BEAT_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render $(CLOUD_BEAT_ARGS) --out build/gcc/cloud_beat_golden.wav
	build/clang/npiq_render $(CLOUD_BEAT_ARGS) --out build/clang/cloud_beat_golden.wav
	@cmp -s build/gcc/cloud_beat_golden.wav build/clang/cloud_beat_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(CLOUD_BEAT_GOLDEN) ] && cut -c1-64 $(CLOUD_BEAT_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/cloud_beat_golden.wav | cut -c1-64); \
	 printf '%s  cloud_beat npiq_render $(CLOUD_BEAT_ARGS) rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(CLOUD_BEAT_GOLDEN); \
	 printf '| %s | cloud_beat %s | cloud_beat %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial cloud_beat golden (plan 04-06))" >> $(GOLDEN_LOG); \
	 echo "cloud_beat golden: $$old -> $$new"

golden-pitch-beat:
	@if [ -f $(PITCH_BEAT_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(PITCH_BEAT_GOLDEN) exists. Regenerate only on purpose: make golden-pitch-beat GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(PITCH_BEAT_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render $(PITCH_BEAT_ARGS) --out build/gcc/pitch_beat_golden.wav
	build/clang/npiq_render $(PITCH_BEAT_ARGS) --out build/clang/pitch_beat_golden.wav
	@cmp -s build/gcc/pitch_beat_golden.wav build/clang/pitch_beat_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(PITCH_BEAT_GOLDEN) ] && cut -c1-64 $(PITCH_BEAT_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/pitch_beat_golden.wav | cut -c1-64); \
	 printf '%s  pitch_beat npiq_render $(PITCH_BEAT_ARGS) rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(PITCH_BEAT_GOLDEN); \
	 printf '| %s | pitch_beat %s | pitch_beat %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial pitch_beat golden (plan 04-07))" >> $(GOLDEN_LOG); \
	 echo "pitch_beat golden: $$old -> $$new"

golden-sound-beat:
	@if [ -f $(SOUND_BEAT_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(SOUND_BEAT_GOLDEN) exists. Regenerate only on purpose: make golden-sound-beat GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(SOUND_BEAT_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render $(SOUND_BEAT_ARGS) --out build/gcc/sound_beat_golden.wav
	build/clang/npiq_render $(SOUND_BEAT_ARGS) --out build/clang/sound_beat_golden.wav
	@cmp -s build/gcc/sound_beat_golden.wav build/clang/sound_beat_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(SOUND_BEAT_GOLDEN) ] && cut -c1-64 $(SOUND_BEAT_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/sound_beat_golden.wav | cut -c1-64); \
	 printf '%s  sound_beat npiq_render $(SOUND_BEAT_ARGS) rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(SOUND_BEAT_GOLDEN); \
	 printf '| %s | sound_beat %s | sound_beat %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial sound_beat golden (plan 04-08))" >> $(GOLDEN_LOG); \
	 echo "sound_beat golden: $$old -> $$new"

golden-mix-beat:
	@if [ -f $(MIX_BEAT_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(MIX_BEAT_GOLDEN) exists. Regenerate only on purpose: make golden-mix-beat GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(MIX_BEAT_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render $(MIX_BEAT_ARGS) --out build/gcc/mix_beat_golden.wav
	build/clang/npiq_render $(MIX_BEAT_ARGS) --out build/clang/mix_beat_golden.wav
	@cmp -s build/gcc/mix_beat_golden.wav build/clang/mix_beat_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(MIX_BEAT_GOLDEN) ] && cut -c1-64 $(MIX_BEAT_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/mix_beat_golden.wav | cut -c1-64); \
	 printf '%s  mix_beat npiq_render $(MIX_BEAT_ARGS) rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(MIX_BEAT_GOLDEN); \
	 printf '| %s | mix_beat %s | mix_beat %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial mix_beat golden (plan 05-01))" >> $(GOLDEN_LOG); \
	 echo "mix_beat golden: $$old -> $$new"

golden-wear-beat:
	@if [ -f $(WEAR_BEAT_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(WEAR_BEAT_GOLDEN) exists. Regenerate only on purpose: make golden-wear-beat GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(WEAR_BEAT_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render $(WEAR_BEAT_ARGS) --out build/gcc/wear_beat_golden.wav
	build/clang/npiq_render $(WEAR_BEAT_ARGS) --out build/clang/wear_beat_golden.wav
	@cmp -s build/gcc/wear_beat_golden.wav build/clang/wear_beat_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(WEAR_BEAT_GOLDEN) ] && cut -c1-64 $(WEAR_BEAT_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/wear_beat_golden.wav | cut -c1-64); \
	 printf '%s  wear_beat npiq_render $(WEAR_BEAT_ARGS) rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(WEAR_BEAT_GOLDEN); \
	 printf '| %s | wear_beat %s | wear_beat %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial wear_beat golden (plan 05-02))" >> $(GOLDEN_LOG); \
	 echo "wear_beat golden: $$old -> $$new"

golden-fx-beat:
	@if [ -f $(FX_BEAT_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(FX_BEAT_GOLDEN) exists. Regenerate only on purpose: make golden-fx-beat GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(FX_BEAT_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render $(FX_BEAT_ARGS) --out build/gcc/fx_beat_golden.wav
	build/clang/npiq_render $(FX_BEAT_ARGS) --out build/clang/fx_beat_golden.wav
	@cmp -s build/gcc/fx_beat_golden.wav build/clang/fx_beat_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(FX_BEAT_GOLDEN) ] && cut -c1-64 $(FX_BEAT_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/fx_beat_golden.wav | cut -c1-64); \
	 printf '%s  fx_beat npiq_render $(FX_BEAT_ARGS) rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(FX_BEAT_GOLDEN); \
	 printf '| %s | fx_beat %s | fx_beat %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial fx_beat golden (plan 05-03))" >> $(GOLDEN_LOG); \
	 echo "fx_beat golden: $$old -> $$new"

golden-pump-beat:
	@if [ -f $(PUMP_BEAT_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(PUMP_BEAT_GOLDEN) exists. Regenerate only on purpose: make golden-pump-beat GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(PUMP_BEAT_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render $(PUMP_BEAT_ARGS) --out build/gcc/pump_beat_golden.wav
	build/clang/npiq_render $(PUMP_BEAT_ARGS) --out build/clang/pump_beat_golden.wav
	@cmp -s build/gcc/pump_beat_golden.wav build/clang/pump_beat_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(PUMP_BEAT_GOLDEN) ] && cut -c1-64 $(PUMP_BEAT_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/pump_beat_golden.wav | cut -c1-64); \
	 printf '%s  pump_beat npiq_render $(PUMP_BEAT_ARGS) rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(PUMP_BEAT_GOLDEN); \
	 printf '| %s | pump_beat %s | pump_beat %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial pump_beat golden (plan 05-04))" >> $(GOLDEN_LOG); \
	 echo "pump_beat golden: $$old -> $$new"

golden-scene-beat:
	@if [ -f $(SCENE_BEAT_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(SCENE_BEAT_GOLDEN) exists. Regenerate only on purpose: make golden-scene-beat GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(SCENE_BEAT_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render $(SCENE_BEAT_ARGS) --out build/gcc/scene_beat_golden.wav
	build/clang/npiq_render $(SCENE_BEAT_ARGS) --out build/clang/scene_beat_golden.wav
	@cmp -s build/gcc/scene_beat_golden.wav build/clang/scene_beat_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(SCENE_BEAT_GOLDEN) ] && cut -c1-64 $(SCENE_BEAT_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/scene_beat_golden.wav | cut -c1-64); \
	 printf '%s  scene_beat npiq_render $(SCENE_BEAT_ARGS) rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(SCENE_BEAT_GOLDEN); \
	 printf '| %s | scene_beat %s | scene_beat %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial scene_beat golden (plan 07-01))" >> $(GOLDEN_LOG); \
	 echo "scene_beat golden: $$old -> $$new"

golden-tape-beat:
	@if [ -f $(TAPE_BEAT_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(TAPE_BEAT_GOLDEN) exists. Regenerate only on purpose: make golden-tape-beat GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(TAPE_BEAT_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render $(TAPE_BEAT_ARGS) --out build/gcc/tape_beat_golden.wav
	build/clang/npiq_render $(TAPE_BEAT_ARGS) --out build/clang/tape_beat_golden.wav
	@cmp -s build/gcc/tape_beat_golden.wav build/clang/tape_beat_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(TAPE_BEAT_GOLDEN) ] && cut -c1-64 $(TAPE_BEAT_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/tape_beat_golden.wav | cut -c1-64); \
	 printf '%s  tape_beat npiq_render $(TAPE_BEAT_ARGS) rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(TAPE_BEAT_GOLDEN); \
	 printf '| %s | tape_beat %s | tape_beat %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial tape_beat golden (plan 06-01))" >> $(GOLDEN_LOG); \
	 echo "tape_beat golden: $$old -> $$new"

golden-tape-slices:
	@if [ -f $(TAPE_SLICES_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(TAPE_SLICES_GOLDEN) exists. Regenerate only on purpose: make golden-tape-slices GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(TAPE_SLICES_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render $(TAPE_SLICES_ARGS) --out build/gcc/tape_slices_golden.wav
	build/clang/npiq_render $(TAPE_SLICES_ARGS) --out build/clang/tape_slices_golden.wav
	@cmp -s build/gcc/tape_slices_golden.wav build/clang/tape_slices_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(TAPE_SLICES_GOLDEN) ] && cut -c1-64 $(TAPE_SLICES_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/tape_slices_golden.wav | cut -c1-64); \
	 printf '%s  tape_slices npiq_render $(TAPE_SLICES_ARGS) rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(TAPE_SLICES_GOLDEN); \
	 printf '| %s | tape_slices %s | tape_slices %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial tape_slices golden (plan 06-02))" >> $(GOLDEN_LOG); \
	 echo "tape_slices golden: $$old -> $$new"

golden-tape-glitch:
	@if [ -f $(TAPE_GLITCH_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(TAPE_GLITCH_GOLDEN) exists. Regenerate only on purpose: make golden-tape-glitch GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(TAPE_GLITCH_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/npiq_render HCC=gcc
	$(MAKE) --no-print-directory build/clang/npiq_render HCC=clang
	build/gcc/npiq_render $(TAPE_GLITCH_ARGS) --out build/gcc/tape_glitch_golden.wav
	build/clang/npiq_render $(TAPE_GLITCH_ARGS) --out build/clang/tape_glitch_golden.wav
	@cmp -s build/gcc/tape_glitch_golden.wav build/clang/tape_glitch_golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(TAPE_GLITCH_GOLDEN) ] && cut -c1-64 $(TAPE_GLITCH_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/tape_glitch_golden.wav | cut -c1-64); \
	 printf '%s  tape_glitch npiq_render $(TAPE_GLITCH_ARGS) rate=44118 block=256 seed=0x6B697431\n' "$$new" > $(TAPE_GLITCH_GOLDEN); \
	 printf '| %s | tape_glitch %s | tape_glitch %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial tape_glitch golden (plan 06-03))" >> $(GOLDEN_LOG); \
	 echo "tape_glitch golden: $$old -> $$new"

golden-cloud:
	@if [ -f $(CLOUD_GOLDEN) ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(CLOUD_GOLDEN) exists. Regenerate only on purpose: make golden-cloud GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(CLOUD_GOLDEN) ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/cloud_demo HCC=gcc
	$(MAKE) --no-print-directory build/clang/cloud_demo HCC=clang
	@mkdir -p build/gcc/cloud_golden build/clang/cloud_golden
	build/gcc/cloud_demo build/gcc/cloud_golden --short
	build/clang/cloud_demo build/clang/cloud_golden --short
	@cmp -s build/gcc/cloud_golden/golden.wav build/clang/cloud_golden/golden.wav || { echo "refusing: gcc and clang renders differ"; exit 1; }
	@old=$$( [ -f $(CLOUD_GOLDEN) ] && cut -c1-64 $(CLOUD_GOLDEN) || echo none ); \
	 new=$$(sha256sum build/gcc/cloud_golden/golden.wav | cut -c1-64); \
	 printf '%s  cloud_demo golden.wav (host/cloud_demo) seconds=10 rate=44118 block=256 seed=0x636C6F75\n' "$$new" > $(CLOUD_GOLDEN); \
	 printf '| %s | cloud %s | cloud %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial cloud golden (plan 04-04))" >> $(GOLDEN_LOG); \
	 echo "cloud golden: $$old -> $$new"

# the listening files for plan 03-02 (nothing touches the FM-1)
demo-kit:
	$(MAKE) --no-print-directory build/gcc/seq_render HCC=gcc
	@mkdir -p build/demo
	build/gcc/seq_render --demo build/demo

# the app in the simulator for listening and looking (plan 03-03 checkpoint): play.wav and STAGE shots
demo-app: app-host
	@rm -rf build/demo-app && mkdir -p build/demo-app
	$(APP_SIM) $(APP_DIR)/tests/demo.txt build/demo-app > build/demo-app/run.log 2>&1 || { cat build/demo-app/run.log; exit 1; }
	$(APP_SIM) $(APP_DIR)/tests/fm_demo.txt build/demo-app > build/demo-app/fm_run.log 2>&1 || { cat build/demo-app/fm_run.log; exit 1; }
	$(APP_SIM) $(APP_DIR)/tests/cloud_demo.txt build/demo-app > build/demo-app/cloud_run.log 2>&1 || { cat build/demo-app/cloud_run.log; exit 1; }
	$(APP_SIM) $(APP_DIR)/tests/pitch_demo.txt build/demo-app > build/demo-app/pitch_run.log 2>&1 || { cat build/demo-app/pitch_run.log; exit 1; }
	$(APP_SIM) $(APP_DIR)/tests/sound_demo.txt build/demo-app > build/demo-app/sound_run.log 2>&1 || { cat build/demo-app/sound_run.log; exit 1; }
	$(APP_SIM) $(APP_DIR)/tests/mts_demo.txt build/demo-app > build/demo-app/mts_run.log 2>&1 || { cat build/demo-app/mts_run.log; exit 1; }
	$(APP_SIM) $(APP_DIR)/tests/signal_demo.txt build/demo-app > build/demo-app/signal_run.log 2>&1 || { cat build/demo-app/signal_run.log; exit 1; }
	$(APP_SIM) $(APP_DIR)/tests/wear_ui_demo.txt build/demo-app > build/demo-app/wear_ui_run.log 2>&1 || { cat build/demo-app/wear_ui_run.log; exit 1; }
	@ls build/demo-app

# STEPS for listening and looking (plan 03-04 checkpoint): play.wav, numbered shots, leds.txt
demo-steps: app-host
	@rm -rf build/app/steps && mkdir -p build/app/steps
	$(APP_SIM) $(APP_DIR)/tests/steps_demo.txt build/app/steps > build/app/steps/run.log 2>&1 || { cat build/app/steps/run.log; exit 1; }
	@grep 'leds:' build/app/steps/run.log > build/app/steps/leds.txt
	@ls build/app/steps

# KEYS and real-time recording for listening and looking (plan 03-05 checkpoint): play.wav, numbered shots, leds.txt
demo-keys: app-host
	@rm -rf build/app/keys && mkdir -p build/app/keys
	$(APP_SIM) $(APP_DIR)/tests/keys_demo.txt build/app/keys > build/app/keys/run.log 2>&1 || { cat build/app/keys/run.log; exit 1; }
	@grep 'leds:' build/app/keys/run.log > build/app/keys/leds.txt
	@ls build/app/keys

demo-time: app-host
	@rm -rf build/app/time && mkdir -p build/app/time
	$(APP_SIM) $(APP_DIR)/tests/time_demo.txt build/app/time > build/app/time/run.log 2>&1 || { cat build/app/time/run.log; exit 1; }
	@grep 'leds:' build/app/time/run.log > build/app/time/leds.txt
	@ls build/app/time

# TIME page 2, the RICOCHET figure, for listening and looking (plan 03-07 checkpoint): play.wav, numbered shots, leds.txt
# plan 04-01: the pitch core through a sine probe: scales in factory tables 0-3, DRIFT, glide, vibrato (build/pitch/)
demo-pitch:
	$(MAKE) --no-print-directory build/gcc/pitch_demo HCC=gcc
	@mkdir -p build/pitch
	build/gcc/pitch_demo build/pitch
	$(PYTHON) tests/check_pitch_wav.py build/pitch
	@ls build/pitch

# plan 04-02: the FM voice through its pool: the 8 algorithms, bass, bell, lead, chords, feedback, the band cap (build/fm/)
demo-fm:
	$(MAKE) --no-print-directory build/gcc/fm_demo HCC=gcc
	@mkdir -p build/fm
	build/gcc/fm_demo build/fm
	$(PYTHON) tests/check_fm_wav.py build/fm
	@ls build/fm

# plan 04-04: the CLOUD voice through its pool: chords, spread, DRIFT, filter sweep, slow envelopes, glide (build/cloud/)
demo-cloud:
	$(MAKE) --no-print-directory build/gcc/cloud_demo HCC=gcc
	@mkdir -p build/cloud
	build/gcc/cloud_demo build/cloud
	$(PYTHON) tests/check_cloud_wav.py build/cloud
	@ls build/cloud

demo-rico: app-host
	@rm -rf build/app/rico && mkdir -p build/app/rico
	$(APP_SIM) $(APP_DIR)/tests/time2_demo.txt build/app/rico > build/app/rico/run.log 2>&1 || { cat build/app/rico/run.log; exit 1; }
	@grep 'leds:' build/app/rico/run.log > build/app/rico/leds.txt
	@ls build/app/rico

# ---- the app on fm1-base (docs/APP.md) ------------------------------------------------------------------
FM1B_BUILD := python3 platform/fm1-base/tools/build.py
APP_DIR    := app/npiq
APP_SIM    := $(APP_DIR)/build/host/npiq_host

app-host:
	@test -f platform/fm1-base/tools/build.py || { echo "FAIL platform/fm1-base missing: git submodule update --init --recursive"; exit 1; }
	$(FM1B_BUILD) $(APP_DIR) --host > build/app-host.log 2>&1 || { cat build/app-host.log; exit 1; }
	@echo "app host build ok: $(APP_SIM)"

app-test:
	@mkdir -p build/app
	$(MAKE) --no-print-directory app-host
	$(MAKE) --no-print-directory build/gcc/npiq_render build/gcc/ui_render HCC=gcc
	build/gcc/npiq_render --instrument --seconds 12 --out build/app/core.wav
	build/gcc/npiq_render --instrument --fm-patch 4 --seconds 12 --out build/app/core_fm.wav
	build/gcc/npiq_render --instrument --fm-patch 4 --cloud-patch 1 --seconds 12 --out build/app/core_cloud.wav
	build/gcc/ui_render --scene demo --out build/app/ref_demo.png
	build/gcc/ui_render --scene pitch-fm --out build/app/ref_pitch_fm.png
	build/gcc/ui_render --scene sound-keys --out build/app/ref_sound_keys.png
	$(PYTHON) tests/check_usb_route.py sine build/app
	@for s in stage audio controls steps keys time time2 fm cloud pitch sound mts signal wear_ui tape scenes save save_cut midi clockin usbtape usbroute legend help leds setup tempo tempo_cmd opening keysup save_hold knob_hold perf; do $(APP_SIM) $(APP_DIR)/tests/$$s.txt build/app > build/app/$$s.log 2>&1 \
	   || { cat build/app/$$s.log; echo "FAIL simulator script $$s"; exit 1; }; done; echo "simulator scripts ok: stage audio controls steps keys time time2 fm cloud pitch sound mts signal wear_ui tape scenes save save_cut midi clockin usbtape usbroute legend help leds setup tempo tempo_cmd opening keysup save_hold knob_hold perf"
	$(PYTHON) tests/check_usb_route.py check build/app
	$(PYTHON) tests/check_leds.py build/app/leds.log
	$(PYTHON) tests/check_leds.py --negative build/app/leds.log
	$(PYTHON) tests/gen_layers_check.py build/app/layers_check.txt
	@$(APP_SIM) build/app/layers_check.txt build/app > build/app/layers_check.log 2>&1 \
	   || { grep FAIL build/app/layers_check.log; echo "FAIL the LAYERS' self-check (plan 07-05 AC-2)"; exit 1; }; \
	 echo "LAYERS' self-check ok: $$(grep -c '  ok' build/app/layers_check.log) checks, 8 states x 27 keys"
	@$(APP_SIM) $(APP_DIR)/tests/perf_log.txt build/app > build/app/perf_log.log 2>&1 \
	   || { cat build/app/perf_log.log; echo "FAIL simulator script perf_log"; exit 1; }
	$(PYTHON) tests/check_perf_log.py build/app/perf_log.log
	$(PYTHON) tests/gen_nav_check.py build/app/nav_check.txt 400 708
	@$(APP_SIM) build/app/nav_check.txt build/app > build/app/nav_check.log 2>&1 \
	   || { grep FAIL build/app/nav_check.log; echo "FAIL the navigation walk (plan 07-08)"; exit 1; }; \
	 echo "navigation walk ok: $$(grep -c '  ok' build/app/nav_check.log) checks, 400 steps (screen, page, no stale band)"
	@for s in app-legend-arp app-legend-save app-help-stage app-setup; do build/gcc/ui_render --scene $$s --out build/app/ref_$$s.png || exit 1; done
	$(PYTHON) tests/check_app_sim.py png build/app/setup.png build/app/ref_app-setup.png
	$(PYTHON) tests/check_app_sim.py png build/app/setup-clean-row.png build/app/setup-clean-cmd.png
	@for s in 0 bidu-half npiq fm-half end; do $(PYTHON) tests/check_app_sim.py png build/app/opening-$$s.png tests/golden/ui/opening-$$s.png || exit 1; done
	$(PYTHON) tests/check_app_sim.py png build/app/opening-stage.png build/app/ref_demo.png
	$(PYTHON) tests/check_app_sim.py png build/app/opening-skip.png build/app/ref_demo.png
	sed -e 's/^bpm 12650$$/bpm 12600/' -e 's/^expect bpm100 12650$$/expect bpm100 12600/' -e 's/tempo_cmd.wav/tempo_other.wav/' $(APP_DIR)/tests/tempo_cmd.txt > build/app/tempo_other.txt
	@$(APP_SIM) build/app/tempo_other.txt build/app > build/app/tempo_other.log 2>&1 || { cat build/app/tempo_other.log; exit 1; }
	$(PYTHON) tests/check_app_sim.py same build/app/tempo_knob.wav build/app/tempo_cmd.wav build/app/tempo_other.wav
	$(PYTHON) tests/check_app_sim.py png build/app/legend-arp.png build/app/ref_app-legend-arp.png
	$(PYTHON) tests/check_app_sim.py png build/app/legend-save.png build/app/ref_app-legend-save.png
	$(PYTHON) tests/check_app_sim.py png build/app/help-stage.png build/app/ref_app-help-stage.png
	$(PYTHON) tests/check_app_sim.py png build/app/stage.png build/app/ref_demo.png
	$(PYTHON) tests/check_app_sim.py audio build/app/audio.wav build/app/core.wav
	$(PYTHON) tests/check_app_sim.py audio build/app/fm.wav build/app/core_fm.wav
	$(PYTHON) tests/check_app_sim.py audio build/app/cloud.wav build/app/core_cloud.wav
	$(PYTHON) tests/check_app_sim.py controls build/app
	$(PYTHON) tests/check_app_sim.py steps build/app
	$(PYTHON) tests/check_app_sim.py keys build/app
	$(PYTHON) tests/check_app_sim.py time build/app
	$(PYTHON) tests/check_app_sim.py time2 build/app
	$(PYTHON) tests/check_app_sim.py pitch build/app build/app/ref_pitch_fm.png
	$(PYTHON) tests/check_app_sim.py sound build/app build/app/ref_sound_keys.png
	$(PYTHON) tests/check_app_sim.py signal build/app
	$(PYTHON) tests/check_app_sim.py wear_ui build/app
	$(PYTHON) tests/check_app_sim.py tape build/app
	$(PYTHON) tools/cost/check_store_map.py --app-h $(APP_DIR)/app.h docs/FLASH-MAP.md

app-device:
	$(FM1B_BUILD) $(APP_DIR)
	@echo "built, NOT installed: installing waits for M0 (docs/M0-CHECKLIST.md)"

# fm1-emu (docs/EMULATOR.md): boot npiq.fwsc in the emulator, PLAY for 10 s, compare the screen with
# ui_render's STAGE and the sound with the host render. A hint: no other target calls it, and it
# never fetches or builds the emulator (tools/emu/fm1emu.sh fetch / build do, by hand).
# (plan 07-06: the opening runs on the device, 2.2 s from the first main-loop frame (about 0.7 s in the emulator),
# so PLAY waits for its end: a key pressed during it only skips it)
EMU_KEYS := 3500:PLAY,3650:PLAY^,13650:PLAY,13800:PLAY^
# plan 07-08: the navigation walk on the real binary in fm1-emu against the simulator's shots (a hint, docs/EMULATOR.md)
# plan 08-01: the AC-20 list (the note-ons npiq's M pattern should send, from the host render) and the device tools'
# self-tests (no FM-1): the list asked by NP SysEx equals the one asked by the simulator's command, the comparison
# passes a copy and fails a late, a lost note; npiq_perf parses the simulator's readouts
.PHONY: midi-expect test-tools
midi-expect: app-host
	@mkdir -p build/device
	$(PYTHON) tools/device/midi_expect.py $(APP_SIM) build/device/midi_expect.csv 16

test-tools: midi-expect app-test
	$(PYTHON) tools/device/midi_expect.py $(APP_SIM) build/device/midi_expect_sx.csv 16 sysex
	cmp build/device/midi_expect.csv build/device/midi_expect_sx.csv
	$(PYTHON) tools/device/midi_timing.py selftest
	$(PYTHON) tools/device/npiq_perf.py selftest build/app/perf_log.log
	@echo "device tools ok"

emu-nav:
	@tools/emu/fm1emu.sh bin >/dev/null
	@test -f $(APP_DIR)/build/npiq.fwsc || { echo "no $(APP_DIR)/build/npiq.fwsc: make app-device"; exit 2; }
	$(MAKE) --no-print-directory app-host
	$(PYTHON) tools/emu/emu_nav.py $(APP_SIM) $(APP_DIR) build/emu/nav

emu-smoke:
	@tools/emu/fm1emu.sh bin >/dev/null
	@$(MAKE) --no-print-directory build/gcc/ui_render build/gcc/npiq_render HCC=gcc
	@test -f $(APP_DIR)/build/npiq.fwsc || { echo "no $(APP_DIR)/build/npiq.fwsc: make app-device"; exit 2; }
	@mkdir -p build/emu build/app
	build/gcc/ui_render --scene demo --out build/app/ref_demo.png
	build/gcc/npiq_render --instrument --seconds 10 --out build/emu/host_instrument.wav
	@rc=0; tools/emu/fm1emu.sh run $(APP_DIR)/build/npiq.fwsc build/emu/npiq 14500 '$(EMU_KEYS)' || rc=$$?; \
	 if [ $$rc -eq 124 ]; then echo "emu-smoke: timeout"; exit 3; fi; \
	 if [ $$rc -ne 0 ]; then echo "emu-smoke: fm1-live exit $$rc (build/emu/npiq/log.txt)"; exit 1; fi
	$(PYTHON) tools/emu/check_emu_run.py build/emu/npiq build/app/ref_demo.png build/emu/host_instrument.wav --pre-ms 3400 --play-ms 3500

font:
	$(PYTHON) tools/font/gen_font.py $(FONT_SRC) > ui/font_npiq.h

ui-views:
	$(MAKE) --no-print-directory build/gcc/ui_render HCC=gcc
	@mkdir -p build/ui
	@for s in $(UI_SCENES); do build/gcc/ui_render --scene $$s --scale 3 --out build/ui/$$s-x3.png || exit 1; done
	@echo "build/ui/*-x3.png"

golden-ui:
	@if [ -f $(UI_GOLDEN)/ui.sha256 ] && [ "$(GOLDEN_UPDATE)" != "1" ]; then \
	   echo "refusing: $(UI_GOLDEN)/ui.sha256 exists. Regenerate only on purpose: make golden-ui GOLDEN_UPDATE=1 REASON=\"why\""; exit 1; fi
	@if [ -f $(UI_GOLDEN)/ui.sha256 ] && [ -z "$(REASON)" ]; then echo "refusing: REASON=\"...\" is required to replace a golden"; exit 1; fi
	$(MAKE) --no-print-directory build/gcc/ui_render HCC=gcc
	@mkdir -p $(UI_GOLDEN)
	@old=$$( [ -f $(UI_GOLDEN)/ui.sha256 ] && sha256sum $(UI_GOLDEN)/ui.sha256 | cut -c1-16 || echo none ); \
	 for s in $(UI_SCENES); do build/gcc/ui_render --scene $$s --out $(UI_GOLDEN)/$$s.png || exit 1; done; \
	 (cd $(UI_GOLDEN) && sha256sum $(addsuffix .png,$(UI_SCENES)) > ui.sha256); \
	 new=$$(sha256sum $(UI_GOLDEN)/ui.sha256 | cut -c1-16); \
	 printf '| %s | ui %s | ui %s | %s | %s |\n' "$$(date -u +%Y-%m-%dT%H:%MZ)" "$$old" "$$new" "$$(gcc --version | head -1)" "$(if $(REASON),$(REASON),initial ui golden)" >> $(GOLDEN_LOG); \
	 echo "ui golden: $$old -> $$new"

clean:
	rm -rf build
