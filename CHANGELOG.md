# Changelog

## v0.1.1

User-confirmed notification suppression on firmware 14.23 with Kstuff and Payload
Manager. Replaces the earlier unverified release with the working suppression
ELF while preserving the experimental status.

- Source-built SDK runtime with SDK 0x14230000 support and safe startup failure
  returns instead of trapping during incomplete teardown.
- Bitmap filter for multiple verified notification-device descriptors.
- Raw syscall results captured at the syscall instruction boundary, with errno
  preserved through register restoration.
- Scratch-memory validation, bounded scanning, clearer errors and removal of
  unsupported descriptor-enumeration requests.
- Complete patched runtime source, syscall assembly helper, startup verifier,
  expanded regression harness and local build-tool discovery.

## v0.1.0

Initial experimental release. Historical local filter execution tests passed;
console compatibility had not been established.
