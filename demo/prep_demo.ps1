# One-click demo preparation. Run it again after EVERY Windows or VM restart:
# it starts the VM, re-detects its IP, rebuilds and re-stages (safe to repeat).
#
#   powershell -ExecutionPolicy Bypass -File demo\prep_demo.ps1
#
# It: starts the VM headless, finds its host-only IP, builds `make all` with the
# private demo tokens, copies binaries + LF scripts + token env to the VM, then
# opens the Dashboard window and a QNX ssh window (use -NoWindows to skip).
param(
    [string]$VmName   = 'vbox-qnx800-x86_64',   # demo laptop VM is 'floodqnx'
    [string]$VmIp     = '',                      # auto-detected when empty
    [string]$QnxSdp   = "$env:USERPROFILE\qnx800",
    [string]$TokenDir = '',                      # folder holding p3-demo-tokens.local.ps1/.env
    [switch]$NoWindows
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$vbox = 'C:\Program Files\Oracle\VirtualBox\VBoxManage.exe'
$ssh  = @('-o', 'BatchMode=yes', '-o', 'MACs=hmac-sha2-256', '-o', 'ConnectTimeout=5')

# --- private demo tokens (never committed) ---------------------------------
$candidates = @($TokenDir, "$env:LOCALAPPDATA\P3FloodDemo", "$env:USERPROFILE\Downloads") | Where-Object { $_ }
$tokDir = $candidates | Where-Object { Test-Path (Join-Path $_ 'p3-demo-tokens.local.ps1') } | Select-Object -First 1
if (-not $tokDir) { throw "p3-demo-tokens.local.ps1/.env not found in: $($candidates -join ', '). Pass -TokenDir." }
Write-Host "Tokens: $tokDir (values not printed)"

# --- 1. VM ---------------------------------------------------------------------
Write-Host "[1/5] Starting VM $VmName (headless)..."
if (-not ((& $vbox list runningvms) -match [regex]::Escape($VmName))) {
    & $vbox startvm $VmName --type headless | Out-Null
}
function Test-Ssh($ip) { Test-NetConnection $ip -Port 22 -InformationLevel Quiet -WarningAction SilentlyContinue }
$try = @()
if ($VmIp) { $try += $VmIp }
$try += '192.168.56.101', '192.168.56.10', '192.168.56.102'
$ip = $null
for ($i = 0; $i -lt 40 -and -not $ip; $i++) {
    $arp = arp -a | Select-String '192\.168\.56\.(\d+)\s+[0-9a-f-]{17}\s+dynamic' |
           ForEach-Object { '192.168.56.' + $_.Matches[0].Groups[1].Value }
    foreach ($c in ($try + $arp | Select-Object -Unique)) { if (Test-Ssh $c) { $ip = $c; break } }
    if (-not $ip) { Start-Sleep 3 }
}
if (-not $ip) { throw 'VM did not answer on port 22. Check VirtualBox Manager.' }
Write-Host "      VM IP = $ip"

# --- 2. build --------------------------------------------------------------------
Write-Host '[2/5] Building (make -B all)...'
Set-Location $repo
. (Join-Path $tokDir 'p3-demo-tokens.local.ps1')
cmd.exe /d /c "call `"$QnxSdp\qnxsdp-env.bat`" >nul && make -B --silent all"
if ($LASTEXITCODE -ne 0) { throw 'make all failed' }

# --- 3. LF staging ---------------------------------------------------------------
Write-Host '[3/5] Converting scripts to LF...'
$st = Join-Path $env:TEMP 'flood-stage'
Remove-Item -Recurse -Force $st -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$st\scripts" | Out-Null
function Write-Lf($from, $to) {
    $s = [IO.File]::ReadAllText($from).Replace("`r`n", "`n")
    [IO.File]::WriteAllText($to, $s, [Text.Encoding]::ASCII)
}
Get-ChildItem "$repo\scripts\*.sh" | ForEach-Object { Write-Lf $_.FullName "$st\scripts\$($_.Name)" }
foreach ($f in 'demo.sh', 'campaign.sh', 'trace_capture.sh') { Write-Lf "$repo\demo\$f" "$st\$f" }
Write-Lf (Join-Path $tokDir 'p3-demo-tokens.local.env') "$st\tokens.env"

# --- 4. copy to VM ---------------------------------------------------------------
Write-Host '[4/5] Copying to VM...'
# Old demo.sh runs are cleared (the VM /tmp disk is only ~63 MB); formal/ and wide_traces/ are kept.
ssh @ssh root@$ip 'rm -rf /tmp/flood-demo/logs; mkdir -p /tmp/flood-demo/build/common-v1 /tmp/flood-demo/scripts /tmp/flood-demo/logs'
scp @ssh "$repo\build\common-v1\sensor_node" "$repo\build\common-v1\ipc_security_broker" "$repo\build\common-v1\telemetry_genai_client" "root@${ip}:/tmp/flood-demo/build/common-v1/"
scp @ssh "$st\scripts\*" "root@${ip}:/tmp/flood-demo/scripts/"
scp @ssh "$st\demo.sh" "$st\campaign.sh" "$st\trace_capture.sh" "root@${ip}:/tmp/flood-demo/"
scp @ssh "$st\tokens.env" "root@${ip}:/tmp/p3-demo-tokens.local.env"
ssh @ssh root@$ip 'chmod +x /tmp/flood-demo/build/common-v1/*; chmod 600 /tmp/p3-demo-tokens.local.env'
Remove-Item "$st\tokens.env"

# --- 5. check + windows ----------------------------------------------------------
Write-Host '[5/5] VM check:'
ssh @ssh root@$ip 'uname -a; pidin info | head -4; df -h /tmp | tail -1'
if (-not $NoWindows) {
    Start-Process powershell -ArgumentList '-NoExit', '-Command',
        "Set-Location '$repo'; `$Host.UI.RawUI.WindowTitle='Dashboard'; python host/dashboard.py --bind=0.0.0.0 --port=5005 --silence-timeout=3"
    Start-Process powershell -ArgumentList '-NoExit', '-Command',
        "`$Host.UI.RawUI.WindowTitle='QNX'; ssh -o MACs=hmac-sha2-256 root@$ip"
}
Write-Host "`nREADY. VM = root@$ip."
if (-not $NoWindows) { Write-Host 'Dashboard + QNX windows opened (put QNX left, Dashboard right).' }
Write-Host "First command in the QNX window:  sh /tmp/flood-demo/demo.sh resolution flash 5"
