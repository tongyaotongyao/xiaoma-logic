"""Inspect imported /Game/Quaternius meshes and write bounds to Previews/quaternius_bounds.txt."""

from pathlib import Path
import unreal

OUT = Path(__file__).resolve().parents[1] / "Previews" / "quaternius_bounds.txt"
lines = []
for asset_path in sorted(unreal.EditorAssetLibrary.list_assets("/Game/Quaternius", recursive=True)):
    obj = unreal.EditorAssetLibrary.load_asset(asset_path)
    if isinstance(obj, unreal.StaticMesh):
        b = obj.get_bounding_box()
        s = b.max - b.min
        lines.append(
            f"SM {asset_path} | size=({s.x:.1f}, {s.y:.1f}, {s.z:.1f}) "
            f"| min=({b.min.x:.1f}, {b.min.y:.1f}, {b.min.z:.1f}) "
            f"| max=({b.max.x:.1f}, {b.max.y:.1f}, {b.max.z:.1f})"
        )
    elif isinstance(obj, unreal.SkeletalMesh):
        b = obj.get_imported_bounds()
        s = b.box_extent * 2.0
        lines.append(f"SK {asset_path} | extent2=({s.x:.1f}, {s.y:.1f}, {s.z:.1f}) | origin=({b.origin.x:.1f}, {b.origin.y:.1f}, {b.origin.z:.1f})")

OUT.write_text("\n".join(lines), encoding="utf-8")
