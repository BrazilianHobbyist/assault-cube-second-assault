param(
    [string]$Map = "ac_desert3",
    [int]$Frames = 300,
    [string]$Tag = "baseline",
    [string]$Out = "logs/bench_latest.json",
    [int]$Bots = 0,
    [string]$Exec = "",
    [string]$ExtraArgs = ""
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $RepoRoot
try {
    $exe = Join-Path $RepoRoot "bin_win64\ac_client.exe"
    if (-not (Test-Path $exe)) {
        throw "Client binary not found at $exe. Build first with cmake --build --preset x64-relwithdebinfo."
    }

    $outDir = Split-Path -Parent $Out
    if ($outDir -and -not (Test-Path $outDir)) {
        New-Item -ItemType Directory -Path $outDir -Force | Out-Null
    }
    if (Test-Path $Out) { Remove-Item $Out -Force }

    $argList = @(
        "--loadmap=$Map",
        "--benchframes=$Frames",
        "--benchtag=$Tag",
        "--benchout=$Out",
        "-v0"
    )
    if ($Bots -gt 0) {
        $argList += "--benchbots=$Bots"
    }
    if ($Exec -and $Exec.Trim().Length -gt 0) {
        $argList += ('"-e' + $Exec + '"')
    }
    if ($ExtraArgs -and $ExtraArgs.Trim().Length -gt 0) {
        $argList += $ExtraArgs
    }

    Write-Host "Running benchmark: $exe $($argList -join ' ')"
    $proc = Start-Process -FilePath $exe -ArgumentList ($argList -join ' ') -WorkingDirectory $RepoRoot -PassThru -Wait
    if ($proc.ExitCode -ne 0) {
        throw "ac_client.exe exited with code $($proc.ExitCode)"
    }

    if (-not (Test-Path $Out)) {
        throw "Benchmark completed but report was not created at $Out"
    }

    if ($Out.ToLower().EndsWith(".json")) {
        $data = Get-Content $Out -Raw | ConvertFrom-Json
        Write-Host ""
        Write-Host "=== BENCHMARK SUMMARY ($($data.tag)) ===" -ForegroundColor Cyan
        Write-Host ("Map: {0} | Resolution: {1}x{2} | Frames: {3}" -f $data.map, $data.width, $data.height, $data.summary.frames)
        Write-Host ("GPU: {0} | PersistentRingVBO: {1} | PostFX: {2} | glTF: {3}" -f $data.gl_renderer, $data.settings.persistent_vbo_active, $data.settings.postfx_active, $data.settings.gltfviewmodels)
        Write-Host ("Avg FPS: {0:N1} | 1% Low: {1:N1} | Avg: {2:N3} ms | P99: {3:N3} ms | Max: {4:N3} ms" -f $data.summary.avg_fps, $data.summary.low1_fps, $data.summary.avg_ms, $data.summary.p99_ms, $data.summary.max_ms)
        Write-Host ("Stages (ms): world={0:N3} render={1:N3} [wld={2:N3} mdl={3:N3} fx={4:N3} pfx={5:N3} hud={6:N3}] swap={7:N3}" -f `
            $data.stages_ms.world, $data.stages_ms.render, $data.stages_ms.r_world, $data.stages_ms.r_models, `
            $data.stages_ms.r_water_fx, $data.stages_ms.r_postfx, $data.stages_ms.r_hud, $data.stages_ms.swap)
    } else {
        Get-Content $Out
    }
}
finally {
    Pop-Location
}
