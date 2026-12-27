# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - tests for target_cost.py on hand-written pi32v2 disassembly (python3 -I -m unittest).
import importlib.util
import os
import unittest

_here = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("target_cost", os.path.join(_here, "target_cost.py"))
tc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(tc)

# A render loop calling a leaf twice per frame, a leaf with an if/else, and a tail call.
GOOD = """
x.elf:\tfile format ELF32-pi32v2

Disassembly of section .text:
init:
   50000:    c0 ea 1e 00       \tgoto 60 <leaf : 50040 >


render:
   50004:    77 04             \t[--sp] = {rets, r7-r4}
   50008:    24 16             \tr4 = r2
   50018:    89 84             \tr1 = sp + 4
   5001e:    80 ea 30 00       \tcall 96 <leaf : 50040 >
   50022:    71 d6             \tr1 = r7  #
   50024:    00 21             \t\t r0 = [sp+4]
   50026:    80 ea c7 00       \tcall 398 <leaf : 50040 >
   50034:    d0 61             \t[r5+4] = r0
   50038:    04 ea ee ff       \tif (--r4 != 0) goto -36 <render+0x14 : 50018 >
   5003e:    57 04             \t{pc, r7-r4} = [sp++]


leaf:
   50040:    3f e5 32 34       \tr3 = r3 * r4 (f)
   50044:    13 e9 80 14       \tiff (r3 u>= r4) {
   50048:    36 16             \t\tr6 = r3
                               \t} else {
   5004a:    56 e1 00 34       \t\tr6 = r3 ^ 0x80000000
                               \t}
   5004e:    f4 e1 10 32       \tr3 = r1 / r2 (u)
   50052:    80 00             \trts
"""


def funcs_of(text):
    return tc.parse(text)


class Classify(unittest.TestCase):
    def test_classes(self):
        cases = {
            "[--sp] = {rets, r7-r4}": ("push", 5),
            "{pc, r7-r4} = [sp++]": ("return", 5),
            "{r4, r3} = [r0+]": ("load", 1),
            "r4 = [r0+8] ": ("load", 1),
            "d[r0+0] = r3_r2": ("store", 1),
            "[r5+4] = r0": ("store", 1),
            "r3 = r3 * r4 (f)": ("float", 1),
            "r0 = ftoi(r0) (trunc)": ("float", 1),
            "r3 = r1 / r2 (u)": ("div", 1),
            "r1_r0 = r1 * r0 (u)": ("mul64", 1),
            "call 96 <leaf : 50040 >": ("call", 1),
            "if (--r4 != 0) goto -36 <render+0x14 : 50018 >": ("branch", 1),
            "rts": ("return", 1),
            "r3 ^= r5": ("alu", 1),
            "r1 = r7  #": ("alu", 1),
            "sp += -8": ("alu", 1),
        }
        for text, want in cases.items():
            self.assertEqual(tc.classify(text), want, text)


class Parse(unittest.TestCase):
    def test_functions_and_skipped_brace_lines(self):
        f = funcs_of(GOOD)
        self.assertEqual(sorted(f), ["init", "leaf", "render"])
        self.assertEqual(len(f["leaf"]), 6)          # the two brace-only lines carry no address
        self.assertEqual(len(f["render"]), 10)


class PerFrame(unittest.TestCase):
    def test_loop_body_and_callees(self):
        f = funcs_of(GOOD)
        leaf = sum(tc.insn_cost(t)[1] for _, t in f["leaf"])
        self.assertEqual(leaf, 1 + 2 + 1 + 1 + 16 + 2)
        total, rows, classes = tc.per_frame_cost(f, "render", {})
        body = [t for a, t in f["render"] if 0x50018 <= a <= 0x50038]
        own = sum(tc.insn_cost(t)[1] for t in body)
        self.assertEqual(total, own + 2 * leaf)      # the leaf is called twice a frame
        self.assertEqual(sum(classes.values()), total)
        self.assertNotIn("push", classes)            # the prologue is outside the loop

    def test_tail_call_followed(self):
        f = funcs_of(GOOD)
        leaf = sum(tc.insn_cost(t)[1] for _, t in f["leaf"])
        init = sum(tc.insn_cost(t)[1] for _, t in f["init"])
        self.assertEqual(tc.func_cost(f, "init", {}), init + leaf)

    def test_no_loop_fails(self):
        with self.assertRaisesRegex(tc.CostError, "expected one loop"):
            tc.per_frame_cost(funcs_of(GOOD), "leaf", {})

    def test_unknown_call_fails(self):
        text = GOOD.replace("call 398 <leaf : 50040 >", "call 398 <missing : 50100 >")
        with self.assertRaisesRegex(tc.CostError, "not in the disassembly"):
            tc.per_frame_cost(funcs_of(text), "render", {})

    def test_indirect_call_fails(self):
        text = GOOD.replace("call 398 <leaf : 50040 >", "call r3")
        with self.assertRaisesRegex(tc.CostError, "indirect"):
            tc.per_frame_cost(funcs_of(text), "render", {})

    def test_fpu_second_half_is_not_a_call(self):
        # plan 07-04: "3f e5" + "c0 00" is one FPU instruction; objdump decodes the second half as "call r0"
        text = GOOD.replace("   50052:    80 00             \trts",
                            "   50050:    3f e5              <unknown instruction>\n"
                            "   50052:    c0 00             \tcall r0\n"
                            "   50054:    80 00             \trts")
        f = funcs_of(text)
        self.assertIn((0x50052, tc.FPU_OP), f["leaf"])
        tc.per_frame_cost(f, "render", {})   # no indirect call

    def test_loop_in_callee_needs_trips(self):
        text = GOOD.replace("   50052:    80 00             \trts",
                            "   50050:    04 ea ee ff       \tif (--r5 != 0) goto -8 <leaf+0x4 : 50044 >\n"
                            "   50052:    80 00             \trts")
        f = funcs_of(text)
        with self.assertRaisesRegex(tc.CostError, "give --trips leaf=N"):
            tc.per_frame_cost(f, "render", {})
        once = sum(tc.insn_cost(t)[1] for _, t in f["leaf"])
        total, _, classes = tc.per_frame_cost(f, "render", {"leaf": 4})
        body = [t for a, t in f["render"] if 0x50018 <= a <= 0x50038]
        own = sum(tc.insn_cost(t)[1] for t in body)
        self.assertEqual(total, own + 2 * 4 * once)
        self.assertEqual(sum(classes.values()), total)


