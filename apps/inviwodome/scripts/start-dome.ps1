<#
.SYNOPSIS
Starts an Inviwo controller and local inviwo-dome clients.
.EXAMPLE
.\start-dome.ps1 -BinDir C:\build\bin\Debug -Wait
.EXAMPLE
.\start-dome.ps1 -BinDir C:\build\bin\Debug -Config .\cluster.json -Clients 3
.DESCRIPTION
Node 0 is the controller. Clients use node IDs 1 through Clients. If Clients is
omitted, it is inferred from the configuration. Use loopback node addresses for
local testing. With -Wait, closing the controller also stops the clients.
Without -Wait, the processes are returned and left running.
#>
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory)]
    [string]$BinDir,

    [string]$Config = (Join-Path $PSScriptRoot 'control_and_fisheye.json'),

    [ValidateRange(0, 1023)]
    [int]$Clients,

    [string]$LogDir,

    [switch]$Wait
)

$ErrorActionPreference = 'Stop'
$configPath = (Get-Item -LiteralPath $Config).FullName
if (-not (Test-Path -LiteralPath $configPath -PathType Leaf)) {
    throw "Configuration is not a file: $configPath"
}
$cluster = Get-Content -LiteralPath $configPath -Raw | ConvertFrom-Json
if (-not $cluster.nodes -or @($cluster.nodes).Count -lt 1) {
    throw 'Configuration must contain at least one node.'
}
$expectedClients = @($cluster.nodes).Count - 1
if (-not $PSBoundParameters.ContainsKey('Clients')) {
    $Clients = $expectedClients
}
if ($Clients -ne $expectedClients) {
    throw "Configuration contains $expectedClients client nodes, but -Clients is $Clients."
}

$binPath = (Get-Item -LiteralPath $BinDir).FullName
$controllerExe = Join-Path $binPath 'inviwo.exe'
$domeExe = Join-Path $binPath 'inviwo-dome.exe'
$executables = @($controllerExe)
if ($Clients -gt 0) {
    $executables += $domeExe
}
foreach ($exe in $executables) {
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
        throw "Executable not found: $exe"
    }
}
if (-not $PSCmdlet.ShouldProcess("$configPath ($Clients clients)", 'Start dome cluster')) {
    return
}

$launch = @{ WorkingDirectory = $binPath; PassThru = $true }
if ($LogDir) {
    $logPath = (New-Item -ItemType Directory -Path $LogDir -Force).FullName
    $launch.RedirectStandardOutput = Join-Path $logPath 'controller.out.log'
    $launch.RedirectStandardError = Join-Path $logPath 'controller.err.log'
    Write-Host "Logs: $logPath"
}
$processes = [System.Collections.Generic.List[System.Diagnostics.Process]]::new()
$started = $false
try {
    $controller = Start-Process -FilePath $controllerExe @launch `
        -ArgumentList "--config `"$configPath`" --logconsole"
    $processes.Add($controller)
    Write-Host "Controller (node 0): PID $($controller.Id)"
    for ($node = 1; $node -le $Clients; ++$node) {
        if ($LogDir) {
            $launch.RedirectStandardOutput = Join-Path $logPath "client-$node.out.log"
            $launch.RedirectStandardError = Join-Path $logPath "client-$node.err.log"
        }
        $client = Start-Process -FilePath $domeExe @launch `
            -ArgumentList "--config `"$configPath`" --local $node --client"
        $processes.Add($client)
        Write-Host "Client (node $node): PID $($client.Id)"
    }

    Start-Sleep -Seconds 2
    foreach ($process in $processes) {
        if ($process.HasExited) {
            throw "Process $($process.Id) exited during startup with code $($process.ExitCode)."
        }
    }
    $started = $true
    if ($Wait) {
        Write-Host 'Close the controller or press Ctrl+C to stop the cluster.'
        while (-not $controller.HasExited) {
            foreach ($client in $processes | Select-Object -Skip 1) {
                if ($client.HasExited) {
                    throw "Client $($client.Id) exited with code $($client.ExitCode)."
                }
            }
            Start-Sleep -Milliseconds 250
        }
        if ($controller.ExitCode -ne 0) {
            throw "Controller exited with code $($controller.ExitCode)."
        }
    } else {
        $processes.ToArray()
    }
} finally {
    if ($Wait -or -not $started) {
        foreach ($process in $processes) {
            if (-not $process.HasExited) {
                Stop-Process -Id $process.Id
            }
        }
    }
}
