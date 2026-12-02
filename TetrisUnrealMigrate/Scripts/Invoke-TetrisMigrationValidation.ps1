[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('Build', 'Test')]
    [string] $Mode
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).ProviderPath
$projectName = 'TetrisUnrealMigrate'
$revision = 'r2'
$validationRoot = Join-Path $projectRoot "Saved/GEMS/$revision"
$manifestPath = Join-Path $validationRoot 'candidate.json'
$uatPath = 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat'

function Quote-ProcessArgument([string] $Value) {
    if ($Value -match '["\r\n]') {
        throw "Unsupported character in process argument: $Value"
    }
    return '"' + $Value + '"'
}

function Invoke-CheckedProcess {
    param(
        [string] $Executable,
        [string] $ArgumentLine,
        [string] $WorkingDirectory,
        [int] $TimeoutSeconds,
        [string] $StandardOutput,
        [string] $StandardError
    )

    $startInfo = [System.Diagnostics.ProcessStartInfo]::new($Executable, $ArgumentLine)
    $startInfo.WorkingDirectory = $WorkingDirectory
    $startInfo.UseShellExecute = $false
    $startInfo.CreateNoWindow = $true
    $startInfo.WindowStyle = [System.Diagnostics.ProcessWindowStyle]::Hidden
    $startInfo.RedirectStandardOutput = $true
    $startInfo.RedirectStandardError = $true
    $process = [System.Diagnostics.Process]::new()
    $process.StartInfo = $startInfo
    $stdoutStream = $null
    $stderrStream = $null
    try {
        $stdoutStream = [System.IO.File]::Open($StandardOutput, 'Create', 'Write', 'Read')
        $stderrStream = [System.IO.File]::Open($StandardError, 'Create', 'Write', 'Read')
        if (!$process.Start()) {
            throw "Could not start $Executable."
        }

        # Start owns the process handle used by WaitForExit and ExitCode. Drain both pipes concurrently.
        $logCopies = [System.Threading.Tasks.Task[]] @(
            $process.StandardOutput.BaseStream.CopyToAsync($stdoutStream),
            $process.StandardError.BaseStream.CopyToAsync($stderrStream)
        )
        if (!$process.WaitForExit($TimeoutSeconds * 1000)) {
            & (Join-Path $env:SystemRoot 'System32/taskkill.exe') /PID $process.Id /T /F | Out-Null
            $null = $process.WaitForExit(5000)
            throw "Process timed out after $TimeoutSeconds seconds. Logs: $StandardOutput and $StandardError"
        }
        $exitCode = $process.ExitCode
        if (![System.Threading.Tasks.Task]::WaitAll($logCopies, 5000)) {
            throw "Timed out draining process logs after exit code ${exitCode}. Logs: $StandardOutput and $StandardError"
        }
    }
    finally {
        $process.Dispose()
        if ($stdoutStream) {
            $stdoutStream.Dispose()
        }
        if ($stderrStream) {
            $stderrStream.Dispose()
        }
    }
    if ($exitCode -ne 0) {
        Get-Content -LiteralPath $StandardOutput -Tail 45 | Out-Host
        Get-Content -LiteralPath $StandardError -Tail 20 | Out-Host
        throw "Process exited with code ${exitCode}. Logs: $StandardOutput and $StandardError"
    }
}

function Get-Sha256Digest([string] $FilePath) {
    $sha256 = [System.Security.Cryptography.SHA256]::Create()
    try {
        $stream = [System.IO.File]::OpenRead($FilePath)
        try {
            $digest = $sha256.ComputeHash($stream)
            return [System.BitConverter]::ToString($digest).Replace('-', '').ToLowerInvariant()
        }
        finally {
            $stream.Dispose()
        }
    }
    finally {
        $sha256.Dispose()
    }
}

