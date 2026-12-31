import {test} from 'node:test'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

test('relay routes validate discovery and playback using one snapshot', (t) => {
  const work = fs.mkdtempSync(path.join(os.tmpdir(), 'relay-routes-'))
  t.after(() => fs.rmSync(work, {recursive: true, force: true}))
  const binary = path.join(work, 'test-routes')
  execFileSync('cc', ['-std=c11', '-Wall', '-Wextra', '-Werror', '-o', binary,
    'relay_routes_test.c', '../relay_routes.c'], {cwd: fileURLToPath(new URL('.', import.meta.url))})
  execFileSync(binary, [path.join(work, 'routes.conf')])
})
