param(
    [Parameter(Mandatory)] [string] $Sdk,
    [Parameter(Mandatory)] [string] $LlvmBin,
    [string] $ClangName = "clang.exe",
    [int] $Jobs = 6,
    [switch] $SkipNetworkBuild
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$sdkPath = (Resolve-Path -LiteralPath $Sdk).Path
$llvmPath = (Resolve-Path -LiteralPath $LlvmBin).Path
$clangPath = (Resolve-Path -LiteralPath (Join-Path $llvmPath $ClangName)).Path
$env:PS5_PAYLOAD_SDK = $sdkPath
$env:SCE_PROSPERO_SDK_DIR = $sdkPath
$env:OPTIMIZER_LLVM = $llvmPath
$env:OPTIMIZER_CLANG = $clangPath
$env:PATH = "$llvmPath;$sdkPath\win;$env:PATH"
$env:READELF = Join-Path $llvmPath "llvm-readelf.exe"

function Assert-Success([string] $action) {
    if ($LASTEXITCODE -ne 0) { throw "$action failed with exit code $LASTEXITCODE" }
}

Push-Location -LiteralPath $root
try {
    if (!$SkipNetworkBuild) {
        python scripts/build_network.py --sdk $sdkPath --toolchain scripts/ps5_windows.cmake --jobs $Jobs
        Assert-Success "Cross-building HTTPS libraries"
    }
    python scripts/embed_web.py build/web_assets.h
    Assert-Success "Embedding web assets"
    python scripts/embed_ca.py .deps/network-ps5/cacert.pem build/ca_bundle.h
    Assert-Success "Embedding trusted CA roots"
    New-Item -ItemType Directory -Force -Path "dist" | Out-Null

    $target = @("-target", "x86_64-sie-ps5", "--sysroot=$sdkPath", "-isystem",
        "$sdkPath/target/include", "-fvisibility-nodllstorageclass=default",
        "-fno-stack-protector", "-fno-plt", "-femulated-tls", "-O2", "-std=c11")
    $link = @("-L", "$sdkPath/target/lib", "-Wl,--build-id=none", "-Wl,--hash-style=gnu", "-lc", "-lkernel_web", "-lSceLibcInternal", "-lSceNet")
    $warnings = @("-Wall", "-Wextra", "-Werror")
    $includes = @("-Iinclude", "-Ithird_party/cjson", "-Ibuild", "-I.deps/network-ps5/include")
    $sources = @(Get-ChildItem -LiteralPath "src" -Filter "*.c" | ForEach-Object FullName)
    $archives = @("curl", "mbedtls", "mbedx509", "mbedcrypto", "everest", "p256m" |
        ForEach-Object { ".deps/network-ps5/lib/lib$_.a" })
    & $clangPath @target -Wno-unreachable-code-generic-assoc -DCJSON_NESTING_LIMIT=32 -c third_party/cjson/cJSON.c -o build/cjson-ps5.o
    Assert-Success "Cross-compiling cJSON"
    & $clangPath @target @warnings -DPLATFORM_PS5=1 -DOPT_PS5=1 -DNANODNS_OPTIMIZER=1 @includes main.c @sources build/cjson-ps5.o @archives @link -o dist/nanodns.elf
    Assert-Success "Linking nanoDNS and embedded CDN optimizer"
    python scripts/verify_elf.py dist/nanodns.elf
    Assert-Success "Verifying PS5 ELF files"
} finally {
    Pop-Location
}
