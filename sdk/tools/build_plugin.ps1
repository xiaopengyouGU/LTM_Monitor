param(
    [string]$SourceDir = "",
    [string]$BuildDir = "",
    [string]$SdkRoot = "",
    [string]$QtDir = $env:QTDIR,
    [ValidateSet("Debug", "Release")]
    [string]$Config = "Release"
)

$ErrorActionPreference = "Stop"

if ($SdkRoot) {
    $sdk = (Resolve-Path -LiteralPath $SdkRoot).Path
}
else {
    $sdk = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
}

if ($SourceDir) {
    $source = (Resolve-Path -LiteralPath $SourceDir).Path
}
else {
    $source = (Resolve-Path -LiteralPath (Join-Path $sdk "plugin-template")).Path
}

if ($BuildDir) {
    $build = [IO.Path]::GetFullPath($BuildDir)
}
else {
    $build = Join-Path ([IO.Path]::GetTempPath()) "ltm-plugin-build"
}

if (-not $QtDir) {
    $qmakeCommand = Get-Command qmake.exe -ErrorAction SilentlyContinue
    if (-not $qmakeCommand) {
        throw "Qt was not found. Set -QtDir or QTDIR."
    }
    $QtDir = (& $qmakeCommand.Source -query QT_INSTALL_PREFIX).Trim()
}

$QtDir = (Resolve-Path -LiteralPath $QtDir).Path
$qmakePath = Join-Path $QtDir "bin\qmake.exe"
if (-not (Test-Path -LiteralPath $qmakePath)) {
    throw "qmake.exe was not found under the Qt directory: $QtDir"
}

$infoPath = Join-Path $sdk "sdk-info.json"
if (-not (Test-Path -LiteralPath $infoPath)) {
    throw "sdk-info.json was not found: $infoPath"
}
$sdkInfo = Get-Content -LiteralPath $infoPath -Raw | ConvertFrom-Json
$pluginHeader = Join-Path $sdk "include\plugin\ltm_plugin_interface.h"
$pluginHeaderText = Get-Content -LiteralPath $pluginHeader -Raw
if ($pluginHeaderText -notmatch
    "#define\s+LTM_PLUGIN_API_VERSION\s+$($sdkInfo.pluginApiVersion)\b") {
    throw "Plugin API header does not match sdk-info.json."
}

$qtVersion = (& $qmakePath -query QT_VERSION).Trim()
if ($qtVersion -ne $sdkInfo.hostQtVersion) {
    throw "Qt version mismatch: expected $($sdkInfo.hostQtVersion), got $qtVersion"
}
if ($sdkInfo.hostQtAbi -eq "mingw_64" -and
    (Split-Path -Leaf $QtDir) -ne "mingw_64") {
    throw "Qt ABI mismatch: expected a mingw_64 Qt kit."
}

$qtRoot = Split-Path -Parent (Split-Path -Parent $QtDir)
$toolsRoot = Join-Path $qtRoot "Tools"
$compiler = $null
if (Test-Path -LiteralPath $toolsRoot) {
    $preferredCompiler = Join-Path $toolsRoot "$($sdkInfo.hostCompilerKit)\bin\g++.exe"
    if (Test-Path -LiteralPath $preferredCompiler) {
        $compiler = Get-Item -LiteralPath $preferredCompiler
    }
    if (-not $compiler) {
        $compiler = Get-ChildItem -Path $toolsRoot -Filter g++.exe -Recurse `
            -ErrorAction SilentlyContinue | Select-Object -First 1
    }
}
if (-not $compiler) {
    $compiler = Get-Command g++.exe -ErrorAction SilentlyContinue
}
if (-not $compiler) {
    throw "MinGW g++ was not found. Add the matching Qt MinGW kit to PATH."
}

$compilerPath = if ($compiler.Source) {
    $compiler.Source
} else {
    $compiler.FullName
}
if ($sdkInfo.compilerFamily -eq "MinGW" -and
    $compilerPath -notmatch "(?i)mingw") {
    throw "Compiler mismatch: the plugin SDK expects MinGW."
}
$compilerVersion = (& $compilerPath -dumpfullversion).Trim()
if ($compilerVersion -ne $sdkInfo.hostCompilerVersion) {
    throw "Compiler version mismatch: expected $($sdkInfo.hostCompilerVersion), got $compilerVersion"
}
$compilerBin = Split-Path -Parent $compilerPath
$env:Path = $compilerBin + ";" + (Join-Path $QtDir "bin") + ";" + $env:Path

$cmakeArgs = @(
    "-S", $source,
    "-B", $build,
    "-G", "MinGW Makefiles",
    "-DCMAKE_BUILD_TYPE=$Config",
    "-DCMAKE_PREFIX_PATH=$QtDir",
    "-DLTM_SDK_ROOT=$sdk",
    "-DCMAKE_CXX_COMPILER=$compilerPath"
)
& cmake @cmakeArgs
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

& cmake --build $build --config $Config
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

$pluginDir = Join-Path $build "plugins"
$dll = Get-ChildItem -LiteralPath $pluginDir -Filter "*.dll" `
    | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $dll) {
    throw "The build succeeded but no plugin DLL was found."
}

Write-Host "Plugin DLL: $($dll.FullName)"