function Get-CandidateRecord([string] $ArchiveRoot) {
    $resolvedArchive = (Resolve-Path -LiteralPath $ArchiveRoot).ProviderPath
    $prefix = $resolvedArchive.TrimEnd('\') + '\'
    $exeNames = @("$projectName.exe", "$projectName-Win64-Development.exe")
    $binaries = @(Get-ChildItem -LiteralPath $resolvedArchive -File -Recurse -Filter '*.exe' |
        Where-Object { $_.Name -in $exeNames -and $_.DirectoryName -match '[\\/]Binaries[\\/]Win64$' })
    if ($binaries.Count -ne 1) {
        throw "Expected one packaged Win64 game binary under $resolvedArchive. Found $($binaries.Count)."
    }

    $packagedProjectRoot = $binaries[0].Directory.Parent.Parent.FullName
    $pakRoot = Join-Path $packagedProjectRoot 'Content/Paks'
    $payloads = @(Get-ChildItem -LiteralPath $pakRoot -File -Recurse |
        Where-Object { $_.Extension -in '.pak', '.utoc', '.ucas' } | Sort-Object FullName)
    if ($payloads.Count -eq 0) {
        throw "Cooked payload is missing from $pakRoot."
    }

    $files = @($binaries[0]) + $payloads
    $fingerprints = @(foreach ($file in $files) {
        [ordered]@{
            path = $file.FullName.Substring($prefix.Length).Replace('\', '/')
            sha256 = Get-Sha256Digest $file.FullName
        }
    })
    return [ordered]@{
        executable = $fingerprints[0]
        payloads = @($fingerprints | Select-Object -Skip 1)
    }
}

if ($Mode -eq 'Build') {
    if (!(Test-Path -LiteralPath $uatPath -PathType Leaf)) {
        throw "The approved Unreal AutomationTool runner is missing: $uatPath"
    }
    $uproject = (Resolve-Path -LiteralPath (Join-Path $projectRoot "$projectName.uproject")).ProviderPath
    $buildRoot = Join-Path $validationRoot ("build-" + [Guid]::NewGuid().ToString('N'))
    $archiveRoot = Join-Path $buildRoot 'Archive'
    New-Item -ItemType Directory -Path $archiveRoot -Force | Out-Null
    $uatArguments = @(
        'BuildCookRun', "-project=$uproject", "-target=$projectName", '-platform=Win64', '-clientconfig=Development',
        '-unattended', '-utf8output', '-nop4', '-map=/Game/Tetris/Maps/TetrisGame',
        '-build', '-cook', '-stage', '-package', '-pak', '-archive', "-archivedirectory=$archiveRoot"
    )
    $batchCommand = (@($uatPath) + $uatArguments | ForEach-Object {
        if ($_ -match '[%!^]') { throw "Unsupported batch metacharacter in argument: $_" }
        Quote-ProcessArgument $_
    }) -join ' '
    $uatStdout = Join-Path $buildRoot 'uat.stdout.log'
    $uatStderr = Join-Path $buildRoot 'uat.stderr.log'
    Write-Output "Build command: $batchCommand"
    Invoke-CheckedProcess -Executable $env:ComSpec -ArgumentLine ('/d /s /c "' + $batchCommand + '"') `
        -WorkingDirectory $projectRoot -TimeoutSeconds 3600 -StandardOutput $uatStdout -StandardError $uatStderr

    $candidate = Get-CandidateRecord $archiveRoot
    $manifest = [ordered]@{
        schema = 1
        revision = $revision
        configuration = 'Win64 Development'
        archive_root = $archiveRoot
        executable = $candidate.executable
        payloads = $candidate.payloads
        build_command = $batchCommand
        build_exit_code = 0
    }
    $manifestJson = ConvertTo-Json -InputObject $manifest -Depth 6
    $temporaryManifest = Join-Path $buildRoot 'candidate.json'
    [System.IO.File]::WriteAllText($temporaryManifest, $manifestJson, [System.Text.UTF8Encoding]::new($false))
    if (Test-Path -LiteralPath $manifestPath) {
        [System.IO.File]::Replace($temporaryManifest, $manifestPath, [NullString]::Value)
    }
    else {
        [System.IO.File]::Move($temporaryManifest, $manifestPath)
    }
    Write-Output (ConvertTo-Json -InputObject $manifest -Depth 6 -Compress)
    exit 0
}

$manifest = Get-Content -Raw -LiteralPath $manifestPath | ConvertFrom-Json
if ($manifest.schema -ne 1 -or $manifest.revision -ne $revision -or
    $manifest.configuration -ne 'Win64 Development' -or $manifest.build_exit_code -ne 0) {
    throw "The manifest does not identify a successful $revision Win64 Development build."
}
$archiveRoot = (Resolve-Path -LiteralPath $manifest.archive_root).ProviderPath
$validationPrefix = (Resolve-Path -LiteralPath $validationRoot).ProviderPath.TrimEnd('\') + '\'
if (!$archiveRoot.StartsWith($validationPrefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw "The archive is outside the approved candidate directory: $archiveRoot"
}
$current = Get-CandidateRecord $archiveRoot
$expectedFiles = @($manifest.executable) + @($manifest.payloads)
$currentFiles = @($current.executable) + @($current.payloads)
if ($expectedFiles.Count -ne $currentFiles.Count) {
    throw 'The archived candidate has a different set of files than the manifest.'
}
for ($index = 0; $index -lt $expectedFiles.Count; $index++) {
    if ($currentFiles[$index].path -cne $expectedFiles[$index].path -or
        $currentFiles[$index].sha256 -cne $expectedFiles[$index].sha256) {
        throw "Archived candidate differs from the manifest at $($expectedFiles[$index].path)."
    }
}

$runRoot = Join-Path $validationRoot ("smoke-" + [Guid]::NewGuid().ToString('N'))
$userRoot = Join-Path $runRoot 'User'
New-Item -ItemType Directory -Path $userRoot -Force | Out-Null
$resultPath = Join-Path $runRoot 'assertions.txt'
$gameLog = Join-Path $runRoot 'game.log'
$gameExe = Join-Path $archiveRoot $current.executable.path
$gameArguments = @(
    '-TetrisFixture=Smoke', ('-TetrisResult=' + (Quote-ProcessArgument $resultPath)),
    ('-UserDir=' + (Quote-ProcessArgument $userRoot)), ('-abslog=' + (Quote-ProcessArgument $gameLog)),
    '-windowed', '-ResX=1280', '-ResY=720', '-ForceRes', '-unattended', '-nosound', '-nosplash'
)
Write-Output "Smoke command: `"$gameExe`" $($gameArguments -join ' ')"
$gameLaunchFailure = $null
try {
    Invoke-CheckedProcess -Executable $gameExe -ArgumentLine ($gameArguments -join ' ') `
        -WorkingDirectory (Split-Path -Parent $gameExe) -TimeoutSeconds 180 `
        -StandardOutput (Join-Path $runRoot 'game.stdout.log') -StandardError (Join-Path $runRoot 'game.stderr.log')
}
catch {
    $gameLaunchFailure = $_
}

if (Test-Path -LiteralPath $resultPath -PathType Leaf) {
    $lines = @(Get-Content -LiteralPath $resultPath)
    $lines | Write-Output
}
else {
    Get-Content -LiteralPath $gameLog -Tail 35 -ErrorAction SilentlyContinue | Out-Host
    if ($gameLaunchFailure) { throw $gameLaunchFailure }
    throw "The packaged game did not report assertions at $resultPath."
}
if ($gameLaunchFailure) { throw $gameLaunchFailure }

$required = @(
    'boot-map-mode-view', 'boot-resolution', 'enhanced-input-bindings', 'initial-presentation',
    'board-placement-drop', 'board-rotation-compaction-topout', 'two-complete-bags', 'hold-and-next',
    'repeat-cadence', 'gravity-soft-drop', 'gravity-speed-steps', 'pause-time-and-release', 'grounded-lock-resets',
    'scene-clear-flash-and-order', 'score-all-clear-sizes', 'isolated-save-reload', 'scene-top-out'
)
if ($lines.Count -eq 0 -or $lines[0] -cne 'TETRIS_SMOKE_V1') {
    throw 'The smoke result did not include the expected version header.'
}
foreach ($assertion in ($required + 'overall')) {
    $records = @($lines | Where-Object { $_.StartsWith("$assertion=", [StringComparison]::Ordinal) })
    if ($records.Count -ne 1 -or $records[0] -cne "$assertion=PASS") {
        throw "Missing, duplicate, or failed smoke assertion: $assertion"
    }
}
Write-Output "Packaged smoke passed with candidate $($current.executable.sha256). Evidence: $resultPath"
exit 0
