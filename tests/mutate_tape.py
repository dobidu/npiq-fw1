#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of the TAPE (plan 06-01, AC-1 .. AC-5): the attach and its checks, the arm and the panic, the
# first pass (its start, its end, its cap, its cut), the record (dub forced 0 on a first pass, the clamp, the tap, the
# ramps, NaN), the read (the wrap, the taps, D, the zone, the windows, the crossfade, the overrun), the reverse, the
# glide, the erase, the empty skip and the quiet state, the loop word (seq), the TAPE slot's setter, the engine's
# wiring (the order after WEAR, the duck, the amount, the panic, the mix skip); the slices (plan 06-02: the start, the
# reverse end, note mod 8, the landing and the odd last frame, the last wins, the track filter, the hold in a
# crossfade, the loop start's sample, under the write head, the skips, the velocity gain, the engine's events and keys,
# the TAPE demo's empty TRACK 4); the glitch (plan 06-03: the window, the wrap, the release, the flow head, half and
# reverse, the press count, the skips, G1-G5, the UI word). Each mutant is written into its file;
# then tests/test_tape.c and host/render.c are built with gcc. The mutant is caught if the test fails, or if the TAPE
# golden's render (npiq_render --tape-demo, at the default block and at --block 7) differs from
# tests/golden/tape_beat.sha256, or if the KIT golden's (the demo beat with an empty TAPE attached) differs. A pattern
# that no longer applies, or a mutant that does not build, is an error of this script, never a pass. The originals are
# always restored (and touched, so make rebuilds). Never run while building: it rewrites core/ files. Run from
# anywhere: python3 tests/mutate_tape.py (MUT_ONLY="a,b" runs only the mutants whose names contain a or b).
#
# Not a mutant, with the reason (equivalent): a first pass playing slices. A first pass runs only with len 0 (it starts
# from WAIT, which only an empty TAPE takes), so "len 0" already skips its events (plan 06-02; the term was removed).
# Not a mutant, with the reason (equivalent): npiq_pattern_tape_clear keeping the steps' flags. An off step's flags
# never play, and a step turned on in STEPS gets flags 0 (app/npiq/steps.c); kept for a clean pattern.
# Not a mutant, with the reason (equivalent): erase keeping the zone's runs. An erase is taken only after the fade;
# the next write is a first pass at a loop start, and the next read comes after it, >= NPIQ_TAPE_MIN_LEN (512) half-rate
# samples later, when every run from before the erase has aged past NPIQ_TAPE_G (135): none is live.
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
T = os.path.join(ROOT, "core/tape/tape.c")
E = os.path.join(ROOT, "core/engine.c")
Q = os.path.join(ROOT, "core/seq/seq.c")
X = os.path.join(ROOT, "core/mix/mix.c")
D = os.path.join(ROOT, "core/seq/demo.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c",
        "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c", "core/voice/kit.c", "core/voice/fm.c",
        "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c",
        "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c", "core/voice/cloud_patches.c",
        "core/tape/tape.c"]
