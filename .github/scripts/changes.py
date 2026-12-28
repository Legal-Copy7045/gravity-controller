#!/usr/bin/env python3
"""Which CI groups this run needs (project standard, STANDARD.md 1.2). Writes to $GITHUB_OUTPUT:
  <group>=true|false for every group in .github/changes.yaml, full=true|false, release=true|false.

pull_request: by the files the PR changes (BASE...HEAD). push to main: release=true when VERSION has no v<VERSION>
tag, and then every group; tested=true when the pull request merged as this commit had a green ci-result (GitHub
Actions) on a head with exactly this commit's files, so the release builds and signs without running the tests again
(otherwise it tests the merged commit first); no group when it doesn't release. schedule / workflow_dispatch: every group, full=true (dispatch with RELEASE_INPUT=true on main also
releases an untagged VERSION). Locally: EVENT=pull_request BASE=origin/main HEAD=HEAD python3 .github/scripts/changes.py
"""
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

import yaml  # preinstalled on GitHub's ubuntu runners

cfg = yaml.safe_load(Path(".github/changes.yaml").read_text()) or {}
groups = cfg.get("groups", {})
compile_all = lambda pats: [re.compile(p) for p in pats or []]  # noqa: E731
ignore, shared = compile_all(cfg.get("ignore")), compile_all(cfg.get("shared"))
patterns = {g: compile_all(p) for g, p in groups.items()}
event = os.environ.get("EVENT", "")
out = {g: False for g in groups}
full = release = tested = False


def untagged() -> bool:
    v = Path("VERSION").read_text().strip()
    # git ls-remote --exit-code: 0 = the tag exists, 2 = it doesn't. Anything else (network, access) says neither.
    for attempt in range(4):
        r = subprocess.run(["git", "ls-remote", "--exit-code", "--tags", "origin", f"refs/tags/v{v}"],
                           capture_output=True, text=True)
        if r.returncode in (0, 2):
            return r.returncode == 2
        time.sleep(2 ** attempt)
    sys.exit(f"couldn't tell whether v{v} is released: {r.stderr.strip()[:300]}")


def tested_in_pr() -> bool:
    """The pull request merged as this commit (squash) passed ci-result, run by GitHub Actions, on a head whose files
    are exactly this commit's: the release needn't test the same files again. Anything unclear: False (test again)."""
    repo, sha = os.environ.get("GITHUB_REPOSITORY"), os.environ.get("GITHUB_SHA")
    if not repo or not sha:
        return False

    def api(path):
        r = subprocess.run(["gh", "api", path], capture_output=True, text=True)
        try:
            return json.loads(r.stdout) if r.returncode == 0 else None
        except ValueError:
            return None
    tree = subprocess.run(["git", "rev-parse", "HEAD^{tree}"], capture_output=True, text=True).stdout.strip()
    for pr in api(f"repos/{repo}/commits/{sha}/pulls") or []:
        if pr.get("merge_commit_sha") != sha or not pr.get("merged_at") or (pr.get("base") or {}).get("ref") != "main":
            continue
        head = (pr.get("head") or {}).get("sha", "")
        c = api(f"repos/{repo}/git/commits/{head}") if head else None
        if not c or (c.get("tree") or {}).get("sha") != tree:
            print(f"#{pr.get('number')}: its tested head's files differ from this commit: testing again", file=sys.stderr)
            continue
        runs = (api(f"repos/{repo}/commits/{head}/check-runs?check_name=ci-result&per_page=100") or {}).get("check_runs", [])
        if any(r.get("conclusion") == "success" and (r.get("app") or {}).get("slug") == "github-actions" for r in runs):
            print(f"#{pr.get('number')} passed ci-result on these exact files: not testing them again", file=sys.stderr)
            return True
    return False


if event == "pull_request":
    files = subprocess.run(["git", "diff", "--name-only", f"{os.environ['BASE']}...{os.environ['HEAD']}"],
                           capture_output=True, text=True, check=True).stdout.split()
    for f in files:
        if any(p.search(f) for p in ignore):
            continue
        hit = [g for g, ps in patterns.items() if any(p.search(f) for p in ps)]
        if any(p.search(f) for p in shared) or not hit:
            out = {g: True for g in groups}
            break
        for g in hit:
            out[g] = True
elif event == "push":
    release = untagged()
    if release:  # (every group builds; the tests run again unless the pull request passed on these exact files)
        out = {g: True for g in groups}
        tested = tested_in_pr()
else:  # schedule, workflow_dispatch
    out = {g: True for g in groups}
    full = True
    release = os.environ.get("RELEASE_INPUT") == "true" and os.environ.get("GITHUB_REF") == "refs/heads/main" and untagged()

out.update(full=full, release=release, tested=tested)
lines = [f"{k}={'true' if v else 'false'}" for k, v in out.items()]
print("\n".join(lines))
if os.environ.get("GITHUB_OUTPUT"):
    with open(os.environ["GITHUB_OUTPUT"], "a") as fh:
        fh.write("\n".join(lines) + "\n")
sys.exit(0)
