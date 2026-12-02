#!/usr/bin/env python3
"""
CoD3 PS2 BSP (Binary Space Partitioning) Parser
================================================
Analiza mapas .bsp / .d3dbsp del motor Id Tech 3 modificado (Treyarch).
Estructura basada en Quake 3 BSP + extensiones CoD.

Formato BSP estándar (Q3):
- Header: magic 'IBSP', version, lump directory
- Lumps (17+): entities, textures, planes, nodes, leafs, leafsurfaces,
              leafbrushes, models, brushes, brushsides, vertices,
              meshverts, effects, faces, lightmaps, lightvols, visdata

CoD añade: fog, skybox, decals, props, pathfinding, zones, etc.
"""

import struct
import sys
import argparse
from pathlib import Path
from typing import List, Optional, Tuple, BinaryIO
from dataclasses import dataclass, field
from enum import IntEnum
import json


class BSPLumpIndex(IntEnum):
    ENTITIES = 0
    TEXTURES = 1
    PLANES = 2
    NODES = 3
    LEAFS = 4
    LEAFSURFACES = 5
    LEAFBRUSHES = 6
    MODELS = 7
    BRUSHES = 8
    BRUSHSIDES = 9
    VERTICES = 10
    MESHVERTS = 11
    EFFECTS = 12
    FACES = 13
    LIGHTMAPS = 14
    LIGHTVOLS = 15
    VISDATA = 16
    # CoD extensions (pueden variar)
    FOG = 17
    SKYBOX = 18
    DECALS = 19
    PROPS = 20
    PATHFINDING = 21
    ZONES = 22


@dataclass
class BSPLump:
    offset: int
    length: int
    version: int
    fourcc: bytes


@dataclass
class BSPHeader:
    magic: bytes
    version: int
    lumps: List[BSPLump]


@dataclass
class BSPPlane:
    normal: Tuple[float, float, float]
    dist: float
    type: int  # 0=x, 1=y, 2=z, 3=non-axial


@dataclass
class BSPNode:
    plane: int
    children: Tuple[int, int]  # negative = leaf
    mins: Tuple[int, int, int]
    maxs: Tuple[int, int, int]


@dataclass
class BSPLeaf:
    cluster: int
    area: int
    mins: Tuple[int, int, int]
    maxs: Tuple[int, int, int]
    leafface: int
    n_leaffaces: int
    leafbrush: int
    n_leafbrushes: int


@dataclass
class BSPVertex:
    position: Tuple[float, float, float]
    texcoord: Tuple[float, float]
    lightmap: Tuple[float, float]
    normal: Tuple[float, float, float]
    color: Tuple[int, int, int, int]


@dataclass
class BSPFace:
    texture: int
    effect: int
    type: int  # 1=polygon, 2=patch, 3=mesh, 4=billboard
    vertex: int
    n_vertexes: int
    meshvert: int
    n_meshverts: int
    lm_index: int
    lm_start: Tuple[int, int]
    lm_size: Tuple[int, int]
    lm_origin: Tuple[float, float, float]
    lm_vecs: List[List[float]]  # 2x3
    normal: Tuple[float, float, float]
    patch_size: Tuple[int, int]


