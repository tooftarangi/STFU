# SDK runtime source

The 29 C/header/assembly files in this directory were extracted from the existing
`../../third-party/sdk-v0.50-source.zip` (the `sdk-0.50/crt` directory). Original
GPL-3.0-or-later notices are retained; see the project's LICENSE.

STFU changes:

- `kernel.c`: add only SDK case `0x14230000` to the existing 14.xx layout group.
  This mapping already appears in the locally available SDK revision
  `dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0`; no offsets were invented or changed.
- `crt.c`: startup-stage logging after syscall initialization, null loader-argument
  checks, direct error return on failed initialization, and removal of the
  explicit trap fallback during termination. Failed initialization must not call
  kernel symbol resolution or libc teardown that depends on initialized state.

`_start.S` is unchanged from the archive. It preserves the loader stack in .data,
aligns the call to __crt_start, restores the original stack and returns.

The normal and diagnostic build scripts compile these sources. They do not link
the SDK's precompiled `target/lib/crt1.o` or use sibling diagnostic runtime source.
