# CoD3 PS2 - Especificaciones de Formatos de Archivos
======================================================

Documentación técnica de los formatos propietarios de Call of Duty 3 (PS2)
basada en ingeniería inversa. Útil para implementar extractores, convertidores
y loaders runtime.

---

## 1. IWD (IW Package) - Contenedor Principal
=============================================

**Extensión**: `.iwd` (también `.IWD`)
**Tipo**: ZIP estándar (deflate/store) con estructura de directorios
**Magic**: `PK\x03\x04` (ZIP local file header) o `PK\x05\x06` (end of central directory)

### Estructura Típica
```
game.iwd/
├── models/
│   ├── weapon_m1garand.xmodel
│   ├── weapon_m1garand.xmodelparts
│   ├── weapon_m1garand.xmodelsurfs
│   └── ...
├── images/
│   ├── weapon_m1garand.iwi
│   ├── env_map.iwi
│   └── ...
├── maps/
│   ├── mp_bocage.d3dbsp
│   ├── mp_bocage.nav
│   └── ...
├── sound/
│   ├── weapons/
│   │   ├── m1garand_fire.wav
│   │   └── ...
│   └── aliases/
│       └── weapons.snd
├── scripts/
│   ├── mp/
│   │   ├── _clientids.gsc
│   │   └── ...
│   └── sp/
│       └── ...
├── localized_english/
│   ├── strings.csv
│   └── ...
├── video/
│   └── intro.bik
└── zone/
    └── mp_bocage.ff
```

### Notas
- Múltiples IWD por juego (common, maps, localized, etc.)
- Sin encriptación, compresión estándar ZIP
- Nombres de archivos en minúsculas típicamente

---

## 2. XModel - Modelos Estáticos y Skinned
==========================================

**Extensiones**:
- `.xmodel` - Header + referencias
- `.xmodelparts` - Vertex/index buffers, bone data
- `.xmodelsurfs` - Superficies (submeshes), materiales
- `.xanim` - Animaciones (separado)

### Header XModel (`.xmodel`)
```
struct XModelHeader {
    char     magic[4];        // 'XMOD' o 'MODE'
    uint32   version;         // 3=CoD2, 4=CoD3, 5=CoD4, 6=MW2
    uint32   numBones;
    uint32   numSurfaces;
    uint32   numLODs;
    uint32   flags;
    float3   boundsMin;
    float3   boundsMax;
    float    radius;
    // ... campos adicionales según versión
};
```

### XModelParts (`.xmodelparts`)
Contiene datos de vértices e índices para todos los LODs.

```
struct Vertex {
    float3   position;        // Model space
    float3   normal;
    float4   tangent;         // xyz = tangent, w = handedness
    float2   texCoord;
    uint8[4] boneIndices;     // Para skinned meshes
    float4   boneWeights;     // Normalizados, suma = 1.0
    uint32   color;           // RGBA8 vertex color
};

struct XModelParts {
    uint32   numVertices;
    uint32   numTriangles;
    uint32   vertexBufferOffset;
    uint32   indexBufferOffset;
    // Datos raw siguen...
};
```

### XModelSurfs (`.xmodelsurfs`)
Define submeshes (superficies) con materiales.

```
struct XSurface {
    char     name[64];
    uint32   materialIndex;   // Índice en tabla de materiales
    uint32   firstVertex;
    uint32   numVertices;
    uint32   firstTriangle;
    uint32   numTriangles;
    uint32   boneCount;       // Huesos que afectan esta superficie
    uint16   boneIndices[];   // Lista de bone indices (variable)
    uint32   flags;           // Flags de render
};
```

### Formato de Vértices PS2
- **Posición**: 3x float32 (12 bytes)
- **Normal**: 3x float32 o 4x int8 normalizado (4 bytes)
- **Tangent**: 4x float32 o 4x int8 (16/4 bytes)
- **UV**: 2x float32 (8 bytes) o 2x float16 (4 bytes)
- **Bone weights**: 4x float32 (16 bytes) o 4x uint8 normalizado (4 bytes)
- **Bone indices**: 4x uint8 o uint16 (4/8 bytes)
- **Stride típico**: 48-64 bytes (PS2 optimizado para DMA/VU)

### LODs
- CoD3 usa LODs discretos (no continuous LOD)
- Típicamente 3-4 LODs: high, medium, low, lowest
- Índices separados por LOD

---

