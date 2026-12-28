/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the LAYERS' legends and the help (layers.h). */
#include "layers.h"

/* plat key of white key n (1..16) and black key b (enum steps_black), as STEPS_WHITE_KEYS / STEPS_BLACK_KEYS */
#define WK(n) (1u << ((n) == 1 ? 0 : (n) == 2 ? 2 : (n) == 3 ? 4 : (n) == 4 ? 6 : (n) == 5 ? 7 : (n) == 6 ? 9 :      \
                      (n) == 7 ? 11 : (n) == 8 ? 12 : (n) == 9 ? 14 : (n) == 10 ? 16 : (n) == 11 ? 18 :             \
                      (n) == 12 ? 19 : (n) == 13 ? 21 : (n) == 14 ? 23 : (n) == 15 ? 24 : 26))
#define BK(b) (1u << ((b) == STEPS_B_OP1 ? 1 : (b) == STEPS_B_OP2 ? 3 : (b) == STEPS_B_OP3 ? 5 :                    \
                      (b) == STEPS_B_OP4 ? 8 : (b) == STEPS_B_OP5 ? 10 : (b) == STEPS_B_OP6 ? 13 :                  \
                      (b) == STEPS_B_PIT ? 15 : (b) == STEPS_B_GLO ? 17 : (b) == STEPS_B_MONO ? 20 :                \
                      (b) == STEPS_B_POLY ? 22 : 25))
#define W_ALL (WK(1) | WK(2) | WK(3) | WK(4) | WK(5) | WK(6) | WK(7) | WK(8) | WK(9) | WK(10) | WK(11) | WK(12) |    \
               WK(13) | WK(14) | WK(15) | WK(16))

/* a block: name, numbers, action, its number, the action id, its argument, the keys */
#define B(top, n0, n1, bot, bnum, act, arg, keys) { (uint8_t)(top), n0, n1, (uint8_t)(bot), bnum, act, arg, keys }
#define NO B(UI_KNOB_BLANK, 0, 0, 0, 0, LACT_NONE, 0, 0u)
#define KW(n, bot, act, arg) B(UI_S_W, n, 0, bot, 0, act, arg, WK(n))
#define KOP(n, bot, act, arg) B(UI_S_OP, n, 0, bot, 0, act, arg, BK(STEPS_B_OP1 + (n) - 1))
#define FOCUS4 KOP(1, UI_S_KIT, LACT_FOCUS, 0), KOP(2, UI_S_FM, LACT_FOCUS, 1), KOP(3, UI_S_CLOUD, LACT_FOCUS, 2),   \
               KOP(4, UI_S_TAPE, LACT_FOCUS, 3)
#define MUTE4 KOP(1, UI_S_MUTE, LACT_MUTE, 0), KOP(2, UI_S_MUTE, LACT_MUTE, 1), KOP(3, UI_S_MUTE, LACT_MUTE, 2),     \
              KOP(4, UI_S_MUTE, LACT_MUTE, 3)
#define TYPES B(UI_S_MONO, 0, 0, UI_S_PLAIN, 0, LACT_TYPE, STEPS_TYPE_MONO, BK(STEPS_B_MONO)),                      \
              B(UI_S_LAST, 0, 0, UI_S_RICO, 0, LACT_TYPE, STEPS_TYPE_RICO, BK(STEPS_B_RICO))
/* SEL's band 4: SELECT picks the focus TRACK, ALGORITHM the sound (the KIT's focus instrument, FM's and CLOUD's
 * factory patch). PRESETS' printed meaning (pattern) does nothing yet under SEL: not listed */
#define SEL_ENC B(UI_S_SELECT, 0, 0, UI_S_TRACK, 0, LACT_ENC, 0, 0u), NO,                                          \
                B(UI_S_ALGO, 0, 0, UI_S_SOUND, 0, LACT_ENC, 2, 0u), NO

