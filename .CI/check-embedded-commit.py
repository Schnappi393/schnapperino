# SPDX-FileCopyrightText: 2026 Contributors to Chatterino <https://chatterino.com>
#
# SPDX-License-Identifier: MIT

"""Checks that a built program knows the commit it was made from.

Usage: check-embedded-commit.py <program> <full commit hash>

The short hash is in the program as a UTF-16 string (Version::commitHash).
"""

import re
import sys


def main() -> int:
    path, commit = sys.argv[1], sys.argv[2]
    with open(path, "rb") as f:
        data = f.read()

    if "GIT-REPOSITORY-NOT-FOUND".encode("utf-16-le") in data:
        print(f"{path} was built without its git commit")
        return 1

    # git picks how long the short hash is, at least 7 digits. The string ends
    # with a zero character.
    pattern = re.compile(rb"((?:[0-9a-f]\x00){7,40})\x00\x00")
    for match in pattern.finditer(data):
        if commit.startswith(match.group(1).decode("utf-16-le")):
            print(f"{path} was built from {commit}")
            return 0

    print(f"{path} doesn't contain the commit {commit}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
