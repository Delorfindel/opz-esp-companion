#!/usr/bin/env bash
# Clone the upstream references at the exact commits this project was built against (docs/UPSTREAM.md).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p references
fetch() {  # name url commit
  if [ ! -d "references/$1/.git" ]; then git clone -q "$2" "references/$1"; fi
  if ! git -C "references/$1" cat-file -e "$3^{commit}" 2>/dev/null; then
    git -C "references/$1" fetch -q origin "$3" 2>/dev/null || git -C "references/$1" fetch -q origin
  fi
  if [ "$(git -C "references/$1" rev-parse HEAD)" != "$3" ]; then
    git -C "references/$1" checkout -q --detach "$3"
  fi
  echo "references/$1 @ $(git -C "references/$1" rev-parse --short HEAD)"
}
fetch op-free https://github.com/mutlisensor/op-free 3f0cc557e2830b59571780fc94afc1150a065ead
fetch Galax-z https://github.com/Luisga521/Galax-z cfc56d526447ea185f18a3a475e8c9661d2ad3cc
