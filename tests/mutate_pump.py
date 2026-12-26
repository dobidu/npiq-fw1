#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of PUMP (plan 05-04, AC-1 .. AC-6): the block and its setter, the tables, the envelope (attack
# from where it is, hold, release, floor, fall), the ramps, the skip rule, the key's events (velocity, instrument,
# TRACK, offset), the key's own TRACK, the walks' shared envelope and commit, the manual hit, the panic, the UI word,
# the take at a call's start, the duck before the mix call. Each mutant is written into its file; then tests/test_pump.c
# and host/render.c are built with gcc. The mutant is caught if the test fails, or if the PUMP golden's render
# (npiq_render --pump-demo, at the default block and at --block 7) differs from tests/golden/pump_beat.sha256, or if
# the MIX golden's (mix_beat: PUMP's depth 0, the old sound) differs. A pattern that no longer applies, or a mutant
# that does not build, is an error of this script, never a pass. The originals are always restored (and touched, so
# make rebuilds). Never run while building: it rewrites core/ files. Run from anywhere: python3 tests/mutate_pump.py
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
P = os.path.join(ROOT, "core/pump/pump.c")
E = os.path.join(ROOT, "core/engine.c")
Q = os.path.join(ROOT, "core/seq/seq.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c",
        "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/tape/tape.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c", "core/voice/kit.c", "core/voice/fm.c",
        "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c",
        "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c", "core/voice/cloud_patches.c"]
