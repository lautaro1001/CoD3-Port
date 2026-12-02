#!/usr/bin/env python3
"""
CoD3 Port - Asset Converter Pipeline
=====================================
Convierte assets extraídos del PS2 (.xmodel, .iwi, .bsp, .gsc, etc.)
a formatos runtime del motor (glTF, KTX2, DDS, JSON, etc.).

Uso:
  python convert_assets.py --input ./extracted --output ./game_assets --all
  python convert_assets.py --input ./extracted/models --output ./game_assets --models
  python convert_assets.py --input ./extracted/images --output ./game_assets --textures --format ktx2
"""

import argparse
import sys
import os
import json
import struct
import shutil
from pathlib import Path
from typing import List, Dict, Optional, Tuple
from dataclasses import dataclass, asdict
from enum import Enum
import subprocess
import threading
from concurrent.futures import ThreadPoolExecutor, as_completed

# Importar parsers locales
sys.path.insert(0, str(Path(__file__).parent.parent / "asset-extractor"))
from parse_xmodel import XModelParser
from parse_iwi import IWIParser, IWIFormat
from parse_bsp import BSPParser
from parse_gsc import GSCParser

try:
    from PIL import Image
    HAS_PIL = True
except ImportError:
    HAS_PIL = False
    print("Advertencia: Pillow no disponible. Instalar con: pip install pillow")

try:
    import ktx
    HAS_KTX = True
except ImportError:
    HAS_KTX = False


class AssetType(Enum):
    MODEL = "model"
    TEXTURE = "texture"
    MAP = "map"
    SCRIPT = "script"
    AUDIO = "audio"
    MATERIAL = "material"
    ANIMATION = "animation"


@dataclass
class ConversionResult:
    asset_type: AssetType
    source_path: str
    output_path: str
    success: bool
    error: str = ""
    metadata: Dict = None


