#!/usr/bin/env python3
"""Proves that the save engine inherited from ACNH-Save-Editor is unchanged.

Each engine zone (upstream line ranges, upstream commit 731c228) must appear
byte-for-byte, as one contiguous block, in the current source/main.cpp, with
ONE allowed difference: the name of the app's SD folder inside the path strings
of the engine's own files (backup_*.dat, damaged_*.dat, layout_*.dat). Power
Pockets keeps its files in sdmc:/switch/acnh_power_pockets/ so that nothing is
shared with an upstream install. The script applies that exact rename to the
upstream text before comparing, and fails if the folder name appears anywhere
else than in such a path string, or a different number of times than expected.
The restore block and the Save Doctor repair pass are allowed to have MOVED
(into lambdas) but not to have changed. It also checks that no new code
writes to the save: the number of NAND write / commit call sites is the same
as upstream, doSave() is called from exactly one place, and the pp_* UI files
never touch the engine.

Usage: python3 tools/check_engine_untouched.py [upstream-ref]   (default upstream/main)
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REF = sys.argv[1] if len(sys.argv) > 1 else "upstream/main"

ZONES = [
    ((16, 139), "XorShift/AES CryptACNH, Murmur3, LE helpers, EncInt/DecInt, offsets"),
    ((177, 183), "applyEdit"),
    ((185, 191), "readSaveFile"),
    ((193, 209), "bakMsg + backupToSd"),
    ((509, 591), "mount, read, decrypt, regions, layout cache, decode g_vals"),
    ((620, 663), "doSave"),
    ((721, 768), "restore block (moved verbatim)"),
    ((779, 812), "Save Doctor repair pass (moved verbatim)"),
]

up = subprocess.run(["git", "-C", str(ROOT), "show", f"{REF}:source/main.cpp"],
                    check=True, capture_output=True, text=True).stdout
cur = (ROOT / "source" / "main.cpp").read_text(encoding="utf-8")
up_lines = up.split("\n")

# The only allowed edit inside the engine zones: the SD folder name in path strings.
UP_DIR, OUR_DIR = "switch/acnh_editor/", "switch/acnh_power_pockets/"
PATH_LITERAL = re.compile(r'"(?:sdmc:)?/switch/acnh_editor/(?:backup|damaged|layout)_(?:personal|main)\.dat"')
EXPECTED_PATHS = 10     # 2 backup (write) + 4 layout + 2 backup (restore) + 2 damaged

# The resident exception (other residents of the island, 18/12): the engine's save and backup
# path strings became variables, same values for the first resident. Exactly these strings,
# exactly this many times; set only in useResidentFiles(), called once.
D = "/switch/acnh_power_pockets/"
RESIDENT_VARS = [
    ('"sdmc:' + D + 'backup_personal.dat"', "g_bakPSd", 1), ('"sdmc:' + D + 'backup_main.dat"', "g_bakMSd", 1),
    ('"sdmc:' + D + 'layout_personal.dat"', "g_layPSd", 2), ('"sdmc:' + D + 'layout_main.dat"', "g_layMSd", 2),
    ('"' + D + 'backup_personal.dat"', "g_bakPFs", 1), ('"' + D + 'backup_main.dat"', "g_bakMFs", 1),
    ('"' + D + 'damaged_personal.dat"', "g_dmgPFs", 1), ('"' + D + 'damaged_main.dat"', "g_dmgMFs", 1),
    ('"/Villager0/personalHeader.dat"', "g_pHdrPath", 1), ('"/Villager0/personal.dat"', "g_pPath", 4),
]
def as_resident(text):
    for lit, var, _ in RESIDENT_VARS:
        text = text.replace(lit, var)
    return text

failed = False
renamed = 0
for (a, b), name in ZONES:
    block = "\n".join(up_lines[a - 1:b])
    paths = len(PATH_LITERAL.findall(block))
    if block.count(UP_DIR) != paths:          # the folder name outside a known path string
        failed = True
        print(f"[FAIL] lines {a:>3}-{b:<3} {name}: unexpected use of the SD folder name")
        continue
    renamed += paths
    n = cur.count(as_resident(block.replace(UP_DIR, OUR_DIR)))
    status = "OK " if n == 1 else "FAIL"
    if n != 1:
        failed = True
    note = f", SD folder renamed in {paths} path string{'s' if paths != 1 else ''}" if paths else ""
    print(f"[{status}] lines {a:>3}-{b:<3} {name}  (found {n}x{note})")

ok = renamed == EXPECTED_PATHS and UP_DIR not in cur
failed |= not ok
print(f"[{'OK ' if ok else 'FAIL'}] SD folder: {renamed} engine path strings renamed (expected {EXPECTED_PATHS}), "
      f"old folder name {'absent from' if UP_DIR not in cur else 'STILL IN'} main.cpp")


def count(text, pat):
    return len(re.findall(pat, text))


# Each resident variable: in the engine exactly where its string was, declared once, written
# only by useResidentFiles() (one snprintf), which main() calls once.
up_engine = "\n".join("\n".join(up_lines[a - 1:b]) for (a, b), _ in ZONES).replace(UP_DIR, OUR_DIR)
code = re.sub(r"//[^\n]*", "", cur)                               # comments don't count
fn = re.search(r"static void useResidentFiles\(int n\) \{.*?\n\}", code, re.S)
ok = fn is not None and count(code, r"\buseResidentFiles\(") == 2     # its definition and one call
for lit, var, n in RESIDENT_VARS:
    uses = up_engine.count(lit)
    body = fn.group(0) if fn else ""
    ok &= uses == n
    ok &= count(code, r"\b" + var + r"\b") == n + 1 + 2          # engine uses + declaration + snprintf(var, sizeof var
    ok &= count(body, r"\b" + var + r"\b") == 2
failed |= not ok
print(f"[{'OK ' if ok else 'FAIL'}] resident paths: {sum(n for _, _, n in RESIDENT_VARS)} engine path strings became variables, set only in useResidentFiles(), called once")


checks = [
    ("fsFsCommit call sites", r"fsFsCommit\(", None),
    ("fsFileWrite call sites", r"fsFileWrite\(", None),
    ("fsFsOpenFile with FsOpenMode_Write", r"FsOpenMode_Write", None),
    ("CryptACNH call sites (+3 allowed: backup check decrypts 2 malloc'd copies, the resident view 1 read-only copy)", r"CryptACNH\(", 3),
    ("applyEdit call sites (+4 allowed: finalizeBuffers pre-applies the 4 values in RAM before hashing)", r"applyEdit\(", 4),
]
for label, pat, extra in checks:
    u, c = count(up, pat), count(cur, pat)
    ok = c == u + (extra or 0)
    failed |= not ok
    print(f"[{'OK ' if ok else 'FAIL'}] {label}: upstream {u}, now {c}")

# The other residents are shown read-only: their buffer never reaches anything that writes.
WRITERS = ("writeNand", "doSave(", "applyEdit(", "backupToSd(", "fsFileWrite(", "wrFile(", "fwrite(")
bad = [n for n, line in enumerate(cur.split("\n"), 1) if "viewP" in line and any(w in line for w in WRITERS)]
ok = not bad and "Villager%d" in cur and cur.count("FsOpenMode_Write") == count(up, r"FsOpenMode_Write")
failed |= not ok
print(f"[{'OK ' if ok else 'FAIL'}] other residents' buffer (viewP) never passed to a writer{': lines ' + str(bad) if bad else ''}")

calls = count(cur, r"\bdoSave\(\);")
ok = calls == 1
failed |= not ok
print(f"[{'OK ' if ok else 'FAIL'}] doSave() called from exactly one place: {calls}")

FORBIDDEN_IN_UI = ("fsFsCommit(", "fsFileWrite(", "FsOpenMode_Write", "fsOpenSaveDataFileSystem",
                   "CryptACNH(", "applyEdit(", "doSave(", "writeNand", "origP", "origM", "mainData")
for f in sorted((ROOT / "source").glob("pp_*")):
    code = re.sub(r"//[^\n]*|/\*.*?\*/", "", f.read_text(encoding="utf-8"), flags=re.S)  # ignore comments
    bad = [w for w in FORBIDDEN_IN_UI if w in code]
    ok = not bad
    failed |= not ok
    print(f"[{'OK ' if ok else 'FAIL'}] {f.name} never touches the engine" + ("" if ok else f": {bad}"))

# The update code replaces the app's own files: it must not even know where a save is.
for name in ("pp_update.h", "pp_update.cpp", "pp_net.h", "pp_net.cpp", "pp_lists.h", "pp_lists.cpp", "pp_receive.h", "pp_receive.cpp", "pp_json.h",
             "pp_designs_page.h", "pp_page_style.h"):
    code = re.sub(r"//[^\n]*|/\*.*?\*/", "", (ROOT / "source" / name).read_text(encoding="utf-8"), flags=re.S)
    bad = [w for w in ("personal", "main.dat", "Villager", "fsOpen", "fsFs", "fsdev", "backup_", "SSL_VERIFYPEER, 0", "SSL_VERIFYHOST, 0", "http://") if w in code]
    ok = not bad
    failed |= not ok
    print(f"[{'OK ' if ok else 'FAIL'}] {name} knows nothing of the save, and always checks certificates" + ("" if ok else f": {bad}"))

# Custom designs: the UI gets three pointers into main.dat (My Designs, the island flag, their
# "edited" bytes), each handed over once, at the 3.0.x offsets, inside regions whose hashes
# finalizeBuffers() recomputes. Nothing else of main.dat reaches the UI.
dh = (ROOT / "source" / "pp_designs.h").read_text(encoding="utf-8")
mcode = re.sub(r"//[^\n]*", "", cur)                              # main.cpp without comments
def const(name):
    m = re.search(r"\b" + name + r"\s*=\s*(0x[0-9A-Fa-f]+|\d+)", dh)
    return int(m.group(1), 0) if m else None
PRO_START = 0x1E3958 + 100 * 0x2A8                            # NHSE: PatternsPRO, 100 x 0x8A8
FLAG = PRO_START + 100 * 0x8A8                                 # NHSE: PatternFlag = 0x22A498
offs = {"DESIGNS_OFF_30": 0x1E3958, "DESIGN_FLAG_OFF_30": FLAG, "DESIGN_EDITED_OFF_30": 0x97D390}
sizes = {"DESIGNS_OFF_30": 100 * 0x2A8, "DESIGN_FLAG_OFF_30": 0x2A8, "DESIGN_EDITED_OFF_30": 100}
hashed = [(0x1E34B0, 0x3D089C), (0x958F50, 0x057F3C)]          # HASH_M regions (offset of the hash, length)
ok = const("DESIGN_SIZE") == 0x2A8 and const("DESIGN_SLOTS") == 100
for name, want in offs.items():
    ok &= const(name) == want
    a, n = want, sizes[name]
    ok &= any(h + 4 <= a and a + n <= h + 4 + ln for h, ln in hashed)
    ok &= count(mcode, r"mainData \+ pp::" + name + r"\b") == 1
ok &= count(mcode, r"hooks\.designs\s*=") == 1
ok &= FLAG == 0x22A498 and all(a + sizes[n] <= PRO_START or a >= PRO_START + 100 * 0x8A8 for n, a in offs.items())   # never in a PRO design
ok &= all(("0x%X" % h) in cur or ("0x%06X" % h) in cur for h, _ in hashed)
mains = re.findall(r"mainData\s*\+\s*([A-Za-z_:0-9]+)", mcode)
ok &= sorted(set(m for m in mains if m.startswith("pp::"))) == sorted("pp::" + n for n in offs)
failed |= not ok
print(f"[{'OK ' if ok else 'FAIL'}] custom designs: 3 pointers into main.dat (0x1E3958, 0x22A498, 0x97D390), each once, inside hashed regions, none in the PRO designs")

print()
print("ENGINE UNTOUCHED (apart from the SD folder name and the resident in its path strings)" if not failed else "ENGINE CHECK FAILED")
print("Visual check of the moves: git diff -w --color-moved=zebra", REF, "-- source/main.cpp")
sys.exit(1 if failed else 0)
