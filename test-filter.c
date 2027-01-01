/* SPDX-License-Identifier: GPL-3.0-or-later
 * Execute the exact assembled filter on Windows using the System V ABI.
 * No console connection or system-process modification is performed.
 */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
typedef int64_t (__attribute__((sysv_abi)) *readfn)(int, void *, uint64_t);
static int calls, remaining;
static int64_t first, last;
static int64_t __attribute__((sysv_abi)) mock_read(int fd, void *buf, uint64_t n) {
    (void)fd; (void)buf; (void)n;
    ++calls;
    errno = 77;
    return remaining-- > 0 ? first : last;
}
static unsigned char *code;
static void check(const char *name, int hide, int fd, uint64_t n,
                  int repeat, int64_t initial, int64_t final,
                  int64_t expected, int expected_calls) {
    memcpy(code+0x100, &hide, 4);
    int filter_fd = 42;
    memcpy(code+0x104, &filter_fd, 4);
    readfn raw = mock_read;
    memcpy(code+0x108, &raw, 8);
    calls = 0; remaining = repeat; first = initial; last = final;
    char buf[16];
    int64_t result = ((readfn)code)(fd, buf, n);
    if (result != expected || calls != expected_calls || errno != 77) {
        fprintf(stderr,"FAIL %s: result=%lld calls=%d errno=%d\n",
                name,(long long)result,calls,errno);
        exit(1);
    }
    printf("PASS %s\n",name);
}
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *f = fopen(argv[1],"rb");
    if (!f) return 2;
    code = VirtualAlloc(NULL, 0x4000, MEM_RESERVE|MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!code || fread(code,1,0x4000,f) != 281) return 2;
    fclose(f);
    check("suppression",1,42,0x10000,1,0xc30,5,5,2);
    check("restore pass-through",0,42,0x10000,1,0xc30,5,0xc30,1);
    check("other descriptor",1,41,0x10000,1,0xc30,5,0xc30,1);
    check("other request size",1,42,0x2000,1,0xc30,5,0xc30,1);
    check("short read",1,42,0x10000,1,0xc2f,5,0xc2f,1);
    check("error and errno",1,42,0x10000,1,-1,5,-1,1);
    check("EOF",1,42,0x10000,1,0,5,0,1);
    check("10000 notifications without stack growth",1,42,0x10000,10000,0xc30,5,5,10001);
    VirtualFree(code,0,MEM_RELEASE);
    return 0;
}
