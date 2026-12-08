# QNX setup and production integration guide

## Verified source and result

Production C sources were built from merged main revision 02b457d75e51c9261df205dfbc915c977c62bcb3 (QNX x86_64, QNX SDP 8.0, C11, -Wall -Wextra -Werror). A fresh forced full build completed with exit code 0. P3 QNX regression output and full-system raw evidence are in the external P3_Final_Handoff_Package.

The formal-duration normal Mode C run used a 10-second warm-up followed by 60 seconds of measurement. The analyzer counted 600 sensor samples in the measured interval. All three production QNX processes exited with status 0. At broker shutdown it reported 892 accepted implemented requests, zero rejected requests, zero terminal errors, zero queue drops and zero log drops. P1 reported 820 accepted sensor transmissions across its longer process lifetime; the sensor process was deliberately kept alive through the measured interval and startup margin. P4 sent 70 UDP packets with zero failures. QNX thread logs show the expected priorities and policies, and the broker recorded sensor priority 15 and telemetry priority 10.

Complementary production runs exercised the P4 bad-message harness (all eight rejection codes, including ACTUATE to E_POLICY), the P1/P2 flash actuator, registered asynchronous anomaly delivery, and Dashboard NO DATA, CURRENT DATA and STALE DATA states. These were short feature checks; they are not extra 60-second experiments.

Technical Mode C integration is verified with actual production modules and the Windows Dashboard. The local demo token set has not been approved by all group members; group-token approval remains pending, so these runs are not labelled as the formally approved group experiment. P1 and P2 confirmed MSG_ALERT and MSG_HEARTBEAT are reserved for future use and need no broker application handlers. P1 anomaly notification uses PULSE_ANOMALY and PULSE_ANOMALY_SEQ; P2's watchdog monitors sensor_node threads with wd_kick() and atomic counters, while the local P1 alarm path remains independent of the broker and telemetry. The broker retains the source ACL and ENOTSUP behavior without committing accepted, replay or sensor state. P3-05 is PASS for its specified access-policy criteria. The fifteen formal L4 runs remain unperformed and are P4's responsibility.

## Verified machine setup

- Windows repository: C:\Users\SCSM11\Documents\UTM used\Y3S1\Y3S1 Ubiquitous Computing\Assignment\flood-detection-qnx
- QNX SDP: C:\Users\SCSM11\qnx800
- QNX 8.0 x86_64 VirtualBox guest: floodqnx, 1 vCPU, 1024 MiB, Host-Only network
- Host-only address: 192.168.56.1; QNX guest: root@192.168.56.101
- SSH uses the existing pinned host key and StrictHostKeyChecking. Do not disable host-key checking.

## Load the private local demo-token configuration

The existing private files are outside Git:

- PowerShell build configuration: %LOCALAPPDATA%\P3FloodDemo\p3-demo-tokens.local.ps1
- QNX runtime configuration: %LOCALAPPDATA%\P3FloodDemo\p3-demo-tokens.local.env

The four values are distinct nonzero uint32 values. The PowerShell and QNX files match, and the Makefile maps FLOOD_TOKEN_SENSOR to P1_SENSOR_TOKEN_VALUE. Group approval is still pending. Use these files only for private SIL verification until the group confirms the values. Do not print their contents, paste values into a command line, or commit them.

Load the values in PowerShell and build:

~~~
$repo = 'C:\Users\SCSM11\Documents\UTM used\Y3S1\Y3S1 Ubiquitous Computing\Assignment\flood-detection-qnx'
Set-Location -LiteralPath $repo
$tokenConfig = Join-Path $env:LOCALAPPDATA 'P3FloodDemo\p3-demo-tokens.local.ps1'
. $tokenConfig
cmd.exe /d /c 'call C:\Users\SCSM11\qnx800\qnxsdp-env.bat && make -B --silent all'
~~~

The build uses QNX qcc with the Makefile's C11 and warning-as-error flags. The silent build avoids echoing token macro values in compiler command lines. A fresh build from the reviewed production source revision passed.

To stage the runtime file on the VM, prepare the existing pinned SSH settings, then:

~~~
$cfg = Join-Path $env:TEMP 'p3-qnx-ssh-config'
$target = 'root@192.168.56.101'
$tokenEnv = Join-Path $env:LOCALAPPDATA 'P3FloodDemo\p3-demo-tokens.local.env'
scp -F $cfg $tokenEnv ($target + ':/tmp/p3-demo-tokens.local.env')
ssh -F $cfg $target 'chmod 600 /tmp/p3-demo-tokens.local.env'
~~~

In the QNX shell, load it before starting production processes:

~~~
set -a
. /tmp/p3-demo-tokens.local.env
set +a
~~~

