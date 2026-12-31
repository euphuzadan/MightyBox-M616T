export const INTRO_DAY_KEY = 'freetvbox.introPlayedOn'
export const INTRO_SESSION_KEY = 'freetvbox.introPlayed'
export const INTRO_DESIGN_FONT_PX = 84
export const INTRO_STAGGER_MS = 40
export const FIGTREE_INK_EM = {cap: 0.7, fontAscent: 0.95, fontHeight: 1.2}

const SEGMENTS = [
  {text: 'Migh', tone: 'sky'},
  {text: 'ty', tone: 'cyan'},
  {text: 'Box', tone: 'amber'},
]
const FONT_WAIT_MS = 600
const FADE_MS = 200
const HOLD_MS = 700
const SKIP_EVENT = 'intro-skip'

export const localDay = (date) => [
  date.getFullYear(),
  pad(date.getMonth() + 1),
  pad(date.getDate()),
].join('-')

export const shouldPlayIntro = ({
  reducedMotion, hidden, playedThisSession, lastPlayedOn, today,
}) => {
  if (reducedMotion || hidden) return false
  return !playedThisSession || lastPlayedOn !== today
}

export const readIntroMemory = ({local, session}) => ({
  playedThisSession: readKey({storageOf: session, key: INTRO_SESSION_KEY}) === '1',
  lastPlayedOn: readKey({storageOf: local, key: INTRO_DAY_KEY}),
})

export const rememberIntroPlayed = ({local, session, today}) => {
  writeKey({storageOf: session, key: INTRO_SESSION_KEY, value: '1'})
  writeKey({storageOf: local, key: INTRO_DAY_KEY, value: today})
}

export const introGeometry = ({fontSize, ink, wordWidth, segments}) => {
  const unit = fontSize / INTRO_DESIGN_FONT_PX
  const chip = {width: 48 * unit, height: 36 * unit, gap: 16 * unit}
  const baseline = (fontSize - ink.fontHeight) / 2 + ink.fontAscent
  // Allow the full font descent for the g and y before the underline begins.
  const clipHeight = baseline + (ink.fontHeight - ink.fontAscent) + 2 * unit
  const barHeight = 6 * unit
  const barCenterY = clipHeight + 2 * unit + barHeight / 2
  const markCenterY = baseline - ink.cap / 2
  const markLeft = wordWidth / 2 - (chip.width * 1.5 + chip.gap)
  return {
    clipHeight,
    chips: segments.map(({left, width}, index) => {
      const markCenterX = markLeft + index * (chip.width + chip.gap) + chip.width / 2
      return {
        left: (width - chip.width) / 2,
        top: barCenterY - chip.height / 2,
        width: chip.width,
        height: chip.height,
        radius: 4 * unit,
        dx: markCenterX - (left + width / 2),
        dy: markCenterY - barCenterY,
        bob: 14 * unit,
        sx: (width - 4 * unit) / chip.width,
        sy: barHeight / chip.height,
        delayMs: index * INTRO_STAGGER_MS,
      }
    }),
  }
}

export const introGeometryInEm = ({fontSize, wordWidth, segments}) => introGeometry({
  fontSize: 1,
  ink: FIGTREE_INK_EM,
  wordWidth: wordWidth / fontSize,
  segments: segments.map(({left, width}) => ({left: left / fontSize, width: width / fontSize})),
})

export const startIntro = () => {
  const today = localDay(new Date())
  const storage = {local: () => window.localStorage, session: () => window.sessionStorage}
  const reducedMotion = prefersReducedMotion()
  const hidden = document.visibilityState === 'hidden'
  if (!shouldPlayIntro({...readIntroMemory(storage), reducedMotion, hidden, today})) return
  rememberIntroPlayed({...storage, today})
  return runIntro()
}

const runIntro = async () => {
  const overlay = buildOverlay()
  document.body.append(overlay)
  const stopSkipping = listenForSkip(overlay)
  await fontReady()
  layoutOverlay(overlay)
  const stopRelayout = relayoutOnFontSwap(overlay)
  overlay.classList.add('is-ready', 'is-playing')
  if (overlay.classList.contains('is-skipped')) finishAll(overlay)
  await animationsDone(overlay)
  await holdUnlessSkipped(overlay)
  stopSkipping()
  stopRelayout()
  overlay.classList.add('is-leaving')
  await fadeOut(overlay)
  overlay.remove()
}

