param([string]$SdkRoot = (Join-Path $PSScriptRoot '../third_party/mpv'))

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$SdkRoot = [IO.Path]::GetFullPath($SdkRoot)
$work = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $work | Out-Null
try {
    $archive = Join-Path $work 'sdk.7z'
    $url = 'https://github.com/zhongfly/mpv-winbuild/releases/download/2026-12-20-ec87451370/mpv-dev-lgpl-x86_64-20261220-git-ec87451370.7z'
    Invoke-WebRequest -Uri $url -OutFile $archive
    $expected = '6b21e1873a82c0957cb10b94226cf5854122330ade171d3bffc82da6ec5688f8'
    if ((Get-FileHash $archive -Algorithm SHA256).Hash -ne $expected) {
        throw 'Unexpected checksum for the libmpv SDK.'
    }
    & 7z x $archive "-o$work"
    if ($LASTEXITCODE -ne 0) { throw 'Could not extract libmpv.' }

    $header = Get-ChildItem $work -Recurse -Filter client.h | Where-Object { $_.Directory.Name -eq 'mpv' } | Select-Object -First 1
    $dll = Get-ChildItem $work -Recurse -Filter libmpv-2.dll | Select-Object -First 1
    if (!$header -or !$dll) { throw 'Expected libmpv headers and DLL in the SDK.' }

    $include = New-Item -ItemType Directory -Force -Path (Join-Path $SdkRoot 'include/mpv')
    $lib = New-Item -ItemType Directory -Force -Path (Join-Path $SdkRoot 'lib')
    $bin = New-Item -ItemType Directory -Force -Path (Join-Path $SdkRoot 'bin')
    Copy-Item (Join-Path $header.Directory.FullName '*.h') $include.FullName
    Copy-Item $dll.FullName $bin.FullName

    $def = Join-Path $work 'mpv.def'
    $exports = & dumpbin /nologo /exports $dll.FullName
    if ($LASTEXITCODE -ne 0) { throw 'dumpbin failed. Run from an MSVC developer prompt.' }
    $symbols = @(foreach ($line in $exports) {
        if ($line -match '^\s+\d+\s+[\dA-F]+\s+[\dA-F]+\s+(mpv_\w+)\b') { $Matches[1] }
    })
    if ($symbols -notcontains 'mpv_create') { throw 'libmpv exports could not be read.' }
    @('LIBRARY libmpv-2.dll', 'EXPORTS') + $symbols | Set-Content -Encoding ascii $def
    & lib.exe /nologo /machine:x64 "/def:$def" "/out:$($lib.FullName)/mpv.lib"
    if ($LASTEXITCODE -ne 0) { throw 'Could not generate the MSVC import library.' }
}
finally {
    Remove-Item -LiteralPath $work -Recurse -Force
}
