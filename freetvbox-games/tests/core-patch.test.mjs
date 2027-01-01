import {test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

const cores = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'cores')
const shippedPatch = path.join(cores, 'patches', 'clownmdemu-restored-colours.patch')
const lines = (...words) => words.map((word) => `${word}\r\n`).join('')
const ORIGINAL = lines('one', 'two', 'three', 'four', 'five')

const makeCore = () => {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'core-patch-'))
  const core = path.join(folder, 'core')
  const file = path.join(core, 'core.c')
  const git = (...args) => execFileSync('git', ['-C', core, '-c', 'user.name=t', '-c', 'user.email=t@example.com', ...args],
    {encoding: 'utf8'})
  fs.mkdirSync(core)
  git('init', '-q')
  git('config', 'core.autocrlf', 'false')
  fs.writeFileSync(file, ORIGINAL)
  git('add', 'core.c')
  git('commit', '-qm', 'core')
  const patchOf = (name, text) => {
    const patch = path.join(folder, `${name}.patch`)
    fs.writeFileSync(file, text)
    fs.writeFileSync(patch, git('diff'))
    fs.writeFileSync(file, ORIGINAL)
    return patch
  }
  const run = (...patch) => execFileSync('sh', [path.join(cores, 'patch-core.sh'), core, ...patch])
  return {patchOf, run, read: () => fs.readFileSync(file, 'utf8')}
}

test('a core gets the patch of the last run, whichever patch it had before', () => {
  const {patchOf, run, read} = makeCore()
  const texts = {first: lines('one', 'two', 'first', 'four', 'five'),
    second: lines('notice', 'one', 'two', 'first', 'four', 'second')}
  const patches = Object.fromEntries(Object.entries(texts).map(([name, text]) => [name, patchOf(name, text)]))
  for (const name of ['first', 'first', 'second', 'second', 'first']) {
    run(patches[name])
    assert.equal(read(), texts[name], name)
  }
  run()
  assert.equal(read(), ORIGINAL)
  run()
  assert.equal(read(), ORIGINAL)
})

test('the changed file of the Mega Drive core starts with a dated notice, with the line ends of the file', () => {
  const [header, ...added] = fs.readFileSync(shippedPatch, 'utf8').split('\n').filter((line) => /^(@@|\+)/.test(line))
    .slice(1)
  assert.match(header, /^@@ -1,/)
  const notice = added.slice(0, added.findIndex((line) => line.startsWith('@@'))).join('\n')
  assert.match(notice, /^\+\/\* Changed by the Freetvbox project .* on 31 December 2026/)
  assert.match(notice, /GNU Affero General Public License, version 3 or later\. \*\/\r/)
  assert.ok(notice.split('\n').every((line) => line.endsWith('\r')))
})
