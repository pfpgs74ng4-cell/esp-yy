#!/usr/bin/env python3
"""Create a source ZIP using the workspace's Git ignore rules."""
from datetime import datetime
import os
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import zipfile


ROOT = Path(__file__).resolve().parent


def ignored_paths(root, git_dir, paths):
    if not paths:
        return set()
    result = subprocess.run(
        [
            "git", "-c", f"core.excludesFile={os.devnull}",
            f"--git-dir={git_dir}", f"--work-tree={root}",
            "check-ignore", "--no-index", "-z", "--stdin",
        ],
        cwd=root,
        input=b"".join(os.fsencode(path) + b"\0" for path in paths),
        stdout=subprocess.PIPE,
        check=False,
    )
    if result.returncode not in (0, 1):
        raise subprocess.CalledProcessError(result.returncode, result.args)
    return {os.fsdecode(path) for path in result.stdout.split(b"\0") if path}


def source_files(root, git_dir):
    pending = [root]
    while pending:
        directory = pending.pop()
        entries = sorted(directory.iterdir())
        candidates = []
        for path in entries:
            if path.name == ".git":
                continue
            mode = path.lstat().st_mode
            relative = path.relative_to(root).as_posix()
            candidates.append((path, mode, relative + "/" if stat.S_ISDIR(mode) else relative))
        ignored = ignored_paths(root, git_dir, [item[2] for item in candidates])
        for path, mode, relative in candidates:
            if relative in ignored:
                continue
            if stat.S_ISDIR(mode):
                pending.append(path)
            elif stat.S_ISREG(mode):
                yield path
            else:
                raise RuntimeError(f"Cannot archive symbolic link or special file: {path}")


def create_archive(root):
    root = root.resolve()
    output_dir = root / "archives"
    with tempfile.TemporaryDirectory(prefix="esp-archive-git-") as temp:
        subprocess.run(["git", "init", "--quiet", "--template=", temp], check=True)
        git_dir = Path(temp) / ".git"
        if "archives/" not in ignored_paths(root, git_dir, ["archives/"]):
            raise RuntimeError("The archives/ output directory must be ignored in .gitignore")
        files = list(source_files(root, git_dir))
        output_dir.mkdir(exist_ok=True)
        name = f"{root.name}-source-{datetime.now():%Y%m%d-%H%M%S-%f}.zip"
        output = output_dir / name
        created = False
        complete = False
        try:
            with output.open("xb") as stream:
                created = True
                with zipfile.ZipFile(stream, "w", zipfile.ZIP_DEFLATED, allowZip64=True) as archive:
                    for path in files:
                        archive.write(path, (Path(root.name) / path.relative_to(root)).as_posix())
            complete = True
        finally:
            if created and not complete:
                output.unlink()
    return output


def main():
    if len(sys.argv) != 1:
        print("Usage: archieve.py", file=sys.stderr)
        return 2
    try:
        output = create_archive(ROOT)
    except (OSError, RuntimeError, subprocess.CalledProcessError, zipfile.BadZipFile) as exc:
        print(f"ERROR: Archive failed: {exc}", file=sys.stderr)
        return 1
    print(f"Archive created: {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