The public placeholder-only template is docs/p3-demo-tokens.example.env. Do not source that template until each placeholder has been replaced privately. Static tokens are demonstration authentication only; they do not encrypt data or provide a cryptographic MAC.

## QNX regression and deployment

Prepare the QNX test target and SSH config used by the runner:

~~~
$env:QNX_TEST_TARGET = 'root@192.168.56.101'
$env:QNX_TEST_SSH_CONFIG = Join-Path $env:TEMP 'p3-qnx-ssh-config'
@('Host *','    MACs hmac-sha2-256','    StrictHostKeyChecking yes') |
    Set-Content -LiteralPath $env:QNX_TEST_SSH_CONFIG -Encoding ascii
~~~

Then run the QNX regression suite:

~~~
cmd.exe /d /c 'call C:\Users\SCSM11\qnx800\qnxsdp-env.bat && make test'
~~~

For production deployment, copy the three binaries from build/common-v1 to the QNX VM. Preserve executable permissions on QNX. QNX-target binaries must run on QNX, not on Windows.

The Windows checkout may contain CRLF line endings. Before copying scripts to QNX, create LF-normalized staging copies; QNX sh rejects CRLF. Example PowerShell conversion:

~~~
$source = [IO.File]::ReadAllText((Join-Path $repo 'scripts\run_experiment.sh'))
$source = $source.Replace(([string][char]13 + [string][char]10), [string][char]10)
[IO.File]::WriteAllText((Join-Path $env:TEMP 'run_experiment.sh'), $source, [Text.Encoding]::ASCII)
~~~

Normalize scripts/env.sh the same way. Do not change the experimental warm-up or measured duration. Set the run metadata to the actual source revision, VM configuration and token approval status.

## Run the production Dashboard and Mode C

Start the Windows production Dashboard in a separate PowerShell window:

~~~
Set-Location -LiteralPath $repo
python host/dashboard.py --bind=0.0.0.0 --port=5005 --silence-timeout=3
~~~

The Dashboard is a console application. Keep its window open for the QNX run. Confirm that the selected UDP port is available and that Windows Firewall permits the Host-Only interface.

On QNX, after staging the production binaries and LF-normalized scripts, source the private runtime file and set the run environment. The production runner starts the broker, P1/P2 sensor_node, and P4 telemetry client in that order:

~~~
export APP_DIR=/tmp/flood-demo/build/common-v1
export RUN_ROOT=/tmp/flood-demo/logs
export HOST_IP=192.168.56.1
export HOST_PORT=5005
export DURATION=60
export WARMUP=10
export VM_CPUS=1
export VM_RAM_MB=1024
export VM_NETWORK=host-only
export QNX_VERSION=8.0.0
export TOKEN_SOURCE=local-private-demo-not-group-approved
export GIT_COMMIT=02b457d75e51c9261df205dfbc915c977c62bcb3
sh /tmp/flood-demo/scripts/run_experiment.sh resolution normal 1
~~~

The runner records process durations and the measurement window. It leaves sensor_node alive through the telemetry RUN_START, 10-second warm-up and 60-second measurement, including its bounded startup wait. It performs bounded cleanup of the processes it started. Do not run the P3 diagnostic monitor alongside production P4 telemetry because they would share the telemetry source sequence.

For the final production status check, the same QNX Dashboard packets contained the original sample timestamp and a sensor_state. The Dashboard displayed NO DATA before the first accepted sample, CURRENT DATA while samples were fresh, STALE DATA after sample age exceeded 500 ms, and an asynchronous anomaly row. A pulse-only anomaly row reports AGE UNKNOWN because the pulse does not carry the source sample timestamp; later periodic snapshots carry the authoritative sensor freshness.

## Evidence and limits

External evidence is under P3_Final_Handoff_Package/evidence-final-integration. It includes:

- make-all-final-main-02b457d.txt and p3-qnx-regression-current-main.txt
- analyzer-regression.txt and analysis-normal/analysis_summary.json
- QNX raw logs and traces under qnx-full-system
- production bad-message, flash and Dashboard status-cycle logs

The two retired long-form repository documents were preserved in the external package under archive: P3_TRACEABILITY_ARCHIVE_31d359b.md and INTEGRATION_CONTRACTS_ARCHIVE_31d359b.md. ARCHIVE_MANIFEST.json records their source revision and SHA-256 checksums. Current shared interfaces remain in docs/P3_TELEMETRY_INTERFACE.md, docs/P3_EVENT_INTERFACE.md and docs/P3_TOKEN_CONFIGURATION.md.

The 60-second normal run is the formal-duration Mode C execution. Short bad-message and lifecycle runs are complementary checks. They are not repeated formal L4 experiments. The current evidence uses private demo tokens whose group approval is pending. No hardware behavior or mathematically proven WCET follows from a QNX SIL observation.
