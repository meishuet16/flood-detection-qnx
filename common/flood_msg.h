#ifndef FLOOD_MSG_H
#define FLOOD_MSG_H
#include <stdint.h>
#include <stddef.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>
/* Frozen native QNX x86_64 ABI. Sample seq/timestamp are immutable. */
#define FLOOD_MSG_TYPE   (_IO_MAX + 0x100)  /* first uint16 must be > _IO_MAX so it is never confused with QNX I/O messages */
#define FLOOD_VERSION    1
#define BROKER_NAME      "flood_broker"     /* used by name_attach / name_open */

typedef enum { MSG_SENSOR = 1, MSG_ALERT = 2, MSG_HEARTBEAT = 3,
               MSG_TELEMETRY_REQ = 4, MSG_SUBSCRIBE = 5, MSG_ACTUATE = 6 } msg_kind_t;

typedef enum { SRC_SENSOR = 1, SRC_ACTUATOR = 2, SRC_TELEMETRY = 3, SRC_HARNESS = 9 } src_id_t;

typedef struct {
    uint16_t type;        /* = FLOOD_MSG_TYPE */
    uint16_t version;     /* = FLOOD_VERSION */
    uint16_t kind;        /* msg_kind_t */
    uint16_t src_id;      /* src_id_t */
    uint32_t seq;         /* monotonically increasing per src */
    uint32_t token;       /* per-src test token, configured in flood_cfg.h */
    uint64_t ts_ns;       /* CLOCK_MONOTONIC nanoseconds */
    uint32_t len;         /* payload bytes */
    uint32_t crc;         /* CRC32(all header fields except crc + payload) */
} flood_hdr_t;

typedef struct {
    uint64_t sample_ts_ns; /* CLOCK_MONOTONIC time the sampler created this record: freshness check + latency start */
    uint32_t seq;         /* sampler sequence number, +1 per record, never reused or modified */
    int32_t  level_mm;    /* water level, millimetres */
    int32_t  rain_um_h;   /* rainfall, micrometres/hour (integer, avoids floating point) */
    int32_t  flow_mlps;   /* flow */
    int16_t  temp_dc;     /* 0.1 Â°C */
    uint16_t hum_dpct;    /* 0.1 % */
    uint16_t quality;     /* bit0 stale, bit1 out-of-range, bit2 injected-noise, bit3 missing */
    uint8_t  risk;        /* 0 NORMAL 1 ADVISORY 2 WARNING 3 CRITICAL 4 DEGRADED */
    uint8_t  pad;
} sensor_rec_t;

typedef struct { flood_hdr_t h; sensor_rec_t rec; } flood_sensor_msg_t;

typedef struct { int32_t status; uint32_t seq_ack; } flood_reply_t;  /* status: 0 OK, <0 reject code */

typedef struct { flood_hdr_t h; struct sigevent event; } flood_subscribe_msg_t;
_Static_assert(sizeof(flood_subscribe_msg_t)==64,"subscription ABI size");
_Static_assert(offsetof(flood_subscribe_msg_t,event)==32,"subscription event offset");

/* P3-approved extension v1; P4 adoption remains pending. Ordinary ACK is 8 bytes. */
typedef struct {
 flood_reply_t reply;
 uint16_t snapshot_version,reserved0;
 uint32_t snapshot_bytes;
 uint64_t snapshot_ts_ns;
 uint32_t has_sensor,reserved1;
 sensor_rec_t latest_sensor;
 uint32_t high_seq[4]; /* SENSOR, ACTUATOR, TELEMETRY, HARNESS */
 uint64_t accepted,rejected,rejected_by_code[8],duplicates,out_of_order;
} flood_telemetry_reply_t;
_Static_assert(sizeof(flood_telemetry_reply_t)==176,"snapshot ABI size");
_Static_assert(offsetof(flood_telemetry_reply_t,reply)==0,"snapshot ACK ABI offset");
_Static_assert(offsetof(flood_telemetry_reply_t,snapshot_version)==8,"snapshot version ABI offset");
_Static_assert(offsetof(flood_telemetry_reply_t,reserved0)==10,"snapshot reserved0 ABI offset");
_Static_assert(offsetof(flood_telemetry_reply_t,snapshot_bytes)==12,"snapshot byte-count ABI offset");
_Static_assert(offsetof(flood_telemetry_reply_t,snapshot_ts_ns)==16,"snapshot clock offset");
_Static_assert(offsetof(flood_telemetry_reply_t,has_sensor)==24,"snapshot has-sensor ABI offset");
_Static_assert(offsetof(flood_telemetry_reply_t,reserved1)==28,"snapshot reserved1 ABI offset");
_Static_assert(offsetof(flood_telemetry_reply_t,latest_sensor)==32,"snapshot sensor offset");
_Static_assert(offsetof(flood_telemetry_reply_t,high_seq)==64,"snapshot source offset");
_Static_assert(offsetof(flood_telemetry_reply_t,accepted)==80,"snapshot counters offset");
_Static_assert(offsetof(flood_telemetry_reply_t,rejected)==88,"snapshot rejected-count ABI offset");
_Static_assert(offsetof(flood_telemetry_reply_t,rejected_by_code)==96,"snapshot rejects offset");
_Static_assert(offsetof(flood_telemetry_reply_t,duplicates)==160,"snapshot duplicate offset");
_Static_assert(offsetof(flood_telemetry_reply_t,out_of_order)==168,"snapshot out-of-order ABI offset");

