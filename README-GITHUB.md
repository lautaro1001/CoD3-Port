# CoD3 Port - Cómo obtener el .exe desde GitHub (sin instalar Visual Studio)

> **TL;DR:** Haces `git push` → GitHub compila en la nube → Descargas el `.exe` listo.

---

## 🚀 Método Rápido (3 comandos)

```bash
# 1. Clona tu fork o este repo
git clone https://github.com/TU_USUARIO/CoD3-Port.git
cd CoD3-Port

# 2. Sube a TU GitHub (crea repo vacío en github.com antes)
git remote add origin https://github.com/TU_USUARIO/CoD3-Port.git
git branch -M main
git push -u origin main

# 3. Espera 10-15 min → Ve a Actions → Artifacts → Descarga CoD3Port-Windows.zip
```

---

## 📥 Descargar el .exe compilado

### Opción A: Desde la pestaña **Actions** (cualquier push)

1. Entra a tu repo: `https://github.com/TU_USUARIO/CoD3-Port`
2. Pestaña **Actions** (arriba)
3. Espera badge verde ✅ (~10-15 min)
3. Clic en el workflow → **Artifacts** (abajo a la derecha)
4. Descarga: `CoD3Port-Windows.zip` o `CoD3Port-Windows-Release.zip`

### Opción B: Desde **Releases** (solo tags versionados)

```bash
# Crea un tag de versión
git tag v0.1.0
git push origin v0.1.0
```

Esto crea automáticamente un **Release** en GitHub con el `.exe` adjunto listo para descargar.

---

## 🎮 Preparar assets (REQUERIDO para jugar)

> **Legal:** El `.exe` NO incluye assets del juego. Necesitas tu copia legal de CoD3 PS2.

```bash
# 1. Descomprime el zip descargado
# 2. Con TU DVD original CoD3 PS2 en unidad D: (o ISO montada)
python tools/asset-extractor/extract_iwd.py D: ./assets --all --categorize -v

# 3. Convierte a formatos runtime (glTF, KTX2, OGG)
python tools/asset-converter/convert_assets.py ./assets ./assets --all --format ktx2 -j 8 -v

# 4. ¡Juega!
./CoD3Port.exe
```

---

## 🛠️ Compilar LOCALMENTE (opcional)

Si quieres probar antes de push, o en GitHub Codespaces:

### Windows (PowerShell)
```powershell
# Requiere: Visual Studio 2022, vcpkg
.\build-ci.ps1 -Config RelWithDebInfo -VcpkgRoot C:\vcpkg
# Resultado en: dist\CoD3Port-RelWithDebInfo\CoD3Port.exe
```

### GitHub Codespaces (gratis, 60h/mes)
1. Repo → **Code** → **Codespaces** → **Create codespace on main**
2. Terminal: `./build-ci.ps1` (usa MSVC preinstalado)
3. Clic derecho en `dist/CoD3Port-RelWithDebInfo` → **Download**

### Linux / Git Bash (clang-cl)
```bash
# Requiere: clang-cl, lld-link, vcpkg triplet x64-windows-clang
./build-clang.sh
```

---

## 📋 Checklist antes de jugar

| ✅ | Requisito |
|----|-----------|
|  | Windows 10/11 64-bit |
|  | DVD original **Call of Duty 3 (PS2)** o ISO legal propia |
|  | GPU compatible DirectX 12 (GTX 1050 / RX 560 o superior) |
|  | 4 GB RAM mínimo (8 GB recomendado) |
|  | Leído `LEGAL.md` (este proyecto NO incluye assets del juego) |

---

## ⚠️ Legal (IMPORTANTE)

> **LEE `LEGAL.md` ANTES DE DISTRIBUIR**
> - Este proyecto usa **clean-room reverse engineering**
> - **NO incluye assets** de Activision (modelos, texturas, mapas, audio, scripts)
> - El usuario **DEBE** poseer copia legal de CoD3 PS2
> - Las herramientas extraen/convierten **TUS** assets

---

## 🆘 Troubleshooting

| Problema | Solución |
|----------|----------|
| Build falla en Actions | Revisa logs en pestaña Actions → click workflow fallido |
| "vcpkg not found" | `git clone https://github.com/microsoft/vcpkg C:\vcpkg && cd C:\vcpkg && .\bootstrap-vcpkg.bat` |
| .exe no arranca | Verifica `LEGAL.md` + assets extraídos en `./assets/` |
| Error DX12 | Actualiza drivers GPU + Windows 10 19041+ |
| 0 FPS / crash | `./CoD3Port.exe --validate-assets` (modo debug) |

---

## 📞 Soporte

- **Issues:** [GitHub Issues](https://github.com/TU_USUARIO/CoD3-Port/issues)
- **Discusiones:** [GitHub Discussions](https://github.com/TU_USUARIO/CoD3-Port/discussions)
- **Legal:** `LEGAL.md` en el repo

---

> **¿Primera vez?** Empieza por: `git push` → ☕ café → 📥 descarga → 🎮 juega