/* SPDX-License-Identifier: GPL-3.0-or-later
 * Standalone debug notification filter. Experimental; no on-console validation.
 * The read interception approach is informed by nexHEN's notify stub,
 * Copyright (C) 2026 ItsJokerZz, GPL-3.0-or-later.
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <ps5/kernel.h>
#include "ptrace.h"

#ifndef QUIET_RESTORE
#define QUIET_RESTORE 0
#endif
#define PAGE 0x4000
#define STATE 0x100
#define SCRATCH 0x1000
extern const unsigned char quiet_stub[], quiet_stub_end[];
struct state { int32_t hide, fd; uint64_t raw; char magic[9]; };
static const unsigned char read_prefix[] = {
    0x48,0xc7,0xc0,0x03,0,0,0,0x49,0x89,0xca,0x0f,0x05
};

static pid_t shellui(void) {
    int mib[] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t size = 0;
    if (sysctl(mib, 4, NULL, &size, NULL, 0)) return -1;
    size += 16 * sizeof(struct kinfo_proc);
    struct kinfo_proc *list = malloc(size);
    if (!list) return -1;
    pid_t found = -1;
    if (!sysctl(mib, 4, list, &size, NULL, 0)) {
        for (size_t i = 0; i < size / sizeof(*list); ++i) {
            if (!strcmp(list[i].ki_comm, "SceShellUI")) {
                if (found != -1) { found = -1; break; }
                found = list[i].ki_pid;
            }
        }
    }
    free(list);
    return found;
}

static int readback(pid_t pid, intptr_t addr, const void *expected, size_t n) {
    unsigned char buf[512];
    if (n > sizeof(buf)) return -1;
    return pt_copyout(pid, addr, buf, n) || memcmp(buf, expected, n) ? -1 : 0;
}

static int device_fd(pid_t pid, intptr_t scratch) {
    struct stat device, info;
    intptr_t fn = pt_resolve(pid, "fstat");
    if (!fn || stat("/dev/notification0", &device)) return -1;
    int found = -1;
    for (int fd = 0; fd < 1024; ++fd) {
        uint64_t args[6] = {(uint64_t)fd, (uint64_t)scratch, 0,0,0,0};
        intptr_t result;
        if (pt_call(pid, fn, args, &result)) return -1;
        if (result || pt_copyout(pid, scratch, &info, sizeof(info))) continue;
        if (S_ISCHR(info.st_mode) && info.st_rdev == device.st_rdev) {
            if (found >= 0) return -1; /* Ambiguous descriptor: leave UI alone. */
            found = fd;
        }
    }
    return found;
}

/* Redirect a reader already stopped inside a verified syscall wrapper. */
static int move_reader(pid_t pid, intptr_t readfn, intptr_t raw,
                       intptr_t page, int fd) {
    lwpid_t tids[1024];
    int count = pt_quiet_list_threads(pid, tids, 1024);
    int moved = 0;
    if (count < 0 || count >= 1024) return -1;
    for (int i = 0; i < count; ++i) {
        lwpid_t tid = tids[i];
        struct reg r;
        if (tid > 0 && !pt_getregs(tid, &r) && (int32_t)r.r_rdi == fd &&
            r.r_rdx == 0x10000 &&
            (r.r_rip == raw + 10 || r.r_rip == raw + 12 ||
             r.r_rip == readfn + 10 || r.r_rip == readfn + 12)) {
            r.r_rip = page;
            if (pt_setregs(tid, &r)) return -1;
            ++moved;
        }
    }
    return moved;
}

