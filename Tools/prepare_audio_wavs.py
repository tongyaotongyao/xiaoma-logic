"""使用 ffmpeg 将挑选好的 CC0 音效、环境音与 BGM 统一转码为 16-bit 44.1kHz WAV，供 UE 5.5 无损导入。"""
import os
import subprocess

ROOT = r"D:\Agent-workspace\xiaoma-logic\downloads\Audio"
OUT = os.path.join(ROOT, "StagingWav")
os.makedirs(OUT, exist_ok=True)

MAPPING = {
    "BGM_Pastoral": os.path.join(ROOT, "CC0Music", "laugos_journey.ogg"),
    "AMB_MeadowBreeze": os.path.join(ROOT, "Ambient", "aud_wind_0.mp3"),
    "SFX_Step": os.path.join(ROOT, "Kenney", "impact-sounds", "Audio", "footstep_grass_001.ogg"),
    "SFX_PushBox": os.path.join(ROOT, "Kenney", "impact-sounds", "Audio", "impactWood_medium_001.ogg"),
    "SFX_OpenChest": os.path.join(ROOT, "Kenney", "rpg-audio", "Audio", "doorOpen_1.ogg"),
    "SFX_Pickup": os.path.join(ROOT, "Kenney", "interface-sounds", "Audio", "confirmation_001.ogg"),
    "SFX_IceSlide": os.path.join(ROOT, "Kenney", "impact-sounds", "Audio", "footstep_snow_002.ogg"),
    "SFX_Caught": os.path.join(ROOT, "Kenney", "interface-sounds", "Audio", "error_006.ogg"),
    "SFX_SummonPony": os.path.join(ROOT, "Kenney", "interface-sounds", "Audio", "confirmation_002.ogg"),
    "SFX_PetPony": os.path.join(ROOT, "Kenney", "interface-sounds", "Audio", "maximize_006.ogg"),
    "SFX_Win": os.path.join(ROOT, "Kenney", "interface-sounds", "Audio", "confirmation_004.ogg"),
    "SFX_Error": os.path.join(ROOT, "Kenney", "interface-sounds", "Audio", "error_004.ogg"),
    "SFX_UIHover": os.path.join(ROOT, "Kenney", "interface-sounds", "Audio", "tick_001.ogg"),
    "SFX_UIClick": os.path.join(ROOT, "Kenney", "interface-sounds", "Audio", "select_001.ogg"),
    "SFX_StarPop": os.path.join(ROOT, "Kenney", "interface-sounds", "Audio", "select_005.ogg"),
}

for name, src in MAPPING.items():
    assert os.path.exists(src), f"Missing source audio: {src}"
    dst = os.path.join(OUT, f"{name}.wav")
    cmd = ["ffmpeg", "-y", "-i", src, "-ar", "44100", "-sample_fmt", "s16", dst]
    res = subprocess.run(cmd, capture_output=True, text=True)
    assert res.returncode == 0, f"ffmpeg failed for {name}: {res.stderr}"
    sz = os.path.getsize(dst)
    assert sz > 1000, f"Output WAV too small for {name}: {sz}"
    print(f"Prepared {name}.wav ({sz // 1024} KB)")
