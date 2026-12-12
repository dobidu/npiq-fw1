/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE fixture scenes (ui_fixtures.h): plain view models, no core/, no libc header. The app
 * (app/npiq) boots on scene 0, so the simulator's screen can be compared with host/ui_render's. */
#include "ui_fixtures.h"

#include "../ui/draw.h"
#include "../ui/strings.h"

const char *const ui_fixture_name[UI_FIXTURES] = { "basic", "drag20", "states", "editing", "rec" };

static void add(ui_lane *l, int step, int dev10, int state)
{
    ui_note *n;
    if (l->n >= UI_NOTES_MAX)
        return;
    n = &l->note[l->n++];
    n->step = (uint8_t)step;
    n->dev10 = (int16_t)dev10;
    n->state = (uint8_t)state;
    n->halo = 0;
    n->rico = 0;
}

static void base(ui_stage *m)
{
    static const ui_stage zero;
    int s;
    *m = zero;
    m->focus = UI_TRK_KIT;
    m->lens = UI_LENS_25;
    m->step_ms10 = 1271;   /* a 16th at 118 bpm: 60000 / 118 / 4 = 127.1 ms */
    m->knob_label[0] = UI_S_DRAG;
    m->knob_label[1] = UI_S_JITTER;
    m->knob_label[2] = UI_S_LENGTH;
    m->knob_label[3] = UI_S_DIV;
    m->edit = -1;
    m->bpm = 118;
    m->play = 1;
    m->clock = UI_CLOCK_USB;
    m->clock_locked = 1;
    /* a plain pattern, on the GRID: kick on beats, snare on 5 and 13, FM and CLOUD sparse, TAPE slices */
    for (s = 0; s < 16; s += 4)
        add(&m->lane[UI_TRK_KIT], s, 0, UI_DOT_FULL);
    add(&m->lane[UI_TRK_KIT], 4 + 2, 0, UI_DOT_HALF);
    add(&m->lane[UI_TRK_FM], 0, 0, UI_DOT_FULL);
    add(&m->lane[UI_TRK_FM], 3, 0, UI_DOT_FULL);
    add(&m->lane[UI_TRK_FM], 7, 0, UI_DOT_FULL);
    add(&m->lane[UI_TRK_FM], 10, 0, UI_DOT_FULL);
    add(&m->lane[UI_TRK_CLOUD], 2, 0, UI_DOT_FULL);
    add(&m->lane[UI_TRK_CLOUD], 9, 0, UI_DOT_FULL);
    for (s = 0; s < 16; s += 2)
        add(&m->lane[UI_TRK_TAPE], s, 0, UI_DOT_FULL);
}

int ui_fixture(int i, ui_stage *m)
{
    ui_lane *kit = &m->lane[UI_TRK_KIT];
    base(m);
    switch (i) {
    case 0:   /* basic: everything on the GRID */
        return 0;
    case 1:   /* drag20 (AC-13): the snare DRAG +20 ms on step 5, kick on step 1 on the line, LENS +-25 ms */
        kit->n = 0;
        add(kit, 0, 0, UI_DOT_FULL);     /* kick */
        add(kit, 4, 200, UI_DOT_FULL);   /* snare, +20.0 ms */
        add(kit, 8, 0, UI_DOT_FULL);
        add(kit, 12, 200, UI_DOT_FULL);
        add(&m->lane[UI_TRK_FM], 5, -80, UI_DOT_FULL);   /* out of focus: dimmed, same LENS, no wire */
        return 0;
    case 2:   /* states (AC-18): full, half, hollow, mute on steps 1, 5, 9, 13; JITTER halo and RICOCHET too */
        kit->n = 0;
        add(kit, 0, 0, UI_DOT_FULL);
        add(kit, 4, 0, UI_DOT_HALF);
        add(kit, 8, 0, UI_DOT_HOLLOW);
        add(kit, 12, 0, UI_DOT_MUTE);
        add(&m->lane[UI_TRK_FM], 14, -60, UI_DOT_FULL);
        m->lane[UI_TRK_FM].note[m->lane[UI_TRK_FM].n - 1].halo = 4;
        add(&m->lane[UI_TRK_CLOUD], 12, 0, UI_DOT_FULL);
        m->lane[UI_TRK_CLOUD].note[m->lane[UI_TRK_CLOUD].n - 1].rico = 4;
        m->scene_b = 1;
        m->mute_mask = 1u << UI_TRK_CLOUD;
        return 0;
    case 3:   /* editing (AC-14): KNOB 1 turning, DRAG shown as +20 ms in big digits */
        kit->n = 0;
        add(kit, 0, 0, UI_DOT_FULL);
        add(kit, 4, 200, UI_DOT_FULL);
        m->edit = 0;
        m->edit_value = 20;
        m->edit_unit = UI_S_MS;
        m->clock = UI_CLOCK_INT;
        return 0;
    case 4:   /* rec: recording and a step lock on, the only scene allowed to show red */
        m->rec = 1;
        m->step_lock = 1;
        m->tape_rec = 1;
        m->batt_low = 1;
        m->focus = UI_TRK_TAPE;
        m->lens = UI_LENS_HALF_STEP;
        m->clock = UI_CLOCK_TRS;
        m->clock_locked = 0;
        return 0;
    default:
        return -1;
    }
}

int ui_fixture_find(const char *name)
{
    int i, k;
    for (i = 0; i < UI_FIXTURES; i++) {
        for (k = 0; name[k] && name[k] == ui_fixture_name[i][k]; k++)
            ;
        if (name[k] == ui_fixture_name[i][k])
            return i;
    }
    return -1;
}
