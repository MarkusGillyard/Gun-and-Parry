# Imports every sound and music loop from SourceArt/Audio/Game into /Game/GunParry/Audio.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   python3 -I Tools/audio/make_sounds.py && Tools/audio/numpy_python.sh Tools/audio/make_music.py
#   Tools/ue.sh editor_py Tools/editor/import_audio.py            everything
#   Tools/ue.sh editor_py Tools/editor/import_audio.py S_Hit      only these sounds
#   Tools/ue.sh editor_py Tools/editor/import_audio.py --settings S_Music_Base ...   only set them up again
#
# The music loops (S_Music_*) and the ambience are set to loop; everything else plays once. The music also
# keeps playing while it is silent and outranks every other sound: Unreal would otherwise stop a layer
# that is faded out and start it from the top when it comes back, out of step with the others.
import glob
import os
import sys

import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(REPO, "SourceArt", "Audio", "Game")
DEST = "/Game/GunParry/Audio"
ASSETS = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)


def log(text):
    unreal.log(f"GP import_audio: {text}")


def set_up_loop(name):
    """What a loop needs beyond its sound. Returns False for a sound that plays once."""
    wave = unreal.load_asset(f"{DEST}/{name}.{name}")
    if not isinstance(wave, unreal.SoundWave):
        raise RuntimeError(f"{name} did not import as a sound wave")
    if not (name.startswith("S_Music_") or name == "S_Ambience"):
        return False
    wave.set_editor_property("looping", True)
    if name.startswith("S_Music_"):
        wave.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
        wave.set_editor_property("priority", 100.0)
    ASSETS.save_loaded_asset(wave, only_if_is_dirty=False)
    return True


def import_audio(only=()):
    files = sorted(glob.glob(os.path.join(SRC, "*.wav")))
    if only:
        files = [os.path.join(SRC, name + ".wav") for name in sorted(only)]
        missing = [f for f in files if not os.path.exists(f)]
        if missing:
            raise RuntimeError("no such sounds: " + ", ".join(missing))
    if not files:
        raise RuntimeError("no sounds in " + SRC + ": run Tools/audio/make_sounds.py and make_music.py")
    tasks = []
    for path in files:
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", path)
        task.set_editor_property("destination_path", DEST)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", True)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    imported = [p for t in tasks for p in t.get_editor_property("imported_object_paths")]
    if len(imported) != len(tasks):
        raise RuntimeError(f"only {len(imported)} of {len(tasks)} sounds imported")
    loops = sum(set_up_loop(os.path.splitext(os.path.basename(path))[0]) for path in files)
    log(f"imported {len(imported)} sounds ({loops} loops)")


if __name__ == "__main__":
    names = [arg for arg in sys.argv[1:] if arg != "--settings"]
    if "--settings" in sys.argv:
        log(f"set up {sum(set_up_loop(name) for name in names)} loops")
    else:
        import_audio(set(names))