# a jump table as the pi32v2 clang emits it (plan 04-02): "tbb [r0]", a local .GJT label, the table's bytes, the cases
JTAB = """
sw:
   50000:    00 01             \ttbb [r0]


.GJTIS6_0_0_:
   50002:    02     < 2 : 0x2 >
   50003:    04     < 4 : 0x4 >
   50004:    40 20             \tr0 = 0
   50006:    04 82             \tgoto 4 <.GJTIE6_0_0_+0x8 : 5000c >
   50008:    41 20             \tr0 = 1
   5000a:    04 80             \tgoto 0 <.GJTIE6_0_0_+0x8 : 5000c >
   5000c:    c1 21             \tr1 += 1
   5000e:    89 e9 f8 01       \tif (r1 < r9) goto -16 <.GJTIE6_0_0_+0x0 : 50004 >
   50012:    80 00             \trts
"""


class JumpTables(unittest.TestCase):
    def test_labels_stay_in_the_function(self):
        f = funcs_of(JTAB)
        self.assertEqual(sorted(f), ["sw"])
        self.assertEqual([a for a, _ in f["sw"]][-1], 0x50012)

    def test_jumps_to_table_labels_are_local(self):
        f = funcs_of(JTAB)
        self.assertEqual(tc.loops_of("sw", f["sw"]), [(0x50004, 0x5000e)])

    def test_table_branch_costs_the_whole_function(self):
        f = funcs_of(JTAB.replace("   5000e:    89 e9 f8 01       \tif (r1 < r9) goto -16 <.GJTIE6_0_0_+0x0 : 50004 >\n",
                                  ""))
        self.assertIsNone(tc.successors(f, "sw"))
        whole = sum(tc.insn_cost(t)[1] for _, t in f["sw"])
        self.assertEqual(tc.func_cost(f, "sw", {}), whole)


if __name__ == "__main__":
    unittest.main()


# A block function: an outer loop (bound 4) around an inner loop (bound 3) that calls a leaf.
BLOCK = """
blk:
   50000:    00 41             \tr0 = 0
   50002:    00 41             \tr1 = 0
   50004:    80 ea 30 00       \tcall 96 <leaf2 : 50040 >
   50008:    04 ea ee ff       \tif (--r4 != 0) goto -8 <blk+0x2 : 50002 >
   5000c:    04 ea ee ff       \tif (--r5 != 0) goto -12 <blk+0x0 : 50000 >
   50010:    80 00             \trts


leaf2:
   50040:    00 41             \tr0 = 1
   50042:    80 00             \trts
"""


