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
    X(CLP_BREATH, "breath")                \
    X(TUNING,   "tuning")                  \
    X(PITCH,    "pitch")                   \
    X(DRIFT,    "drift")                   \
    X(MOD,      "mod")                     \
    X(GLIDE,    "glide")                   \
    X(UNISON,   "unison")                  \
    X(RATE,     "rate")                    \
    X(VIB,      "vib")                     \
    X(VRATE,    "vrate")                   \
    X(DELAY,    "delay")                   \
    X(PATCH,    "patch")                   \
    X(HZ,       "hz")                      \
    X(NONE,     "none")                    \
    X(DASH,     "-")                       \
    X(REF,      "ref")                     \
    X(LENS_CT,  UI_STR_PM "50ct")          \
    X(T_12TET,  "12tet")                   \
    X(T_JUST,   "just")                    \
    X(T_PYTH,   "pyth")                    \
    X(T_MEAN,   "mean")                    \
    X(T_AUTH,   "auth")                    \
    X(T_USER,   "user")                    \
    X(N_C,      "c")                       \
    X(N_D,      "d")                       \
    X(N_E,      "e")                       \
    X(N_F,      "f")                       \
    X(N_G,      "g")                       \
    X(N_A,      "a")                       \
    X(N_B,      "b")                       \
    X(ALG,      "alg")                     \
    X(FB,       "fb")                      \
    X(OP,       "op")                      \
    X(LEVEL,    "level")                   \
    X(COARSE,   "coarse")                  \
    X(FINE,     "fine")                    \
    X(DETUNE,   "detune")                  \
    X(VEL,      "vel")                     \
    X(ATK,      "atk")                     \
    X(DEC,      "dec")                     \
    X(SUS,      "sus")                     \
    X(REL,      "rel")                     \
    X(MODE,     "mode")                    \
    X(POLY,     "poly")                    \
    X(MONO,     "mono")                    \
    X(VOICE,    "voice")                   \
    X(BAND,     "band")                    \
    X(ON,       "on")                      \
    X(OFF,      "off")                     \
    X(RATIO,    "ratio")                   \
    X(CUTOFF,   "cutoff")                  \
    X(RESO,     "reso")                    \
    X(FENV,     "fenv")                    \
    X(OSC,      "osc")                     \
    X(WAVE,     "wave")                    \
    X(SAW,      "saw")                     \
    X(PULSE,    "pulse")                   \
    X(WIDTH,    "width")                   \
    X(TUNE,     "tune")                    \
    X(KEY,      "key")                     \
    X(AMP,      "amp")                     \
    X(FLT,      "flt")                     \
    X(DB,       "db")                      \
    X(KILO,     "k")                       \
    X(OUT,      "out")                     \
    X(ST,       "st")

#define UI_STR_ENUM_(id, text) UI_S_##id,
enum ui_str_id { UI_STRING_TABLE(UI_STR_ENUM_) UI_S_COUNT };
#undef UI_STR_ENUM_

const char *ui_str(enum ui_str_id id);

#endif
