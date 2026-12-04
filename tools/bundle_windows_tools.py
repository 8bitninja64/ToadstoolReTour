"""Bundle the first start's tools into a Windows package (tools/package.ps1 runs this): an embeddable
Python and the Zig compiler, pinned and checked against their SHA-256. With them the player's PC needs
no Python, Visual Studio or Windows SDK to compile the game code from the disc.

  python tools/bundle_windows_tools.py <package>/tools [--cache build/standalone-tools]

Writes <tools>/python/ (unpacked), <tools>/zig.zip (kept packed: make_module.ps1 unpacks it into the
work folder for a build and removes it after) and <tools>/bundled-tools.txt (what was bundled; its
presence marks a standalone release).
"""
from pathlib import Path
import argparse
import hashlib
import shutil
import urllib.request
import zipfile

TOOLS = {
    "python": ("https://www.python.org/ftp/python/3.14.10/python-3.14.10-embed-amd64.zip",
               "90905e64a840557d8c1bc4f5b74db3d7ee85e3ffb217611cac1c7813acea4159"),
    "zig": ("https://ziglang.org/download/0.17.1/zig-x86_64-windows-0.17.1.zip",
            "b03f477a1943673e02aca0f570e8030dffd536ce1f45cbc4d3326ec31159562e"),
}


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def fetch(name: str, cache: Path) -> Path:
    url, expected = TOOLS[name]
    archive = cache / (name + ".zip")
    if archive.exists() and sha256(archive) == expected:
        return archive
    temporary = archive.with_suffix(".download")
    print(f"downloading {url}", flush=True)
    urllib.request.urlretrieve(url, temporary)
    if sha256(temporary) != expected:
        temporary.unlink()
        raise RuntimeError(f"{name}: the download does not match its SHA-256")
    temporary.replace(archive)
    return archive


def bundle(destination: Path, cache: Path) -> None:
    cache.mkdir(parents=True, exist_ok=True)
    destination.mkdir(parents=True, exist_ok=True)
    python = fetch("python", cache)
    if (destination / "python").exists():
        shutil.rmtree(destination / "python")
    with zipfile.ZipFile(python) as package:
        package.extractall(destination / "python")
    shutil.copyfile(fetch("zig", cache), destination / "zig.zip")
    (destination / "bundled-tools.txt").write_text(
        "".join(f"{name}: {url}\nSHA-256: {sha}\n" for name, (url, sha) in TOOLS.items()),
        encoding="utf-8", newline="\n")
    print(f"bundled Python and Zig into {destination}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--cache", type=Path, default=Path("build/standalone-tools"))
    args = parser.parse_args()
    bundle(args.destination, args.cache)
