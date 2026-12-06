param(
    [string]$CMake = 'cmake',
    [string]$CTest = 'ctest',
    [string]$Ninja = 'ninja',
    [string]$Compiler = 'gcc'
)

$ErrorActionPreference = 'Stop'
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) {
    throw 'Execute o empacotamento em Windows.'
}

$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$build = Join-Path $root 'build/windows-x64'
$dist = Join-Path $root 'dist'
$target = 'StockManager-0.1.0-windows-x64.zip'
$archive = Join-Path $dist $target

$cmakePath = (Get-Command $CMake -CommandType Application).Source
$ctestPath = (Get-Command $CTest -CommandType Application).Source
$ninjaPath = (Get-Command $Ninja -CommandType Application).Source
$compilerPath = (Get-Command $Compiler -CommandType Application).Source
$cmakeCompiler = $compilerPath.Replace('\', '/')
$config = @('-S', $root, '-B', $build, '-G', 'Ninja',
    "-DCMAKE_MAKE_PROGRAM=$ninjaPath", "-DCMAKE_C_COMPILER=$cmakeCompiler",
    '-DCMAKE_BUILD_TYPE=Release', '-DBUILD_TESTING=ON', '-DSTOCK_SANITIZE=OFF')
& $cmakePath @config
if ($LASTEXITCODE -ne 0) { throw 'Falha na configuração do CMake.' }
& $cmakePath --build $build --parallel
if ($LASTEXITCODE -ne 0) { throw 'Falha na compilação.' }
& $ctestPath --test-dir $build --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Os testes falharam.' }

$executable = Join-Path $build 'StockManager.exe'
$stream = [IO.File]::OpenRead($executable)
$reader = [IO.BinaryReader]::new($stream)
try {
    if ($reader.ReadUInt16() -ne 0x5a4d) { throw 'Executável PE inválido.' }
    $stream.Position = 0x3c
    $header = $reader.ReadUInt32()
    $stream.Position = $header
    if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) {
        throw 'O executável deve ser Windows x64.'
    }
    $stream.Position = $header + 24 + 68
    if ($reader.ReadUInt16() -ne 2) { throw 'O executável deve usar o subsistema gráfico do Windows.' }
} finally {
    $reader.Dispose()
}

Add-Type -AssemblyName System.IO.Compression
New-Item -ItemType Directory -Force $dist | Out-Null
$toolchain = Split-Path (Split-Path $compilerPath -Parent) -Parent
$licenses = Join-Path $toolchain 'share/licenses'
$files = [ordered]@{
    'StockManager.exe' = $executable
    'LICENSE' = Join-Path $root 'LICENSE'
    'USO.txt' = Join-Path $root 'docs/USO.txt'
    'licencas/MinGW-w64-runtime.txt' = Join-Path $licenses 'crt/COPYING.MinGW-w64-runtime.txt'
    'licencas/GCC-Runtime-Library-Exception.txt' = Join-Path $licenses 'gcc-libs/COPYING.RUNTIME'
    'licencas/GPL-3.0.txt' = Join-Path $licenses 'gcc-libs/COPYING3'
}

$temp = Join-Path $dist ([Guid]::NewGuid().ToString('N') + '.tmp')
$previous = "$temp.bak"
try {
    $output = [IO.File]::Open($temp, [IO.FileMode]::CreateNew)
    try {
        $zip = [IO.Compression.ZipArchive]::new($output, [IO.Compression.ZipArchiveMode]::Create, $true)
        try {
            foreach ($file in $files.GetEnumerator()) {
                $entry = $zip.CreateEntry($file.Key, [IO.Compression.CompressionLevel]::Optimal)
                $entry.LastWriteTime = [DateTimeOffset]::new(2026, 1, 1, 0, 0, 0, [TimeSpan]::Zero)
                $entryStream = $entry.Open()
                try {
                    $inputStream = [IO.File]::OpenRead($file.Value)
                    try { $inputStream.CopyTo($entryStream) }
                    finally { $inputStream.Dispose() }
                } finally { $entryStream.Dispose() }
            }
        } finally { $zip.Dispose() }
    } finally { $output.Dispose() }
    if ([IO.File]::Exists($archive)) { [IO.File]::Replace($temp, $archive, $previous) }
    else { [IO.File]::Move($temp, $archive) }
} finally {
    if ([IO.File]::Exists($temp)) { [IO.File]::Delete($temp) }
    if ([IO.File]::Exists($previous)) { [IO.File]::Delete($previous) }
}
$hash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
Set-Content -LiteralPath "$archive.sha256" -Encoding Ascii -Value "$hash *$target"
Write-Output $archive
Write-Output "$archive.sha256"
