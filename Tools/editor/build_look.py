# Rebuilds only the final color passes (M_PP_Grade, the hall's; M_PP_ColorSnap, the test maps': the five-color snap, value bands, hatching
# and paper grain) against the existing MPC_FiveColor. Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/ue.sh editor_py Tools/editor/build_look.py
#
# build_m0_assets.py rebuilds everything, the palette collection included; this touches nothing else.
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(__file__))
import build_m0_assets  # noqa: E402

mpc = unreal.load_asset("/Game/GunParry/Look/MPC_FiveColor.MPC_FiveColor")
if not mpc:
    raise RuntimeError("MPC_FiveColor is missing: run build_m0_assets.py")
build_m0_assets.build_snap(mpc)
build_m0_assets.build_grade(mpc)
unreal.log("GP build_look: done")
