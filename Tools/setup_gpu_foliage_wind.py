"""Attach lightweight GPU Sine wind WorldPositionOffset (with root Z lock) to foliage materials."""

import unreal

FOLIAGE_MESHES = [
    "/Game/PolyHaven/grass_medium_01",
    "/Game/Quaternius/Nature/Grass_Common_Short",
    "/Game/Quaternius/Nature/Grass_Wispy_Short",
    "/Game/Quaternius/Nature/Fern_1",
    "/Game/Quaternius/Nature/Clover_1",
    "/Game/Quaternius/Nature/Flower_3_Group",
    "/Game/Quaternius/Nature/Flower_4_Group",
]

visited_mats = set()
mel = unreal.MaterialEditingLibrary

for mesh_path in FOLIAGE_MESHES:
    sm = unreal.load_asset(mesh_path)
    if not sm:
        continue
    for i in range(sm.get_num_sections(0)):
        mat_iface = sm.get_material(i)
        if not mat_iface:
            continue
        base_mat = mat_iface.get_base_material() if hasattr(mat_iface, "get_base_material") else mat_iface
        if not isinstance(base_mat, unreal.Material):
            continue
        mpath = base_mat.get_path_name()
        if mpath in visited_mats:
            continue
        visited_mats.add(mpath)

        wpo_prop = getattr(unreal.MaterialProperty, "MP_WORLD_POSITION_OFFSET", None)
        if wpo_prop is None:
            for attr in dir(unreal.MaterialProperty):
                if "POSITION" in attr or "OFFSET" in attr:
                    wpo_prop = getattr(unreal.MaterialProperty, attr)
                    break

        has_wpo = False
        try:
            if wpo_prop is not None and mel.get_material_property_input_node(base_mat, wpo_prop):
                has_wpo = True
        except Exception:
            pass
        if has_wpo:
            unreal.log(f"WIND_MAT_ALREADY: {mpath}")
            continue

        # 1. 相位 = Time * 2.1 + (WorldPos.X + WorldPos.Y) * 0.015
        world_pos = mel.create_material_expression(base_mat, unreal.MaterialExpressionWorldPosition, -1100, 420)
        obj_pos = mel.create_material_expression(base_mat, unreal.MaterialExpressionObjectPositionWS, -1100, 640)

        mask_x = mel.create_material_expression(base_mat, unreal.MaterialExpressionComponentMask, -880, 380)
        mask_x.set_editor_property("r", True); mask_x.set_editor_property("g", False); mask_x.set_editor_property("b", False)
        mel.connect_material_expressions(world_pos, "", mask_x, "")

        mask_y = mel.create_material_expression(base_mat, unreal.MaterialExpressionComponentMask, -880, 460)
        mask_y.set_editor_property("r", False); mask_y.set_editor_property("g", True); mask_y.set_editor_property("b", False)
        mel.connect_material_expressions(world_pos, "", mask_y, "")

        add_xy = mel.create_material_expression(base_mat, unreal.MaterialExpressionAdd, -720, 420)
        mel.connect_material_expressions(mask_x, "", add_xy, "A")
        mel.connect_material_expressions(mask_y, "", add_xy, "B")

        c_spatial = mel.create_material_expression(base_mat, unreal.MaterialExpressionConstant, -720, 500)
        c_spatial.set_editor_property("r", 0.015)
        mul_sp = mel.create_material_expression(base_mat, unreal.MaterialExpressionMultiply, -580, 440)
        mel.connect_material_expressions(add_xy, "", mul_sp, "A")
        mel.connect_material_expressions(c_spatial, "", mul_sp, "B")

        time_node = mel.create_material_expression(base_mat, unreal.MaterialExpressionTime, -720, 300)
        c_speed = mel.create_material_expression(base_mat, unreal.MaterialExpressionConstant, -720, 360)
        c_speed.set_editor_property("r", 0.35)
        mul_t = mel.create_material_expression(base_mat, unreal.MaterialExpressionMultiply, -580, 330)
        mel.connect_material_expressions(time_node, "", mul_t, "A")
        mel.connect_material_expressions(c_speed, "", mul_t, "B")

        add_phase = mel.create_material_expression(base_mat, unreal.MaterialExpressionAdd, -440, 380)
        mel.connect_material_expressions(mul_t, "", add_phase, "A")
        mel.connect_material_expressions(mul_sp, "", add_phase, "B")

        sine_node = mel.create_material_expression(base_mat, unreal.MaterialExpressionSine, -320, 380)
        sine_node.set_editor_property("period", 1.0)
        mel.connect_material_expressions(add_phase, "", sine_node, "")

        # 2. 根部锁定遮罩 = clamp((WorldPos.Z - ObjectPos.Z) / 36.0, 0, 1)
        sub_pos = mel.create_material_expression(base_mat, unreal.MaterialExpressionSubtract, -880, 620)
        mel.connect_material_expressions(world_pos, "", sub_pos, "A")
        mel.connect_material_expressions(obj_pos, "", sub_pos, "B")

        mask_z = mel.create_material_expression(base_mat, unreal.MaterialExpressionComponentMask, -720, 620)
        mask_z.set_editor_property("r", False); mask_z.set_editor_property("g", False); mask_z.set_editor_property("b", True)
        mel.connect_material_expressions(sub_pos, "", mask_z, "")

        c_height = mel.create_material_expression(base_mat, unreal.MaterialExpressionConstant, -720, 700)
        c_height.set_editor_property("r", 36.0)
        div_h = mel.create_material_expression(base_mat, unreal.MaterialExpressionDivide, -580, 640)
        mel.connect_material_expressions(mask_z, "", div_h, "A")
        mel.connect_material_expressions(c_height, "", div_h, "B")

        clamp_z = mel.create_material_expression(base_mat, unreal.MaterialExpressionClamp, -440, 640)
        mel.connect_material_expressions(div_h, "", clamp_z, "")

        # 3. 风力方向向量 * Sine * RootMask
        c_wind_vec = mel.create_material_expression(base_mat, unreal.MaterialExpressionConstant3Vector, -440, 480)
        c_wind_vec.set_editor_property("constant", unreal.LinearColor(4.5, 2.5, 0.0, 1.0))

        mul_sway = mel.create_material_expression(base_mat, unreal.MaterialExpressionMultiply, -240, 460)
        mel.connect_material_expressions(sine_node, "", mul_sway, "A")
        mel.connect_material_expressions(c_wind_vec, "", mul_sway, "B")

        mul_final = mel.create_material_expression(base_mat, unreal.MaterialExpressionMultiply, -120, 520)
        mel.connect_material_expressions(mul_sway, "", mul_final, "A")
        mel.connect_material_expressions(clamp_z, "", mul_final, "B")

        if wpo_prop is not None:
            mel.connect_material_property(mul_final, "", wpo_prop)
            mel.recompile_material(base_mat)
            unreal.EditorAssetLibrary.save_asset(mpath)
            unreal.log(f"WIND_MAT_UPDATED: {mpath} ({wpo_prop})")
        else:
            unreal.log_warning(f"NO_WPO_PROP: {[a for a in dir(unreal.MaterialProperty) if a.startswith('MP_')]}")

unreal.log("GPU_WIND_SETUP_DONE")
