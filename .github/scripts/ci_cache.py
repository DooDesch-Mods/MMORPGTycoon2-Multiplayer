"""Keep the CI compiler cache to the objects of the last build and one saved cache per ref.

mark: write the build start marker. prune: delete cache entries the build since the marker neither hit nor
wrote (sccache sets the file time of every entry it reads or writes). drop-older: delete the older saved
caches of this ref after the new one is saved, so each ref keeps one cache within the repository limit.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import urllib.parse


def mark(marker):
    marker.parent.mkdir(parents=True, exist_ok=True)
    marker.write_text("build start\n", encoding="utf-8")
    print(f"info: build start marked at {marker}")


def prune(directory, marker):
    since = marker.stat().st_mtime
    kept = removed = freed = 0
    for path in directory.rglob("*"):
        if not path.is_file():
            continue
        stat = path.stat()
        if stat.st_mtime >= since:
            kept += 1
            continue
        path.unlink()
        removed += 1
        freed += stat.st_size
    print(f"info: compiler cache keeps {kept} entries used by this build, removed {removed} unused "
          f"({freed / 1e6:.0f} MB)")


def gh_api(path, method="GET"):
    return subprocess.run(["gh", "api", "--method", method, path], capture_output=True, text=True)


def drop_older(repo, prefix, ref, keep):
    query = urllib.parse.urlencode({"key": prefix, "ref": ref, "per_page": 100})
    listing = gh_api(f"repos/{repo}/actions/caches?{query}")
    if listing.returncode:
        print(f"::warning::Listing saved caches of {ref} failed; older caches stay: {listing.stderr.strip()}")
        return
    caches = [c for c in json.loads(listing.stdout)["actions_caches"]
              if c["key"].startswith(prefix) and c["ref"] == ref and c["key"] != keep]
    if not caches:
        print(f"info: no older {prefix}* cache of {ref}")
    for cache in caches:
        deleted = gh_api(f"repos/{repo}/actions/caches/{cache['id']}", method="DELETE")
        if deleted.returncode:
            print(f"::warning::Deleting older cache {cache['key']} failed; it stays: {deleted.stderr.strip()}")
        else:
            print(f"info: deleted older cache {cache['key']} of {ref} ({cache['size_in_bytes'] / 1e6:.0f} MB)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    mark_command = commands.add_parser("mark")
    mark_command.add_argument("--marker", type=Path, required=True)
    prune_command = commands.add_parser("prune")
    prune_command.add_argument("--dir", type=Path, required=True)
    prune_command.add_argument("--marker", type=Path, required=True)
    drop_command = commands.add_parser("drop-older")
    drop_command.add_argument("--repo", required=True)
    drop_command.add_argument("--prefix", required=True)
    drop_command.add_argument("--ref", required=True)
    drop_command.add_argument("--keep", required=True)
    args = parser.parse_args()
    if args.command == "mark":
        mark(args.marker)
    elif args.command == "prune":
        if not args.marker.is_file():
            print(f"::error::Build start marker {args.marker} is missing; the cache is not pruned")
            sys.exit(1)
        prune(args.dir, args.marker)
    else:
        drop_older(args.repo, args.prefix, args.ref, args.keep)


if __name__ == "__main__":
    main()