## 3. IWI (IW Image) - Texturas
================================

**Extensión**: `.iwi`
**Magic**: `IWI\0` o `IWff`

### Header IWI
```
struct IWIHeader {
    char     magic[4];        // 'IWI\0' o 'IWff'
    uint16   version;         // 1-10 típicamente
    uint16   format;          // Enum de formato (ver abajo)
    uint32   width;
    uint32   height;
    uint32   depth;           // 1 = 2D, >1 = 3D/array
    uint32   mipCount;
    uint32   flags;
    uint32   dataSize;
    // Extendido:
    uint32   paletteOffset;   // Offset a paleta (si paletted)
    uint32   paletteSize;     // Tamaño paleta en bytes
};
```

### Formatos de Textura (CoD)
| Valor | Nombre | Descripción |
|-------|--------|-------------|
| 0 | RGBA8888 | 32-bit RGBA lineal |
| 1 | RGB888 | 24-bit RGB |
| 2 | RGBA5551 | 16-bit 1-bit alpha |
| 3 | RGB565 | 16-bit sin alpha |
| 4 | DXT1 | BC1 (RGB + 1-bit alpha) |
| 5 | DXT3 | BC2 (explicit alpha) |
| 6 | DXT5 | BC3 (interpolated alpha) |
| 7 | A8 | Alpha only |
| 8 | L8 | Luminance 8-bit |
| 0x10 | PSMCT32 | PS2 GS 32-bit RGBA (swizzled) |
| 0x11 | PSMCT24 | PS2 GS 24-bit RGB (swizzled) |
| 0x12 | PSMCT16 | PS2 GS 16-bit (swizzled) |
| 0x13 | PSMT8 | PS2 GS 8-bit paletted (swizzled) |
| 0x14 | PSMT4 | PS2 GS 4-bit paletted (swizzled) |

### PS2 GS Swizzling
Texturas en PS2 están **swizzled** (tiled) para optimizar cache GS.
Patrón: bloques de 32x32 o 64x64 píxeles, orden Z-curve (Morton order).

**Des-swizzle requerido** antes de subir a GPU moderna.
Algoritmo: invertir Morton order por tile.

### Paletas
- PSMT8: 256 entradas × 4 bytes (RGBA8) = 1 KB
- PSMT4: 16 entradas × 4 bytes = 64 bytes
- Ubicación: al final del archivo o en offset `paletteOffset`

### Mipmaps
Almacenados contiguamente después del header.
Tamaño por mip: `((width * bpp + 31) / 32) * 32 * height` (alineado a 32 bytes GS)

---

## 4. BSP / D3DBSP - Mapas (Binary Space Partitioning)
=====================================================

**Extensiones**: `.bsp` (SP), `.d3dbsp` (MP - "Direct3D BSP")
**Base**: Quake 3 BSP (IBSP) + extensiones CoD
**Magic**: `IBSP` (0x50534249) o `PDSB` (0x42534450)

### Header BSP
```
struct BSPHeader {
    char     magic[4];        // 'IBSP'
    int32    version;         // 0x2E (46) para Q3, CoD usa versiones propias
    Lump     lumps[NUMLUMPS]; // Array de 17+ lumps
};
```

### Lump Directory Entry
```
struct Lump {
    int32    offset;          // Offset en archivo
    int32    length;          // Longitud en bytes
    int32    version;         // Version del lump
    char     fourCC[4];       // FourCC identificador (opcional)
};
```

### Lumps Estándar (Q3) + CoD
| Índice | Nombre | Descripción |
|--------|--------|-------------|
| 0 | ENTITIES | Entidades (texto key/value) |
| 1 | TEXTURES | Texturas referenciadas |
| 2 | PLANES | Planos de división |
| 3 | NODES | Nodos BSP internos |
| 4 | LEAFS | Hojas (espacios convexos) |
| 5 | LEAFSURFACES | Índices de caras por hoja |
| 6 | LEAFBRUSHES | Índices de brushes por hoja |
| 7 | MODELS | Modelos brush (geom. mundo) |
| 8 | BRUSHES | Brushes convexos |
| 9 | BRUSHSIDES | Caras de brushes |
| 10 | VERTICES | Vértices únicos |
| 11 | MESHVERTS | Índices de vértices para meshes |
| 12 | EFFECTS | Efectos (shaders, etc.) |
| 13 | FACES | Caras renderizables |
| 14 | LIGHTMAPS | Lightmaps (texturas) |
| 15 | LIGHTVOLS | Volúmenes de luz (grid) |
| 16 | VISDATA | PVS (Potentially Visible Set) |

