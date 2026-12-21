#include <felix/runtime.h>
void *fr_map(fr_size bytes);
int fr_unmap(void *ptr, fr_size bytes);
void fr_lock(void);
void fr_unlock(void);
