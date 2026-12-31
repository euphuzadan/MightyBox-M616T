import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {DOWNLOAD_PAGES, VERSION_FILES, setVersion} from '../../tools/set-version.mjs'

const root = path.resolve(import.meta.dirname, '../..')
const read = (folder, file) => fs.readFileSync(path.join(folder, file), 'utf8')

test('preview pages have no direct downloads and bootstrap scripts have no signing key', () => {
  assert.deepEqual(DOWNLOAD_PAGES, [])
  for (const page of ['README.md', 'README-upstream.md', 'installer/README.md']) {
    assert.doesNotMatch(read(root, page), /releases\/(latest\/)?download\//, page)
  }
  assert.match(read(root, 'install.sh'), /^INSTALLER_KEY=''$/m)
  assert.match(read(root, 'install.ps1'), /\$InstallerKeyModulus = ''/)
  for (const file of ['install.sh', 'install.ps1']) {
    assert.ok(read(root, file).includes('https://github.com/euphuzadan/MightyBox-M616T/releases'))
    assert.ok(read(root, file).includes('No signed installer is available.'))
  }
})

test('the installer and daemon share a version that fits the device', () => {
  const {version} = JSON.parse(read(root, 'installer/package.json'))
  assert.match(version, /^[1-9]\d*\.\d+\.\d+-mighty$/)
  assert.ok(version.length <= 15, version)
  const daemon = read(root, 'freetvboxd/freetvboxd.c')
  assert.equal(/^#define FREETVBOXD_VERSION "([^"]+)"$/m.exec(daemon)?.[1], version)
})

test('version changes are scoped to MightyBox versions and never edit download pages', async (t) => {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'set-version-'))
  t.after(() => fs.rmSync(folder, {recursive: true, force: true}))
  for (const file of VERSION_FILES) {
    fs.mkdirSync(path.dirname(path.join(folder, file)), {recursive: true})
    fs.copyFileSync(path.join(root, file), path.join(folder, file))
  }
  for (const version of ['1.0.16-mighty', '2.0.0-mighty', '1.0.1234-mighty']) {
    await setVersion({root: folder, version})
    assert.equal(JSON.parse(read(folder, 'installer/package.json')).version, version)
    assert.ok(read(folder, 'freetvboxd/freetvboxd.c').includes('#define FREETVBOXD_VERSION "' + version + '"'))
  }
  const contents = () => VERSION_FILES.map((file) => read(folder, file))
  const before = contents()
  for (const version of ['latest', '1.0.15', 'v1.0.15', '1.0.15-mighty-extra']) {
    await assert.rejects(setVersion({root: folder, version}), /not a MightyBox version/)
  }
  await assert.rejects(setVersion({root: folder, version: '1.0.12345-mighty'}), /15 characters/)
  assert.deepEqual(contents(), before)
})
