#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
build=${WEB_APP_OUT:-build}
out=$build/generated/web-assets.c
work=$build/generated/web-assets.$$
mkdir -p $build/generated/openapi $work/openapi $work/gzip $work/compiled
trap 'rm -rf $work' EXIT
type_of() {
  case "$1" in
    *.html) echo "text/html; charset=utf-8" ;;
    *.js) echo "text/javascript; charset=utf-8" ;;
    *.css) echo "text/css; charset=utf-8" ;;
    *.json) echo "application/json; charset=utf-8" ;;
    *.svg) echo "image/svg+xml" ;;
    *.woff2) echo "font/woff2" ;;
    *.png) echo "image/png" ;;
    *.ico) echo "image/x-icon" ;;
    *.webmanifest) echo "application/manifest+json" ;;
  esac
}
for name in web-app freetvboxd; do
  ruby -ryaml -rjson -e 'puts JSON.generate(YAML.load_file(ARGV[0]))' \
    "docs/api/$name.openapi.yaml" > "$work/openapi/$name.json"
done
emit() {
  echo "static const unsigned char $1[] = {"
  od -An -v -tx1 "$2" | sed -E 's/ ([0-9a-f]{2})/0x\1,/g'
  echo '};'
}
etag_of() {
  cksum < "$1" | awk '{printf "W/\\\"%s-%s\\\"", $1, $2}'
}
compiled_source() {
  case "$1" in
    *.js) if grep -q 'template: `' "$1"; then
      node web-app/tools/compile-templates.mjs "$1" "$work/compiled/$2.js"
      echo "$work/compiled/$2.js"
      return
    fi ;;
  esac
  echo "$1"
}
worth_gzip() {
  [ $(($(wc -c < "$2") * 10)) -lt $(($(wc -c < "$1") * 9)) ]
}
set -- \
  / web-app/web/index.html \
  /app.js web-app/web/app.js \
  /format.js web-app/web/format.js \
  /dom.js web-app/web/dom.js \
  /guide.js web-app/web/guide.js \
  /moved-programmes.js web-app/web/moved-programmes.js \
  /record-by-time.js web-app/web/record-by-time.js \
  /radio.js web-app/web/radio.js \
  /radio-list.js web-app/web/radio-list.js \
  /intro.js web-app/web/intro.js \
  /away.js web-app/web/away.js \
  /exact-text.js web-app/web/exact-text.js \
  /settings-routes.js web-app/web/settings-routes.js \
  /settings.js web-app/web/settings.js \
  /pin-ask.js web-app/web/pin-ask.js \
  /settings-visit.js web-app/web/settings-visit.js \
  /settings-rows.js web-app/web/settings-rows.js \
  /on-now.js web-app/web/on-now.js \
  /on-tv.js web-app/web/on-tv.js \
  /favourites.js web-app/web/favourites.js \
  /parental.js web-app/web/parental.js \
  /kids.js web-app/web/kids.js \
  /views/setting-fields.js web-app/web/views/setting-fields.js \
  /views/kids-view.js web-app/web/views/kids-view.js \
  /recording-actions.js web-app/web/recording-actions.js \
  /invite.js web-app/web/invite.js \
  /app-login.js web-app/web/app-login.js \
  /settings-lock.js web-app/web/settings-lock.js \
  /qr.js web-app/web/qr.js \
  /pin-entry.js web-app/web/pin-entry.js \
  /hash-links.js web-app/web/hash-links.js \
  /vendor/vue.runtime.esm-browser.prod.js web-app/web/vendor/vue.runtime.esm-browser.prod.js \
  /stores/recordings.js web-app/web/stores/recordings.js \
  /stores/scheduled.js web-app/web/stores/scheduled.js \
  /views/icons.js web-app/web/views/icons.js \
  /views/facts.js web-app/web/views/facts.js \
  /views/exact-text.js web-app/web/views/exact-text.js \
  /views/damaged.js web-app/web/views/damaged.js \
  /stores/next-airings.js web-app/web/stores/next-airings.js \
  /views/recording-buttons.js web-app/web/views/recording-buttons.js \
  /views/recordings-view.js web-app/web/views/recordings-view.js \
  /views/deleted-view.js web-app/web/views/deleted-view.js \
  /views/selection.js web-app/web/views/selection.js \
  /recording-changes.js web-app/web/recording-changes.js \
  /views/scheduled-view.js web-app/web/views/scheduled-view.js \
  /stores/favourites.js web-app/web/stores/favourites.js \
  /stores/on-now.js web-app/web/stores/on-now.js \
  /stores/channel-scan.js web-app/web/stores/channel-scan.js \
  /views/empty-words.js web-app/web/views/empty-words.js \
  /views/on-now-view.js web-app/web/views/on-now-view.js \
  /views/guide-view.js web-app/web/views/guide-view.js \
  /stores/settings.js web-app/web/stores/settings.js \
  /views/settings-view.js web-app/web/views/settings-view.js \
  /views/backup-view.js web-app/web/views/backup-view.js \
  /views/tuner-sharing-view.js web-app/web/views/tuner-sharing-view.js \
  /tuner-sharing.js web-app/web/tuner-sharing.js \
  /backup.js web-app/web/backup.js \
  /playlist.js web-app/web/playlist.js \
  /agents.js web-app/web/agents.js \
  /agent-setups.js web-app/web/agent-setups.js \
  /views/developer-view.js web-app/web/views/developer-view.js \
  /views/index-row.js web-app/web/views/index-row.js \
  /no-channels.js web-app/web/no-channels.js \
  /scan-words.js web-app/web/scan-words.js \
  /streams.js web-app/web/streams.js \
  /views/streams-view.js web-app/web/views/streams-view.js \
  /views/status-checks-view.js web-app/web/views/status-checks-view.js \
  /stores/status-checks.js web-app/web/stores/status-checks.js \
  /status-text.js web-app/web/status-text.js \
  /views/remote-side-view.js web-app/web/views/remote-side-view.js \
  /views/sheets-view.js web-app/web/views/sheets-view.js \
  /views/record-by-time-view.js web-app/web/views/record-by-time-view.js \
  /views/dashboard-view.js web-app/web/views/dashboard-view.js \
  /desktop.js web-app/web/desktop.js \
  /table-sort.js web-app/web/table-sort.js \
  /protect.js web-app/web/protect.js \
  /games-table.js web-app/web/games-table.js \
  /typing.js web-app/web/typing.js \
  /scroll-memory.js web-app/web/scroll-memory.js \
  /gamepad.js web-app/web/gamepad.js \
  /gamepad-layouts.js web-app/web/gamepad-layouts.js \
  /volume-answer.js web-app/web/volume-answer.js \
  /style.css web-app/web/style.css \
  /api web-app/web/api.html \
  /api-page.js web-app/web/api-page.js \
  /api-docs.js web-app/web/api-docs.js \
  /api-page.css web-app/web/api-page.css \
  /openapi/web-app.json $work/openapi/web-app.json \
  /openapi/freetvboxd.json $work/openapi/freetvboxd.json \
  /manifest.webmanifest web-app/web/manifest.webmanifest \
  /favicon.svg web-app/web/favicon.svg \
  /favicon.ico web-app/web/favicon.ico \
  /apple-touch-icon.png web-app/web/apple-touch-icon.png \
  /icon-192.png web-app/web/icon-192.png \
  /icon-512.png web-app/web/icon-512.png \
  /icon-maskable-512.png web-app/web/icon-maskable-512.png \
  /icon-monochrome-512.png web-app/web/icon-monochrome-512.png \
  /fonts/figtree-latin-variable.woff2 web-app/web/fonts/figtree-latin-variable.woff2 \
  /fonts/figtree-latin-ext-variable.woff2 web-app/web/fonts/figtree-latin-ext-variable.woff2
{
  echo '#include <stddef.h>'
  echo '#include "api.h"'
  index=0
  while [ $# -gt 0 ]; do
    file=$(compiled_source "$2" $index)
    emit asset_$index "$file"
    packed=$work/gzip/$index.gz
    gzip -9 -n -c "$file" > "$packed"
    gzip_fields="NULL, 0"
    if worth_gzip "$file" "$packed"; then
      emit gzip_$index "$packed"
      gzip_fields="gzip_$index, sizeof gzip_$index"
    fi
    entries="${entries:-}  {\"$1\", \"$(type_of "$file")\", asset_$index, sizeof asset_$index,
    $gzip_fields, \"$(etag_of "$file")\"},
"
    index=$((index + 1))
    shift 2
  done
  echo 'const struct web_asset web_assets[] = {'
  printf '%s' "$entries"
  echo '};'
  echo 'const unsigned long web_asset_count = sizeof web_assets / sizeof web_assets[0];'
} > $work/web-assets.c
mv $work/web-assets.c $out
for name in web-app freetvboxd; do mv "$work/openapi/$name.json" "$build/generated/openapi/$name.json"; done
echo "$out"
