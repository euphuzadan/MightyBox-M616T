import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'

const home = await fs.mkdtemp(path.join(os.tmpdir(), 'unfinished-install-'))
process.env.FREETVBOX_HOME = home
const {forgetUnfinishedInstall, noteForThisBox, noteSettingsBack, noteUnfinishedInstall, unfinishedInstall, UNFINISHED_FILE} =
  await import('../src/unfinished-install.js')
const {knownBoxes, boxDirectory} = await import('../src/state.js')
const MAC = '02:00:00:00:00:40'

test('an unfinished install keeps its answers until it is forgotten', async () => {
  assert.equal(await unfinishedInstall(MAC), null)
  await noteUnfinishedInstall({mac: MAC, action: 'install', answers: {'import-series': false}})
  assert.deepEqual(await unfinishedInstall(MAC),
    {action: 'install', answers: {'import-series': false}, backupFile: null, withoutTv: false})
  await noteUnfinishedInstall({mac: MAC, action: 'install', withoutTv: true})
  assert.equal((await unfinishedInstall(MAC)).withoutTv, true)
  assert.deepEqual(await knownBoxes(), [])
  await forgetUnfinishedInstall(MAC)
  assert.equal(await unfinishedInstall(MAC), null)
})

test('the note keeps every word when the settings came back, and an older note has no such word', async () => {
  const note = {action: 'install', answers: {source: 'last-install'}, backupFile: '/a.json', withoutTv: true,
    ranFreetvbox: true, settingsCame: false, installId: '20261221104000'}
  await noteUnfinishedInstall({mac: MAC, ...note})
  assert.deepEqual(await unfinishedInstall(MAC), note)
  await noteSettingsBack(MAC)
  assert.deepEqual(await unfinishedInstall(MAC), {...note, settingsCame: true})
  await noteUnfinishedInstall({mac: MAC, action: 'install'})
  assert.equal('settingsCame' in await unfinishedInstall(MAC), false)
  await forgetUnfinishedInstall(MAC)
  await noteSettingsBack(MAC)
  assert.equal(await unfinishedInstall(MAC), null)
})

test('the restore itself notes that the settings came back, before anything after it can stop', async () => {
  const {bringAcross} = await import('../src/bring-across.js')
  const say = () => {}
  const ui = {title: say, info: say, warn: say, line: say, table: say, step: async (_label, action) => action()}
  const shell = {upload: async () => {}, run: async () => ({code: 0, output: ''})}
  const cameWith = async ({source, brought}) => {
    await noteUnfinishedInstall({mac: MAC, action: 'install', answers: {source}, settingsCame: false})
    await bringAcross({shell, client: {call: async () => ({entries: []})}, ui, mac: MAC,
      restoreKept: async () => ({brought}), restoreFile: async () => ({brought, failed: !brought}),
      readPlan: async () => { throw new Error('The box closed the connection.') },
      chosen: {answers: {source, 'import-recordings': true}, sources: {fetch: null,
        lastInstall: {recordings: 0, hasSettings: true, sets: [{id: '2', recordings: 0, hasSettings: true}]}}}})
      .then(assert.fail, ({message}) => assert.match(message, /closed/))
    return (await unfinishedInstall(MAC)).settingsCame
  }
  for (const source of ['file', 'last-install']) {
    assert.equal(await cameWith({source, brought: true}), true, source)
    assert.equal(await cameWith({source, brought: false}), false, source)
  }
  assert.equal(await cameWith({source: 'fetch', brought: true}), false)
  await forgetUnfinishedInstall(MAC)
})

test('a note whose settings came back goes once Freetvbox is not on the box any more', async () => {
  const kept = async ({isInstalled, ...note}) => {
    await noteUnfinishedInstall({mac: MAC, action: 'install', answers: {source: 'file'}, ...note})
    const seen = await noteForThisBox({mac: MAC, isInstalled})
    assert.deepEqual(await unfinishedInstall(MAC), seen)
    return Boolean(seen)
  }
  assert.equal(await kept({settingsCame: true, isInstalled: false}), false)
  assert.equal(await kept({settingsCame: true, isInstalled: true}), true)
  assert.equal(await kept({settingsCame: false, isInstalled: false}), true)
  assert.equal(await kept({isInstalled: false}), true)
  await forgetUnfinishedInstall(MAC)
})

test('a damaged note or a box without a MAC address means no unfinished install', async () => {
  await noteUnfinishedInstall({mac: MAC, action: 'install'})
  await fs.writeFile(path.join(boxDirectory(MAC), UNFINISHED_FILE), '{"action":"format"}')
  assert.equal(await unfinishedInstall(MAC), null)
  await noteUnfinishedInstall({mac: null, action: 'install'})
  assert.equal(await unfinishedInstall(null), null)
  await fs.rm(home, {recursive: true})
})
