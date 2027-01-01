import {test} from 'node:test'
import assert from 'node:assert/strict'
import {boxLine, boxRow} from '../src/find-words.js'

const HOST = '192.168.1.41'
const service = {host: HOST, kind: 'service-mode', mac: '0c:56:5c:8b:21:d4', addresses: [{host: HOST}]}
const cut = (uninstall) => ({...service, kind: 'unfinished', uninstall})

test('a cut uninstall is named as that, with the command that finishes it', () => {
  assert.match(boxRow(cut('stopped'))[1], /^Fetch Mighty with an unfinished uninstall, MAC ends in /)
  assert.equal(boxLine(cut('stopped')),
    `The last uninstall didn’t finish. To finish it, run "freetvbox uninstall ${HOST}".`)
  assert.match(boxLine(cut('running')), /Leave it on\.$/)
  assert.match(boxLine(cut('waiting')), /off and on at the wall\.$/)
  for (const state of ['stopped', 'running', 'waiting']) assert.doesNotMatch(boxRow(cut(state))[1], /ready/)
})

test('a box of another computer is not called ready, and a plain one is', () => {
  const locked = {...service, locked: true, banner: 'freetvbox-21d4 login:'}
  assert.equal(boxRow(locked)[1], 'Fetch Mighty with Freetvbox, saved password not on this computer')
  assert.match(boxRow(service)[1], /^Service Mode \(ready to install\), MAC ends in /)
  assert.equal(boxLine(service), null)
})

test('an installed box keeps its row, and a silent one its repair line', () => {
  const installed = {host: HOST, kind: 'installed', version: '1.0.16', tuners: 4, mac: 'm',
    addresses: [{host: HOST, network: 'Ethernet'}, {host: '192.168.1.9', network: 'Wi-Fi'}]}
  assert.deepEqual(boxRow(installed),
    [`${HOST} (Ethernet), 192.168.1.9 (Wi-Fi)`, 'Freetvbox 1.0.16 installed, 4 tuners, MAC m'])
  assert.match(boxLine({...installed, isSilent: true}), /run "freetvbox install 192\.168\.1\.41"/)
})
