#!/usr/bin/env python3
"""Lift a 32-bit Windows game into gen/: src/*.c and include/*.h. Needs the packages in tools/requirements.txt."""
import argparse
import os
import re
import sys
from collections import defaultdict

PER_FILE = 60000        # lines of C in one file, so a compiler never needs gigabytes
LOCALS = ('_fpu_cmp', '_cf', '_df', '_flag_a', '_flag_b', '_flag_k')


def copied_routines(dis, text, base):
    """Routines copied by `mov ecx, LENGTH; mov esi, SOURCE; mov edi, ebx; rep movsb`, then patched through ebx: {source: (length, dword sites, byte sites)}."""
    found = {}
    for m in re.finditer(rb'\xb9(....)\xbe(....)(?:\x8b\xfb)\xf3\xa4', text, re.S):
        length, source = (int.from_bytes(g, 'little') for g in m.groups())
        dwords, bytes_, second, bias = set(), set(), None, source
        end = min(len(text), m.end() + 0x800)
        ecx = None
        for insn in dis.md.disasm(text[m.end():end], base + m.end()):
            if insn.mnemonic == 'leave' or insn.mnemonic.startswith('ret'):
                break
            if insn.mnemonic == 'mov' and insn.op_str.startswith('ecx, 0x'):
                ecx = int(insn.op_str[5:], 16)
            elif insn.mnemonic == 'mov' and insn.op_str.startswith('esi, 0x'):
                second = (int(insn.op_str[5:], 16), ecx)
            elif insn.mnemonic == 'sub' and insn.op_str.startswith('ebx, 0x'):
                if int(insn.op_str[5:], 16) != source:
                    sys.exit(f'lift: the copier at {base + m.start():#x} changed shape')
                bias = 0
            else:
                store = re.fullmatch(r'(dword|byte) ptr \[ebx(?: \+ (0x[0-9a-f]+|\d+))?\], (\w+)', insn.op_str)
                if insn.mnemonic in ('mov', 'add') and store:
                    (dwords if store[1] == 'dword' else bytes_).add(bias + int(store[2] or '0', 0))
                elif 'ptr [ebx' in insn.op_str:
                    sys.exit(f'lift: the copier at {base + m.start():#x} stores in an unknown way: {insn.mnemonic} {insn.op_str}')
        if any(not source <= s < source + length for s in dwords | bytes_):
            sys.exit(f'lift: the copier at {base + m.start():#x} patches outside its copy')
        for key, value in [(source, (length, dwords, bytes_))] + ([(second[0], (second[1], set(), set()))] if second else []):
            if found.setdefault(key, value) != value:
                sys.exit(f'lift: two copiers disagree about {key:#x}')
    return found


