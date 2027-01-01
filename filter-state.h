/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef STFU_FILTER_STATE_H
#define STFU_FILTER_STATE_H
#define STFU_STATE_OFFSET 0x100
#define STFU_BITMAP_OFFSET 0x120
#define STFU_FD_LIMIT 1024
#define STFU_FD_WORDS (STFU_FD_LIMIT / 64)
#ifndef __ASSEMBLER__
#include <stddef.h>
#include <stdint.h>
#define STFU_FILTER_MAGIC "stfufds2"
struct stfu_state {
    int32_t hide, fd_count;
    uint64_t raw;
    char magic[9];
    unsigned char reserved[7];
    uint64_t fds[STFU_FD_WORDS];
};
_Static_assert(offsetof(struct stfu_state, raw) == 8, "filter raw offset");
_Static_assert(offsetof(struct stfu_state, fds) == STFU_BITMAP_OFFSET - STFU_STATE_OFFSET,
               "filter bitmap offset");
_Static_assert(sizeof(struct stfu_state) == 160, "filter state size");
static inline int stfu_fd_has(const uint64_t *bits, int fd) {
    return (unsigned)fd < STFU_FD_LIMIT &&
           ((bits[(unsigned)fd / 64] >> ((unsigned)fd % 64)) & 1);
}
/* Return 1 for a new member, 0 for a duplicate, -1 for an unsupported fd. */
static inline int stfu_fd_add(uint64_t *bits, int fd) {
    if ((unsigned)fd >= STFU_FD_LIMIT) return -1;
    if (stfu_fd_has(bits, fd)) return 0;
    bits[(unsigned)fd / 64] |= UINT64_C(1) << ((unsigned)fd % 64);
    return 1;
}
static inline int stfu_fd_count(const uint64_t *bits) {
    int count = 0;
    for (int fd = 0; fd < STFU_FD_LIMIT; ++fd) count += stfu_fd_has(bits, fd);
    return count;
}
#endif
#endif