#define SLOTS(bot, act) KW(1, bot, act, 0), KW(2, bot, act, 1), KW(3, bot, act, 2), KW(4, bot, act, 3),             \
                        KW(5, bot, act, 4), KW(6, bot, act, 5), KW(7, bot, act, 6), KW(8, bot, act, 7)

static const ui_block lay_tab[LAYER_STATES - 1][UI_BLOCKS] = {
    /* ARP (plan 06-03): white keys 1-8 */
    { KW(1, UI_S_FREEZE, LACT_FREEZE, 0), B(UI_S_W, 2, 0, UI_S_REP, 4, LACT_REPEAT, 0, WK(2)),
      B(UI_S_W, 3, 0, UI_S_REP, 8, LACT_REPEAT, 1, WK(3)), B(UI_S_W, 4, 0, UI_S_REP, 16, LACT_REPEAT, 2, WK(4)),
      B(UI_S_W, 5, 0, UI_S_REP, 32, LACT_REPEAT, 3, WK(5)), B(UI_S_W, 6, 0, UI_S_REP, 64, LACT_REPEAT, 4, WK(6)),
      KW(7, UI_S_REV, LACT_REV, 0), KW(8, UI_S_HALF, LACT_HALF, 0), NO, NO, NO, NO, NO, NO, NO, NO },
    /* SAVE (plan 07-02): the 8 slots */
    { SLOTS(UI_S_LOAD, LACT_LOAD), NO, NO, NO, NO, NO, NO, NO, NO },
    /* SAVE + REC: a copy into a slot */
    { SLOTS(UI_S_COPY, LACT_COPY), NO, NO, NO, NO, NO, NO, NO, NO },
    /* FX (plan 05-05): white key 1 */
    { KW(1, UI_S_HIT, LACT_HIT, 0), NO, NO, NO, NO, NO, NO, NO, NO, NO, NO, NO, NO, NO, NO, NO },
    /* REC in KEYS (plan 07-01): OP1-OP4 mute; the keys play nothing */
    { MUTE4, NO, NO, NO, NO, NO, NO, NO, NO, NO, NO, NO, NO },
    /* REC in STEPS: a step's time lock cleared, OP1-OP4 mute, MONO / the last black key the entry type */
    { B(UI_S_W, 1, 16, UI_S_CLEAR, 0, LACT_CLEAR, 0, W_ALL), NO, NO, NO, MUTE4, TYPES, NO, NO, NO, NO, NO, NO },
    /* SEL in KEYS: OP1-OP4 the focus, no note */
    { NO, NO, NO, NO, FOCUS4, NO, NO, NO, NO, SEL_ENC },
    /* SEL in STEPS: STEPS' keys, as without SEL */
    { B(UI_S_W, 1, 16, UI_S_STEP, 0, LACT_STEP, 0, W_ALL), B(UI_S_OP, 5, 0, UI_S_SCENE_A, 0, LACT_SCENE, 0,
      BK(STEPS_B_OP5)), B(UI_S_OP, 6, 0, UI_S_SCENE_B, 0, LACT_SCENE, 1, BK(STEPS_B_OP6)), NO, FOCUS4, TYPES, NO,
      NO, SEL_ENC },
};

const ui_block *layers_get(enum layer_state s)
{
    return s > LAYER_NONE && s < LAYER_STATES ? lay_tab[s - 1] : 0;
}

static uint32_t blk_keys(const ui_block *b, uint32_t whites_in)
{
    return b->act == LACT_CLEAR || b->act == LACT_STEP ? b->keys & whites_in : b->keys;
}

uint32_t layers_keys(enum layer_state s, uint32_t whites_in)
{
    const ui_block *t = layers_get(s);
    uint32_t m = 0, i;
    for (i = 0; t && i < UI_BLOCKS; i++)
        m |= blk_keys(&t[i], whites_in);
    return m;
}

