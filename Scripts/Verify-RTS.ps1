[CmdletBinding()]
param(
    [string] $EngineRoot = $env:UE_ENGINE_ROOT,
    [ValidateSet('Build', 'Test', 'All')]
    [string] $Stage = 'All',
    [ValidateRange(1, 120)]
    [int] $TestTimeoutMinutes = 10,
    [switch] $ProfileDestruction
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$projectFile = Join-Path $projectRoot 'Test.uproject'

if (-not $EngineRoot) {
    $launcherManifest = Join-Path $env:ProgramData 'Epic/UnrealEngineLauncher/LauncherInstalled.dat'
    if (Test-Path -LiteralPath $launcherManifest) {
        $installations = (Get-Content -LiteralPath $launcherManifest -Raw | ConvertFrom-Json).InstallationList
        $installation = $installations | Where-Object AppName -eq 'UE_5.8' | Select-Object -First 1
        if ($installation) { $EngineRoot = $installation.InstallLocation }
    }
}

if (-not $EngineRoot) {
    $EngineRoot = @(
        (Join-Path $env:USERPROFILE 'Epic Games/UE_5.8')
        (Join-Path $env:ProgramFiles 'Epic Games/UE_5.8')
    ) | Where-Object { Test-Path -LiteralPath (Join-Path $_ 'Engine/Build/Build.version') } | Select-Object -First 1
}

if (-not $EngineRoot) {
    throw 'Set -EngineRoot or UE_ENGINE_ROOT to the directory that contains Engine for UE 5.8.'
}

$version = Get-Content -LiteralPath (Join-Path $EngineRoot 'Engine/Build/Build.version') -Raw | ConvertFrom-Json
if ($version.MajorVersion -ne 5 -or $version.MinorVersion -ne 8) {
    throw "Expected UE 5.8. Found $($version.MajorVersion).$($version.MinorVersion).$($version.PatchVersion)."
}

$runName = '{0}-{1}' -f (Get-Date -Format 'yyyyMMdd-HHmmss'), ([guid]::NewGuid().ToString('N').Substring(0, 8))
$runDirectory = Join-Path $projectRoot "Saved/Verification/$runName"
New-Item -ItemType Directory -Path $runDirectory | Out-Null
Write-Host "Verification output: $runDirectory"

if ($Stage -in 'Build', 'All') {
    $build = Join-Path $EngineRoot 'Engine/Build/BatchFiles/Build.bat'
    $buildLog = Join-Path $runDirectory 'Build.log'
    $ubaRoot = Join-Path $projectRoot 'Saved/UnrealBuildAccelerator'
    $buildTemp = Join-Path $projectRoot 'Saved/BuildTemp'
    New-Item -ItemType Directory -Path $buildTemp -Force | Out-Null
    $previousTemp = $env:TMP
    try {
        $env:TMP = $buildTemp
        & $build TestEditor Win64 Development "-Project=$projectFile" -WaitMutex "-Log=$buildLog" "-UBARootDir=$ubaRoot" -NoUBA -NoUBALocal
        $buildExitCode = $LASTEXITCODE
    } finally {
        $env:TMP = $previousTemp
    }
    if ($buildExitCode -ne 0) { throw "Editor build failed ($buildExitCode). See $buildLog" }
}

if ($Stage -in 'Test', 'All') {
    $editor = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
    $reportDirectory = Join-Path $runDirectory 'Automation'
    $editorLog = Join-Path $runDirectory 'Editor.log'
    $testFilter = 'Project.RTS.'
    $renderArguments = @('-NullRHI')
    if ($ProfileDestruction) {
        $testFilter = 'Project.RTS.City.Destruction+Project.RTS.City.RoofReleaseUnderLoad'
        $tracePath = Join-Path $runDirectory 'Destruction.utrace'
        $renderArguments = @('-RenderOffScreen', '-trace=cpu,frame,gpu,bookmark', "-tracefile=`"$tracePath`"")
    }
    $arguments = @(
        "`"$projectFile`""
        '-unattended', '-nosplash', '-NoSound'
        "-ExecCmds=`"Automation RunTests $testFilter`""
        '-TestExit="Automation Test Queue Empty"'
        "-ReportExportPath=`"$reportDirectory`""
        "-abslog=`"$editorLog`""
    ) + $renderArguments
    $process = Start-Process -FilePath $editor -ArgumentList $arguments -PassThru -WindowStyle Hidden
    if (-not $process.WaitForExit($TestTimeoutMinutes * 60000)) {
        if (-not $process.HasExited) { $process.Kill() }
        throw "Automation timed out after $TestTimeoutMinutes minutes. See $editorLog"
    }

    $reportPath = Join-Path $reportDirectory 'index.json'
    if ($process.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $reportPath)) {
        throw "Automation did not produce a successful report (exit $($process.ExitCode)). See $editorLog"
    }

    $report = Get-Content -LiteralPath $reportPath -Raw | ConvertFrom-Json
    $passed = $report.succeeded + $report.succeededWithWarnings
    if ($passed -lt 1 -or $report.failed -gt 0 -or $report.notRun -gt 0 -or $report.inProcess -gt 0) {
        throw "Automation failed, did not finish, or discovered no tests. See $reportPath"
    }
    Write-Host "Passed RTS tests: $passed. Report: $reportPath"
    if ($ProfileDestruction) {
        if (-not (Test-Path -LiteralPath $tracePath)) { throw "Missing Unreal Insights trace at $tracePath" }
        Write-Host "Unreal Insights trace: $tracePath"
    }
}
