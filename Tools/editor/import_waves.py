# Imports Data/Waves.csv into /Game/GunParry/Data/DT_Waves (row struct FGPWaveRow).
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/ue.sh editor_py Tools/editor/import_waves.py
#
# Run it after every change to Data/Waves.csv; the automation test
# GunParry.Data.WaveTableMatchesWavesCsv fails while the two differ.
import os

import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
CSV = os.path.join(REPO, "Data", "Waves.csv")
FOLDER = "/Game/GunParry/Data"
NAME = "DT_Waves"


def import_waves():
    path = f"{FOLDER}/{NAME}"
    subsystem = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    table = subsystem.load_asset(path) if subsystem.does_asset_exist(path) else None
    if table is None:
        factory = unreal.DataTableFactory()
        factory.set_editor_property("struct", unreal.GPWaveRow.static_struct())
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        table = tools.create_asset(NAME, FOLDER, unreal.DataTable, factory)
    if table is None:
        raise RuntimeError("could not create " + path)
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_csv_file(table, CSV):
        raise RuntimeError("could not import " + CSV)
    rows = unreal.DataTableFunctionLibrary.get_data_table_row_names(table)
    subsystem.save_loaded_asset(table, only_if_is_dirty=False)
    unreal.log(f"GP import_waves: {len(rows)} rows from {CSV} into {path}")
    return len(rows)


if __name__ == "__main__":
    import_waves()
