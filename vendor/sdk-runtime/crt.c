/* Copyright (C) 2024 John Törnblom

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 3, or (at your option) any
later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; see the file COPYING. If not, see
<http://www.gnu.org/licenses/>.  */

#include "kernel.h"
#include "klog.h"
#include "patch.h"
#include "payload.h"
#include "rtld.h"
#include "rtld_dlfcn.h"
#include "rtld_payload.h"
#include "syscall.h"


/**
 * Dependencies provided by the ELF linker.
 **/
extern unsigned char __bss_start[] __attribute__((weak));
extern unsigned char __bss_end[] __attribute__((weak));


/**
 * Entry point to the main program.
 **/
extern int main(int argc, char* argv[], char *envp[]);


/**
 * Remember the args passed to _start and the cpu state.
 **/
static payload_args_t* payload_args = 0;
static void* jmpbuf[32];

/* Log without libc or the runtime symbol resolver: startup may be incomplete.
 * Call only after __crt_syscall_init has established the libkernel syscall site. */
extern unsigned int kernel_get_fw_version(void);
static void stfu_boot_log(const char *label, unsigned int value) {
  char buf[160];
  unsigned i = 0;
  const char *prefix = "<118>[STFU-BOOT] ";
  while (*prefix && i < 100) buf[i++] = *prefix++;
  while (*label && i < 120) buf[i++] = *label++;
  buf[i++] = '='; buf[i++] = '0'; buf[i++] = 'x';
  for (int shift = 28; shift >= 0; shift -= 4)
    buf[i++] = "0123456789abcdef"[(value >> shift) & 15];
  buf[i++] = '\n';
  buf[i] = 0;
  __crt_syscall(0x259, 7, buf, 0);
}


/**
 * Initialize payload runtime.
 **/
static int
payload_init(payload_args_t *args) {
  int *__isthreaded = 0;
  int error = 0;

  if((error=__crt_syscall_init(args))) {
    return error;
  }
  stfu_boot_log("runtime_revision", 0x20270101);
  stfu_boot_log("system_sdk", kernel_get_fw_version());
  if(!args->rwpipe || !args->rwpair) {
    stfu_boot_log("loader_args_error", (unsigned)-22);
    return -22;
  }
  if((error=__kernel_init(args))) {
    stfu_boot_log("kernel_init_error", (unsigned)error);
    return error;
  }
  if((error=__klog_init())) {
    stfu_boot_log("klog_init_error", (unsigned)error);
    return error;
  }

  if(!KERNEL_DLSYM(0x2, __isthreaded)) {
    stfu_boot_log("libc_init_error", (unsigned)-1);
    klog_puts("Unable to resolve the symbol '__isthreaded'");
    return -1;
  }
  *__isthreaded = 1;

  if((error=__patch_init())) {
    stfu_boot_log("patch_init_error", (unsigned)error);
    klog_puts("Unable to initialize patches");
    return error;
  }
  if((error=__rtld_init())) {
    stfu_boot_log("rtld_init_error", (unsigned)error);
    klog_puts("Unable to initialize rtld");
    return error;
  }

  return 0;
}


/**
 * Run the payload.
 **/
static int
payload_run(void) {
  const char* __progname = 0;
  char** (*getargv)(void) = 0;
  int (*getargc)(void) = 0;
  rtld_lib_t* lib = 0;
  char** environ = 0;
  char** argv = 0;
  int argc = 0;
  int err = 0;

  if((KERNEL_DLSYM(0x1, getargc) || KERNEL_DLSYM(0x2001, getargc)) &&
     (KERNEL_DLSYM(0x1, getargv) || KERNEL_DLSYM(0x2001, getargv))) {
    argc = getargc();
    argv = getargv();
  }

  if(!(KERNEL_DLSYM(0x1, environ))) {
    if(!(KERNEL_DLSYM(0x2001, environ))) {
      environ = 0;
    }
  }

  if(!(KERNEL_DLSYM(0x1, __progname))) {
    if(!(KERNEL_DLSYM(0x2001, __progname))) {
      __progname = "";
    }
  }

  if(!(lib=__rtld_payload_new(__progname))) {
    return -1;
  }

  __rtld_dlfcn_setroot(lib);
  if((err=__rtld_lib_open(lib))) {
    __rtld_lib_destroy(lib);
    return err;
  }

  // run .init constructors
  if((err=__rtld_lib_init(lib, argc, argv, environ))) {
    __rtld_lib_close(lib);
    __rtld_lib_destroy(lib);
    return err;
  }

  // run the actual payload
  err = main(argc, argv, environ);
  if(payload_args->payloadout) {
    *payload_args->payloadout = err;
  }

  // run .fini destructors
  if((err=__rtld_lib_fini(lib))) {
    __rtld_lib_close(lib);
    __rtld_lib_destroy(lib);
    return err;
  }

  err = __rtld_lib_close(lib);
  __rtld_lib_destroy(lib);

  return err;
}


/**
 * Terminate the payload.
 **/
static int
payload_terminate(void) {
  void (*exit)(int) = 0;
  int exit_code = 0;

  // we are running inside a hijacked process, just return
  if(kernel_dynlib_dlsym(-1, 0x2001, "sceKernelDlsym")) {
    return exit_code;
  }

  if(payload_args->payloadout) {
    exit_code = *payload_args->payloadout;
  }

  // resolve and run exit
  if(KERNEL_DLSYM(0x2, exit)) {
    exit(exit_code);
  }

  // If exit is unavailable or returns, let _start restore the loader's stack.
  stfu_boot_log("exit_return", (unsigned)exit_code);
  return exit_code;
}


/**
 * Exit the payload by transfering the flow of control back to _start().
 **/
void
payload_exit(int exit_code) {
  if(payload_args->payloadout) {
    *payload_args->payloadout = exit_code;
  }
  __builtin_longjmp(jmpbuf, 1);
}


/**
 * Provide a convenience function for accessing the payload args.
 **/
payload_args_t*
payload_get_args(void) {
  return payload_args;
}


/**
 * Entry-point invoked by the ELF loader.
 **/
int
__crt_start(payload_args_t *args) {
  int err;

  // clear .bss section
  for(unsigned char* bss=__bss_start; bss<__bss_end; bss++) {
    *bss = 0;
  }

  payload_args = args;

  // The resolver is the only facility available before runtime initialization.
  if(!args || !args->sys_dynlib_dlsym) {
    if(args && args->payloadout) {
      *args->payloadout = -22;
    }
    return -22;
  }

  // init payload runtime
  if((err=payload_init(args))) {
    if(args->payloadout) {
      *args->payloadout = err;
    }
    // Kernel symbol lookup and libc teardown require successful initialization.
    // Returning also preserves the error when the loader has no payloadout.
    return err;
  }

  // run payload
  if(!__builtin_setjmp(jmpbuf)) {
    if((err=payload_run())) {
      if(args->payloadout) {
	*args->payloadout = err;
      }
    }
  }

  // terminate payload
  return payload_terminate();
}
