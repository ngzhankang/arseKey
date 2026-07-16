#!/usr/bin/env python3
"""
Bulk-create CoreStack (ESC) backlog issues and add them to a GitHub Project.

Prereqs:
    gh auth login
    gh auth refresh -s project      # the 'project' scope is separate; easy to miss

Usage:
    ./populate-board.py <owner/repo> <project-number>
    ./populate-board.py ngzhankang/corestack 3

Dry run (prints what it would do, creates nothing):
    ./populate-board.py ngzhankang/corestack 3 --dry-run

Resumable: already-created issues are recorded in .created.json and skipped
on re-runs, so a mid-way failure doesn't produce duplicates.
"""

import argparse
import csv
import json
import pathlib
import subprocess
import sys
import time

HERE = pathlib.Path(__file__).parent
CSV_PATH = HERE / "corestack-backlog.csv"
STATE_PATH = HERE / ".created.json"

# Colours: cores cool, apps warm, meta grey.
LABELS = {
    "core": "1d76db",         "app": "0e8a16",
    "networking": "5319e7",   "security": "b60205",
    "logging": "fbca04",      "database": "006b75",
    "skeleton": "0052cc",     "server": "0052cc",
    "ascii-game": "0e8a16",   "tetris": "d93f0b",
    "use-case": "c2e0c6",     "game-logic": "bfd4f2",
    "tui": "f9d0c4",          "client": "fbca04",
    "api": "d4c5f9",          "spec": "cccccc",
    "docs": "cccccc",         "diagram": "cccccc",
    "concurrency": "e99695",  "refactor": "fef2c0",
    "cross-cutting": "d876e3", "decision": "ededed",
    "spec-gap": "e11d21",     "bug": "d73a4a",
    "grading": "000000",      "process": "ededed",
    "submission": "000000",   "unassigned-in-spec": "e11d21",
}


def sh(args, dry_run=False, capture=True):
    if dry_run:
        print("   $ " + " ".join(args))
        return ""
    res = subprocess.run(args, capture_output=capture, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"{' '.join(args)}\n{res.stderr.strip()}")
    return (res.stdout or "").strip()


def load_state():
    if STATE_PATH.exists():
        return json.loads(STATE_PATH.read_text())
    return {}


def save_state(state):
    STATE_PATH.write_text(json.dumps(state, indent=2))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("repo", help="owner/repo, e.g. ngzhankang/corestack")
    ap.add_argument("project", help="project number, e.g. 3")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--skip-labels", action="store_true")
    args = ap.parse_args()

    owner = args.repo.split("/")[0]
    rows = list(csv.DictReader(CSV_PATH.open()))
    state = load_state()

    if not args.skip_labels:
        print(f"==> Creating {len(LABELS)} labels in {args.repo}")
        for name, colour in LABELS.items():
            try:
                sh(["gh", "label", "create", name, "--repo", args.repo,
                    "--color", colour, "--force"], args.dry_run)
            except RuntimeError as e:
                print(f"    ! label '{name}': {e}", file=sys.stderr)

    print(f"\n==> Creating {len(rows)} issues from {CSV_PATH.name}")
    for i, r in enumerate(rows, 1):
        title = r["Title"]
        if title in state:
            print(f"  [{i:2d}/{len(rows)}] skip (exists): {title}")
            continue

        body = (
            f"{r['Body']}\n\n"
            f"---\n"
            f"**Epic:** {r['Epic']}\n"
            f"**Owner:** {r['Owner']}\n"
            f"**Path:** `{r['Path']}`\n"
            f"**Priority:** {r['Priority']} | **Size:** {r['Size']}"
        )

        cmd = ["gh", "issue", "create", "--repo", args.repo,
               "--title", title, "--body", body]
        for label in r["Labels"].split(","):
            cmd += ["--label", label.strip()]

        print(f"  [{i:2d}/{len(rows)}] {title}")
        try:
            url = sh(cmd, args.dry_run)
            if not args.dry_run:
                sh(["gh", "project", "item-add", args.project,
                    "--owner", owner, "--url", url], args.dry_run)
                state[title] = url
                save_state(state)
                time.sleep(1)  # be kind to the API
        except RuntimeError as e:
            print(f"    ! failed: {e}", file=sys.stderr)
            print("    (re-run to resume; created issues are recorded)", file=sys.stderr)
            break

    print("\n==> Done.")
    print("    Set Status/Epic/Owner/Priority/Size in the board UI, or script it:")
    print(f"      gh project field-list {args.project} --owner {owner}")


if __name__ == "__main__":
    main()
