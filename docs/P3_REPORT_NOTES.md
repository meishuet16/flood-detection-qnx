# P3 technical notes: evidence-limited draft

These notes do not modify the group report and do not replace the required peer-reviewed literature review.

## Section 1.5: security measures

The design separates monitoring IPC from local actuator authority. The common ABI and compatible CRC have passed QNX tests. Structural validation checks header availability, type/version, declared versus actual length, then CRC. Source tokens, replay state, freshness, ranges and access policy are not yet completed. CRC detects corruption; static demonstration tokens are not cryptographic authentication. Do not describe the current diagnostic broker as a production security gateway.

## Section 3: RTOS comparison

QNX message receivers inherit sender priority; replies do not automatically restore nominal priority. The local experiment observed server FIFO priorities 15 and 10 after FIFO-25 startup. This is IPC scheduling evidence, not a deadline proof. [QNX priority inheritance](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html)

FreeRTOS documents basic mutex priority inheritance and associated space/execution trade-offs. It does not eliminate the work inside a long critical section. This is documentation-based comparison, not a project measurement. [FreeRTOS mutexes](https://freertos.org/Real-time-embedded-RTOS-mutexes.html)

For uC/OS-II, cite the exact version and its mutex priority rules. Vendor release notes distinguish priority-ceiling terminology from earlier inheritance terminology. No uC/OS-II experiment was performed here. [Mutex documentation](https://micrium.atlassian.net/wiki/spaces/osiidoc/pages/163896/Mutual%2BExclusion%2BSemaphores), [release notes](https://micrium.atlassian.net/wiki/spaces/osiidoc/pages/163883)

The final chapter still needs verified research articles and the complete kernel/scheduling/memory/IPC comparison matrix. Vendor documentation alone does not satisfy the assignment's article count.

## Section 5.2: IPC security and trade-offs

The two-worker diagnostic workload completed 200 nonce-checked concurrent handshakes with two overlapping requests and no observed terminal failures. It did not validate production sensor records. A separate 3-second P1/P2 flash run with broker absent produced local CRITICAL output; this narrow observation does not prove every fault scenario or actuator deadline.

An isolated QNX probe confirmed updateable event delivery after reply, carrying 2345 mm. Delivery after client exit failed with ESRCH. Production subscription authorization and cleanup remain incomplete. [QNX registered events](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/m/msgregisterevent.html)

## Implementation evidence

Use P3_TRACEABILITY.md and actual raw evidence for report claims. Do not invent security acceptance, timing percentiles or profiler screenshots. Maximum observed timing is not proven WCET. Keep member-branch observations separate from final merged-system acceptance.
