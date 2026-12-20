param([string]$SdkRoot = (Join-Path $PSScriptRoot '../third_party/mpv'))

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$SdkRoot = [IO.Path]::GetFullPath($SdkRoot)
$work = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $work | Out-Null
function Expand-VerifiedSdk($url, $expected, $name) {
    $archive = Join-Path $work "$name.7z"
    $dest = Join-Path $work $name
    Invoke-WebRequest -Uri $url -OutFile $archive
    if ((Get-FileHash $archive -Algorithm SHA256).Hash -ne $expected) {
        throw "Unexpected checksum for $name."
    }
    & 7z x $archive "-o$dest" | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Could not extract $name." }
    $dest
}

try {
    $release = 'https://github.com/zhongfly/mpv-winbuild/releases/download/2026-12-20-ec87451370'
    $sdk = Expand-VerifiedSdk "$release/mpv-dev-lgpl-x86_64-20261220-git-ec87451370.7z" '6b21e1873a82c0957cb10b94226cf5854122330ade171d3bffc82da6ec5688f8' 'libmpv'
    $ffmpegSdk = Expand-VerifiedSdk "$release/ffmpeg-lgpl-x86_64-git-34cdb7c1e.7z" '89ff2094e012aa3d1e190265fc6cbe9bfa658cb37e4c635d53359e6bcaea11cf' 'ffmpeg'

    $header = Get-ChildItem $sdk -Recurse -Filter client.h | Where-Object { $_.Directory.Name -eq 'mpv' } | Select-Object -First 1
    $dll = Get-ChildItem $sdk -Recurse -Filter libmpv-2.dll | Select-Object -First 1
    if (!$header -or !$dll) { throw 'Expected libmpv headers and DLL in the SDK.' }

    $include = New-Item -ItemType Directory -Force -Path (Join-Path $SdkRoot 'include/mpv')
    $lib = New-Item -ItemType Directory -Force -Path (Join-Path $SdkRoot 'lib')
    $bin = New-Item -ItemType Directory -Force -Path (Join-Path $SdkRoot 'bin')
    Copy-Item (Join-Path $header.Directory.FullName '*.h') $include.FullName
    Copy-Item $dll.FullName $bin.FullName

    $ffmpeg = Get-ChildItem $ffmpegSdk -Recurse -Filter ffmpeg.exe | Select-Object -First 1
    if (!$ffmpeg) { throw 'Expected ffmpeg.exe in the pinned FFmpeg archive.' }
    Copy-Item $ffmpeg.FullName $bin.FullName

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
