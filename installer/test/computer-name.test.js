import {test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'
import {DATA_DIR} from '../src/box.js'
import {computerName, nameComputerCommand, readInstallerComputer} from '../src/computer-name.js'

test('the name of the computer is plain and has no network ending', () => {
  assert.equal(computerName('Lounge-iMac.local'), 'Lounge-iMac')
  assert.equal(computerName('DESKTOP-EXAMPLE'), 'DESKTOP-EXAMPLE')
  assert.equal(computerName('`rm -rf`;$(x)'), 'rm -rf(x)')
  assert.equal(computerName(''), '')
  assert.equal(computerName('a'.repeat(90)).length, 40)
})

test('the name goes to the box as it is, quotes too', async () => {
  const dataDir = await fs.mkdtemp(path.join(os.tmpdir(), 'computer-name-'))
  execFileSync('sh', ['-c', nameComputerCommand({dataDir, name: 'Sam\'s PC'})])
  assert.equal(await fs.readFile(path.join(dataDir, 'installed-from'), 'utf8'), 'Sam\'s PC\n')
  await fs.rm(dataDir, {recursive: true})
})

test('the installer reads the name back from the box, and only its first line', async () => {
  const dataDir = await fs.mkdtemp(path.join(os.tmpdir(), 'computer-name-'))
  const shell = {run: async (command) => ({code: 0,
    output: execFileSync('sh', ['-c', command.replace(DATA_DIR, dataDir)], {encoding: 'utf8'})})}
  assert.equal(await readInstallerComputer({shell}), null)
  await shell.run(nameComputerCommand({dataDir, name: 'Sam\'s PC'}))
  await fs.appendFile(path.join(dataDir, 'installed-from'), 'another line\n')
  assert.equal(await readInstallerComputer({shell}), 'Sam\'s PC')
  await fs.rm(dataDir, {recursive: true})
})

test('a box without the name gives none', async () => {
  const shellWith = (output) => ({run: async () => ({code: 0, output})})
  assert.equal(await readInstallerComputer({shell: shellWith('')}), null)
  assert.equal(await readInstallerComputer({shell: shellWith('Lounge-iMac\n')}), 'Lounge-iMac')
})