class AssetConverter:
    def __init__(self, input_dir: Path, output_dir: Path, verbose: bool = False, jobs: int = 4):
        self.input_dir = input_dir
        self.output_dir = output_dir
        self.verbose = verbose
        self.jobs = jobs
        self.results: List[ConversionResult] = []
        self.stats = {t: {"total": 0, "success": 0, "failed": 0} for t in AssetType}

    def log(self, msg: str):
        if self.verbose:
            print(f"  {msg}")

    def convert_all(self, asset_types: Optional[List[AssetType]] = None, texture_format: str = "ktx2"):
        """Convierte todos los assets encontrados"""
        if asset_types is None:
            asset_types = list(AssetType)

        # Buscar archivos por tipo
        files_by_type = self._scan_files()

        # Procesar cada tipo
        for asset_type in asset_types:
            if asset_type not in files_by_type or not files_by_type[asset_type]:
                continue

            files = files_by_type[asset_type]
            self.stats[asset_type]["total"] = len(files)
            self.log(f"Convirtiendo {len(files)} {asset_type.value}s...")

            if asset_type == AssetType.MODEL:
                self._convert_models(files, texture_format)
            elif asset_type == AssetType.TEXTURE:
                self._convert_textures(files, texture_format)
            elif asset_type == AssetType.MAP:
                self._convert_maps(files)
            elif asset_type == AssetType.SCRIPT:
                self._convert_scripts(files)
            elif asset_type == AssetType.AUDIO:
                self._convert_audio(files)

        self._print_summary()
        self._write_manifest()

    def _scan_files(self) -> Dict[AssetType, List[Path]]:
        """Escanea directorio de entrada y categoriza archivos"""
        files = {t: [] for t in AssetType}

        extensions_map = {
            AssetType.MODEL: [".xmodel", ".xmodelparts", ".xmodelsurfs", ".xanim"],
            AssetType.TEXTURE: [".iwi", ".dds", ".png", ".tga", ".jpg"],
            AssetType.MAP: [".bsp", ".d3dbsp", ".nav", ".aas"],
            AssetType.SCRIPT: [".gsc", ".csc"],
            AssetType.AUDIO: [".wav", ".mp3", ".ogg", ".snd"],
            AssetType.MATERIAL: [".mtl", ".material"],
            AssetType.ANIMATION: [".xanim", ".anm"],
        }

        for asset_type, exts in extensions_map.items():
            for ext in exts:
                files[asset_type].extend(self.input_dir.rglob(f"*{ext}"))
                files[asset_type].extend(self.input_dir.rglob(f"*{ext.upper()}"))

        return files

    def _convert_models(self, files: List[Path], texture_format: str):
        """Convierte modelos a glTF 2.0"""
        for f in files:
            try:
                parser = XModelParser(f, self.verbose)
                parser.read_file()
                if not parser.parse_header():
                    parser.analyze_unknown()

                # Exportar a glTF (simplificado - necesita implementación completa)
                rel_path = f.relative_to(self.input_dir)
                out_path = self.output_dir / "models" / rel_path.with_suffix(".gltf")
                out_path.parent.mkdir(parents=True, exist_ok=True)

                # TODO: Implementar exportación glTF real
                # Por ahora crear placeholder JSON
                gltf_data = {
                    "asset": {"version": "2.0", "generator": "CoD3Port AssetConverter"},
                    "source": str(f),
                    "format": "xmodel",
                    "parser_info": {
                        "version": parser.header.version if parser.header else None,
                        "bones": parser.header.num_bones if parser.header else 0,
                        "surfaces": parser.header.num_surfaces if parser.header else 0,
                    }
                }
                out_path.write_text(json.dumps(gltf_data, indent=2))

                self._record_result(AssetType.MODEL, f, out_path, True)
            except Exception as e:
                self._record_result(AssetType.MODEL, f, None, False, str(e))

    def _convert_textures(self, files: List[Path], texture_format: str):
        """Convierte texturas a KTX2/DDS"""
        for f in files:
            try:
                if f.suffix.lower() == ".iwi":
                    parser = IWIParser(f, self.verbose)
                    parser.read_file()
                    if not parser.parse():
                        raise ValueError("Failed to parse IWI")

                    # Exportar mipmaps
                    rel_path = f.relative_to(self.input_dir)
                    base_out = self.output_dir / "textures" / rel_path.with_suffix("")
                    base_out.parent.mkdir(parents=True, exist_ok=True)

                    if HAS_PIL and parser.mips:
                        for mip in parser.mips:
                            img = parser.mip_to_image(mip)
                            if img:
                                if texture_format == "ktx2":
                                    # TODO: Usar ktx library
                                    out_file = base_out.with_name(f"{base_out.name}_mip{mip.level}.png")
                                    img.save(out_file)
                                elif texture_format == "dds":
                                    # TODO: Implementar DDS writer
                                    out_file = base_out.with_name(f"{base_out.name}_mip{mip.level}.png")
                                    img.save(out_file)
                                else:
                                    out_file = base_out.with_name(f"{base_out.name}_mip{mip.level}.png")
                                    img.save(out_file)

                    self._record_result(AssetType.TEXTURE, f, base_out, True)
                else:
                    # Copiar texturas ya en formato estándar
                    rel_path = f.relative_to(self.input_dir)
                    out_path = self.output_dir / "textures" / rel_path
                    out_path.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(f, out_path)
                    self._record_result(AssetType.TEXTURE, f, out_path, True)

            except Exception as e:
                self._record_result(AssetType.TEXTURE, f, None, False, str(e))

    def _convert_maps(self, files: List[Path]):
        """Convierte mapas BSP a formato runtime"""
        for f in files:
            try:
                parser = BSPParser(f, self.verbose)
                parser.read_file()
                if not parser.parse():
                    raise ValueError("Failed to parse BSP")

                # Exportar a JSON + OBJ para inspección
                rel_path = f.relative_to(self.input_dir)
                out_dir = self.output_dir / "maps" / rel_path.with_suffix("")
                out_dir.mkdir(parents=True, exist_ok=True)

                parser.dump_info(out_dir / "info.json")
                parser.export_obj(out_dir)

                self._record_result(AssetType.MAP, f, out_dir, True)
            except Exception as e:
                self._record_result(AssetType.MAP, f, None, False, str(e))

    def _convert_scripts(self, files: List[Path]):
        """Decompila scripts GSC a pseudo-código"""
        for f in files:
            try:
                parser = GSCParser(f, self.verbose)
                parser.read_file()
                if not parser.parse():
                    raise ValueError("Failed to parse GSC")

                rel_path = f.relative_to(self.input_dir)
                out_dir = self.output_dir / "scripts" / rel_path.with_suffix("")
                out_dir.mkdir(parents=True, exist_ok=True)

                parser.dump_info(out_dir / "info.json")
                parser.export_all(out_dir)

                self._record_result(AssetType.SCRIPT, f, out_dir, True)
            except Exception as e:
                self._record_result(AssetType.SCRIPT, f, None, False, str(e))

    def _convert_audio(self, files: List[Path]):
        """Convierte audio a OGG Opus"""
        for f in files:
            try:
                rel_path = f.relative_to(self.input_dir)
                out_path = self.output_dir / "audio" / rel_path.with_suffix(".ogg")
                out_path.parent.mkdir(parents=True, exist_ok=True)

                # Usar ffmpeg si está disponible
                if shutil.which("ffmpeg"):
                    cmd = ["ffmpeg", "-i", str(f), "-c:a", "libopus", "-b:a", "128k", str(out_path)]
                    result = subprocess.run(cmd, capture_output=True, text=True)
                    if result.returncode != 0:
                        # Fallback: copiar original
                        shutil.copy2(f, out_path.with_suffix(f.suffix))
                else:
                    shutil.copy2(f, out_path.with_suffix(f.suffix))

                self._record_result(AssetType.AUDIO, f, out_path, True)
            except Exception as e:
                self._record_result(AssetType.AUDIO, f, None, False, str(e))

    def _record_result(self, asset_type: AssetType, source: Path, output: Optional[Path],
                       success: bool, error: str = ""):
        result = ConversionResult(
            asset_type=asset_type,
            source_path=str(source),
            output_path=str(output) if output else "",
            success=success,
            error=error,
            metadata={}
        )
        self.results.append(result)

        if success:
            self.stats[asset_type]["success"] += 1
            self.log(f"  OK: {source.name}")
        else:
            self.stats[asset_type]["failed"] += 1
            self.log(f"  FAIL: {source.name} - {error}")

    def _print_summary(self):
        print("\n=== CONVERSION SUMMARY ===")
        total_all = 0
        success_all = 0
        for asset_type, stats in self.stats.items():
            if stats["total"] > 0:
                total_all += stats["total"]
                success_all += stats["success"]
                print(f"  {asset_type.value:12s}: {stats['success']:4d}/{stats['total']:4d} "
                      f"({100*stats['success']/max(1,stats['total']):.1f}%)")
        print(f"  {'TOTAL':12s}: {success_all:4d}/{total_all:4d} "
              f"({100*success_all/max(1,total_all):.1f}%)")

    def _write_manifest(self):
        """Escribe manifest de conversión"""
        manifest = {
            "version": "1.0",
            "source_directory": str(self.input_dir),
            "output_directory": str(self.output_dir),
            "statistics": self.stats,
            "results": [asdict(r) for r in self.results]
        }
        manifest_path = self.output_dir / "conversion_manifest.json"
        manifest_path.write_text(json.dumps(manifest, indent=2))
        self.log(f"\nManifest escrito en: {manifest_path}")


