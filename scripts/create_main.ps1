[CmdletBinding()]
param([switch]$Check)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$sourceRoot = Join-Path $root 'src'
$prefix = [IO.Path]::GetFullPath($sourceRoot) + [IO.Path]::DirectorySeparatorChar
$utf8 = New-Object System.Text.UTF8Encoding($false)
$seenHeaders = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
$lf = [string][char]10
$crlf = [string][char]13 + $lf

function Expand-File([string]$File, [bool]$Header) {
    $absolute = [IO.Path]::GetFullPath($File)
    if (-not $absolute.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Include outside src: $absolute"
    }
    if ($Header -and -not $seenHeaders.Add($absolute)) { return '' }
    $output = New-Object 'System.Collections.Generic.List[string]'
    foreach ($line in [IO.File]::ReadAllLines($absolute)) {
        if ($line -match '^\s*#include\s+"([^"]+)"\s*$') {
            $relative = $Matches[1]
            $next = [IO.Path]::GetFullPath([IO.Path]::Combine([IO.Path]::GetDirectoryName($absolute), $relative))
            if ($relative.EndsWith('.h', [StringComparison]::OrdinalIgnoreCase)) {
                if ($Header) { $output.Add((Expand-File $next $true)) }
            } else {
                $output.Add((Expand-File $next $false))
            }
            continue
        }
        if ($line -match '^\s*#pragma\s+once\s*$') { continue }
        $output.Add($line)
    }
    return [string]::Join($lf, $output)
}

function Compare-Or-Write([string]$Name, [string]$Value) {
    $path = Join-Path $root $Name
    $normalized = $Value.Replace($crlf, $lf).TrimEnd([char]10) + $lf
    if ($Check) {
        if (-not (Test-Path -LiteralPath $path)) { throw "Missing generated file: $Name" }
        $current = [IO.File]::ReadAllText($path).Replace($crlf, $lf)
        if ($current -cne $normalized) { throw "Generated file out of date: $Name. Run scripts/create_main.bat." }
        Write-Output "Verified $Name"
    } else {
        [IO.File]::WriteAllText($path, $normalized.Replace($lf, $crlf), $utf8)
        Write-Output "Generated $Name"
    }
}

# The generated header has an explicit, deterministic module order.
$headers = @(
    'ui/shared/identity.h',
    'interface/text.h',
    'launcher/arguments.h',
    'diagnostics/diagnostics.h',
    'diagnostics/async_log.h',
    'ui/watcher/layout_policy.h',
    'ui/watcher/weather_state.h',
    'ui/shared/display.h',
    'ui/shared/native_peer.h',
    'ui/watcher/discovery.h',
    'ui/watcher/gap_overlay.h',
    'unload/cleanup_request.h',
    'unload/cleanup_runtime.h'
)
$headerBody = [string]::Join($lf, @($headers | ForEach-Object { Expand-File (Join-Path $sourceRoot $_) $true }))
$header = "#pragma once" + $lf + "// GENERATED from src by scripts/create_main.bat; do not edit manually." + $lf + $headerBody
$launcher = Expand-File (Join-Path $sourceRoot 'launcher/launcher.cpp') $false
$xaml = Expand-File (Join-Path $sourceRoot 'ui/xaml/weather_xaml.cpp') $false
$unload = Expand-File (Join-Path $sourceRoot 'unload/unload_xaml.cpp') $false
$cpp = '#include "main.h"' + $lf +
    '// GENERATED from src by scripts/create_main.bat; do not edit manually.' + $lf +
    '#if (defined(WEATHER_BUILD_LAUNCHER) + defined(WEATHER_BUILD_DLL) + defined(WEATHER_BUILD_UNLOAD)) != 1' + $lf +
    '#error Select exactly one Weather_Start entry point' + $lf +
    '#elif defined(WEATHER_BUILD_LAUNCHER)' + $lf + $launcher + $lf +
    '#elif defined(WEATHER_BUILD_DLL)' + $lf + $xaml + $lf +
    '#elif defined(WEATHER_BUILD_UNLOAD)' + $lf + $unload + $lf + '#endif' + $lf
Compare-Or-Write 'main.h' $header
Compare-Or-Write 'main.cpp' $cpp
