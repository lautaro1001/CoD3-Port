#!/usr/bin/env python3
"""
CoD3 PS2 GSC (Game Script Compiler) Bytecode Parser / Decompiler
==================================================================
Analiza scripts compilados .gsc / .csc del motor CoD (basado en Q3 VM pero propio).

Formato GSC (CoD2/3/4/MW2):
- Header: magic, versión, checksum, string table, function table, bytecode
- Bytecode: stack-based VM con instrucciones propias
- Tipos: int, float, string, vector, entity, array, struct, function

Referencias:
- CoD4 GSC VM docs (aplicable a CoD3 con variaciones)
- https://github.com/Call-of-Duty-Modding/CoD4x_Server/wiki/GSC-Bytecode
"""

import struct
import sys
import argparse
from pathlib import Path
from typing import List, Optional, Tuple, Dict, Any
from dataclasses import dataclass, field
from enum import IntEnum
import json


class GSCOpcode(IntEnum):
    """Opcodes conocidos de GSC VM (CoD4/CoD3 similares)"""
    # Stack ops
    OP_PUSH_INT = 0x00
    OP_PUSH_FLOAT = 0x01
    OP_PUSH_STRING = 0x02
    OP_PUSH_VECTOR = 0x03
    OP_PUSH_UNDEFINED = 0x04
    OP_PUSH_NULL = 0x05
    OP_PUSH_SELF = 0x06
    OP_PUSH_LOCAL = 0x07
    OP_PUSH_GLOBAL = 0x08
    OP_PUSH_ARRAY = 0x09
    OP_PUSH_OBJECT = 0x0A
    OP_PUSH_FUNCTION = 0x0B

    # Pop/store
    OP_POP = 0x10
    OP_STORE_LOCAL = 0x11
    OP_STORE_GLOBAL = 0x12
    OP_STORE_FIELD = 0x13
    OP_STORE_ARRAY = 0x14

    # Arithmetic
    OP_ADD = 0x20
    OP_SUB = 0x21
    OP_MUL = 0x22
    OP_DIV = 0x23
    OP_MOD = 0x24
    OP_NEG = 0x25

    # Logic
    OP_EQ = 0x30
    OP_NE = 0x31
    OP_LT = 0x32
    OP_LE = 0x33
    OP_GT = 0x34
    OP_GE = 0x35
    OP_AND = 0x36
    OP_OR = 0x37
    OP_NOT = 0x38

    # Control flow
    OP_JMP = 0x40
    OP_JMP_TRUE = 0x41
    OP_JMP_FALSE = 0x42
    OP_CALL = 0x43
    OP_RETURN = 0x44
    OP_WAIT = 0x45
    OP_WAITTILL = 0x46
    OP_THREAD = 0x47
    OP_ENDON = 0x48

    # Array/Object
    OP_GET_ARRAY = 0x50
    OP_SET_ARRAY = 0x51
    OP_GET_FIELD = 0x52
    OP_SET_FIELD = 0x53
    OP_ARRAY_SIZE = 0x54

    # Builtin functions (varían por juego)
    OP_BUILTIN = 0x80  # seguido de índice de builtin


@dataclass
class GSCHeader:
    magic: bytes
    version: int
    checksum: int
    string_table_offset: int
    string_table_size: int
    function_table_offset: int
    function_table_size: int
    bytecode_offset: int
    bytecode_size: int
    global_count: int
    export_count: int


@dataclass
class GSCFunction:
    name_index: int
    param_count: int
    local_count: int
    bytecode_offset: int
    bytecode_size: int
    flags: int
    # Resuelto después
    name: str = ""
    bytecode: bytes = b""


@dataclass
class GSCString:
    offset: int
    length: int
    value: str = ""


