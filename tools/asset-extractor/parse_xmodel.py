#!/usr/bin/env python3
"""
CoD3 PS2 XModel Parser / Analyzer
==================================
Analiza y convierte modelos .xmodel / .xmodelparts / .xmodelsurfs
del formato PS2 (Id Tech 3 / Treyarch) a glTF 2.0 / OBJ / formato intermedio.

Estructura conocida de XModel (basado en CoD1-4, MW1-2):
- Header con magic, versión, numSurfaces, numBones, etc.
- Superficies (surfaces): vértices, índices, weights, material
- Esqueleto (bones): nombres, parent indices, bind poses
- LODs (Level of Detail)

NOTA: El formato exacto de CoD3 PS2 puede variar. Este script incluye
análisis heurístico para descubrir la estructura automáticamente.
"""

import struct
import sys
import argparse
from pathlib import Path
from typing import List, Optional, Tuple, BinaryIO
from dataclasses import dataclass, field
from enum import IntEnum
import json


class XModelVersion(IntEnum):
    COD2 = 3
    COD3 = 4      # Probable versión para CoD3
    COD4 = 5
    MW2 = 6


@dataclass
class XModelHeader:
    magic: bytes           # b'XMOD' o similar
    version: int
    num_bones: int
    num_surfaces: int
    num_lods: int
    flags: int
    bounds_min: Tuple[float, float, float]
    bounds_max: Tuple[float, float, float]
    radius: float
    # Campos adicionales según versión
    unk: bytes = b''


@dataclass
class XBone:
    name: str
    parent_index: int
    bind_pose: List[List[float]]  # 4x4 matrix
    # PS2 puede tener datos comprimidos


@dataclass
class XSurface:
    name: str
    material_name: str
    vertex_count: int
    triangle_count: int
    vertex_buffer_offset: int
    index_buffer_offset: int
    bone_indices: List[int]       # Bones que afectan esta superficie
    flags: int
    # Vertex format info
    has_normals: bool = True
    has_tangents: bool = False
    has_uv: bool = True
    has_color: bool = False
    has_bone_weights: bool = True
    num_bone_weights: int = 4     # Typical max 4


@dataclass
class XVertex:
    position: Tuple[float, float, float]
    normal: Tuple[float, float, float]
    tangent: Tuple[float, float, float, float]  # w = handedness
    uv: Tuple[float, float]
    color: Tuple[int, int, int, int]
    bone_weights: Tuple[float, float, float, float]
    bone_indices: Tuple[int, int, int, int]


