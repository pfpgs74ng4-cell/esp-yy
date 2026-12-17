#!/usr/bin/env python3
"""Use the dependency manifest to prepare and verify build dependencies."""
import argparse
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
import sys
import tempfile
from urllib.parse import urlparse

ROOT = Path(__file__).resolve().parent


def load_manifest(path=ROOT / "manifest.json"):
    with path.open(encoding="utf-8") as file:
        manifest = json.load(file)
    for name in ("esp_idf", "micropython"):
        source = manifest[name]
        if not re.fullmatch(r"v[0-9]+(?:\.[0-9]+)+(?:[A-Za-z0-9._-]*)", source["version"]):
            raise ValueError(f"Invalid {name} version")
        if not re.fullmatch(r"[0-9a-f]{40}", source["commit"]):
            raise ValueError(f"Invalid {name} commit")
        validate_url(source["url"], name)
    submodules = manifest["micropython"]["submodules"]
    if not isinstance(submodules, list) or not all(
        isinstance(path, str) and path and "\\" not in path
        and not PurePosixPath(path).is_absolute()
        and ".." not in PurePosixPath(path).parts
        for path in submodules
    ):
        raise ValueError("Invalid MicroPython submodule paths")
    wheel = manifest["windows_mpy_cross"]
    if wheel["name"] != "mpy-cross" or not re.fullmatch(r"[A-Za-z0-9._+-]+", wheel["version"]):
        raise ValueError("Invalid mpy-cross name or version")
    validate_url(wheel["url"], "mpy-cross")
    wheel_name = PurePosixPath(urlparse(wheel["url"]).path).name
    if not wheel_name.startswith(f"mpy_cross-{wheel['version']}-") or not wheel_name.endswith("-win_amd64.whl"):
        raise ValueError("mpy-cross wheel URL does not match its version or Windows x64 platform")
    if not re.fullmatch(r"[0-9a-f]{64}", wheel["sha256"]):
        raise ValueError("Invalid mpy-cross SHA-256")
    return manifest


def validate_url(url, name):
    parsed = urlparse(url)
    if parsed.scheme != "https" or not parsed.netloc or parsed.query or parsed.fragment or any(c.isspace() for c in url):
        raise ValueError(f"Invalid {name} HTTPS URL")


def idf_dir(manifest):
    return ROOT / f"esp-idf-{manifest['esp_idf']['version']}"


def git(*args, capture=False):
    return subprocess.run(
        ["git", *map(str, args)],
        check=True,
        text=True,
        stdout=subprocess.PIPE if capture else None,
    ).stdout


def prepare_source(path, url, tag, commit, submodules):
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        git("clone", "--branch", tag, "--single-branch", url, path)
    if not path.is_dir():
        raise RuntimeError(f"Source path is not a directory: {path}")
    root = Path(git("-C", path, "rev-parse", "--show-toplevel", capture=True).strip())
    if root.resolve() != path.resolve():
        raise RuntimeError(f"Not a standalone Git checkout: {path}")
    actual = git("-C", path, "rev-parse", "HEAD", capture=True).strip()
    if actual != commit:
        raise RuntimeError(f"Unexpected commit in {path}: {actual}; expected {commit}")

    status = git("-C", path, "submodule", "status", "--recursive", "--", *submodules, capture=True)
    if any(line.startswith(("+", "U")) for line in status.splitlines()):
        raise RuntimeError(f"Submodule commit mismatch in {path}; inspect it before setup")
    git("-C", path, "submodule", "update", "--init", "--recursive", "--", *submodules)


def check_micropython(manifest):
    actual = git("-C", ROOT / "micropython", "rev-parse", "HEAD", capture=True).strip()
    expected = manifest["micropython"]["commit"]
    if actual != expected:
        raise RuntimeError(f"Unexpected MicroPython commit: {actual}; expected {expected}")


def install_windows_mpy_cross(manifest):
    wheel = manifest["windows_mpy_cross"]
    with tempfile.TemporaryDirectory(prefix="mpy-cross-requirements-") as directory:
        requirements = Path(directory) / "requirements.txt"
        requirements.write_text(
            f"{wheel['name']} @ {wheel['url']} --hash=sha256:{wheel['sha256']}\n",
            encoding="utf-8",
        )
        subprocess.run(
            [sys.executable, "-m", "pip", "install", "--require-hashes",
             "--only-binary=:all:", "-r", str(requirements)],
            check=True,
        )


def check_windows_mpy_cross(manifest, executable):
    output = subprocess.run(
        [executable, "--version"], check=True, text=True, stdout=subprocess.PIPE,
    ).stdout.strip()
    expected = f"MicroPython {manifest['micropython']['version']} on "
    if not output.startswith(expected):
        raise RuntimeError(f"Unexpected mpy-cross version: {output}; expected {expected.strip()}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("command", nargs="?", default="prepare", choices=(
        "prepare", "idf-dir", "check-micropython",
        "install-windows-mpy-cross", "check-windows-mpy-cross",
    ))
    parser.add_argument("executable", nargs="?")
    args = parser.parse_args()
    if (args.command == "check-windows-mpy-cross") != (args.executable is not None):
        parser.error("an executable is required only for check-windows-mpy-cross")
    manifest = load_manifest()
    if args.command == "idf-dir":
        print(idf_dir(manifest))
    elif args.command == "check-micropython":
        check_micropython(manifest)
    elif args.command == "install-windows-mpy-cross":
        install_windows_mpy_cross(manifest)
    elif args.command == "check-windows-mpy-cross":
        check_windows_mpy_cross(manifest, args.executable)
    else:
        idf = manifest["esp_idf"]
        micropython = manifest["micropython"]
        prepare_source(idf_dir(manifest), idf["url"], idf["version"], idf["commit"], ())
        prepare_source(ROOT / "micropython", micropython["url"], micropython["version"],
                       micropython["commit"], micropython["submodules"])


if __name__ == "__main__":
    try:
        main()
    except (OSError, KeyError, TypeError, ValueError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"ERROR: Dependency setup failed: {exc}", file=sys.stderr)
        sys.exit(1)
