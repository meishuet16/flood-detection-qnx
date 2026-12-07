#ifndef BROKER_POLICY_H
#define BROKER_POLICY_H
#include "validate.h"
#include "state.h"
int broker_policy_check(uint16_t source,uint16_t kind);
const char *broker_reject_reason(int status);
/* Full ordered sensor-path validation. No wire extension for telemetry or
 * subscriptions: allowed but unimplemented operations return positive ENOTSUP. */
int broker_security_process(broker_state_t *state,const broker_tokens_t *tokens,
 const void *buffer,size_t capacity,ssize_t copied,ssize_t sent,uint64_t now,
 flood_hdr_t *header);
int broker_security_snapshot(broker_state_t *state,const broker_tokens_t *tokens,
 const void *buffer,size_t capacity,ssize_t copied,ssize_t sent,uint64_t now,
 size_t reply_capacity,flood_hdr_t *header,broker_state_view_t *view);
int broker_security_dispatch(broker_state_t *state,const broker_tokens_t *tokens,
 const void *buffer,size_t capacity,ssize_t copied,ssize_t sent,uint64_t now,
 size_t reply_capacity,flood_hdr_t *header,broker_state_view_t *view,
 broker_remaining_check_t accept,void *accept_context);
#endif
