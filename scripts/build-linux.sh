#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"

if [[ "$(uname -s)" != Linux ]]; then
  echo "This script builds the Linux version and must run on Linux." >&2
  exit 1
fi
if ! command -v node >/dev/null || ! node -e 'process.exit(Number(process.versions.node.split(".")[0]) >= 20 ? 0 : 1)'; then
  echo "Node.js 20 or newer is required: https://nodejs.org/" >&2
  exit 1
fi
if [[ ! -d "$repo_root/base" || ! -d "$repo_root/app/site" ]]; then
  echo "Game files are missing. See docs/game-files.md for the required base/ and app/site/ files." >&2
  exit 1
fi

cd "$repo_root/app"
npm ci
npm run build:linux
echo "Linux packages are in $repo_root/app/dist"
