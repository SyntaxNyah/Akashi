#!/usr/bin/env python3
# AI-generated: written by Claude.
"""Finds files that need each other in a circle.

A header and its .cpp file count as one. Two of them are in a circle when each
includes the other, directly or through more files. Such files can only be
changed, understood and tested together.

Usage: check_circles.py <folder of the repository> [--allow <files>]

--allow is the size that the largest circle may have. It is there to get rid of
the circles step by step, so it must never be raised.
"""
import argparse
import pathlib
import re
import sys

INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)


def read_files(root):
    """Every file of the server and its plugins, with what it includes."""
    files = {}
    for folder in ("src", "plugins", "tools"):
        for path in sorted((root / folder).rglob("*")):
            parts = path.relative_to(root).parts
            # Lua is somebody else's, and tests may know everything.
            if path.suffix not in (".h", ".cpp") or "tests" in parts or parts[:3] == ("plugins", "lua-host", "lua"):
                continue
            name = "/".join(parts)
            files[name] = INCLUDE.findall(path.read_text(encoding="utf-8"))
    return files


def connect(files):
    """What each header with its .cpp file needs."""
    headers = {}
    for name in files:
        # "core/broadcaster.h" also has to find "src/core/broadcaster.h".
        parts = name.split("/")
        for i in range(len(parts)):
            headers.setdefault("/".join(parts[i:]), name)

    def find(include, user):
        beside = user.rsplit("/", 1)[0] + "/" + include
        return beside if beside in files else headers.get(include)

    owner = {}
    for name, includes in files.items():
        owner[name] = name
        if name.endswith(".cpp"):
            for include in includes:
                header = find(include, name)
                if header and pathlib.PurePath(header).stem == pathlib.PurePath(name).stem:
                    owner[name] = header
                    break
    needs = {owner[name]: set() for name in files}
    for name, includes in files.items():
        for include in includes:
            header = find(include, name)
            if header and owner[header] != owner[name]:
                needs[owner[name]].add(owner[header])
    return needs


def find_circles(needs):
    """Groups in which everybody reaches everybody, the largest first."""

    def reach(start, edges):
        seen, todo = {start}, [start]
        while todo:
            for other in edges[todo.pop()] - seen:
                seen.add(other)
                todo.append(other)
        return seen

    users = {name: set() for name in needs}
    for name, others in needs.items():
        for other in others:
            users[other].add(name)
    circles, done = [], set()
    for name in needs:
        if name not in done:
            circle = reach(name, needs) & reach(name, users)
            done |= circle
            if len(circle) > 1:
                circles.append(sorted(circle))
    return sorted(circles, key=len, reverse=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("root", type=pathlib.Path)
    parser.add_argument("--allow", type=int, default=0)
    options = parser.parse_args()

    needs = connect(read_files(options.root))
    circles = find_circles(needs)
    largest = len(circles[0]) if circles else 0
    print(f"{len(needs)} files, circles: {[len(circle) for circle in circles] or 'none'}")
    for circle in circles:
        print()
        for name in circle:
            print(f"{name}\n    needs {', '.join(sorted(needs[name] & set(circle)))}")
    if largest > options.allow:
        print(f"\nThe largest circle has {largest} files, allowed are {options.allow}. One of the includes above has to go.")
        return 1
    if largest < options.allow:
        print(f"\nThe largest circle has only {largest} files now. Lower --allow in tests/unit/CMakeLists.txt to keep it that way.")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
