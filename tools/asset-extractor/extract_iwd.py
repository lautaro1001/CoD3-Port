#!/usr/bin/env python3
"""
CoD3 PS2 IWD (IW Package) Extractor
====================================
Extrae archivos .IWD (formato similar a Quake 3 .pk3 / ZIP) del DVD de CoD3 PS2.

Formato IWD: Esencialmente un ZIP con estructura de directorios plana.
Estructura típica CoD3 PS2:
  - models/           -> .xmodel, .xmodelparts, .xmodelsurfs
  - images/           -> .iwi (texturas propietarias)
  - maps/             -> .bsp, .d3dbsp, .nav, .gsc
  - sound/            -> .wav, .snd (aliases)
  - localized_*/      -> strings, subtitles
  - video/            -> .bik (Bink video)
  - zone/             -> .ff (fast files - asset bundles runtime)

Uso:
  python extract_iwd.py /ruta/al/dvd/PS2_GAME.IWD ./salida/
  python extract_iwd.py /ruta/al/dvd/ --all --output ./extraido/
"""

import zipfile
import os
import sys
import argparse
from pathlib import Path
from typing import List, Optional
import hashlib
import json
from dataclasses import dataclass, asdict
from datetime import datetime


@dataclass
class IWDEntry:
    """Metadatos de un archivo dentro del IWD"""
    name: str
    size: int
    compressed_size: int
    crc32: str
    offset: int
    is_directory: bool
    extension: str


class IWDExtractor:
    def __init__(self, iwd_path: Path, output_dir: Path, verbose: bool = False):
        self.iwd_path = iwd_path
        self.output_dir = output_dir
        self.verbose = verbose
        self.entries: List[IWDEntry] = []
        self.manifest_path = output_dir / "manifest.json"

    def log(self, msg: str):
        if self.verbose:
            print(f"  {msg}")

    def analyze(self) -> List[IWDEntry]:
        """Analiza el IWD sin extraer, genera manifest"""
        self.log(f"Analizando {self.iwd_path}...")

        with zipfile.ZipFile(self.iwd_path, 'r') as zf:
            for info in zf.infolist():
                ext = Path(info.filename).suffix.lower()
                entry = IWDEntry(
                    name=info.filename,
                    size=info.file_size,
                    compressed_size=info.compress_size,
                    crc32=f"{info.CRC:08x}",
                    offset=info.header_offset,
                    is_directory=info.is_dir(),
                    extension=ext
                )
                self.entries.append(entry)
                self.log(f"  {info.filename} ({info.file_size} bytes, ext: {ext or 'dir'})")

        self._save_manifest()
        return self.entries

    def _save_manifest(self):
        """Guarda manifest JSON para referencia"""
        manifest = {
            "source_iwd": str(self.iwd_path),
            "source_size": self.iwd_path.stat().st_size,
            "source_sha256": self._sha256(self.iwd_path),
            "extracted_at": datetime.now().isoformat(),
            "total_files": len([e for e in self.entries if not e.is_directory]),
            "total_dirs": len([e for e in self.entries if e.is_directory]),
            "entries": [asdict(e) for e in self.entries]
        }
        self.manifest_path.write_text(json.dumps(manifest, indent=2))
        self.log(f"Manifest guardado en {self.manifest_path}")

    def _sha256(self, path: Path) -> str:
        h = hashlib.sha256()
        with open(path, 'rb') as f:
            for chunk in iter(lambda: f.read(8192), b''):
                h.update(chunk)
        return h.hexdigest()

    def extract(self, filter_ext: Optional[List[str]] = None,
                filter_dirs: Optional[List[str]] = None) -> int:
        """Extrae archivos del IWD"""
        self.log(f"Extrayendo a {self.output_dir}...")
        self.output_dir.mkdir(parents=True, exist_ok=True)

        extracted = 0
        with zipfile.ZipFile(self.iwd_path, 'r') as zf:
            for info in zf.infolist():
                if info.is_dir():
                    continue

                # Filtros
                if filter_ext and Path(info.filename).suffix.lower() not in filter_ext:
                    continue
                if filter_dirs and not any(info.filename.startswith(d) for d in filter_dirs):
                    continue

                target = self.output_dir / info.filename
                target.parent.mkdir(parents=True, exist_ok=True)

                zf.extract(info, self.output_dir)
                extracted += 1
                self.log(f"  Extraído: {info.filename}")

        self.log(f"Total extraídos: {extracted} archivos")
        return extracted

    def extract_by_category(self) -> dict:
        """Extrae organizando por categoría/tipo de asset"""
        categories = {
            'models': ['.xmodel', '.xmodelparts', '.xmodelsurfs', '.xanim'],
            'images': ['.iwi', '.jpg', '.png', '.tga', '.dds'],
            'maps': ['.bsp', '.d3dbsp', '.nav', '.aas', '.gsc'],
            'sound': ['.wav', '.mp3', '.ogg', '.snd', '.alias'],
            'video': ['.bik', '.roq'],
            'localized': ['.str', '.csv', '.loc'],
            'zone': ['.ff', '.csv'],
            'scripts': ['.gsc', '.csc'],
            'material': ['.mtl', '.material'],
            'other': []
        }

        cat_dirs = {cat: self.output_dir / cat for cat in categories}
        for d in cat_dirs.values():
            d.mkdir(parents=True, exist_ok=True)

        counts = {cat: 0 for cat in categories}

        with zipfile.ZipFile(self.iwd_path, 'r') as zf:
            for info in zf.infolist():
                if info.is_dir():
                    continue

                ext = Path(info.filename).suffix.lower()
                category = 'other'
                for cat, exts in categories.items():
                    if ext in exts:
                        category = cat
                        break

                target = cat_dirs[category] / Path(info.filename).name
                # Evitar colisiones de nombre
                counter = 1
                orig_target = target
                while target.exists():
                    stem = orig_target.stem
                    suffix = orig_target.suffix
                    target = cat_dirs[category] / f"{stem}_{counter}{suffix}"
                    counter += 1

                zf.extract(info, cat_dirs[category])
                # Renombrar si hubo colisión
                extracted_path = cat_dirs[category] / info.filename
                if extracted_path != target:
                    extracted_path.rename(target)

                counts[category] += 1
                self.log(f"  [{category}] {info.filename} -> {target.name}")

        return counts


