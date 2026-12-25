#!/usr/bin/env python3
"""Destruction Derby (DOS, Reflections / Psygnosis 1995) lift driver.

DD.EXE is one Watcom C/C++ 32-bit program for DOS/4GW (DOS4GW.EXE is loose
beside it). pcrecomp's LE front end (tools/le/le_parse.py) lays the objects out
at LOAD_BASE with every fixup applied; disasm32 finds the functions, lift32
lifts them with dos=True (int, port I/O, cli/sti and segment loads call the DOS
host, runtime/dos32), and generate.py writes the chunks. The driver is Jagged
Alliance's, from Syndicate's.

Output goes to src/recomp/gen/dd/, which is gitignored: it is derived from the
game binary and never distributed.

    py -3 run_lift.py [--game game]
"""
import argparse
import bisect
import hashlib
import json
import os
import subprocess
import sys
import time

_HERE = os.path.dirname(os.path.abspath(__file__))
_PC = os.path.join(os.environ.get('PCRECOMP') or os.path.join(_HERE, '..', 'pcrecomp'), 'tools')
sys.path.insert(0, os.path.join(_PC, 'lift'))
sys.path.insert(0, os.path.join(_PC, 'le'))

from capstone import Cs, CS_ARCH_X86, CS_MODE_32            # noqa: E402
from generate import (LinearInstruction,                     # noqa: E402
                      linear_disassemble_function, lift_function_linear, write_chunk)
from le_parse import LEImage, code_pointers, to_pe          # noqa: E402
from lift32 import Lifter                                   # noqa: E402
from recover import recover_functions                       # noqa: E402

# Where the LE objects go in guest memory: above conventional memory and the
# VGA window, as in Theme Park.
LOAD_BASE = 0x400000

# The program this lift knows, byte for byte: DD.EXE as the USA CD's DD.ZIP holds it.
PROGS = {'dd': ('derby/DD.EXE', '0d3f00a814cffd6efd1ae28cfded7bc72239475d')}

# Unrolled loops the program enters in the middle: it works out how many steps it needs and calls or
# jumps to the address that many steps before the end. (first step, end, a step's size.) Every step
# is an entry.
UNROLLED = [
    (0x40FF15, 0x4100F5, 6),      # a flat span, 4 pixels a step (jmp at 0x40FF12)
    (0x41461D, 0x41551D, 12),     # scaled pictures, a pixel a step: plain,
    (0x41551E, 0x4167DE, 15),     # with holes,
    (0x4167DF, 0x4185DF, 24),     # and blended through the color table (calls at 0x4144F2 to 0x4145EA)
    (0x4185E0, 0x4187C0, 6),      # a filled rectangle's row, 4 pixels a step (call at 0x414080)
    (0x4187C1, 0x418B81, 12),     # a copied rectangle's row, the same (calls at 0x4142D4 to 0x41432C)
    (0x456D79, 0x459439, 31),     # the ground's span, a pixel a step (calls at 0x456D62 and 0x456D76)
]

# Dwords of its own code the program writes, which the lift reads from memory: the texture's address
# in the span drawer at 0x410373; each step's source offset in the scaled pictures (0x4144A9 on);
# each step's screen offset in the ground's span, which 0x456BD3 sets for the camera's tilt.
PATCHED = {0x4103A6} | {s + 2 for lo, hi, n in UNROLLED[1:4] for s in range(lo, hi, n)} \
    | set(range(0x456D92, 0x459439, 31))

# The ground's drawer (0x456D5F) ends a span by planting a RET on the first byte of the step after it,
# calls the step the span starts at, and puts the byte back. Each of these steps looks before it runs.
PLANTED_RET = set(range(0x456D79, 0x459439, 31))

