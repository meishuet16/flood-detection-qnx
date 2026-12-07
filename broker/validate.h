#ifndef BROKER_VALIDATE_H
#define BROKER_VALIDATE_H
#include "flood_msg.h"
#include <sys/types.h>
/* copied=info.msglen, sent=info.srcmsglen, capacity=actual receive buffer.
 * No payload is accessed until all bounds checks succeed. Output is a local
 * header copy; its presence does not imply that a request is accepted. */
int broker_validate_structure(const void *buffer,size_t capacity,
                              ssize_t copied,ssize_t sent,flood_hdr_t *header);
typedef struct {uint32_t value[4];} broker_tokens_t;
int broker_tokens_load(broker_tokens_t *tokens);
int broker_validate_token(const flood_hdr_t *header,const broker_tokens_t *tokens);
int broker_validate_freshness(const flood_hdr_t *header,const sensor_rec_t *record,uint64_t now_ns);
int broker_validate_ranges(const flood_hdr_t *header,const sensor_rec_t *record);
#endif