def find_iwds_on_dvd(dvd_path: Path) -> List[Path]:
    """Busca todos los archivos .IWD en el DVD (case-insensitive)"""
    iwds = []
    for ext in ['.iwd', '.IWD', '.Iwd']:
        iwds.extend(dvd_path.rglob(f'*{ext}'))
    return sorted(set(iwds))


def main():
    parser = argparse.ArgumentParser(
        description="CoD3 PS2 IWD Extractor",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Ejemplos:
  # Extraer un IWD específico
  python extract_iwd.py /media/cdrom/PS2_GAME.IWD ./extraido/

  # Extraer todos los IWD del DVD organizados por categoría
  python extract_iwd.py /media/cdrom/ --all --categorize

  # Solo extraer modelos y texturas
  python extract_iwd.py game.iwd ./out/ --ext .xmodel .iwi

  # Solo analizar (generar manifest.json)
  python extract_iwd.py game.iwd ./out/ --analyze-only
        """
    )

    parser.add_argument('input', help='Archivo .IWD o directorio del DVD')
    parser.add_argument('output', nargs='?', default='./extracted', help='Directorio de salida')
    parser.add_argument('--all', action='store_true', help='Procesar todos los IWD en el directorio')
    parser.add_argument('--categorize', action='store_true', help='Organizar por tipo de asset')
    parser.add_argument('--ext', nargs='+', help='Filtrar por extensiones (ej: .xmodel .iwi)')
    parser.add_argument('--dirs', nargs='+', help='Filtrar por directorios (ej: models/ images/)')
    parser.add_argument('--analyze-only', action='store_true', help='Solo generar manifest, no extraer')
    parser.add_argument('-v', '--verbose', action='store_true', help='Salida detallada')

    args = parser.parse_args()

    input_path = Path(args.input)
    output_path = Path(args.output)

    if not input_path.exists():
        print(f"Error: {input_path} no existe")
        sys.exit(1)

    if input_path.is_file():
        # Un solo IWD
        extractor = IWDExtractor(input_path, output_path, args.verbose)
        extractor.analyze()

        if not args.analyze_only:
            if args.categorize:
                counts = extractor.extract_by_category()
                print("\nResumen por categoría:")
                for cat, count in counts.items():
                    if count > 0:
                        print(f"  {cat}: {count} archivos")
            else:
                extractor.extract(args.ext, args.dirs)

    elif input_path.is_dir() and args.all:
        # Todos los IWD en el DVD
        iwds = find_iwds_on_dvd(input_path)
        print(f"Encontrados {len(iwds)} archivos IWD:")
        for iwd in iwds:
            print(f"  {iwd.relative_to(input_path)}")

        total_files = 0
        for iwd in iwds:
            rel = iwd.relative_to(input_path)
            safe_name = str(rel).replace('/', '_').replace('\\', '_').replace('.IWD', '').replace('.iwd', '')
            iwd_output = output_path / safe_name

            print(f"\n--- Procesando {rel} ---")
            extractor = IWDExtractor(iwd, iwd_output, args.verbose)
            extractor.analyze()

            if not args.analyze_only:
                if args.categorize:
                    counts = extractor.extract_by_category()
                    for cat, count in counts.items():
                        total_files += count
                else:
                    total_files += extractor.extract(args.ext, args.dirs)

        print(f"\nTotal archivos extraídos: {total_files}")

    else:
        print("Error: Especifica un archivo .IWD o usa --all con un directorio")
        sys.exit(1)


if __name__ == '__main__':
    main()