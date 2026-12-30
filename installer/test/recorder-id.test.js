import {test} from 'node:test'
import assert from 'node:assert/strict'
import {networkSavedCommand} from '../src/install.js'
import {isRecorderId} from '../src/recorder-id.js'

const ID = '0123456789abcdef'.repeat(2)
const NOT_IDS = [undefined, null, '', 7, 'network', ID.toUpperCase(), `${ID}0`, `${ID}\n`, `${ID.slice(1)} `]

test('a command on the box takes only an id of the recorder', () => {
  assert.match(networkSavedCommand(ID), new RegExp(`/networks/${ID}/config `))
  for (const id of NOT_IDS) {
    assert.equal(isRecorderId(id), false)
    assert.throws(() => networkSavedCommand(id), /not an id/)
  }
})
