/* SPDX-License-Identifier: GPL-3.0-or-later
 * Standalone debug notification filter. Experimental; installation unconfirmed.
 * The read interception approach is informed by nexHEN's notify stub,
 * Copyright (C) 2026 ItsJokerZz, GPL-3.0-or-later.
 */
#include <errno.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/syscall.h>
#include <sys/user.h>
#include <ps5/kernel.h>
#include <ps5/klog.h>
#include "ptrace.h"
#include "filter-state.h"

/* The stock loader may not relay stdout. Mirror installer results to klog. */
#define puts(message) (klog_puts(message), puts(message))
#define printf(...) (klog_printf(__VA_ARGS__), printf(__VA_ARGS__))
#define perror(message) (klog_perror(message), perror(message))

#ifndef QUIET_RESTORE
#define QUIET_RESTORE 0
#endif
#define PAGE 0x4000
#define STATE STFU_STATE_OFFSET
#define SCRATCH 0x1000
extern const unsigned char quiet_stub[], quiet_stub_end[];
static const unsigned char read_prefix[] = {
    0x48,0xc7,0xc0,0x03,0,0,0,0x49,0x89,0xca,0x0f,0x05
};
/* Firmware 14.23 libkernel's cancellation-aware read entry. The filter calls
 * the separately verified _read syscall wrapper and needs no trampoline. */
static const unsigned char cancel_read_prefix[] = {
    0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x54,0x53,0x41,0x89,0xff
};

static pid_t shellui(void) {
    int mib[] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t size = 0;
    if (sysctl(mib, 4, NULL, &size, NULL, 0)) { perror("STFU: process query size"); return -1; }
    size += 16 * sizeof(struct kinfo_proc);
    struct kinfo_proc *list = malloc(size);
    if (!list) return -1;
    pid_t found = -1;
    if (!sysctl(mib, 4, list, &size, NULL, 0)) {
        const size_t needed = offsetof(struct kinfo_proc, ki_comm) + sizeof(list->ki_comm);
        for (size_t offset = 0; size - offset >= needed;) {
            struct kinfo_proc *ki = (struct kinfo_proc *)((unsigned char *)list + offset);
            if (ki->ki_structsize < (int)needed || (size_t)ki->ki_structsize > size - offset) {
                puts("STFU: invalid process record size"); found = -1; break;
            }
            if (!strncmp(ki->ki_comm, "SceShellUI", sizeof(ki->ki_comm))) {
                if (found != -1) { found = -1; break; }
                found = ki->ki_pid;
            }
            offset += ki->ki_structsize;
        }
    } else perror("STFU: process query");
    free(list);
    return found;
}

static int readback(pid_t pid, intptr_t addr, const void *expected, size_t n) {
    unsigned char buf[512];
    if (n > sizeof(buf)) return -1;
    return pt_copyout(pid, addr, buf, n) || memcmp(buf, expected, n) ? -1 : 0;
}

static int device_fds(pid_t pid, intptr_t scratch, struct stfu_state *state) {
    struct stat device, info;
    if (stat("/dev/notification0", &device)) {
        perror("STFU: descriptor scan stat /dev/notification0");
        return -1;
    }
    if (!S_ISCHR(device.st_mode)) {
        printf("STFU: notification0 is not a character device: mode=0%o\n",
               (unsigned)device.st_mode);
        return -1;
    }
    /* Probe the remote buffer before any syscall uses it. A positive mmap
     * errno used to be accepted as an address, making every fstat fail. */
    memset(&info, 0xa5, sizeof(info));
    if (pt_copyin(pid, &info, scratch, sizeof(info)) ||
        readback(pid, scratch, &info, sizeof(info))) {
        perror("STFU: descriptor scan scratch memory probe");
        return -1;
    }
    /* Firmware 14.23 explicitly rejects kern.proc.filedesc; use only fstat.
     * The helper now stops at syscall RIP+2, before libkernel's cerror tail. */
    puts("STFU: descriptor scanner revision=3; raw syscall boundary capture");
    printf("STFU: descriptor scan raw fstat stat_size=%lu mode=0%o rdev=0x%lx range=0..1023\n",
           (unsigned long)sizeof(info),
           (unsigned)device.st_mode, (unsigned long)device.st_rdev);
    int successful = 0, rejected = 0, characters = 0;
    for (int fd = 0; fd < STFU_FD_LIMIT; ++fd) {
        /* Raw syscall captures carry/errno on the same LWP. A later __error()
         * call could select another LWP and report the wrong thread's errno. */
        long result = pt_syscall(pid, SYS_fstat, (uint64_t)fd, (uint64_t)scratch,
                                 0ULL, 0ULL, 0ULL, 0ULL);
        if (result == -1 && errno == EINTR)
            result = pt_syscall(pid, SYS_fstat, (uint64_t)fd, (uint64_t)scratch,
                                0ULL, 0ULL, 0ULL, 0ULL);
        if (result == -1 && errno == EBADF) {
            ++rejected;
            continue;
        }
        if (result != 0) {
            int scan_error = errno;
            printf("STFU: descriptor scan aborted at fd=%d fstat_result=%ld errno=%d (%s); no hook installed\n",
                   fd, result, scan_error, strerror(scan_error));
            return -1;
        }
        if (pt_copyout(pid, scratch, &info, sizeof(info))) {
            int copy_error = errno;
            printf("STFU: descriptor scan stat copy failed at fd=%d local_errno=%d\n",
                   fd, copy_error);
            return -1;
        }
        ++successful;
        if (!S_ISCHR(info.st_mode)) continue;
        if (characters < 8)
            printf("STFU: descriptor scan character fd=%d mode=0%o rdev=0x%lx\n",
                   fd, (unsigned)info.st_mode, (unsigned long)info.st_rdev);
        ++characters;
        if (info.st_rdev == device.st_rdev) {
            state->fd_count += stfu_fd_add(state->fds, fd);
            printf("STFU: verified notification descriptor fd=%d\n", fd);
        }
    }
    printf("STFU: descriptor scan complete: successful=%d closed=%d character=%d matches=%d\n",
           successful, rejected, characters, state->fd_count);
    if (!state->fd_count) {
        puts("STFU: no verified notification descriptors in scan; no hook installed");
        return -1;
    }
    return state->fd_count;
}

