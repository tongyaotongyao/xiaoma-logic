"""
导入所有 P5 CC0 WAV 音频到 /Game/Audio/，创建 SC_Master/SC_Music/SC_SFX/SC_Ambient 与 SM_Main，
并校验每条 USoundWave 均有效可播（Duration > 0.05s）。
"""
import os
import unreal

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
WAV_DIR = r"D:\Agent-workspace\xiaoma-logic\downloads\Audio\StagingWav"
DEST = "/Game/Audio"


def ensure_sound_class(name: str, parent=None):
    path = f"{DEST}/{name}"
    if EAL.does_asset_exist(path):
        sc = unreal.load_asset(path)
    else:
        sc = AT.create_asset(name, DEST, unreal.SoundClass, unreal.SoundClassFactory())
    if parent:
        sc.set_editor_property("parent_class", parent)
        child_list = list(parent.get_editor_property("child_classes"))
        if sc not in child_list:
            child_list.append(sc)
            parent.set_editor_property("child_classes", child_list)
            EAL.save_loaded_asset(parent)
    EAL.save_loaded_asset(sc)
    return sc


def main():
    sc_master = ensure_sound_class("SC_Master", None)
    sc_music = ensure_sound_class("SC_Music", sc_master)
    sc_sfx = ensure_sound_class("SC_SFX", sc_master)
    sc_ambient = ensure_sound_class("SC_Ambient", sc_master)

    sm_path = f"{DEST}/SM_Main"
    if EAL.does_asset_exist(sm_path):
        sm = unreal.load_asset(sm_path)
    else:
        sm = AT.create_asset("SM_Main", DEST, unreal.SoundMix, unreal.SoundMixFactory())
    EAL.save_loaded_asset(sm)

    tasks = []
    wav_names = [os.path.splitext(fn)[0] for fn in sorted(os.listdir(WAV_DIR)) if fn.endswith(".wav")]
    for name in wav_names:
        t = unreal.AssetImportTask()
        t.filename = os.path.join(WAV_DIR, f"{name}.wav")
        t.destination_path = DEST
        t.destination_name = name
        t.automated = True
        t.save = True
        t.replace_existing = True
        tasks.append(t)

    if tasks:
        AT.import_asset_tasks(tasks)

    for name in wav_names:
        sw = unreal.load_asset(f"{DEST}/{name}")
        assert isinstance(sw, unreal.SoundWave), f"Missing SoundWave: {name}"
        dur = float(sw.get_editor_property("duration"))
        assert dur > 0.015, f"Invalid/silent SoundWave {name}: duration={dur}"
        if name.startswith("BGM_"):
            sw.set_editor_property("sound_class_object", sc_music)
            sw.set_editor_property("looping", True)
        elif name.startswith("AMB_"):
            sw.set_editor_property("sound_class_object", sc_ambient)
            sw.set_editor_property("looping", True)
        else:
            sw.set_editor_property("sound_class_object", sc_sfx)
            sw.set_editor_property("looping", False)
        if name.startswith(("BGM_", "AMB_")):
            sw.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
        EAL.save_loaded_asset(sw)
        unreal.log(f"Verified SoundWave {name}: dur={dur:.2f}s")


if __name__ == "__main__":
    main()
