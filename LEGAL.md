# CoD3 Port - Consideraciones Legales y Estrategia de Distribución
==================================================================

⚠️ **IMPORTANTE: ESTE DOCUMENTO NO CONSTITUYE ASESORAMIENTO LEGAL. CONSULTA A UN ABOGADO ESPECIALIZADO EN PROPIEDAD INTELECTUAL ANTES DE DISTRIBUIR CUALQUIER CÓDIGO O HERRAMIENTA.**

---

## 1. Marco Legal Relevante

### Estados Unidos (DMCA)
- **17 USC § 1201(a)(1)**: Prohíbe la circunvalación de medidas tecnológicas de protección.
- **17 USC § 1201(f) - Excepción de Interoperabilidad**: Permite ingeniería inversa para lograr interoperabilidad con programas creados independientemente, **si**:
  1. El acto es realizado por alguien con derecho a usar el programa
  2. Es necesario para lograr interoperabilidad
  3. La información obtenida no está disponible fácilmente
  4. No se viola copyright en el proceso

### Unión Europea (Directiva 2009/24/CE)
- **Artículo 6 - Descompilación**: Permite descompilar para interoperabilidad bajo condiciones similares.
- **Artículo 5 - Excepciones**: Copias de seguridad, observación/estudio/prueba.

### Argentina (Ley 11.723)
- Derechos de autor sobre programas de computadora.
- Excepciones limitadas para interoperabilidad (art. 14 bis).

---

## 2. Qué SÍ Puedes Hacer (Estrategia Recomendada)

### ✅ Código del Motor (Tu Propiedad Intelectual)
- **Reescribir completamente** el motor en C++20/DirectX 12/Vulkan
- **NO usar código descompilado** directamente - úsalo solo como referencia/documentación
- Implementar tus propios: renderer, physics, audio, networking, scripting, UI
- Licenciar tu código bajo MIT, BSD, Apache 2.0, o propietario

### ✅ Herramientas de Extracción/Conversión (Tu Código)
- Escribir **tus propios extractores** para .IWD, .xmodel, .iwi, .bsp, .gsc
- Documentar formatos descubiertos mediante ingeniería inversa limpia
- Distribuir solo las **herramientas** (Python/Rust/C++), no los assets

### ✅ Documentación Técnica
- Documentar formatos de archivo, estructuras de datos, algoritmos
- Publicar especificaciones técnicas (como hizo la comunidad con Quake, Doom, etc.)

---

## 3. Qué NO Puedes Distribuir

### ❌ Assets Protegidos por Copyright (Activision/Microsoft)
- **Modelos** (.xmodel, .xmodelparts, .xmodelsurfs) - geometría, UVs, rigging
- **Texturas** (.iwi) - diffuse, normal, specular, etc.
- **Mapas** (.bsp, .d3dbsp) - geometría de nivel, lightmaps, navmesh
- **Audio** (.wav, .snd) - efectos, música, voces
- **Scripts compilados** (.gsc, .csc) - lógica de juego, IA, misiones
- **Videos** (.bik) - cinemáticas
- **Fast Files** (.ff) - bundles de assets runtime

---

## 4. Estrategia de Distribución Legal ("Clean Room")

### Modelo: Requerir Disco Original del Usuario

```
┌─────────────────────────────────────────────────────────────┐
│                    TU REPOSITORIO / RELEASE                  │
├─────────────────────────────────────────────────────────────┤
│  ✅ Engine (C++20, DX12/Vulkan) - TU CÓDIGO                 │
│  ✅ Asset Pipeline Tools (Python/Rust) - TU CÓDIGO          │
│  ✅ Documentación de formatos - TU DOCUMENTACIÓN            │
│  ✅ Shaders HLSL/GLSL - TU CÓDIGO                           │
│  ✅ Configs, scripts de build - TU CÓDIGO                   │
│  ❌ NO assets .xmodel, .iwi, .bsp, .gsc, .wav, etc.         │
│  ❌ NO archivos .ff, .iwd del juego original                │
└─────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────┐
│                    MÁQUINA DEL USUARIO FINAL                 │
├─────────────────────────────────────────────────────────────┤
│  Usuario inserta su disco original CoD3 PS2 (legal)         │
│       │                                                     │
│       ▼                                                     │
│  Tu herramienta: extract_iwd.py → extrae assets a carpeta  │
│       │                                                     │
│       ▼                                                     │
│  Tu herramienta: convert_assets.py → convierte a glTF/KTX2  │
│       │                                                     │
│       ▼                                                     │
│  Engine carga assets convertidos en runtime                 │
└─────────────────────────────────────────────────────────────┘
```