/* Redirect a reader already stopped inside a verified syscall wrapper. */
static int move_reader(pid_t pid, intptr_t readfn, intptr_t raw,
                       intptr_t page, const struct stfu_state *state) {
    lwpid_t tids[1024];
    int count = pt_quiet_list_threads(pid, tids, 1024);
    int moved = 0;
    if (count < 0 || count >= 1024) return -1;
    for (int i = 0; i < count; ++i) {
        lwpid_t tid = tids[i];
        struct reg r;
        if (tid > 0 && !pt_getregs(tid, &r) && stfu_fd_has(state->fds, (int32_t)r.r_rdi) &&
            r.r_rdx == 0x10000 &&
            (r.r_rip == raw + 10 || r.r_rip == raw + 12 ||
             (readfn && (r.r_rip == readfn + 10 || r.r_rip == readfn + 12)))) {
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
    unsigned char original[14] = {0}, jump[14], rawbytes[12] = {0};
    pid_t pid = shellui();
    if (pid <= 0) { puts("STFU: unique SceShellUI process not found"); return 1; }
    intptr_t fn = pt_resolve(pid, "read"), raw = pt_resolve(pid, "_read");
    printf("STFU: ShellUI pid=%d read=0x%lx _read=0x%lx\n", pid, (unsigned long)fn, (unsigned long)raw);
    if (!fn || !raw || fn == raw || stubsize > SCRATCH) {
        puts("STFU: distinct read/_read exports unavailable"); return 1;
    }
    if (pt_attach(pid)) { perror("STFU: attach"); return 1; }
    if (pt_copyout(pid, fn, original, sizeof(original)) ||
        pt_copyout(pid, raw, rawbytes, sizeof(rawbytes))) {
        perror("STFU: read wrapper inspection"); goto done;
    }
    if (memcmp(rawbytes, read_prefix, sizeof(rawbytes))) {
        printf("STFU: _read prefix %02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x\n",
               rawbytes[0],rawbytes[1],rawbytes[2],rawbytes[3],rawbytes[4],rawbytes[5],
               rawbytes[6],rawbytes[7],rawbytes[8],rawbytes[9],rawbytes[10],rawbytes[11]);
        puts("STFU: unsupported _read wrapper; no hook installed"); goto done;
    }
    if (!memcmp(original, jumphead, sizeof(jumphead))) {
        memcpy(&page, original + 6, sizeof(page));
        struct stfu_state s;
        if (!page || (page & (PAGE - 1)) ||
            readback(pid, page, quiet_stub, STATE) ||
            pt_copyout(pid, page + STATE, &s, sizeof(s)) ||
            memcmp(s.magic, STFU_FILTER_MAGIC, 9) || s.raw != (uint64_t)raw ||
            s.fd_count < 1 || s.fd_count != stfu_fd_count(s.fds) ||
            (s.hide != 0 && s.hide != 1)) {
            puts("STFU: existing read hook is not ours; left untouched"); goto done;
        }
        int32_t hide = !QUIET_RESTORE;
        if (pt_copyin(pid, &hide, page + STATE, sizeof(hide)) ||
            readback(pid, page + STATE, &hide, sizeof(hide))) goto done;
        printf("STFU: debug notifications %s\n", hide ? "suppressed" : "restored");
        rc = 0; goto done;
    }
    if (QUIET_RESTORE) { puts("STFU: no filter installed"); rc = 0; goto done; }
    int direct_read = !memcmp(original, read_prefix, sizeof(read_prefix));
    if (!direct_read && memcmp(original, cancel_read_prefix, sizeof(cancel_read_prefix))) {
        printf("STFU: read prefix %02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x\n",
               original[0],original[1],original[2],original[3],original[4],original[5],
               original[6],original[7],original[8],original[9],original[10],original[11],
               original[12],original[13]);
        puts("STFU: unsupported read wrapper; no hook installed"); goto done;
    }
    page = pt_mmap(pid, 0, PAGE, PROT_READ | PROT_WRITE,
                   MAP_ANON | MAP_PRIVATE, -1, 0);
    if (page <= 0 || (page & (PAGE - 1))) {
        perror("STFU: filter scratch allocation failed or returned an unaligned address");
        page = 0; goto done;
    }
    fresh = 1;
    struct stfu_state s = {.hide = 1, .raw = (uint64_t)raw,
                           .magic = STFU_FILTER_MAGIC};
    if (device_fds(pid, page + SCRATCH, &s) < 0) {
        puts("STFU: notification descriptor discovery failed; no hook installed"); goto done;
    }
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
    int moved = move_reader(pid, direct_read ? fn : 0, raw, page, &s);
    printf("STFU: filter installed; waiting readers moved: %d\n", moved);
    if (moved < 0) puts("STFU: reader migration incomplete; an in-flight popup may appear");
    rc = 0;
done:
    if (fresh && page && !hooked && rc != 0) pt_munmap(pid, page, PAGE);
    if (pt_detach(pid, 0)) { perror("STFU: detach"); rc = 1; }
    return rc;
}
