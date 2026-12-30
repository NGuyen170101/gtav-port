import re, sys

src = open(sys.argv[1], 'r', encoding='utf-8').read()
pat = re.compile(
    r'inline\s+[^(\n]+?\s+([A-Za-z0-9_]+)\s*\([^)]*\)\s*\{\s*(?:return\s+)?ScriptHook::invoke<[^>]+>\(\s*(0x[0-9a-fA-F]+)ULL',
    re.S
)
pairs = {}
for name, h in pat.findall(src):
    hv = int(h, 16)
    if hv not in pairs:
        pairs[hv] = name

items = sorted(pairs.items())
want = [
    'IS_CONTROL_JUST_PRESSED',
    'IS_CONTROL_PRESSED',
    'IS_DISABLED_CONTROL_JUST_PRESSED',
    'IS_DISABLED_CONTROL_PRESSED',
    'DRAW_RECT',
    'END_TEXT_COMMAND_DISPLAY_TEXT',
    'SET_TEXT_WRAP',
    'ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME',
]
special = {n: 0 for n in want}
for hv, name in items:
    if name in special:
        special[name] = hv

with open(sys.argv[2], 'w', encoding='utf-8') as f:
    f.write('// Auto-generated from ScriptHookV-NX include/natives.h\n')
    f.write('#pragma once\n#include <stdint.h>\n#include <stddef.h>\n')
    for n, hv in special.items():
        f.write(f'constexpr uint64_t kHash_{n} = 0x{hv:016x}ULL;\n')
    f.write('struct ShvNxHashEntry { uint64_t hash; const char* name; };\n')
    f.write(f'static constexpr size_t kShvNxHashCount = {len(items)};\n')
    f.write('static constexpr ShvNxHashEntry kShvNxHashMap[] = {\n')
    for hv, name in items:
        f.write(f'    {{0x{hv:016x}ULL, "{name}"}},\n')
    f.write('};\n')
print(f'Generated {len(items)} SHVNX hash->name entries')