class GSCParser:
    def __init__(self, filepath: Path, verbose: bool = False):
        self.filepath = filepath
        self.verbose = verbose
        self.data: bytes = b''
        self.header: Optional[GSCHeader] = None
        self.strings: List[GSCString] = []
        self.functions: List[GSCFunction] = []
        self.string_table: Dict[int, str] = {}

    def log(self, msg: str):
        if self.verbose:
            print(f"  {msg}")

    def read_file(self):
        self.data = self.filepath.read_bytes()
        self.log(f"Leído {len(self.data)} bytes")

    def parse(self) -> bool:
        if len(self.data) < 32:
            return False

        # Buscar magic
        magic_offset = self._find_magic()
        if magic_offset < 0:
            self.log("No se encontró magic GSC")
            return False

        offset = magic_offset

        # Header típico CoD4/CoD3
        # char magic[4]; int version; int checksum;
        # int strtab_off, strtab_size;
        # int fntab_off, fntab_size;
        # int code_off, code_size;
        # int global_count, export_count;
        try:
            magic = self.data[offset:offset+4]
            vals = struct.unpack_from('<IIIIIIIIII', self.data, offset + 4)
            self.header = GSCHeader(
                magic=magic, version=vals[0], checksum=vals[1],
                string_table_offset=vals[2], string_table_size=vals[3],
                function_table_offset=vals[4], function_table_size=vals[5],
                bytecode_offset=vals[6], bytecode_size=vals[7],
                global_count=vals[8], export_count=vals[9]
            )
            self.log(f"Header: v{self.header.version}, strings={self.header.string_table_size}, "
                     f"funcs={self.header.function_table_size}, code={self.header.bytecode_size}")

            self._parse_string_table()
            self._parse_function_table()
            self._resolve_function_names()

            return True

        except struct.error as e:
            self.log(f"Error parseando header: {e}")
            return False

    def _find_magic(self) -> int:
        for i in range(min(512, len(self.data) - 4)):
            if self.data[i:i+4] in (b'GSC ', b'CSC ', b'GSC3', b'CSC3', b'SCR ', b'SCPT'):
                return i
        return -1

    def _parse_string_table(self):
        if not self.header:
            return

        off = self.header.string_table_offset
        end = off + self.header.string_table_size
        data = self.data[off:end]

        # String table: array de offsets relativos + datos
        # O: lista de strings null-terminated
        # Intentar ambos

        # Formato 1: offsets relativos (4 bytes cada uno)
        if self.header.string_table_size % 4 == 0:
            count = self.header.string_table_size // 4
            offsets = struct.unpack_from(f'<{count}I', data, 0)
            for i, str_off in enumerate(offsets):
                if str_off < len(data):
                    str_data = data[str_off:]
                    null_pos = str_data.find(b'\x00')
                    if null_pos >= 0:
                        val = str_data[:null_pos].decode('ascii', errors='ignore')
                    else:
                        val = str_data.decode('ascii', errors='ignore')
                    self.strings.append(GSCString(str_off, null_pos if null_pos >= 0 else len(str_data), val))
                    self.string_table[str_off] = val

        # Formato 2: strings concatenados
        if not self.strings:
            parts = data.split(b'\x00')
            pos = 0
            for part in parts:
                if part:
                    val = part.decode('ascii', errors='ignore')
                    self.strings.append(GSCString(pos, len(part), val))
                    self.string_table[pos] = val
                pos += len(part) + 1

        self.log(f"Strings parseados: {len(self.strings)}")

    def _parse_function_table(self):
        if not self.header:
            return

        off = self.header.function_table_offset
        # Función entry: int name_idx, short param_count, short local_count,
        # int code_off, int code_size, int flags
        entry_size = 16
        count = self.header.function_table_size // entry_size
        data = self.data[off:off + count * entry_size]

        for i in range(count):
            foff = i * entry_size
            if foff + entry_size > len(data):
                break
            name_idx, param_count, local_count, code_off, code_size, flags = \
                struct.unpack_from('<IHHIIi', data, foff)

            fn = GSCFunction(
                name_index=name_idx,
                param_count=param_count,
                local_count=local_count,
                bytecode_offset=code_off,
                bytecode_size=code_size,
                flags=flags
            )
            self.functions.append(fn)

        self.log(f"Funciones parseadas: {len(self.functions)}")

    def _resolve_function_names(self):
        for fn in self.functions:
            fn.name = self.string_table.get(fn.name_index, f"func_{fn.name_index}")
            if fn.bytecode_offset + fn.bytecode_size <= len(self.data):
                fn.bytecode = self.data[fn.bytecode_offset:fn.bytecode_offset + fn.bytecode_size]

    def disassemble_function(self, fn: GSCFunction) -> List[str]:
        """Desensambla bytecode de una función"""
        if not fn.bytecode:
            return ["  (no bytecode)"]

        lines = []
        pc = 0
        code = fn.bytecode

        while pc < len(code):
            opcode = code[pc]
            pc += 1

            op_name = GSCOpcode(opcode).name if opcode in GSCOpcode._value2member_map_ else f"OP_UNK_{opcode:02x}"
            line = f"  {pc-1:04x}: {op_name}"

            # Argumentos según opcode
            if opcode == GSCOpcode.OP_PUSH_INT:
                if pc + 4 <= len(code):
                    val = struct.unpack_from('<i', code, pc)[0]
                    line += f" {val}"
                    pc += 4
            elif opcode == GSCOpcode.OP_PUSH_FLOAT:
                if pc + 4 <= len(code):
                    val = struct.unpack_from('<f', code, pc)[0]
                    line += f" {val}"
                    pc += 4
            elif opcode == GSCOpcode.OP_PUSH_STRING:
                if pc + 4 <= len(code):
                    idx = struct.unpack_from('<I', code, pc)[0]
                    s = self.string_table.get(idx, f"str_{idx}")
                    line += f' "{s}"'
                    pc += 4
            elif opcode == GSCOpcode.OP_PUSH_VECTOR:
                if pc + 12 <= len(code):
                    x, y, z = struct.unpack_from('<fff', code, pc)
                    line += f" ({x}, {y}, {z})"
                    pc += 12
            elif opcode in (GSCOpcode.OP_PUSH_LOCAL, GSCOpcode.OP_STORE_LOCAL,
                           GSCOpcode.OP_PUSH_GLOBAL, GSCOpcode.OP_STORE_GLOBAL):
                if pc + 2 <= len(code):
                    idx = struct.unpack_from('<H', code, pc)[0]
                    line += f" var_{idx}"
                    pc += 2
            elif opcode in (GSCOpcode.OP_JMP, GSCOpcode.OP_JMP_TRUE, GSCOpcode.OP_JMP_FALSE):
                if pc + 4 <= len(code):
                    target = struct.unpack_from('<i', code, pc)[0]
                    line += f" -> {target:04x}"
                    pc += 4
            elif opcode == GSCOpcode.OP_CALL:
                if pc + 4 <= len(code):
                    idx = struct.unpack_from('<I', code, pc)[0]
                    fn_name = self.string_table.get(idx, f"func_{idx}")
                    line += f" {fn_name}"
                    pc += 4
            elif opcode == GSCOpcode.OP_BUILTIN:
                if pc + 2 <= len(code):
                    idx = struct.unpack_from('<H', code, pc)[0]
                    line += f" builtin_{idx}"
                    pc += 2

            lines.append(line)

        return lines

    def decompile_function(self, fn: GSCFunction) -> str:
        """Intento de decompilación a pseudo-código"""
        asm = self.disassemble_function(fn)
        lines = [f"function {fn.name}({', '.join([f'arg{i}' for i in range(fn.param_count)])}) {{"]

        # Análisis de flujo de control básico
        # TODO: Implementar decompilador real (SSA, CFG, etc.)
        lines.append("  // Bytecode disassembly:")
        lines.extend(f"  // {l}" for l in asm)
        lines.append("}")

        return "\n".join(lines)

    def dump_info(self, output: Path):
        info = {
            "file": str(self.filepath),
            "size": len(self.data),
            "header": {
                "magic": self.header.magic.hex() if self.header else None,
                "version": self.header.version if self.header else None,
                "checksum": self.header.checksum if self.header else None,
                "string_count": len(self.strings),
                "function_count": len(self.functions),
                "global_count": self.header.global_count if self.header else 0,
                "export_count": self.header.export_count if self.header else 0,
            } if self.header else None,
            "strings": [s.value for s in self.strings[:100]],  # Primeros 100
            "functions": [
                {
                    "name": fn.name,
                    "params": fn.param_count,
                    "locals": fn.local_count,
                    "code_size": fn.bytecode_size,
                    "flags": fn.flags
                }
                for fn in self.functions[:50]
            ]
        }
        output.write_text(json.dumps(info, indent=2))
        self.log(f"Info guardada en {output}")

    def export_all(self, output_dir: Path):
        """Exporta todas las funciones a pseudo-código"""
        output_dir.mkdir(parents=True, exist_ok=True)

        for fn in self.functions:
            if fn.name.startswith("func_"):
                continue  # Saltar sin nombre

            safe_name = fn.name.replace('/', '_').replace('\\', '_').replace(':', '_')
            out_file = output_dir / f"{safe_name}.gsc"
            out_file.write_text(self.decompile_function(fn))

        # Índice
        index_file = output_dir / "_index.txt"
        index_file.write_text("\n".join(f"{fn.name} ({fn.param_count} params, {fn.bytecode_size} bytes)"
                                       for fn in self.functions if not fn.name.startswith("func_")))

        self.log(f"Exportadas {len(self.functions)} funciones a {output_dir}")


