# STFU v0.1.1 — Experimental

Fixes startup and notification descriptor discovery. The user confirmed that
notification suppression now works on firmware 14.23 with Kstuff and Payload
Manager. This confirmation applies to one setup; restore behavior on the console
and rest-mode survival remain unverified.

Changes:

- Compile the patched SDK runtime from source, including the existing SDK
  0x14230000 layout mapping and clean startup error returns.
- Suppress reads from all verified notification-device handles using a bitmap,
  including the observed pair of descriptors 39 and 93.
- Capture raw syscall results and carry immediately after the syscall
  instruction, before libkernel's error handler changes them. Closed descriptors
  no longer abort discovery with a missing errno.
- Validate scratch memory and remove the unsupported kern.proc.filedesc request.
- Include startup logging, improved diagnostics, local tool discovery and the
  complete patched runtime source.

Downloads:

- `STFU.elf`: enable suppression; 304,808 bytes.
- `STFU-restore.elf`: switch the matching filter to pass-through; 304,024 bytes.
- `STFU-v0.1.1.zip`: both ELFs, full project source, scripts, license and SDK
  source archive.
- `SHA256SUMS.txt`: checksums for the ELFs and release ZIP.

STFU exits after installing its filter, so it does not remain in the active
process list. Confirm success through `STFU: filter installed` or
`STFU: debug notifications suppressed` in loader/kernel output. Upload success
alone does not prove installation.

The filter stays in a 16 KB ShellUI allocation. Restore disables suppression;
rebooting removes the hook. Older filter versions require their matching restore
payload or a reboot; reboot before installing a different filter version.

Local validation: both ELFs passed layout, dependency, relocation and static
startup checks. The expanded native regression harness compiled but was not
executed for this release. See `VALIDATION.md` for details. No console connection
was made by the assistant; console confirmation was supplied by the user.
