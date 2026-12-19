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

# Expand from the same entry point used in the modular build. Preserve
# conditional includes so diagnostics are compiled only in the diagnostic EXE.
$header = "#pragma once" + $lf + "// GENERATED from src by scripts/create_main.bat" + $lf +
    (Expand-File (Join-Path $sourceRoot 'resident/hosts.h') $true)
$cpp = '#include "main.h"' + $lf +
    '// GENERATED from src by scripts/create_main.bat' + $lf +
    (Expand-File (Join-Path $sourceRoot 'launcher/launcher.cpp') $false)
Compare-Or-Write 'main.h' $header
Compare-Or-Write 'main.cpp' $cpp
