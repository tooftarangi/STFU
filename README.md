# STFU (experimental)

Lightweight standalone ELF payloads that suppress PS5 debug notification pop-ups,
with a companion restore payload. Intended target: firmware 14.23 with Kstuff
standalone and an ELF loader. No etaHEN, OnionHEN or nexHEN installation is required.

**Download:** [v0.1.1 experimental release](https://github.com/tooftarangi/STFU/releases/tag/v0.1.1).
Choose `STFU.elf` to suppress notifications or `STFU-restore.elf` to restore them.
`STFU-v0.1.1.zip` includes both payloads, source, scripts and third-party source.

**Notification suppression was confirmed working by the user on firmware 14.23
with Kstuff and Payload Manager.** This is one reported setup, not broad firmware
validation. Restore behavior on the console and rest-mode survival remain
unverified. A ShellUI hook can crash or restart the console UI.
See [validation](VALIDATION.md) and [changes](CHANGELOG.md).

## Files and use

* `build/STFU.elf`: enable suppression.
* `build/STFU-restore.elf`: disable suppression.

After your jailbreak and Kstuff are ready, with the ELF loader listening, run
PowerShell from this directory:

```powershell
./send.ps1
```

To restore debug notifications, reopen the ELF loader if necessary and run:

```powershell
./send.ps1 -Mode restore
```

The sender defaults to `192.168.1.100:9021`. Change these with `-ConsoleAddress`
and `-Port`. You can also send either ELF with your existing ELF sender.
The installer exits after setting up the filter; it is not expected to remain
in the active process list. The filter runs inside ShellUI.

Successful stdout messages are `STFU: filter installed` or `STFU: debug
notifications suppressed/restored`. ELF transfer success alone does not establish
payload success. Some loaders do not relay stdout. If nothing changes, retain the
loader output and report the exact debug popup text and Kstuff build.

## Behavior

The installer finds `SceShellUI`, resolves `read` and `_read`, and locates
all verified open `/dev/notification0` descriptors in the supported range
0..1023. Multiple handles for this same device are covered together by a bitmap.
It accepts a checked x86-64 read
syscall-wrapper prefix or the separately checked cancellation-aware read prefix.
It refuses unknown hooks, absent verified descriptors,
failed memory operations and denied executable-memory permissions.

A 416-byte position-independent stub and bitmap state are copied into one 16 KB
ShellUI allocation.
When enabled, matching reads from the debug-notification channel are consumed
until a nonmatching result arrives. It suppresses the channel's debug messages,
including useful debug status/error messages; it does not classify text prefixes.
Other descriptors, request sizes, short reads, EOF and errors pass through.
Ordinary PS5 toasts use a separate notification path and are outside this filter.

Discovery scans descriptors 0..1023 with raw `fstat` to verify character-device
identity against `/dev/notification0`. It does not request `kern.proc.filedesc`,
which the saved firmware 14.23 log explicitly rejects. The scratch buffer is
probed before scanning. Each raw syscall is stopped immediately at instruction
RIP+2; its result and carry flag are captured before libkernel's error-handler
tail can convert the result and write the target thread's errno. Only `EBADF`
(closed handles) is skipped, `EINTR` is retried once, and other errors abort with
their code. No thread-local errno is guessed from a later call on another thread.
The bitmap is a snapshot at installation, not a tracker of later descriptor
opens/closes. The bounded scan can still stall ShellUI while attached.

The installer exits after installing the filter. It runs no daemon, network
listener, polling loop, or persistent autoload. Repeated loading updates the
existing validated filter of the same version instead of allocating another one.
Older single-descriptor hooks are left untouched; reboot to remove one before
changing filter versions. Their matching restore build can disable suppression
without removing the old hook. Active notification
reader threads are redirected when their register state matches the verified
wrapper. If migration is unavailable, an in-flight popup can still appear.

The restore ELF changes the filter's enable flag to pass-through. It deliberately
keeps the tiny allocation and hook valid for threads that may still be executing
there. Restarting ShellUI or rebooting removes the hook and allocation entirely.
Suppression must then be enabled again. Rest-mode survival is untested. No files
are written on the console and no firmware is changed. Kernel access helpers and
temporary caller authority changes are supplied by the SDK/lib-ptrace; they
require compatible loader arguments and existing jailbreak permissions.

## Build and validation (Windows x64)

```powershell
./setup-tools.ps1  # downloads tools; only needed when local tools are absent
./build.ps1
./test.ps1
```

Tools: PS5 Payload SDK v0.50 and Zig 0.13.0. Both downloads are pinned and checked
with SHA-256. The SDK provides the PS5 runtime, headers, libraries and linker
script. Zig compiles freestanding x86-64 objects. Its Linux-target linker driver
is used solely to invoke ELF dynamic linking; host startup and libraries are
disabled. ELF verification rejects host interpreter segments and unexpected
runtime dependencies. The actual dependencies are PS5 `libkernel_sys.sprx` and
`libSceLibcInternal.sprx` (the current build also links `libSceNet`).

Build and test scripts first use this project's `tools` directory, then existing
tools under the sibling `ps5-debug-quiet/tools` directory. Explicit `-Sdk` and
`-Zig` arguments override discovery (`test.ps1` accepts `-Zig`). Discovery does
not download or execute tools; running a build or test script does execute them.
The standard build compiles and links `ptrace_syscall.S` into both payloads.
The build compiles the runtime from `vendor/sdk-runtime` through
`build-runtime.ps1`, instead of linking the SDK's precompiled `crt1.o`.

SDK v0.50 selects kernel layouts using the system process SDK version, not the
displayed firmware string. The source-built runtime adds SDK case `0x14230000`
using the existing 14.xx layout mapping from the newer locally available SDK;
no offsets were invented. It logs startup stages with `[STFU-BOOT]` and returns
initialization errors to the loader without using incomplete kernel/libc state
or an explicit trap. Other unknown SDK versions still return an error.
See [runtime provenance](vendor/sdk-runtime/SOURCE.md). Local builds and static
checks do not validate loader ABI, permissions, thread behavior or read sizes.

`verify-startup.ps1` reads the linked ELF to check the stack-preserving entry
wrapper, stack backup outside BSS, absence of the old UD2 trap bytes in the CRT
entry, and the runtime logging marker. It does not execute the payload. Both
standard ELFs pass this check and `verify-elf.ps1`.

The v0.1.1 ELFs passed x86-64 PIE, entry-point, 16 KB segment alignment,
dependency, relocation and startup checks. PowerShell scripts passed syntax
parsing. The expanded native harness compiles with warnings treated as errors
and covers both notification handles, bitmap boundaries, pass-through, restore,
errno, EOF and long runs. It was not executed for this release; the eight passing
execution tests recorded for v0.1.0 do not validate the new bitmap filter.
The user subsequently confirmed that the final v0.1.1 suppression ELF works on
their console. See [VALIDATION.md](VALIDATION.md) for exact hashes and limits.

## Source and license

GPL-3.0-or-later; see `LICENSE`. Full project source and the vendored dependency
are included. The interception approach was informed by
[nexHEN's notification stub](https://github.com/ItsJokerZz/nexHEN/blob/c8c04e5f5341e568cd44eaf33918e67bade279f9/source/common/source/hooks.cpp),
Copyright (C) 2026 ItsJokerZz. This project has its own smaller assembly filter
and installer; nexHEN is not linked or installed.

Vendored [lib-ptrace](https://github.com/ps-payload-dev/lib-ptrace/tree/b2a2d2656392d483903158f4f458aa0ee6601abd)
is based on John Tornblom's helpers and retains its copyright notices. Local
changes expose thread enumeration and route ptrace through the runtime's
libkernel syscall site using `ptrace_syscall.S`. The GPL SDK runtime is statically
linked; its source archive is included as `third-party/sdk-v0.50-source.zip`,
and the upstream source is available at
[PS5 Payload SDK v0.50](https://github.com/ps5-payload-dev/sdk/tree/v0.50).
