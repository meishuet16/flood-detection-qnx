#ifndef FLOOD_TLOG_H
#define FLOOD_TLOG_H
#include <stdint.h>
#ifndef TLOG_CAPACITY
#define TLOG_CAPACITY 256u
#endif
/* One logger per process. Serialize init/shutdown in the owning main thread.
 * All producers must be joined before shutdown. Never call while holding
 * application-state locks. Overlong strings fail with -EMSGSIZE (no truncation).
 * Directory must exist; output is directory/module.csv, truncated on init. */
typedef struct { uint64_t accepted,written,dropped,trace_errors; unsigned high_water; int io_error; } tlog_stats_t;
int tlog_init(const char *directory,const char *module);
int tlog_emit(const char *thread,const char *event,uint32_t seq,int64_t v1,int64_t v2,const char *note);
int tlog_emit_at(const char *thread,const char *event,uint64_t ts,uint32_t seq,int64_t v1,int64_t v2,const char *note);
int tlog_stats(tlog_stats_t *out);
int tlog_shutdown(void);
#endif
