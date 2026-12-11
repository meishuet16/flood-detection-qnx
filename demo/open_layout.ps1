# Opens the 3-terminal demo layout as one maximized Windows Terminal window:
#   left: Dashboard | top right: Internal Logs (QNX) | bottom right: Experiment Runner (QNX)
#   powershell -ExecutionPolicy Bypass -File demo\open_layout.ps1 [-Ip 192.168.56.101]
# -Queue <dir> is used by screen_record.py to drive the runner pane.
param([string]$Ip = '192.168.56.101', [string]$Queue = '')
$repo = Split-Path -Parent $PSScriptRoot
$py = (Get-Command python).Source
$q = if ($Queue) { " -Queue `"$Queue`"" } else { '' }
$wtArgs = @(
    "-w flooddemo -M new-tab --title Dashboard --suppressApplicationTitle -d `"$repo`" `"$py`" -u host/dashboard.py --bind=0.0.0.0 --port=5005 --silence-timeout=3",
    "split-pane -V -s 0.5 --title `"Internal Logs`" --suppressApplicationTitle ssh -t -o MACs=hmac-sha2-256 root@$Ip `"sh /tmp/flood-demo/follow_logs.sh`"",
    "split-pane -H -s 0.42 --title `"Experiment Runner`" --suppressApplicationTitle -d `"$repo`" powershell -NoLogo -ExecutionPolicy Bypass -File demo\runner_pane.ps1 -Ip $Ip$q"
) -join ' ; '
Start-Process wt.exe -ArgumentList $wtArgs
