# "Experiment Runner" pane of the 3-terminal demo layout (opened by open_layout.ps1).
# Live mode (no -Queue): an interactive ssh shell on the QNX VM.
# Recording mode (-Queue <dir>): runs each command that screen_record.py drops
# into <dir>\next.txt, typing it out first, then signals <dir>\done.txt.
param([string]$Ip = '192.168.56.101', [string]$Queue = '')
$Host.UI.RawUI.WindowTitle = 'Experiment Runner'
$ssh = @('-o', 'MACs=hmac-sha2-256', "root@$Ip")
if ($Queue) {
    Write-Host "Experiment Runner - QNX VM root@$Ip" -ForegroundColor Cyan
    while ($true) {
        $f = Join-Path $Queue 'next.txt'
        if (Test-Path $f) {
            $cmd = (Get-Content $f -Raw).Trim(); Remove-Item $f
            if ($cmd -eq 'exit') { break }
            Clear-Host
            Write-Host -NoNewline "root@qnx-vm:~# " -ForegroundColor Green
            foreach ($c in $cmd.ToCharArray()) { Write-Host -NoNewline $c; Start-Sleep -Milliseconds 30 }
            Write-Host ''
            ssh -t @ssh $cmd
            New-Item (Join-Path $Queue 'done.txt') -ItemType File -Force | Out-Null
        }
        Start-Sleep -Milliseconds 150
    }
    Clear-Host
}
Write-Host "Experiment Runner - interactive shell on the QNX VM. Example:" -ForegroundColor Cyan
Write-Host "  sh /tmp/flood-demo/demo.sh resolution flash 5" -ForegroundColor Cyan
ssh @ssh
