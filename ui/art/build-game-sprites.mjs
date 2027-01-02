import {execFileSync} from 'node:child_process'
import {existsSync, mkdirSync, mkdtempSync, rmSync, writeFileSync} from 'node:fs'
import {tmpdir} from 'node:os'
import {join} from 'node:path'
import {readRgba, writeAtlas} from './atlas.mjs'

const frames = (name, count) => Array.from({length: count}, (_, i) => `${name}-${i + 1}`)

const fenceCells = kind => [`snake-${kind}-hud`, `snake-${kind}-hud-warn`,
  `snake-${kind}-post-live`, `snake-${kind}-post-warn`, ...frames(`snake-${kind}-live`, 4),
  ...frames(`snake-${kind}-live`, 4).map(cell => `${cell}v`), ...frames(`snake-${kind}-warn`, 2),
  ...frames(`snake-${kind}-warn`, 2).map(cell => `${cell}v`)]

const PARTS = {
  runner: [...frames('hero-run', 6), 'hero-jump', 'hero-land', ...frames('coin', 4),
    ...frames('flyer', 2), 'girder', 'ground-rim', 'ground-body', ...frames('shield', 4),
    ...frames('crate', 2), 'bar', 'bar-left', 'bar-right', 'spring-rest', 'spring-squashed',
    'spring-fired', 'post', 'flag-pole', ...frames('flag', 3), 'rope-anchor', 'rope-grip',
    'rope-collar', ...frames('portal', 4), 'portal-orb', ...frames('bubble', 4),
    ...frames('sparkle', 4), ...frames('impact', 4), ...frames('shatter', 4), ...frames('death', 8),
    ...frames('dust', 4), ...frames('beam', 4), ...frames('beam-base', 2), ...frames('shimmer', 4),
    ...frames('shock', 4), ...frames('hero-white', 3),
    ...['chest', 'limb', 'helmet', 'visor', 'bolt', 'nut', 'chip', 'spark']
      .flatMap(piece => frames(`debris-${piece}`, 8)), 'hero-hang'],
  'tennis-kit': ['paddle-player', 'paddle-computer', 'ball', 'ball-slice', 'ball-smash',
    'point-flash', 'point-burst', 'dust', 'net'],
}
const MARKS = {
  snake: ['snake-life', 'snake-life-used', 'snake-rival', 'snake-bumper', 'snake-bumper-used',
    ...['electric', 'fire', 'stone'].flatMap(fenceCells), 'snake-unlimited'],
  tennis: ['tennis-smash', 'tennis-smash-used', 'tennis-ball', 'tennis-unlimited'],
  bricks: ['bricks-life', 'bricks-life-used', 'bricks-ball', 'bricks-unlimited'],
  runner: ['shield-mark', 'runner-life', 'runner-life-used', 'runner-unlimited'],
  golf: ['golf-star', 'golf-star-used', 'golf-gauge-frame', 'golf-gauge-fill', 'golf-gauge-marker'],
  racer: ['racer-life', 'racer-life-used', 'racer-shield', 'racer-unlimited'],
}
const SHELF_WIDTH = 512
const SPRITE_QUALITY = 90
const FIELD_QUALITY = 85
const ART = new URL('.', import.meta.url).pathname

const cellsWithMarksLast = game => [...PARTS[game] ?? [], ...MARKS[game] ?? []]

const buildGameSprites = ({game, source}) => {
  const work = mkdtempSync(join(tmpdir(), 'game-sprites-'))
  mkdirSync(join(ART, 'sprites'), {recursive: true})
  const cells = cellsWithMarksLast(game)
  const layers = cells.map(cell => readRgba(join(source, `${cell}.png`)))
  const {places, alphaTop} = writeAtlas({layers, shelfWidth: SHELF_WIDTH, quality: SPRITE_QUALITY,
    work, name: game, outFile: join(ART, 'sprites', `${game}.jpg`)})
  const lines = [`alpha ${alphaTop}`,
    ...places.map(({x, y}, i) => `${cells[i]} ${x} ${y} ${layers[i].w} ${layers[i].h}`)]
  writeFileSync(join(ART, 'sprites', `${game}.txt`), `${lines.join('\n')}\n`)
  if (existsSync(join(source, 'field.png'))) writeField({game, source, work})
  rmSync(work, {recursive: true})
}

const writeField = ({game, source, work}) => {
  const ppm = join(work, 'field.ppm')
  execFileSync('ffmpeg', ['-v', 'error', '-y', '-i', join(source, 'field.png'), ppm])
  execFileSync('cjpeg', ['-quality', String(FIELD_QUALITY), '-optimize', '-outfile',
    join(ART, 'fields', `${game}.jpg`), ppm])
}

const [game, source] = process.argv.slice(2)
if (!cellsWithMarksLast(game).length || !source) {
  throw new Error('Usage: node ui/art/build-game-sprites.mjs <game> <cells directory>')
}
buildGameSprites({game, source})