int layers_find(enum layer_state s, uint32_t k, uint32_t *arg)
{
    const ui_block *t = layers_get(s);
    uint32_t i, j, n;
    if (!t || k >= 32u)
        return -1;
    for (i = 0; i < UI_BLOCKS; i++)
        if (t[i].keys >> k & 1u) {
            for (n = 0, j = 0; j < k; j++)
                n += t[i].keys >> j & 1u;  /* the key's place in the block's keys */
            *arg = t[i].arg + n;
            return (int)i;
        }
    return -1;
}

uint32_t layers_whites(uint32_t first, uint32_t n)
{
    static const uint8_t w[STEPS_PAGE] = STEPS_WHITE_KEYS;
    uint32_t m = 0, i;
    for (i = first; i < first + n && i < STEPS_PAGE; i++)
        m |= 1u << w[i];
    return m;
}

uint16_t layers_hi(enum layer_state s, const layer_now *n)
{
    const ui_block *t = layers_get(s);
    uint16_t hi = 0;
    uint32_t i;
    for (i = 0; t && i < UI_BLOCKS; i++) {
        const ui_block *b = &t[i];
        int on = (b->act == LACT_LOAD && b->arg == n->slot) || (b->act == LACT_FOCUS && b->arg == n->focus) ||
                 (b->act == LACT_MUTE && (n->mutes >> b->arg & 1u)) || (b->act == LACT_TYPE && b->arg == n->type) ||
                 ((b->act == LACT_FREEZE || b->act == LACT_REPEAT || b->act == LACT_REV || b->act == LACT_HALF ||
                   b->act == LACT_HIT || b->act == LACT_COPY) && (b->keys & n->held));
        if (on)
            hi = (uint16_t)(hi | 1u << i);
    }
    return hi;
}

/* the breath: 2 000 - 1 200 cos(2 pi i / 64) ns, rounded (tests/test_ui.c checks it against the formula) */
const uint16_t layers_breath_tab[LAYERS_BREATH_N] = {
    800, 806, 823, 852, 891, 942, 1002, 1072, 1151, 1239, 1333, 1434, 1541, 1652, 1766, 1882,
    2000, 2118, 2234, 2348, 2459, 2566, 2667, 2761, 2849, 2928, 2998, 3058, 3109, 3148, 3177, 3194,
    3200, 3194, 3177, 3148, 3109, 3058, 2998, 2928, 2849, 2761, 2667, 2566, 2459, 2348, 2234, 2118,
    2000, 1882, 1766, 1652, 1541, 1434, 1333, 1239, 1151, 1072, 1002, 942, 891, 852, 823, 806,
};

uint32_t layers_breath(uint32_t ms)
{
    return layers_breath_tab[ms % LAYERS_BREATH_MS * LAYERS_BREATH_N / LAYERS_BREATH_MS];
}

/* ---- help (HOME held) ------------------------------------------------------------------------------------------
 * Row 1: what bands 1-4 of the screen and page show; row 2: the buttons to the screens (HOME: the STAGE's page there,
 * else the STAGE); row 3: FX, SEQ, SAVE, REC; row 4: the three left encoders (the focus TRACK's TIME, PITCH, SIGNAL
 * DEVIATIONS) and GLO, SETUP (plan 07-06: GLO took MASTER's block, MASTER being the panel's volume). SETUP's help: row
 * 1 its own controls (SELECT the row, KNOB 1 and OCT+ change it, OCT- back), row 4 GLO back */
