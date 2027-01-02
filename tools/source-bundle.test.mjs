import assert from 'node:assert/strict'
import {execFileSync, spawnSync} from 'node:child_process'
import {copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync,
  rmSync, symlinkSync, writeFileSync} from 'node:fs'
import {tmpdir} from 'node:os'
import path from 'node:path'
import test from 'node:test'
import {fileURLToPath} from 'node:url'

const root = fileURLToPath(new URL('../', import.meta.url))
const version = '1.0.17-mighty'
const base = `freetvbox-${version}`

test('MightyBox source preview export', async (t) => {
  const dir = mkdtempSync(path.join(tmpdir(), 'mighty-source-'))
  t.after(() => rmSync(dir, {recursive: true, force: true}))
  const file = (...parts) => path.join(dir, ...parts)
  const options = {cwd: dir, encoding: 'utf8'}
  const git = (...args) => execFileSync('git', args, options).trim()
  // A local checkout of HEAD lets this test run even while editing the script.
  git('clone', '--quiet', '--local', '--shared', root, '.')
  copyFileSync(path.join(root, 'tools/source-bundle.sh'), file('tools/export-test.sh'))
  const run = (...args) => {
    const result = spawnSync('sh', ['tools/export-test.sh', ...args], options)
    if (result.error) throw result.error
    return result
  }

  await t.test('refuses unsupported modes without touching existing files', () => {
    mkdirSync(file('keep'))
    writeFileSync(file('keep', 'sentinel'), 'original')
    for (const mode of [[], ['all'], ['third-party'], ['voice-kit'], ['unknown']]) {
      const result = run(version, 'keep', ...mode)
      assert.equal(result.status, 1)
      assert.match(result.stderr, /Source preview only/)
      assert.equal(readFileSync(file('keep', 'sentinel'), 'utf8'), 'original')
    }
    assert.equal(run(version, 'keep', 'freetvbox').status, 1)
    assert.deepEqual(readdirSync(file('keep')), ['sentinel'])
  })

  await t.test('rejects unsafe versions and linked destinations', () => {
    assert.equal(run('../escape', 'unsafe', 'freetvbox').status, 1)
    assert.equal(existsSync(file('unsafe')), false)
    symlinkSync(file('keep'), file('link'), 'junction')
    assert.equal(run(version, 'link', 'freetvbox').status, 1)
    assert.equal(run(version, 'link/output', 'freetvbox').status, 1)
    assert.deepEqual(readdirSync(file('keep')), ['sentinel'])
  })

  await t.test('exports only tracked files and records the exact commit', () => {
    mkdirSync(file('third-party'))
    writeFileSync(file('third-party', 'compiled.o'), 'object')
    symlinkSync(file('keep'), file('third-party', 'external'), 'junction')
    const out = 'new export'
    const result = run(version, out, 'freetvbox')
    assert.equal(result.status, 0, result.stderr)
    assert.deepEqual(readdirSync(file(out)).sort(), [`${base}.ref.txt`, `${base}.tar.gz`])
    assert.equal(readFileSync(file(out, `${base}.ref.txt`), 'utf8'), `HEAD ${git('rev-parse', 'HEAD')}\n`)
    const entries = execFileSync('tar', ['-tzf', file(out, `${base}.tar.gz`)], options)
      .trim().split(/\r?\n/).filter((entry) => !entry.endsWith('/'))
    const tracked = git('ls-tree', '-r', '--name-only', 'HEAD').split(/\r?\n/)
    assert.deepEqual(entries, tracked.map((entry) => `${base}/${entry}`))
  })

  await t.test('rejects tracked changes before creating the destination', () => {
    writeFileSync(file('README.md'), 'local change')
    const result = run(version, 'dirty', 'freetvbox')
    assert.equal(result.status, 1)
    assert.match(result.stderr, /uncommitted tracked changes/)
    assert.equal(existsSync(file('dirty')), false)
  })
})