class PerBlock(unittest.TestCase):
    def test_nesting(self):
        f = funcs_of(BLOCK)
        total, rows, classes = tc.per_block_cost(f, "blk", [4, 3], {})
        # r0 = 0 and the outer branch: x4; r1, call, inner branch: x12; rts once; leaf (1 + 2) x12
        want = 1 * 4 + 2 * 4 + (1 + 2 + 2) * 12 + 2 + (1 + 2) * 12
        self.assertEqual(total, want)

    def test_wrong_loop_count(self):
        with self.assertRaises(tc.CostError):
            tc.per_block_cost(funcs_of(BLOCK), "blk", [4], {})

    def test_close_line_target(self):
        text = "f:\n   50000:    96 e8 00 80       \tif (r6 != r0) {\n   50004:    80 ea 42 03       \t\tcall 1668\n" \
               "                               \t} <g : 50884 >\n   50008:    80 00             \trts\n\n\ng:\n" \
               "   50884:    80 00             \trts\n"
        f = funcs_of(text)
        self.assertEqual([t for _, k, t, _ in tc.transfers("f", f["f"])], ["g"])

    def test_total_bound(self):
        f = funcs_of(BLOCK)
        # the inner loop as a total of 5 in the block: r1, call, branch and leaf x5, not x12
        total, rows, classes = tc.per_block_cost(f, "blk", ["4", "@5"], {})
        want = 1 * 4 + 2 * 4 + (1 + 2 + 2) * 5 + 2 + (1 + 2) * 5
        self.assertEqual(total, want)

    def test_fixed_callee(self):
        f = funcs_of(BLOCK)
        # leaf2 given 10 cycles a call, not walked: 10 x 12 calls in place of (1 + 2) x 12
        total, rows, classes = tc.per_block_cost(f, "blk", [4, 3], {}, {"leaf2": 10})
        want = 1 * 4 + 2 * 4 + (1 + 2 + 2) * 12 + 2 + 10 * 12
        self.assertEqual(total, want)
        self.assertEqual(classes["fixed"], 120)
        self.assertEqual(sum(classes.values()), total)

    def test_call_bound(self):
        f = funcs_of(BLOCK)
        # the call of leaf2 bounded at 5 a block: the call itself and leaf2 x5; the loops' other insns x12 / x4
        total, rows, classes = tc.per_block_cost(f, "blk", [4, 3], {}, None, {"leaf2": 5})
        want = 1 * 4 + 2 * 4 + (1 + 2) * 12 + 2 * 5 + 2 + (1 + 2) * 5
        self.assertEqual(total, want)


# A loop-free callee with two arms: a cheap one (1 insn) and a dear one (3 insns, one in an 'if (c) {' block); the
# early return is shared, laid out before the arms and reached by a backward goto (not a loop).
DIAMOND = """
top:
   50000:    80 ea 30 00       \tcall 96 <arms : 50040 >
   50004:    80 00             \trts


arms:
   50040:    01 4b             \tif (r2 == 0) goto 8 <arms+0x8 : 50048 >
   50042:    00 41             \tr0 = 1
   50044:    08 80             \tgoto 10 <arms+0xE : 5004e >
   50046:    80 00             \trts
   50048:    00 41             \tr0 = 2
   5004a:    00 41             \tr1 = 2
   5004c:    96 e8 00 80       \tif (r6 != r0) {
   50050:    00 41             \t\tr3 = r1 * r1
                               \t}
   50052:    ff ea bc fb       \tgoto -14 <arms+0x6 : 50046 >
"""


class Paths(unittest.TestCase):
    def test_costliest_path(self):
        f = funcs_of(DIAMOND)
        self.assertIsNotNone(tc.successors(f, "arms"))      # the backward goto is no loop
        self.assertEqual(f.cond["arms"], {0x50050})
        # if-goto 2, r0 1, r1 1, if-block 2, r3 (mul) 1, goto 2, rts 2 = 11; the cheap arm: 2 + 1 + 2 + 2 = 7
        total, rows, classes = tc.per_block_cost(f, "top", [], {})
        self.assertEqual(total, 2 + 2 + 11)

    def test_loop_still_needs_trips(self):
        text = DIAMOND.replace("goto -14 <arms+0x6 : 50046 >", "goto -18 <arms+0x0 : 50040 >")
        f = funcs_of(text)
        self.assertIsNone(tc.successors(f, "arms"))
        with self.assertRaises(tc.CostError):
            tc.per_block_cost(f, "top", [], {})


# a dispatch: two conditional tail calls and a last plain one; the costliest path takes one callee only
DISPATCH = """
top2:
   50000:    80 ea 30 00       \tcall 96 <disp : 50040 >
   50004:    80 00             \trts


disp:
   50040:    01 4b             \tif (r2 == 0) goto 32 <big : 50080 >
   50042:    01 4b             \tif (r2 == 1) goto 64 <small : 500a0 >
   50044:    08 80             \tgoto 96 <small : 500a0 >


big:
   50080:    00 41             \tr0 = 1
   50082:    00 41             \tr0 = 1
   50084:    00 41             \tr0 = 1
   50086:    80 00             \trts


small:
   500a0:    80 00             \trts
"""


class Dispatch(unittest.TestCase):
    def test_one_callee_on_the_path(self):
        f = funcs_of(DISPATCH)
        # call 2 + rts 2; disp's paths: taken to big 2 + 5 = 7; to small 2 + 2 + 2 = 6; through both branches to the
        # last small 2 + 2 + 2 + 2 = 8. The costliest is 8, not every callee summed (2 + 5 + 2 + 2 + 2 + 2 = 15)
        total, rows, classes = tc.per_block_cost(f, "top2", [], {})
        self.assertEqual(total, 2 + 2 + 8)
