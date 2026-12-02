<#
.SYNOPSIS
    CoD3 Port - Build Script (PowerShell)
.DESCRIPTION
    Script de build multiplataforma para CoD3 Port Engine.
    Soporta: Windows (MSVC), Linux (GCC/Clang), cross-compilation.
.NOTES
    Requiere: PowerShell 5.1+, CMake 3.25+, Visual Studio 2022 17.8+, vcpkg
#>

param(
    [Parameter(Mandatory=$false)]
    [ValidateSet('Debug', 'Release', 'RelWithDebInfo', 'MinSizeRel')]
    [string]$Config = 'RelWithDebInfo',

    [Parameter(Mandatory=$false)]
    [string]$Generator = 'Visual Studio 17 2022',

    [Parameter(Mandatory=$false)]
    [string]$Architecture = 'x64',

    [Parameter(Mandatory=$false)]
    [string]$VcpkgRoot = "$env:VCPKG_ROOT",

    [Parameter(Mandatory=$false)]
    [switch]$Clean,

    [Parameter(Mandatory=$false)]
    [switch]$Install,

    [Parameter(Mandatory=$false)]
    [switch]$RunTests,

    [Parameter(Mandatory=$false)]
    [switch]$Package,

    [Parameter(Mandatory=$false)]
    [switch]$NoTools,

    [Parameter(Mandatory=$false)]
    [switch]$Vulkan,

    [Parameter(Mandatory=$false)]
    [int]$Jobs = 0,

    [Parameter(Mandatory=$false)]
    [string]$OutputDir = 'build',

    [Parameter(Mandatory=$false)]
    [switch]$Verbose
)

# ─── Configuración ───────────────────────────────────────────────────────
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
$engineDir = Join-Path $scriptDir 'engine'
$buildDir = Join-Path $scriptDir $OutputDir

function Write-Log {
    param([string]$Message, [ConsoleColor]$Color = 'White')
    Write-Host "[$(Get-Date -Format 'HH:mm:ss')] $Message" -ForegroundColor $Color
}

function Invoke-CMake {
    param(
        [string[]]$Args,
        [string]$WorkingDir = $buildDir
    )
    Write-Log "cmake $($Args -join ' ')" 'Cyan'
    & cmake @Args
    if ($LASTEXITCODE -ne 0) {
        Write-Log "CMake failed with exit code $LASTEXITCODE" 'Red'
        exit $LASTEXITCODE
    }
}

function Invoke-Build {
    param(
        [string[]]$Args,
        [string]$WorkingDir = $buildDir
    )
    Write-Log "cmake --build . $($Args -join ' ')" 'Cyan'
    & cmake --build . @Args
    if ($LASTEXITCODE -ne 0) {
        Write-Log "Build failed with exit code $LASTEXITCODE" 'Red'
        exit $LASTEXITCODE
    }
}

# ─── Validaciones ────────────────────────────────────────────────────────
if (-not (Test-Path $engineDir)) {
    Write-Log "Engine directory not found: $engineDir" 'Red'
    exit 1
}

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    Write-Log "CMake not found in PATH. Install CMake 3.25+." 'Red'
    exit 1
}

$cmakeVersion = (cmake --version | Select-Object -First 1).Split(' ')[2]
if ([version]$cmakeVersion -lt [version]'3.25') {
    Write-Log "CMake version $cmakeVersion < 3.25 required" 'Red'
    exit 1
}

# vcpkg
if (-not $VcpkgRoot) {
    $VcpkgRoot = "$env:USERPROFILE\vcpkg"
}
if (-not (Test-Path "$VcpkgRoot\scripts\buildsystems\vcpkg.cmake")) {
    Write-Log "vcpkg not found at $VcpkgRoot. Set \$env:VCPKG_ROOT or pass -VcpkgRoot" 'Yellow'
}

# ─── Clean ───────────────────────────────────────────────────────────────
if ($Clean) {
    Write-Log "Cleaning build directory..." 'Yellow'
    if (Test-Path $buildDir) {
        Remove-Item -Recurse -Force $buildDir -ErrorAction SilentlyContinue
    }
}

# ─── Configure ───────────────────────────────────────────────────────────
$cmakeArgs = @(
    '-B', $buildDir,
    '-S', $engineDir,
    '-G', $Generator,
    '-A', $Architecture,
    "-DCMAKE_BUILD_TYPE=$Config",
    "-DCMAKE_TOOLCHAIN_FILE=$VcpkgRoot\scripts\buildsystems\vcpkg.cmake",
    "-DVCPKG_TARGET_TRIPLET=$Architecture-windows"
)

if ($NoTools) { $cmakeArgs += '-DBUILD_TOOLS=OFF' }
if ($Vulkan) { $cmakeArgs += '-DBUILD_RENDERER_VULKAN=ON' }
if ($RunTests) { $cmakeArgs += '-DBUILD_TESTS=ON' }
if ($Verbose) { $cmakeArgs += '-DCMAKE_VERBOSE_MAKEFILE=ON' }

# Windows SDK version
$cmakeArgs += '-DCMAKE_SYSTEM_VERSION=10.0'

Write-Log "Configuring project ($Config, $Architecture)..." 'Green'
Invoke-CMake $cmakeArgs

# ─── Build ───────────────────────────────────────────────────────────────
$buildArgs = @(
    '--config', $Config
)

if ($Jobs -gt 0) {
    $buildArgs += '--parallel', $Jobs
} elseif ($env:NUMBER_OF_PROCESSORS) {
    $buildArgs += '--parallel', $env:NUMBER_OF_PROCESSORS
}

if ($Verbose) { $buildArgs += '--verbose' }

Write-Log "Building project..." 'Green'
Invoke-Build $buildArgs

# ─── Tests ───────────────────────────────────────────────────────────────
if ($RunTests) {
    Write-Log "Running tests..." 'Green'
    & ctest --build-config $Config --output-on-failure
    if ($LASTEXITCODE -ne 0) {
        Write-Log "Tests failed" 'Red'
        exit $LASTEXITCODE
    }
}

# ─── Install ─────────────────────────────────────────────────────────────
if ($Install) {
    Write-Log "Installing..." 'Green'
    $installArgs = @('--config', $Config, '--target', 'INSTALL')
    if ($Verbose) { $installArgs += '--verbose' }
    Invoke-Build $installArgs
}

# ─── Package ─────────────────────────────────────────────────────────────
if ($Package) {
    Write-Log "Creating package..." 'Green'
    $packageArgs = @('--config', $Config, '--target', 'PACKAGE')
    if ($Verbose) { $packageArgs += '--verbose' }
    Invoke-Build $packageArgs
}

# ─── Run ─────────────────────────────────────────────────────────────────
$exePath = Join-Path $buildDir "bin\$Config\CoD3Port.exe"
if (Test-Path $exePath) {
    Write-Log "Build successful! Executable: $exePath" 'Green'
    Write-Log ""
    Write-Log "To run:" 'Cyan'
    Write-Log "  $exePath" 'White'
    Write-Log ""
    Write-Log "Asset pipeline:" 'Cyan'
    Write-Log "  1. Insert CoD3 PS2 DVD (D:)"
    Write-Log "  2. python tools/asset-extractor/extract_iwd.py D: ./assets --all --categorize -v"
    Write-Log "  3. python tools/asset-converter/convert_assets.py ./assets ./assets --all --format ktx2 -j 8 -v"
    Write-Log "  4. $exePath"
} else {
    Write-Log "Executable not found at expected path" 'Yellow'
}

exit 0