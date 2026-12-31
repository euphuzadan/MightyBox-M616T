import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'

const MEASURED_MB = {alpine: 58.2, voiceKit: 76.3, gameArt: 23.2}
const read = (file) => fs.readFileSync(new URL(`../../${file}`, import.meta.url), 'utf8')

test('the build step names the measured size, in the installer and in the pretend run of the app', () => {
  const size = `(downloads about ${Math.round(MEASURED_MB.alpine)} MB)`
  for (const file of ['installer/src/install.js', 'installer-app/src/fake-core.js']) {
    assert.ok(read(file).includes(`Build Alpine Linux on the box ${size}`), file)
  }
  assert.ok(read('installer/src/install.js')
    .includes(`Bluetooth (downloads about ${Math.round(MEASURED_MB.voiceKit)} MB)`))
})

test('the guides name the total of the downloads', () => {
  const total = Object.values(MEASURED_MB).reduce((sum, size) => sum + size, 0)
  const rounded = Math.ceil(total / 10) * 10
  for (const file of ['README-upstream.md', 'docs/install.md']) {
    assert.match(read(file), new RegExp(`about ${rounded}&nbsp;MB of downloads`), file)
  }
})