# (name, text, mutant, file)
M = [
    # the block and its setter
    ("setter: depth clamp at 150", "lim_u(b->depth, 0u, NPIQ_PUMP_PCT_MAX, &n)", "lim_u(b->depth, 0u, 150u, &n)", Q),
    ("setter: key clamp at 7 (FM and CLOUD keys lost)", "lim_u(b->key, 0u, NPIQ_PUMP_KEY_MAX, &n)",
     "lim_u(b->key, 0u, 7u, &n)", Q),
    # the tables
    ("attack table off by one", "    return npiq_pump_att_tab[pct(v)];", "    return npiq_pump_att_tab[pct(v) < 100u ? pct(v) + 1u : 100u];", P),
    ("hold not rounded", "(pct(v) * 48000u + 272u) / 544u", "(pct(v) * 48000u) / 544u", P),
    ("release table off by one", "    return npiq_pump_rel_tab[pct(v)];", "    return npiq_pump_rel_tab[pct(v) < 100u ? pct(v) + 1u : 100u];", P),
    # the envelope
    ("attack restarts from 0 (not from where env is)", "            astep = (1.0f - env) / an;", "            astep = 1.0f / an;", P),
    ("attack's first step one sample late", "            left--;\n            env = 1.0f - astep * (float)left;",
     "            env = 1.0f - astep * (float)left;\n            left--;", P),
    ("hold skipped", "                ph = left != 0u ? NPIQ_PUMP_HOLD : NPIQ_PUMP_RELEASE;",
     "                ph = NPIQ_PUMP_RELEASE;", P),
    ("hold one sample short", "            if (--left == 0u)\n                ph = NPIQ_PUMP_RELEASE;",
     "            if (--left <= 1u)\n                ph = NPIQ_PUMP_RELEASE;", P),
    ("release floor not set to 0", "            if (env < NPIQ_PUMP_FLOOR) {\n                env = 0.0f;",
     "            if (env < NPIQ_PUMP_FLOOR) {\n                env = env;", P),
    ("release never ends (no floor)", "            if (env < NPIQ_PUMP_FLOOR) {", "            if (env < 0.0f) {", P),
    ("fall ends one sample early", "            env = astep * (float)left;\n            if (left == 0u)",
     "            env = astep * (float)left;\n            if (left <= 1u)", P),
    ("commit stores env in ATTACK", "    p->x = ph == NPIQ_PUMP_ATTACK || ph == NPIQ_PUMP_FALL ? astep : env;",
     "    p->x = ph == NPIQ_PUMP_FALL ? astep : env;", P),
    # the ramps and the skip rule
    ("ramp: values jump to the target", "            d = td - sd * (float)rl;\n            a = ta - sa * (float)rl;",
     "            d = td;\n            a = ta;", P),
    ("ramp restarts from the old target (not from where it is)", "        float now = value_now(p, k);",
     "        float now = (float)p->tgt[k] * PUMP_PCT;", P),
    ("depth 0 at the ramp's end not skipped", "            if (rl == 0u && td == 0.0f) {", "            if (0) {", P),
    ("skip ignores the ramp in flight", "    return p->tgt[0] == 0u && value_now(p, 0u) == 0.0f;",
     "    return p->tgt[0] == 0u;", P),
    # the key's events
    ("note-offs key", "        if (hit && e->vel != 0u && o < m) {", "        if (hit && o < m) {", P),
    ("any KIT instrument keys", "(e->track == NPIQ_TRACK_KIT && (e->inst & 7u) == key)", "(e->track == NPIQ_TRACK_KIT)", P),
    ("FM key reads the CLOUD's events", "(e->track == key - (NPIQ_PUMP_KEY_FM - 1u))", "(e->track == key - (NPIQ_PUMP_KEY_FM - 2u))", P),
    ("event offset lost (keys at sample 0)", "            mask[(o >> 5) & (NPIQ_PUMP_MASK_WORDS - 1u)] |= 1u << (o & 31u);",
     "            mask[0] |= 1u;", P),
    ("the key's own TRACK ducked", "        if (k != own && (p->tgt[1u + k] != 0u", "        if ((p->tgt[1u + k] != 0u", P),
    ("live note-ons not keyed", "            on |= r->live[k].type == NPIQ_VEV_ON;", "            on |= 0u;", E),
    # the walks' shared envelope
    ("first walk commits (the others start from its end)", "walk(p, mask, buf, m, stereo, 1u + (t < NPIQ_PUMP_TRACKS ? t : 0u), todo == 0u);",
     "walk(p, mask, buf, m, stereo, 1u + (t < NPIQ_PUMP_TRACKS ? t : 0u), 1u);", P),
    ("no walk when nothing is ducked", "    if (p->flags & NPIQ_PUMP_F_WALK)\n        walk(p, mask, 0, m, 0u, 0u, 1u);", "", P),
    ("KIT ducked mono", "        npiq_pump_duck(&e->pump, pm, mix, m, 1u, NPIQ_TRACK_KIT);",
     "        npiq_pump_duck(&e->pump, pm, mix, m, 0u, NPIQ_TRACK_KIT);", E),
    ("FM ducked after its mix call (sends not ducked)",
     "    if (duck & (1u << NPIQ_TRACK_FM))      /* PUMP before the mix: the sends are ducked with it (plan 05-04) */\n        npiq_pump_duck(&e->pump, pm, e->fm_r.out, m, 0u, NPIQ_TRACK_FM);\n    npiq_mix_mono(&e->mixch[NPIQ_TRACK_FM], e->fm_r.out, mix, m, e->sends_on, e->send_echo, e->send_rev);",
     "    npiq_mix_mono(&e->mixch[NPIQ_TRACK_FM], e->fm_r.out, mix, m, e->sends_on, e->send_echo, e->send_rev);\n    if (duck & (1u << NPIQ_TRACK_FM))\n        npiq_pump_duck(&e->pump, pm, e->fm_r.out, m, 0u, NPIQ_TRACK_FM);", E),
    ("gain uses depth only", "            float g = 1.0f - d * a * env;", "            float g = 1.0f - d * env;", P),
    # the manual hit, the panic, the word, the take
    ("manual hit never fires", "    any = (live0 | (p->flags & NPIQ_PUMP_F_HIT)) != 0u;", "    any = live0 != 0u;", P),
    ("panic keeps the manual hit", "    p->flags = (uint8_t)(p->flags & ~NPIQ_PUMP_F_HIT);   /* a manual hit taken", "    p->flags = (uint8_t)(p->flags);   /* a manual hit taken", P),
    ("panic cuts (no fall)", "        p->left = (uint16_t)NPIQ_PUMP_FALL_N;\n        p->ph = NPIQ_PUMP_FALL;",
     "        p->left = 0u;\n        p->ph = NPIQ_PUMP_IDLE;", P),
    ("panic not given to PUMP", "    NPIQ_FAR(npiq_pump_panic)(&e->pump);   /* XIP; the envelope falls to 0 over 32 samples (plan 05-04) */\n", "", E),
    ("UI word without depth", "    return (uint32_t)(value_now(p, 0u) * env_of(p) * 255.0f + 0.5f);",
     "    return (uint32_t)(env_of(p) * 255.0f + 0.5f);", P),
    ("pump_take never copies", "    if (d != 0u) {\n        for (i = 0; i < PUMP_WORDS; i++)\n            in[i] = src[i];",
     "    if (0) {\n        for (i = 0; i < PUMP_WORDS; i++)\n            in[i] = src[i];", E),
    ("amounts not taken (KIT's for every TRACK)", "    a[1] = e->signal_in[NPIQ_TRACK_FM].pump;",
     "    a[1] = e->signal_in[NPIQ_TRACK_KIT].pump;", E),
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


PU = ["--instrument", "--pump-demo", "--fm-patch", "4", "--cloud-patch", "1", "--seconds", "10"]
MIX = ["--instrument", "--mix-demo", "--fm-patch", "4", "--cloud-patch", "1", "--seconds", "10"]
files = sorted({m[3] for m in M})
origs = {f: open(f).read() for f in files}
want = (golden("pump_beat.sha256"), golden("pump_beat.sha256"), golden("mix_beat.sha256"))
caught = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        r1 = subprocess.run(cc + ["tests/test_pump.c"] + CORE + ["-lm", "-o", S + "/tp"], cwd=ROOT,
                            capture_output=True, text=True)
        r3 = subprocess.run(cc + ["host/render.c", "host/wav.c"] + CORE + ["-o", S + "/r"], cwd=ROOT,
                            capture_output=True, text=True)
        open(f, "w").write(orig)
        if r1.returncode or r3.returncode:
            print(f"ERROR {name}: does not build: {(r1.stderr or r3.stderr)[:200]}")
            continue
        rc1, out = run(S + "/tp")
        got = (render(PU), render(PU + ["--block", "7"]), render(MIX))
        fails = sorted({l.split()[1] for l in out.splitlines() if l.startswith("FAIL test_")})
        if rc1 and not fails:
            fails = [f"rc={rc1}"]
        bad = [n for n, g, w in zip(("pump_beat", "pump_beat@7", "mix_beat"), got, want) if g != w]
        ok = rc1 != 0 or bool(bad)
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:50s} {' '.join(fails + bad)}")
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