def groups(functions):
    """Functions that share instructions, joined: [(entries, {address: instruction}, block starts, jump table arms)]."""
    parent = {a: a for a in functions}

    def root(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    owner = {}
    for a, f in functions.items():
        for b in f.blocks.values():
            for i in b.instructions:
                if i.address in owner:
                    parent[root(a)] = root(owner[i.address])
                else:
                    owner[i.address] = a
    sets = defaultdict(list)
    for a in functions:
        sets[root(a)].append(a)
    out = []
    for members in sets.values():
        insns, starts, arms = {}, set(members), set()
        for a in members:
            f = functions[a]
            arms |= set(f.jump_targets or ())
            for b in f.blocks.values():
                starts.add(b.start)
                for i in b.instructions:
                    insns[i.address] = i
        out.append((sorted(m for m in members if m in insns), insns, starts, arms))
    return sorted(out, key=lambda g: g[0])


def ends(insn):
    return insn.is_ret or insn.mnemonic in ('jmp', 'int3', 'hlt')


def lift_group(lifter, entries, insns, starts, arms):
    """One C body for a group, entered through a small function per entry."""
    order = sorted(insns)
    after = {a: insns[a].address + insns[a].size for a in order}
    targeted = set(entries) | (arms & set(insns))
    for a in order:
        i = insns[a]
        if i.mnemonic.startswith(('j', 'loop')) and re.fullmatch(r'0x[0-9a-f]+', i.op_str.strip()):
            targeted.add(int(i.op_str, 16))
    targeted |= {after[a] for k, a in enumerate(order) if not ends(insns[a]) and order[k + 1:k + 2] != [after[a]]}
    labels = (starts | targeted) & set(insns)
    lifter._labels, lifter._jump_targets = labels, arms
    all_insns = [insns[a] for a in order]
    lifter._seg_fn, lifter._ss_fn = lifter.seg_function(all_insns), lifter.ss_function(all_insns)
    lifter._flag_state = None

    single = len(entries) == 1
    name = f'sub_{entries[0]:08X}' if single else f'body_{entries[0]:08X}'
    lines = [f'void {name}(void) {{' if single else f'static void {name}(void) {{\n    const uint32_t _entry = g_join_entry;',
             '    int _fpu_cmp = 0, _df = 1;', '    uint32_t _cf = 0, _flag_a = 0, _flag_b = 0, _flag_k = FK_NONE;',
             '    ' + ' '.join(f'(void){v};' for v in LOCALS), '    RECOMP_REGS_LOCALS']
    lines.append(f'    RECOMP_ENTER({f"0x{entries[0]:08X}u" if single else "_entry"});')
    if single:
        if order[0] != entries[0]:
            lines.append(f'    goto L_{entries[0]:08X};')
    else:
        lines += ['    switch (_entry) {'] + [f'    case 0x{e:08X}u: goto L_{e:08X};' for e in entries] + ['    }']
    previous = None
    for k, a in enumerate(order):
        i = insns[a]
        if a in labels:
            lines.append(f'L_{a:08X}:;')
            if a in targeted or previous is None or not insns[previous].mnemonic.startswith('j') or insns[previous].mnemonic == 'jmp':
                lifter._flag_state = None
        lines += ['    ' + line for line in lifter.lift_instruction(i)]
        if not ends(i) and order[k + 1:k + 2] != [after[a]]:
            lines.append(f'    goto L_{after[a]:08X};' if after[a] in labels else f'    RECOMP_ITAIL(0x{after[a]:08X}u); return;')
        previous = a
    lines.append('    RECOMP_REGS_OUT();')
    lines.append('}')
    text = '\n'.join(lines)
    text = re.sub(r'\breturn;', '{ RECOMP_REGS_OUT(); return; }', text)
    text = re.sub(r'\bif \(\(([^()]*)\)\)', r'if (\1)', text)      # clang's -Wparentheses-equality: if ((_cf == 0))
    used = set(re.findall(r'goto (L_[0-9A-F]{8})', text))
    text = re.sub(r'(?m)^(L_[0-9A-F]{8}):;\n', lambda m: m[0] if m[1] in used else '', text)
    if not single:
        text += ''.join(f'\nvoid sub_{e:08X}(void) {{ g_join_entry = 0x{e:08X}u; JOIN_ENTER({name}); }}' for e in entries)
    return text + '\n'


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--pcrecomp', required=True)
    ap.add_argument('--id', required=True)
    ap.add_argument('--title', required=True)
    ap.add_argument('program')
    ap.add_argument('gen')
    a = ap.parse_args()
    for part in ('pe', 'disasm', 'lift'):
        sys.path.insert(0, os.path.join(a.pcrecomp, 'tools', part))
    from disasm32 import Disassembler
    from lift32 import Lifter
    from pe_analyze import analyze_pe, build_iat_map

    info = analyze_pe(a.program)
    with open(a.program, 'rb') as f:
        data = f.read()
    section = next(s for s in info.sections if s.name == '.text')
    base = info.image_base + section.virtual_address
    text = data[section.raw_offset:section.raw_offset + min(section.virtual_size, section.raw_size)]
    iat = build_iat_map(info)
    dis = Disassembler(data, info.image_base, info.sections)
    copies = copied_routines(dis, text, base)
    seeds = [info.image_base + info.entry_point_rva] + sorted(copies)
    functions = dis.find_functions(info.code_start, info.code_end, iat, seeds=seeds)
    missing = [f'{c:#x}' for c in copies if c not in functions]
    if missing:
        sys.exit(f'lift: no function found at the copied routines {", ".join(missing)}')

    lifter = Lifter(iat_map=iat, lifted=set(functions), patch_sites={s for _, d, _ in copies.values() for s in d},
                    patch_sites8={s for _, _, b in copies.values() for s in b}, precise_carry=True)
    src, include = os.path.join(a.gen, 'src'), os.path.join(a.gen, 'include')
    os.makedirs(src, exist_ok=True)
    os.makedirs(include, exist_ok=True)
    for old in os.listdir(src):
        os.remove(os.path.join(src, old))

    head = '#define RECOMP_GENERATED_CODE\n#include "recomp_types.h"\n#include "machine.h"\n#include "functions.h"\n#include <math.h>\n#include <string.h>\n\n'
    names, files, part, lines = [], 0, [], 0

    def flush():
        nonlocal files, part, lines
        if part:
            with open(os.path.join(src, f'code{files:03}.c'), 'w', encoding='utf-8', newline='') as f:
                f.write(head + '\n'.join(part))
            files, part, lines = files + 1, [], 0

    for entries, insns, starts, arms in groups(functions):
        if not entries:
            continue
        code = lift_group(lifter, entries, insns, starts, arms)
        names += entries
        part.append(code)
        lines += code.count('\n')
        if lines > PER_FILE:
            flush()
    flush()
    names.sort()
    with open(os.path.join(include, 'functions.h'), 'w', encoding='utf-8', newline='') as f:
        f.write('#pragma once\n' + ''.join(f'void sub_{n:08X}(void);\n' for n in names))
    fnv = 0xCBF29CE484222325
    for byte in data:
        fnv = (fnv ^ byte) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
    with open(os.path.join(include, 'program.h'), 'w', encoding='utf-8', newline='') as f:
        f.write(f'#pragma once\n#define PROGRAM_ID "{a.id}"\n#define PROGRAM_TITLE "{a.title}"\n#define PROGRAM_FILE "{os.path.basename(a.program)}"\n#define PROGRAM_HASH 0x{fnv:016X}u\n')
    with open(os.path.join(src, 'dispatch.c'), 'w', encoding='utf-8', newline='') as f:
        f.write('#include "recomp_types.h"\n#include "functions.h"\n#include "copies.h"\n\nconst recomp_dispatch_entry_t recomp_dispatch_table[] = {\n')
        f.write(''.join(f'    {{ 0x{n:08X}u, sub_{n:08X} }},\n' for n in names))
        f.write(f'}};\nconst uint32_t recomp_dispatch_count = {len(names)};\n\n')
        for c, (_, d, b) in sorted(copies.items()):
            f.write(f'static const uint32_t patched_{c:08X}[] = {{ {", ".join(f"0x{s:X}u, {n}" for s, n in sorted([(s, 4) for s in d] + [(s, 1) for s in b]))}{", " if d or b else ""}0, 0 }};\n')
        f.write('const copied_routine copied_routines[] = {\n')
        f.write(''.join(f'    {{ 0x{c:08X}u, {n}, sub_{c:08X}, patched_{c:08X} }},\n' for c, (n, _, _) in sorted(copies.items())))
        f.write('    { 0, 0, 0, 0 }\n};\n')
    print(f'lifted {len(names)} functions, {len(copies)} of them copied before use, to {files + 1} files')


if __name__ == '__main__':
    main()