enum { E_VERSION=-1, E_LEN=-2, E_CRC=-3, E_TOKEN=-4,
       E_REPLAY=-5, E_STALE=-6, E_RANGE=-7, E_POLICY=-8 };
enum { PULSE_TIMER=_PULSE_CODE_MINAVAIL, PULSE_ANOMALY,
       PULSE_TELEM_READY, PULSE_SHUTDOWN, PULSE_ANOMALY_SEQ };
_Static_assert(sizeof(long) == 8, "sequence-bearing pulses require 64-bit QNX long");
_Static_assert(sizeof(flood_hdr_t) == 32, "flood_hdr_t ABI size");
_Static_assert(offsetof(flood_hdr_t, type) == 0, "flood_hdr_t.type ABI offset");
_Static_assert(offsetof(flood_hdr_t, version) == 2, "flood_hdr_t.version ABI offset");
_Static_assert(offsetof(flood_hdr_t, kind) == 4, "flood_hdr_t.kind ABI offset");
_Static_assert(offsetof(flood_hdr_t, src_id) == 6, "flood_hdr_t.src_id ABI offset");
_Static_assert(offsetof(flood_hdr_t, seq) == 8, "flood_hdr_t.seq ABI offset");
_Static_assert(offsetof(flood_hdr_t, token) == 12, "flood_hdr_t.token ABI offset");
_Static_assert(offsetof(flood_hdr_t, ts_ns) == 16, "flood_hdr_t.ts_ns ABI offset");
_Static_assert(offsetof(flood_hdr_t, len) == 24, "flood_hdr_t.len ABI offset");
_Static_assert(offsetof(flood_hdr_t, crc) == 28, "flood_hdr_t.crc ABI offset");
_Static_assert(sizeof(sensor_rec_t) == 32, "sensor_rec_t ABI size");
_Static_assert(offsetof(sensor_rec_t, sample_ts_ns) == 0, "sensor_rec_t.sample_ts_ns ABI offset");
_Static_assert(offsetof(sensor_rec_t, seq) == 8, "sensor_rec_t.seq ABI offset");
_Static_assert(offsetof(sensor_rec_t, level_mm) == 12, "sensor_rec_t.level_mm ABI offset");
_Static_assert(offsetof(sensor_rec_t, rain_um_h) == 16, "sensor_rec_t.rain_um_h ABI offset");
_Static_assert(offsetof(sensor_rec_t, flow_mlps) == 20, "sensor_rec_t.flow_mlps ABI offset");
_Static_assert(offsetof(sensor_rec_t, temp_dc) == 24, "sensor_rec_t.temp_dc ABI offset");
_Static_assert(offsetof(sensor_rec_t, hum_dpct) == 26, "sensor_rec_t.hum_dpct ABI offset");
_Static_assert(offsetof(sensor_rec_t, quality) == 28, "sensor_rec_t.quality ABI offset");
_Static_assert(offsetof(sensor_rec_t, risk) == 30, "sensor_rec_t.risk ABI offset");
_Static_assert(offsetof(sensor_rec_t, pad) == 31, "sensor_rec_t.pad ABI offset");
_Static_assert(sizeof(flood_sensor_msg_t) == 64, "flood_sensor_msg_t ABI size");
_Static_assert(offsetof(flood_sensor_msg_t, h) == 0, "flood_sensor_msg_t.h ABI offset");
_Static_assert(offsetof(flood_sensor_msg_t, rec) == 32, "flood_sensor_msg_t.rec ABI offset");
_Static_assert(sizeof(flood_reply_t) == 8, "flood_reply_t ABI size");
_Static_assert(offsetof(flood_reply_t, status) == 0, "flood_reply_t.status ABI offset");
_Static_assert(offsetof(flood_reply_t, seq_ack) == 4, "flood_reply_t.seq_ack ABI offset");
#endif
