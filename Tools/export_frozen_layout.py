"""导出当前 /Game/Maps/Main 中所有 QEnv_* 演员的精确坐标、朝向、缩放与世界包围盒到 Previews/frozen_layout.json"""
import json
import unreal

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

assert level_editor.load_level("/Game/Maps/Main")
out = {}
for a in actors_sub.get_all_level_actors():
    lbl = a.get_actor_label()
    if not lbl.startswith("QEnv_") or lbl == "QEnv_SkyAtmosphere":
        continue
    loc = a.get_actor_location()
    rot = a.get_actor_rotation()
    scl = a.get_actor_scale3d()
    origin, extent = a.get_actor_bounds(False)
    smc = a.get_component_by_class(unreal.StaticMeshComponent)
    mesh_path = smc.static_mesh.get_path_name() if smc and smc.static_mesh else ""
    out[lbl] = {
        "mesh": mesh_path,
        "loc": [loc.x, loc.y, loc.z],
        "rot": [rot.roll, rot.pitch, rot.yaw],
        "scale": [scl.x, scl.y, scl.z],
        "bounds_origin": [origin.x, origin.y, origin.z],
        "bounds_size": [extent.x * 2.0, extent.y * 2.0, extent.z * 2.0],
    }

with open(r"D:\Agent-workspace\xiaoma-logic\Previews\frozen_layout.json", "w", encoding="utf-8") as f:
    json.dump(out, f, indent=2, ensure_ascii=False)
unreal.log(f"Exported {len(out)} frozen QEnv actors.")
