"""Import the split pony GLBs produced by create_ponies.py --split in UE 5.5."""

import json
import struct
import sys
from pathlib import Path

import unreal


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "Content" / "ImportSource" / "Ponies"
DESTINATION = "/Game/Ponies"
COLORS = ("Blue", "Brown", "Pink", "Red", "Yellow", "Mint")
FACES = ("Neutral", "Cloud", "Happy")
HEAD_OFFSET = (0.0, 46.0, 110.0)


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def vec(vector):
    return tuple(getattr(vector, axis) for axis in "xyz")


def report(mesh):
    bounds = mesh.get_bounds()
    return {
        "asset": mesh.get_path_name(),
        "origin": vec(bounds.origin),
        "extent": vec(bounds.box_extent),
        "triangles": mesh.get_num_triangles(0),
        "materials": {
            str(slot.material_slot_name): slot.material_interface.get_path_name()
            if slot.material_interface else None
            for slot in mesh.static_materials
        },
    }


def load_mesh(name):
    mesh = unreal.load_asset(f"{DESTINATION}/{name}")
    require(isinstance(mesh, unreal.StaticMesh), f"Expected a static mesh for {name}")
    return mesh


def source_triangles(path):
    with path.open("rb") as source:
        magic, version, _, json_length, chunk_type = struct.unpack("<4s4I", source.read(20))
        require((magic, version, chunk_type) == (b"glTF", 2, 0x4E4F534A),
                f"Invalid glTF header for {path.name}")
        document = json.loads(source.read(json_length))
    primitives = [part for mesh in document["meshes"] for part in mesh["primitives"]]
    return sum(document["accessors"][part["indices"]]["count"] // 3 for part in primitives)


def import_split_ponies(reimport=()):
    names = [f"Pony_Face_{face}" for face in FACES]
    styles = [f"Pony_{color}_{part}" for color in COLORS for part in ("Head", "Body")]
    names += styles
    if reimport == ("--styles",):
        reimport = styles
    require(set(reimport).issubset(names), f"Unknown mesh requested for reimport: {reimport}")
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name in names:
        glb = SOURCE / f"{name}.glb"
        require(glb.is_file(), f"Missing {glb}")

    reports = {}
    for name in names:
        task = unreal.AssetImportTask()
        task.filename = str(SOURCE / f"{name}.glb")
        task.destination_path = DESTINATION
        task.destination_name = name
        task.replace_existing = name in reimport
        task.automated = True
        task.save = False
        if task.replace_existing or not unreal.EditorAssetLibrary.does_asset_exist(f"{DESTINATION}/{name}"):
            asset_tools.import_asset_tasks([task])

        mesh = load_mesh(name)
        # Match the legacy meshes and keep the full silhouette on non-Nanite platforms.
        nanite = mesh.get_editor_property("nanite_settings")
        if nanite.enabled:
            settings = nanite.copy()
            settings.enabled = False
            mesh.set_editor_property("nanite_settings", settings, unreal.PropertyAccessChangeNotifyMode.ALWAYS)
            mesh.modify()
        for index, slot in enumerate(mesh.static_materials):
            slot_name = str(slot.material_slot_name)
            material_path = f"{DESTINATION}/{slot_name}"
            require(unreal.EditorAssetLibrary.does_asset_exist(material_path),
                    f"Missing material {material_path} for {name}")
            material = unreal.load_asset(material_path)
            require(isinstance(material, unreal.MaterialInterface),
                    f"Expected a material for {slot_name} on {name}")
            if slot.material_interface != material:
                mesh.set_material(index, material)
            require(unreal.EditorAssetLibrary.save_loaded_asset(material),
                    f"Could not save {material_path}")
        require(unreal.EditorAssetLibrary.save_loaded_asset(mesh), f"Could not save {name}")
        data = report(mesh)
        require(data["triangles"] > 0 and data["materials"], f"Empty mesh {name}")
        require(data["triangles"] == source_triangles(SOURCE / f"{name}.glb"),
                f"{name} LOD 0 does not match the generated geometry")
        reports[name] = data
        print("[PONY-SPLIT] " + json.dumps(data))

    faces = [reports[f"Pony_Face_{face}"] for face in FACES]
    body_extents = set()
    for color in COLORS:
        body, head = (reports[f"Pony_{color}_{part}"] for part in ("Body", "Head"))
        require(abs(body["origin"][2] - body["extent"][2]) < 0.01,
                f"{color} body does not sit at Z=0")
        require(abs(body["origin"][0]) + body["extent"][0] <= 50,
                f"{color} body exceeds the 100 cm local width of the stable doorway envelope")
        body_extents.add(tuple(round(value, 1) for value in body["extent"]))
        require(all(abs(head["origin"][axis]) <= head["extent"][axis]
                    and abs(HEAD_OFFSET[axis] - body["origin"][axis]) <= body["extent"][axis]
                    for axis in range(3)), f"{color} head pivot is outside the head or body bounds")
        triangle_count = body["triangles"] + head["triangles"] + max(face["triangles"] for face in faces)
        require(triangle_count <= 35000,
                f"{color} has {triangle_count} triangles, above the 35000 triangle budget")
        print(f"[PONY-SPLIT] {color} verified: up to {triangle_count} triangles")
    require(len(body_extents) == len(COLORS), "Expected a different body envelope for each colour")


if __name__ == "__main__":
    import_split_ponies(reimport=tuple(sys.argv[1:]))
