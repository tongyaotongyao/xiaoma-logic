"""Import Imp.glb from Bestiary Monsters into /Game/Quaternius/Monsters."""

from pathlib import Path
import unreal

ROOT = Path(__file__).resolve().parents[1]
imp_path = ROOT / "downloads" / "Quaternius" / "Bestiary_Monsters" / "Bestiary - Dungeon Monsters Kit[Standard]" / "Exports" / "GLB (Godot-Unreal)" / "Imp.glb"
assert imp_path.is_file(), imp_path

task = unreal.AssetImportTask()
task.set_editor_property("filename", str(imp_path))
task.set_editor_property("destination_path", "/Game/Quaternius/Monsters")
task.set_editor_property("automated", True)
task.set_editor_property("save", True)
task.set_editor_property("replace_existing", True)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
paths = [str(p) for p in task.get_editor_property("imported_object_paths")]
unreal.log(f"Q_IMP: {paths}")
unreal.EditorAssetLibrary.save_directory("/Game/Quaternius/Monsters", only_if_is_dirty=False, recursive=True)
