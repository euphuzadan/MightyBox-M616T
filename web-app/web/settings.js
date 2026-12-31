import {$, api, askToConfirm, toast} from './dom.js'
import {backActionOf, parentAddress, parentLabel} from './settings-routes.js'
import {settingsStore} from './stores/settings.js'

export const wireSettings = () => {
  document.addEventListener('click', followBackLink)
  $('restart').addEventListener('click', confirmRestart)
}

const confirmRestart = () => askToConfirm({
  title: 'Restart MightyBox?',
  body: 'The TV stops until the box is on again. Recordings and settings stay.',
  action: 'Restart',
  onConfirm: async () => {
    await api('POST', 'restart')
    toast('MightyBox is restarting.')
  },
})

export const settingsPageOf = (route) => ({
  key: route.page?.key ?? route.group?.key ?? 'index',
  title: route.page?.subs?.[route.sub] ?? route.page?.label ?? route.group?.label ?? 'Settings',
})

export const showSettingsPage = (route) => {
  const view = $('view-settings')
  const {key, title} = settingsPageOf(route)
  view.dataset.page = key
  view.dataset.sub = route.sub ?? ''
  view.dataset.group = route.group?.key ?? ''
  view.dataset.parent = route.page?.parent ?? ''
  $('settings-title').textContent = title
  showBackLink(route)
  settingsStore.page = {key, title, sub: route.sub ?? '', group: route.group?.key ?? null,
    shownGroup: route.page ? null : route.group?.key ?? null}
  for (const section of $('settings-page').querySelectorAll(':scope > [data-settings-page]')) {
    markSettingsSection(section, {key, title})
  }
}

export const settingsMarks = (page, title, {key, title: pageTitle}) => ({
  'settings-current': page === key,
  'titled-by-page': page === key && title === pageTitle,
})

export const setSettingsSummaries = (texts) => {
  for (const [key, text] of Object.entries(texts)) setSettingsSummary(key, text)
}

export const setSettingsSummary = (key, text) => { settingsStore.summaries[key] = text }

const markSettingsSection = (section, page) => {
  const title = section.querySelector(':scope > h2')?.textContent
  const marks = settingsMarks(section.dataset.settingsPage, title, page)
  for (const [name, on] of Object.entries(marks)) section.classList.toggle(name, on)
}

const showBackLink = (route) => {
  const parent = parentAddress(route)
  const back = $('settings-back')
  back.hidden = !parent
  if (!parent) return
  back.setAttribute('href', parent)
  $('settings-back-label').textContent = parentLabel(route)
}

const followBackLink = (event) => {
  const link = event.target.closest?.('a.back-link')
  if (!link) return
  const parent = link.getAttribute('href')
  if (backActionOf({cameFrom: history.state?.cameFrom, parent}) !== 'history') return
  event.preventDefault()
  history.back()
}