### Lumps Extendidos CoD (17+)
| Índice | Nombre | Descripción |
|--------|--------|-------------|
| 17 | FOG | Volúmenes de niebla |
| 18 | SKYBOX | Parámetros skybox |
| 19 | DECALS | Decals proyectados |
| 20 | PROPS | Props estáticos (modelos colocados) |
| 21 | PATHFINDING | Navmesh, waypoints |
| 22 | ZONES | Zonas de trigger, spawn, etc. |

### Estructuras Clave

**Plano**
```
struct Plane {
    float3 normal;
    float  dist;        // Distancia desde origen
    int32  type;        // 0=X, 1=Y, 2=Z, 3=Non-axial
};
```

**Nodo**
```
struct Node {
    int32  plane;
    int32  children[2]; // Negativo = -(leaf+1)
    int32  mins[3];
    int32  maxs[3];
};
```

**Hoja (Leaf)**
```
struct Leaf {
    int32  cluster;          // Vis cluster
    int32  area;             // Area portal
    int32  mins[3];
    int32  maxs[3];
    int32  leafface;
    int32  n_leaffaces;
    int32  leafbrush;
    int32  n_leafbrushes;
};
```

**Vértice (formato Q3/CoD)**
```
struct Vertex {
    float3 position;
    float2 texCoord[2];      // [0]=diffuse, [1]=lightmap
    float3 normal;
    uint8  color[4];         // RGBA vertex color
};
```

**Cara (Face)**
```
struct Face {
    int32  texture;          // Índice en TEXTURES lump
    int32  effect;           // Índice en EFFECTS lump
    int32  type;             // 1=poly, 2=patch, 3=mesh, 4=billboard
    int32  vertex;
    int32  n_vertexes;
    int32  meshvert;
    int32  n_meshverts;
    int32  lm_index;         // Lightmap index
    int32  lm_start[2];      // Lightmap offset en textura
    int32  lm_size[2];       // Lightmap size
    float3 lm_origin;        // Lightmap world origin
    float3 lm_vecs[2];       // Lightmap world vectors (s,t)
    float3 normal;           // Face normal
    int32  patch_size[2];    // Para patches (bezier)
};
```

### Entidades (Lump 0)
Texto plano con formato key/value:
```
{
    "classname" "worldspawn"
    "mapversion" "1"
    "_color" "0.5 0.5 0.5"
}
{
    "classname" "info_player_start"
    "origin" "100 200 50"
    "angle" "90"
}
```

Clases comunes CoD:
- `worldspawn` - Configuración mundo
- `info_player_start` / `info_player_deathmatch` - Spawns
- `script_model` - Modelo estático con script
- `script_brushmodel` - Brush model con script
- `trigger_*` - Triggers
- `target_*` - Targets (relays, speakers, etc.)

---

## 5. GSC / CSC - Scripts Compilados (Bytecode)
=============================================

**Extensiones**: `.gsc` (game script), `.csc` (client script)
**VM**: Stack-based bytecode VM propietaria (derivada de Quake 3 VM pero distinta)

### Header GSC
```
struct GSCHeader {
    char     magic[4];        // 'GSC\0' o 'CSC\0'
    uint32   version;         // Versión bytecode
    uint32   checksum;        // CRC32 del bytecode
    uint32   stringTableOffset;
    uint32   stringTableSize;
    uint32   functionTableOffset;
    uint32   functionTableSize;
    uint32   codeOffset;
    uint32   codeSize;
    uint32   globalCount;
    uint32   exportCount;
};
```

### String Table
Array de offsets relativos + strings null-terminated, o strings concatenados.

### Function Table
```
struct FunctionEntry {
    uint32   nameIndex;       // Offset en string table
    uint16   paramCount;
    uint16   localCount;
    uint32   codeOffset;      // Offset relativo a codeOffset
    uint32   codeSize;
    int32    flags;           // Flags: native, developer, etc.
};
```

