#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = ["pillow>=10"]
# ///
"""Append new poems to the end of the library in poems_src/.

    uv run tools/add_poems.py poems_inbox/           # every .txt in the inbox
    uv run tools/add_poems.py poems_inbox/picks.txt  # or name files
    uv run tools/add_poems.py --dry-run ...          # show the order, write nothing
    uv run tools/add_poems.py --check                # only check the library

poems_src/ is the library: NNNN-author-slug.txt, shown in filename order,
poem 0001 on 25 Dec 2026. The device picks a poem with day % count, so poems
already on the card keep their days only as long as new ones go on the END.
This tool only ever appends; never renumber or reorder the library.

Input files are in the converter's format (see render_poems.py). A file may
hold several poems separated by a line of `===`. Header keys:
    author:  required        title:  optional        source:  optional
    first: yes   this poem becomes poem 0001 (only when the library is empty)

What it does:
  1. Renders every new poem and refuses the whole batch if any does not fit,
     so a skipped poem can never shift the numbering.
  2. Shuffles the batch so no author appears two days running, including
     where the batch meets the last poem already in the library, and where
     the last poem wraps round to poem 0001.
  3. Writes the numbered files into poems_src/ and deletes the inbox files.
Then run render_poems.py and copy out/ to the card.
"""

import argparse
import random
import re
import sys
import unicodedata
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import render_poems  # noqa: E402  (layout and fit check)

LIBRARY = Path("poems_src")
NAME = re.compile(r"^(\d{4})-.*\.txt$")


def library():
    """[(number, path)] of the library, in order."""
    files = sorted(p for p in LIBRARY.glob("*.txt") if NAME.match(p.name))
    numbers = [int(NAME.match(p.name)[1]) for p in files]
    if numbers != list(range(1, len(files) + 1)):
        sys.exit(f"{LIBRARY}/ numbering has a gap or duplicate: {numbers}")
    return files


def author_of(path):
    return render_poems.load_poem(path).author


def split_file(path):
    """A file -> [(header_dict, header_lines, body_text)], one per poem."""
    text = path.read_text(encoding="utf-8").replace("\r\n", "\n")
    blocks = [b.strip("\n") for b in re.split(r"(?m)^===\s*$", text)]
    out = []
    for block in blocks:
        if not block.strip():
            continue
        head, _, body = block.partition("\n\n")
        meta, lines = {}, []
        for line in head.splitlines():
            key, sep, value = line.partition(":")
            if not sep:
                sys.exit(f"{path}: expected 'key: value' in header, got {line!r}")
            key, value = key.strip().lower(), value.strip()
            meta[key] = value
            if key != "first":
                lines.append(f"{key}: {value}")
        if not meta.get("author") or not body.strip():
            sys.exit(f"{path}: each poem needs an 'author:' header, a blank line, "
                     f"then the poem")
        out.append((meta, lines, body.rstrip() + "\n"))
    return out


def slug(text, words=5):
    text = unicodedata.normalize("NFKD", text).encode("ascii", "ignore").decode()
    parts = re.findall(r"[a-z0-9]+", text.lower())
    return "-".join(parts[:words]) or "untitled"


