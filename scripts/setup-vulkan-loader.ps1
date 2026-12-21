param([string]$SdkRoot = (Join-Path $PSScriptRoot '../third_party/mpv'))

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$work = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $work | Out-Null

function Get-Source($project, $revision, $expected) {
    $archive = Join-Path $work "$project.zip"
    Invoke-WebRequest "https://codeload.github.com/KhronosGroup/$project/zip/$revision" -OutFile $archive
    if ((Get-FileHash $archive -Algorithm SHA256).Hash -ne $expected) {
        throw "Unexpected checksum for $project."
    }
    Expand-Archive -LiteralPath $archive -DestinationPath $work
    Join-Path $work "$project-$revision"
}

function Invoke-CMake {
    & cmake @args
    if ($LASTEXITCODE -ne 0) { throw 'Vulkan loader build failed.' }
}

try {
    $headers = Get-Source Vulkan-Headers ca4ece43971296ea761ab4d80425b2bdc142db71 9801c29ceb48eee74034d2c7df7bfb8997af8f70b1e36713ddbfa14275756c4e
    $loader = Get-Source Vulkan-Loader 664d675319b3b59671709f9af46563ac65a51e6b 5ef0ff6c7e8e290afeb56dbc78825d7aae74531eff6dc6c6386fcf11af15c9b8
    $prefix = Join-Path $work 'install'
    $headersBuild = Join-Path $work 'headers-build'
    $loaderBuild = Join-Path $work 'loader-build'
    $generator = @('-G', 'Visual Studio 17 2022', '-A', 'x64')
    if ($env:NOXPLAYER_CMAKE_GENERATOR) { $generator = @('-G', $env:NOXPLAYER_CMAKE_GENERATOR) }
    Invoke-CMake -S $headers -B $headersBuild @generator "-DCMAKE_INSTALL_PREFIX=$prefix"
    Invoke-CMake --install $headersBuild --config Release
    Invoke-CMake -S $loader -B $loaderBuild @generator "-DCMAKE_PREFIX_PATH=$prefix" "-DCMAKE_INSTALL_PREFIX=$prefix" -DBUILD_TESTS=OFF -DDYNAMIC_LINK_MSVC_RUNTIME_LIBRARY=OFF
    Invoke-CMake --build $loaderBuild --config Release --parallel
    Invoke-CMake --install $loaderBuild --config Release

    $bin = New-Item -ItemType Directory -Force -Path (Join-Path $SdkRoot 'bin')
    Copy-Item (Join-Path $prefix 'bin/vulkan-1.dll') $bin.FullName
    Copy-Item (Join-Path $loader 'LICENSE.txt') (Join-Path $bin.FullName 'VULKAN-LOADER-LICENSE.txt')
}
finally {
    Remove-Item -LiteralPath $work -Recurse -Force
}
