import {$, api, el} from './dom.js'
import {KEYBOARD, keyboardHints, layoutFor, opensLink, sourceUrl, tapKeyFor} from './gamepad-layouts.js'

const HOLD_REPEAT_MS = 100
const GAME_POLL_MS = 3000
const DEAD_ZONE = 0.22
const SECTORS = [['right'], ['right', 'down'], ['down'], ['down', 'left'], ['left'],
  ['left', 'up'], ['up'], ['up', 'right']]

const state = {open: false, watching: false, layout: layoutFor(), playing: undefined,
  pointers: new Map(), keys: new Set(), pressed: new Set(), repeat: 0, poll: 0,
  postKey: () => {}, onGameChange: () => {}}

export const wireGamepad = ({postKey, onGameChange}) => {
  state.postKey = postKey
  state.onGameChange = onGameChange
  const pad = $('gamepad')
  pad.addEventListener('pointerdown', pointerDown)
  pad.addEventListener('pointermove', pointerMove)
  pad.addEventListener('pointerup', pointerUp)
  pad.addEventListener('pointercancel', pointerUp)
  pad.addEventListener('touchstart', blockGestures, {passive: false})
  pad.addEventListener('contextmenu', (event) => event.preventDefault())
  window.addEventListener('keydown', keyDown)
  window.addEventListener('keyup', keyUp)
  window.addEventListener('blur', releaseAll)
  window.addEventListener('pagehide', releaseAll)
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) return releaseAll()
    if (state.watching) refreshGame()
  })
  render()
}

export const watchGame = () => {
  if (state.watching) return
  state.watching = true
  refreshGame()
}

export const stopWatchingGame = () => {
  state.watching = false
  clearTimeout(state.poll)
}

export const openGamepad = () => {
  state.open = true
  $('gamepad').hidden = false
}

export const closeGamepad = () => {
  state.open = false
  releaseAll()
  $('gamepad').hidden = true
}

const refreshGame = async () => {
  clearTimeout(state.poll)
  try {
    const status = await api('GET', 'status')
    $('gamepad-source').href = sourceUrl(status.freetvboxd?.version)
    showGame(status.freetvboxd?.game)
  } catch {
    showGame(undefined)
  }
  if (state.watching && !document.hidden) state.poll = setTimeout(refreshGame, GAME_POLL_MS)
}

const showGame = (game) => {
  const playing = game === undefined ? undefined : Boolean(game)
  const layout = layoutFor(game?.system)
  if (playing === state.playing && layout.id === state.layout.id) return
  releaseAll()
  const wasPlaying = state.playing
  state.playing = playing
  state.layout = layout
  render()
  if (playing !== wasPlaying) state.onGameChange({wasPlaying, playing})
}

const render = () => {
  const {layout, playing} = state
  const idle = playing === false
  $('gamepad-console').textContent = idle ? 'No game playing' : layout.name
  $('gamepad-note').hidden = !idle
  $('gamepad-note').textContent = 'Use the pad to move around the TV menus. A is OK, B is Back.'
  document.body.dataset.game = idle ? 'idle' : 'playing'
  $('gamepad').dataset.console = layout.id
  $('gamepad-left').replaceChildren(...layout.shoulders.left.map(shoulderButton))
  $('gamepad-right').replaceChildren(...layout.shoulders.right.map(shoulderButton))
  const face = $('gamepad-face')
  face.dataset.arrangement = layout.face.arrangement
  face.dataset.count = String(layout.face.buttons.length)
  face.replaceChildren(...layout.face.buttons.map(faceButton))
  $('gamepad-system').replaceChildren(...layout.system.map(systemButton))
  $('gamepad-keys').replaceChildren(el('span', {}, el('kbd', {}, 'Arrows'), ' D-pad'),
    ...keyboardHints(layout).map(({label, key}) => el('span', {}, el('kbd', {}, key), ` ${label}`)))
}

const faceButton = ({retro, label, slot, shape, tint}) => {
  const node = padButton({retro, label, kind: 'gp-face-button', shape})
  node.dataset.slot = slot
  if (tint) node.dataset.tint = tint
  return node
}

const shoulderButton = ({retro, label}) => padButton({retro, label, kind: 'gp-shoulder'})

const systemButton = ({retro, label}) => padButton({retro, label, kind: 'gp-system-button'})