def main():
    parser = argparse.ArgumentParser(description="CoD3 PS2 GSC Script Parser")
    parser.add_argument('input', help='Archivo .gsc / .csc compilado')
    parser.add_argument('-o', '--output', help='Directorio salida decompilado')
    parser.add_argument('-i', '--info', help='Archivo JSON info')
    parser.add_argument('-f', '--function', help='Decompilar solo una función')
    parser.add_argument('-v', '--verbose', action='store_true')
    args = parser.parse_args()

    filepath = Path(args.input)
    if not filepath.exists():
        print(f"Error: {filepath} no existe")
        sys.exit(1)

    gp = GSCParser(filepath, args.verbose)
    gp.read_file()

    if gp.parse():
        if args.info:
            gp.dump_info(Path(args.info))

        if args.function:
            fn = next((f for f in gp.functions if f.name == args.function), None)
            if fn:
                print(gp.decompile_function(fn))
            else:
                print(f"Función '{args.function}' no encontrada")
        elif args.output:
            gp.export_all(Path(args.output))
        else:
            # Resumen
            print(f"\n=== {filepath.name} ===")
            if gp.header:
                print(f"Versión: {gp.header.version}")
                print(f"Strings: {len(gp.strings)}")
                print(f"Funciones: {len(gp.functions)}")
                print(f"Globals: {gp.header.global_count}")
                print(f"Exports: {gp.header.export_count}")

            # Mostrar primeras funciones
            print("\nFunciones:")
            for fn in gp.functions[:20]:
                print(f"  {fn.name} ({fn.param_count} params, {fn.bytecode_size} bytes)")
            if len(gp.functions) > 20:
                print(f"  ... y {len(gp.functions) - 20} más")
    else:
        print("No se pudo parsear")
        sys.exit(1)


if __name__ == '__main__':
    main()