# (name, text, mutant, file)
M = [
    # the punch (plan 06-06, R4)
    ("punch: no fade (pw always 1)", "            if (pw == 1.0f)                /* steady", "            if (1)                /* steady", T),
    ("punch: fade of 8, not 32", "    t->pw_step = (tgt - p0) * NPIQ_TAPE_RAMP_INV;\n    t->pw_left = NPIQ_TAPE_RAMP;",
     "    t->pw_step = (tgt - p0) * 0.125f;\n    t->pw_left = 8u;", T),
    ("punch: no tail at the disarm", "        t->tail = NPIQ_TAPE_RAMP;", "        t->tail = 0u;", T),
    ("punch: decimator not primed (rests disarmed)", "    if (!t->playing) {                     /* no write can come",
     "    if (!t->playing || (!t->armed && t->rec == NPIQ_TAPE_IDLE && !t->pw_l0)) {   /* no write can come", T),
    ("punch: pw not reset at an erase", "    tape_pw_reset(t);                      /* a tail's pw 0", "    /* a tail's pw 0", T),
    ("punch: a tail after a stop", "was == NPIQ_TAPE_DUB && wasp && t->rec", "was == NPIQ_TAPE_DUB && t->rec", T),
    ("punch: a re-arm in the tail from 0", "tape_pw_to(t, t->tail ? tape_pw(t, t->pw_left) : 0.0f, 1.0f);",
     "tape_pw_to(t, 0.0f, 1.0f);", T),
    ("punch: rec ignores the chunk's start", "    pl = t->pw_l0;", "    pl = 0u;", T),
    ("punch: the seam ignores pw", "keep = pw == 1.0f ? t->dub_tgt : 1.0f + pw * (t->dub_tgt - 1.0f);",
     "keep = t->dub_tgt; (void)pw;", T),
    # the attach
    ("decimator never flushed (subnormals)", "        if (t->dec.s[i] < TAPE_FLOOR && t->dec.s[i] > -TAPE_FLOOR)",
     "        if (0)", T),
    ("attach takes a short line", "    if (!line || n < NPIQ_TAPE_LEN)", "    if (!line)", T),
    ("attach leaves the line dirty", "            l[i] = 0;\n    }", "            (void)l;\n    }", T),
    # the arm and the panic
    ("a panic does not disarm (begin)", "    armed = t->rec_req != 0u && !panicked;", "    armed = t->rec_req != 0u;", T),
    ("a panic does not disarm (engine)", "        e->tape->rec_req = 0u;             /* a panic disarms",
     "        (void)0;             /* a panic disarms", E),
    ("arm never taken (IDLE kept)", "    else if (t->rec == NPIQ_TAPE_IDLE)\n        t->rec = t->len ? NPIQ_TAPE_DUB : NPIQ_TAPE_WAIT;",
     "    else if (0)\n        t->rec = t->len ? NPIQ_TAPE_DUB : NPIQ_TAPE_WAIT;", T),
    # the first pass
    ("first pass starts without the loop start", "        if (t->lpend || (loop < m && i >= loop)) {",
     "        if (t->rec == NPIQ_TAPE_WAIT || t->lpend || (loop < m && i >= loop)) {", T),
    ("first pass never begins", "    if (t->rec == NPIQ_TAPE_WAIT) {        /* the first pass begins */",
     "    if (0) {        /* the first pass begins */", T),
    ("first pass one sample short", "        tape_first_end(t);\n        t->w = 0;\n        t->over = 0;\n        if (!t->len)",
     "        t->w = t->w ? t->w - 1u : 0u;\n        tape_first_end(t);\n        t->w = 0;\n        t->over = 0;\n        if (!t->len)", T),
    ("MIN_LEN ignored", "    t->len = t->w >= NPIQ_TAPE_MIN_LEN ? t->w : 0u;", "    t->len = t->w;", T),
    ("first pass cap one short", "                if (t->w < NPIQ_TAPE_LEN) {", "                if (t->w < NPIQ_TAPE_LEN - 1u) {", T),
    ("first pass cut: not silent until the restart", "        t->over = NPIQ_TAPE_XF;             /* silent until",
     "        t->over = 0u;             /* silent until", T),
    ("first pass cut: nothing kept", "    if (t->rec == NPIQ_TAPE_FIRST && (!armed || !playing)) {",
     "    if (0) {", T),
    # the record
    ("dub not forced 0 on a first pass", "            float dub = (wp & NPIQ_TAPE_W1) ? 0.0f : t->dub;",
     "            float dub = t->dub;", T),
    ("dub forced 0 always", "            float dub = (wp & NPIQ_TAPE_W1) ? 0.0f : t->dub;",
     "            float dub = 0.0f * t->dub;", T),
    ("clamp too high (int16 wraps)", "            if (s > 32767.0f) {", "            if (s > 40000.0f) {", T),
    ("negative clamp not counted", "                s = -32767.0f;\n                t->clamps = t->clamps + 1u;",
     "                s = -32767.0f;", T),
    ("rounded, not truncated", "            L[pos] = (int16_t)(int32_t)s;", "            L[pos] = (int16_t)(int32_t)(s + (s < 0.0f ? -0.5f : 0.5f));", T),
    ("tap: left channel only", "st == 2u ? (mix[2u * i] + mix[2u * i + 1u]) * 0.5f", "st == 2u ? mix[2u * i]", T),
    ("tap: NaN passes", "    if (!(x == x))\n        return 0.0f;", "    if (0)\n        return 0.0f;", T),
    ("tap: no limit at BIG", "    return x > NPIQ_TAPE_BIG ? NPIQ_TAPE_BIG : (x < -NPIQ_TAPE_BIG ? -NPIQ_TAPE_BIG : x);",
     "    return x;", T),
    ("dub jumps (no ramp)", "    t->dub = t->dub_tgt - t->dub_step * (float)t->r_left;", "    t->dub = t->dub_tgt;", T),
    ("input jumps (no ramp)", "    t->inp = t->inp_tgt - t->inp_step * (float)t->r_left;", "    t->inp = t->inp_tgt;", T),
    ("ramps frozen while stopped", "        tape_ramp(t, nh);\n        return;", "        return;", T),
    ("write plan off by one", "        wp = k < nplan ? t->wplan[k] : NPIQ_TAPE_NOW;",
     "        wp = k + 1u < nplan ? t->wplan[k + 1u] : NPIQ_TAPE_NOW;", T),
    # the read
    ("wrap: below 0 sticks at 0", "    if (i < 0)\n        i += (int32_t)len;", "    if (i < 0)\n        i = 0;", T),
    ("wrap: past len sticks", "    else if (i >= (int32_t)len)\n        i -= (int32_t)len;",
     "    else if (i >= (int32_t)len)\n        i = (int32_t)len - 1;", T),
    ("first tap not wrapped", "uint32_t a = i == 0u ? len - 1u : i - 1u,", "uint32_t a = i == 0u ? 0u : i - 1u,", T),
    ("head one sample late", "        h->i = NPIQ_TAPE_HEAD;", "        h->i = NPIQ_TAPE_HEAD + 1u;", T),
    ("head at D's fraction (the read a low-pass)", "        h->i = NPIQ_TAPE_HEAD;\n        h->f = 0.0f;",
     "        h->i = NPIQ_TAPE_HEAD - 1u;\n        h->f = 0.518f;", T),
    ("zone not zeroed", "            if (tape_inzone(t, hb))\n                v = 0.0f;\n            if (gate)",
     "            if (0)\n                v = 0.0f;\n            if (gate)", T),
    ("zone: the older run forgotten", "    return tape_inrun(t, &t->z[0], hb) | tape_inrun(t, &t->z[1], hb);",
     "    return tape_inrun(t, &t->z[0], hb);", T),
    ("gap window off", "    return back < NPIQ_TAPE_GAP_W ? (float)back * (1.0f / (float)NPIQ_TAPE_GAP_W) : 1.0f;",
     "    return 1.0f;", T),
    ("ahead window off", "        if (writing && t->s != 1.0f && wb > 0.0f) {", "        if (0) {", T),
    ("seam window off", "    if (t->seam > 0.0f) {", "    if (0) {", T),
    ("seam always continuous", "!(wp & NPIQ_TAPE_W1) ? t->seam * keep", "!(wp & NPIQ_TAPE_W1) ? 0.0f", T),
    ("seam's step not scaled by dub (kept whole)", "!(wp & NPIQ_TAPE_W1) ? t->seam * keep",
     "!(wp & NPIQ_TAPE_W1) ? t->seam", T),
    ("gain jumps (no slew)", "        if (t->g < tgt) {\n            t->g += NPIQ_TAPE_XF_INV;",
     "        if (t->g < tgt) {\n            t->g = tgt;", T),
    ("overrun never fades", "                } else if (t->over < NPIQ_TAPE_XF) {\n                    t->over++;",
     "                } else if (0) {\n                    t->over++;", T),
    # the crossfade
    ("restart without a crossfade", "            t->old = t->rd;\n            t->ok = 1.0f;\n            t->xf = NPIQ_TAPE_XF;\n        }\n        t->rd = h;\n    }\n    tape_sg_to(t, 1.0f);",
     "            t->old = t->rd;\n            t->ok = 1.0f;\n            t->xf = 0u;\n        }\n        t->rd = h;\n    }\n    tape_sg_to(t, 1.0f);", T),
    ("crossfade backwards", "                v = v * (1.0f - a) + vo * a;", "                v = v * a + vo * (1.0f - a);", T),
    ("old head frozen", "                tape_move(&t->old, t->s * t->ok, t->len);", "                (void)0;", T),
    # the reverse and the glide
    ("reverse ignored", "    if (c->rev)\n        tgt = -tgt;", "    if (0)\n        tgt = -tgt;", T),
    ("reverse starts at D", "    if (t->s_tgt < 0.0f) {\n        h->i = t->len - 1u;", "    if (0) {\n        h->i = t->len - 1u;", T),
    ("speed jumps (no glide)", "            t->s = t->s_tgt - t->s_step * (float)t->s_left;\n        }\n        /* the write head",
     "            t->s = t->s_tgt;\n        }\n        /* the write head", T),
    ("speed limit at 400 %", "v > NPIQ_TAPE_SPEED_MAX ? NPIQ_TAPE_SPEED_MAX : v", "v > 400u ? 400u : v", T),
    ("skip: glide frozen", "            t->s_left = t->s_left > nh ? t->s_left - nh : 0u;", "            t->s_left = t->s_left;", T),
    # the erase
    ("erase never taken", "    if (t->erase_req != t->erase_ack) {", "    if (0) {", T),
    ("erase without the fade (begin)", "    if (t->erase && t->g == 0.0f && t->xf == 0u)\n        tape_erase_now(t);\n    {   /* a live key",
     "    if (t->erase)\n        tape_erase_now(t);\n    {   /* a live key", T),
    ("erase keeps the length", "    t->len = 0;\n    t->w = 0;\n    t->over = 0;\n    t->rec = t->armed",
     "    t->w = 0;\n    t->over = 0;\n    t->rec = t->armed", T),
    # the skip and the quiet state
    ("skip while playing", "        (!t->playing || (t->len == 0u", "        (1 || (t->len == 0u", T),
    ("skip in WAIT ignores the loop start", "(t->rec == NPIQ_TAPE_WAIT && loop >= m)", "(t->rec == NPIQ_TAPE_WAIT)", T),
    ("never skipped", "    if (t->quiet && t->g == 0.0f && t->xf == 0u && !t->lpend &&",
     "    if (0 && t->quiet && t->g == 0.0f && t->xf == 0u && !t->lpend &&", T),
    ("never quiet", "        } else if (!t->quiet && ++t->zq >= TAPE_ZQ) {", "        } else if (0) {", T),
    ("loop start on the last odd frame lost", "    if (loop < m)                          /* on the chunk's last",
     "    if (0)                          /* on the chunk's last", T),
    # the loop word (seq)
    ("loop word on every step", "        if (t == NPIQ_TRACK_TAPE && pos == 0u)       /* TRACK 4's loop start",
     "        if (t == NPIQ_TRACK_TAPE)       /* TRACK 4's loop start", Q),
    ("loop word from TRACK 1", "        if (t == NPIQ_TRACK_TAPE && pos == 0u)       /* TRACK 4's loop start",
     "        if (t == 0u && pos == 0u)       /* TRACK 4's loop start", Q),
    ("loop word: absolute, not the offset", "s->tape_loop - start : NPIQ_SEQ_NO_LOOP;", "s->tape_loop : NPIQ_SEQ_NO_LOOP;", Q),
    ("loop word: taken a sub-chunk late", "s->tape_due - now < m) {", "s->tape_due - now < m && s->tape_due != now) {", Q),
    ("loop word: stop keeps a due start", "    s->tape_flags = 0;\n    s->tape_loop = NPIQ_SEQ_NO_LOOP;",
     "    s->tape_loop = NPIQ_SEQ_NO_LOOP;", Q),
    ("loop word: the HIT never cleared", "    s->tape_flags = (uint8_t)(s->tape_flags & ~NPIQ_SEQ_TAPE_HIT);", "", Q),
    # the slot's setter and the pitch setter's refusal
    ("setter: speed clamp at 300", "lim_u(speed, NPIQ_TAPE_SPEED_MIN, NPIQ_TAPE_SPEED_MAX, &n)", "lim_u(speed, NPIQ_TAPE_SPEED_MIN, 300u, &n)", Q),
    ("setter: input stored, not its complement", "    d->input_off = (uint8_t)(100u - lim_u(input, 0u, 100u, &n));",
     "    d->input_off = (uint8_t)lim_u(input, 0u, 100u, &n);", Q),
    ("pitch_set writes TRACK 4's slot", "    if (track >= NPIQ_TRACKS || track == NPIQ_TRACK_TAPE)", "    if (track >= NPIQ_TRACKS)", Q),
    # the engine's wiring
    ("record before WEAR", "    npiq_wear_run(&e->wear, mix, m);\n    if (src)\n        NPIQ_FAR(npiq_tape_rec_src)(e->tape, mix, m);\n    else if (e->tape)\n        NPIQ_FAR(npiq_tape_rec)(e->tape, mix, m);",
     "    if (src)\n        NPIQ_FAR(npiq_tape_rec_src)(e->tape, mix, m);\n    else if (e->tape)\n        NPIQ_FAR(npiq_tape_rec)(e->tape, mix, m);\n    npiq_wear_run(&e->wear, mix, m);", E),
    ("record after the limiter", "    else if (e->tape)\n        NPIQ_FAR(npiq_tape_rec)(e->tape, mix, m);\n    if (e->tape && e->tape->ext)           /* the next chunk's frames of the outside block */\n        e->tape->ext += 2u * m;\n    npiq_limit(&e->lim, mix, m);",
     "    else if (e->tape)\n        (void)0;\n    if (e->tape && e->tape->ext)\n        e->tape->ext += 2u * m;\n    npiq_limit(&e->lim, mix, m);\n    if (e->tape && !src)\n        NPIQ_FAR(npiq_tape_rec)(e->tape, mix, m);", E),
    ("TAPE not ducked", "        if (duck & (1u << NPIQ_TRACK_TAPE))\n            npiq_pump_duck(&e->pump, pm, e->tape->out, m, 0u, NPIQ_TRACK_TAPE);\n", "", E),
    ("TAPE's amount from the CLOUD", "    a[3] = e->signal_in[NPIQ_TRACK_TAPE].pump;", "    a[3] = e->signal_in[2].pump;", E),
    ("no mix skip (the TAPE's ramps stall)", "        npiq_mix_skip(&e->mixch[NPIQ_TRACK_TAPE], m);", "        (void)0;", E),
    ("mix skip one sample long", "    c->left = c->left > m ? c->left - m + 1u : 1u;", "    c->left = c->left > m ? c->left - m + 2u : 1u;", X),
    ("loop word not passed", "        loop = e->seq.tape_loop;", "        loop = NPIQ_SEQ_NO_LOOP;", E),
    # the slices (plan 06-02, 06-02-AUDIT.md A1-A7)
    ("slice start one late", "        h.i = (k * len) >> 3;", "        h.i = ((k * len) >> 3) + 1u;", T),
    ("reversed slice: not its last sample", "        h.i = (((k + 1u) * len) >> 3) - 1u;",
     "        h.i = (((k + 1u) * len) >> 3) - 2u;", T),
    ("note mod 4, not 8", "(uint32_t)(ev[k].note & (NPIQ_TAPE_SLICES - 1u))", "(uint32_t)(ev[k].note & 3u)", T),
    ("an event a sample late (offset < upto)", "    for (; k < ne && ev[k].offset <= upto; k++)",
     "    for (; k < ne && ev[k].offset < upto; k++)", T),
    ("the odd last frame dropped (A1)", "        uint32_t d = tape_due(ev, ne, &e, m);\n        if (d != NPIQ_TAPE_NO_EV) {\n            if (t->xf != 0u && !t->gon)",
     "        uint32_t d = NPIQ_TAPE_NO_EV;\n        if (d != NPIQ_TAPE_NO_EV) {\n            if (t->xf != 0u && !t->gon)", T),
    ("the first event on a sample wins", "        if (ev[k].track == NPIQ_TRACK_TAPE)\n            got =",
     "        if (ev[k].track == NPIQ_TRACK_TAPE && got == NPIQ_TAPE_NO_EV)\n            got =", T),
    ("the track filter takes FM too", "        if (ev[k].track == NPIQ_TRACK_TAPE)\n            got =",
     "        if (ev[k].track != NPIQ_TRACK_KIT)\n            got =", T),
    ("a jump during a crossfade, not held (A2)",
     "            if (t->held != NPIQ_TAPE_NO_EV && (t->xf == 0u || t->xf == NPIQ_TAPE_XF || t->gon)) {",
     "            if (t->held != NPIQ_TAPE_NO_EV) {", T),
    ("the loop start's sample: the event waits (two jumps)",
     "            if (t->held != NPIQ_TAPE_NO_EV && (t->xf == 0u || t->xf == NPIQ_TAPE_XF || t->gon)) {",
     "            if (t->held != NPIQ_TAPE_NO_EV && (t->xf == 0u || t->gon)) {", T),
    ("under the write head: not moved (A3)", "            if (b < NPIQ_TAPE_UNDER || b + NPIQ_TAPE_HEAD > len) {",
     "            if (0) {", T),
    ("under the write head: the zone only", "            if (b < NPIQ_TAPE_UNDER || b + NPIQ_TAPE_HEAD > len) {",
     "            if (b < NPIQ_TAPE_G || b + NPIQ_TAPE_HEAD > len) {", T),
    ("under the write head: moved to it, not HEAD ahead", "                h.i = t->w + NPIQ_TAPE_HEAD;\n",
     "                h.i = t->w;\n", T),
    ("a stopped TAPE plays slices (A4)", "    return !t->playing || t->len == 0u || t->erase;",
     "    return t->len == 0u || t->erase;", T),
    ("an erasing TAPE plays slices (A4)", "    return !t->playing || t->len == 0u || t->erase;",
     "    return !t->playing || t->len == 0u;", T),
    ("the quiet return counts no skip (A4)", "            if (ev[e].track == NPIQ_TRACK_TAPE)\n                t->slice_skips",
     "            if (0)\n                t->slice_skips", T),
    ("the velocity over 128 (A6)", "    tape_sg_to(t, (float)vel * (1.0f / 127.0f));", "    tape_sg_to(t, (float)vel * (1.0f / 128.0f));", T),
    ("the slice gain never lands exactly (A6)", "            t->sg = t->sg_left ? t->sg + t->sg_step : t->sg_tgt;",
     "            t->sg = t->sg + t->sg_step;", T),
    ("the slice gain not in the output", "        u = t->g * t->sg * v;", "        u = t->g * v;", T),
    ("the loop start keeps the velocity", "    tape_sg_to(t, 1.0f);                   /* a slice's velocity",
     "    (void)0;                   /* a slice's velocity", T),
    ("an erase keeps the slice gain", "    t->held = NPIQ_TAPE_NO_EV;\n    tape_sg_reset(t);\n    tape_pw_reset(t);", "    t->held = NPIQ_TAPE_NO_EV;\n    tape_pw_reset(t);", T),
    ("the engine passes no events", "NPIQ_FAR(npiq_tape_play)(e->tape, m, loop, e->ev, ne)",
     "NPIQ_FAR(npiq_tape_play)(e->tape, m, loop, e->ev, 0u)", E),
    ("a live TAPE key dropped", "    if (n->track == NPIQ_TRACK_TAPE && n->vel != 0u && e->tape) {",
     "    if (0) {", E),
    ("a TAPE key-up plays", "    if (n->track == NPIQ_TRACK_TAPE && n->vel != 0u && e->tape) {",
     "    if (n->track == NPIQ_TRACK_TAPE && e->tape) {", E),
    ("a key from TRACK 3 plays", "    if (n->track == NPIQ_TRACK_TAPE && n->vel != 0u && e->tape) {",
     "    if (n->track == NPIQ_TRACK_CLOUD && n->vel != 0u && e->tape) {", E),
    ("a key's slice unmasked", "                           (uint32_t)(n->note & (NPIQ_TAPE_SLICES - 1u));",
     "                           (uint32_t)n->note;", E),
    ("a key's velocity unclamped", "(uint32_t)(n->vel > 127u ? 127u : n->vel) << 8 |", "(uint32_t)n->vel << 8 |", E),
    ("a key taken every call", "            t->key_ack = k >> 16;\n", "", T),
    ("a panic keeps a key", "            if (!panicked) {\n                if (t->xf != 0u && !t->gon && t->playing",
     "            if (1) {\n                if (t->xf != 0u && !t->gon && t->playing", T),
    ("a key held during a crossfade not counted late", "                    t->slice_late = t->slice_late + 1u;\n                t->held = k & 0xFFFFu;",
     "                    (void)0;\n                t->held = k & 0xFFFFu;", T),
    ("the TAPE demo keeps TRACK 4's steps", "    npiq_pattern_tape_clear(p);            /* no slices",
     "    (void)p;            /* no slices", D),
    # the glitch (plan 06-03, 06-03-AUDIT G1-G6)
    ("glitch window one late", "            else\n                t->gws = h.i;", "            else\n                t->gws = h.i + 1u;", T),
    ("glitch window not below the start reversed", "            if (t->s * k < 0.0f)           /* backward",
     "            if (0)           /* backward", T),
    ("freeze window halved", "            n = mode == NPIQ_GLITCH_FREEZE ? NPIQ_TAPE_FREEZE : NPIQ_GLITCH_WIN(w);",
     "            n = mode == NPIQ_GLITCH_FREEZE ? NPIQ_TAPE_FREEZE / 2u : NPIQ_GLITCH_WIN(w);", T),
    ("repeat window not clamped up", "            n = n < NPIQ_GLITCH_MIN ? NPIQ_GLITCH_MIN : n;", "            (void)0;", T),
    ("the wrap not crossfaded", "            t->ok = t->gk;\n            t->xf = NPIQ_TAPE_XF;\n        }\n        t->rd = h;\n        t->glitch_wraps",
     "            t->ok = t->gk;\n        }\n        t->rd = h;\n        t->glitch_wraps", T),
    ("release stays where the gesture stopped", "    t->rd = t->fl;\n    t->gon = 0;", "    t->gon = 0;", T),
    ("the flow head stops during a gesture", "    tape_move(&t->fl, t->s, t->len);\n    if (t->gn", "    if (t->gn", T),
    ("half speed's factor x 1/127", "        k = 1.0f - (float)p * (1.0f / 254.0f);", "        k = 1.0f - (float)p * (1.0f / 127.0f);", T),
    ("reverse keeps the direction", "    if (w & NPIQ_GLITCH_REV)\n        k = -k;", "    if (w & NPIQ_GLITCH_REV)\n        k = k;", T),
    ("the press count ignored", "    if (prev != NPIQ_TAPE_NO_EV && NPIQ_GLITCH_COUNT(w) == NPIQ_GLITCH_COUNT(prev) &&",
     "    if (prev != NPIQ_TAPE_NO_EV &&", T),
    ("a glitch skip not counted", "                        t->glitch_skips = t->glitch_skips + 1u;", "                        (void)0;", T),
    ("a panic's press taken again (G4)", "            t->gdead = 1;", "            t->gdead = 0;", T),
    ("a stop does not end the gesture (G4)", "    if (!t->playing || panicked || t->erase) {\n        if (t->gon) {",
     "    if (panicked || t->erase) {\n        if (t->gon) {", T),
    ("the gesture's level not set (G1)", "    tape_sg_to(t, mode ? (float)p * (1.0f / 127.0f) : 1.0f);", "    (void)p;", T),
    ("a slice in a gesture sets the sounding gain (G1)", "        t->sg_flow = (float)vel * (1.0f / 127.0f);\n    } else {",
     "        tape_sg_to(t, (float)vel * (1.0f / 127.0f));\n    } else {", T),
    ("release keeps the gesture's level (G1)", "    t->glitch_mode = 0;\n    tape_sg_to(t, t->sg_flow);", "    t->glitch_mode = 0;", T),
    ("a loop start in a gesture jumps the sounding head (G2)",
     "    if (t->gon) {                          /* a gesture sounds: the flow head moves, silently (plan 06-03 G2) */",
     "    if (0) {                          /* a gesture sounds: the flow head moves, silently (plan 06-03 G2) */", T),
    ("a slice in a gesture jumps the sounding head (G2)",
     "    if (t->gon) {                          /* a gesture sounds: the flow head moves, silently (plan 06-03 G1, G2) */",
     "    if (0) {                          /* a gesture sounds: the flow head moves, silently (plan 06-03 G1, G2) */", T),
    ("the zone and window on the flow head (G3)", "            v = tape_read(t, &t->rd, &hb);",
     "            v = tape_read(t, &t->rd, &hb);\n            if (t->gon)\n                (void)tape_read(t, &t->fl, &hb);", T),
    ("the glitch head ignores the TAPE's speed (G5)", "tape_move(&t->rd, t->s * t->gk, t->len);",
     "tape_move(&t->rd, t->gk, t->len);", T),
    ("the old head at the flow's speed (G5)", "tape_move(&t->old, t->s * t->ok, t->len);", "tape_move(&t->old, t->s, t->len);", T),
    ("a gesture taken during a crossfade", "        if (t->gpend != NPIQ_TAPE_NO_EV && t->xf == 0u) {",
     "        if (t->gpend != NPIQ_TAPE_NO_EV) {", T),
    ("npiq_glitch_push writes nothing", "        e->tape->glitch_req = word;", "        (void)word;", E),
]