const padButton = ({retro, label, kind, shape}) => el('button', {class: `gp-button ${kind}`,
  type: 'button', tabindex: '-1', 'data-button': retro, 'aria-label': label},
shape ? shapeIcon(shape) : label)

const shapeIcon = (shape) => {
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg')
  svg.setAttribute('viewBox', '0 0 24 24')
  svg.setAttribute('aria-hidden', 'true')
  const path = document.createElementNS('http://www.w3.org/2000/svg', 'path')
  path.setAttribute('d', SHAPE_PATHS[shape])
  svg.append(path)
  return svg
}

const SHAPE_PATHS = {
  triangle: 'M12 4.5l8 13.5H4z',
  square: 'M5.5 5.5h13v13h-13z',
  circle: 'M12 4.5a7.5 7.5 0 110 15 7.5 7.5 0 010-15z',
  cross: 'M5.5 5.5l13 13M18.5 5.5l-13 13',
}

const pointerDown = (event) => {
  const target = targetAt(event.clientX, event.clientY)
  if (!target) return
  event.preventDefault()
  $('gamepad').setPointerCapture?.(event.pointerId)
  const onDpad = target.id === 'gamepad-dpad'
  state.pointers.set(event.pointerId, {onDpad, presses: pressesOf(target, event)})
  update()
}

const pointerMove = (event) => {
  const pointer = state.pointers.get(event.pointerId)
  if (!pointer) return
  const target = pointer.onDpad ? $('gamepad-dpad') : targetAt(event.clientX, event.clientY)
  pointer.presses = target ? pressesOf(target, event) : []
  update()
}

const pointerUp = (event) => {
  if (!state.pointers.delete(event.pointerId)) return
  update()
}

const blockGestures = (event) => {
  if (event.target.closest('[data-button], .gp-dpad')) event.preventDefault()
}

const targetAt = (x, y) => document.elementFromPoint(x, y)?.closest('[data-button], .gp-dpad')

const pressesOf = (target, {clientX, clientY}) => (target.dataset.button
  ? [target.dataset.button]
  : dpadDirections(target.getBoundingClientRect(), clientX, clientY))

const dpadDirections = (box, x, y) => {
  const dx = (x - (box.left + box.width / 2)) / (box.width / 2)
  const dy = (y - (box.top + box.height / 2)) / (box.height / 2)
  if (Math.hypot(dx, dy) < DEAD_ZONE) return []
  const sector = Math.round(Math.atan2(dy, dx) / (Math.PI / 4))
  return SECTORS[(sector + 8) % 8]
}

const keyDown = (event) => {
  const retro = KEYBOARD[event.code]
  if (!state.open || !retro || typingInto(event.target) || opensLink(event)) return
  event.preventDefault()
  if (event.repeat) return
  state.keys.add(retro)
  update()
}

const keyUp = (event) => {
  const retro = KEYBOARD[event.code]
  if (!retro || !state.keys.delete(retro)) return
  update()
}

const typingInto = (target) => target.closest?.('input, textarea, [contenteditable]')

const releaseAll = () => {
  state.pointers.clear()
  state.keys.clear()
  update()
}

const update = () => {
  const pressed = new Set([...state.keys, ...[...state.pointers.values()]
    .flatMap(({presses}) => presses)])
  const added = [...pressed].filter((retro) => !state.pressed.has(retro))
  state.pressed = pressed
  showPressed(pressed)
  if (added.length) navigator.vibrate?.(8)
  for (const retro of added) press(retro, 'tap')
  holdWhilePressed()
}

const showPressed = (pressed) => {
  for (const node of $('gamepad').querySelectorAll('[data-button], [data-dir]')) {
    node.classList.toggle('pressed', pressed.has(node.dataset.button || node.dataset.dir))
  }
}

const press = (retro, change) => {
  const key = tapKeyFor(retro, state.playing)
  if (key) state.postKey(`${key}/${change}`)
}

const holdWhilePressed = () => {
  const holding = state.pressed.size && state.playing !== false
  if (holding && !state.repeat) {
    state.repeat = setInterval(() => state.pressed.forEach((retro) => press(retro, 'held')),
      HOLD_REPEAT_MS)
  }
  if (!holding && state.repeat) {
    clearInterval(state.repeat)
    state.repeat = 0
  }
}
