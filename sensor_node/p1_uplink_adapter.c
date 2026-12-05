#include "p1_uplink_adapter.h"

#include <errno.h>
#include <stddef.h>
#include <string.h>

uint32_t p1_uplink_crc32(const void *data, unsigned length, uint32_t seed)
{
    const unsigned char *bytes = data;
    uint32_t crc = seed;
    unsigned i;

    if (bytes == NULL && length != 0u) {
        return 0u;
    }
    for (i = 0u; i < length; ++i) {
        unsigned bit;
        crc ^= bytes[i];
        for (bit = 0u; bit < 8u; ++bit) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & mask);
        }
    }
    return crc;
}

int p1_uplink_build_message(const sensor_rec_t *record, uint8_t risk,
                            uint64_t send_ts_ns, flood_sensor_msg_t *message)
{
    uint32_t crc;

    if (record == NULL || message == NULL || record->seq == 0u ||
        send_ts_ns == 0u) {
        errno = EINVAL;
        return -1;
    }
    memset(message, 0, sizeof(*message));
    message->h.type = FLOOD_MSG_TYPE;
    message->h.version = FLOOD_VERSION;
    message->h.kind = MSG_SENSOR;
    message->h.src_id = SRC_SENSOR;
    message->h.seq = record->seq;
    message->h.token = (uint32_t)P1_SENSOR_TOKEN_VALUE;
    message->h.ts_ns = send_ts_ns;
    message->h.len = (uint32_t)sizeof(sensor_rec_t);
    message->rec = *record;
    message->rec.risk = risk;

    /* Adapter currently implements reflected CRC-32/ISO-HDLC. P3 must
       confirm this byte span/variant and replace it with common/crc32. */
    crc = p1_uplink_crc32((const unsigned char *)&message->h,
                          (unsigned)offsetof(flood_hdr_t, crc),
                          UINT32_C(0xffffffff));
    crc = p1_uplink_crc32((const unsigned char *)&message->rec,
                          (unsigned)sizeof(message->rec), crc);
    message->h.crc = crc ^ UINT32_C(0xffffffff);
    return 0;
}
