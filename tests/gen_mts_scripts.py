#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - writes app/npiq/tests/mts.txt and mts_demo.txt (plan 04-09): the MTS frames as literal hex, and the
# burst's expected table from a replay of the parser's rule (C subtracted each frame, clamp). Not run by make: the
# scripts are checked in; rerun after changing this file. Usage: python3 tests/gen_mts_scripts.py app/npiq/tests/mts.txt
import math, sys
JUST=[0,12,4,16,-14,-2,-10,2,14,-16,18,-12]
def hx(b): return " ".join("%02X"%x for x in b)
def frame(body): return "sysex F0 "+hx(body)+" F7"
def scale1(rt,c): return [rt,0x7F,8,8,3,0x7F,0x7F]+[64+x for x in c]
def word(note,h):
    s=note+h/10000.0; xx=math.floor(s); f=int(math.floor((s-xx)*16384+0.5))
    if f==16384: xx+=1; f=0
    return [xx,f>>7,f&127]
def bulk(tt,h):
    b=[0x7E,0x10,8,1,tt]+list(b"npiq test scale ")
    for i in range(128): b+=word(i,h[i%12])
    x=0
    for v in b: x^=v
    return b+[x&127]
def note1(tt,pairs):
    b=[0x7F,0x22,8,2,tt,len(pairs)]
    for k,h in pairs: b+=[k]+word(k,h)
    return b
L=[]
a=L.append
a("""# SPDX-License-Identifier: GPL-3.0-only
# MTS SysEx (plan 04-09, docs/MIDI.md). Frames from the computer reach app_sysex; MTS ones go into the app's bank, which
# the handover publishes whole to the render (coalesced: a burst is one publish, nothing lost). The PITCH screen
# redraws when the table it shows changed. Refusals counted by reason; other SysEx goes on to the platform.
# Written by tests/gen_mts_scripts.py; the frames are literal.
master 4096
wait 1000
# FM on keys (4)
press SEL
turn SELECT 1
release SEL
press SEL
turn ALGO -1
release SEL
wait 50
expect focus 1
expect fm_patch 4
expect bank_publishes 0
expect bank_takes 0
expect bank_same 1
# PITCH, the FM TRACK on user1 (table 8)
tap LFO
wait 100
expect screen 2
expect ppage 1
spin K1 8
wait 30
expect pitch_table 8
expect pv_tun4 0
tap PLAY
wait 500
# 1. scale/octave 1-byte, real-time: a 5-limit just scale into user1; band 1 redraws with it
expect band_snap 0""")
a(frame(scale1(0x7F,JUST)))
a("""wait 30
expect mts_taken 1
expect tun8_4 -1400
expect tun8_9 -1600
expect tun8_0 0
expect bank_publishes 1
expect bank_takes 1
expect bank_same 1
expect bank_pending 0
expect pv_tun4 -140
expect bands_moved >0
shot mts_just.png
wait 1000
# 2. scale/octave 2-byte: C at +50 cents, E at +50: after C's subtraction E is 0 and every other class -50""")
v=[0x2000]*12; v[0]=0x3000; v[4]=0x3000
b=[0x7E,0x00,8,9,3,0x7F,0x7F]
for x in v: b+=[x>>7,x&127]
a(frame(b))
a("""wait 30
expect mts_taken 2
expect tun8_0 0
expect tun8_4 0
expect tun8_2 -5000
expect bank_same 1
# 3. bulk dump into program 3 (table 11), C at +0.37 cents: classes relative to it""")
h=[x*100+37 for x in JUST]
a(frame(bulk(3,h)))
a("""wait 30
expect mts_taken 3
expect mts_mismatch 0
expect tun11_4 -1400
expect tun11_0 0
expect bank_same 1
# 4. single note change, program 1 (table 9): E -> -14 cents, then G +2 (two entries in one frame)""")
a(frame(note1(1,[(64,-1400),(67,200)])))
a("""wait 30
expect mts_taken 4
expect tun9_4 -1400
expect tun9_7 200
expect bank_same 1
# refusals: nothing written, counted by reason; the bank unchanged""")
bad=bulk(2,h); bad[-1]^=1
a("# a bad checksum")
a(frame(bad))
a("# program 8 (bulk) and program 9 (single note): ignored")
a(frame(bulk(8,h)))
a(frame(note1(9,[(64,-1400)])))
a("# one byte too many (scale/octave)")
a(frame(scale1(0x7F,JUST)+[0]))
a("# a data byte >= 0x80: the platform drops the frame before the app (as the device), so nothing is counted")
x=scale1(0x7F,JUST); x[9]=0x90
a(frame(x))
a("# not MTS: the soft key, an identity request, a dump request (phase 7): the platform's")
a("sysex F0 22 24 35 7D F7")
a("sysex F0 7E 7F 06 01 F7")
a("sysex F0 7E 00 08 00 00 F7")
a("""wait 30
expect mts_taken 4
expect mts_checksum 1
expect mts_program 2
expect mts_length 1
expect mts_byte 0
expect bank_publishes 4
expect bank_same 1
expect tun10_4 0
# the burst: the render held, so the first publish stays PENDING; 128 single-note frames into program 2 (table 10),
# each one class, its value rising; the frames between write the app's bank, the handover waits, nothing is lost
expect render_hold 0""")
for i in range(128):
    k=36+i%48; cls=k%12
    a(frame(note1(2,[(k,(i*13)%3000-1500)])))
    if i%16==15: a("wait 20")
