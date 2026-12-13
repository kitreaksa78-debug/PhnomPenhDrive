#!/bin/sh
# One-line Colab bootstrap for Phnom Penh Drive.
#
# In a Google Colab cell run:
#
#   !curl -fsSL https://raw.githubusercontent.com/kitreaksa78-debug/PhnomPenhDrive/main/tools/colab-start.sh | sh
#
# This file is POSIX sh because `curl ... | sh` runs it with /bin/sh.
# It clones the repo, then hands over to the bash pipeline.
set -eu

REPO="${PP_REPO:-https://github.com/kitreaksa78-debug/PhnomPenhDrive.git}"
DST="${PP_DIR:-/content/PhnomPenhDrive}"

if [ -d "$DST/.git" ]; then
  git -C "$DST" pull --ff-only || true
else
  git clone --depth 1 "$REPO" "$DST"
fi

exec bash "$DST/tools/colab-run.sh"
