# SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
#
# SPDX-License-Identifier: MIT

"""Checks that a built program knows the commit it was made from.

Usage: check-embedded-commit.py <program> <full commit hash> [version]

The short hash is in the program as a UTF-16 string (Version::commitHash), and
so is its name with the version (Version::fullVersion). The version, like v1.0,
is only checked when there is one: builds between releases have none.
"""

import re
import sys


def main() -> int:
    path, commit = sys.argv[1], sys.argv[2]
    version = sys.argv[3] if len(sys.argv) > 3 else ""
    with open(path, "rb") as f:
        data = f.read()

    if "GIT-REPOSITORY-NOT-FOUND".encode("utf-16-le") in data:
        print(f"{path} was built without its git commit")
        return 1

    if version and f"Schnapperino {version}\0".encode("utf-16-le") not in data:
        print(f"{path} doesn't call itself Schnapperino {version}")
        return 1

    # git picks how long the short hash is, at least 7 digits. The string ends
    # with a zero character.
    pattern = re.compile(rb"((?:[0-9a-f]\x00){7,40})\x00\x00")
    for match in pattern.finditer(data):
        if commit.startswith(match.group(1).decode("utf-16-le")):
            print(f"{path} was built from {commit} {version}".rstrip())
            return 0

    print(f"{path} doesn't contain the commit {commit}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
