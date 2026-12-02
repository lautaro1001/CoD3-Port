<#
.SYNOPSIS
    CoD3 Port - Build Script (Compatible con GitHub Actions CI)
    Usa MSVC (Visual Studio) - igual que el runner de GitHub Actions
.DESCRIPTION
    Script de build idéntico al que corre en GitHub Actions.
    Úsalo localmente para probar antes de push, o en GitHub Codespaces.
.NOTES
    Requiere: Visual Studio 2022 17.8+, Windows 10 SDK, vcpkg
#>

param(
    [Parameter(Mandatory=$false)]
    [ValidateSet('Debug', 'Release', 'RelWithDebInfo', 'MinSizeRel')]
    [string]$Config = 'RelWithDebInfo',

    [Parameter(Mandatory=$false)]
    [string]$VcpkgRoot = "$env:VCPKG_ROOT",

    [Parameter(Mandatory=$false)]
    [switch]$NoTools,

    [Parameter(Mandatory=$false)]
    [switch]$Clean,

    [Parameter(Mandatory=$false)]
    [switch]$Package,

    [Parameter(Mandatory=$false)]
    [int]$Jobs = 0,

    [Parameter(Mandatory=$false)]
    [switch]$Verbose
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Write-Log {
    param([string]$Message, [ConsoleColor]$Color = 'White')
    Write-Host "[$(Get-Date -Format 'HH:mm:ss')] $Message" -ForegroundColor $Color
}

# ─── Validaciones ───────────────────────────────────────────────────────
if (-not (Test-Path "engine\CMakeLists.txt")) {
    Write-Log "Ejecutar desde la raíz del repo (donde está engine/CMakeLists.txt)" 'Red'
    exit 1
}

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    Write-Log "CMake no encontrado. Instala: winget install CMake.CMake" 'Red'
    exit 1
}

# vcpkg
if (-not $VcpkgRoot) { $VcpkgRoot = "$env:USERPROFILE\vcpkg" }
$vcpkgToolchain = "$VcpkgRoot\scripts\buildsystems\vcpkg.cmake"
if (-not (Test-Path $vcpkgToolchain)) {
    Write-Log "vcpkg no encontrado en $VcpkgRoot" 'Red'
    Write-Log "Instala: git clone https://github.com/microsoft/vcpkg $VcpkgRoot; cd $VcpkgRoot; .\bootstrap-vcpkg.bat" 'Yellow'
    exit 1
}

# ─── Clean ───────────────────────────────────────────────────────────────
if ($Clean) {
    Write-Log "Limpiando build anterior..." 'Yellow'
    if (Test-Path "build") { Remove-Item -Recurse -Force "build" -ErrorAction SilentlyContinue }
    if (Test-Path "dist") { Remove-Item -Recurse -Force "dist" -ErrorAction SilentlyContinue }
}

# ─── Configure ───────────────────────────────────────────────────────────
Write-Log "Configurando CMake ($Config)..." 'Green'

$cmakeArgs = @(
    '-B', 'build',
    '-S', 'engine',
    '-G', 'Visual Studio 17 2022',
    '-A', 'x64',
    "-DCMAKE_BUILD_TYPE=$Config",
    "-DCMAKE_TOOLCHAIN_FILE=$vcpkgToolchain",
    '-DBUILD_RENDERER_DX12=ON',
    '-DBUILD_RENDERER_VULKAN=OFF',
    '-DBUILD_TOOLS=ON',
    '-DBUILD_TESTS=OFF',
    '-DENABLE_PIX=ON'
)

if ($NoTools) { $cmakeArgs += '-DBUILD_TOOLS=OFF' }

try {
    cmake @cmakeArgs
} catch {
    Write-Log "CMake configure failed: $_" 'Red'
    exit 1
}

# ─── Build ───────────────────────────────────────────────────────────────
Write-Log "Compilando..." 'Green'

$buildArgs = @('--build', 'build', '--config', $Config)
if ($Jobs -gt 0) { $buildArgs += '--parallel', $Jobs }
elseif ($env:NUMBER_OF_PROCESSORS) { $buildArgs += '--parallel', $env:NUMBER_OF_PROCESSORS }
if ($Verbose) { $buildArgs += '--verbose' }

try {
    cmake @buildArgs
} catch {
    Write-Log "Build failed: $_" 'Red'
    exit 1
}

# ─── Verify & Package ────────────────────────────────────────────────────
$exePath = "build\bin\$Config\CoD3Port.exe"
if (-not (Test-Path $exePath)) {
    Write-Log "ERROR: Ejecutable no encontrado en $exePath" 'Red'
    exit 1
}

Write-Log "✅ Build exitoso!" 'Green'
Write-Log "Ejecutable: $exePath" 'White'

# Crear carpeta de distribución (listo para zip)
$distDir = "dist\CoD3Port-$Config"
Write-Log "Creando distribución en $distDir..." 'Cyan'
New-Item -ItemType Directory -Force -Path $distDir | Out-Null

Copy-Item $exePath $distDir\ -Force
Copy-Item "build\bin\$Config\*CoD3Engine*.dll" $distDir\ -ErrorAction SilentlyContinue
Copy-Item "tools" $distDir\ -Recurse -Force
Copy-Item "README.md", "LEGAL.md", "LICENSE" $distDir\ -ErrorAction SilentlyContinue

Write-Log "📦 Distribución lista en: $distDir" 'Green'

# ─── Package (ZIP) ──────────────────────────────────────────────────────
if ($Package) {
    $zipPath = "CoD3Port-$Config-windows.zip"
    Write-Log "Creando $zipPath..." 'Cyan'
    Compress-Archive -Path "$distDir\*" -DestinationPath $zipPath -Force
    Write-Log "📦 ZIP creado: $zipPath" 'Green'
}

Write-Log ""
Write-Log "=== PRÓXIMOS PASOS ===" 'Cyan'
Write-Log "1. Con TU DVD CoD3 PS2 en D:" 'White'
Write-Log "   python tools/asset-extractor/extract_iwd.py D: ./assets --all --categorize -v" 'White'
Write-Log "   python tools/asset-converter/convert_assets.py ./assets ./assets --all --format ktx2 -j 8 -v" 'White'
Write-Log "2. Ejecuta: .\$distDir\CoD3Port.exe" 'White'
Write-Log "3. Para release: git tag v0.1.0 && git push origin v0.1.0" 'White'