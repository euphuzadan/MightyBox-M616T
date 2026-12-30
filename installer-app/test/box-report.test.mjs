import {test} from 'node:test'
import assert from 'node:assert/strict'
import {readBoxReport} from '../src/box-report.js'
import {NO_REPLY, OTHER_COMPUTER, describeReportFailure} from '../src/report-words.js'
import {anotherBox} from '../../installer/src/same-box.js'

const BOX = {host: '192.0.2.52', mac: '02:00:00:00:00:52'}
const stopWith = async ({error, isSaved = true}) => readBoxReport({...BOX, hasLogin: async () => isSaved,
  read: async () => { throw Object.assign(new Error('x'), error) }}).catch(({reportStop}) => reportStop)

test('the text is the report of the command, and it says when the drive is missing', async () => {
  const {text, isShort} = await readBoxReport({...BOX, read: async ({host}) => ({host})})
  assert.equal(text, '{\n  "host": "192.0.2.52"\n}')
  assert.equal(isShort, true)
  const whole = await readBoxReport({...BOX, read: async () => ({drive: 'mounted', storage: {ok: true}})})
  assert.equal(whole.isShort, false)
})

test('no login on this computer and no reply are told apart', async () => {
  assert.equal(await stopWith({error: {code: 'auth'}, isSaved: false}), OTHER_COMPUTER)
  assert.equal(await stopWith({error: {code: 'auth', keyRefused: true}}), OTHER_COMPUTER)
  assert.equal(await stopWith({error: {code: 'auth', keyRefused: false}}), NO_REPLY)
  for (const code of ['connect', 'closed', 'timeout']) assert.equal(await stopWith({error: {code}}), NO_REPLY)
  assert.equal(await stopWith({error: {}}), null)
  assert.equal(await stopWith({error: {code: 'auth', isOther: true}, isSaved: false}), null)
})

test('any other stop keeps its own words and always says what to do next', () => {
  assert.match(describeReportFailure(anotherBox()).advice, /Search for the box again/)
  assert.deepEqual(describeReportFailure(new Error('Odd.')),
    {message: 'Odd.', advice: 'Wait 2 minutes, then click Try again.', isOtherComputer: false, isNoReply: false})
})
