# CoD3 Native Port for Windows 10
=================================

**Port nativo de Call of Duty 3 (PS2) a Windows 10 usando C++20, DirectX 12 y Vulkan**

[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://isocpp.org/std/the-standard)
[![DirectX 12](https://img.shields.io/badge/DirectX-12-green.svg)](https://docs.microsoft.com/en-us/windows/win32/direct3d12/)
[![Vulkan](https://img.shields.io/badge/Vulkan-1.3-red.svg)](https://www.vulkan.org/)
[![CMake](https://img.shields.io/badge/CMake-3.25%2B-orange.svg)](https://cmake.org/)
[![License](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![Legal](https://img.shields.io/badge/Legal-Clean%20Room-brightgreen.svg)](LEGAL.md)

---

## 🎯 Visión General

Este proyecto implementa un **motor desde cero** compatible con los assets de Call of Duty 3 (versión PS2), permitiendo jugar la campaña y multijugador en Windows 10/11 nativo con:

- ✅ **Renderer moderno**: DirectX 12 (primario) + Vulkan (opcional)
- ✅ **Asset pipeline**: Conversión PS2 → glTF 2.0 / KTX2 / DDS
- ✅ **Física**: Jolt Physics (determinista, multithread)
- ✅ **Audio**: miniaudio + OpenAL (posicional, HRTF)
- ✅ **Scripting**: Lua (reemplazo de GSC bytecode)
- ✅ **Networking**: ENet + predicción/ reconciliación cliente-servidor
- ✅ **UI**: Dear ImGui (debug) + sistema propio (menús)

---

## ⚖️ **IMPORTANTE: Aspectos Legales**

> **ESTE PROYECTO NO INCLUYE ASSETS DEL JUEGO ORIGINAL**

Ver [LEGAL.md](LEGAL.md) para detalles completos. Resumen:

| ✅ Incluido en este repo | ❌ NO incluido (debes proveer) |
|--------------------------|--------------------------------|
| Código del motor (C++/HLSL) | Modelos (.xmodel) |
| Herramientas de extracción | Texturas (.iwi) |
| Documentación de formatos | Mapas (.bsp) |
| Shaders, pipelines | Audio (.wav/.snd) |
| Build system (CMake) | Scripts compilados (.gsc) |

**Para jugar necesitas una copia legal de CoD3 PS2** (DVD original o ISO dump propio). Las herramientas extraen y convierten tus assets a formatos runtime.

---

## 🏗️ Arquitectura del Motor

```
CoD3Port/
├── engine/                      # Motor principal (biblioteca estática)
│   ├── src/
│   │   ├── core/                # Tipos, math, memory, logging, assert
│   │   ├── renderer/            # Abstracción renderer (DX12/Vulkan)
│   │   │   └── dx12/            # Implementación DirectX 12
│   │   ├── gameplay/            # ECS, componentes, sistemas
│   │   ├── physics/             # Integración Jolt Physics
│   │   ├── audio/               # miniaudio + OpenAL
│   │   ├── network/             # ENet + predicción
│   │   ├── platform/            # Win32 / Linux (futuro)
│   │   └── scripting/           # Lua binding (sol2)
│   ├── shaders/
│   │   ├── dx12/                # HLSL shaders
│   │   └── vulkan/              # SPIR-V / GLSL (futuro)
│   └── CMakeLists.txt
├── tools/                       # Herramientas de asset pipeline
│   ├── asset-extractor/         # Extracción de DVD PS2
│   │   ├── extract_iwd.py       # Extraer .IWD (ZIP-like)
│   │   ├── parse_xmodel.py      # Analizar modelos
│   │   ├── parse_iwi.py         # Analizar texturas
│   │   ├── parse_bsp.py         # Analizar mapas
│   │   └── parse_gsc.py         # Decompilar scripts
│   ├── asset-converter/         # Conversión a formatos runtime
│   │   └── convert_assets.py    # Pipeline batch
│   ├── map-converter/           # BSP → runtime navmesh + render
│   └── ghidra-scripts/          # Análisis estático ELF PS2
├── game/                        # Lógica de juego (scripts, configs)
│   ├── scripts/                 # Lua scripts (campaña, MP, UI)
│   └── configs/                 # Armas, vehículos, IA, etc.
├── assets/                      # VACÍO - placeholders únicamente
│   ├── models/                  # Usuario pone .gltf aquí
│   ├── textures/                # Usuario pone .ktx2 aquí
│   ├── maps/                    # Usuario pone .json aquí
│   ├── audio/                   # Usuario pone .ogg aquí
│   └── scripts/                 # Usuario pone .lua aquí
├── docs/                        # Documentación técnica
│   ├── FORMATS.md               # Especificaciones de formatos PS2
│   ├── RENDERER.md              # Arquitectura del renderer
│   └── NETWORKING.md            # Protocolo de red
├── build/                       # Build output (gitignored)
├── LEGAL.md                     # Estrategia legal clean room
└── README.md                    # Este archivo
```

---

## 🛠️ Requisitos de Build

### Windows 10/11 SDK
- Windows 10 SDK (10.0.19041.0 o superior)
- Visual Studio 2022 17.8+ (MSVC 19.38+)
- CMake 3.25+
- Git

### Dependencias (vcpkg recomendado)
```bash
# Instalar vcpkg
git clone https://github.com/microsoft/vcpkg
cd vcpkg && ./bootstrap-vcpkg.bat

# Instalar dependencias
./vcpkg install fmt spdlog glm nlohmann-json entt jolt miniaudio sol2 glfw3 imgui stb ktx dds tracy --triplet x64-windows
```

### Alternativa: Manual
Descargar e instalar manualmente:
- [DirectX Shader Compiler (DXC)](https://github.com/microsoft/DirectXShaderCompiler/releases)
- [Vulkan SDK](https://vulkan.lunarg.com/) (opcional)
- [Jolt Physics](https://github.com/jrouwe/JoltPhysics)
- [miniaudio](https://github.com/mackron/miniaudio)
- [sol2](https://github.com/ThePhD/sol2)
- [Dear ImGui](https://github.com/ocornut/imgui)

---

## 🔨 Build Instructions

```bash
# Clonar repo
git clone <repo-url> CoD3Port
cd CoD3Port

# Configurar con vcpkg (ajustar ruta)
cmake -B build -S engine \
  -DCMAKE_TOOLCHAIN_FILE=path/to/vcpkg/scripts/buildsystems/vcpkg.cmake \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DBUILD_RENDERER_DX12=ON \
  -DBUILD_RENDERER_VULKAN=OFF \
  -DBUILD_TOOLS=ON \
  -DBUILD_TESTS=OFF

# Compilar
cmake --build build --config RelWithDebInfo --parallel

# Ejecutable en build/bin/CoD3Port.exe
```

### Opciones CMake Principales
| Opción | Default | Descripción |
|--------|---------|-------------|
| `BUILD_RENDERER_DX12` | ON | Backend DirectX 12 |
| `BUILD_RENDERER_VULKAN` | OFF | Backend Vulkan (experimental) |
| `BUILD_TOOLS` | ON | Asset pipeline tools |
| `BUILD_TESTS` | OFF | Unit tests |
| `ENABLE_PIX` | ON | Marcadores PIX/GPU profiling |
| `USE_VCPKG` | ON | Usar vcpkg para deps |

---

## 🎮 Pipeline de Assets (Usuario Final)

### 1. Preparar DVD PS2
- Insertar DVD original CoD3 PS2 en lector (unidad `D:`)
- O montar ISO dump propio (legal)

### 2. Extraer Assets
```bash
cd CoD3Port
python tools/asset-extractor/extract_iwd.py D: ./assets --all --categorize -v
```
Esto crea:
```
assets/
├── models/        # .xmodel, .xmodelparts, .xmodelsurfs
├── images/        # .iwi
├── maps/          # .bsp, .d3dbsp, .nav
├── sound/         # .wav, .snd
├── scripts/       # .gsc, .csc
└── video/         # .bik
```

### 3. Convertir a Formatos Runtime
```bash
python tools/asset-converter/convert_assets.py ./assets ./assets --all --format ktx2 -j 8 -v
```
Esto genera:
```
assets/
├── models/        # .gltf + .bin (buffers)
├── textures/      # .ktx2 (con mipmaps, BC compressed)
├── maps/          # .json (metadata) + .nav (navmesh)
├── audio/         # .ogg (Opus 128kbps)
└── scripts/       # .lua (decompilado + adaptado)
```

### 4. Jugar
```bash
./build/bin/RelWithDebInfo/CoD3Port.exe
```

---

## 🧪 Desarrollo - Ingeniería Inversa

### Ghidra Setup (Análisis ELF PS2)
```bash
# 1. Instalar Ghidra 11+
# 2. Copiar scripts a Ghidra/Scripts/
cp tools/ghidra-scripts/*.py ~/ghidra_scripts/

# 3. En Ghidra:
#    File → Import File → SLUS_214.26 (ELF principal)
#    Language: MIPS:BE:64:default (PS2 EE)
#    Analyze → Yes

# 4. Ejecutar scripts:
#    analyze_ps2_elf.py  → Encuentra funciones clave, define structs
#    find_vu_microcode.py → Localiza microcode VU1
```

### Funciones Clave a Identificar
| Categoría | Símbolos Buscados |
|-----------|-------------------|
| Motor | `Com_Init`, `Com_RunFrame`, `Com_Error`, `Com_Printf` |
| Renderer | `R_Init`, `R_RenderView`, `R_RegisterModel`, `RB_RenderDrawBufferView` |
| Cliente | `CL_Init`, `CL_Frame`, `CL_PredictMovement`, `IN_Frame` |
| Servidor | `SV_Init`, `SV_Frame`, `SV_SpawnServer` |
| Game | `G_Init`, `G_RunFrame`, `G_SpawnEntity`, `VM_Create` |
| Audio | `S_Init`, `S_StartSound`, `S_Update` |
| FS/Net | `FS_*`, `NET_*`, `MSG_*`, `Z_*` |

---

## 📚 Documentación Técnica

- [FORMATS.md](docs/FORMATS.md) - Especificaciones .xmodel, .iwi, .bsp, .gsc, .ff
- [RENDERER.md](docs/RENDERER.md) - Arquitectura DX12, bindless, mesh shaders
- [NETWORKING.md](docs/NETWORKING.md) - Protocolo, predicción, lag compensation
- [LEGAL.md](LEGAL.md) - Estrategia legal clean room

---

## 🗺️ Roadmap

### Fase 1: Foundation (Mes 1-3) ✅ EN PROGRESO
- [x] Core types, math, logging, memory
- [x] Renderer abstraction + DX12 backend básico
- [x] Win32 platform layer (ventana, input, FS)
- [x] Asset extractors (IWD, xmodel, iwi, bsp, gsc)
- [x] Asset converter pipeline
- [ ] CMake + vcpkg integration completa
- [ ] Basic triangle rendering

### Fase 2: Renderer Completo (Mes 3-6)
- [ ] Pipeline PBR forward/deferred
- [ ] Skinning GPU (vertex shader)
- [ ] Lighting: directional, point, spot, shadows (CSM)
- [ ] Post-process: bloom, tonemap, FXAA, TAA, motion blur
- [ ] Particle system (GPU compute)
- [ ] Decals, foliage, water
- [ ] Vulkan backend (opcional)

### Fase 3: Gameplay Systems (Mes 6-12)
- [ ] ECS + component system
- [ ] Physics integration (Jolt) - ragdoll, vehicles
- [ ] Animation system (blending, IK, procedural)
- [ ] AI: navigation, behavior trees, squad tactics
- [ ] Networking: client/server, prediction, interpolation
- [ ] Scripting: Lua VM, GSC → Lua transpiler
- [ ] Weapons, damage, ballistics

### Fase 4: Content & Polish (Mes 12-18)
- [ ] Campaign: level loading, checkpoints, cinematics
- [ ] Multiplayer: matchmaking, lobbies, dedicated server
- [ ] UI: menus, HUD, settings, controller/keyboard-mouse
- [ ] Audio: 3D positional, occlusion, reverb zones
- [ ] Optimization: profiling, GPU/CPU tuning
- [ ] QA: compatibilidad GPU vendors, DPI, HDR, ultrawide

### Fase 5: Release (Mes 18+)
- [ ] Legal review final
- [ ] Installer (WiX/MSI)
- [ ] Auto-updater
- [ ] Crash reporting (opt-in)
- [ ] Modding support (workshop-ready)

---

## 🤝 Contribuir

1. Fork el repo
2. Crea branch: `git checkout -b feature/amazing-feature`
3. Commit: `git commit -m 'Add amazing feature'`
4. Push: `git push origin feature/amazing-feature`
5. Abre Pull Request

### Guías de Código
- **C++20**: modules, concepts, ranges, coroutines
- **Formato**: clang-format (config en `.clang-format`)
- **Static analysis**: clang-tidy, cppcheck en CI
- **Tests**: Catch2 para unit tests
- **Documentación**: Doxygen + Markdown

---

## 📄 Licencia

Código del motor: **MIT License** - ver [LICENSE](LICENSE)

```
MIT License - CoD3 Port Engine
Copyright (c) 2024 CoD3Port Contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software...
```

**Assets del juego original**: Propiedad de Activision/Microsoft. **NO incluidos**.

---

## 🙏 Agradecimientos

- **Comunidad CoD Modding**: CoD4x, IW4x, S2X, OpenCoD - por documentar el motor
- **Id Software**: Por Quake 3 / Id Tech 3 (base del motor CoD)
- **Treyarch**: Por CoD3 (PS2) - hazaña técnica en hardware limitado
- **Proyectos clean room**: OpenMW, OpenRCT2, DevilutionX - por el modelo legal
- **Bibliotecas open source**: fmt, spdlog, glm, entt, Jolt, miniaudio, sol2, ImGui, stb, DXC

---

## 📞 Contacto

- **Issues**: GitHub Issues para bugs/features
- **Discusiones**: GitHub Discussions para preguntas técnicas
- **Seguridad**: security@cod3port.dev (responsible disclosure)

---

> **"El motor es nuestro. Los assets son tuyos. Juntos, revivimos un clásico."**
> — Equipo CoD3 Port