tab=[0]*12                                     # table 10 as the parser leaves it (C subtracted each frame, clamped)
for i in range(128):
    k=36+i%48; ab=list(tab); ab[k%12]=(i*13)%3000-1500
    tab=[max(-20000,min(20000,ab[c]-ab[0])) for c in range(12)]
a("""expect mts_taken 132
expect bank_publishes 5
expect bank_waits >0
expect bank_pending >0
expect bank_same 0
expect render_go 0
wait 50
expect bank_publishes 6
expect bank_pending 0
expect bank_same 1""")
for c in range(12):
    a("expect tun10_%d %d"%(c,tab[c]))
a("""expect bank_takes 6
# the clamp: E at +300 cents against C (single note into program 4, table 12)""")
a(frame(note1(4,[(64,30000)])))
a("""wait 30
expect tun12_4 20000
expect mts_clamped 1
expect bank_same 1
tap PLAY
wait 200""")
open(sys.argv[1],"w").write("\n".join(L)+"\n")

# ---- the demo (make demo-app: mts_demo.wav) ----
D=[]
d=D.append
d("""# SPDX-License-Identifier: GPL-3.0-only
# make demo-app (plan 04-09 checkpoint): MTS SysEx heard. Not a test. Writes mts_demo.wav: the demo beat with the FM
# on keys and the CLOUD on warm, both TRACKS on user1 (table 8). 6 s at 12-TET (user1 is 12-TET at start); a 5-limit
# just scale sent by MTS scale/octave (6 s); a single-note change moving E down by 10 cents a second to -40 and
# back up; a bulk dump into program 0 with 7-limit-like colours (6 s); a 2-byte scale/octave back to 12-TET (4 s).
# Each change is heard from each voice's next note. Shots mts-demo-*.png.
master 4096
wait 1000
press SEL
turn SELECT 1
release SEL
press SEL
turn ALGO -1
release SEL
press SEL
turn SELECT 1
release SEL
press SEL
turn ALGO 1
release SEL
press SEL
turn SELECT -1
release SEL
wait 50
tap LFO
wait 100
spin K1 8
wait 30
press SEL
turn SELECT 1
release SEL
wait 50
expect focus 2
spin K1 8
wait 30
expect pitch_table 8
press SEL
turn SELECT -1
release SEL
wait 50
expect pitch_table 8
wav mts_demo.wav
tap PLAY
wait 6000
shot mts-demo-1-12tet.png""")
d(frame(scale1(0x7F,JUST)))
d("wait 6000\nshot mts-demo-2-just.png")
for e in (-1000,-2000,-3000,-4000,-3000,-2000,-1000,0):
    d(frame(note1(0,[(64,e)])))
    d("wait 1000")
SEPT=[0,500,400,-300,-1400,-200,-1700,200,-2700,-1600,-3100,-1200]   # hundredths: 7-limit colours, by ear
d(frame(bulk(0,SEPT)))
d("wait 6000\nshot mts-demo-3-bulk.png")
b=[0x7F,0x00,8,9,3,0x7F,0x7F]+[0x40,0]*12
d(frame(b))
d("wait 4000\ntap PLAY\nwait 300")
open(sys.argv[1].replace("mts.txt","mts_demo.txt"),"w").write("\n".join(D)+"\n")
