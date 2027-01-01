# STFU (experimental)

Lightweight standalone ELF payloads that suppress PS5 debug notification pop-ups,
with a companion restore payload. Intended target: firmware 14.23 with Kstuff
standalone and an ELF loader. No etaHEN, OnionHEN or nexHEN installation is required.

**Download:** [v0.1.0 experimental release](https://github.com/tooftarangi/STFU/releases/tag/v0.1.0).
Choose `STFU.elf` to suppress notifications or `STFU-restore.elf` to restore them.
`STFU-v0.1.0.zip` includes both payloads, source, scripts and third-party source.

**Built and tested locally, but NOT tested on a PS5. Firmware 14.23 compatibility
is unconfirmed. A ShellUI hook can crash or restart the console UI.**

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
No payload was sent to the console during development.

Successful stdout messages are `STFU: filter installed` or `STFU: debug
notifications suppressed/restored`. ELF transfer success alone does not establish
payload success. Some loaders do not relay stdout. If nothing changes, retain the
loader output and report the exact debug popup text and Kstuff build.

## Behavior

The installer finds `SceShellUI`, resolves `read`, `_read` and `fstat`, and locates
its open `/dev/notification0` descriptor. It accepts only the checked x86-64 read
syscall-wrapper prefix. It refuses unknown hooks, absent/ambiguous descriptors,
failed memory operations and denied executable-memory permissions.

A 281-byte position-independent stub is copied into one 16 KB ShellUI allocation.
When enabled, matching reads from the debug-notification channel are consumed
until a nonmatching result arrives. It suppresses the channel's debug messages,
including useful debug status/error messages; it does not classify text prefixes.
Other descriptors, request sizes, short reads, EOF and errors pass through.
Ordinary PS5 toasts use a separate notification path and are outside this filter.

The installer exits after installing the filter. It runs no daemon, network
listener, polling loop, or persistent autoload. Repeated loading updates the
existing validated filter instead of allocating another one. Active notification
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
./setup-tools.ps1  # only needed when the pinned local tools are absent
./build.ps1
./test.ps1
```

Tools: PS5 Payload SDK v0.50 and Zig 0.13.0. Both downloads are pinned and checked
with SHA-256. The SDK provides the PS5 runtime, headers, libraries and linker
script. Zig compiles freestanding x86-64 objects. Its Linux-target linker driver
is used solely to invoke ELF dynamic linking; host startup and libraries are
disabled. ELF verification rejects host interpreter segments and unexpected
runtime dependencies. The actual dependencies are PS5 `libkernel_sys.sprx` and
`libSceLibcInternal.sprx`.

SDK v0.50 selects kernel layouts using the system process SDK version, not the
displayed firmware string. It includes 14.00/14.10/14.20/14.22 SDK cases. It returns
an error for unrecognized versions during runtime initialization, potentially
before `main` prints anything. No extra 14.23 kernel offsets have been guessed or
patched into this project. Successful local tests do not validate the console's
SDK version, loader ABI, Kstuff permissions, thread behavior or ShellUI read sizes.

Local validation passed eight tests executing the exact assembled stub with the
System V ABI: suppression, restore pass-through, unrelated descriptor, different
request size, short read, error/errno, EOF, and 10,000 notifications without stack
growth. Both final ELFs passed x86-64 PIE, entry-point, 16 KB segment alignment,
dynamic dependency and relocation-type checks. PowerShell scripts passed syntax
parsing. Console integration remains untested.

## Source and license

GPL-3.0-or-later; see `LICENSE`. Full project source and the vendored dependency
are included. The interception approach was informed by
[nexHEN's notification stub](https://github.com/ItsJokerZz/nexHEN/blob/c8c04e5f5341e568cd44eaf33918e67bade279f9/source/common/source/hooks.cpp),
Copyright (C) 2026 ItsJokerZz. This project has its own smaller assembly filter
and installer; nexHEN is not linked or installed.

Vendored [lib-ptrace](https://github.com/ps-payload-dev/lib-ptrace/tree/b2a2d2656392d483903158f4f458aa0ee6601abd)
is based on John Tornblom's helpers and retains its copyright notices. Local
changes expose thread enumeration and use the SDK v0.50 `ptrace` wrapper in
place of the newer SDK's variadic `syscall`. The GPL SDK runtime is statically
linked; its source archive is included as `third-party/sdk-v0.50-source.zip`,
and the upstream source is available at
[PS5 Payload SDK v0.50](https://github.com/ps5-payload-dev/sdk/tree/v0.50).
