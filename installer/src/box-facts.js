import fs from 'node:fs/promises'
import path from 'node:path'
import {connectToBox} from './install.js'
import {boxAdminPassword} from './admin-login.js'
import {NO_CHANNELS, planFetchImport} from './fetch-import.js'
import {laterSources, laterSummary} from './install-choices.js'
import {readInstallerComputer} from './computer-name.js'
import {listKeptSets} from './kept.js'
import {readFetchFiles} from './clear-fetch.js'
import {hasSourceToOffer} from './source-choice.js'
import {boxDirectory, isMac, loadBoxState, saveBoxState} from './state.js'
import {anotherBox, sameMac} from './same-box.js'
import {createClient} from './tvheadend.js'
import {parseSummary, UNINSTALL_SCRIPT} from './uninstall.js'

const FACTS_MS = 30000
const NOTHING_KNOWN = {signedIn: false, recordings: null, kept: null, sources: null, summary: null,
  fetchFiles: null, canFinish: false, installedFrom: null, needsScan: false}

export const readBoxFacts = async ({host, mac, ui, connect = connectToBox, hasLogin = loginSaved,
  readPlan = fetchPlanOf, readSets = listKeptSets, loadState = loadBoxState,
  saveState = saveBoxState, readFiles = readFetchFiles, timeoutMs = FACTS_MS}) => {
  if (!isMac(mac) || (!ui && !await hasLogin(mac))) return NOTHING_KNOWN
  const shell = await connect({host, ui})
  await requireOwnBox({shell, mac})
  const facts = {...NOTHING_KNOWN, signedIn: true,
    canFinish: Boolean((await loadState(mac).catch(() => null))?.rootPassword)}
  const read = async () => {
    facts.installedFrom = await readInstallerComputer({shell}).catch(() => null)
    await rememberComputer({mac, name: facts.installedFrom, loadState, saveState}).catch(() => {})
    facts.fetchFiles = await readFiles({shell}).catch(() => null)
    const sets = await readSets({shell, mac}).catch(() => null)
    Object.assign(facts, await recordingsOn({shell}).catch(() => null))
    if (sets && facts.kept) facts.kept.hasSettings = sets.some(({onBox, summary}) => onBox && summary)
    const plan = await readPlan({shell, host, mac}).catch((error) => {
      facts.needsScan = error.code === NO_CHANNELS
      return null
    })
    if (!plan || !sets) return
    facts.sources = laterSources({sets, plan})
    facts.summary = hasSourceToOffer(facts.sources) ? laterSummary(facts.sources) : null
  }
  try {
    await within({timeoutMs, work: read().catch(() => {})})
    return {...facts}
  } finally {
    shell.close?.()
  }
}

const rememberComputer = async ({mac, name, loadState, saveState}) => {
  const state = name && await loadState(mac)
  if (!state || state.installedFrom === name) return
  await saveState({mac, state: {...state, installedFrom: name}})
}

const requireOwnBox = async ({shell, mac}) => {
  const {output} = await shell.run('cat /sys/class/net/eth0/address')
  if (sameMac(output.trim(), mac)) return
  shell.close?.()
  throw anotherBox()
}

export const loginSaved = async (mac) => {
  if (!isMac(mac)) return false
  const keyFile = path.join(boxDirectory(mac), 'id_ed25519')
  const hasKey = await fs.access(keyFile).then(() => true, () => false)
  return hasKey && Boolean(await loadBoxState(mac).catch(() => null))
}

const recordingsOn = async ({shell}) => {
  const {code, output} = await shell.run(`sh ${UNINSTALL_SCRIPT} summary b 2>/dev/null`)
  const {freetvbox_recordings: own, kept_recordings: kept} = parseSummary(output)
  return code === 0 && Number.isInteger(own) && Number.isInteger(kept)
    ? {recordings: own + kept, kept: {recordings: kept}} : null
}

const fetchPlanOf = async ({shell, host, mac}) => planFetchImport({shell,
  client: createClient({url: `http://${host}:9981`, username: 'admin',
    password: await boxAdminPassword({shell, mac})})})

const within = ({timeoutMs, work}) => {
  let deadline
  const expired = new Promise((resolve) => { deadline = setTimeout(resolve, timeoutMs) })
  return Promise.race([work, expired]).finally(() => clearTimeout(deadline))
}
