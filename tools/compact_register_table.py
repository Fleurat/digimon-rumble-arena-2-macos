#!/usr/bin/env python3
"""Rewrite the generated register_functions.cpp as a data table plus a loop.

ps2_recomp emits one constructor with ~332k assignments. Apple clang takes more
than 20 minutes on that single function, even at -O0. A constant array of
{slot, function} pairs fills the same table and compiles quickly.

Usage: compact_register_table.py <register_functions.cpp> <output.cpp>
"""
import re
import sys
from pathlib import Path

ASSIGN = re.compile(r"\s*g_ps2RecompiledFunctionTable\[(\d+)\] = ([\w:]+);\s*(?://.*)?$")
START = "struct GeneratedFunctionTableInitializer {"

source, output = Path(sys.argv[1]), Path(sys.argv[2])
head, found, body = source.read_text().partition("namespace {\n" + START)
if not found:
    sys.exit(f"{source}: unexpected layout, initializer not found")

slots, leftover = [], []
for line in body.splitlines():
    match = ASSIGN.match(line)
    if match:
        slots.append(match.groups())
    else:
        leftover.append(line.strip())

# Anything else inside the constructor would be silently lost, so refuse it.
expected = {"", "GeneratedFunctionTableInitializer() {", "}", "};",
            "static const GeneratedFunctionTableInitializer g_generatedFunctionTableInitializer;"}
unknown = [line for line in leftover if line not in expected]
if unknown or not slots:
    sys.exit(f"{source}: unexpected content: {unknown[:3]}")

rows = "\n".join(f"    {{{index}u, {name}}}," for index, name in slots)
output.parent.mkdir(parents=True, exist_ok=True)
output.write_text(
    f"""{head}namespace {{
struct GeneratedSlot {{ uint32_t index; PS2Runtime::RecompiledFunction function; }};
const GeneratedSlot kGeneratedSlots[] = {{
{rows}
}};
struct GeneratedFunctionTableInitializer {{
    GeneratedFunctionTableInitializer() {{
        for (const GeneratedSlot &slot : kGeneratedSlots)
            g_ps2RecompiledFunctionTable[slot.index] = slot.function;
    }}
}};
static const GeneratedFunctionTableInitializer g_generatedFunctionTableInitializer;
}}
"""
)
print(f"{output.name}: {len(slots)} table entries")
