# Demonstration token configuration

Production builds require four nonzero uint32 values: FLOOD_TOKEN_SENSOR, FLOOD_TOKEN_ACTUATOR, FLOOD_TOKEN_TELEMETRY and FLOOD_TOKEN_HARNESS. There are no production defaults. The Makefile maps FLOOD_TOKEN_SENSOR to P1_SENSOR_TOKEN_VALUE; configure the broker and P4 with the same private set.

The verified private local files on the integration laptop are:

- PowerShell: %LOCALAPPDATA%\P3FloodDemo\p3-demo-tokens.local.ps1
- QNX shell: %LOCALAPPDATA%\P3FloodDemo\p3-demo-tokens.local.env

The four values are distinct nonzero uint32 values, the two files match numerically, and the Makefile sensor mapping is correct. Group approval from the other members has not been recorded and remains pending. Use this configuration only for private SIL checks until the group confirms it. Do not print token values or include them in Git, command transcripts, evidence, or PR text.

PowerShell build procedure:

~~~
$tokenConfig = Join-Path $env:LOCALAPPDATA 'P3FloodDemo\p3-demo-tokens.local.ps1'
. $tokenConfig
cmd.exe /d /c 'call C:\Users\SCSM11\qnx800\qnxsdp-env.bat && make -B --silent all'
~~~

Transfer the matching QNX environment file through the private channel and load it before runtime processes:

~~~
set -a
. /tmp/p3-demo-tokens.local.env
set +a
~~~

The Makefile passes all four values to P1/P3/P4 and defines P1_SENSOR_TOKEN_VALUE from FLOOD_TOKEN_SENSOR. Do not edit P1 source to duplicate the token. The private local values are demonstration configuration, not a formally approved group credential set.

The public template docs/p3-demo-tokens.example.env contains placeholders only and is not executable until privately populated. Static tokens are demonstration authentication only, not encryption or a cryptographic MAC.