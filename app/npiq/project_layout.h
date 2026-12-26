/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the layout a project file stores (plan 07-02, docs/PROJECT-FORMAT.md): the size and offset of every field
 * of npiq_pattern, its blocks and npiq_scene, with the value each had when the format's major version was set.
 *
 * X(expression, value): project.c hashes the values into the file's layout word, and checks every expression against
 * its value at compile time (in every build, the target's included). A change to pattern.h or scene.h stops the build
 * here: then the major version moves (a decoder for the old layout, or the old one refused and said so in the
 * CHANGELOG), these values are regenerated, and tests/test_project.c's pinned layout word with them.
 * Generated from the host's offsets; the target agrees or does not build. */
#ifndef NPIQ_PROJECT_LAYOUT_H
#define NPIQ_PROJECT_LAYOUT_H

#include <stddef.h>
#include "../../core/seq/pattern.h"
#include "../../core/seq/scene.h"

#define NPIQ_PROJECT_LAYOUT_LIST(X) \
X(sizeof(npiq_step), 8u) \
    X(offsetof(npiq_step, on), 0u) \
    X(sizeof(((const npiq_step *)0)->on), 1u) \
    X(offsetof(npiq_step, kit), 1u) \
    X(sizeof(((const npiq_step *)0)->kit), 1u) \
    X(offsetof(npiq_step, note), 2u) \
    X(sizeof(((const npiq_step *)0)->note), 1u) \
    X(offsetof(npiq_step, vel), 3u) \
    X(sizeof(((const npiq_step *)0)->vel), 1u) \
    X(offsetof(npiq_step, prob), 4u) \
    X(sizeof(((const npiq_step *)0)->prob), 1u) \
    X(offsetof(npiq_step, cond_a), 5u) \
    X(sizeof(((const npiq_step *)0)->cond_a), 1u) \
    X(offsetof(npiq_step, cond_b), 6u) \
    X(sizeof(((const npiq_step *)0)->cond_b), 1u) \
    X(offsetof(npiq_step, flags), 7u) \
    X(sizeof(((const npiq_step *)0)->flags), 1u) \
    X(sizeof(npiq_lock), 4u) \
    X(offsetof(npiq_lock, step), 0u) \
    X(sizeof(((const npiq_lock *)0)->step), 1u) \
    X(offsetof(npiq_lock, param), 1u) \
    X(sizeof(((const npiq_lock *)0)->param), 1u) \
    X(offsetof(npiq_lock, value), 2u) \
    X(sizeof(((const npiq_lock *)0)->value), 2u) \
    X(sizeof(npiq_rico), 8u) \
    X(offsetof(npiq_rico, grav), 0u) \
    X(sizeof(((const npiq_rico *)0)->grav), 1u) \
    X(offsetof(npiq_rico, bounce), 1u) \
    X(sizeof(((const npiq_rico *)0)->bounce), 1u) \
    X(offsetof(npiq_rico, count), 2u) \
    X(sizeof(((const npiq_rico *)0)->count), 1u) \
    X(offsetof(npiq_rico, decay), 3u) \
    X(sizeof(((const npiq_rico *)0)->decay), 1u) \
    X(offsetof(npiq_rico, rise), 4u) \
    X(sizeof(((const npiq_rico *)0)->rise), 2u) \
    X(offsetof(npiq_rico, dir), 6u) \
    X(sizeof(((const npiq_rico *)0)->dir), 1u) \
    X(offsetof(npiq_rico, pad), 7u) \
    X(sizeof(((const npiq_rico *)0)->pad), 1u) \
    X(sizeof(npiq_track_pitch), 16u) \
    X(offsetof(npiq_track_pitch, own), 0u) \
    X(sizeof(((const npiq_track_pitch *)0)->own), 1u) \
    X(offsetof(npiq_track_pitch, table), 1u) \
    X(sizeof(((const npiq_track_pitch *)0)->table), 1u) \
    X(offsetof(npiq_track_pitch, ref), 2u) \
    X(sizeof(((const npiq_track_pitch *)0)->ref), 1u) \
    X(offsetof(npiq_track_pitch, drift_depth), 3u) \
    X(sizeof(((const npiq_track_pitch *)0)->drift_depth), 1u) \
    X(offsetof(npiq_track_pitch, vib_depth), 4u) \
    X(sizeof(((const npiq_track_pitch *)0)->vib_depth), 1u) \
    X(offsetof(npiq_track_pitch, spread), 5u) \
    X(sizeof(((const npiq_track_pitch *)0)->spread), 1u) \
    X(offsetof(npiq_track_pitch, cents), 6u) \
    X(sizeof(((const npiq_track_pitch *)0)->cents), 1u) \
    X(offsetof(npiq_track_pitch, pad), 7u) \
    X(sizeof(((const npiq_track_pitch *)0)->pad), 1u) \
    X(offsetof(npiq_track_pitch, drift_rate), 8u) \
    X(sizeof(((const npiq_track_pitch *)0)->drift_rate), 2u) \
    X(offsetof(npiq_track_pitch, glide_ms), 10u) \
    X(sizeof(((const npiq_track_pitch *)0)->glide_ms), 2u) \
    X(offsetof(npiq_track_pitch, vib_rate), 12u) \
    X(sizeof(((const npiq_track_pitch *)0)->vib_rate), 2u) \
    X(offsetof(npiq_track_pitch, vib_delay_ms), 14u) \
    X(sizeof(((const npiq_track_pitch *)0)->vib_delay_ms), 2u) \
    X(sizeof(npiq_tape_cfg), 16u) \
    X(offsetof(npiq_tape_cfg, speed), 0u) \
    X(sizeof(((const npiq_tape_cfg *)0)->speed), 1u) \
    X(offsetof(npiq_tape_cfg, rev), 1u) \
    X(sizeof(((const npiq_tape_cfg *)0)->rev), 1u) \
    X(offsetof(npiq_tape_cfg, dub), 2u) \
    X(sizeof(((const npiq_tape_cfg *)0)->dub), 1u) \
    X(offsetof(npiq_tape_cfg, input_off), 3u) \
    X(sizeof(((const npiq_tape_cfg *)0)->input_off), 1u) \
    X(offsetof(npiq_tape_cfg, pad), 4u) \
    X(sizeof(((const npiq_tape_cfg *)0)->pad), 12u) \
    X(sizeof(npiq_track_cfg), 612u) \
    X(offsetof(npiq_track_cfg, step), 0u) \
    X(sizeof(((const npiq_track_cfg *)0)->step), 512u) \
    X(offsetof(npiq_track_cfg, lock), 512u) \
    X(sizeof(((const npiq_track_cfg *)0)->lock), 64u) \
    X(offsetof(npiq_track_cfg, nlocks), 576u) \
    X(sizeof(((const npiq_track_cfg *)0)->nlocks), 1u) \
    X(offsetof(npiq_track_cfg, length), 577u) \
    X(sizeof(((const npiq_track_cfg *)0)->length), 1u) \
    X(offsetof(npiq_track_cfg, div), 578u) \
    X(sizeof(((const npiq_track_cfg *)0)->div), 1u) \
    X(offsetof(npiq_track_cfg, jitter), 579u) \
    X(sizeof(((const npiq_track_cfg *)0)->jitter), 1u) \
    X(offsetof(npiq_track_cfg, live), 580u) \
    X(sizeof(((const npiq_track_cfg *)0)->live), 1u) \
    X(offsetof(npiq_track_cfg, drop), 581u) \
    X(sizeof(((const npiq_track_cfg *)0)->drop), 1u) \
    X(offsetof(npiq_track_cfg, drag10), 582u) \
    X(sizeof(((const npiq_track_cfg *)0)->drag10), 2u) \
    X(offsetof(npiq_track_cfg, seed), 584u) \
    X(sizeof(((const npiq_track_cfg *)0)->seed), 4u) \
    X(offsetof(npiq_track_cfg, rico), 588u) \
    X(sizeof(((const npiq_track_cfg *)0)->rico), 8u) \
    X(offsetof(npiq_track_cfg, slot), 596u) \
    X(sizeof(((const npiq_track_cfg *)0)->slot), 16u) \
    X(sizeof(npiq_pmod_cfg), 16u) \
    X(offsetof(npiq_pmod_cfg, drift_rate), 0u) \
    X(sizeof(((const npiq_pmod_cfg *)0)->drift_rate), 2u) \
    X(offsetof(npiq_pmod_cfg, glide_ms), 2u) \
    X(sizeof(((const npiq_pmod_cfg *)0)->glide_ms), 2u) \
    X(offsetof(npiq_pmod_cfg, vib_rate), 4u) \
    X(sizeof(((const npiq_pmod_cfg *)0)->vib_rate), 2u) \
    X(offsetof(npiq_pmod_cfg, vib_delay_ms), 6u) \
    X(sizeof(((const npiq_pmod_cfg *)0)->vib_delay_ms), 2u) \
    X(offsetof(npiq_pmod_cfg, drift_depth), 8u) \
    X(sizeof(((const npiq_pmod_cfg *)0)->drift_depth), 1u) \
    X(offsetof(npiq_pmod_cfg, vib_depth), 9u) \
    X(sizeof(((const npiq_pmod_cfg *)0)->vib_depth), 1u) \
    X(offsetof(npiq_pmod_cfg, off), 10u) \
    X(sizeof(((const npiq_pmod_cfg *)0)->off), 1u) \
    X(offsetof(npiq_pmod_cfg, pad), 11u) \
    X(sizeof(((const npiq_pmod_cfg *)0)->pad), 1u) \
    X(offsetof(npiq_pmod_cfg, seed), 12u) \
    X(sizeof(((const npiq_pmod_cfg *)0)->seed), 4u) \
    X(sizeof(npiq_fm_op_set), 12u) \
    X(offsetof(npiq_fm_op_set, coarse), 0u) \
    X(sizeof(((const npiq_fm_op_set *)0)->coarse), 1u) \
    X(offsetof(npiq_fm_op_set, fine), 1u) \
    X(sizeof(((const npiq_fm_op_set *)0)->fine), 1u) \
    X(offsetof(npiq_fm_op_set, detune), 2u) \
    X(sizeof(((const npiq_fm_op_set *)0)->detune), 1u) \
    X(offsetof(npiq_fm_op_set, level), 3u) \
    X(sizeof(((const npiq_fm_op_set *)0)->level), 1u) \
    X(offsetof(npiq_fm_op_set, vel_sens), 4u) \
    X(sizeof(((const npiq_fm_op_set *)0)->vel_sens), 1u) \
    X(offsetof(npiq_fm_op_set, sustain), 5u) \
    X(sizeof(((const npiq_fm_op_set *)0)->sustain), 1u) \
    X(offsetof(npiq_fm_op_set, attack), 6u) \
    X(sizeof(((const npiq_fm_op_set *)0)->attack), 2u) \
    X(offsetof(npiq_fm_op_set, decay), 8u) \
    X(sizeof(((const npiq_fm_op_set *)0)->decay), 2u) \
    X(offsetof(npiq_fm_op_set, release), 10u) \
    X(sizeof(((const npiq_fm_op_set *)0)->release), 2u) \
    X(sizeof(npiq_fm_patch), 72u) \
    X(offsetof(npiq_fm_patch, op), 0u) \
    X(sizeof(((const npiq_fm_patch *)0)->op), 48u) \
    X(offsetof(npiq_fm_patch, alg), 48u) \
    X(sizeof(((const npiq_fm_patch *)0)->alg), 1u) \
    X(offsetof(npiq_fm_patch, fb), 49u) \
    X(sizeof(((const npiq_fm_patch *)0)->fb), 1u) \
    X(offsetof(npiq_fm_patch, mode), 50u) \
    X(sizeof(((const npiq_fm_patch *)0)->mode), 1u) \
    X(offsetof(npiq_fm_patch, level), 51u) \
    X(sizeof(((const npiq_fm_patch *)0)->level), 1u) \
    X(offsetof(npiq_fm_patch, table), 52u) \
    X(sizeof(((const npiq_fm_patch *)0)->table), 1u) \
    X(offsetof(npiq_fm_patch, ref), 53u) \
    X(sizeof(((const npiq_fm_patch *)0)->ref), 1u) \
    X(offsetof(npiq_fm_patch, bandlimit), 54u) \
    X(sizeof(((const npiq_fm_patch *)0)->bandlimit), 1u) \
    X(offsetof(npiq_fm_patch, pad), 55u) \
    X(sizeof(((const npiq_fm_patch *)0)->pad), 1u) \
    X(offsetof(npiq_fm_patch, pmod), 56u) \
    X(sizeof(((const npiq_fm_patch *)0)->pmod), 16u) \
    X(sizeof(npiq_fm_sound), 76u) \
    X(offsetof(npiq_fm_sound, own), 0u) \
    X(sizeof(((const npiq_fm_sound *)0)->own), 1u) \
    X(offsetof(npiq_fm_sound, factory), 1u) \
    X(sizeof(((const npiq_fm_sound *)0)->factory), 1u) \
    X(offsetof(npiq_fm_sound, pad), 2u) \
    X(sizeof(((const npiq_fm_sound *)0)->pad), 2u) \
    X(offsetof(npiq_fm_sound, patch), 4u) \
    X(sizeof(((const npiq_fm_sound *)0)->patch), 72u) \
    X(sizeof(npiq_cloud_env_set), 8u) \
    X(offsetof(npiq_cloud_env_set, attack), 0u) \
    X(sizeof(((const npiq_cloud_env_set *)0)->attack), 2u) \
    X(offsetof(npiq_cloud_env_set, decay), 2u) \
    X(sizeof(((const npiq_cloud_env_set *)0)->decay), 2u) \
    X(offsetof(npiq_cloud_env_set, release), 4u) \
    X(sizeof(((const npiq_cloud_env_set *)0)->release), 2u) \
    X(offsetof(npiq_cloud_env_set, sustain), 6u) \
    X(sizeof(((const npiq_cloud_env_set *)0)->sustain), 1u) \
    X(offsetof(npiq_cloud_env_set, pad), 7u) \
    X(sizeof(((const npiq_cloud_env_set *)0)->pad), 1u) \
    X(sizeof(npiq_cloud_patch), 48u) \
    X(offsetof(npiq_cloud_patch, amp), 0u) \
    X(sizeof(((const npiq_cloud_patch *)0)->amp), 8u) \
    X(offsetof(npiq_cloud_patch, flt), 8u) \
    X(sizeof(((const npiq_cloud_patch *)0)->flt), 8u) \
    X(offsetof(npiq_cloud_patch, tune), 16u) \
    X(sizeof(((const npiq_cloud_patch *)0)->tune), 2u) \
    X(offsetof(npiq_cloud_patch, wave), 18u) \
    X(sizeof(((const npiq_cloud_patch *)0)->wave), 1u) \
    X(offsetof(npiq_cloud_patch, width), 19u) \
    X(sizeof(((const npiq_cloud_patch *)0)->width), 1u) \
    X(offsetof(npiq_cloud_patch, osc), 20u) \
    X(sizeof(((const npiq_cloud_patch *)0)->osc), 1u) \
    X(offsetof(npiq_cloud_patch, spread), 21u) \
    X(sizeof(((const npiq_cloud_patch *)0)->spread), 1u) \
    X(offsetof(npiq_cloud_patch, cutoff), 22u) \
    X(sizeof(((const npiq_cloud_patch *)0)->cutoff), 1u) \
    X(offsetof(npiq_cloud_patch, reso), 23u) \
    X(sizeof(((const npiq_cloud_patch *)0)->reso), 1u) \
    X(offsetof(npiq_cloud_patch, fenv), 24u) \
    X(sizeof(((const npiq_cloud_patch *)0)->fenv), 1u) \
    X(offsetof(npiq_cloud_patch, key), 25u) \
    X(sizeof(((const npiq_cloud_patch *)0)->key), 1u) \
    X(offsetof(npiq_cloud_patch, level), 26u) \
    X(sizeof(((const npiq_cloud_patch *)0)->level), 1u) \
    X(offsetof(npiq_cloud_patch, vel_sens), 27u) \
    X(sizeof(((const npiq_cloud_patch *)0)->vel_sens), 1u) \
    X(offsetof(npiq_cloud_patch, table), 28u) \
    X(sizeof(((const npiq_cloud_patch *)0)->table), 1u) \
    X(offsetof(npiq_cloud_patch, ref), 29u) \
    X(sizeof(((const npiq_cloud_patch *)0)->ref), 1u) \
    X(offsetof(npiq_cloud_patch, phase_reset), 30u) \
    X(sizeof(((const npiq_cloud_patch *)0)->phase_reset), 1u) \
    X(offsetof(npiq_cloud_patch, pad), 31u) \
    X(sizeof(((const npiq_cloud_patch *)0)->pad), 1u) \
    X(offsetof(npiq_cloud_patch, pmod), 32u) \
    X(sizeof(((const npiq_cloud_patch *)0)->pmod), 16u) \
    X(sizeof(npiq_cloud_sound), 52u) \
    X(offsetof(npiq_cloud_sound, own), 0u) \
    X(sizeof(((const npiq_cloud_sound *)0)->own), 1u) \
    X(offsetof(npiq_cloud_sound, factory), 1u) \
    X(sizeof(((const npiq_cloud_sound *)0)->factory), 1u) \
    X(offsetof(npiq_cloud_sound, pad), 2u) \
    X(sizeof(((const npiq_cloud_sound *)0)->pad), 2u) \
    X(offsetof(npiq_cloud_sound, patch), 4u) \
    X(sizeof(((const npiq_cloud_sound *)0)->patch), 48u) \
    X(sizeof(npiq_kit_set), 8u) \
    X(offsetof(npiq_kit_set, tune), 0u) \
    X(sizeof(((const npiq_kit_set *)0)->tune), 2u) \
    X(offsetof(npiq_kit_set, decay), 2u) \
    X(sizeof(((const npiq_kit_set *)0)->decay), 2u) \
    X(offsetof(npiq_kit_set, level), 4u) \
    X(sizeof(((const npiq_kit_set *)0)->level), 1u) \
    X(offsetof(npiq_kit_set, pan), 5u) \
    X(sizeof(((const npiq_kit_set *)0)->pan), 1u) \
    X(offsetof(npiq_kit_set, color), 6u) \
    X(sizeof(((const npiq_kit_set *)0)->color), 1u) \
    X(offsetof(npiq_kit_set, pad), 7u) \
    X(sizeof(((const npiq_kit_set *)0)->pad), 1u) \
    X(sizeof(npiq_track_signal), 8u) \
    X(offsetof(npiq_track_signal, gain2), 0u) \
    X(sizeof(((const npiq_track_signal *)0)->gain2), 1u) \
    X(offsetof(npiq_track_signal, pan), 1u) \
    X(sizeof(((const npiq_track_signal *)0)->pan), 1u) \
    X(offsetof(npiq_track_signal, echo), 2u) \
    X(sizeof(((const npiq_track_signal *)0)->echo), 1u) \
    X(offsetof(npiq_track_signal, reverb), 3u) \
    X(sizeof(((const npiq_track_signal *)0)->reverb), 1u) \
    X(offsetof(npiq_track_signal, pump), 4u) \
    X(sizeof(((const npiq_track_signal *)0)->pump), 1u) \
    X(offsetof(npiq_track_signal, mute), 5u) \
    X(sizeof(((const npiq_track_signal *)0)->mute), 1u) \
    X(offsetof(npiq_track_signal, pad), 6u) \
    X(sizeof(((const npiq_track_signal *)0)->pad), 2u) \
    X(sizeof(npiq_master_signal), 8u) \
    X(offsetof(npiq_master_signal, wear), 0u) \
    X(sizeof(((const npiq_master_signal *)0)->wear), 1u) \
    X(offsetof(npiq_master_signal, stage), 1u) \
    X(sizeof(((const npiq_master_signal *)0)->stage), 6u) \
    X(offsetof(npiq_master_signal, pad), 7u) \
    X(sizeof(((const npiq_master_signal *)0)->pad), 1u) \
    X(sizeof(npiq_fx_signal), 8u) \
    X(offsetof(npiq_fx_signal, echo_time), 0u) \
    X(sizeof(((const npiq_fx_signal *)0)->echo_time), 1u) \
    X(offsetof(npiq_fx_signal, echo_sync), 1u) \
    X(sizeof(((const npiq_fx_signal *)0)->echo_sync), 1u) \
    X(offsetof(npiq_fx_signal, echo_fb), 2u) \
    X(sizeof(((const npiq_fx_signal *)0)->echo_fb), 1u) \
    X(offsetof(npiq_fx_signal, echo_tone), 3u) \
    X(sizeof(((const npiq_fx_signal *)0)->echo_tone), 1u) \
    X(offsetof(npiq_fx_signal, echo_ret), 4u) \
    X(sizeof(((const npiq_fx_signal *)0)->echo_ret), 1u) \
    X(offsetof(npiq_fx_signal, rev_decay), 5u) \
    X(sizeof(((const npiq_fx_signal *)0)->rev_decay), 1u) \
    X(offsetof(npiq_fx_signal, rev_damp), 6u) \
    X(sizeof(((const npiq_fx_signal *)0)->rev_damp), 1u) \
    X(offsetof(npiq_fx_signal, rev_ret), 7u) \
    X(sizeof(((const npiq_fx_signal *)0)->rev_ret), 1u) \
    X(sizeof(npiq_pump_signal), 8u) \
    X(offsetof(npiq_pump_signal, key), 0u) \
    X(sizeof(((const npiq_pump_signal *)0)->key), 1u) \
    X(offsetof(npiq_pump_signal, depth), 1u) \
    X(sizeof(((const npiq_pump_signal *)0)->depth), 1u) \
    X(offsetof(npiq_pump_signal, attack), 2u) \
    X(sizeof(((const npiq_pump_signal *)0)->attack), 1u) \
    X(offsetof(npiq_pump_signal, hold), 3u) \
    X(sizeof(((const npiq_pump_signal *)0)->hold), 1u) \
    X(offsetof(npiq_pump_signal, release), 4u) \
    X(sizeof(((const npiq_pump_signal *)0)->release), 1u) \
    X(offsetof(npiq_pump_signal, pad), 5u) \
    X(sizeof(((const npiq_pump_signal *)0)->pad), 3u) \
    X(sizeof(npiq_pattern), 2792u) \
    X(offsetof(npiq_pattern, trk), 0u) \
    X(sizeof(((const npiq_pattern *)0)->trk), 2448u) \
    X(offsetof(npiq_pattern, kit_drag10), 2448u) \
    X(sizeof(((const npiq_pattern *)0)->kit_drag10), 16u) \
    X(offsetof(npiq_pattern, kit_rico), 2464u) \
    X(sizeof(((const npiq_pattern *)0)->kit_rico), 64u) \
    X(offsetof(npiq_pattern, kit_jitter), 2528u) \
    X(sizeof(((const npiq_pattern *)0)->kit_jitter), 8u) \
    X(offsetof(npiq_pattern, kit_drop), 2536u) \
    X(sizeof(((const npiq_pattern *)0)->kit_drop), 8u) \
    X(offsetof(npiq_pattern, kit), 2544u) \
    X(sizeof(((const npiq_pattern *)0)->kit), 64u) \
    X(offsetof(npiq_pattern, fm_sound), 2608u) \
    X(sizeof(((const npiq_pattern *)0)->fm_sound), 76u) \
    X(offsetof(npiq_pattern, cloud_sound), 2684u) \
    X(sizeof(((const npiq_pattern *)0)->cloud_sound), 52u) \
    X(offsetof(npiq_pattern, signal), 2736u) \
    X(sizeof(((const npiq_pattern *)0)->signal), 32u) \
    X(offsetof(npiq_pattern, master), 2768u) \
    X(sizeof(((const npiq_pattern *)0)->master), 8u) \
    X(offsetof(npiq_pattern, fx), 2776u) \
    X(sizeof(((const npiq_pattern *)0)->fx), 8u) \
    X(offsetof(npiq_pattern, pump), 2784u) \
    X(sizeof(((const npiq_pattern *)0)->pump), 8u) \
    X(sizeof(npiq_scene), 44u) \
    X(offsetof(npiq_scene, drag10), 0u) \
    X(sizeof(((const npiq_scene *)0)->drag10), 8u) \
    X(offsetof(npiq_scene, kit_drag10), 8u) \
    X(sizeof(((const npiq_scene *)0)->kit_drag10), 16u) \
    X(offsetof(npiq_scene, jitter), 24u) \
    X(sizeof(((const npiq_scene *)0)->jitter), 4u) \
    X(offsetof(npiq_scene, kit_jitter), 28u) \
    X(sizeof(((const npiq_scene *)0)->kit_jitter), 8u) \
    X(offsetof(npiq_scene, cents), 36u) \
    X(sizeof(((const npiq_scene *)0)->cents), 4u) \
    X(offsetof(npiq_scene, wear), 40u) \
    X(sizeof(((const npiq_scene *)0)->wear), 1u) \
    X(offsetof(npiq_scene, mutes), 41u) \
    X(sizeof(((const npiq_scene *)0)->mutes), 1u) \
    X(offsetof(npiq_scene, version), 42u) \
    X(sizeof(((const npiq_scene *)0)->version), 1u) \
    X(offsetof(npiq_scene, pad), 43u) \
    X(sizeof(((const npiq_scene *)0)->pad), 1u)

#endif
