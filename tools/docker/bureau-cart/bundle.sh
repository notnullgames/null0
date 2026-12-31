#!/bin/bash

# TSX -> QuickJS bytecode + looks. usage: bundle.sh CART_DIR OUT_DIR

set -e

CART="${1}"
OUT="${2}"
WORK="$(mktemp -d)"
LOOKS=()

if [ -f "${CART}/looks.ts" ]; then
  LOOKS=(--looks "${CART}/looks.ts")
  export BUREAU_BUNDLE_LOOKS="${CART}/looks.ts"
fi

# what main.tsx exports is the cart, same as a JS cart's main.js
cat > "${WORK}/entry.ts" <<EOF
import * as cart from '${CART}/main.tsx'
Object.assign(globalThis, { cart })
EOF

cd /opt/bureau
export BUREAU_BUNDLE_ENTRY="${WORK}/entry.ts"
export BUREAU_BUNDLE_OUTPUT="${WORK}/js"
deno run -A --cached-only npm:vite@^8 build --config tools/vite.config.ts
deno run -A --cached-only tools/tokens.ts "${OUT}/tokens.json" "${LOOKS[@]}"

# -s drops the source, but keeps line-numbers for stack-traces
qjsc -s -b -C -n main.js -o "${OUT}/main.qbc" "${WORK}/js/bundle.js"

# pack only the bureau icons the cart names
grep -oE '/icons/[A-Za-z0-9_@.-]+\.png' "${WORK}/js/bundle.js" | sort -u | while read -r icon; do
  if [ -f "assets${icon}" ] && [ ! -f "${OUT}${icon}" ]; then
    mkdir -p "${OUT}/icons"
    cp "assets${icon}" "${OUT}${icon}"
  fi
done

rm -rf "${WORK}"