# Functions the host takes over (src/runtime): address -> C name. The host's
# function gets the lifted one, to call or not.
OVERRIDES = {'dd': {
    # The Miles Sound System (AIL 3), taken over at the AIL_ functions the game
    # calls: pcrecomp's runtime/dos32/mss.c. Found by the usage strings each one
    # logs ("AIL_start_sample(0x%X)"). AIL_startup, the preferences and the
    # timers stay the game's own copy.
    0x0040150F: 'mss_install_dig_file',     # AIL_install_DIG_INI(): this version returns the driver
    0x00401754: 'mss_allocate_sample',
    0x004019A5: 'mss_init_sample',
    0x00401A12: 'mss_set_sample_file',
    0x00401C1C: 'mss_start',
    0x00401D63: 'mss_end',
    0x00401DD0: 'mss_set_rate',
    0x00401E46: 'mss_set_volume',
    0x00401EBC: 'mss_set_pan',
    0x00401F32: 'mss_set_loop_count',
    0x00401FA8: 'mss_status',
    0x00437378: 'dd_queued',                # how many steps wait there
    0x004373E3: 'dd_step',                  # takes one simulation step from the queue
    0x00413D59: 'dd_show',                  # copies the finished picture to the screen, once a frame
    # What the game draws with, for more pixels, more view and more pictures (src/runtime/picture.c).
    0x0040EB28: 'dd_project_model',         # a model's corners to the screen
    0x00413653: 'dd_project_one',           # one corner
    0x0040F436: 'dd_flat',                  # a triangle in one color, its corners in 0x4785F8 on
    0x0040F3D8: 'dd_flat_model',            # the same, its corners by number
    0x0040F7CE: 'dd_tex',                   # a textured triangle
    0x0040F770: 'dd_tex_model',
    0x00414035: 'dd_rect',                  # a filled rectangle
    0x00413F2E: 'dd_copy',                  # a copied one
    0x0041408C: 'dd_stretch',               # a stretched one
    0x00454DCC: 'dd_ground_tiles',
    0x00454AA9: 'dd_ground_flat',
    0x00451945: 'dd_background',            # sky and ground
    0x00451B38: 'dd_list',                  # the finished picture out, the next one drawn
    0x00413CD6: 'dd_blank',
    0x0042EFB2: 'dd_pause',                 # the pause menu, a loop of its own
    0x0043DF5C: 'dd_camera',                # the planes that bound the view
    0x004345B4: 'dd_not_between',           # plays a sound
    0x00412594: 'dd_not_between',           # looks after the disc's music, once a picture
    0x0041962D: 'dd_draw',                  # a race's picture: builds the list, then 0x451B38
}}


def head_disassemble_function(md, code, cs, start, end, heads):
    """Decode only at disasm32's instruction heads in [start, end): Watcom
    keeps switch tables in the code object, which a linear sweep would decode."""
    lo, hi = bisect.bisect_left(heads, start), bisect.bisect_left(heads, end)
    insns, leaders = [], {start}
    for h in heads[lo:hi]:
        i = next(md.disasm(code[h - cs:h - cs + 16], h, count=1), None)
        if i is None:
            continue
        li = LinearInstruction(i)
        if insns and insns[-1].end_address != h:
            leaders.add(h)
        insns.append(li)
        if li.is_cond_jump or li.is_uncond_jump:
            t = li.get_branch_target()
            if t and start <= t < end:
                leaders.add(t)
            leaders.add(li.end_address)
    return insns, leaders


def bound_le(data):
    """A DOS/4GW program may have the program bound in after the extender: the outer MZ is the
    extender, and the program's own MZ + LE (whose offsets count from that MZ)
    follow its image. Returns the program's file."""
    import struct
    lfa = struct.unpack_from('<I', data, 0x3C)[0]
    if data[lfa:lfa + 2] in (b'LE', b'LX'):
        return data
    at = data.find(b'MZ', 2)
    while at >= 0:
        inner = struct.unpack_from('<I', data, at + 0x3C)[0]
        if data[at + inner:at + inner + 2] in (b'LE', b'LX'):
            print('[*] bound program at 0x%X (LE at 0x%X)' % (at, at + inner))
            return data[at:]
        at = data.find(b'MZ', at + 2)
    sys.exit('run_lift: no LE program in %d bytes' % len(data))


def close_targets(md, code, cs, ce, fns, heads):
    """Entries for every branch or call target no function covers. disasm32 cuts a function where
    another entry starts, and a jump over the cut (the join after a switch: 0x407134) then has
    nothing to land on. Such an entry runs to the end of the function it lies in."""
    known, headset, work = {a for a, _ in fns}, set(heads), list(fns)
    added = []
    while work:
        new = set()
        for a, e in work:
            insns = head_disassemble_function(md, code, cs, a, e, heads)[0]
            if insns and insns[-1].mnemonic not in ('ret', 'retf', 'iretd', 'jmp'):
                t = insns[-1].end_address                 # runs on past where it was cut
                if t >= e and t not in known and t in headset:
                    new.add(t)
            for i in insns:
                t = i.get_branch_target() if i.mnemonic[0] == 'j' or i.mnemonic == 'call' else None
                if t and cs <= t < ce and t not in known and t in headset and (i.mnemonic == 'call' or not a <= t < e):
                    new.add(t)
        allf = sorted(set(fns) | set(added))
        work = [(t, min([e for a, e in allf if a < t < e] or [min([a for a, _ in allf if a > t] or [ce])])) for t in sorted(new)]
        added += work
        known |= new
    return added


