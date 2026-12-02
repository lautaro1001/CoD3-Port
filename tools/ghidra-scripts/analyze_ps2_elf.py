#!/usr/bin/env python3
"""
Ghidra Script: Análisis de ELF PS2 (CoD3)
==========================================
Ejecuta dentro de Ghidra (Window -> Script Manager -> Run Script)
para analizar automáticamente el ELF principal de CoD3 PS2 (SLUS_214.26 o similar).

Funciones:
- Identifica entry point y tabla de símbolos
- Encuentra funciones clave (Com_Init, R_Init, CL_Init, SV_Init, etc.)
- Detecta strings y referencias cruzadas
- Marca estructuras conocidas (vm_t, client_t, gentity_t, etc.)
- Genera reporte JSON para el port
"""

# Ghidra API imports (solo funcionan dentro de Ghidra)
try:
    from ghidra.app.script import GhidraScript
    from ghidra.program.model.symbol import SourceType
    from ghidra.program.model.listing import Function
    from ghidra.program.model.address import Address
    from ghidra.util.task import TaskMonitor
    IN_GHIDRA = True
except ImportError:
    IN_GHIDRA = False
    # Stubs para testing fuera de Ghidra
    class GhidraScript:
        def __init__(self): pass
        def getProgram(self): return None
        def getMonitor(self): return None
        def println(self, msg): print(msg)
        def askFile(self, title, mode): return None


