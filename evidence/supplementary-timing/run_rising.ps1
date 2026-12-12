$ErrorActionPreference='Stop'
$ev='C:\Users\SCSM11\Documents\ChatGPT\Ubiquitous Computing\final-report-evidence\supplementary-timing'
$dashboard='C:\Users\SCSM11\.codex\worktrees\report-timing\flood-detection-qnx\host\dashboard.py'
function TargetClock { (& ssh -o BatchMode=yes -c aes256-ctr -m hmac-sha2-256 root@192.168.56.101 /tmp/flood-report/supp_clock).Trim() }
for($rep=1;$rep -le 3;$rep++) {
 $run="supp_flood_rise_r$rep"
 $dash=Start-Process python -ArgumentList @('-u',"`"$dashboard`"",'--bind','192.168.56.1','--port','5005') -WindowStyle Hidden -RedirectStandardOutput "$ev\dashboard-$run.stdout.log" -RedirectStandardError "$ev\dashboard-$run.stderr.log" -PassThru
 $remote=Start-Process ssh -ArgumentList @('-o','BatchMode=yes','-c','aes256-ctr','-m','hmac-sha2-256','root@192.168.56.101',"/tmp/flood-report/run_supp.sh flood_rise $rep") -WindowStyle Hidden -RedirectStandardOutput "$ev\runner-$run.stdout.log" -RedirectStandardError "$ev\runner-$run.stderr.log" -PassThru
 $sw=[Diagnostics.Stopwatch]::StartNew();$ready=$false
 while(!$ready -and $sw.Elapsed.TotalSeconds -lt 20) {
  Start-Sleep -Seconds 1
  $ready=(Test-Path "$ev\runner-$run.stdout.log") -and ((Get-Content "$ev\runner-$run.stdout.log" -Raw) -match 'RUN_READY')
  if($remote.HasExited) { throw "Runner $run exited before ready: $($remote.ExitCode)" }
 }
 if(!$ready) { throw 'Runner ready timeout' }
 if($rep -eq 1) {
  Start-Sleep -Seconds 20
  "HOST_STOP_BEGIN ns=$(TargetClock) pid=$($dash.Id)" | Add-Content "$ev\host-events.txt"
  Stop-Process -Id $dash.Id
  "HOST_STOP_CONFIRMED ns=$(TargetClock)" | Add-Content "$ev\host-events.txt"
  Start-Sleep -Seconds 30
  $dash=Start-Process python -ArgumentList @('-u',"`"$dashboard`"",'--bind','192.168.56.1','--port','5005') -WindowStyle Hidden -RedirectStandardOutput "$ev\dashboard-$run-recovery.stdout.log" -RedirectStandardError "$ev\dashboard-$run-recovery.stderr.log" -PassThru
  "HOST_RESTART ns=$(TargetClock) pid=$($dash.Id)" | Add-Content "$ev\host-events.txt"
 }
 while(!$remote.HasExited -and $sw.Elapsed.TotalSeconds -lt 180) { Start-Sleep -Seconds 1 }
 if(!$remote.HasExited) { Stop-Process -Id $remote.Id; throw 'Bounded runner timeout' }
 $remote.WaitForExit()
 if(!$dash.HasExited) { Stop-Process -Id $dash.Id }
 "RUN_COMPLETE $run exit=$($remote.ExitCode)"
 if($remote.ExitCode -ne 0) { throw "Run $run failed" }
}
