#ifndef FELIX_THREAD_STATE_H
#define FELIX_THREAD_STATE_H
#include <felix/runtime.h>
#include <felix/syscalls.h>
#include <reent.h>
#include <errno.h>
#include <stdint.h>
#define FR_KEYS 256
struct fr_cell { unsigned generation; void *value; };
struct fr_thread {
    struct _reent reent;
    struct fr_cell cells[FR_KEYS];
    unsigned cleaning;
    void *cleanup;
    int cancel_state;
    int cancel_type;
};
struct fr_thread *fr_current(int create);
void fr_mutex_lock(unsigned *word);
void fr_mutex_unlock(unsigned *word);
int fr_error(int result);
void felix_rt_tls_cleanup(void);
int felix_rt_key_create(unsigned *, void (*)(void *));
int felix_rt_key_delete(unsigned);
void *felix_rt_key_get(unsigned);
int felix_rt_key_set(unsigned, void *);
void felix_rt_set_thread_cleanup(void (*)(void));
#endif
