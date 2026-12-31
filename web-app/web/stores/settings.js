import {reactive} from '/vendor/vue.runtime.esm-browser.prod.js'
import {api, askToConfirm, toast} from '../dom.js'

export const settingsStore = reactive({values: null, problem: '', summaries: {}, favourites: [],
  page: {key: 'index', title: 'Settings', group: null, shownGroup: null}})

export const statusStore = reactive({reply: null, developerKeys: []})

export const refreshSettings = async () => {
  try {
    settingsStore.values = await api('GET', 'settings')
    settingsStore.problem = ''
  } catch (error) {
    if (error.status === 401) throw error
    settingsStore.problem = error.message
  }
}

export const refreshFavouriteChoices = async () => {
  try {
    settingsStore.favourites = (await api('GET', 'favourites')).channels
  } catch (error) {
    if (error.status === 401) throw error
    settingsStore.favourites = []
  }
}

export const saveSetting = async (name, value) => {
  const reply = await api('PATCH', 'settings', {[name]: value})
  settingsStore.values = name in reply ? reply : {...settingsStore.values, [name]: value}
}

export const refreshDeveloperKeys = async () => {
  statusStore.developerKeys = (await api('GET', 'developer')).keys
}

export const removeDeveloperKey = (key) => askToConfirm({
  title: 'Remove this key?',
  body: `${key.name} can no longer sign in to the box.`,
  action: 'Remove',
  onConfirm: async () => {
    await api('DELETE', `developer/keys/${key.id}`)
    statusStore.developerKeys = statusStore.developerKeys.filter(({id}) => id !== key.id)
    toast('Key removed')
    await refreshDeveloperKeys()
  },
})

export const canRestore = (update) => Boolean(update?.previous) && update.state !== 'installing'

export const confirmRestore = (update) => askToConfirm({
  title: `Restore version ${update.previous}?`,
  body: 'Rollback restarts MightyBox. Recovery has not been verified for this preview. ' +
    'Back up your recordings and settings first.',
  action: 'Restore',
  onConfirm: async () => {
    await api('POST', 'update/revert')
    toast(`Restoring version ${update.previous}`)
  },
})
