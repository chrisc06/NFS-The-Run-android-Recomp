param(
    [string]$Clang = 'clang.exe'
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$src = "$root/rexglue-sdk-source/thirdparty/libmspack/libmspack/mspack"
if (-not (Test-Path -LiteralPath "$src/lzxd.c")) {
    throw 'Missing SDK libmspack sources. Fetch the project dependencies first.'
}

$compiler = (Get-Command $Clang -CommandType Application -ErrorAction Stop).Source
$out = Join-Path $root 'out/xctd'
New-Item -ItemType Directory -Force -Path $out | Out-Null
Push-Location -LiteralPath $out
try {
    & $compiler -shared -fuse-ld=lld -O2 "-I$src" "$PSScriptRoot/read_lzx.c" "$src/lzxd.c" -o read_lzx.dll
    if ($LASTEXITCODE) {throw "clang failed ($LASTEXITCODE)"}
} finally {
    Pop-Location
}