class XModelParser:
    def __init__(self, filepath: Path, verbose: bool = False):
        self.filepath = filepath
        self.verbose = verbose
        self.data: bytes = b''
        self.offset = 0
        self.header: Optional[XModelHeader] = None
        self.bones: List[XBone] = []
        self.surfaces: List[XSurface] = []
        self.vertices: List[XVertex] = []
        self.indices: List[int] = []

    def log(self, msg: str):
        if self.verbose:
            print(f"  {msg}")

    def read_file(self):
        self.data = self.filepath.read_bytes()
        self.log(f"Leído {len(self.data)} bytes")

    def parse_header(self) -> bool:
        """Intenta parsear header con heurísticas"""
        if len(self.data) < 32:
            return False

        # Buscar magic conocido
        magic_offset = self._find_magic()
        if magic_offset < 0:
            self.log("No se encontró magic XMOD, intentando offset 0")
            magic_offset = 0

        self.offset = magic_offset
        self._parse_at_offset()
        return self.header is not None

    def _find_magic(self) -> int:
        """Busca magic XMOD en los primeros 1KB"""
        for i in range(min(1024, len(self.data) - 4)):
            if self.data[i:i+4] in (b'XMOD', b'MODE', b'MDL ', b'XMDL'):
                return i
        return -1

    def _parse_at_offset(self):
        """Parsea asumiendo estructura estándar CoD"""
        try:
            # Header típico (ajustar según versión real)
            # char magic[4]; int version; int numBones; int numSurfaces; ...
            fmt = '<4sIIIIIf f f f f f f f f f f'
            # magic, version, numBones, numSurfaces, numLODs, flags,
            # boundsMin[3], boundsMax[3], radius, [padding/unk]

            if self.offset + 4 > len(self.data):
                return

            magic = self.data[self.offset:self.offset+4]
            self.offset += 4

            if magic not in (b'XMOD', b'MODE', b'MDL ', b'XMDL'):
                self.log(f"Magic desconocido: {magic!r}, tentando parseo genérico")

            # Leer resto como enteros/flotantes
            vals = struct.unpack_from('<IIIIIf f f f f f f f f f f', self.data, self.offset)
            self.offset += 4 * 4 + 4 * 10  # 4 ints + 10 floats

            self.header = XModelHeader(
                magic=magic,
                version=vals[0],
                num_bones=vals[1],
                num_surfaces=vals[2],
                num_lods=vals[3],
                flags=vals[4],
                bounds_min=(vals[5], vals[6], vals[7]),
                bounds_max=(vals[8], vals[9], vals[10]),
                radius=vals[11]
            )
            self.log(f"Header: v{self.header.version}, bones={self.header.num_bones}, "
                     f"surfs={self.header.num_surfaces}, lods={self.header.num_lods}")

        except struct.error as e:
            self.log(f"Error parseando header: {e}")

    def analyze_unknown(self):
        """Análisis heurístico cuando el header no parsea"""
        self.log("=== ANÁLISIS HEURÍSTICO ===")

        # Buscar strings (nombres de huesos, materiales)
        strings = self._find_strings(min_len=3, max_len=64)
        self.log(f"Strings encontrados: {len(strings)}")
        for s in strings[:20]:
            self.log(f"  @0x{s[0]:x}: {s[1]}")

        # Buscar patrones de matriz 4x4 (16 floats = 64 bytes)
        matrices = self._find_matrices()
        self.log(f"Posibles matrices 4x4: {len(matrices)}")

        # Buscar tablas de índices (uint16/uint32)
        idx_tables = self._find_index_tables()
        self.log(f"Posibles index buffers: {len(idx_tables)}")

        # Buscar vertex buffers (patrones de floats)
        vert_tables = self._find_vertex_buffers()
        self.log(f"Posibles vertex buffers: {len(vert_tables)}")

    def _find_strings(self, min_len=3, max_len=64) -> List[Tuple[int, str]]:
        results = []
        i = 0
        while i < len(self.data):
            if 32 <= self.data[i] <= 126:  # printable ASCII
                start = i
                while i < len(self.data) and 32 <= self.data[i] <= 126:
                    i += 1
                if min_len <= i - start <= max_len:
                    results.append((start, self.data[start:i].decode('ascii', errors='ignore')))
            else:
                i += 1
        return results

    def _find_matrices(self) -> List[int]:
        """Busca secuencias de 16 floats que parezcan matrices"""
        results = []
        for i in range(0, len(self.data) - 64, 4):
            try:
                vals = struct.unpack_from('<16f', self.data, i)
                # Heurística: matriz identidad o transform razonable
                if abs(vals[0] - 1.0) < 0.1 and abs(vals[5] - 1.0) < 0.1 and \
                   abs(vals[10] - 1.0) < 0.1 and abs(vals[15] - 1.0) < 0.1:
                    results.append(i)
            except struct.error:
                pass
        return results

    def _find_index_tables(self) -> List[Tuple[int, int, str]]:
        """Busca buffers de índices (uint16 o uint32)"""
        results = []
        for i in range(0, len(self.data) - 4, 2):
            # uint16
            if i + 2 <= len(self.data):
                val = struct.unpack_from('<H', self.data, i)[0]
                if val < 10000:  # índice razonable
                    # Verificar secuencia
                    count = 0
                    for j in range(i, min(i + 2000, len(self.data)), 2):
                        try:
                            v = struct.unpack_from('<H', self.data, j)[0]
                            if v < 10000:
                                count += 1
                            else:
                                break
                        except struct.error:
                            break
                    if count > 50:
                        results.append((i, count, 'uint16'))

            # uint32
            if i + 4 <= len(self.data):
                val = struct.unpack_from('<I', self.data, i)[0]
                if val < 10000:
                    count = 0
                    for j in range(i, min(i + 4000, len(self.data)), 4):
                        try:
                            v = struct.unpack_from('<I', self.data, j)[0]
                            if v < 10000:
                                count += 1
                            else:
                                break
                        except struct.error:
                            break
                    if count > 50:
                        results.append((i, count, 'uint32'))
        return results[:10]

    def _find_vertex_buffers(self) -> List[int]:
        """Busca buffers de vértices (patrones de 3 floats = posición)"""
        results = []
        for i in range(0, len(self.data) - 48, 4):
            try:
                # 3 posiciones consecutivas que parezcan coordenadas 3D
                p1 = struct.unpack_from('<3f', self.data, i)
                p2 = struct.unpack_from('<3f', self.data, i + 12)
                p3 = struct.unpack_from('<3f', self.data, i + 24)
                # Coordenadas razonables (-1000 a 1000)
                if all(-1000 < v < 1000 for v in p1 + p2 + p3):
                    # Verificar stride consistente
                    stride = self._guess_vertex_stride(i)
                    if stride > 0:
                        results.append(i)
            except struct.error:
                pass
        return results[:10]

    def _guess_vertex_stride(self, start: int) -> int:
        """Adivina el stride del vertex buffer"""
        common_strides = [12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52, 56, 60, 64, 68, 72, 76, 80]
        for stride in common_strides:
            ok = True
            for v in range(5):  # Verificar 5 vértices
                try:
                    pos = struct.unpack_from('<3f', self.data, start + v * stride)
                    if not all(-1000 < x < 1000 for x in pos):
                        ok = False
                        break
                except struct.error:
                    ok = False
                    break
            if ok:
                return stride
        return 0

    def dump_info(self, output: Path):
        """Guarda análisis en JSON"""
        info = {
            "file": str(self.filepath),
            "size": len(self.data),
            "header": {
                "magic": self.header.magic.hex() if self.header else None,
                "version": self.header.version if self.header else None,
                "num_bones": self.header.num_bones if self.header else None,
                "num_surfaces": self.header.num_surfaces if self.header else None,
                "num_lods": self.header.num_lods if self.header else None,
                "bounds_min": list(self.header.bounds_min) if self.header else None,
                "bounds_max": list(self.header.bounds_max) if self.header else None,
                "radius": self.header.radius if self.header else None,
            } if self.header else None,
        }
        output.write_text(json.dumps(info, indent=2))
        self.log(f"Info guardada en {output}")


