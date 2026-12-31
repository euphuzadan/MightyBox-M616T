#!/bin/sh
# Optional. Run as root inside the box's Alpine environment.
set -eu
cd "$(dirname "$0")"
[ -f mighty-smb.c ] || { echo "Keep mighty-smb.c beside this script" >&2; exit 1; }
[ -f /etc/alpine-release ] && [ "$(id -u)" = 0 ] || {
  echo "Run as root inside Alpine" >&2
  exit 1
}

dest=/usr/local/bin
mkdir -p "$dest"
work=$(mktemp -d "$dest/.mighty-smb.XXXXXX")
deps=.mighty-smb-build-$$
cleanup() {
  rm -f "$work/mighty-smb"
  rmdir "$work"
  if apk info -e "$deps" >/dev/null 2>&1; then
    apk del --no-network "$deps"
  fi
}
trap cleanup EXIT

# Keep the runtime library installed when dropping temporary build tools.
apk add --no-cache so:libsmbclient.so.0
apk add --no-cache --virtual "$deps" gcc musl-dev linux-headers samba-dev pkgconf
flags=$(pkg-config --cflags --libs smbclient)
# shellcheck disable=SC2086
gcc -Os -Wall -Wextra -s -Wl,--export-dynamic -o "$work/mighty-smb" mighty-smb.c $flags
chmod 755 "$work/mighty-smb"
mv -f "$work/mighty-smb" "$dest/mighty-smb"
