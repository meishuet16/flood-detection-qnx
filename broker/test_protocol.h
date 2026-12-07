#ifndef P3_TEST_PROTOCOL_H
#define P3_TEST_PROTOCOL_H
#include "flood_msg.h"
/* Private diagnostic protocol, not a production flood message kind.
 * Disabled unless broker starts with --test-handshake. Never stores sensor data. */
#define P3_TEST_TYPE (_IO_MAX + 0x101)
#define P3_TEST_VERSION 1
#define P3_TEST_MAX_DELAY_MS 100
#define P3_TEST_BUFFER_SIZE 256
typedef struct {uint16_t type,version;uint32_t nonce,delay_ms;} p3_test_request_t;
typedef struct {int32_t status;uint32_t nonce;int32_t worker,policy,priority;} p3_test_reply_t;
_Static_assert(sizeof(p3_test_request_t)==12,"test request ABI");
_Static_assert(sizeof(p3_test_reply_t)==20,"test reply ABI");
#endif