int main(void) {
    int rc = 1, hooked = 0, fresh = 0;
    intptr_t page = 0;
    const size_t stubsize = (size_t)(quiet_stub_end - quiet_stub);
    const unsigned char jumphead[6] = {0xff,0x25,0,0,0,0};
    unsigned char original[14], jump[14], rawbytes[12];
    pid_t pid = shellui();
    if (pid <= 0) { puts("STFU: unique SceShellUI process not found"); return 1; }
    intptr_t fn = pt_resolve(pid, "read"), raw = pt_resolve(pid, "_read");
    if (!fn || !raw || fn == raw || stubsize > SCRATCH) {
        puts("STFU: distinct read/_read exports unavailable"); return 1;
    }
    if (pt_attach(pid)) { perror("STFU: attach"); return 1; }
    if (pt_copyout(pid, fn, original, sizeof(original)) ||
        pt_copyout(pid, raw, rawbytes, sizeof(rawbytes)) ||
        memcmp(rawbytes, read_prefix, sizeof(rawbytes))) {
        puts("STFU: unsupported _read wrapper; no hook installed"); goto done;
    }
    if (!memcmp(original, jumphead, sizeof(jumphead))) {
        memcpy(&page, original + 6, sizeof(page));
        struct state s;
        if (!page || (page & (PAGE - 1)) ||
            readback(pid, page, quiet_stub, STATE) ||
            pt_copyout(pid, page + STATE, &s, sizeof(s)) ||
            memcmp(s.magic, "ps5quiet", 9) || s.raw != (uint64_t)raw ||
            s.fd < 0 || s.fd >= 1024 || (s.hide != 0 && s.hide != 1)) {
            puts("STFU: existing read hook is not ours; left untouched"); goto done;
        }
        int32_t hide = !QUIET_RESTORE;
        if (pt_copyin(pid, &hide, page + STATE, sizeof(hide)) ||
            readback(pid, page + STATE, &hide, sizeof(hide))) goto done;
        printf("STFU: debug notifications %s\n", hide ? "suppressed" : "restored");
        rc = 0; goto done;
    }
    if (QUIET_RESTORE) { puts("STFU: no filter installed"); rc = 0; goto done; }
    if (memcmp(original, read_prefix, sizeof(read_prefix))) {
        puts("STFU: unsupported read wrapper; no hook installed"); goto done;
    }
    page = pt_mmap(pid, 0, PAGE, PROT_READ | PROT_WRITE,
                   MAP_ANON | MAP_PRIVATE, -1, 0);
    if (!page || page == -1) { page = 0; goto done; }
    fresh = 1;
    int fd = device_fd(pid, page + SCRATCH);
    if (fd < 0) { puts("STFU: unique notification descriptor not found"); goto done; }
    struct state s = {.hide = 1, .fd = fd, .raw = (uint64_t)raw,
                      .magic = "ps5quiet"};
    if (pt_copyin(pid, quiet_stub, page, stubsize) ||
        pt_copyin(pid, &s, page + STATE, sizeof(s)) ||
        readback(pid, page, quiet_stub, STATE) ||
        readback(pid, page + STATE, &s, sizeof(s)) ||
        kernel_mprotect(pid, page, PAGE, PROT_READ | PROT_WRITE | PROT_EXEC)) {
        puts("STFU: filter allocation/protection failed"); goto done;
    }
    memcpy(jump, jumphead, sizeof(jumphead));
    memcpy(jump + 6, &page, sizeof(page));
    /* Kstuff must permit this. If it does not, abort instead of bypassing it. */
    if (kernel_mprotect(pid, fn & ~(intptr_t)(PAGE - 1), PAGE * 2,
                        PROT_READ | PROT_WRITE | PROT_EXEC)) {
        puts("STFU: read page cannot be made writable"); goto done;
    }
    /* Treat even a failed write as possibly partial: restore before detach. */
    hooked = 1;
    if (pt_copyin(pid, jump, fn, sizeof(jump)) || readback(pid, fn, jump, sizeof(jump))) {
        if (!pt_copyin(pid, original, fn, sizeof(original)) &&
            !readback(pid, fn, original, sizeof(original))) hooked = 0;
        puts("STFU: hook write failed; attempted original-byte restoration"); goto done;
    }
    int moved = move_reader(pid, fn, raw, page, fd);
    printf("STFU: filter installed; waiting readers moved: %d\n", moved);
    if (moved < 0) puts("STFU: reader migration incomplete; an in-flight popup may appear");
    rc = 0;
done:
    if (fresh && page && !hooked && rc != 0) pt_munmap(pid, page, PAGE);
    if (pt_detach(pid, 0)) { perror("STFU: detach"); rc = 1; }
    return rc;
}
