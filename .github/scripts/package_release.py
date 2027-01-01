"""Package the checked-in, user-confirmed ELFs without building or running them."""
import hashlib
import json
from pathlib import Path
import subprocess
import zipfile


def digest(data):
    return hashlib.sha256(data).hexdigest()


def main():
    root = Path(__file__).resolve().parents[2]
    release = root / "releases" / "v0.1.1"
    manifest = json.loads((release / "manifest.json").read_text(encoding="utf-8"))
    if manifest["version"] != "v0.1.1":
        raise ValueError("Unexpected release version")
    if set(manifest["files"]) != {"STFU.elf", "STFU-restore.elf"}:
        raise ValueError("Unexpected payload inventory")
    payloads = {}
    for name, expected in manifest["files"].items():
        data = (release / name).read_bytes()
        if len(data) != expected["bytes"] or digest(data) != expected["sha256"]:
            raise ValueError(f"Payload size/hash mismatch: {name}")
        if data[:6] != b"\x7fELF\x02\x01":
            raise ValueError(f"Invalid x86-64 little-endian ELF: {name}")
        payloads[name] = data

    # Include only project source/docs and third-party sources. Local diagnostic
    # logs, workspace notes, tools and historical binary directories are excluded.
    root_files = {
        ".gitignore", "LICENSE", "README.md", "RELEASE_NOTES.md", "CHANGELOG.md",
        "VALIDATION.md", "main.c", "filter.S", "filter-state.h", "ptrace_syscall.S",
        "build.ps1", "build-runtime.ps1", "tool-paths.ps1", "setup-tools.ps1",
        "send.ps1", "test.ps1", "test-filter.c", "verify-elf.ps1", "verify-startup.ps1",
    }
    tracked = subprocess.check_output(["git", "ls-files", "-z"], cwd=root).decode().split("\0")
    source_paths = sorted(path for path in tracked if path and (
        path in root_files or path.startswith("vendor/") or path.startswith("third-party/")
        or path.startswith(".github/")
    ))
    if not root_files.issubset(set(source_paths)):
        raise ValueError("Required project sources missing from tracked files")
    if "third-party/sdk-v0.50-source.zip" not in source_paths:
        raise ValueError("Required SDK source archive missing")
    if "vendor/sdk-runtime/crt.c" not in source_paths:
        raise ValueError("Patched runtime source missing")

    output = root / "out"
    output.mkdir(exist_ok=True)
    for name, data in payloads.items():
        (output / name).write_bytes(data)
    archive = output / "STFU-v0.1.1.zip"
    contents = {path: (root / path).read_bytes() for path in source_paths}
    contents.update({f"build/{name}": data for name, data in payloads.items()})
    contents["build/validation.txt"] = (root / "VALIDATION.md").read_bytes()
    contents["SHA256SUMS.txt"] = "".join(
        f"{digest(data)}  build/{name}\n" for name, data in sorted(payloads.items())
    ).encode()
    with zipfile.ZipFile(archive, "w") as package:
        for path, data in sorted(contents.items()):
            entry = zipfile.ZipInfo(f"STFU/{path}", date_time=(2027, 1, 1, 0, 0, 0))
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            entry.compress_type = zipfile.ZIP_DEFLATED
            package.writestr(entry, data, compresslevel=9)
    assets = [output / name for name in payloads] + [archive]
    (output / "SHA256SUMS.txt").write_text("".join(
        f"{digest(path.read_bytes())}  {path.name}\n" for path in sorted(assets)
    ), encoding="utf-8")
    print(f"Verified and packaged {len(payloads)} payloads and {len(source_paths)} source files.")
    print((output / "SHA256SUMS.txt").read_text())


if __name__ == "__main__":
    main()
