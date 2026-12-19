/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - every string the screen shows (HANDOFF 11.8: no interface string outside this file).
 *
 * Lowercase English, labels up to 6 letters (HANDOFF 5.5.2). UI_STR_PM is the plus-minus sign, byte 0xB1 in
 * the npiq font. Add a string here as X(ID, text); use it as ui_str(UI_S_ID). */
#ifndef NPIQ_UI_STRINGS_H
#define NPIQ_UI_STRINGS_H

#define UI_STR_PM "\xB1"
#define UI_STR_MAX 7   /* bytes per string, without the terminator (checked by tests/test_ui.c) */

#define UI_STRING_TABLE(X)                 \
    X(DRAG,     "drag")                    \
    X(JITTER,   "jitter")                  \
    X(LENGTH,   "length")                  \
    X(DIV,      "div")                     \
    X(KIT,      "kit")                     \
    X(FM,       "fm")                      \
    X(CLOUD,    "cloud")                   \
    X(TAPE,     "tape")                    \
    X(MS,       "ms")                      \
    X(CT,       "ct")                      \
    X(PCT,      "%")                       \
    X(BPM,      "bpm")                     \
    X(LENS_10,  UI_STR_PM "10ms")          \
    X(LENS_25,  UI_STR_PM "25ms")          \
    X(LENS_50,  UI_STR_PM "50ms")          \
    X(LENS_HALF, UI_STR_PM "1/2")          \
    X(SCENE_A,  "a")                       \
    X(SCENE_B,  "b")                       \
    X(CLK_INT,  "int")                     \
    X(CLK_USB,  "usb")                     \
    X(CLK_TRS,  "trs")                     \
    X(CHANCE,   "chance")                  \
    X(FULL,     "full")                    \
    X(KICK,     "kick")                    \
    X(SNARE,    "snare")                   \
    X(CHAT,     "chat")                    \
    X(OHAT,     "ohat")                    \
    X(CLAP,     "clap")                    \
    X(LTOM,     "ltom")                    \
    X(HTOM,     "htom")                    \
    X(CLICK,    "click")                   \
    X(OCT,      "oct")                     \
    X(HATS,     "hats")                    \
    X(REST,     "rest")                    \
    X(RICO,     "rico")                    \
    X(GRAV,     "grav")                    \
    X(BOUNCE,   "bounce")                  \
    X(BCOUNT,   "count")                   \
    X(DECAY,    "decay")                   \
    X(INV,      "inv")                     \
    X(SEC,      "s")                       \
    X(FMP_OFF,  "off")                     \
    X(FMP_BASS, "bass")                    \
    X(FMP_BELL, "bell")                    \
    X(FMP_LEAD, "lead")                    \
    X(FMP_KEYS, "keys")                    \
    X(CLP_OFF,  "off")                     \
    X(CLP_WARM, "warm")                    \
    X(CLP_GLASS, "glass")                  \
    X(CLP_DARK, "dark")                    \
    X(CLP_BREATH, "breath")

#define UI_STR_ENUM_(id, text) UI_S_##id,
enum ui_str_id { UI_STRING_TABLE(UI_STR_ENUM_) UI_S_COUNT };
#undef UI_STR_ENUM_

const char *ui_str(enum ui_str_id id);

#endif
