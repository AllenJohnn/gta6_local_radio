param(
    [ValidateSet("auto", "msvc", "mingw")]
    [string]$Toolchain = "auto",
    [switch]$RebuildLibs,
    [switch]$SkipTests,
    [switch]$Package
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$buildDir = Join-Path $root "build"
$releaseDir = Join-Path $buildDir "release"
$testsDir = Join-Path $buildDir "tests"
$objDir = Join-Path $buildDir "obj"
$outAsi = Join-Path $releaseDir "local_radio.asi"
$testExe = Join-Path $testsDir "test_core.exe"

New-Item -ItemType Directory -Force -Path $releaseDir, $testsDir, $objDir | Out-Null

function Find-MingwDir {
    foreach ($candidate in @(
        "C:\msys64\mingw64\bin",
        "C:\msys64\ucrt64\bin",
        "C:\tools\msys64\mingw64\bin",
        "C:\mingw64\bin"
    )) {
        if (Test-Path (Join-Path $candidate "g++.exe")) { return $candidate }
    }
    $onPath = Get-Command g++.exe -ErrorAction SilentlyContinue
    if ($onPath) { return (Split-Path -Parent $onPath.Source) }
    return $null
}

function Find-VcVars64 {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
        if ($vsPath) {
            $bat = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"
            if (Test-Path $bat) { return $bat }
        }
    }
    foreach ($bat in @(
        "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    )) {
        if (Test-Path $bat) { return $bat }
    }
    return $null
}

$cppSources = @(
    "src\hook.cpp",
    "src\engine_hooks.cpp",
    "src\tags.cpp",
    "src\icon_loader.cpp",
    "src\audio_decoder.cpp",
    "src\input.cpp",
    "src\hud_overlay.cpp",
    "src\http_client.cpp",
    "src\track_matcher.cpp",
    "src\direct_resolver.cpp",
    "src\sabrina_sync.cpp",
    "src\station_manager.cpp"
)

$mingwDir = Find-MingwDir
$vcvars = Find-VcVars64

if ($Toolchain -eq "auto") {
    if ($vcvars) { $Toolchain = "msvc" }
    elseif ($mingwDir) { $Toolchain = "mingw" }
    else {
        throw "No supported x64 C++ toolchain found. Install Visual Studio Build Tools (x64 C++) or MSYS2 mingw64."
    }
}

Write-Host "Toolchain: $Toolchain"

if ($Toolchain -eq "msvc") {
    if (-not $vcvars) { throw "MSVC vcvars64.bat not found." }
    $libsObj = Join-Path $objDir "audio_libs.obj"
    $libsSrc = Join-Path $root "src\audio_libs.c"
    $winLibs = "psapi.lib ole32.lib uuid.lib mfuuid.lib gdiplus.lib gdi32.lib user32.lib shell32.lib advapi32.lib"
    $srcArgs = ($cppSources | ForEach-Object { "`"$_`"" }) -join " "

    if ($RebuildLibs -or -not (Test-Path $libsObj) -or ((Get-Item $libsSrc).LastWriteTime -gt (Get-Item $libsObj).LastWriteTime)) {
        Write-Host "[1/3] Compiling third-party single-header libraries (MSVC x64)..."
        cmd /c "call `"$vcvars`" >nul && cd /d `"$root`" && cl /nologo /c /O2 /MT /W0 /Fo:`"$libsObj`" `"src\audio_libs.c`""
        if ($LASTEXITCODE -ne 0) { throw "Failed to compile audio_libs.c" }
    }

    Write-Host "[2/3] Building local_radio.asi (MSVC x64, C++20, /O2, static CRT /MT)..."
    cmd /c "call `"$vcvars`" >nul && cd /d `"$root`" && cl /nologo /std:c++20 /O2 /MT /EHsc /W4 /utf-8 /permissive- /D_CRT_SECURE_NO_WARNINGS /LD /Fo:`"$objDir\\`" /Fe:`"$outAsi`" `"$libsObj`" $srcArgs `"src\dllmain.cpp`" /link /IMPLIB:`"$objDir\local_radio.lib`" $winLibs"
    if ($LASTEXITCODE -ne 0) { throw "Failed to link local_radio.asi" }

    $sizeKB = [math]::Round((Get-Item $outAsi).Length / 1024, 1)
    Write-Host "Built: $outAsi ($sizeKB KB)"

    if (-not $SkipTests) {
        Write-Host "[3/3] Building & running unit tests (MSVC x64)..."
        cmd /c "call `"$vcvars`" >nul && cd /d `"$root`" && cl /nologo /std:c++20 /O2 /MT /EHsc /W4 /utf-8 /permissive- /D_CRT_SECURE_NO_WARNINGS /Fo:`"$objDir\\`" /Fe:`"$testExe`" `"$libsObj`" $srcArgs `"tests\test_core.cpp`" /link $winLibs ws2_32.lib"
        if ($LASTEXITCODE -ne 0) { throw "Failed to build test_core.exe" }
        & $testExe
        if ($LASTEXITCODE -ne 0) { throw "Unit tests failed" }
    }
} else {
    if (-not $mingwDir) { throw "MSYS2 mingw64 g++ not found." }
    $gcc = Join-Path $mingwDir "gcc.exe"
    $gpp = Join-Path $mingwDir "g++.exe"
    $env:PATH = "$mingwDir;$env:PATH"

    $libsObj = Join-Path $objDir "audio_libs.o"
    $libsSrc = Join-Path $root "src\audio_libs.c"
    $fullSources = $cppSources | ForEach-Object { Join-Path $root $_ }
    $dllMain = Join-Path $root "src\dllmain.cpp"

    if ($RebuildLibs -or -not (Test-Path $libsObj) -or ((Get-Item $libsSrc).LastWriteTime -gt (Get-Item $libsObj).LastWriteTime)) {
        Write-Host "[1/3] Compiling third-party single-header libraries (MinGW x64)..."
        & $gcc -O3 -ffunction-sections -fdata-sections -c $libsSrc -o $libsObj
        if ($LASTEXITCODE -ne 0) { throw "Failed to compile audio_libs.c" }
    }

    Write-Host "[2/3] Building local_radio.asi (MinGW x64, C++20, -O3, static runtime)..."
    & $gpp -std=c++20 -O3 -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type `
        -ffunction-sections -fdata-sections -shared -s `
        -static -static-libgcc -static-libstdc++ "-Wl,--gc-sections" `
        $libsObj $fullSources $dllMain `
        -lpsapi -lole32 -luuid -lmfuuid -lgdiplus -lgdi32 `
        -o $outAsi
    if ($LASTEXITCODE -ne 0) { throw "Failed to link local_radio.asi" }

    $sizeKB = [math]::Round((Get-Item $outAsi).Length / 1024, 1)
    Write-Host "Built: $outAsi ($sizeKB KB)"

    if (-not $SkipTests) {
        Write-Host "[3/3] Building & running unit tests (MinGW x64)..."
        $testSrc = Join-Path $root "tests\test_core.cpp"
        & $gpp -std=c++20 -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type `
            -static -static-libgcc -static-libstdc++ `
            $libsObj $fullSources $testSrc `
            -lpsapi -lole32 -luuid -lmfuuid -lgdiplus -lgdi32 -lws2_32 `
            -o $testExe
        if ($LASTEXITCODE -ne 0) { throw "Failed to build test_core.exe" }
        & $testExe
        if ($LASTEXITCODE -ne 0) { throw "Unit tests failed" }
    }
}

if ($Package) {
    Write-Host "[Package] Creating release ZIP and SHA256SUMS.txt..."
    $stage = Join-Path $buildDir "release_stage"
    if (Test-Path $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $stage | Out-Null

    Copy-Item -LiteralPath $outAsi -Destination (Join-Path $stage "local_radio.asi")
    Copy-Item -LiteralPath (Join-Path $root "installer\Install-Local-Radio.cmd") -Destination (Join-Path $stage "Install-Local-Radio.cmd")
    $readmeSrc = Join-Path $root "README.md"
    if (Test-Path -LiteralPath $readmeSrc) {
        Copy-Item -LiteralPath $readmeSrc -Destination (Join-Path $stage "README.md")
    }
    Copy-Item -LiteralPath (Join-Path $root "LICENSE") -Destination (Join-Path $stage "LICENSE")

    $zipPath = Join-Path $releaseDir "GTA6-Local-Radio.zip"
    if (Test-Path $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
    $prevProgress = $ProgressPreference
    try {
        $ProgressPreference = "SilentlyContinue"
        Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zipPath -CompressionLevel Optimal
    } finally {
        $ProgressPreference = $prevProgress
    }

    $cmdSrc = Join-Path $root "installer\Install-Local-Radio.cmd"
    $sums = @(
        "$((Get-FileHash -Algorithm SHA256 -LiteralPath $outAsi).Hash.ToLower())  local_radio.asi",
        "$((Get-FileHash -Algorithm SHA256 -LiteralPath $zipPath).Hash.ToLower())  GTA6-Local-Radio.zip",
        "$((Get-FileHash -Algorithm SHA256 -LiteralPath $cmdSrc).Hash.ToLower())  Install-Local-Radio.cmd"
    )
    $sumsPath = Join-Path $releaseDir "SHA256SUMS.txt"
    Set-Content -LiteralPath $sumsPath -Value ($sums -join "`n") -NoNewline
    Write-Host "Packaged: $zipPath"
    Write-Host "Checksums: $sumsPath"
}
