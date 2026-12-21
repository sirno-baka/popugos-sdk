#include "platform.h"

#define PAGE 4096u
#define BATCH (16u * 1024u)
#define UNIT 16u
#define MAX_SIZE ((fr_size)-1)
struct block { fr_size size; struct block *next; };
struct arena {
    struct arena *next;
    struct block *free;
    fr_size bytes, live;
};
struct allocation { struct arena *arena; void *start; fr_size span, requested; };
static struct arena *arenas;
static struct felix_heap_stats stats;

static fr_size up(fr_size n, fr_size align) { return (n + align - 1) & ~(align - 1); }
static int valid_align(fr_size a) { return a && !(a & (a - 1)); }

static void insert(struct arena *a, void *ptr, fr_size size) {
    struct block **link = &a->free, *prev = 0, *b = ptr;
    while (*link && (fr_addr)*link < (fr_addr)ptr) {
        prev = *link;
        link = &prev->next;
    }
    b->size = size;
    b->next = *link;
    *link = b;
    if (b->next && (fr_addr)b + b->size == (fr_addr)b->next) {
        b->size += b->next->size;
        b->next = b->next->next;
    }
    if (prev && (fr_addr)prev + prev->size == (fr_addr)b) {
        prev->size += b->size;
        prev->next = b->next;
    }
}

static void *take(struct arena *a, fr_size size, fr_size align) {
    struct block **link = &a->free;
    const fr_size header = up(sizeof(struct allocation), UNIT);
    while (*link) {
        struct block *b = *link;
        fr_addr start = (fr_addr)b;
        fr_addr end = start + b->size;
        /* Addresses come from a valid mapped arena; avoid wrap for huge align. */
        if (start > MAX_SIZE - header || start + header > MAX_SIZE - (align - 1))
            return 0;
        fr_addr payload = up(start + header, align);
        if (payload > end || size > end - payload) { link = &b->next; continue; }
        fr_addr used_end = payload + size;
        fr_addr used_start = payload - header;
        *link = b->next;
        if (used_start > start) insert(a, (void *)start, used_start - start);
        if (used_end < end) insert(a, (void *)used_end, end - used_end);
        struct allocation *meta = (void *)(payload - sizeof(struct allocation));
        meta->arena = a;
        meta->start = (void *)used_start;
        meta->span = used_end - used_start;
        meta->requested = size;
        a->live++;
        stats.live_allocations++;
        return (void *)payload;
    }
    return 0;
}

void *felix_rt_alloc(fr_size requested, fr_size alignment) {
    if (!valid_align(alignment)) return 0;
    fr_size align = alignment < UNIT ? UNIT : alignment;
    fr_size size = requested ? requested : 1;
    if (size > MAX_SIZE - (UNIT - 1)) return 0;
    size = up(size, UNIT);
    fr_size overhead = up(sizeof(struct arena), UNIT) + up(sizeof(struct allocation), UNIT);
    if (size > MAX_SIZE - overhead || align - 1 > MAX_SIZE - overhead - size) return 0;
    fr_size need = size + overhead + align - 1;
    if (need > MAX_SIZE - (PAGE - 1)) return 0;
    need = up(need, PAGE);
    fr_lock();
    void *result = 0;
    for (struct arena *a = arenas; a; a = a->next) {
        result = take(a, size, align);
        if (result) break;
    }
    if (!result) {
        fr_size bytes = need < BATCH ? BATCH : need;
        struct arena *a = fr_map(bytes);
        if (!a && bytes != need) { bytes = need; a = fr_map(bytes); }
        if (a) {
            a->bytes = bytes;
            a->live = 0;
            a->free = 0;
            a->next = arenas;
            arenas = a;
            stats.mapped_bytes += bytes;
            stats.map_calls++;
            fr_size head = up(sizeof(*a), UNIT);
            insert(a, (char *)a + head, bytes - head);
            result = take(a, size, align);
        }
    }
    if (result) ((struct allocation *)result - 1)->requested = requested;
    fr_unlock();
    return result;
}

void felix_rt_free(void *ptr) {
    if (!ptr) return;
    fr_lock();
    struct allocation meta = *((struct allocation *)ptr - 1);
    struct arena *a = meta.arena;
    insert(a, meta.start, meta.span);
    a->live--;
    stats.live_allocations--;
    if (!a->live) {
        struct arena **link = &arenas;
        while (*link != a) link = &(*link)->next;
        struct arena *next = a->next;
        fr_size bytes = a->bytes;
        *link = next;
        if (fr_unmap(a, bytes) == 0) {
            stats.mapped_bytes -= bytes;
            stats.unmap_calls++;
        } else {
            /* Failed unmap leaves the pages usable; keep them for reuse. */
            a->next = *link;
            *link = a;
        }
    }
    fr_unlock();
}

void *felix_rt_zeroed(fr_size size, fr_size align) {
    unsigned char *p = felix_rt_alloc(size, align);
    if (p) for (fr_size i = 0; i < size; i++) p[i] = 0;
    return p;
}

void *felix_rt_realloc(void *ptr, fr_size size, fr_size align) {
    if (!ptr) return felix_rt_alloc(size, align);
    if (!size) { felix_rt_free(ptr); return 0; }
    if (!valid_align(align)) return 0;
    struct allocation *meta = (struct allocation *)ptr - 1;
    fr_size old = meta->requested;
    fr_size capacity = meta->span - ((fr_addr)ptr - (fr_addr)meta->start);
    if (size <= capacity && !((fr_addr)ptr & (align - 1))) {
        meta->requested = size;
        return ptr;
    }
    unsigned char *p = felix_rt_alloc(size, align);
    if (!p) return 0; /* realloc failure preserves original ownership/data */
    fr_size copy = old < size ? old : size;
    for (fr_size i = 0; i < copy; i++) p[i] = ((unsigned char *)ptr)[i];
    felix_rt_free(ptr);
    return p;
}

void felix_rt_heap_stats(struct felix_heap_stats *out) {
    if (!out) return;
    fr_lock();
    *out = stats;
    fr_unlock();
}
