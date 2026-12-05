#ifndef SENSOR_NODE_RINGBUF_H
#define SENSOR_NODE_RINGBUF_H

#include <stdatomic.h>
#include <stdint.h>

#include "flood_msg.h"

#define RB_CAPACITY 32

int rb_init(void);
void rb_push(const sensor_rec_t *rec);
int rb_latest(sensor_rec_t *out);
uint32_t rb_overwrites(void);

/* Returns 0 with the next record, 1 on stop or a bounded wait timeout, -1 on error. */
int rb_wait_next(sensor_rec_t *out, uint32_t *last_seq,
                 const _Atomic int *stop, uint32_t *skipped);

#endif
