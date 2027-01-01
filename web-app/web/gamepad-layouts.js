export const RETRO_BUTTONS = ['b', 'y', 'select', 'start', 'up', 'down', 'left', 'right', 'a', 'x',
  'l', 'r', 'l2', 'r2']

export const KEYBOARD = {
  ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right',
  KeyX: 'a', KeyZ: 'b', KeyS: 'x', KeyA: 'y', KeyQ: 'l', KeyW: 'r', Digit1: 'l2', Digit2: 'r2',
  Enter: 'start', ShiftLeft: 'select', ShiftRight: 'select',
}

export const layoutFor = (system) => {
  if (CONSOLES[system]) return {...CONSOLES[system], id: system}
  return {...CONSOLES.snes, id: '', name: ''}
}

export const retroMask = (pressed) =>
  [...pressed].reduce((mask, id) => mask | (1 << RETRO_BUTTONS.indexOf(id)), 0)

export const opensLink = ({code, target}) => code === 'Enter' && Boolean(target.closest?.('a[href]'))

export const sourceUrl = (version) => /^\d+\.\d+\.\d+$/.test(version ?? '')
  ? `${RELEASES}/tag/v${version}`
  : RELEASES

const RELEASES = 'https://github.com/furey/freetvbox/releases'

export const autoPadMode = ({wasPlaying, playing, padMode, openedFrom}) => {
  const started = playing === true && wasPlaying !== true
  const ended = playing === false && wasPlaying === true
  if (started && padMode !== 'gamepad') return {padMode: 'gamepad', openedFrom: padMode}
  if (ended && openedFrom) return {padMode: openedFrom, openedFrom: null}
  return {padMode, openedFrom}
}

export const tapKeyFor = (retro, playing) => (playing === false ? MENU_TAPS : GAME_TAPS)[retro]

export const keyboardHints = (layout) => buttonsOf(layout)
  .map(({retro, label, shape}) => ({label: shape ? SHAPE_NAMES[shape] : label,
    key: keyNameOf(retro)}))
  .filter(({key}) => key)

export const buttonsOf = (layout) => [...layout.face.buttons, ...layout.shoulders.left,
  ...layout.shoulders.right, ...layout.system]

const button = (retro, label, more = {}) => ({retro, label, ...more})

const NO_SHOULDERS = {left: [], right: []}
const SELECT_START = [button('select', 'Select'), button('start', 'Start')]
const PAIR = {arrangement: 'pair', buttons: [button('b', 'B', {slot: 'low'}),
  button('a', 'A', {slot: 'high'})]}
const NUMBERED_PAIR = {arrangement: 'pair', buttons: [button('b', '1', {slot: 'low'}),
  button('a', '2', {slot: 'high'})]}

const CONSOLES = {
  nes: {name: 'NES', face: PAIR, shoulders: NO_SHOULDERS, system: SELECT_START},
  gb: {name: 'Game Boy', face: PAIR, shoulders: NO_SHOULDERS, system: SELECT_START},
  gbc: {name: 'Game Boy Color', face: PAIR, shoulders: NO_SHOULDERS, system: SELECT_START},
  gba: {name: 'Game Boy Advance', face: PAIR,
    shoulders: {left: [button('l', 'L')], right: [button('r', 'R')]}, system: SELECT_START},
  snes: {name: 'Super Nintendo', face: {arrangement: 'diamond', buttons: [
    button('x', 'X', {slot: 'top', tint: 'blue'}),
    button('y', 'Y', {slot: 'left', tint: 'green'}),
    button('a', 'A', {slot: 'right', tint: 'red'}),
    button('b', 'B', {slot: 'bottom', tint: 'yellow'}),
  ]}, shoulders: {left: [button('l', 'L')], right: [button('r', 'R')]}, system: SELECT_START},
  megadrive: {name: 'Mega Drive', face: {arrangement: 'row', buttons: [
    button('l', 'X', {slot: 'x'}), button('x', 'Y', {slot: 'y'}), button('r', 'Z', {slot: 'z'}),
    button('y', 'A', {slot: 'a'}), button('b', 'B', {slot: 'b'}), button('a', 'C', {slot: 'c'}),
  ]}, shoulders: NO_SHOULDERS, system: [button('select', 'Mode'), button('start', 'Start')]},
  mastersystem: {name: 'Master System', face: NUMBERED_PAIR, shoulders: NO_SHOULDERS,
    system: [button('start', 'Pause')]},
  gamegear: {name: 'Game Gear', face: NUMBERED_PAIR, shoulders: NO_SHOULDERS,
    system: [button('start', 'Start')]},
  ps1: {name: 'PlayStation', face: {arrangement: 'diamond', buttons: [
    button('x', 'Triangle', {slot: 'top', shape: 'triangle', tint: 'green'}),
    button('y', 'Square', {slot: 'left', shape: 'square', tint: 'pink'}),
    button('a', 'Circle', {slot: 'right', shape: 'circle', tint: 'red'}),
    button('b', 'Cross', {slot: 'bottom', shape: 'cross', tint: 'blue'}),
  ]}, shoulders: {left: [button('l2', 'L2'), button('l', 'L1')],
    right: [button('r2', 'R2'), button('r', 'R1')]}, system: SELECT_START},
  atari2600: {name: 'Atari 2600', face: {arrangement: 'single',
    buttons: [button('b', 'Fire', {slot: 'only'})]}, shoulders: NO_SHOULDERS,
  system: [button('select', 'Select'), button('start', 'Reset')]},
}

const GAME_TAPS = {up: 'up', down: 'down', left: 'left', right: 'right', a: 'ok', b: 'green',
  start: 'playpause', select: 'yellow'}

const MENU_TAPS = {up: 'up', down: 'down', left: 'left', right: 'right', a: 'ok', b: 'back',
  start: 'playpause', select: 'menu'}

const SHAPE_NAMES = {triangle: '△', square: '□', circle: '○', cross: '✕'}

const KEY_NAMES = {KeyX: 'X', KeyZ: 'Z', KeyS: 'S', KeyA: 'A', KeyQ: 'Q', KeyW: 'W', Digit1: '1',
  Digit2: '2', Enter: 'Enter', ShiftLeft: 'Shift'}

const keyNameOf = (retro) => {
  const code = Object.keys(KEY_NAMES).find((name) => KEYBOARD[name] === retro)
  return code ? KEY_NAMES[code] : ''
}