const buildOverlay = () => {
  const overlay = document.createElement('div')
  overlay.className = 'intro'
  overlay.setAttribute('aria-hidden', 'true')
  overlay.innerHTML = introMarkup()
  return overlay
}

export const introMarkup = () => `<div class="intro-word">${SEGMENTS.map(segmentMarkup).join('')}</div>`

const segmentMarkup = ({text, tone}) => [
  `<span class="intro-segment is-${tone}">`,
  `<span class="intro-clip"><span class="intro-letters">${text}</span></span>`,
  '<span class="intro-chip"><span class="intro-bar"></span></span>',
  '</span>',
].join('')

const layoutOverlay = (overlay) => {
  const word = overlay.querySelector('.intro-word')
  const segments = [...word.querySelectorAll('.intro-segment')]
  const {clipHeight, chips} = introGeometryInEm({
    fontSize: parseFloat(getComputedStyle(word).fontSize),
    wordWidth: word.offsetWidth,
    segments: segments.map((segment) => ({left: segment.offsetLeft, width: segment.offsetWidth})),
  })
  segments.forEach((segment, index) => {
    const chip = chips[index]
    segment.querySelector('.intro-clip').style.height = em(clipHeight)
    setVars(segment, {
      '--chip-left': em(chip.left),
      '--chip-top': em(chip.top),
      '--chip-w': em(chip.width),
      '--chip-h': em(chip.height),
      '--chip-radius': em(chip.radius),
      '--dx': em(chip.dx),
      '--dy': em(chip.dy),
      '--bob': em(chip.bob),
      '--sx': chip.sx,
      '--sy': chip.sy,
      '--delay': `${chip.delayMs}ms`,
    })
  })
}

const relayoutOnFontSwap = (overlay) => {
  const relayout = () => layoutOverlay(overlay)
  document.fonts?.addEventListener('loadingdone', relayout)
  return () => document.fonts?.removeEventListener('loadingdone', relayout)
}

const listenForSkip = (overlay) => {
  const skip = () => {
    overlay.classList.add('is-skipped')
    finishAll(overlay)
    overlay.dispatchEvent(new Event(SKIP_EVENT))
  }
  const events = ['pointerdown', 'keydown']
  events.forEach((type) => window.addEventListener(type, skip, {capture: true}))
  return () => events.forEach((type) => window.removeEventListener(type, skip, {capture: true}))
}

const finishAll = (overlay) => overlay.getAnimations({subtree: true})
  .forEach((animation) => animation.finish())

const holdUnlessSkipped = (overlay) => {
  if (overlay.classList.contains('is-skipped')) return Promise.resolve()
  return new Promise((resolve) => {
    const timer = setTimeout(resolve, HOLD_MS)
    overlay.addEventListener(SKIP_EVENT, () => {
      clearTimeout(timer)
      resolve()
    }, {once: true})
  })
}

const animationsDone = async (overlay) => {
  await nextFrame()
  await Promise.all(overlay.getAnimations({subtree: true})
    .map((animation) => animation.finished.catch(() => {})))
}

const fadeOut = (overlay) => overlay
  .animate([{opacity: 1}, {opacity: 0}],
    {duration: FADE_MS, easing: 'cubic-bezier(.4,0,1,1)', fill: 'forwards'})
  .finished.catch(() => {})

const fontReady = () => Promise.race([
  document.fonts?.load('800 84px Figtree').catch(() => {}),
  new Promise((resolve) => setTimeout(resolve, FONT_WAIT_MS)),
])

const prefersReducedMotion = () => window.matchMedia('(prefers-reduced-motion: reduce)').matches

const nextFrame = () => new Promise((resolve) => requestAnimationFrame(() => resolve()))

const em = (value) => `${value}em`

const setVars = (element, vars) => Object.entries(vars)
  .forEach(([name, value]) => element.style.setProperty(name, value))

const pad = (value) => String(value).padStart(2, '0')

const readKey = ({storageOf, key}) => {
  try {
    return storageOf()?.getItem(key) ?? null
  } catch {
    return null
  }
}

const writeKey = ({storageOf, key, value}) => {
  try {
    storageOf()?.setItem(key, value)
  } catch {}
}
