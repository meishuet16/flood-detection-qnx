"""Read-only member snapshots; no production member files are edited or merged."""
from run_security_tests import ROOT, SSH, SCP
from evidence import preserve
import subprocess, zipfile, json, csv, re

E = ROOT / 'build/p3-verification/phase7'

def run(args, name, timeout=45):
    result = subprocess.run(args, cwd=ROOT, capture_output=True, text=True, timeout=timeout)
    output = result.stdout + result.stderr
    (E/name).write_text(output + f'\nEXIT={result.returncode}\n', encoding='utf-8')
    print(output, end='', flush=True)
    if result.returncode:
        raise RuntimeError(name)
    return output

def main():
    E.mkdir(parents=True, exist_ok=True)
    preserve(E)
    run(['git', 'fetch', 'origin'], 'latest-fetch.txt')
    refs = run(['git', 'for-each-ref', '--format=%(refname:short) %(objectname)', 'refs/remotes/origin'], 'latest-branches.txt')
    run(['git', 'archive', '--format=zip', '--output='+str(E/'p2-latest.zip'), 'origin/p2-actuator', 'sensor_node'], 'archive-p2.txt')
    directory = E/'latest-source-review'
    directory.mkdir(exist_ok=True)
    with zipfile.ZipFile(E/'p2-latest.zip') as archive:
        archive.extractall(directory)
    sensor = directory/'sensor_node'
    for path in (ROOT/'sensor_node').glob('*'):
        if path.is_file() and path.suffix in ('.c', '.h'):
            assert (sensor/path.name).read_bytes() == path.read_bytes(), 'P1 snapshot differs: '+path.name
    sources = [p.relative_to(ROOT).as_posix() for p in sorted(sensor.glob('*.c'))]
    run(['qcc', '-Vgcc_ntox86_64', '-std=c11', '-D_QNX_SOURCE', '-Wall', '-Wextra', '-Werror', '-Icommon', '-I'+sensor.relative_to(ROOT).as_posix(), '-DP1_SENSOR_TOKEN_VALUE=0x735431', *sources, 'common/crc32.c', 'common/rt_util.c', 'common/tlog.c', '-o', 'build/common-v1/integration_sensor_node'], 'latest-member-build.txt')
    built = subprocess.run(['make', 'all', 'FLOOD_TOKEN_SENSOR=0x735431', 'FLOOD_TOKEN_ACTUATOR=0x735432', 'FLOOD_TOKEN_TELEMETRY=0x735433', 'FLOOD_TOKEN_HARNESS=0x735439'], cwd=ROOT, capture_output=True, text=True)
    (E/'full-make-all.txt').write_text(built.stdout+built.stderr+f'\nEXIT={built.returncode}\n', encoding='utf-8')
    missing = [p for p in ('sensor_node/shared_state.c', 'sensor_node/watchdog.c', 'sensor_node/actuator.c', 'sensor_node/cpa_test.c', 'telemetry/telemetry.c', 'telemetry/bridge.c', 'telemetry/harness.c', 'host/dashboard.py') if not (ROOT/p).exists()]
    (E/'integration-inventory.json').write_text(json.dumps({'refs':refs, 'missing_in_main':missing, 'full_build_status':'BLOCKED' if missing else 'REQUIRES_REVIEW', 'member_sources_modified':False, 'fixture_token_only':True}, indent=2), encoding='utf-8')
    assert built.returncode and missing, 'Availability changed: inspect production modules before claiming L3'
    run(SSH+['mkdir -p /tmp/p3-integration'], 'integration-prepare.txt')
    for name in ('ipc_security_broker', 'integration_sensor_node', 'member_probe_client'):
        run(SCP+[str(ROOT/'build/common-v1'/name), SSH[-1]+':/tmp/p3-integration/'+name], name+'-integration-transfer.txt')
    run(SSH+['chmod 700 /tmp/p3-integration/*'], 'integration-chmod.txt')
    totals = {}
    for mode, scenario in [('resolution','normal'), ('resolution','flash'), ('baseline','normal')]:
        tag = mode+'-'+scenario
        script = f"""set -e
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_TELEMETRY=0x735433
/tmp/p3-integration/ipc_security_broker --duration=5 --log=/tmp/p3-int-{tag}-broker >/tmp/p3-int-{tag}-broker.out 2>&1 & p=$!
c=0
trap 'test $c -eq 0 || kill -TERM $c 2>/dev/null || true; kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
"""
        if scenario == 'flash':
            script += '/tmp/p3-integration/member_probe_client event >/tmp/p3-int-event.out 2>&1 & c=$!\n'
        script += f'/tmp/p3-integration/integration_sensor_node --mode={mode} --duration=3 --seed=42 --scenario={scenario} --log=/tmp/p3-int-{tag}-sensor >/tmp/p3-int-{tag}-sensor.out 2>&1\n'
        if scenario == 'flash':
            script += 'wait $c\nc=0\ncat /tmp/p3-int-event.out\n'
        script += f'wait $p\ntrap - EXIT\ncat /tmp/p3-int-{tag}-sensor.out\ncat /tmp/p3-int-{tag}-broker.out\n'
        output = run(SSH+[script], tag+'-integration.txt')
        assert 'BROKER_STOP result=0' in output and 'SHUTDOWN_OK' in output and 'terminal_failures=0 log_drops=0' in output
        uplink = re.search(r'UPLINK_SUMMARY sent=(\d+) accepted=(\d+) rejected=(\d+) replayed=(\d+) timeouts=(\d+).*out_of_order=(\d+)', output)
        assert uplink and int(uplink[2])>0 and int(uplink[5])==0
        for remote, name in [(f'/tmp/p3-int-{tag}-broker/broker.csv', tag+'-broker.csv'), (f'/tmp/p3-int-{tag}-sensor/sensor.csv', tag+'-sensor.csv')]:
            run(SCP+[SSH[-1]+':'+remote, str(E/name)], name+'-transfer.txt')
        with (E/(tag+'-broker.csv')).open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        rejected = [r for r in rows if r['event']=='MSG_REJ']
        replay = [r for r in rejected if int(r['value2'])==-5]
        if mode=='resolution':
            assert not rejected
        else:
            assert replay and len(replay)==int(uplink[4])
        totals[tag] = dict(p1_sent=int(uplink[1]), p1_accepted=int(uplink[2]), p1_rejected=int(uplink[3]), p1_replayed=int(uplink[4]), p1_out_of_order_attempts=int(uplink[6]), production_broker_E_REPLAY=len(replay), p1_timeouts=int(uplink[5]))
    output = run(SSH+["""set -e
export FLOOD_TOKEN_SENSOR=0x735431
/tmp/p3-integration/ipc_security_broker --duration=2 --log=/tmp/p3-real-restart1 >/tmp/p3-real-restart1.out 2>&1 & p=$!
c=0
trap 'test $c -eq 0 || kill -TERM $c 2>/dev/null || true; kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
/tmp/p3-integration/integration_sensor_node --mode=resolution --duration=6 --seed=42 --scenario=normal --log=/tmp/p3-real-reconnect-sensor >/tmp/p3-real-reconnect.out 2>&1 & c=$!
wait $p
sleep 1
/tmp/p3-integration/ipc_security_broker --duration=5 --log=/tmp/p3-real-restart2 >/tmp/p3-real-restart2.out 2>&1 & p=$!
wait $c
c=0
wait $p
trap - EXIT
cat /tmp/p3-real-reconnect.out
cat /tmp/p3-real-restart1.out
cat /tmp/p3-real-restart2.out
"""], 'production-p1-reconnect.txt')
    assert output.count('BROKER_STOP result=0')==2 and 'SHUTDOWN_OK' in output
    assert len(re.findall(r'SECURITY_STATE accepted=[1-9]', output))==2
    acks=re.search(r'UPLINK_SUMMARY sent=(\d+) accepted=(\d+) rejected=(\d+) replayed=(\d+) timeouts=(\d+) disconnects=(\d+)',output)
    generations=[int(n) for n in re.findall(r'SECURITY_STATE accepted=(\d+)',output)]
    assert acks and int(acks[2])==sum(generations) and int(acks[5])==0 and int(acks[6])>=1
    totals['production_reconnect_counts']={'p1_sent':int(acks[1]),'p1_accepted':int(acks[2]),'p1_timeouts':int(acks[5]),'p1_disconnects':int(acks[6]),'broker_accepted_generations':generations}
    totals['production_reconnect'] = 'PASS: real P1/P2 process and two accepting broker generations; no P4 production'
    (E/'member-integration-summary.json').write_text(json.dumps(totals, indent=2), encoding='utf-8')
    print('PASS available P1/P2/P3 compatibility; BLOCKED full L3: missing P4/unmerged P2; no member functionality modified')

if __name__=='__main__':
    main()
