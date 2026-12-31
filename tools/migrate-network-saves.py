"""Copy legacy saves for one explicitly selected ROM on an offline backup."""
import argparse
import hashlib
import shutil
from pathlib import Path


def migrate(root, rom, apply=False):
    if not root.is_dir() or root.is_symlink() or not rom.is_file() or not rom.stat().st_size:
        raise ValueError("Choose a real network-saves directory and a nonempty original ROM")
    digest = hashlib.sha256()
    with rom.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    destination = root / digest.hexdigest()
    if destination.exists() or destination.is_symlink():
        raise FileExistsError(f"Refusing to replace or merge {destination}")
    sources = []
    for suffix in ("state", "sav", "slot1", "slot2"):
        source = root / f"{rom.name}.{suffix}"
        if source.is_symlink() or (source.exists() and not source.is_file()):
            raise ValueError(f"Unexpected save type {source}")
        if source.is_file():
            sources.append(source)
    if not sources:
        raise ValueError(f"No flat saves found for {rom.name}")
    if apply:
        destination.mkdir(mode=0o700)
        created = []
        try:
            for source in sources:
                target = destination / source.name
                with source.open("rb") as original, target.open("xb") as copy:
                    created.append(target)
                    shutil.copyfileobj(original, copy)
        except BaseException:
            for target in created:
                target.unlink()
            destination.rmdir()
            raise
    return destination, sources


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("rom", type=Path)
    parser.add_argument("--apply", action="store_true", help="copy the files after preview")
    args = parser.parse_args()
    try:
        folder, files = migrate(args.directory, args.rom, args.apply)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print("Copied to" if args.apply else "Would copy to", folder)
    for file in files:
        print(file.name)
