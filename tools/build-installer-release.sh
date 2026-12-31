#!/bin/sh
set -eu

repo=$(cd "$(dirname "$0")/.." && pwd)
installer=$repo/installer
dist=$repo/dist
sums=freetvbox-installer-SHA256SUMS.txt
scripts="install.sh install.ps1 uninstall.sh uninstall.ps1"
targets="bun-darwin-arm64:freetvbox-installer-macos-arm64
bun-darwin-x64-baseline:freetvbox-installer-macos-x64
bun-linux-x64-baseline:freetvbox-installer-linux-x64
bun-linux-arm64:freetvbox-installer-linux-arm64
bun-windows-x64-baseline:freetvbox-installer-windows-x64.exe"

fail() { printf 'build-installer-release: %s\n' "$*" >&2; exit 1; }

fail "Installer signing is disabled for the MightyBox source preview."

command -v bun > /dev/null 2>&1 || fail "bun is not installed (https://bun.sh)."
command -v node > /dev/null 2>&1 || fail "node is not installed."
[ -n "${FREETVBOX_INSTALLER_SIGNING_KEY:-}" ] ||
  fail "set FREETVBOX_INSTALLER_SIGNING_KEY to the installer signing key path."
grep -q "^INSTALLER_KEY='.\{100,\}'$" "$repo/install.sh" ||
  fail "install.sh has no installer key; run node tools/installer-signing.mjs keygen."

version=${VERSION:-$(sed -n 's/^#define FREETVBOXD_VERSION "\(.*\)"/\1/p' "$repo/freetvboxd/freetvboxd.c")}
[ -n "$version" ] || fail "could not read FREETVBOXD_VERSION from freetvboxd/freetvboxd.c; set VERSION."

if [ "${SKIP_PAYLOAD_BUILD:-}" = 1 ]; then
  [ -f "$installer/payload/manifest.json" ] || fail "no payload; run installer/scripts/build-payload.sh."
else
  "$installer/scripts/build-payload.sh"
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT INT TERM

node --input-type=module -e '
import fs from "node:fs"
import path from "node:path"
const [installer, out] = process.argv.slice(1)
const {embeddedPayloadModule, missingPayloadFiles} = await import(path.join(installer, "src/payload.js"))
const root = path.join(installer, "payload")
const manifest = JSON.parse(fs.readFileSync(path.join(root, "manifest.json"), "utf8"))
const missing = missingPayloadFiles(manifest)
if (missing.length) {
  console.error(`build-installer-release: the payload lacks ${missing.join(", ")}; ` +
    "run installer/scripts/build-payload.sh.")
  process.exit(1)
}
const files = Object.fromEntries(Object.keys(manifest.files)
  .map((name) => [name, fs.readFileSync(path.join(root, name))]))
fs.writeFileSync(out, embeddedPayloadModule({manifest, files}))
' "$installer" "$work/payload-embedded.js"

printf 'import "./payload-embedded.js"\nimport "%s/bin/freetvbox.js"\n' "$installer" > "$work/entry.js"

rm -rf "$dist"
mkdir -p "$dist"
printf '%s\n' "$targets" | while IFS=: read -r target asset; do
  printf 'Building %s\n' "$asset"
  bun build --compile --minify --target="$target" "$work/entry.js" --outfile "$dist/$asset" > /dev/null
  chmod 755 "$dist/$asset"
  case "$asset" in
    *macos*)
      if command -v codesign > /dev/null 2>&1 && ! codesign -v "$dist/$asset" 2> /dev/null; then
        codesign --force --sign - "$dist/$asset"
      fi ;;
  esac
done

cp "$work/payload-embedded.js" "$dist/freetvbox-installer-payload.js"
cp "$repo/install.sh" "$repo/install.ps1" "$dist/"
"$repo/tools/make-uninstall-scripts.sh" "$repo" "$dist"
cd "$dist"
printf '# Freetvbox %s\n' "$version" > "$work/$sums"
if command -v sha256sum > /dev/null 2>&1; then
  sha256sum freetvbox-installer-* $scripts >> "$work/$sums"
else
  shasum -a 256 freetvbox-installer-* $scripts >> "$work/$sums"
fi
mv "$work/$sums" "$dist/$sums"
node "$repo/tools/installer-signing.mjs" sign "$dist/$sums"

printf '\nBuilt Freetvbox installer %s in %s:\n' "$version" "$dist"
ls -l "$dist"
