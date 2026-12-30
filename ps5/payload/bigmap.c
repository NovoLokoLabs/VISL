/* Memory for a big mod: blocks from the game's own allocator, seen a second time in a range of addresses of our own, so
   pages the mod never reads need no memory. Position independent, no data, no library. Every refusal ends it with the
   step where it stopped. */
#include "bigmap.h"
#define P 0x3fffull
uint64_t big_map(struct big_msg *m) {
    typedef void *(*alloc_t)(void *, uint64_t, uint64_t);
    typedef int (*query_t)(const void *, int, void *, uint64_t);
    typedef int (*reserve_t)(void **, uint64_t, int, uint64_t);
    typedef int (*map_t)(void **, uint64_t, int, int, int64_t, uint64_t);
    uint64_t need = 0, size;
    for (uint32_t i = 0; i < m->n_run; i++) need += m->run[i].n;
    m->step = 1;
    size = need;
    while (need) {
        if (size > need) size = need;
        uint64_t b = (uint64_t)((alloc_t)m->alloc)((void *)m->self, size, 0x4000);
        if (!b) {
            if (size <= 0x100000 || m->n_got >= 16) return m->step;
            size = (size / 2 + P) & ~P;
            if (size < 0x100000) size = 0x100000;
            continue;
        }
        if (m->n_got >= 16) return m->step;
        m->got[m->n_got].at = b;
        m->got[m->n_got++].n = size;
        if (b & P) {
            m->step = 2;
            return 2;
        }
        need -= size;
    }
    m->step = 3;
    for (uint32_t i = 0; i < m->n_got; i++)
        for (uint64_t a = m->got[i].at, e = a + m->got[i].n;
             a < e;) { /* is it memory that can be seen twice? nothing is changed before that is sure */
            m->err = ((query_t)m->query)((void *)a, 0, &m->info, 72);
            if (m->err || m->info.start > a || m->info.end <= a || !(m->info.flags & 2)) return m->step;
            a = m->info.end;
        }
    m->step = 4;
    void *at = (void *)m->want;
    m->err = ((reserve_t)m->reserve)(&at, m->span, 0, 0x200000);
    if (m->err || !at) return m->step;
    m->at = (uint64_t)at;
    m->step = 5;
    uint32_t g = 0;
    uint64_t used = 0;
    for (uint32_t i = 0; i < m->n_run; i++)
        for (uint64_t o = 0; o < m->run[i].n;) {
            const uint64_t a = m->got[g].at + used;
            m->err = ((query_t)m->query)((void *)a, 0, &m->info, 72);
            if (m->err || !(m->info.flags & 2) || m->n_part >= BIG_PARTS) return m->step;
            uint64_t n = m->run[i].n - o;
            if (n > m->got[g].n - used) n = m->got[g].n - used;
            if (n > m->info.end - a) n = m->info.end - a;
            void *to = (void *)(m->at + m->run[i].at + o);
            void *const was = to;
            m->err = ((map_t)m->map)(&to, n, 3, 0x10, (int64_t)(m->info.offset + (a - m->info.start)), 0);
            if (m->err || to != was) return m->step;
            m->part[m->n_part].at = (uint64_t)to;
            m->part[m->n_part++].n = n;
            o += n;
            used += n;
            if (used == m->got[g].n) {
                g++;
                used = 0;
            }
        }
    m->step = 0;
    return 0;
}
