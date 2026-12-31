#!/usr/bin/env bash
set -euo pipefail

# Capture scripts invoke this automatically. Keep preview media local.
if [[ "${DOCS_MEDIA_UPLOAD:-0}" != 0 ]]; then
  echo "Docs publication is disabled for the MightyBox source preview." >&2
  exit 1
fi
echo "[docs-media] kept local"