### Opcodes Principales (parcial)
| Opcode | Nombre | Descripción |
|--------|--------|-------------|
| 0x00 | PUSH_INT | Push int32 immediate |
| 0x01 | PUSH_FLOAT | Push float32 immediate |
| 0x02 | PUSH_STRING | Push string (index) |
| 0x03 | PUSH_VECTOR | Push float3 |
| 0x04 | PUSH_UNDEFINED | Push undefined |
| 0x05 | PUSH_NULL | Push null |
| 0x06 | PUSH_SELF | Push self entity |
| 0x07 | PUSH_LOCAL | Push local var |
| 0x08 | PUSH_GLOBAL | Push global var |
| 0x10 | POP | Pop stack |
| 0x11 | STORE_LOCAL | Store to local |
| 0x12 | STORE_GLOBAL | Store to global |
| 0x20 | ADD | Add (int/float/vector) |
| 0x21 | SUB | Subtract |
| 0x22 | MUL | Multiply |
| 0x30 | EQ | Equal |
| 0x31 | NE | Not equal |
| 0x40 | JMP | Jump absolute |
| 0x41 | JMP_TRUE | Jump if true |
| 0x42 | JMP_FALSE | Jump if false |
| 0x43 | CALL | Call function |
| 0x44 | RETURN | Return |
| 0x45 | WAIT | Wait frames |
| 0x46 | WAITTILL | Wait for notify |
| 0x80+ | BUILTIN | Llamada a builtin (índice en tabla) |

### Builtins Comunes (índices varían por juego)
- `print`, `println`, `iprintln`, `iprintlnbold`
- `wait`, `waittill`, `notify`, `endon`, `endnotif`
- `getent`, `getentarray`, `spawn`, `spawnstruct`
- `setorigin`, `setangles`, `setmodel`, `linkto`
- `distance`, `vectordot`, `vectorcross`, `vectortoangles`
- `sin`, `cos`, `tan`, `asin`, `acos`, `atan2`, `sqrt`
- `randomint`, `randomfloat`
- `maps`, `map_restart`, `kick`, `ban`

---

## 6. FF (Fast Files) - Asset Bundles Runtime
=============================================

**Extensión**: `.ff`
**Propósito**: Bundles precocinados para carga rápida en consola
**Contenido**: XModel, IWI, GSC, XAnim, Rawfile, SoundAlias, Material, etc. ya parseados

### Estructura
```
struct FFHeader {
    char     magic[4];        // 'IWff' o 'FF\0\0'
    uint32   version;
    uint32   fileCount;
    uint32   stringTableSize;
    // ... zonas, checksums
};
```

Cada entrada:
```
struct FFEntry {
    uint32   nameOffset;      // En string table
    uint32   type;            // Tipo de asset (enum)
    uint32   dataOffset;      // Offset en archivo
    uint32   dataSize;
    uint32   flags;
};
```

### Tipos de Asset (type)
| Valor | Tipo | Descripción |
|-------|------|-------------|
| 0 | XMODEL | Modelo |
| 1 | XMODELPIECES | Piezas de modelo (destrucción) |
| 2 | XMODELSURFS | Superficies |
| 3 | XANIM | Animación |
| 4 | IMAGE | Textura (IWI ya procesada) |
| 5 | MATERIAL | Material (shader + params) |
| 6 | SOUND | Audio |
| 7 | SOUNDALIAS | Alias de sonido |
| 8 | RAWFILE | Datos raw |
| 9 | GSC | Script compilado |
| 10 | MAPENTS | Entidades de mapa |
| 11 | FXTYPE | Tipo de efecto |
| ... | ... | ... |

**Nota**: Los .ff son específicos de plataforma (PS2 vs Xbox 360 vs PC). No son portables directamente.

---

## 7. Sound Aliases (.snd / .csv)
===================================

**Extensión**: `.snd` (binario) o `.csv` (texto en herramientas)
**Propósito**: Definir propiedades de reproducción de sonidos

### Formato CSV (fuente)
```csv
name,file,spec,vol_min,vol_max,pitch_min,pitch_max,dist_min,dist_max,channel,type,probability,loop,masterslave,loadspec,subtitle,compression,secondaryaliasname,volumefalloffcurve,startdelay,speakermap,lfenable,reverb,centerchannelonly,platform
weap_m1garand_fire,weapons/m1garand_fire.wav,,0.8,1.0,0.95,1.05,100,2000,weapon,streamed,,0,,streamed,,ogg,,linear,0,,0,0,0,all
```

