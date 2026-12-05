#include "p1_cpa_sync.h"

#include <errno.h>
#include <semaphore.h>
#include <stdatomic.h>

static sem_t cpa_start;
static sem_t cpa_locked;
static _Atomic int initialized;
static _Atomic int stopped;

int p1_cpa_sync_init(void)
{
    if (sem_init(&cpa_start, 0, 0u) == -1) return errno;
    if (sem_init(&cpa_locked, 0, 0u) == -1) {
        int error = errno;
        (void)sem_destroy(&cpa_start);
        return error;
    }
    atomic_store_explicit(&stopped, 0, memory_order_release);
    atomic_store_explicit(&initialized, 1, memory_order_release);
    return 0;
}

void p1_cpa_post_start(void)
{
    if (atomic_load_explicit(&initialized, memory_order_acquire) &&
        !atomic_load_explicit(&stopped, memory_order_acquire)) {
        (void)sem_post(&cpa_start);
    }
}

int p1_cpa_try_start(void)
{
    if (!atomic_load_explicit(&initialized, memory_order_acquire)) return 0;
    if (sem_trywait(&cpa_start) == 0) return 1;
    return errno == EAGAIN ? 0 : -errno;
}

void p1_cpa_post_locked(void)
{
    if (atomic_load_explicit(&initialized, memory_order_acquire)) {
        if (!atomic_load_explicit(&stopped, memory_order_acquire)) {
            (void)sem_post(&cpa_locked);
        }
    }
}

int p1_cpa_wait_locked(void)
{
    if (!atomic_load_explicit(&initialized, memory_order_acquire)) return EINVAL;
    while (!atomic_load_explicit(&stopped, memory_order_acquire)) {
        if (sem_wait(&cpa_locked) == 0) {
            return atomic_load_explicit(&stopped, memory_order_acquire)
                       ? ECANCELED : 0;
        }
        if (errno != EINTR) return errno;
    }
    return ECANCELED;
}

void p1_cpa_sync_stop(void)
{
    if (atomic_load_explicit(&initialized, memory_order_acquire)) {
        atomic_store_explicit(&stopped, 1, memory_order_release);
        (void)sem_post(&cpa_start);
        (void)sem_post(&cpa_locked);
    }
}

int p1_cpa_sync_destroy(void)
{
    int error = 0;
    if (!atomic_exchange_explicit(&initialized, 0, memory_order_acq_rel)) return 0;
    if (sem_destroy(&cpa_start) == -1) error = errno;
    if (sem_destroy(&cpa_locked) == -1 && error == 0) error = errno;
    return error;
}
