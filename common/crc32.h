#ifndef FLOOD_CRC32_H
#define FLOOD_CRC32_H
#include "flood_msg.h"
/* Reflected CRC-32/ISO-HDLC, init/xorout 0xffffffff. */
uint32_t flood_crc32_update(uint32_t state, const void *data, size_t len);
uint32_t flood_crc32(const void *data, size_t len);
/* Returns 0 or negative errno; payload_len must equal h->len.
 * CRC covers header bytes [0,28), then payload bytes; crc itself excluded.
 * Caller initializes entire wire object, including explicit pad, to zero.
 * CRC validates received bytes verbatim; it never canonicalizes malformed data. */
int flood_message_crc(const flood_hdr_t *h, const void *payload,
                      size_t payload_len, uint32_t *out);
#endif
