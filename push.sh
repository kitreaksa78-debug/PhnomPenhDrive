#!/usr/bin/env bash
# Push this project to GitHub. Needs a token in GITHUB_TOKEN.
#
#   GITHUB_TOKEN=ghp_xxx bash push.sh
#
# The token is only used for this one command. Do not save it in a file.
set -euo pipefail

cd "$(dirname "$0")"

REMOTE="${REMOTE:-https://github.com/kitreaksa78-debug/PhnomPenhDrive.git}"
BRANCH="${BRANCH:-main}"

if [ -z "${GITHUB_TOKEN:-}" ]; then
  echo "GITHUB_TOKEN is empty. Run: GITHUB_TOKEN=ghp_xxx bash push.sh" >&2
  exit 1
fi

git remote remove origin 2>/dev/null || true
git remote add origin "$REMOTE"
git -c credential.helper='!f() { echo username=x-access-token; echo "password=$GITHUB_TOKEN"; }; f' \
  push --force origin "$BRANCH"
git ls-remote origin "$BRANCH" | head -1
echo "done"
