#!/bin/sh
set -eu
mkdir -p /tmp/repo/installer-app
cd /tmp/repo
cp -R /v/installer installer
for part in package.json scripts src test resources; do cp -R "/v/installer-app/$part" installer-app; done
mkdir freetvboxd && cp /v/freetvboxd/freetvboxd.c freetvboxd
ln -s /app/node_modules installer-app/node_modules
cd installer-app
echo "NOT RUN: installer-window: the graphics faults one-colour and gpu-crash, unstable without a graphics card; run them on a Mac with npm run test:e2e"
node scripts/bundle.mjs --no-payload
exec xvfb-run -a -s '-screen 0 1600x1200x24' \
  node --test --test-concurrency="${WINDOWS_AT_ONCE:-1}" --test-name-pattern="$ONLY" \
  --test-skip-pattern='^fault (one-colour|gpu-crash) ' test/e2e/*.test.mjs