def main():
    parser = argparse.ArgumentParser(description="CoD3 Port Asset Converter")
    parser.add_argument("-i", "--input", required=True, help="Directorio con assets extraídos")
    parser.add_argument("-o", "--output", required=True, help="Directorio de salida")
    parser.add_argument("--models", action="store_true", help="Convertir modelos")
    parser.add_argument("--textures", action="store_true", help="Convertir texturas")
    parser.add_argument("--maps", action="store_true", help="Convertir mapas")
    parser.add_argument("--scripts", action="store_true", help="Decompilar scripts")
    parser.add_argument("--audio", action="store_true", help="Convertir audio")
    parser.add_argument("--all", action="store_true", help="Convertir todo")
    parser.add_argument("--format", choices=["ktx2", "dds", "png"], default="ktx2",
                        help="Formato de salida para texturas")
    parser.add_argument("-j", "--jobs", type=int, default=4, help="Jobs paralelos")
    parser.add_argument("-v", "--verbose", action="store_true")
    args = parser.parse_args()

    input_dir = Path(args.input)
    output_dir = Path(args.output)

    if not input_dir.exists():
        print(f"Error: {input_dir} no existe")
        return 1

    output_dir.mkdir(parents=True, exist_ok=True)

    # Determinar tipos a convertir
    asset_types = []
    if args.all or args.models: asset_types.append(AssetType.MODEL)
    if args.all or args.textures: asset_types.append(AssetType.TEXTURE)
    if args.all or args.maps: asset_types.append(AssetType.MAP)
    if args.all or args.scripts: asset_types.append(AssetType.SCRIPT)
    if args.all or args.audio: asset_types.append(AssetType.AUDIO)

    if not asset_types:
        print("Error: Especifica al menos un tipo de asset (--models, --textures, etc.) o usa --all")
        return 1

    converter = AssetConverter(input_dir, output_dir, args.verbose, args.jobs)
    converter.convert_all(asset_types, args.format)

    return 0


if __name__ == "__main__":
    sys.exit(main())