#!/bin/sh
set -eu
unset CDPATH
cd "$(dirname "$0")/.."
[ "$#" -eq 1 ] && [ -n "$1" ] || { echo "usage: tools/licences.sh <output-folder>" >&2; exit 2; }
version=$(sed -n 's/^#define FREETVBOXD_VERSION "\(.*\)"$/\1/p' freetvboxd/freetvboxd.c)
[ -n "$version" ] || { echo "No FREETVBOXD_VERSION in freetvboxd/freetvboxd.c" >&2; exit 1; }
node --input-type=module - "$1" "$version" <<'JS'
import fs from 'node:fs'
import path from 'node:path'

const [out, version] = process.argv.slice(2)
const files = new Map()
const copy = (source, name = path.basename(source)) => files.set(name, fs.readFileSync(source))
copy('LICENSE')
copy('THIRD-PARTY-NOTICES.md')
copy('voice/NOTICES.txt', 'VOICE-KIT-NOTICES.txt')
for (const name of fs.readdirSync('licences/texts')) {
  if (name.endsWith('.txt')) copy(path.join('licences/texts', name))
}
for (const [source, name] of [
  ['web-app/web/vendor/LICENSE', 'Vue-MIT.txt'],
  ['web-app/web/fonts/figtree-OFL.txt', 'Figtree-Web-OFL.txt'],
  ['ui/fonts/OFL.txt', 'Figtree-UI-OFL.txt'],
]) {
  const notice = fs.readFileSync(source)
  if (![...files.values()].some((text) => text.equals(notice))) files.set(name, notice)
}
files.set('SOURCE-OFFER.txt', Buffer.from(`MightyBox RC4 (device version ${version})
Modified by @euphuzadan on 31 December 2026 from James Furey's Freetvbox v1.0.16.
See LICENSE for GPLv3 and the additional permission under section 7.

RC4 is a source-only preview. There is no supported MightyBox binary release.
The review archive freetvbox-${version}.tar.gz contains the fork source.
Its companion file freetvbox-${version}.ref.txt identifies the Git commit.
The upstream Freetvbox release does not include MightyBox changes.

Before distributing any binaries, provide the matching source and all
required dependency sources and notices. The review archive alone is
incomplete for that purpose. See docs/licences.md in the source tree.
`))

// The daemon embeds every file in this directory. Refuse unrelated or changed
// entries before writing anything, even if they use a generated file name.
const refuse = (file) => {
  console.error(`Unsafe licence output at ${file}. Choose a new directory.`)
  process.exit(1)
}
const dir = path.resolve(out)
for (let current = dir; ; current = path.dirname(current)) {
  const stat = fs.lstatSync(current, {throwIfNoEntry: false})
  if (stat && !stat.isDirectory()) refuse(current)
  if (current === path.dirname(current)) break
}
fs.mkdirSync(dir, {recursive: true})
for (const name of fs.readdirSync(dir)) {
  const file = path.join(dir, name)
  if (!files.has(name) || !fs.lstatSync(file).isFile() ||
      !fs.readFileSync(file).equals(files.get(name))) refuse(file)
  files.delete(name)
}
for (const [name, data] of files) fs.writeFileSync(path.join(dir, name), data, {flag: 'wx'})
JS
