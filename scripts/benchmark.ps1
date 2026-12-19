[CmdletBinding(DefaultParameterSetName='Live')]
param(
    [Parameter(ParameterSetName='Live')][int]$ProcessId,
    [Parameter(Mandatory,ParameterSetName='Fixture')][string]$Fixture,
    [ValidateRange(1,600)][int]$Seconds=10
)
$ErrorActionPreference='Stop'
if ($Fixture) {
    $child=Start-Process -FilePath $Fixture -ArgumentList 'benchmark-loop' -NoNewWindow -PassThru
    $ProcessId=$child.Id
}
try {
    if (!$ProcessId) {
        $apps=@(Get-Process -Name MosaicTaskbar,MosaicTaskbarDiagnos -ErrorAction SilentlyContinue)
        if ($apps.Count -ne 1) {throw 'Specify -ProcessId for one running instance.'}
        $ProcessId=$apps[0].Id
    }
    $p=Get-Process -Id $ProcessId
    $cpu=$p.TotalProcessorTime
    $watch=[Diagnostics.Stopwatch]::StartNew()
    $gpu=@()
    $peakPrivate=0
    $peakResident=0
    for ($i=0;$i -lt $Seconds;$i++) {
        Start-Sleep -Seconds 1
        $p.Refresh()
        if ($p.HasExited) {throw "Process exited during sample ($($p.ExitCode))"}
        $peakPrivate=[Math]::Max([long]$peakPrivate,$p.PrivateMemorySize64)
        $peakResident=[Math]::Max([long]$peakResident,$p.WorkingSet64)
        try {
            $engines=Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine -OperationTimeoutSec 2 -ErrorAction Stop |
                Where-Object { $_.Name -like "pid_${ProcessId}_*" -and $null -ne $_.UtilizationPercentage }
            if ($engines) { $gpu+=($engines | Measure-Object UtilizationPercentage -Sum).Sum }
        } catch { } # Remote sessions and software adapters may lack GPU counters.
    }
    $p.Refresh()
    $delta=($p.TotalProcessorTime-$cpu).TotalSeconds
    $elapsed=$watch.Elapsed.TotalSeconds
    [pscustomobject]@{
        ProcessId=$ProcessId
        ElapsedSeconds=[math]::Round($elapsed,3)
        CpuPercent=[math]::Round(100*$delta/$elapsed/[Environment]::ProcessorCount,3)
        PeakPrivateMiB=[math]::Round($peakPrivate/1MB,2)
        PeakWorkingSetMiB=[math]::Round($peakResident/1MB,2)
        GpuSamples=$gpu.Count
        MeanGpuEngineSumPercent=if ($gpu.Count) {[math]::Round(($gpu|Measure-Object -Average).Average,2)} else {$null}
    } | ConvertTo-Json -Compress
} finally {
    if ($Fixture -and !$child.HasExited) { $child.Kill(); $child.WaitForExit() }
}