def write_image(path, img, base, stack):
    with open(path, 'w', newline='\n') as f:
        f.write('/* Destruction Derby recomp - AUTO-GENERATED from the game: never distribute */\n'
                '#include <stdint.h>\n'
                'const uint32_t recomp_image_base = 0x%08Xu;\n'
                'const uint32_t recomp_image_size = %du;\n'
                'const uint32_t recomp_image_stack = 0x%08Xu;\n'
                'const uint8_t recomp_image[] = {\n' % (base, len(img), stack))
        for i in range(0, len(img), 32):
            f.write(','.join(str(b) for b in img[i:i + 32]) + ',\n')
        f.write('};\n')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('prog', nargs='?', default='dd', choices=sorted(PROGS))
    ap.add_argument('--game', default=os.path.join(_HERE, 'game'))
    ap.add_argument('--split', type=int, default=400)
    args = ap.parse_args()
    rel, want = PROGS[args.prog]
    args.exe = os.path.join(args.game, rel)
    args.catalog = os.path.join(_HERE, 'analysis', args.prog + '_funcs.json')
    args.out = os.path.join(_HERE, 'src', 'recomp', 'gen', args.prog)

    data = open(args.exe, 'rb').read()
    sha = hashlib.sha1(data).hexdigest()
    print('[*] %s: SHA-1 %s' % (os.path.basename(args.exe), sha))
    if sha != want:
        sys.exit('run_lift: this is not the %s this lift knows (%s)' % (rel, want))
    le = LEImage(bound_le(data))
    img, lo, objs, relocs = le.build(LOAD_BASE)
    entry, stack = le.entry(objs), le.stack(objs)
    code_obj = next(o for o in objs if o['flags'] & 0x4)
    cs, ce = code_obj['addr'], code_obj['addr'] + code_obj['vsize']
    code = bytes(img[cs - lo:ce - lo])
    seeds = code_pointers(objs, relocs, img, lo)
    print('[*] LE: %d objects, %d fixups, code 0x%08X-0x%08X, entry 0x%08X, %d code pointers'
          % (len(objs), len(relocs), cs, ce, entry, len(seeds)))

    os.makedirs(os.path.dirname(args.catalog), exist_ok=True)
    if not os.path.exists(args.catalog):
        print('[*] no catalog yet: running disasm32')
        work = os.path.join(_HERE, 'work')
        os.makedirs(work, exist_ok=True)
        pe_path, seed_path = os.path.join(work, args.prog + '_pe.exe'), os.path.join(work, args.prog + '_seeds.json')
        open(pe_path, 'wb').write(to_pe(img, lo, objs, relocs, entry))
        json.dump(['0x%x' % s for s in seeds], open(seed_path, 'w'))
        subprocess.run([sys.executable, os.path.join(_PC, 'disasm', 'disasm32.py'), pe_path,
                        '--full', '--seed-functions', seed_path, '--output', args.catalog], check=True)
    cat = json.load(open(args.catalog, encoding='utf-8'))
    fns = sorted((f['address'], min(f['end'], ce)) for f in cat['functions'] if cs <= f['address'] < ce)
    heads = sorted({i['address'] for f in cat['functions'] for b in f['blocks'] for i in b['instructions']})
    del cat
    print('[*] disasm32: %d functions, %d instruction heads' % (len(fns), len(heads)))
    starts = {a for a, _ in fns}
    # code_pointers keeps only fixups in tables; Watcom code registers
    # callbacks with `mov [x], offset fn` operands, which it leaves out. Take an
    # operand's target too when it starts right after a ret or padding.
    imms = {r['target'] for r in relocs if r['type'] == 7 and cs <= r['at'] < ce and cs < r['target'] < ce
            and code[r['target'] - cs - 1] in (0xC3, 0x90, 0x00, 0xCB)}
    extra = recover_functions(code, cs, ce, fns, forced=sorted(s for s in set(seeds) | imms if s not in starts))
    md1 = Cs(CS_ARCH_X86, CS_MODE_32)
    interior = set()
    for h in heads:
        i = next(md1.disasm(code[h - cs:h - cs + 16], h, count=1), None)
        if i is not None:
            interior.update(range(h + 1, h + i.size))
    extra = [e for e in extra if e[0] not in interior]
    # disasm32 itself can start a function inside another's instruction
    # (Syndicate's 0x408DC3, the last byte of a jcc): such an entry is dropped,
    # and a function it cut short runs on to where the dropped one ended.
    # (Only instructions that are not themselves an entry count: a dropped
    # entry's first instruction can straddle the real one after it.)
    inside = set()
    for h in heads:
        if h in starts:
            continue
        i = next(md1.disasm(code[h - cs:h - cs + 16], h, count=1), None)
        if i is not None:
            inside.update(range(h + 1, h + i.size))
    bogus = {a: e for a, e in fns if a in inside}
    if bogus:
        print('[*] dropped %d entries inside instructions' % len(bogus))
        fns = [(a, bogus.get(e, e)) for a, e in fns if a not in bogus]
    print('[*] recovered %d more entries' % len(extra))
    fns = sorted(set(fns) | set(extra))
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = True
    joins = close_targets(md, code, cs, ce, fns, heads)
    print('[*] %d more entries for branches into the middle of a function' % len(joins))
    fns = sorted(set(fns) | set(joins))
    # The unrolled loops: every step a function that runs on into the next.
    for first, last, n in UNROLLED:
        steps = set(range(first, last, n))
        end = last                       # the code after the last step, to its ret
        for i in md.disasm(code[last - cs:], last):
            end = i.address + i.size
            if i.mnemonic == 'ret':
                break
        sweep = [i.address for i in md.disasm(code[first - cs:end - cs], first)]
        if not steps <= set(sweep):
            sys.exit('run_lift: the unrolled loop at 0x%X is not in steps of %d' % (first, n))
        heads = sorted({h for h in heads if not first <= h < end} | set(sweep))
        fns = [(a, first if a < first < e else e) for a, e in fns if not first <= a < end]
        fns += [(s, s + n) for s in steps] + [(last, end)]
    fns.sort()
    known = {a for a, _ in fns}

    call_pop = {a for a in known if 0x58 <= code[a - cs] <= 0x5F}
    # The span drawer carries fractions from add to adc across a mov and an inc.
    lifter = Lifter(lifted=known, dos=True, call_pop=call_pop, patch_sites=PATCHED, precise_carry=True, precise_sbb=True)
    os.makedirs(args.out, exist_ok=True)
    for fn in os.listdir(args.out):
        if fn.startswith('recomp_') and fn.endswith('.c'):
            os.remove(os.path.join(args.out, fn))
    entries, chunk, idx, errors, t0 = [], [], 0, 0, time.time()
    seen = set()
    for addr, end in fns:
        if addr in seen:
            continue
        seen.add(addr)
        name = 'sub_%08X' % addr
        try:
            insns, leaders = head_disassemble_function(md, code, cs, addr, end, heads)
            if not insns:
                insns, leaders = linear_disassemble_function(md, code, cs, addr, end)
            body = (lift_function_linear(lifter, name, insns, leaders, addr) if insns
                    else 'void %s(void) { }\n' % name)
            if addr in PLANTED_RET:
                label = 'L_%08X:\n' % addr
                if body.count(label) != 1:
                    raise ValueError('no place for the planted ret')
                body = body.replace(label, label + '    if (MEM8(0x%08Xu) == 0xC3) { esp += 4; RECOMP_REGS_OUT(); return; }\n' % addr)
            fn = OVERRIDES[args.prog].get(addr)
            if fn:
                body = body.replace('void %s(void)' % name, 'void %s_lifted(void)' % name, 1)
                body += ('\nvoid %s(void (*lifted)(void));\nvoid %s(void) { %s(%s_lifted); }\n' % (fn, name, fn, name))
            chunk.append((body, addr, name))
        except Exception as e:                              # noqa: BLE001 -- counted
            chunk.append(('/* ERROR %s: %s */\nvoid %s(void) {}\n' % (name, e, name), addr, name))
            errors += 1
        entries.append((addr, name))
        if len(chunk) >= args.split:
            write_chunk(args.out, idx, chunk)
            idx += 1
            chunk = []
    if chunk:
        write_chunk(args.out, idx, chunk)
        idx += 1

    with open(os.path.join(args.out, 'recomp_funcs.h'), 'w', newline='\n') as f:
        f.write('/* Destruction Derby recomp - AUTO-GENERATED */\n#pragma once\n#include <stdint.h>\n\n')
        for n in sorted({n for _, n in entries}):
            f.write('void %s(void);\n' % n)
    with open(os.path.join(args.out, 'recomp_dispatch.c'), 'w', newline='\n') as f:
        f.write('/* Destruction Derby recomp - AUTO-GENERATED */\n'
                '#include "recomp_types.h"\n#include "recomp_funcs.h"\n\n'
                'const recomp_dispatch_entry_t recomp_dispatch_table[] = {\n')
        for a, n in sorted(entries):
            f.write('    { 0x%08Xu, %s },\n' % (a, n))
        f.write('};\nconst uint32_t recomp_dispatch_count = %d;\n' % len(entries))
        f.write('const uint32_t recomp_entry_va = 0x%08Xu;\n' % entry)
    write_image(os.path.join(args.out, 'image_data.c'), img, lo, stack)

    lines = sum(sum(1 for _ in open(os.path.join(args.out, fn), encoding='utf-8', errors='replace'))
                for fn in os.listdir(args.out) if fn.startswith('recomp_'))
    print('=' * 60)
    print('  functions %d   errors %d   files %d   lines %s   %.1fs'
          % (len(entries), errors, idx, format(lines, ','), time.time() - t0))
    print('=' * 60)


if __name__ == '__main__':
    main()
