# Golden files

Bit-exact references for core/ on the host (docs/CORE.md). `make test` checks them and never
rewrites them; `make golden` refuses to overwrite without `GOLDEN_UPDATE=1 REASON="..."`.

- `fixture.sha256`: sha256 of the 10 s render (seed 0x6E706971, block 256, master 4096), checked by gcc and clang.
- `fixture.wav`: the first 2 s of the same render, for listening.

## History

| Date (UTC) | Old sha256 | New sha256 | Compiler | Reason |
|---|---|---|---|---|
| 2026-12-12T18:40Z | none | d065e8d61708307dcf84e793b7d7e8a0a68a0d2ea2261a789f106142566ef42e | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0 | initial golden |
| 2026-12-12T19:38Z | ui none | ui 31a57db91b9cfdcf | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0 | initial ui golden |
| 2026-12-12T22:21Z | kit none | kit 8f882216de56d12b2a8a7ee4e8fbabd97c6b9992149204909a6e1c90684e1066 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0 | initial kit golden |
| 2026-12-13T22:19Z | ui 31a57db91b9cfdcf | ui 8201b1f6d0e709f4 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 03-06 TIME references (time-kit, time-fm added; STAGE scenes unchanged) |
| 2026-12-14T00:43Z | ui 8201b1f6d0e709f4 | ui bf1fef1bf48c4b4e | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 03-07 TIME page 2 (time2-kit, time2-fm added; the 7 earlier scenes unchanged) |
| 2026-12-19T00:39Z | fm none | fm 0e87274d66e07f1ff8ac58f8e6e28b68e1748df8eaf6b09d42055920720ab8f5 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial fm golden (plan 04-03) |
| 2026-12-19T14:01Z | cloud none | cloud 13d70573eb16be822ca72aff4b3bbf959a20cab0987e66f4dfb46716e39bdb7a | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial cloud golden (plan 04-04) |
| 2026-12-19T15:12Z | cloud 13d70573eb16be822ca72aff4b3bbf959a20cab0987e66f4dfb46716e39bdb7a | cloud 03313963aa9c012230068af4ebd451a65a06775f5e9273e27a975b441c393a17 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 04-04 checkpoint: PolyBLEP removed, V = N = 2 (Carlos 2026-12-19) |
| 2026-12-19T21:32Z | cloud_beat none | cloud_beat 4ce52326a799f0f7625a73270ef5f7e9521bc689d19be4a20a8bdb89154105c8 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial cloud_beat golden (plan 04-06) |
| 2026-12-19T22:38Z | pitch_beat none | pitch_beat 66e60cb9b2539e019e5824d85ee44a916d239a476c9a1d6b628890c6819aeed8 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial pitch_beat golden (plan 04-07) |
| 2026-12-19T22:56Z | ui bf1fef1bf48c4b4e | ui f3c25fa20590466b | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 04-07: PITCH scenes appended (pitch-fm, pitch-cloud, pitch2-cloud, pitch-kit); the 9 old scenes unchanged |
| 2026-12-19T23:06Z | ui f3c25fa20590466b | ui 56c2e34d1c7ec1de | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 04-07: PITCH scenes redrawn (KNOB 4 label unison as AC-4 names it); the 9 old scenes unchanged |
| 2026-12-19T23:57Z | sound_beat none | sound_beat f9cbb2086fe5ccea26d9ddaeac40f597bbfbe839524ea992dcfbf87a8e285923 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial sound_beat golden (plan 04-08) |
| 2026-12-20T00:17Z | ui 56c2e34d1c7ec1de | ui d1e4b9c99c0a3328 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | SOUND screen scenes appended (plan 04-08); the 13 earlier scenes unchanged |
| 2026-12-20T21:04Z | mix_beat none | mix_beat 2010241f90472a26f2b2a6ab566c970baa1db6905c8693d8f8f5412f943b9e5f | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 05-01 mix_beat: new golden |
| 2026-12-20T22:23Z | wear_beat none | wear_beat 605a4d60e4d39866a1bb6c62378ec1f0d0f7f8a58efa96599519232ce06116a2 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial wear_beat golden (plan 05-02) |
| 2026-12-21T02:42Z | fx_beat none | fx_beat c14492f1db112145dc5042242e8a035a9a5a9ece46dfd77c1d59a9ba0489a584 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial fx_beat golden (plan 05-03) |
| 2026-12-21T06:09Z | pump_beat none | pump_beat a77518bbbd3170fa1f5e6590c422e3aa73f2f79dbd33fd4554fd8d1b17e60ea5 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial pump_beat golden (plan 05-04) |
| 2026-12-21T23:58Z | ui d1e4b9c99c0a3328 | ui 75204950a10261d8 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 05-05 SIGNAL scenes |
| 2026-12-23T03:02Z | ui 75204950a10261d8 | ui 886a1c96816b9065 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 05-06 wear visual scenes (6 appended; 24 unchanged) |
| 2026-12-23T17:48Z | fx_beat c14492f1db112145dc5042242e8a035a9a5a9ece46dfd77c1d59a9ba0489a584 | fx_beat 9da7e8b4e9d6585c04aae240ae9febf6e5077950e2d5e3fa5dbe7c8182ea2514 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 05-07 first-order ADAA on the echo loop's soft clip, read delay -1/2 at Fs/2 (predicted: the only golden with echo feedback) |
| 2026-12-23T18:12Z | ui 886a1c96816b9065 | ui 39d43084d35178a4 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 05-07 D2: the scope's entries are each group's peak residual frame; signal-p1-wear and signal-p1-wear100 move, 28 unchanged |
| 2026-12-23T23:52Z | tape_beat none | tape_beat b845a247d3aea3477d4ca780011ed2860f6d8d2911032f4bc941722b8183b5c3 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial tape_beat golden (plan 06-01) |
| 2026-12-24T00:07Z | tape_beat b845a247d3aea3477d4ca780011ed2860f6d8d2911032f4bc941722b8183b5c3 | tape_beat 153015b67b3393f5481e8a7ebf0b40194166102daded28a304d66ea20ae9454e | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 06-01 apply: the seam's step weight (seam x dub each pass written through) replaces cont; the golden was created earlier in this apply |
| 2026-12-24T07:51Z | tape_beat 153015b67b3393f5481e8a7ebf0b40194166102daded28a304d66ea20ae9454e | tape_beat 206757f00a33b04b3ff8e90add84e8b9d95d3a21652f10c61b9848e755eed361 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 06-01 checkpoint T1 (approved): the forward read head starts at the integer NPIQ_TAPE_HEAD 3, not D 2.518, so the read at 100 % is flat |
| 2026-12-24T22:52Z | tape_slices none | tape_slices 32d9d299ea9e0adf7139bdc7b8bdeadb417720ac1930257b32130428f19853ac | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial tape_slices golden (plan 06-02) |
| 2026-12-25T09:43Z | tape_glitch none | tape_glitch aac30ed1d111922fb028963fc9eefca2b0361d601dfa7411dd0f872b30ade261 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial tape_glitch golden (plan 06-03) |
| 2026-12-26T00:57Z | ui 39d43084d35178a4 | ui 90ef30547266c9e8 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 06-04: four TAPE scenes added (sound-tape, sound-tape-glitch, stage-tape, time-tape); the 30 older scenes unchanged |
| 2026-12-26T06:39Z | tape_beat 206757f00a33b04b3ff8e90add84e8b9d95d3a21652f10c61b9848e755eed361 | tape_beat c88473b123ce1db86b17db1f79a48bdf1bfdad2125ab198f626b00156da19c6b | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 06-06 punch fade: the disarm at 180007 writes a 32-sample tail (line positions 4615-4643 only); first diff at the tail span's next read |
| 2026-12-26T06:39Z | tape_slices 32d9d299ea9e0adf7139bdc7b8bdeadb417720ac1930257b32130428f19853ac | tape_slices 81ce272655e18ed50acba83d6873230b307786f9a57241de10072f9b8401af00 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 06-06 punch fade: the disarm at 180007 writes a 32-sample tail (line positions 4615-4643 only); first diff at the tail span's next read |
| 2026-12-26T06:39Z | tape_glitch aac30ed1d111922fb028963fc9eefca2b0361d601dfa7411dd0f872b30ade261 | tape_glitch 0bad548923a44438487b9604d2856db40a28f8cd6b2d271513073c0318cbca2f | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 06-06 punch fade: the disarm at 180007 writes a 32-sample tail (line positions 4615-4643 only); first diff at the tail span's next read |
| 2026-12-26T16:06Z | scene_beat none | scene_beat f7aadd4f093b40573414e20c314e38408a3df9cf47045148755d455b04a9919c | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | initial scene_beat golden (plan 07-01) |
| 2026-12-26T16:16Z | scene_beat f7aadd4f093b40573414e20c314e38408a3df9cf47045148755d455b04a9919c | scene_beat fb34ee151a584cd30029d1db456192882744faa9d6d9e0223a0792394c72c652 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 07-01 rework before commit: note cents carried by the engine's event, not the pool's tick (FM pool waiver) |
| 2026-12-26T18:23Z | ui 90ef30547266c9e8 | ui 90ca5047a01a994e | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 07-01: two new scenes (stage2-morph, stage-scenes); the others unchanged |
| 2026-12-27T05:10Z | ui 90ca5047a01a994e | ui b646cd93c849c49b | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 07-04: five new scenes (the status band's clock usb / trs / lost / ext, SOUND page 2 TAPE source usb); the 36 earlier scenes byte-identical |
| 2026-12-27T15:51Z | ui b646cd93c849c49b | ui a5dc60ce481ab81d | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | plan 07-05: legend and help overlay scenes added (existing scenes unchanged) |
| 2026-12-28T04:31Z | ui a5dc60ce481ab81d | ui c534967fbdd8b13e | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 07-06 decision 4: w = m turned (rot180), m redrawn with symmetric arches; only m/w cells move (59 of 59 scenes: fm on every screen) |
| 2026-12-28T04:31Z | ui c534967fbdd8b13e | ui 974d736c46515c4e | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 07-06: five new scenes (the opening: frame 0, bidu at 90 degrees, the npiq hold, the m at 90 degrees, the end); the 59 earlier scenes byte-identical |
| 2026-12-28T04:42Z | ui 974d736c46515c4e | ui 0493596a06661350 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 07-06 group 3: GLO setup takes MASTER volume's block in the help's encoder row (band 4, x 180-239 only; 10 help scenes, 366 px each); the other 54 scenes byte-identical |
| 2026-12-28T04:42Z | ui 0493596a06661350 | ui 7cbcc09ce6ee4bb4 | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 07-06 group 2: the STAGE's page 2 KNOB 2 label is tempo (decision 1; stage2-morph only, x 60-119 of the knob band); the other 63 scenes byte-identical |
| 2026-12-28T04:43Z | ui 7cbcc09ce6ee4bb4 | ui 840f184a3082b43a | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0 | 07-06: three new scenes (SETUP: setup, setup-cursor2, help-setup); the 64 earlier scenes byte-identical |