class AnalyzeCoD3PS2(GhidraScript):
    def __init__(self):
        super().__init__()
        self.program = None
        self.monitor = None
        self.functions_found = {}
        self.structs_defined = {}
        self.report = {
            "entry_point": None,
            "key_functions": {},
            "strings": [],
            "data_references": [],
            "structs": {}
        }

    def run(self):
        if not IN_GHIDRA:
            self.println("Este script debe ejecutarse dentro de Ghidra")
            return

        self.program = self.getProgram()
        self.monitor = self.getMonitor()

        self.println("=== CoD3 PS2 ELF Analyzer ===")
        self.println(f"Programa: {self.program.getName()}")
        self.println(f"Arquitectura: {self.program.getLanguage().getProcessor()}")

        # 1. Analizar entry point
        self._analyze_entry_point()

        # 2. Buscar funciones clave por strings
        self._find_key_functions()

        # 3. Analizar strings interesantes
        self._analyze_strings()

        # 4. Definir estructuras conocidas
        self._define_known_structs()

        # 5. Generar reporte
        self._generate_report()

        self.println("=== Análisis completado ===")

    def _analyze_entry_point(self):
        """Analiza el punto de entrada del ELF PS2"""
        entry = self.program.getEntryPoint()
        self.report["entry_point"] = str(entry)
        self.println(f"Entry point: {entry}")

        # Crear función en entry point si no existe
        func = self.getFunctionAt(entry)
        if not func:
            func = self.createFunction(entry, "PS2_Entry")
        if func:
            self.println(f"  Función creada: {func.getName()}")

    def _find_key_functions(self):
        """Busca funciones clave del motor CoD/Id Tech 3"""
        key_patterns = {
            # Motor principal
            "Com_Init": ["Com_Init", "Com_InitGame", "Com_RunFrame"],
            "Com_Error": ["Com_Error", "Com_Printf", "Com_DPrintf"],
            "Com_Malloc": ["Com_Malloc", "Com_Free", "Zone_Malloc"],

            # Renderer
            "R_Init": ["R_Init", "R_RegisterModel", "R_RenderView", "R_DrawWorld"],
            "R_AddCmdDraw": ["R_AddCmdDraw", "R_AddDrawSurf", "RB_RenderDrawBufferView"],

            # Cliente
            "CL_Init": ["CL_Init", "CL_Frame", "CL_ParseSnapshot", "CL_PredictMovement"],
            "CL_Input": ["CL_KeyEvent", "CL_MouseEvent", "IN_Frame"],

            # Servidor
            "SV_Init": ["SV_Init", "SV_Frame", "SV_ExecuteClientCommand"],
            "SV_Game": ["SV_SpawnServer", "SV_RunFrame", "SV_SendClientSnapshot"],

            # Game code
            "G_Init": ["G_Init", "G_RunFrame", "G_SpawnEntity", "G_FreeEntity"],
            "G_Entities": ["gentity_t", "gclient_t", "level", "g_entities"],

            # Script VM
            "VM_Create": ["VM_Create", "VM_Call", "VM_DllEntry", "scr_VM_Execute"],
            "GSC": ["Scr_", "script", "bytecode", "opcode"],

            # Audio
            "S_Init": ["S_Init", "S_StartSound", "S_Update", "S_StopSound"],

            # Filesystem
            "FS_": ["FS_OpenFile", "FS_ReadFile", "FS_FOpenFileRead", "FS_FReadFile"],

            # Network
            "NET_": ["NET_GetPacket", "NET_SendPacket", "NET_OutOfBandPrint"],
            "MSG_": ["MSG_Write", "MSG_Read", "MSG_Bitstream"],

            # Memory/Zone
            "Z_": ["Z_Malloc", "Z_Free", "Z_FindZone", "Hunk_"],

            # Math
            "Vector": ["VectorAdd", "VectorSubtract", "VectorScale", "VectorNormalize",
                       "DotProduct", "CrossProduct", "MatrixMultiply"],

            # PS2 específico
            "PS2_": ["ps2_", "GS_", "VU_", "DMA_", "VIF_", "vclp", "vu1"],
        }

        listing = self.program.getListing()
        func_manager = self.program.getFunctionManager()

        for category, patterns in key_patterns.items():
            self.report["key_functions"][category] = []

        # Buscar en símbolos existentes
        for sym in self.program.getSymbolTable().getAllSymbols(True):
            name = sym.getName()
            addr = sym.getAddress()

            for category, patterns in key_patterns.items():
                for pat in patterns:
                    if pat.lower() in name.lower():
                        func = self.getFunctionAt(addr)
                        if not func:
                            func = self.createFunction(addr, name)
                        self.report["key_functions"][category].append({
                            "name": name,
                            "address": str(addr),
                            "size": func.getBody().getNumAddresses() if func else 0
                        })
                        break

        # Buscar en strings referenciados
        self._find_functions_by_string_refs(key_patterns)

        # Resumen
        total = sum(len(v) for v in self.report["key_functions"].values())
        self.println(f"Funciones clave encontradas: {total}")

    def _find_functions_by_string_refs(self, patterns):
        """Busca funciones que referencian strings clave"""
        listing = self.program.getListing()
        mem = self.program.getMemory()

        for category, pats in patterns.items():
            for pat in pats:
                # Buscar string en memoria
                for block in mem.getBlocks():
                    if block.isExecute() or block.isReadOnly():
                        data = bytearray(block.getSize())
                        mem.getBytes(block.getStart(), data)
                        data_str = data.decode('ascii', errors='ignore')

                        idx = 0
                        while True:
                            idx = data_str.find(pat, idx)
                            if idx < 0:
                                break
                            addr = block.getStart().add(idx)
                            # Encontrar qué código referencia esta dirección
                            refs = self.program.getReferenceManager().getReferencesTo(addr)
                            for ref in refs:
                                func = self.getFunctionContaining(ref.getFromAddress())
                                if func:
                                    self.report["key_functions"][category].append({
                                        "name": func.getName(),
                                        "address": str(func.getEntryPoint()),
                                        "referenced_string": pat
                                    })
                            idx += 1

    def _analyze_strings(self):
        """Extrae strings interesantes del binario"""
        mem = self.program.getMemory()
        interesting = [
            "maps/", "models/", "images/", "sound/", "scripts/",
            ".bsp", ".xmodel", ".iwi", ".gsc", ".ff",
            "cod3", "call of duty", "treyarch", "activision",
            "PS2", "PlayStation", "SLUS", "SCUS",
            "multiplayer", "singleplayer", "campaign",
            "weapon_", "veh_", "fx_", "fx_"
        ]

        for block in mem.getBlocks():
            if block.isReadOnly() and not block.isExecute():
                data = bytearray(block.getSize())
                mem.getBytes(block.getStart(), data)
                text = data.decode('ascii', errors='ignore')

                # Buscar strings >= 4 chars
                import re
                for match in re.finditer(r'[ -~]{4,}', text):
                    s = match.group()
                    if any(kw in s.lower() for kw in interesting):
                        addr = block.getStart().add(match.start())
                        self.report["strings"].append({
                            "string": s[:200],
                            "address": str(addr)
                        })

        self.println(f"Strings interesantes: {len(self.report['strings'])}")

    def _define_known_structs(self):
        """Define estructuras conocidas de Id Tech 3 / CoD en Ghidra"""
        structs = {
            "vec3_t": [
                ("x", "float"),
                ("y", "float"),
                ("z", "float"),
            ],
            "vec4_t": [
                ("x", "float"),
                ("y", "float"),
                ("z", "float"),
                ("w", "float"),
            ],
            "matrix4x4": [
                ("m", "float[4][4]"),
            ],
            "entityState_t": [
                ("number", "int"),
                ("eType", "int"),
                ("eFlags", "int"),
                ("pos.trType", "int"),
                ("pos.trTime", "int"),
                ("pos.trDuration", "int"),
                ("pos.trBase", "vec3_t"),
                ("pos.trDelta", "vec3_t"),
                ("appos.trBase", "vec3_t"),
                ("appos.trDelta", "vec3_t"),
                ("angles", "vec3_t"),
                ("angles2", "vec3_t"),
                ("otherEntityNum", "int"),
                ("otherEntityNum2", "int"),
                ("groundEntityNum", "int"),
                ("constantLight", "int"),
                ("loopSound", "int"),
                ("modelindex", "int"),
                ("modelindex2", "int"),
                ("modelindex3", "int"),
                ("modelindex4", "int"),
                ("solid", "int"),
                ("event", "int"),
                ("eventParm", "int"),
            ],
            "gentity_t": [
                ("s", "entityState_t"),
                ("r", "entityShared_t"),
                ("classname", "char*"),
                ("model", "char*"),
                ("spawnflags", "int"),
                ("flags", "int"),
                ("target", "char*"),
                ("targetname", "char*"),
                ("team", "char*"),
                ("targetShaderName", "char*"),
                ("targetShaderNewName", "char*"),
                ("message", "char*"),
                ("timestamp", "int"),
                ("angle", "vec3_t"),
                ("spawnAngles", "vec3_t"),
                ("client", "gclient_t*"),
                ("activator", "gentity_t*"),
                ("teamchain", "gentity_t*"),
                ("teammaster", "gentity_t*"),
                ("nextthink", "int"),
                ("think", "void(*)(gentity_t*)"),
                ("reached", "gentity_t*"),
                ("parent", "gentity_t*"),
                ("trainteam", "gentity_t*"),
                ("enemy", "gentity_t*"),
                ("pain_debounce_time", "int"),
                ("fly_sound_debounce_time", "int"),
                ("last_move_time", "int"),
                ("health", "int"),
                ("takedamage", "int"),
                ("damage", "int"),
                ("splashDamage", "int"),
                ("splashRadius", "int"),
                ("methodOfDeath", "int"),
                ("splashMethodOfDeath", "int"),
                ("count", "int"),
                ("chain", "gentity_t*"),
                ("dmflags", "int"),
            ],
            "gclient_t": [
                ("ps", "playerState_t"),
                ("sess", "clientSession_t"),
                ("pers", "clientPersistant_t"),
                ("readyToExit", "int"),
                ("noclip", "int"),
                ("ufo", "int"),
                ("buttons", "int"),
                ("oldbuttons", "int"),
                ("latched_buttons", "int"),
                ("lastcmd", "usercmd_t"),
                ("oldOrigin", "vec3_t"),
            ],
            "playerState_t": [
                ("commandTime", "int"),
                ("pm_type", "int"),
                ("bobCycle", "int"),
                ("pm_flags", "int"),
                ("pm_time", "int"),
                ("origin", "vec3_t"),
                ("velocity", "vec3_t"),
                ("viewangles", "vec3_t"),
                ("viewheight", "int"),
                ("delta_angles", "vec3_t"),
                ("groundEntityNum", "int"),
                ("legsTimer", "int"),
                ("legsAnim", "int"),
                ("torsoTimer", "int"),
                ("torsoAnim", "int"),
                ("movementDir", "vec3_t"),
                ("eFlags", "int"),
                ("eventSequence", "int"),
                ("events", "int[4]"),
                ("eventParms", "int[4]"),
                ("externalEvent", "int"),
                ("externalEventParm", "int"),
                ("externalEventTime", "int"),
                ("clientNum", "int"),
                ("weapon", "int"),
                ("weaponstate", "int"),
                ("weaponTime", "int"),
                ("weaponDelay", "int"),
                ("weaponRestrictKick", "int"),
                ("ammo", "int[MAX_WEAPONS]"),
                ("ammoclip", "int[MAX_WEAPONS]"),
                ("generic1", "int"),
                ("loopSound", "int"),
                ("jumppad_ent", "int"),
            ],
            "usercmd_t": [
                ("serverTime", "int"),
                ("buttons", "int"),
                ("angles", "int[3]"),
                ("forwardmove", "signed char"),
                ("rightmove", "signed char"),
                ("upmove", "signed char"),
            ],
            "vm_t": [
                ("name", "char*"),
                ("entryPoint", "int(*)()"),
                ("call", "int(*)(int, ...)"),
                ("shutdown", "void(*)()"),
                ("programStack", "byte*"),
                ("stackSize", "int"),
                ("programCounter", "int"),
                ("currentlyInterpreting", "int"),
                ("breakFunction", "char*"),
            ],
        }

        dtm = self.program.getDataTypeManager()

        for name, fields in structs.items():
            try:
                struct = dtm.getDataType(f"/CoD3/{name}")
                if not struct:
                    from ghidra.program.model.data import StructureDataType
                    struct = StructureDataType(f"CoD3/{name}", 0)

                for field_name, field_type in fields:
                    # Resolver tipo
                    dt = self._resolve_type(field_type, dtm)
                    if dt:
                        struct.add(dt, field_name, "")
                    else:
                        self.println(f"  Tipo no resuelto: {field_type} en {name}")

                dtm.addDataType(struct, None)
                self.structs_defined[name] = str(struct.getLength())
                self.report["structs"][name] = self.structs_defined[name]

            except Exception as e:
                self.println(f"Error definiendo {name}: {e}")

        self.println(f"Estructuras definidas: {len(self.structs_defined)}")

    def _resolve_type(self, type_str: str, dtm):
        """Resuelve string de tipo a DataType de Ghidra"""
        from ghidra.program.model.data import (
            ByteDataType, ShortDataType, IntDataType, LongDataType,
            FloatDataType, DoubleDataType, PointerDataType, ArrayDataType,
            CharDataType, StringDataType
        )

        base_types = {
            "byte": ByteDataType(),
            "char": CharDataType(),
            "short": ShortDataType(),
            "int": IntDataType(),
            "long": LongDataType(),
            "float": FloatDataType(),
            "double": DoubleDataType(),
            "void": None,
        }

        # Puntero
        if type_str.endswith("*"):
            base = self._resolve_type(type_str[:-1], dtm)
            return PointerDataType(base) if base else PointerDataType()

        # Array
        if "[" in type_str:
            base_name = type_str[:type_str.index("[")]
            size_str = type_str[type_str.index("[")+1:type_str.index("]")]
            base = self._resolve_type(base_name, dtm)
            if base:
                try:
                    size = int(size_str) if size_str else 0
                    return ArrayDataType(base, size, base.getLength())
                except:
                    return ArrayDataType(base, 1, base.getLength())

        # Estructura definida
        if "/" in type_str or type_str in self.structs_defined:
            struct = dtm.getDataType(f"/CoD3/{type_str}")
            return struct

        return base_types.get(type_str.lower())

    def _generate_report(self):
        """Genera archivo JSON con el análisis"""
        import json
        from java.io import File

        output_file = File(self.program.getExecutablePath() + "_analysis.json")
        with open(str(output_file), "w") as f:
            json.dump(self.report, f, indent=2)

        self.println(f"Reporte guardado: {output_file.getAbsolutePath()}")


# Para uso fuera de Ghidra (testing)
if __name__ == "__main__":
    print("Este script debe ejecutarse dentro de Ghidra (Window -> Script Manager)")
    print("Uso:")
    print("  1. Abre Ghidra")
    print("  2. Importa el ELF PS2 (SLUS_214.26)")
    print("  3. Window -> Script Manager -> New Script -> Python")
    print("  4. Pega este código y ejecuta")