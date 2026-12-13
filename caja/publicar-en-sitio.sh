#!/bin/sh
# Copies the playable box to the site (fantasmogenesis.art/fm1/caja) with its full page header.
# The box is the compiled firmware (build.sh). Run after build.sh; deploying the site is still "push and deploy".
set -e
cd "$(dirname "$0")"
DEST="/Volumes/SSD-HUB/música/fantasmogenesis/source/public/fm1/caja"
mkdir -p "$DEST"
cp fntsmg1.wasm worklet.js "$DEST/"
{
  printf '<!doctype html>\n<html lang="es">\n<head>\n<meta charset="utf-8">\n<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">\n<link rel="icon" href="/favicon.svg">\n'
  # absolute paths: Next strips the trailing slash of /fm1/caja/ and relative ones would point to /fm1/
  sed -e "s#fetch('fntsmg1.wasm')#fetch('/fm1/caja/fntsmg1.wasm')#" -e "s#addModule('worklet.js')#addModule('/fm1/caja/worklet.js')#" index.html
  printf '\n</html>\n'
} > "$DEST/index.html"
echo "caja copiada a $DEST"
