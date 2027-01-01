# STFU v0.1.0 — Experimental

Standalone PS5 debug-notification suppression with a companion restore payload.
No etaHEN, OnionHEN or nexHEN dependency. Intended for Kstuff standalone on firmware
14.23 with a compatible ELF loader.

**Not tested on a PS5. Firmware 14.23 compatibility is unverified. A ShellUI hook
may crash or restart the console UI.**

Downloads:

- `STFU.elf`: enable suppression.
- `STFU-restore.elf`: disable suppression.
- `STFU-v0.1.0.zip`: both ELFs, full project source, build/send/test scripts,
  license and third-party source archive.
- `SHA256SUMS.txt`: checksums for the ELFs and release ZIP.

The filter remains in one 16 KB ShellUI allocation after the installer exits.
Restore mode switches it to pass-through; rebooting removes the hook entirely.

Local validation: eight execution tests passed, including unrelated reads,
errors/errno, restore mode, and 10,000 consecutive notifications without stack
growth. Both ELFs passed layout, dependency and relocation checks. PowerShell
scripts passed syntax parsing. No payload was sent to a console during development.
