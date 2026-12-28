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
    X(ST,       "st")                      \
    X(WEAR,     "wear")                    \
    X(PUMP,     "pump")                    \
    X(ECHO,     "echo")                    \
    X(REVERB,   "reverb")                  \
    X(TIME,     "time")                    \
    X(TONE,     "tone")                    \
    X(RETURN,   "return")                  \
    X(DEPTH,    "depth")                   \
    X(ATTACK,   "attack")                  \
    X(HOLD,     "hold")                    \
    X(DAMP,     "damp")                    \
    X(ERET,     "e.ret")                   \
    X(RRET,     "r.ret")                   \
    X(SLENS_100, UI_STR_PM "100%")         \
    X(SLENS_25, UI_STR_PM "25%")           \
    X(SLENS_6,  UI_STR_PM "6%")            \
    X(SY_32,    "1/32")                    \
    X(SY_16T,   "1/16t")                   \
    X(SY_16,    "1/16")                    \
    X(SY_16D,   "1/16d")                   \
    X(SY_8T,    "1/8t")                    \
    X(SY_8,     "1/8")                     \
    X(SY_8D,    "1/8d")                    \
    X(SY_4T,    "1/4t")                    \
    X(SY_4,     "1/4")                     \
    X(SY_4D,    "1/4d")                    \
    X(SY_2,     "1/2")                     \
    X(SY_BAR,   "1bar")                    \
    X(SPEED,    "speed")                   \
    X(REV,      "rev")                     \
    X(FWD,      "fwd")                     \
    X(DUB,      "dub")                     \
    X(INPUT,    "input")                   \
    X(FREEZE,   "freeze")                  \
    X(REPEAT,   "repeat")                  \
    X(HALF,     "half")                    \
    X(MORPH,    "morph")                   \
    X(SLOT,     "slot")                    \
    X(SAVED,    "saved")                   \
    X(FAIL,     "fail")                    \
    X(WAIT,     "wait")                    \
    X(BUSY,     "busy")                    \
    X(LOCKED,   "locked")                  \
    X(UNDO,     "undo")                    \
    X(CLK_EXT,  "ext")                     \
    X(CLK_LOST, "lost")                    \
    X(SOURCE,   "source")                  \
    X(BUS,      "bus")                     \
    /* the overlay (plan 07-05): the controls' names and what they do */ \
    X(W, "w")                              \
    X(LAST, "last")                        \
    X(REP, "rep")                          \
    X(LOAD, "load")                        \
    X(COPY, "copy")                        \
    X(HIT, "hit")                          \
    X(MUTE, "mute")                        \
    X(CLEAR, "clear")                      \
    X(STEP, "step")                        \
    X(PLAIN, "plain")                      \
    X(TRACK, "track")                      \
    X(SOUND, "sound")                      \
    X(BANDN, "band")                       \
    X(LANE, "lane")                        \
    X(FIGURE, "figure")                    \
    X(VALUES, "values")                    \
    X(HOME, "home")                        \
    X(ENV, "env")                          \
    X(LFO, "lfo")                          \
    X(EDIT, "edit")                        \
    X(FX, "fx")                            \
    X(SEQ, "seq")                          \
    X(SAVE, "save")                        \
    X(REC, "rec")                          \
    X(ARM, "arm")                          \
    X(PAGE, "page")                        \
    X(STAGE, "stage")                      \
    X(KEYMODE, "mode")                     \
    X(SELECT, "select")                    \
    X(PRESET, "preset")                    \
    X(ALGO, "algo")                        \
    X(MASTER, "master")                    \
    X(VOLUME, "volume")                    \
    X(SIGNAL, "signal")                    \
    X(STEPS, "steps")                      \
    X(PLAY, "play")                        \
    X(INST, "inst")                        \
    /* the opening (plan 07-06): drawn turned, never retyped mid-turn */ \
    X(OPN_BIDU, "bidu")                    \
    X(OPN_NPIQ, "npiq")                    \
    X(OPN_FM1,  "fm-1")                    \
    X(OPN_FW1,  "fw-1")                    \
    /* SETUP (plan 07-06): its rows, values and help */ \
    X(GLO,      "glo")                     \
    X(SETUP,    "setup")                   \
    X(CLEAN,    "clean")                   \
    X(TEMPO,    "tempo")                   \
    X(CLOCK,    "clock")                   \
    X(AUTO,     "auto")                    \
    X(MIDI,     "midi")                    \
    X(ABOUT,    "about")                   \
    X(VERSION,  "0.1")                     \
    X(ROW,      "row")                     \
    X(CHANGE,   "change")                  \
    X(BACK,     "back")                    \
    X(KNOB,     "knob")                    \
    X(OCTDN,    "oct-")                    \
    X(OCTUP,    "oct+")

#define UI_STR_ENUM_(id, text) UI_S_##id,
enum ui_str_id { UI_STRING_TABLE(UI_STR_ENUM_) UI_S_COUNT };
#undef UI_STR_ENUM_

const char *ui_str(enum ui_str_id id);

#endif
