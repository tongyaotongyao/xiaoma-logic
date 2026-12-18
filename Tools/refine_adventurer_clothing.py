"""Refine the Adventurer's sleeve and shorts skin weights in the existing GLB.

Run on the skinned, unrefined Adventurer.glb. Retains materials, morphs, and
animation curves, and writes a separate output for Unreal mesh reimport.
"""
import argparse
from pathlib import Path
import json
import struct

import numpy as np

from add_adventurer_relaxed_hands import smooth


def refine(source, output):
    blob = source.read_bytes()
    magic, version, _, json_size, json_tag = struct.unpack_from("<4sIII4s", blob)
    assert (magic, version, json_tag) == (b"glTF", 2, b"JSON")
    document = json.loads(blob[20:20 + json_size])
    binary_size, binary_tag = struct.unpack_from("<I4s", blob, 20 + json_size)
    assert binary_tag == b"BIN\0"
    binary = bytearray(blob[28 + json_size:])
    assert len(binary) == binary_size

    def accessor_view(index, dtype, width):
        info = document["accessors"][index]
        view = document["bufferViews"][info["bufferView"]]
        dtype = np.dtype(dtype)
        return np.ndarray((info["count"], width), dtype, buffer=binary,
                          offset=view.get("byteOffset", 0) + info.get("byteOffset", 0),
                          strides=(view.get("byteStride", width * dtype.itemsize), dtype.itemsize))

    skin = document["skins"][0]
    joint_names = {document["nodes"][node]["name"]: index for index, node in enumerate(skin["joints"])}
    mesh = document["meshes"][0]
    extras = mesh.setdefault("extras", {})
    if extras.get("xiaomaClothingWeights"):
        raise ValueError("Supply the skinned Adventurer before clothing refinement")
    assert len(document["skins"]) == len(document["meshes"]) == 1
    for primitive in mesh["primitives"]:
        attrs = primitive["attributes"]
        positions = accessor_view(attrs["POSITION"], "<f4", 3)
        joints = accessor_view(attrs["JOINTS_0"], "u1", 4)
        weights = accessor_view(attrs["WEIGHTS_0"], "<f4", 4)
        # Source model is in a neutral A pose, with +Z forward in glTF.
        x, z, forward = positions.T
        width = np.abs(x)
        dense = np.zeros((len(x), len(joint_names)), dtype=np.float32)
        np.add.at(dense, (np.arange(len(x))[:, None], joints), weights)
        baseline = dense.copy()

        sleeve_edge = .161 - .053 * smooth(z, .535, .653)
        sleeve = (smooth(width, sleeve_edge - .012, sleeve_edge + .023)
                  * smooth(z, .527, .555) * (1. - smooth(z, .631, .662))
                  * smooth(forward, .040, .072) * (1. - smooth(forward, .158, .196)))
        # The outer white cap rides on the clavicle above the arm pivot.
        # Fade its influence inward so the neckline stays with the chest.
        shoulder_cap = (smooth(width, .105, .142) * smooth(z, .600, .650)
                        * (1. - smooth(z, .668, .691))
                        * smooth(forward, .045, .075) * (1. - smooth(forward, .160, .196)))
        # Keep the hem and the leg below it together, then fade thigh motion
        # all the way into the waistband so the front of the shorts can bend.
        shorts = (smooth(width, .004, .038) * (1. - smooth(width, .146, .178))
                  * smooth(z, .295, .328) * (1. - smooth(z, .487, .538)))
        thigh_fraction = 1. - smooth(z, .330, .495)

        def transfer(donor, recipient, fraction):
            movement = dense[:, joint_names[donor]] * fraction
            dense[:, joint_names[donor]] -= movement
            dense[:, joint_names[recipient]] += movement

        for side, sign in (("l", 1), ("r", -1)):
            side_mask = x * sign >= 0.
            for donor in ("chest", "spine"):
                transfer(donor, "upperarm." + side, sleeve * side_mask * .87)
                transfer(donor, "shoulder." + side, shoulder_cap * side_mask * .80)
            transfer("shoulder." + side, "upperarm." + side, sleeve * side_mask * .50)
            leg = "upperleg." + side
            pelvis_weight = dense[:, joint_names["hips"]]
            leg_weight = dense[:, joint_names[leg]]
            leg_target = (leg_weight + pelvis_weight) * thigh_fraction
            hip_transfer = (leg_target - leg_weight) * shorts * side_mask * .83
            dense[:, joint_names["hips"]] -= hip_transfer
            dense[:, joint_names[leg]] += hip_transfer

        changed = np.max(np.abs(dense - baseline), axis=1) > .0001
        top = np.argsort(-dense[changed], axis=1, kind="stable")[:, :4]
        values = np.take_along_axis(dense[changed], top, axis=1)
        assert np.all(values.sum(axis=1) > .98)
        joints[changed] = top
        weights[changed] = values / values.sum(axis=1, keepdims=True)
        assert np.allclose(weights.sum(axis=1), 1., atol=.001)
        print(f"Refined {np.count_nonzero(changed & ((sleeve + shoulder_cap) > 0.))} sleeve and "
              f"{np.count_nonzero(changed & (shorts > 0.))} shorts vertices")

    extras["xiaomaClothingWeights"] = 2
    data = json.dumps(document, separators=(",", ":")).encode("utf-8")
    data += b" " * (-len(data) % 4)
    temporary = output.with_suffix(".tmp")
    with temporary.open("wb") as stream:
        stream.write(struct.pack("<4sIII4s", b"glTF", 2, len(data) + len(binary) + 28, len(data), b"JSON"))
        stream.write(data)
        stream.write(struct.pack("<I4s", len(binary), b"BIN\0"))
        stream.write(binary)
    temporary.replace(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    refine(args.source, args.output)
