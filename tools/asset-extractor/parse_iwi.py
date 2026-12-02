#!/usr/bin/env python3
"""
CoD3 PS2 IWI (IW Image) Texture Parser
=======================================
Analiza y convierte texturas .iwi del formato propietario PS2
a formatos modernos (DDS, KTX2, PNG).

Formato IWI (basado en CoD2/CoD4/MW2, adaptado para PS2):
- Header: magic 'IWff' o 'IWI ', versión, dimensiones, formato, mipmaps
- Data: datos de textura (puede ser swizzled/tiled para PS2 GS)

Formatos PS2 GS comunes:
- PSMCT32 (32-bit RGBA)
- PSMCT24 (24-bit RGB)
- PSMCT16 (16-bit RGB5A1 / RGB565)
- PSMT8  (8-bit paletted)
- PSMT4  (4-bit paletted)
- Compressed: DXT1/3/5 (poco probable en PS2 nativo)

El PS2 usa "swizzling" para texturas - hay que des-swizzle para leer lineal.
"""

import struct
import sys
import argparse
from pathlib import Path
from typing import List, Optional, Tuple, BinaryIO
from dataclasses import dataclass
from enum import IntEnum
import json

try:
    from PIL import Image
    HAS_PIL = True
except ImportError:
    HAS_PIL = False
    print("Advertencia: Pillow no instalado. pip install pillow")


class IWIFormat(IntEnum):
    """Formatos de textura conocidos en CoD"""
    RGBA8888 = 0      # 32-bit
    RGB888 = 1        # 24-bit
    RGBA5551 = 2      # 16-bit
    RGB565 = 3        # 16-bit
    DXT1 = 4
    DXT3 = 5
    DXT5 = 6
    A8 = 7            # Alpha only
    L8 = 8            # Luminance
    # PS2-specific (swizzled)
    PSMCT32 = 0x10
    PSMCT24 = 0x11
    PSMCT16 = 0x12
    PSMT8 = 0x13
    PSMT4 = 0x14
    PSMZ32 = 0x15     # Depth
    PSMZ24 = 0x16
    PSMZ16 = 0x17


@dataclass
class IWIHeader:
    magic: bytes
    version: int
    width: int
    height: int
    depth: int          # 1 para 2D, >1 para 3D/array
    mip_count: int
    format: int
    flags: int
    data_size: int
    # Campos extendidos
    palette_offset: int = 0
    palette_size: int = 0
    unk: bytes = b''


@dataclass
class IWIMipLevel:
    level: int
    width: int
    height: int
    offset: int
    size: int
    data: bytes = b''


