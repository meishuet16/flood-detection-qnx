#ifndef BROKER_VALIDATE_H
#define BROKER_VALIDATE_H
#include "flood_msg.h"
#include <sys/types.h>
/* copied=info.msglen, sent=info.srcmsglen, capacity=actual receive buffer.
 * No payload is accessed until all bounds checks succeed. Output is a local
 * header copy; its presence does not imply that a request is accepted. */
int broker_validate_structure(const void *buffer,size_t capacity,
                              ssize_t copied,ssize_t sent,flood_hdr_t *header);
#endif
