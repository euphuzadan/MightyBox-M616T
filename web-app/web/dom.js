const VISIT_BYTES = 16
const readsInFlight = new Map()
export const REQUEST_TIMEOUT_MS = 10000
export const UNREACHABLE = "Can't reach MightyBox."
export const NEEDS_PIN = 'This needs the Settings PIN.'
export const FAILED = "That didn't work. Reload the page and try again."

export const api = (method, path, body, timeout) => {
  if (method !== 'GET') {
    readsInFlight.clear()
    return request(method, path, body, timeout)
  }
  if (readsInFlight.has(path)) return readsInFlight.get(path)
  const reading = request(method, path, undefined, timeout).finally(() => {
    if (readsInFlight.get(path) === reading) readsInFlight.delete(path)
  })
  readsInFlight.set(path, reading)
  return reading
}

export const apiText = (method, path, text, timeout) => {
  readsInFlight.clear()
  return send(method, path, text, timeout)
}

export const requestHeaders = () => ({'X-Freetvbox': '1', 'X-Freetvbox-Visit': visit.key})

export const startNewVisit = () => {
  const ended = requestHeaders()
  visit.key = newVisitKey()
  readsInFlight.clear()
  return ended
}

const newVisitKey = () => [...crypto.getRandomValues(new Uint8Array(VISIT_BYTES))]
  .map((byte) => byte.toString(16).padStart(2, '0')).join('')

const visit = {key: newVisitKey()}

let unlockSettings = async () => false

export const onSettingsLocked = (unlock) => { unlockSettings = unlock }

const request = async (method, path, body, timeout) => {
  const sendOnce = () => send(method, path, body ? JSON.stringify(body) : undefined, timeout)
  try {
    return await sendOnce()
  } catch (error) {
    if (!error.data?.settings_locked) throw error
    if (!await unlockSettings(path)) throw needsPin()
  }
  return sendOnce().catch((error) => { throw error.data?.settings_locked ? needsPin() : error })
}

const needsPin = () => Object.assign(new Error(NEEDS_PIN), {status: 403, data: {}})

const send = async (method, path, text, timeout = REQUEST_TIMEOUT_MS) => {
  const headers = {...requestHeaders(), ...(text ? {'Content-Type': 'application/json'} : {})}
  const response = await fetch(`/api/v1/${path}`, {method, headers, credentials: 'same-origin',
    body: text, signal: timeoutSignal(timeout)})
    .catch(unreachable)
  const data = jsonOrEmpty(await response.text().catch(unreachable))
  if (response.ok) return data
  throw Object.assign(new Error(readableError(data.error)), {status: response.status, data})
}

const ROUTE_USAGE = /^Use (?:[A-Z]{3,}\b|[/?])/
const ROUTE_MISSES = ['Unknown API route', 'Not found', 'GET only']

export const readableError = (message) => {
  const text = String(message ?? '').trim()
  const isRouteText = ROUTE_USAGE.test(text) || ROUTE_MISSES.includes(text.replace(/\.$/, ''))
  return !text || isRouteText ? FAILED : sentence(text)
}

export const timeoutSignal = (ms) => {
  if (AbortSignal.timeout) return AbortSignal.timeout(ms)
  const controller = new AbortController()
  setTimeout(() => controller.abort(), ms)
  return controller.signal
}

const unreachable = () => { throw Object.assign(new Error(UNREACHABLE), {status: 0}) }

const jsonOrEmpty = (text) => {
  try {
    return JSON.parse(text)
  } catch {
    return {}
  }
}

export const askToConfirm = ({title, body, action, keep = 'Cancel', undoable = false,
  onConfirm}) => {
  const dialog = $('confirm')
  if (dialog.open) return false
  $('confirm-title').textContent = title
  $('confirm-body').textContent = body
  $('confirm-action').textContent = action
  $('confirm-action').className = `button ${undoable ? 'quiet' : 'danger'}`
  $('confirm-keep').textContent = keep
  dialog.returnValue = ''
  dialog.addEventListener('close', async () => {
    if (dialog.returnValue !== 'delete') return
    try {
      await onConfirm()
    } catch (error) {
      toast(error.message)
    }
  }, {once: true})
  dialog.showModal()
  return true
}

export const toast = (message) => {
  const box = $('toast')
  box.textContent = message
  hideToast()
  box.classList.toggle('over-dialog', Boolean(document.querySelector('dialog[open]')))
  box.hidden = false
  box.showPopover?.()
  clearTimeout(toast.timer)
  toast.timer = setTimeout(hideToast, 4000)
}

const hideToast = () => {
  const box = $('toast')
  if (box.hidden) return
  box.hidePopover?.()
  box.hidden = true
}

export const ICON_PATHS = {
  trash: 'M4 7h16M10 11v6M14 11v6M6 7l1 13h10l1-13M9 7V4h6v3',
  download: 'M12 4v11M7 10l5 5 5-5M5 20h14',
  play: 'M8 5l11 7-11 7z',
  restore: 'M4 12a8 8 0 1 0 2.4-5.7M4 4v5h5',
  check: 'M5 12l5 5 9-10',
  lock: 'M8 11V8a4 4 0 0 1 8 0v3M6 11h12v9H6z',
  grip: 'M5 9h14M5 15h14',
  star: 'M12 3.5l2.6 5.3 5.9.9-4.25 4.1 1 5.8L12 16.9l-5.25 2.75 1-5.8L3.5 9.7l5.9-.9z',
}

export const trashIcon = () => lineIcon(ICON_PATHS.trash)

const lineIcon = (pathData) => {
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg')
  svg.setAttribute('viewBox', '0 0 24 24')
  const path = document.createElementNS('http://www.w3.org/2000/svg', 'path')
  path.setAttribute('d', pathData)
  svg.append(path)
  return svg
}

export const sentence = (text) => (/[.!?]$/.test(text) ? text : `${text}.`)

export const el = (tag, attributes = {}, ...children) => {
  const node = document.createElement(tag)
  for (const [name, value] of Object.entries(attributes)) node.setAttribute(name, value)
  const present = (child) => child !== null && child !== undefined && child !== false
  node.append(...children.filter(present))
  return node
}

export const pageScroller = () => {
  const app = $('app')
  const scrollsInside = app && ['auto', 'scroll'].includes(getComputedStyle(app).overflowY)
  return scrollsInside ? app : document.scrollingElement
}

export const scrollPageTo = (top) => pageScroller().scrollTo(0, top)

export const $ = (id) => document.getElementById(id)

export const copyText = async (text) => {
  if (await copiedByClipboard(text)) return true
  const focused = document.activeElement
  const field = el('textarea', {readonly: ''})
  field.value = text
  document.body.append(field)
  const copied = copiedBySelection(field)
  field.remove()
  focused?.focus?.({preventScroll: true})
  return copied
}

export const copiedByClipboard = async (text) => {
  try {
    await navigator.clipboard.writeText(text)
    return true
  } catch {
    return false
  }
}

export const copiedBySelection = (field) => {
  field.focus({preventScroll: true})
  field.select()
  field.setSelectionRange(0, field.value.length)
  try {
    return document.execCommand('copy')
  } catch {
    return false
  }
}
