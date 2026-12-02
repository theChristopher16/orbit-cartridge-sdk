#!/usr/bin/env python3
"""Pack the cartridge's course and two views of the shared racer mesh."""
from binascii import crc_hqx
from pathlib import Path
import argparse
import json

SOURCE = Path(__file__).resolve().parent
FLAGS = {"pad": 1, "barrier": 2, "gate": 4, "tower": 8}


def pack_course(root, identity):
    course = json.loads((SOURCE / "course.json").read_text())
    sections = course["sections"]
    avatar = bytes.fromhex(identity or course["id"])
    if len(avatar) != 8 or not 8 <= len(sections) <= 24 or not 1 <= course["laps"] <= 3:
        raise ValueError("Invalid cartridge identity or course length")
    payload = bytearray(b"AP\x01") + bytes([len(sections)]) + avatar + bytes([0, 0, 0, course["laps"]])
    ship = course["ship"]
    if len(ship["livery"]) != 3 or not 80 <= ship["wingspan"] <= 120 or not 0 <= ship["thrust_color"] <= 2:
        raise ValueError("Invalid spacecraft livery or geometry")
    for color in ship["livery"]:
        r, g, b = bytes.fromhex(color.removeprefix("#"))
        rgb565 = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3
        payload.extend(rgb565.to_bytes(2, "little"))
    payload.extend((ship["wingspan"], ship["thrust_color"]))
    for curve, grade, lane, flags in sections:
        if not -64 <= curve <= 64 or not -12 <= grade <= 12 or not -2 <= lane <= 2:
            raise ValueError("Course geometry out of range")
        payload.extend((curve & 255, grade & 255, lane & 255, sum(FLAGS[f] for f in set(flags))))
    payload.extend(crc_hqx(payload, 0xffff).to_bytes(2, "little"))
    data = ", ".join(f"0x{byte:02x}" for byte in payload)
    (root / "payload.h").write_text(f"#pragma once\nstatic const uint8_t apogee_payload[] = {{ {data} }};\n")
    (root / "apogee-run.pack").write_bytes(payload)


def write_mesh(root):
    data = json.loads((SOURCE / "craft.json").read_text())
    lines = ["#pragma once", "typedef struct { int8_t x, y, z; } MeshPoint;",
             "typedef struct { uint8_t a, b, c, material; } MeshFace;",
             "static const MeshPoint ap_mesh_points[] = {"]
    for component in data["components"]:
        lines.extend("    { " + ", ".join(map(str, point)) + " }," for point in component["points"])
    lines.extend(("};", "static const MeshFace ap_mesh_faces[] = {"))
    faces = []
    offset = 0
    for item in data["components"]:
        for face, material in item["faces"]:
            for i in range(1, len(face) - 1):
                triangle = [face[0] + offset, face[i] + offset, face[i + 1] + offset, material]
                depth = sum(item["points"][n][1] for n in (face[0], face[i], face[i + 1]))
                faces.append((depth, triangle))
        offset += len(item["points"])
    for _, face in sorted(faces, key=lambda row: -row[0]):
        lines.append("    { " + ", ".join(map(str, face)) + " },")
    lines.extend(("};", "static const uint16_t ap_mesh_colors[] = {"))
    for color in data["colors"]:
        rgb = [int(color[i:i+2], 16) for i in (1, 3, 5)]
        lines.append("    RGB(" + ", ".join(map(str, rgb)) + "),")
    lines.append("};")
    (root / "craft_mesh.h").write_text("\n".join(lines) + "\n")


parser = argparse.ArgumentParser()
parser.add_argument("output", type=Path)
parser.add_argument("--id")
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
pack_course(args.output, args.id)
write_mesh(args.output)
