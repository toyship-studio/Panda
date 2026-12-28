param(
    [ValidateSet("Auto", "Ninja", "VisualStudio")]
    [string]$Generator = "Auto"
)

# Release PandaSDK package for Windows. macOS and iOS are built by
# build_panda_sdk_release.sh on macOS.

. "$PSScriptRoot\panda_windows_common.ps1"

$root = Get-PandaRoot
$cmake = Find-PandaCMake
$buildDir = Join-Path $root "cmake-build-sdk-release-windows"
$generatorInfo = Resolve-PandaGenerator -CMake $cmake -Generator $Generator
$parallel = Get-PandaBuildParallel
$sdkDir = Join-Path $root "bin\PandaSDK"

Write-Host "Root:          $root"
Write-Host "CMake:         $cmake"
Write-Host "Build dir:     $buildDir"
Write-Host "Generator:     $($generatorInfo.Name)"
Write-Host "Configuration: Release"

$configureArgs = @(
    "-S", $root,
    "-B", $buildDir,
    "-DCMAKE_BUILD_TYPE=Release",
    "-DPANDA_EDITOR_API=OFF",
    "-DPANDA_SDK_LANGUAGES=$($env:PANDA_SDK_LANGUAGES)",
    "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"
) + $generatorInfo.Args

Invoke-PandaCommand -FilePath $cmake -Arguments $configureArgs -WorkingDirectory $root

# The package is one for the trees of every configuration: this tree writes its part anew, instead
# of trusting the stamp of another one.
Remove-Item (Join-Path $sdkDir "lib\windows\.package.stamp") -Force -ErrorAction SilentlyContinue

$buildArgs = Get-PandaCMakeBuildArguments `
    -BuildDir $buildDir `
    -Target "PandaSDKPackage" `
    -Configuration "Release" `
    -Parallel $parallel
Invoke-PandaCommand -FilePath $cmake -Arguments $buildArgs -WorkingDirectory $root

Write-Host "PandaSDK Release packaged at: $sdkDir"
