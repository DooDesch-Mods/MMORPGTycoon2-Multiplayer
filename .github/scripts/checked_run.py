"""Find the finished main CI run that checked a tagged commit, so the release reuses its artifact.

Prints run_id=<id> to GITHUB_OUTPUT when a successful push run on main checked the commit and its build
artifact still exists. Prints run_id= (empty) when no such run exists or it was cancelled; the release
then builds the commit itself. Exits with 1 when the main run failed: those checks failed for this commit.
"""
import argparse
import json
import os
import subprocess
import sys
import time

ARTIFACT = "multiplayer-framework-build"


def api(path):
    result = subprocess.run(["gh", "api", path], check=True, capture_output=True, text=True)
    return json.loads(result.stdout)


def main_runs(repo, sha):
    path = (f"repos/{repo}/actions/workflows/windows.yml/runs"
            f"?event=push&branch=main&head_sha={sha}&per_page=20")
    return api(path)["workflow_runs"]


def find(repo, sha, appear_wait, poll, finish_wait):
    deadline = time.monotonic() + appear_wait
    runs = main_runs(repo, sha)
    while not runs and time.monotonic() < deadline:
        print(f"info: no main CI run for {sha} yet; checking again in {poll} s")
        time.sleep(poll)
        runs = main_runs(repo, sha)
    if not runs:
        print(f"info: no main CI run checked {sha}; the release builds it")
        return ""
    run = max(runs, key=lambda r: (r["run_attempt"], r["created_at"]))
    deadline = time.monotonic() + finish_wait
    while run["status"] != "completed":
        if time.monotonic() >= deadline:
            print(f"::error::Main CI run {run['id']} for {sha} did not finish in {finish_wait} s")
            sys.exit(1)
        print(f"info: main CI run {run['id']} for {sha} is {run['status']}; waiting {poll} s")
        time.sleep(poll)
        run = api(f"repos/{repo}/actions/runs/{run['id']}")
    if run["conclusion"] == "cancelled":
        print(f"info: main CI run {run['id']} for {sha} was cancelled; the release builds it")
        return ""
    if run["conclusion"] != "success":
        print(f"::error::Main CI run {run['id']} for {sha} ended with {run['conclusion']}: {run['html_url']}")
        sys.exit(1)
    artifacts = api(f"repos/{repo}/actions/runs/{run['id']}/artifacts?name={ARTIFACT}")["artifacts"]
    if not artifacts or artifacts[0]["expired"]:
        print(f"info: main CI run {run['id']} for {sha} has no {ARTIFACT} artifact left; the release builds it")
        return ""
    print(f"info: release reuses {ARTIFACT} of main CI run {run['id']} ({run['html_url']})")
    return str(run["id"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", required=True)
    parser.add_argument("--sha", required=True)
    parser.add_argument("--appear-wait", type=int, default=120)
    parser.add_argument("--finish-wait", type=int, default=100 * 60)
    parser.add_argument("--poll", type=int, default=30)
    args = parser.parse_args()
    run_id = find(args.repo, args.sha, args.appear_wait, args.poll, args.finish_wait)
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
        output.write(f"run_id={run_id}\n")


if __name__ == "__main__":
    main()
