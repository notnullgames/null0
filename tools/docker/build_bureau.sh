#!/bin/bash

# this will assemble a Bureau (React/TSX) cart for null0

# Check if all required arguments are provided
if [ -z "${1}" ]; then
    echo "Usage: $0 CART_NAME"
    echo ""
    echo "Arguments:"
    echo "  CART_NAME  Name of the output cart (without .null0 extension)"
    exit 1
fi

set -e

CART_NAME="${1}"
SRC="/tmp/${CART_NAME}"
PKG="/tmp/${CART_NAME}.pkg"

echo "Compiling Bureau cart from /src/ to /out/"

mkdir -p "${SRC}" "${PKG}"
cp -R /src/. "${SRC}/"

# package the runtime, then the cart's own files over it - but not its source
cp -R /usr/local/lib/bureau-cart/. "${PKG}/"
(cd "${SRC}" && find . -type f \
  ! -name '*.ts' ! -name '*.tsx' ! -name 'tsconfig.json' ! -name 'package*.json' ! -path './node_modules/*' \
  -exec cp --parents {} "${PKG}/" \;)

bundle.sh "${SRC}" "${PKG}"

/usr/local/bin/zipcart.sh "${CART_NAME}" "${PKG}" /out
