#!/usr/bin/env python3
"""Tiny dependency-free unified-diff tool used for the port's changes to extracted game scripts.

Why: the game scripts are extracted from the user's own IPA and are not redistributable, so the
repository stores only the *delta* (a small .patch per file) and re-applies it after every
extraction (see extract_from_ipa.apply_data_patches).

Patch file layout (text):
    # textpatch v1
    # base-sha256:   <sha256 of the base text, line endings normalised to LF>
    # target-sha256: <sha256 of the patched text, same normalisation>
    @@ -start,count +start,count @@        (standard unified hunks, 3 lines of context)
    ...
Line endings of the base file are preserved when the patch is applied.

CLI:
    textpatch.py make  <base_file> <patched_file> <out.patch>
    textpatch.py apply <base_file> <patch_file>  <out_file>
"""
import difflib
import hashlib
import re
import sys

MAGIC = "# textpatch v1"


def _read_text(path):
    with open(path, "rb") as f:
        raw = f.read()
    text = raw.decode("utf-8", errors="surrogateescape")
    crlf = "\r\n" in text
    return text.replace("\r\n", "\n"), crlf


def _sha(text):
    return hashlib.sha256(text.encode("utf-8", errors="surrogateescape")).hexdigest()


def make_patch(base_text, target_text):
    a = base_text.split("\n")
    b = target_text.split("\n")
    out = [MAGIC, "# base-sha256: " + _sha(base_text), "# target-sha256: " + _sha(target_text)]
    for line in difflib.unified_diff(a, b, "base", "target", n=3, lineterm=""):
        if line.startswith("--- ") or line.startswith("+++ "):
            continue
        out.append(line)
    return "\n".join(out) + "\n"


_HUNK = re.compile(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")


def apply_patch(base_text, patch_text):
    lines = patch_text.split("\n")
    if not lines or lines[0] != MAGIC:
        raise ValueError("not a textpatch v1 file")
    base_sha = target_sha = None
    i = 1
    while i < len(lines) and lines[i].startswith("# "):
        if lines[i].startswith("# base-sha256: "):
            base_sha = lines[i].split(": ", 1)[1]
        elif lines[i].startswith("# target-sha256: "):
            target_sha = lines[i].split(": ", 1)[1]
        i += 1
    if base_sha and _sha(base_text) != base_sha:
        raise ValueError("base file differs from the one the patch was made against")

    src = base_text.split("\n")
    dst = []
    pos = 0  # next unread index in src
    while i < len(lines):
        m = _HUNK.match(lines[i])
        if not m:
            if lines[i] == "":
                i += 1
                continue
            raise ValueError("bad patch line: %r" % lines[i])
        start = int(m.group(1))
        count = int(m.group(2)) if m.group(2) is not None else 1
        first = start - 1 if count else start
        i += 1
        # copy untouched lines before the hunk
        if first < pos:
            raise ValueError("overlapping hunks")
        dst.extend(src[pos:first])
        pos = first
        while i < len(lines) and not lines[i].startswith("@@"):
            l = lines[i]
            if l.startswith("\\"):
                i += 1
                continue
            if l == "":      # only the trailing newline of the file (empty context lines are " ")
                i += 1
                break
            tag, body = l[:1], l[1:]
            if tag == " ":
                if src[pos] != body:
                    raise ValueError("context mismatch at line %d" % (pos + 1))
                dst.append(src[pos]); pos += 1
            elif tag == "-":
                if src[pos] != body:
                    raise ValueError("removal mismatch at line %d" % (pos + 1))
                pos += 1
            elif tag == "+":
                dst.append(body)
            else:
                raise ValueError("bad hunk line: %r" % l)
            i += 1
    dst.extend(src[pos:])
    result = "\n".join(dst)
    if target_sha and _sha(result) != target_sha:
        raise ValueError("patched result does not match the expected checksum")
    return result


def apply_to_file(base_path, patch_path, out_path):
    base_text, crlf = _read_text(base_path)
    with open(patch_path, "rb") as f:
        patch_text = f.read().decode("utf-8", errors="surrogateescape")
    result = apply_patch(base_text, patch_text)
    if crlf:
        result = result.replace("\n", "\r\n")
    with open(out_path, "wb") as f:
        f.write(result.encode("utf-8", errors="surrogateescape"))


def make_to_file(base_path, patched_path, out_path):
    base_text, _ = _read_text(base_path)
    patched_text, _ = _read_text(patched_path)
    with open(out_path, "wb") as f:
        f.write(make_patch(base_text, patched_text).encode("utf-8", errors="surrogateescape"))


if __name__ == "__main__":
    if len(sys.argv) == 5 and sys.argv[1] == "make":
        make_to_file(sys.argv[2], sys.argv[3], sys.argv[4])
    elif len(sys.argv) == 5 and sys.argv[1] == "apply":
        apply_to_file(sys.argv[2], sys.argv[3], sys.argv[4])
    else:
        print(__doc__)
        sys.exit(2)