### Campos Clave
- `name`: Alias único
- `file`: Ruta relativa al .wav
- `vol_min/max`: Volumen aleatorio
- `pitch_min/max`: Pitch aleatorio
- `dist_min/max`: Distancia min/max de audibilidad
- `type`: `streamed` (streaming), `loaded` (precargado), `ui` (UI)
- `channel`: `weapon`, `player`, `item`, `body`, `local`, `music`, `announcer`, `auto`
- `probability`: 0-1 probabilidad de reproducir
- `loop`: 1 = loop
- `compression`: `ogg`, `xma`, `adpcm`

---

## 8. Materiales (.mtl / shaders)
==================================

**Formato**: Texto key/value o binario en FF
**Sistema**: Shader + parámetros (similar a Quake 3 .shader pero más simple)

### Ejemplo (formato texto)
```
material_weapon_metal
{
    vertexShader   "vs_skinned"
    pixelShader    "ps_metal"
    
    texture0       "weapon_m1garand"      // Albedo
    texture1       "weapon_m1garand_n"    // Normal
    texture2       "weapon_m1garand_r"    // Roughness
    texture3       "weapon_m1garand_m"    // Metallic
    
    float4  colorTint      1.0 1.0 1.0 1.0
    float   roughness      0.3
    float   metallic       0.9
    float   alphaRef       0.5
    
    keyword  SKINNED
    keyword  NORMAL_MAP
    keyword  ROUGHNESS_MAP
}
```

### Keywords Comunes (definen variant de shader)
- `SKINNED` - Skinning GPU habilitado
- `NORMAL_MAP` - Normal mapping
- `ROUGHNESS_MAP` - Roughness map
- `METALLIC_MAP` - Metallic map
- `AO_MAP` - Ambient occlusion
- `EMISSIVE_MAP` - Emissive
- `DETAIL_MAP` - Detail mapping
- `ALPHA_TEST` - Alpha test (foliage, grates)
- `TRANSPARENT` - Alpha blend
- `TWO_SIDED` - Double sided
- `VERTEX_COLOR` - Vertex color modulation

---

## 9. Animaciones (.xanim)
==========================

**Extensión**: `.xanim`
**Estructura**: Header + tracks por hueso + frames

### Header
```
struct XAnimHeader {
    char     magic[4];        // 'XANM'
    uint32   version;
    uint32   numBones;
    uint32   numFrames;
    float    frameRate;       // Frames por segundo (30 típicamente)
    uint32   flags;           // Looping, delta, etc.
    float3   boundsMin;
    float3   boundsMax;
};
```

### Tracks
Por hueso: translation (3), rotation (4 - quaternion), scale (3 opcional)
Compresión: Quantized (int16/int8) + keyframe reduction

---

## 10. Referencias Rápidas - Offset Conocidos (CoD3 PS2 SLUS_214.26)
=====================================================================

| Símbolo | Offset (aprox) | Descripción |
|---------|----------------|-------------|
| `Com_Init` | 0x001xxxxx | Inicialización motor |
| `Com_RunFrame` | 0x001xxxxx | Frame principal |
| `R_Init` | 0x002xxxxx | Init renderer |
| `R_RenderView` | 0x002xxxxx | Render frame |
| `CL_Init` | 0x003xxxxx | Init cliente |
| `CL_Frame` | 0x003xxxxx | Frame cliente |
| `SV_Init` | 0x004xxxxx | Init servidor |
| `G_Init` | 0x005xxxxx | Init game code |
| `VM_Create` | 0x006xxxxx | Crear VM script |
| `FS_FOpenFileRead` | 0x007xxxxx | Abrir archivo |
| `Z_Malloc` | 0x008xxxxx | Alloc zona |
| `S_StartSound` | 0x009xxxxx | Reproducir sonido |

*Offsets exactos requieren análisis en Ghidra - ver scripts en `tools/ghidra-scripts/`*

---

## 11. Herramientas de Referencia
=================================

- **extract_iwd.py** - Extrae IWDs (ZIP)
- **parse_xmodel.py** - Analiza .xmodel/.xmodelparts/.xmodelsurfs
- **parse_iwi.py** - Analiza .iwi, exporta PNG/DDS/KTX2
- **parse_bsp.py** - Analiza .bsp/.d3dbsp, exporta OBJ + JSON
- **parse_gsc.py** - Decompila .gsc/.csc a pseudo-código
- **convert_assets.py** - Pipeline batch completo
- **Ghidra scripts** - `analyze_ps2_elf.py`, `find_vu_microcode.py`

---

*Documento vivo - actualizar conforme se descubran más detalles en RE*