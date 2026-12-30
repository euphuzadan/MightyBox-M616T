import assert from 'node:assert/strict'
import {test} from 'node:test'
import {describeStart, readStarts} from './game-start-times.mjs'

const log = `FREETVBOXD KEY CODE=1 RAW=0 KIND=1 AT_MS=5000
FREETVBOXD GAME START STAGE=ASKED GAME=snake AT_MS=5012
FREETVBOXD GAME START STAGE=BLACK GAME=snake AT_MS=5071
FREETVBOXD GAME ART PART=cover GAME=snake MS=1100 AT_MS=6115
FREETVBOXD GAME START STAGE=COVER GAME=snake AT_MS=6500
FREETVBOXD UI FRAME TIMES SCENE=cover-entrance UI_HEIGHT=1080 FRAMES=50
FREETVBOXD KEY CODE=1 RAW=0 KIND=1 AT_MS=9000
FREETVBOXD GAME START STAGE=START GAME=snake AT_MS=9010
GAMES RUNNER BOARD GAME=snake WIDTH=1 HEIGHT=1 STARTED=1 ART=1 LOAD_US=488319 AT_MS=9600
FREETVBOXD GAME START STAGE=ASKED GAME=file AT_MS=20000`

test('each start has its stages from the key press', () => {
  const [snake, file] = readStarts(log)
  assert.equal(snake.key, 5000)
  assert.deepEqual(snake.stages.map(({name}) => name), ['ASKED', 'BLACK', 'COVER', 'START'])
  assert.match(describeStart(snake), /BLACK 71 ms, COVER 1500 ms/)
  assert.match(describeStart(snake), /game program load: 488 ms/)
  assert.match(describeStart(snake), /entrance frames: UI_HEIGHT=1080 FRAMES=50/)
  assert.equal(file.key, null)
})
