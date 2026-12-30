import assert from 'node:assert/strict'
import test from 'node:test'
import { drawingLabels, findJoinedWords, findLabels } from './check-text.mjs'

const LIVE_1_0_13 = 'Number keysExitBackInfoMenuLangTextClearAVPVR?EPGOK123456789*0#\n'
  + '123 button123…12345TVGuide6789InfoClear0TextAvMenuBackExitOKRNetflixApps'
const REMOTE = '<svg><text class="word">Exit</text><text>Back<!--v-if--></text><text>\nInfo</text>'
  + '<text>Menu</text></svg>'

test('the label runs of the 1.0.13 guide are found', () => {
  assert.equal(findJoinedWords(LIVE_1_0_13).length, 2)
})

test('addresses, file names, commands and model numbers are not label runs', () => {
  assert.deepEqual(findJoinedWords('github.com/furey/freetvbox/releases/download/v1.0.13/Freetvbox-Installer-1.0.13-Mac.dmg '
    + 'LD_LIBRARY_PATH=/lib:/usr/lib BuzzyBee_v1.1_image.zip WD11PURZ PhoenixDVR HeroesAgainstDemons.gg'), [])
})

test('the labels of a drawing are found with or without spaces between them', () => {
  const labels = drawingLabels(REMOTE)
  assert.deepEqual(labels, ['exitbackinfomenu'])
  assert.deepEqual(findLabels({ text: 'Your remote Exit Back\nInfo Menu', labels }), labels)
  assert.deepEqual(findLabels({ text: 'Press Exit or Back', labels }), [])
})

test('a tag inside a tag leaves no part of a tag in a label', () => {
  const label = 'Press <b<i>>the big</b> red <!--v-if-->button'
  assert.deepEqual(drawingLabels(`<svg><text>${label}</text></svg>`), ['pressthebigredbutton'])
})