def feasible(counts, n, prev):
    """Can n poems with these author counts be ordered with no author twice
    in a row, the first differing from prev? Yes iff no author has more than
    half (rounded up), and prev's author no more than half (rounded down)."""
    return all(c <= (n + 1) // 2 for c in counts.values()) and counts[prev] <= n // 2


def order(batch, prev, wrap_to, rng):
    """Random order of batch with no author repeated back to back, starting
    after author `prev` and, if possible, ending on an author other than
    `wrap_to` (poem 0001's, which follows the last poem)."""
    best = None
    for _ in range(2000):
        pool = batch[:]
        rng.shuffle(pool)
        counts = Counter(p["author"] for p in pool)
        seq, last = [], prev
        while pool:
            for i, p in enumerate(pool):
                if p["author"] == last:
                    continue
                counts[p["author"]] -= 1
                if feasible(counts, len(pool) - 1, p["author"]):
                    break
                counts[p["author"]] += 1
            else:
                break
            seq.append(pool.pop(i))
            last = seq[-1]["author"]
        if pool:
            continue
        if seq[-1]["author"] != (wrap_to or seq[0]["author"]):
            return seq, True
        best = seq
    if best:
        return best, False
    top = Counter(p["author"] for p in batch).most_common(1)[0]
    sys.exit(f"Cannot order this batch: {top[1]} of {len(batch)} poems are by "
             f"{top[0]}, more than half. Add poems by other authors first.")


def check(files):
    authors = [author_of(p) for p in files]
    bad = [(files[i].name, files[i + 1].name)
           for i in range(len(files) - 1) if authors[i] == authors[i + 1]]
    if len(files) > 1 and authors[-1] == authors[0]:
        bad.append((files[-1].name, files[0].name + " (wrap)"))
    for a, b in bad:
        print(f"SAME AUTHOR TWICE: {a} -> {b}")
    counts = Counter(authors)
    print(f"Library: {len(files)} poems, {len(counts)} authors: "
          + ", ".join(f"{a} {c}" for a, c in counts.most_common()))
    return not bad


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("inputs", nargs="*", type=Path, help="files or folders")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--check", action="store_true", help="only check the library")
    ap.add_argument("--seed", type=int, help="repeatable shuffle")
    args = ap.parse_args()

    files = library()
    if args.check or not args.inputs:
        sys.exit(0 if check(files) else 1)

    sources = []
    for arg in args.inputs:
        sources += sorted(arg.rglob("*.txt")) if arg.is_dir() else [arg]

    batch, failed = [], []
    for src in sources:
        for meta, lines, body in split_file(src):
            text = "\n".join(lines) + "\n\n" + body
            tmp = LIBRARY / ".add_poems_check.txt"   # load_poem wants a path
            tmp.write_text(text, encoding="utf-8")
            try:
                data, info = render_poems.render(render_poems.load_poem(tmp))
            finally:
                tmp.unlink()
            first_line = body.strip().splitlines()[0].strip()
            label = f"{src.name}: {meta.get('title') or first_line}"
            if data is None:
                failed.append(f"{label} -- {info}")
                continue
            batch.append(dict(author=meta["author"], text=text, info=info,
                              first=meta.get("first", "").lower() == "yes",
                              label=label, source=src,
                              slug=slug(meta["author"].split()[-1], 1) + "-"
                                   + slug(meta.get("title") or first_line)))
    if not batch and not failed:
        sys.exit("No poems found in " + ", ".join(map(str, args.inputs)))
    if failed:
        print("These do not fit the screen; fix or remove them, nothing was added:")
        for f in failed:
            print("  " + f)
        sys.exit(1)

    firsts = [p for p in batch if p["first"]]
    if len(firsts) > 1 or (firsts and files):
        sys.exit("'first: yes' is only allowed on one poem, and only when the "
                 "library is empty")
    head = firsts
    rest = [p for p in batch if not p["first"]]
    prev = head[0]["author"] if head else (author_of(files[-1]) if files else None)
    wrap_to = head[0]["author"] if head else (author_of(files[0]) if files else None)
    seq, wrap_ok = order(rest, prev, wrap_to, random.Random(args.seed))
    seq = head + seq

    n0 = len(files)
    for i, p in enumerate(seq, start=n0 + 1):
        p["name"] = f"{i:04d}-{p['slug']}.txt"
        print(f"{p['name']:52s} {p['author']:20s} {p['info']}")
    if not wrap_ok:
        print("NOTE: the last poem has the same author as poem 0001, so that "
              "author shows twice when the calendar wraps round. Adding more "
              "poems later will fix it.")
    if args.dry_run:
        print(f"\nDry run: {len(seq)} poems would be added after poem {n0}.")
        return

    for p in seq:
        (LIBRARY / p["name"]).write_text(p["text"], encoding="utf-8")
    for src in {p["source"] for p in seq}:
        src.unlink()
    print(f"\nAdded {len(seq)} poems ({n0 + 1}-{n0 + len(seq)}); inbox files removed.")
    check(library())
    print("Next: uv run tools/render_poems.py, then copy out/poems/ and "
          "out/dates.bin to the card.")


if __name__ == "__main__":
    main()