def main():
    parser = argparse.ArgumentParser(description="CoD3 PS2 XModel Analyzer")
    parser.add_argument('input', help='Archivo .xmodel / .xmodelparts / .xmodelsurfs')
    parser.add_argument('-o', '--output', help='Archivo JSON de salida')
    parser.add_argument('-v', '--verbose', action='store_true')
    parser.add_argument('--analyze-only', action='store_true', help='Solo análisis heurístico')
    args = parser.parse_args()

    filepath = Path(args.input)
    if not filepath.exists():
        print(f"Error: {filepath} no existe")
        sys.exit(1)

    xp = XModelParser(filepath, args.verbose)
    xp.read_file()
    xp.parse_header()

    if args.analyze_only or xp.header is None:
        xp.analyze_unknown()

    if args.output:
        xp.dump_info(Path(args.output))

    # Resumen
    print(f"\n=== {filepath.name} ===")
    print(f"Tamaño: {len(xp.data)} bytes")
    if xp.header:
        print(f"Versión: {xp.header.version}")
        print(f"Bones: {xp.header.num_bones}")
        print(f"Surfaces: {xp.header.num_surfaces}")
        print(f"LODs: {xp.header.num_lods}")
        print(f"Bounds: {xp.header.bounds_min} -> {xp.header.bounds_max}")
        print(f"Radius: {xp.header.radius}")
    else:
        print("Header no parseado - usar --analyze-only para heurística")


if __name__ == '__main__':
    main()