import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {test} from 'node:test'
import {fileURLToPath} from 'node:url'

const SCRIPT = fileURLToPath(new URL('./test-image.sh', import.meta.url))
const DAY_SECONDS = 86400

test('only an image that no checkout used for two days is removed', (t) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'test-image-'))
  t.after(() => fs.rmSync(root, {recursive: true, force: true}))
  const uses = path.join(root, 'test-images')
  fs.mkdirSync(uses)
  const usedDaysAgo = (tag, days) => {
    const file = path.join(uses, `box-${tag}`)
    fs.writeFileSync(file, '')
    const time = Date.now() / 1000 - days * DAY_SECONDS
    fs.utimesSync(file, time, time)
  }
  usedDaysAgo('today', 0.1)
  usedDaysAgo('old', 3)
  fs.writeFileSync(path.join(root, 'docker'), `#!/bin/sh
case "$1" in
  images) printf 'box:%s\\n' today old unknown ;;
  rmi) echo "$2" >> ${root}/removed ;;
esac
`, {mode: 0o755})
  const {status, stdout, stderr} = spawnSync('sh', [SCRIPT, 'box', 'tools/box-shell'],
    {encoding: 'utf8', env: {...process.env, FREETVBOX_CACHE: root, PATH: `${root}:${process.env.PATH}`}})
  assert.equal(status, 0, stderr)
  assert.match(stdout, /^box:[0-9a-f]{12}\n$/)
  assert.equal(fs.readFileSync(path.join(root, 'removed'), 'utf8'), 'box:old\n')
  assert.deepEqual(fs.readdirSync(uses).sort(), [`box-${stdout.trim().slice(4)}`, 'box-today', 'box-unknown'].sort())
})
