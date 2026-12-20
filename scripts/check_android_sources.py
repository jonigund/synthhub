#!/usr/bin/env python3
"""Fail when a production C++ source under src/ is absent from Android CMake."""

from pathlib import Path
import argparse
import re
import subprocess
import sys


root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--android-cmake", type=Path,
                    default=root / "android/Builds/Android/app/CMakeLists.txt")
android_cmake = parser.parse_args().android_cmake.resolve()
contents = android_cmake.read_text(encoding="utf-8")
root_sources = set()
missing = []

tracked_cmake_files = subprocess.run(
    ["git", "ls-files", "-z", "--", "src"], cwd=root, check=True, stdout=subprocess.PIPE
).stdout.decode().split("\0")
for relative_cmake in tracked_cmake_files:
    if not relative_cmake.endswith("CMakeLists.txt"):
        continue
    cmake_file = root / relative_cmake
    if "src/app/ios/" in cmake_file.as_posix():
        continue
    for token in re.findall(r"[^\s\"()]+\.cpp", cmake_file.read_text(encoding="utf-8")):
        token = token.removeprefix("${PROJECT_SOURCE_DIR}/")
        if token.startswith("src/"):
            source = root / token
        elif token.startswith("${") or token.startswith("/"):
            continue
        else:
            source = cmake_file.parent / token
        if source.is_file() and source.is_relative_to(root / "src"):
            root_sources.add(source.relative_to(root).as_posix())

for relative in sorted(root_sources):
    if f"../../../../{relative}" not in contents and relative not in contents:
        missing.append(relative)

if missing:
    print("Fontes C++ de src/ ausentes de android/Builds/Android/app/CMakeLists.txt:", file=sys.stderr)
    print("\n".join(f"  {path}" for path in missing), file=sys.stderr)
    sys.exit(1)

print("Fontes C++ de src/ conferidas no CMake do Android.")