class BSPParser:
    def __init__(self, filepath: Path, verbose: bool = False):
        self.filepath = filepath
        self.verbose = verbose
        self.data: bytes = b''
        self.header: Optional[BSPHeader] = None
        self.lumps_data: dict = {}

    def log(self, msg: str):
        if self.verbose:
            print(f"  {msg}")

    def read_file(self):
        self.data = self.filepath.read_bytes()
        self.log(f"Leído {len(self.data)} bytes")

    def parse(self) -> bool:
        if len(self.data) < 8:
            return False

        magic = self.data[0:4]
        version = struct.unpack_from('<I', self.data, 4)[0]

        self.log(f"Magic: {magic!r}, Version: {version}")

        if magic not in (b'IBSP', b'PDSB', b'BSP '):
            self.log(f"Magic desconocido: {magic!r}")
            # Intentar de todas formas

        # Leer directory de lumps (17+ lumps * 16 bytes = 272+ bytes)
        lump_count = 17  # Mínimo estándar
        if len(self.data) >= 8 + lump_count * 16:
            lump_count = (len(self.data) - 8) // 16
            lump_count = min(lump_count, 32)  # Límite razonable

        lumps = []
        for i in range(lump_count):
            off = 8 + i * 16
            if off + 16 > len(self.data):
                break
            offset, length, version_l, fourcc = struct.unpack_from('<II4sI', self.data, off)
            # En Q3, fourcc es 0 o identificador
            lumps.append(BSPLump(offset, length, version_l, fourcc))
            self.log(f"  Lump {i}: offset={offset}, len={length}, ver={version_l}, fourcc={fourcc!r}")

        self.header = BSPHeader(magic, version, lumps)

        # Parsear lumps clave
        self._parse_entities()
        self._parse_textures()
        self._parse_planes()
        self._parse_nodes()
        self._parse_leafs()
        self._parse_vertices()
        self._parse_faces()

        return True

    def _read_lump(self, index: int) -> bytes:
        if index >= len(self.header.lumps):
            return b''
        lump = self.header.lumps[index]
        if lump.offset + lump.length > len(self.data):
            return b''
        return self.data[lump.offset:lump.offset + lump.length]

    def _parse_entities(self):
        data = self._read_lump(BSPLumpIndex.ENTITIES)
        if data:
            # Entities es texto plano (key/value pairs)
            text = data.decode('ascii', errors='ignore')
            self.lumps_data['entities_text'] = text
            self.log(f"Entities: {len(text)} chars, {text.count('{')} entities")

    def _parse_textures(self):
        data = self._read_lump(BSPLumpIndex.TEXTURES)
        if not data:
            return

        # Q3 texture: char name[64], int flags, int contents
        stride = 64 + 4 + 4
        count = len(data) // stride
        textures = []
        for i in range(count):
            off = i * stride
            name = data[off:off+64].split(b'\x00')[0].decode('ascii', errors='ignore')
            flags, contents = struct.unpack_from('<II', data, off + 64)
            textures.append({"name": name, "flags": flags, "contents": contents})

        self.lumps_data['textures'] = textures
        self.log(f"Textures: {len(textures)}")

    def _parse_planes(self):
        data = self._read_lump(BSPLumpIndex.PLANES)
        if not data:
            return

        stride = 4 * 4  # 3 floats normal + 1 float dist + 1 int type (padding?)
        count = len(data) // 16
        planes = []
        for i in range(count):
            off = i * 16
            nx, ny, nz, dist, ptype = struct.unpack_from('<ffffi', data, off)
            planes.append({"normal": [nx, ny, nz], "dist": dist, "type": ptype})

        self.lumps_data['planes'] = planes
        self.log(f"Planes: {len(planes)}")

    def _parse_nodes(self):
        data = self._read_lump(BSPLumpIndex.NODES)
        if not data:
            return

        stride = 4 + 4 + 4 + 3*4 + 3*4  # plane, children[2], mins[3], maxs[3]
        count = len(data) // stride
        nodes = []
        for i in range(count):
            off = i * stride
            plane, child0, child1 = struct.unpack_from('<iii', data, off)
            mins = struct.unpack_from('<iii', data, off + 12)
            maxs = struct.unpack_from('<iii', data, off + 24)
            nodes.append({"plane": plane, "children": [child0, child1],
                          "mins": mins, "maxs": maxs})

        self.lumps_data['nodes'] = nodes
        self.log(f"Nodes: {len(nodes)}")

    def _parse_leafs(self):
        data = self._read_lump(BSPLumpIndex.LEAFS)
        if not data:
            return

        stride = 4*8  # cluster, area, mins[3], maxs[3], leafface, n_leaffaces, leafbrush, n_leafbrushes
        count = len(data) // stride
        leafs = []
        for i in range(count):
            off = i * stride
            vals = struct.unpack_from('<iiiiiiiii', data, off)
            leafs.append({
                "cluster": vals[0], "area": vals[1],
                "mins": vals[2:5], "maxs": vals[5:8],
                "leafface": vals[8], "n_leaffaces": vals[9],
                "leafbrush": vals[10], "n_leafbrushes": vals[11]
            })

        self.lumps_data['leafs'] = leafs
        self.log(f"Leafs: {len(leafs)}")

    def _parse_vertices(self):
        data = self._read_lump(BSPLumpIndex.VERTICES)
        if not data:
            return

        # Q3 vertex: float[3] pos, float[2] texcoord, float[2] lightmap, float[3] normal, byte[4] color
        stride = 3*4 + 2*4 + 2*4 + 3*4 + 4
        count = len(data) // stride
        vertices = []
        for i in range(count):
            off = i * stride
            pos = struct.unpack_from('<fff', data, off)
            tc = struct.unpack_from('<ff', data, off + 12)
            lm = struct.unpack_from('<ff', data, off + 20)
            norm = struct.unpack_from('<fff', data, off + 28)
            color = data[off + 40:off + 44]
            vertices.append({
                "position": pos, "texcoord": tc, "lightmap": lm,
                "normal": norm, "color": list(color)
            })

        self.lumps_data['vertices'] = vertices
        self.log(f"Vertices: {len(vertices)}")

    def _parse_faces(self):
        data = self._read_lump(BSPLumpIndex.FACES)
        if not data:
            return

        # Q3 face: 56 bytes (varía ligeramente en CoD)
        stride = 56
        count = len(data) // stride
        faces = []
        for i in range(count):
            off = i * stride
            vals = struct.unpack_from('<iiiiiiiiiiifffffffff', data, off)
            # texture, effect, type, vertex, n_vertexes, meshvert, n_meshverts,
            # lm_index, lm_start[2], lm_size[2], lm_origin[3], lm_vecs[2][3], normal[3], patch_size[2]
            faces.append({
                "texture": vals[0], "effect": vals[1], "type": vals[2],
                "vertex": vals[3], "n_vertexes": vals[4],
                "meshvert": vals[5], "n_meshverts": vals[6],
                "lm_index": vals[7], "lm_start": [vals[8], vals[9]],
                "lm_size": [vals[10], vals[11]],
                "lm_origin": [vals[12], vals[13], vals[14]],
                "lm_vecs": [[vals[15], vals[16], vals[17]],
                            [vals[18], vals[19], vals[20]]],
                "normal": [vals[21], vals[22], vals[23]],
                "patch_size": [vals[24], vals[25]]
            })

        self.lumps_data['faces'] = faces
        self.log(f"Faces: {len(faces)}")

    def dump_info(self, output: Path):
        info = {
            "file": str(self.filepath),
            "size": len(self.data),
            "header": {
                "magic": self.header.magic.hex() if self.header else None,
                "version": self.header.version if self.header else None,
                "lump_count": len(self.header.lumps) if self.header else 0
            } if self.header else None,
            "lumps": {}
        }

        if self.header:
            for i, lump in enumerate(self.header.lumps):
                name = BSPLumpIndex(i).name if i in BSPLumpIndex._value2member_map_ else f"LUMP_{i}"
                info["lumps"][name] = {
                    "index": i, "offset": lump.offset, "length": lump.length,
                    "version": lump.version, "fourcc": lump.fourcc.hex()
                }

        # Resumen de datos parseados
        for key, val in self.lumps_data.items():
            if isinstance(val, list):
                info["lumps"][key] = {"count": len(val), "sample": val[:3] if val else []}
            elif isinstance(val, str):
                info["lumps"][key] = {"length": len(val), "preview": val[:200]}

        output.write_text(json.dumps(info, indent=2))
        self.log(f"Info guardada en {output}")

    def export_obj(self, output_dir: Path):
        """Exporta geometría visible a OBJ para inspección"""
        if not self.lumps_data.get('vertices') or not self.lumps_data.get('faces'):
            return

        output_dir.mkdir(parents=True, exist_ok=True)
        obj_path = output_dir / f"{self.filepath.stem}.obj"
        mtl_path = output_dir / f"{self.filepath.stem}.mtl"

        verts = self.lumps_data['vertices']
        faces = self.lumps_data['faces']
        textures = self.lumps_data.get('textures', [])

        with open(obj_path, 'w') as f:
            f.write(f"# CoD3 BSP Export: {self.filepath.name}\n")
            f.write(f"mtllib {self.filepath.stem}.mtl\n\n")

            # Vértices
            for v in verts:
                f.write(f"v {v['position'][0]} {v['position'][1]} {v['position'][2]}\n")

            # UVs
            for v in verts:
                f.write(f"vt {v['texcoord'][0]} {1.0 - v['texcoord'][1]}\n")  # Flip V

            # Normales
            for v in verts:
                f.write(f"vn {v['normal'][0]} {v['normal'][1]} {v['normal'][2]}\n")

            # Caras por textura
            current_mat = None
            for i, face in enumerate(faces):
                if face['n_vertexes'] < 3:
                    continue

                tex_idx = face['texture']
                mat_name = textures[tex_idx]['name'] if tex_idx < len(textures) else f"tex_{tex_idx}"

                if mat_name != current_mat:
                    f.write(f"\nusemtl {mat_name}\n")
                    current_mat = mat_name

                # Triangulación simple (fan)
                base = face['vertex']
                for j in range(1, face['n_vertexes'] - 1):
                    v0 = base + 1
                    v1 = base + j + 1
                    v2 = base + j
                    f.write(f"f {v0}/{v0}/{v0} {v1}/{v1}/{v1} {v2}/{v2}/{v2}\n")

        # MTL básico
        with open(mtl_path, 'w') as f:
            for tex in textures:
                f.write(f"newmtl {tex['name']}\n")
                f.write(f"  Ka 0.5 0.5 0.5\n")
                f.write(f"  Kd 0.8 0.8 0.8\n")
                f.write(f"  Ks 0.0 0.0 0.0\n\n")

        self.log(f"OBJ exportado a {obj_path}")


def main():
    parser = argparse.ArgumentParser(description="CoD3 PS2 BSP Parser")
    parser.add_argument('input', help='Archivo .bsp / .d3dbsp')
    parser.add_argument('-o', '--output', help='Directorio salida OBJ')
    parser.add_argument('-i', '--info', help='Archivo JSON info')
    parser.add_argument('-v', '--verbose', action='store_true')
    args = parser.parse_args()

    filepath = Path(args.input)
    if not filepath.exists():
        print(f"Error: {filepath} no existe")
        sys.exit(1)

    bp = BSPParser(filepath, args.verbose)
    bp.read_file()

    if bp.parse():
        if args.info:
            bp.dump_info(Path(args.info))
        if args.output:
            bp.export_obj(Path(args.output))

        print(f"\n=== {filepath.name} ===")
        if bp.header:
            print(f"Versión: {bp.header.version}")
            print(f"Lumps: {len(bp.header.lumps)}")
        for key, val in bp.lumps_data.items():
            if isinstance(val, list):
                print(f"  {key}: {len(val)}")
            elif isinstance(val, str):
                print(f"  {key}: {len(val)} chars")
    else:
        print("No se pudo parsear")
        sys.exit(1)


if __name__ == '__main__':
    main()