class IWIParser:
    def __init__(self, filepath: Path, verbose: bool = False):
        self.filepath = filepath
        self.verbose = verbose
        self.data: bytes = b''
        self.header: Optional[IWIHeader] = None
        self.mips: List[IWIMipLevel] = []
        self.palette: bytes = b''

    def log(self, msg: str):
        if self.verbose:
            print(f"  {msg}")

    def read_file(self):
        self.data = self.filepath.read_bytes()
        self.log(f"Leído {len(self.data)} bytes")

    def parse(self) -> bool:
        if len(self.data) < 32:
            self.log("Archivo demasiado pequeño")
            return False

        # Buscar magic
        magic_offset = self._find_magic()
        if magic_offset < 0:
            self.log("No se encontró magic IWI, intentando offset 0")
            magic_offset = 0

        offset = magic_offset

        # Header típico IWI (CoD2/4 estilo)
        # char magic[4]; short version; short format; int width; int height;
        # int depth; int mipCount; int flags; int dataSize; ...
        try:
            magic = self.data[offset:offset+4]
            offset += 4

            # Probar múltiples layouts de header
            header_parsed = False

            # Layout 1: CoD4/Modern Warfare
            if len(self.data) >= offset + 40:
                vals = struct.unpack_from('<HHIIIIIII', self.data, offset)
                version, fmt, width, height, depth, mip_count, flags, data_size, _ = vals
                if 1 <= version <= 10 and 1 <= width <= 4096 and 1 <= height <= 4096:
                    self.header = IWIHeader(
                        magic=magic, version=version, width=width, height=height,
                        depth=depth, mip_count=mip_count, format=fmt, flags=flags,
                        data_size=data_size
                    )
                    offset += 36
                    header_parsed = True

            # Layout 2: CoD2/3 estilo simplificado
            if not header_parsed and len(self.data) >= offset + 32:
                vals = struct.unpack_from('<HHIIIIII', self.data, offset)
                version, fmt, width, height, mip_count, flags, data_size, _ = vals
                if 1 <= version <= 10 and 1 <= width <= 4096 and 1 <= height <= 4096:
                    self.header = IWIHeader(
                        magic=magic, version=version, width=width, height=height,
                        depth=1, mip_count=mip_count, format=fmt, flags=flags,
                        data_size=data_size
                    )
                    offset += 28
                    header_parsed = True

            if not header_parsed:
                self.log("No se pudo parsear header con layouts conocidos")
                return False

            self.log(f"Header: {self.header.width}x{self.header.height}, "
                     f"mips={self.header.mip_count}, fmt=0x{self.header.format:02x}, "
                     f"dataSize={self.header.data_size}")

            # Parsear mipmaps
            self._parse_mips(offset)

            # Buscar paleta si formato paletted
            if self.header.format in (IWIFormat.PSMT8, IWIFormat.PSMT4, 8, 9):
                self._find_palette()

            return True

        except struct.error as e:
            self.log(f"Error parseando: {e}")
            return False

    def _find_magic(self) -> int:
        for i in range(min(512, len(self.data) - 4)):
            if self.data[i:i+4] in (b'IWI ', b'IWff', b'IWFF', b'TEX ', b'DDS '):
                return i
        return -1

    def _parse_mips(self, offset: int):
        """Parsea tabla de mipmaps y datos"""
        # En CoD, los mipmaps suelen estar secuenciales después del header
        # o hay una tabla de offsets/tamaños
        remaining = len(self.data) - offset
        expected = self.header.data_size

        if remaining >= expected:
            # Datos contiguos
            mip_data = self.data[offset:offset+expected]
            self._split_mips_contiguous(mip_data)
        else:
            self.log(f"Datos incompletos: {remaining} vs {expected} esperados")

    def _split_mips_contiguous(self, data: bytes):
        """Divide datos contiguos en mipmaps"""
        w, h = self.header.width, self.header.height
        fmt = self.header.format
        bpp = self._bytes_per_pixel(fmt)

        offset = 0
        for i in range(self.header.mip_count):
            mw = max(1, w >> i)
            mh = max(1, h >> i)

            # Calcular tamaño considerando alineación PS2 (bloques de 32/64 bytes)
            row_bytes = ((mw * bpp + 31) // 32) * 32  # Alineado a 32 bytes (PS2 GS)
            mip_size = row_bytes * mh

            if offset + mip_size <= len(data):
                mip_data = data[offset:offset+mip_size]
                self.mips.append(IWIMipLevel(i, mw, mh, offset, len(mip_data), mip_data))
                offset += mip_size
            else:
                # Último mip - tomar lo que quede
                mip_data = data[offset:]
                self.mips.append(IWIMipLevel(i, mw, mh, offset, len(mip_data), mip_data))
                break

        self.log(f"Mipmaps parseados: {len(self.mips)}")

    def _bytes_per_pixel(self, fmt: int) -> int:
        fmt_map = {
            IWIFormat.RGBA8888: 4, IWIFormat.PSMCT32: 4,
            IWIFormat.RGB888: 3, IWIFormat.PSMCT24: 3,
            IWIFormat.RGBA5551: 2, IWIFormat.RGB565: 2, IWIFormat.PSMCT16: 2,
            IWIFormat.DXT1: 0.5, IWIFormat.DXT3: 1, IWIFormat.DXT5: 1,
            IWIFormat.A8: 1, IWIFormat.L8: 1, IWIFormat.PSMT8: 1,
            IWIFormat.PSMT4: 0.5,
        }
        return int(fmt_map.get(fmt, 4))

    def _find_palette(self):
        """Busca paleta al final del archivo o en offset conocido"""
        # Paletas PS2: 256 entradas * 4 bytes (RGBA) = 1KB para PSMT8
        # o 16 entradas * 4 bytes = 64 bytes para PSMT4
        pal_size = 1024 if self.header.format == IWIFormat.PSMT8 else 64

        # Buscar al final
        if len(self.data) >= pal_size:
            self.palette = self.data[-pal_size:]
            self.log(f"Paleta encontrada al final: {len(self.palette)} bytes")

    def deswizzle_ps2(self, data: bytes, width: int, height: int, fmt: int) -> bytes:
        """
        Des-swizzle textura PS2 GS a lineal.
        PS2 usa swizzling de 32x32 o 64x64 tiles.
        """
        bpp = self._bytes_per_pixel(fmt)
        block_w = 32 if fmt != IWIFormat.PSMT4 else 64
        block_h = 32

        # Para simplicidad, implementar des-swizzle básico
        # Versión completa requiere conocer el patrón exacto del juego
        if width <= block_w and height <= block_h:
            return data  # Ya lineal si cabe en un tile

        # TODO: Implementar des-swizzle completo
        self.log("WARNING: Des-swizzle no implementado completamente")
        return data

    def mip_to_image(self, mip: IWIMipLevel) -> Optional['Image.Image']:
        """Convierte un mipmap a PIL Image"""
        if not HAS_PIL:
            return None

        fmt = self.header.format
        w, h = mip.width, mip.height
        data = mip.data

        # Des-swizzle si es formato PS2
        if fmt in (IWIFormat.PSMCT32, IWIFormat.PSMCT24, IWIFormat.PSMCT16,
                   IWIFormat.PSMT8, IWIFormat.PSMT4):
            data = self.deswizzle_ps2(data, w, h, fmt)

        try:
            if fmt in (IWIFormat.RGBA8888, IWIFormat.PSMCT32):
                img = Image.frombytes('RGBA', (w, h), data, 'raw', 'RGBA', 0, 1)
            elif fmt in (IWIFormat.RGB888, IWIFormat.PSMCT24):
                img = Image.frombytes('RGB', (w, h), data, 'raw', 'RGB', 0, 1)
            elif fmt in (IWIFormat.RGBA5551, IWIFormat.PSMCT16):
                # 16-bit RGB5A1 - convertir manualmente
                img = self._decode_rgb5a1(data, w, h)
            elif fmt == IWIFormat.RGB565:
                img = self._decode_rgb565(data, w, h)
            elif fmt in (IWIFormat.PSMT8, 8):
                img = self._decode_paletted(data, w, h, 256)
            elif fmt in (IWIFormat.PSMT4, 9):
                img = self._decode_paletted(data, w, h, 16)
            elif fmt == IWIFormat.DXT1:
                img = Image.frombytes('RGBA', (w, h), data, 'raw', 'DXT1', 0, 1)
            elif fmt == IWIFormat.DXT3:
                img = Image.frombytes('RGBA', (w, h), data, 'raw', 'DXT3', 0, 1)
            elif fmt == IWIFormat.DXT5:
                img = Image.frombytes('RGBA', (w, h), data, 'raw', 'DXT5', 0, 1)
            else:
                self.log(f"Formato no soportado: 0x{fmt:02x}")
                return None

            return img

        except Exception as e:
            self.log(f"Error decodificando mip {mip.level}: {e}")
            return None

    def _decode_rgb5a1(self, data: bytes, w: int, h: int) -> 'Image.Image':
        img = Image.new('RGBA', (w, h))
        pixels = []
        for i in range(0, len(data), 2):
            if i + 1 >= len(data):
                break
            val = struct.unpack_from('<H', data, i)[0]
            r = ((val >> 10) & 0x1F) << 3
            g = ((val >> 5) & 0x1F) << 3
            b = (val & 0x1F) << 3
            a = 255 if (val >> 15) & 1 else 0
            pixels.append((r, g, b, a))
        img.putdata(pixels[:w*h])
        return img

    def _decode_rgb565(self, data: bytes, w: int, h: int) -> 'Image.Image':
        img = Image.new('RGB', (w, h))
        pixels = []
        for i in range(0, len(data), 2):
            if i + 1 >= len(data):
                break
            val = struct.unpack_from('<H', data, i)[0]
            r = ((val >> 11) & 0x1F) << 3
            g = ((val >> 5) & 0x3F) << 2
            b = (val & 0x1F) << 3
            pixels.append((r, g, b))
        img.putdata(pixels[:w*h])
        return img

    def _decode_paletted(self, data: bytes, w: int, h: int, pal_entries: int) -> 'Image.Image':
        if not self.palette:
            # Generar paleta dummy
            self.palette = bytes([i % 256 for i in range(pal_entries * 4)])

        palette = []
        for i in range(pal_entries):
            off = i * 4
            if off + 3 < len(self.palette):
                r, g, b, a = self.palette[off:off+4]
            else:
                r = g = b = a = 255
            palette.extend([r, g, b, a])

        img = Image.frombytes('P', (w, h), data)
        img.putpalette(palette[:768])  # PIL usa RGB palette
        return img.convert('RGBA')

    def export_all(self, output_dir: Path, format: str = 'PNG'):
        """Exporta todos los mipmaps"""
        output_dir.mkdir(parents=True, exist_ok=True)

        for mip in self.mips:
            img = self.mip_to_image(mip)
            if img:
                out_path = output_dir / f"{self.filepath.stem}_mip{mip.level}.{format.lower()}"
                img.save(out_path)
                self.log(f"Guardado: {out_path}")

    def dump_info(self, output: Path):
        info = {
            "file": str(self.filepath),
            "size": len(self.data),
            "header": {
                "magic": self.header.magic.hex() if self.header else None,
                "version": self.header.version if self.header else None,
                "width": self.header.width if self.header else None,
                "height": self.header.height if self.header else None,
                "depth": self.header.depth if self.header else None,
                "mip_count": self.header.mip_count if self.header else None,
                "format": self.header.format if self.header else None,
                "format_name": IWIFormat(self.header.format).name if self.header and self.header.format in IWIFormat._value2member_map_ else "UNKNOWN",
                "flags": self.header.flags if self.header else None,
                "data_size": self.header.data_size if self.header else None,
            } if self.header else None,
            "mips": [
                {"level": m.level, "width": m.width, "height": m.height, "size": m.size}
                for m in self.mips
            ],
            "has_palette": len(self.palette) > 0,
            "palette_size": len(self.palette)
        }
        output.write_text(json.dumps(info, indent=2))
        self.log(f"Info guardada en {output}")


def main():
    parser = argparse.ArgumentParser(description="CoD3 PS2 IWI Texture Analyzer")
    parser.add_argument('input', help='Archivo .iwi')
    parser.add_argument('-o', '--output', help='Directorio de salida para imágenes')
    parser.add_argument('-i', '--info', help='Archivo JSON de info')
    parser.add_argument('-v', '--verbose', action='store_true')
    parser.add_argument('--format', choices=['PNG', 'DDS', 'KTX2'], default='PNG')
    args = parser.parse_args()

    filepath = Path(args.input)
    if not filepath.exists():
        print(f"Error: {filepath} no existe")
        sys.exit(1)

    ip = IWIParser(filepath, args.verbose)
    ip.read_file()

    if ip.parse():
        if args.info:
            ip.dump_info(Path(args.info))
        if args.output:
            ip.export_all(Path(args.output), args.format)

        print(f"\n=== {filepath.name} ===")
        if ip.header:
            print(f"Dimensiones: {ip.header.width}x{ip.header.height}")
            print(f"Mipmaps: {ip.header.mip_count}")
            print(f"Formato: 0x{ip.header.format:02x} ({IWIFormat(ip.header.format).name if ip.header.format in IWIFormat._value2member_map_ else 'UNKNOWN'})")
            print(f"Tamaño datos: {ip.header.data_size} bytes")
            print(f"Paleta: {'Sí' if ip.palette else 'No'}")
    else:
        print("No se pudo parsear el archivo")
        sys.exit(1)


if __name__ == '__main__':
    main()