#define H(top, bot) B(top, 0, 0, bot, 0, LACT_NONE, 0, 0u)
#define HB(n, bot) B(UI_S_BANDN, n, 0, bot, 0, LACT_NONE, 0, 0u)
#define ROW_BANDS(a, b, c, d) HB(1, a), HB(2, b), HB(3, c), HB(4, d)
#define ROW_GO(home) H(UI_S_HOME, home), H(UI_S_ENV, UI_S_TIME), H(UI_S_LFO, UI_S_PITCH), H(UI_S_EDIT, UI_S_SOUND)
#define ROW_BTN H(UI_S_FX, UI_S_SIGNAL), H(UI_S_SEQ, UI_S_KEYMODE), H(UI_S_SAVE, UI_S_SAVE), H(UI_S_REC, UI_S_ARM)
#define ROW_ENC H(UI_S_SELECT, UI_S_TIME), H(UI_S_PRESET, UI_S_PITCH), H(UI_S_ALGO, UI_S_SIGNAL),                    \
                H(UI_S_GLO, UI_S_SETUP)
#define ROW_SETUP H(UI_S_SELECT, UI_S_ROW), B(UI_S_KNOB, 1, 0, UI_S_CHANGE, 0, LACT_NONE, 0, 0u),                     \
                  H(UI_S_OCTUP, UI_S_CHANGE), H(UI_S_OCTDN, UI_S_BACK)
#define ROW_ENC_SETUP NO, H(UI_S_PRESET, UI_S_PITCH), H(UI_S_ALGO, UI_S_SIGNAL), H(UI_S_GLO, UI_S_BACK)

static const ui_block help_tab[LAYERS_HELP_SCREENS][2][UI_BLOCKS] = {
    { { ROW_BANDS(UI_S_KIT, UI_S_FM, UI_S_CLOUD, UI_S_TAPE), ROW_GO(UI_S_PAGE), ROW_BTN, ROW_ENC },
      { ROW_BANDS(UI_S_KIT, UI_S_FM, UI_S_CLOUD, UI_S_TAPE), ROW_GO(UI_S_PAGE), ROW_BTN, ROW_ENC } },
    { { ROW_BANDS(UI_S_LANE, UI_S_LANE, UI_S_LANE, UI_S_LANE), ROW_GO(UI_S_STAGE), ROW_BTN, ROW_ENC },
      { ROW_BANDS(UI_S_RICO, UI_S_RICO, UI_S_LANE, UI_S_VEL), ROW_GO(UI_S_STAGE), ROW_BTN, ROW_ENC } },
    { { ROW_BANDS(UI_S_TUNING, UI_S_PITCH, UI_S_DRIFT, UI_S_MOD), ROW_GO(UI_S_STAGE), ROW_BTN, ROW_ENC },
      { ROW_BANDS(UI_S_DRIFT, UI_S_DRIFT, UI_S_PITCH, UI_S_DRIFT), ROW_GO(UI_S_STAGE), ROW_BTN, ROW_ENC } },
    { { ROW_BANDS(UI_S_FIGURE, UI_S_FIGURE, UI_S_VALUES, UI_S_VALUES), ROW_GO(UI_S_STAGE), ROW_BTN, ROW_ENC },
      { ROW_BANDS(UI_S_ENV, UI_S_ENV, UI_S_VALUES, UI_S_VALUES), ROW_GO(UI_S_STAGE), ROW_BTN, ROW_ENC } },
    { { ROW_BANDS(UI_S_WEAR, UI_S_WEAR, UI_S_PUMP, UI_S_VALUES), ROW_GO(UI_S_STAGE), ROW_BTN, ROW_ENC },
      { ROW_BANDS(UI_S_PUMP, UI_S_PUMP, UI_S_PUMP, UI_S_VALUES), ROW_GO(UI_S_STAGE), ROW_BTN, ROW_ENC } },
    { { ROW_SETUP, ROW_GO(UI_S_STAGE), ROW_BTN, ROW_ENC_SETUP },      /* SETUP (plan 07-06): one page */
      { ROW_SETUP, ROW_GO(UI_S_STAGE), ROW_BTN, ROW_ENC_SETUP } },
};

const ui_block *layers_help(uint32_t screen, uint32_t page)
{
    return help_tab[screen < LAYERS_HELP_SCREENS ? screen : 0u][page == 2u ? 1 : 0];
}
