# P3 independent demo â€” 90 seconds

Prepare a terminal with SDP initialized, tested VM running, and fresh evidence from make test-security, make test-events and make test-recovery. Keep those outputs available so narration does not wait for every suite to rerun. For a live sequence within 90 seconds, run make test-security test-events, then show the already-collected recovery CSV. These are P3-owned test clients; identify them explicitly. Do not present them as P4 production or full L3.

|Time|Show|Explain|
|---|---|---|
|0â€“12s|broker/broker.c receive/reply and shared header|Two threads share one native QNX channel; SENSOR arrives through MsgSend and is completed once with MsgReply/MsgError. Local actuation stays in sensor_node.|
|12â€“20s|Actual ls /dev/name/local/flood_broker output; THREAD_START and measured-priority lines|Named service, nominal 25/FIFO, actual received15/10 from scheduling APIs.|
|20â€“42s|security-acceptance.txt or live test-security|Normal P1-adapter record accepted; point to each of8 expected/actual rejection-code PASS lines. CRC is corruption detection; token is demonstration-only.|
|42â€“52s|duplicate/old and rejected-higher-seq cases; final accepted record|E_REPLAY protects source high-water; rejected records cannot replace newer state.|
|52â€“66s|events-acceptance.txt, event-audit.csv or live test-events|Client registers updateable event; broker delivers asynchronously after reply. Received2345mm/3000mm/3002mm values are actual tests, without polling.|
|66â€“78s|subscriber-termination.txt and disconnect-audit.csv|Only owned subscriber was terminated; DISCONNECT releases its slot while another client still works.|
|78â€“90s|P3_REPORT_NOTES comparison and timing summary|QNX provides process isolation/native IPC; MCU kernels suit smaller edge nodes. Timing numbers are observed, not WCET guarantees. P4 production/dashboard remains a separate dependency.|

Optional actual-member clip: phase7/resolution-flash-integration.txt shows real P1/P2 code and a P3-owned registered subscriber receiving2603mm. Baseline compatibility shows15 P1 out-of-order attempts and15 actual production broker E_REPLAY rejections; resolution shows0. These short runs are compatibility evidence, not completed L4 experiments. All raw paths are relative to build/p3-verification/.

If demonstrating manually, start a fresh broker and explicitly configure the local fixture tokens as SETUP.md describes. After the clip, terminate only that broker PID and verify its service path disappears. The demo should use the actual person's own on-camera narration; this document does not claim a video was recorded.