def golden(name):
    return open(os.path.join(ROOT, "tests/golden/" + name)).read()[:64]


def render(args):
    r = subprocess.run([S + "/r"] + args + ["--out", S + "/p.wav"], cwd=ROOT, capture_output=True, text=True,
                       timeout=300)
    return hashlib.sha256(open(S + "/p.wav", "rb").read()).hexdigest() if r.returncode == 0 else "none"


def run(binary):
    try:
        t = subprocess.run([binary], cwd=ROOT, capture_output=True, text=True, timeout=900)
        return t.returncode, t.stdout
    except subprocess.TimeoutExpired:
        return 1, "FAIL test_timeout"


TA = ["--instrument", "--tape-demo", "--seconds", "10"]
KIT = ["--instrument", "--seconds", "10"]
ONLY = [w for w in os.environ.get("MUT_ONLY", "").split(",") if w]
if ONLY:
    M = [m for m in M if any(w in m[0] for w in ONLY)]
files = sorted({m[3] for m in M})
origs = {f: open(f).read() for f in files}
want = (golden("tape_beat.sha256"), golden("tape_beat.sha256"), golden("kit_beat.sha256"))
caught = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        r1 = subprocess.run(cc + ["tests/test_tape.c"] + CORE + ["-lm", "-o", S + "/tt"], cwd=ROOT,
                            capture_output=True, text=True)
        r3 = subprocess.run(cc + ["host/render.c", "host/wav.c"] + CORE + ["-o", S + "/r"], cwd=ROOT,
                            capture_output=True, text=True)
        open(f, "w").write(orig)
        if r1.returncode or r3.returncode:
            print(f"ERROR {name}: does not build: {(r1.stderr or r3.stderr)[:200]}")
            continue
        rc1, out = run(S + "/tt")
        got = (render(TA), render(TA + ["--block", "7"]), render(KIT))
        fails = sorted({l.split()[1] for l in out.splitlines() if l.startswith("FAIL test_")})
        if rc1 and not fails:
            fails = [f"rc={rc1}"]
        bad = [n for n, g, w in zip(("tape_beat", "tape_beat@7", "kit_beat"), got, want) if g != w]
        ok = rc1 != 0 or bool(bad)
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:50s} {' '.join(fails + bad)}", flush=True)
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
