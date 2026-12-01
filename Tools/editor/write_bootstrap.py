# Writes the bootstrap that Tools/ue.sh editor_py passes to -ExecutePythonScript.
# Copyright 2026-2027 Cinqic. All rights reserved.
#   python3 write_bootstrap.py <bootstrap.py> <script.py> [args...]
import json
import sys

out, script, args = sys.argv[1], sys.argv[2], sys.argv[3:]
with open(out, "w", encoding="utf-8") as handle:
    handle.write(f"""import runpy, sys, traceback, unreal
sys.argv = {json.dumps([script] + args)}
ok = True
try:
    runpy.run_path(sys.argv[0], run_name="__main__")
except BaseException:
    ok = False
    unreal.log_error(traceback.format_exc())
unreal.log("GP editor_py: " + ("OK" if ok else "FAILED"))
unreal.SystemLibrary.quit_editor()
""")
