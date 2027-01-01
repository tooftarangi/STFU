# v0.1.1 validation

## Console confirmation

The user confirmed that the final suppression ELF works on firmware 14.23 with
Kstuff and Payload Manager. This is a user report for one setup, not a claim that
all firmware versions or loader combinations were tested. Restore behavior on
the console and rest-mode survival remain unverified. The assistant did not
connect to or execute payloads on the console.

## Exact payloads

| File | Bytes | SHA-256 |
|---|---:|---|
| STFU.elf | 304808 | `0c3e6f2cfc4fbbdd4e0ebd11fd7de971ac6eb51334d11a63e15fc55c2e7e1e93` |
| STFU-restore.elf | 304024 | `4d19e98ff18ed048e84976b017d51648b63eec1e237693222431b9f21acb52c1` |

The release publishes these exact existing build outputs. Packaging does not
recompile or execute either ELF.

## Local checks

- Both payloads compiled and linked successfully with the existing Zig 0.13.0
  and PS5 Payload SDK v0.50 tools. The runtime is compiled from vendored source.
- Both passed x86-64 ELF PIE, executable entry point, 16 KB load alignment,
  dependency and relocation checks.
- Both passed static checks of loader-stack preservation, saved stack storage
  outside BSS, absence of the old UD2 bytes in the CRT entry, and startup markers.
- The suppression ELF contains descriptor scanner revision 3 and the corrected
  raw syscall helper. The unsupported kern.proc.filedesc request is absent.
- PowerShell scripts passed syntax checks.
- The 416-byte bitmap-filter layout was checked. The expanded native regression
  harness compiled with `-Wall -Wextra -Werror`, but was not executed for v0.1.1.

The eight execution tests reported for v0.1.0 apply to that older filter only.
They are not recorded as passing tests for v0.1.1.
