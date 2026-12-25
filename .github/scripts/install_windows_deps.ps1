# SPDX-License-Identifier: MPL-2.0
param(
    [switch]$Glfw
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$glslangVersion = "16.7.0"
$glfwVersion = "3.4"
$deps = Join-Path $env:RUNNER_TEMP "veduta-deps"
New-Item -ItemType Directory -Force -Path $deps | Out-Null

$glslangDir = Join-Path $deps "glslang-$glslangVersion"
$glslangBin = Join-Path $glslangDir "bin"
if (-not (Test-Path (Join-Path $glslangBin "glslang.exe"))) {
    $zip = Join-Path $deps "glslang-$glslangVersion.zip"
    $url = "https://github.com/KhronosGroup/glslang/releases/download/$glslangVersion/glslang-$glslangVersion-windows-x86_64-release.zip"
    Invoke-WebRequest -Uri $url -OutFile $zip
    Expand-Archive -Path $zip -DestinationPath $glslangDir -Force
}
$validator = Join-Path $glslangBin "glslangValidator.exe"
if (-not (Test-Path $validator)) {
    $validator = Join-Path $glslangBin "glslang.exe"
}
if (-not (Test-Path $validator)) {
    throw "glslang validator not found under $glslangBin"
}
"GLSLANG_VALIDATOR=$validator" | Out-File -FilePath $env:GITHUB_ENV -Append -Encoding utf8

if ($Glfw) {
    $glfwDir = Join-Path $deps "glfw-$glfwVersion"
    $glfwRoot = Join-Path $glfwDir "glfw-$glfwVersion.bin.WIN64"
    if (-not (Test-Path (Join-Path $glfwRoot "include/GLFW/glfw3.h"))) {
        $zip = Join-Path $deps "glfw-$glfwVersion.zip"
        $url = "https://github.com/glfw/glfw/releases/download/$glfwVersion/glfw-$glfwVersion.bin.WIN64.zip"
        Invoke-WebRequest -Uri $url -OutFile $zip
        Expand-Archive -Path $zip -DestinationPath $glfwDir -Force
    }
    $prefix = Join-Path $deps "glfw-prefix"
    $includeDir = Join-Path $prefix "include"
    $libDir = Join-Path $prefix "lib"
    New-Item -ItemType Directory -Force -Path $includeDir, $libDir | Out-Null
    Copy-Item -Recurse -Force (Join-Path $glfwRoot "include/*") $includeDir
    Copy-Item -Force (Join-Path $glfwRoot "lib-vc2022/glfw3.lib") $libDir
    "GLFW_PREFIX=$prefix" | Out-File -FilePath $env:GITHUB_ENV -Append -Encoding utf8
}
