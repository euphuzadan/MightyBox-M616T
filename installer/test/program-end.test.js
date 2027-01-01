import {test} from 'node:test'
import assert from 'node:assert/strict'
import {spawn} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

const PROGRAM = fileURLToPath(new URL('../bin/freetvbox.js', import.meta.url))
const HELD_CONNECTION = 'data:text/javascript,' + encodeURIComponent(
  'import net from "node:net";' +
  'const box = net.createServer(() => {});' +
  'box.listen(0, "127.0.0.1", () => net.connect(box.address().port, "127.0.0.1"))')
const LONGEST_MS = 20000

const runWithHeldConnection = ({args, home}) => new Promise((resolve) => {
  const program = spawn(process.execPath, ['--import', HELD_CONNECTION, PROGRAM, ...args],
    {env: {...process.env, FREETVBOX_HOME: home, NO_COLOR: '1'}, stdio: ['ignore', 'pipe', 'pipe']})
  let output = ''
  program.stdout.on('data', (data) => { output += data })
  const limit = setTimeout(() => program.kill('SIGKILL'), LONGEST_MS)
  program.on('close', (code, signal) => {
    clearTimeout(limit)
    resolve({code, signal, output})
  })
})

test('the program ends after a stop, also while the box holds a connection open', async (t) => {
  const home = fs.mkdtempSync(path.join(os.tmpdir(), 'program-end-'))
  t.after(() => fs.rmSync(home, {recursive: true, force: true}))
  const {code, signal, output} = await runWithHeldConnection({args: ['check'], home})
  assert.deepEqual([code, signal], [1, null])
  assert.match(output, /Stopped: This command needs the box address\./)
  assert.match(output, /What to do: Run "freetvbox find" to list boxes\./)
  assert.match(output, /\.log/)
  const [log] = fs.readdirSync(path.join(home, 'logs'))
  assert.match(fs.readFileSync(path.join(home, 'logs', log), 'utf8'), /check: stopped/)
})