### Ventajas:
- **Legal**: Usuario usa su copia legítima (fair use / private copy)
- **Sin redistribución**: Tú no distribuyes assets protegidos
- **DMCA 1201(f)**: Tus herramientas tienen propósito de interoperabilidad
- **Comunidad**: Modelo usado por OpenMW, OpenRCT2, DevilutionX, etc.

---

## 5. Implementación Práctica

### Estructura de Carpetas del Usuario
```
CoD3Port/
├── engine.exe                    # Tu ejecutable
├── assets/                       # VACÍO - solo placeholders
│   ├── models/                   # Usuario pone .gltf aquí
│   ├── textures/                 # Usuario pone .ktx2 aquí
│   ├── maps/                     # Usuario pone .json/.nav aquí
│   ├── audio/                    # Usuario pone .ogg aquí
│   └── scripts/                  # Usuario pone .lua/.json aquí
├── tools/
│   ├── extract_iwd.py            # Tu extractor
│   └── convert_assets.py         # Tu conversor
├── docs/
│   └── FORMATS.md                # Tu documentación
└── README.md                     # Instrucciones
```

### Flujo de Usuario (README)
```markdown
# Cómo jugar CoD3 Port

## Requisitos
- Copia legal de Call of Duty 3 (PS2) - DVD original o ISO dump propio
- Windows 10 64-bit, GPU con DX12/Vulkan

## Instalación
1. Descarga CoD3Port-engine.zip (solo código, ~50MB)
2. Extrae en carpeta vacía
3. Inserta disco CoD3 PS2 en lector (unidad D:)
4. Ejecuta: `python tools/extract_iwd.py D: ./assets --all --categorize`
5. Ejecuta: `python tools/convert_assets.py ./assets ./assets --all --format ktx2`
6. Ejecuta `engine.exe`

## Notas Legales
- Este port NO incluye assets del juego original
- Debes poseer una copia legal de CoD3 PS2
- Ver LEGAL.md para detalles
```

---

## 6. Checklist de Cumplimiento

Antes de cada release:
- [ ] **Cero assets** en el repo (verificar con `git ls-files | grep -E "\.(xmodel|iwi|bsp|gsc|wav|ff|iwd)$"`)
- [ ] **Cero código descompilado** copiado literalmente (solo referencias)
- [ ] **Documentación** de formatos es trabajo original
- [ ] **Herramientas** son código 100% original
- [ ] **README** explica claramente: "requiere disco original"
- [ ] **Licencia** del engine es clara (MIT/BSD/propietaria)
- [ ] **No circumventes** DRM activo (PS2 no tiene DRM activo en 2024)
- [ ] **No uses** marcas registradas en nombre del proyecto (usa "CoD3 Port" no "Call of Duty 3 Port")

---

## 7. Riesgos Residuales

| Riesgo | Probabilidad | Impacto | Mitigación |
|--------|-------------|---------|------------|
| C&D de Activision | Media | Alto | Responder profesionalmente, mostrar clean room |
| DMCA takedown GitHub | Baja | Medio | Mirror en GitLab/auto-hosted, sin assets |
| Demanda patentes | Muy baja | Muy alto | No implementar algoritmos patentados conocidos |
| Usuario distribuye assets | Media | Medio | No puedes controlar, pero tu repo está limpio |

---

## 8. Referencias de Proyectos Similares

- **OpenMW** (Morrowind): Requiere assets originales, engine GPL
- **OpenRCT2** (RollerCoaster Tycoon 2): Requiere assets, engine GPL
- **DevilutionX** (Diablo 1): Requiere assets, engine GPL
- **Reditect** (Red Alert): Requiere assets, engine GPL
- **OpenJK** (Jedi Academy): Engine GPL, assets requeridos
- **IW4x / S2X / CoD4x** (CoD MW2/BO2/MW1): Mods que requieren juego original

---

## 9. Próximos Pasos Recomendados

1. **Consulta legal**: 1-2 horas con abogado IP antes de primer release público
2. **Clean room audit**: Revisa todo el código por fragmentos copiados
3. **Trademark check**: Nombre del proyecto no infringe marcas
4. **Documentación**: Escribe FORMATS.md con tus hallazgos originales
5. **Release strategy**: Alpha privada → Beta cerrada → Público con disclaimers

---

*Última actualización: 2024-12-02*
*Versión del documento: 1.0*