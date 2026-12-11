# Pull the demo run logs from the VM and produce the latency table + box plots.
#   powershell -ExecutionPolicy Bypass -File demo\analyze_demo.ps1 [-VmIp 192.168.56.101]
param([string]$VmIp = '192.168.56.101')
$repo = Split-Path -Parent $PSScriptRoot
$out  = Join-Path $repo 'logs\demo_session'          # git-ignored
$ssh  = @('-o', 'BatchMode=yes', '-o', 'MACs=hmac-sha2-256')
Remove-Item -Recurse -Force $out -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$out\runs" | Out-Null
scp @ssh -r "root@${VmIp}:/tmp/flood-demo/logs/*" "$out\runs\" | Out-Null
$runs = @((Get-ChildItem "$out\runs" -Directory | Where-Object Name -match 'cpa_controlled|flood_rise').FullName)
if ($runs.Count -eq 0) { Write-Host 'No cpa_controlled / flood_rise runs on the VM yet - run them with demo.sh first.'; exit 1 }
python "$repo\host\analyze.py" $runs --output "$out\analysis"
Get-ChildItem "$out\analysis\*.png" | ForEach-Object { Start-Process $_.FullName }
Write-Host "`nRuns + .kev traces: $out\runs   (formal results: demo\results\)"
