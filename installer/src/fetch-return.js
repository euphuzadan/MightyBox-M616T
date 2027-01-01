import * as box from './box.js'
import {IMPORT_DIR_ON_HOST, RELINK_HOLD_DIR} from './fetch-recordings.js'
import {hasOurTokens, isOriginalOf, skipsMemorySetting, validateOriginal} from './memconfig.js'
import {withAdvice} from './ui.js'

export const FETCH_RUNLEVEL = '1'

export const STOPPED_PART_WAY = 'Switch the box off and on at the wall. If the TV then shows the ' +
  'Service Mode screen, try again.'

export const canGoBackToFetch = async ({shell, found}) =>
  !await returnProblem({shell, found}).catch(() => true)

export const offersWayBack = async ({shell, found}) => !hasNoMemorySetting(found.environment) &&
  canGoBackToFetch({shell, found})

const returnProblem = async (access) => (await returnPlan(access)).problem

export const returnPlan = async ({shell, found}) => {
  const {output} = await shell.run(returnStateCommand())
  const lines = output.split('\n').map((line) => line.trim())
  const has = (word) => lines.includes(word)
  const environment = await box.readEnvironment(shell)
  return unusedSettingPlan({found, has, lines, ...environment}) ??
    {problem: usualProblem({found, has, lines, ...environment}), work: 'setting'}
}

export const hasUnusedSetting = ({cmdline, copies}) => skipsMemorySetting(cmdline) &&
  copies.every(({MEMCONFIG}) => Boolean(MEMCONFIG))

const unusedSettingPlan = ({found, has, lines, copies}) => {
  if (!hasUnusedSetting({cmdline: found.cmdline, copies})) return null
  const hasHome = has('home') || found.installed
  const refused = hasHome ? {problem: filesStay(), work: null} : null
  const current = copies.map(({MEMCONFIG}) => MEMCONFIG)
  const isSafe = has('complete') && has('service-mode') && !has('running') &&
    !found.legacyHome && !found.legacyData &&
    copies.every(({RUNLEVEL}) => [SERVICE_RUNLEVEL, FETCH_RUNLEVEL].includes(RUNLEVEL)) &&
    box.sameApartFrom({copies, names: ['MEMCONFIG', 'RUNLEVEL']})
  if (!isSafe) return refused
  const original = lines.find((line) => line.startsWith('original='))?.slice('original='.length)
  const isStock = current.every((value) => value === current[0] && hasStockMemory(value))
  if (isStock && !original && !has('uninstalling') && !has('moved')) {
    return {problem: null, work: hasHome ? 'folder' : 'setting'}
  }
  if (!isOriginalOf({original, current})) return refused
  return has('mounted') ? {problem: null, work: 'script'} : {problem: driveNeeded(), work: null}
}

const usualProblem = ({found, has, lines, values, copies, copiesMatch}) => {
  if (copies.some(isSetForFetchWithMemory)) return settingsChanged()
  const isOlder = areOlderCopies(copies)
  const isStock = isOlder || (copiesMatch && values.RUNLEVEL === SERVICE_RUNLEVEL &&
    hasStockMemory(values.MEMCONFIG))
  if (!isStock || !has('complete') || !has('service-mode') || has('running')) return unusualStart()
  if (has('uninstalling') || has('moved') || found.legacyHome || found.legacyData) return filesInTheWay()
  if (isOlder && has('ours')) return filesOnOlderBox()
  if (!found.installed) return null
  const isOriginal = lines.includes(`original=${values.MEMCONFIG}`)
  return isOriginal && has('mounted') ? null : filesInTheWay()
}

export const returnStateCommand = ({root = ''} = {}) => [
  `home=${root}${box.INSTALL_DIR}`,
  `level=$(tr ' ' '\\n' < ${root}/proc/cmdline | grep '^runlevel=' | tail -n 1)`,
  `[ "$level" = runlevel=${SERVICE_RUNLEVEL} ] && ! grep -q LD_PRELOAD= ${root}/proc/cmdline && ` +
    'echo service-mode',
  'pidof freetvboxd > /dev/null 2>&1 && echo running',
  '[ -e $home ] && echo home',
  `{ [ -e $home ] || [ -e ${root}${box.DATA_DIR} ]; } && echo ours`,
  '[ -e $home/uninstall/requested ] && echo uninstalling',
  `grep -q ' ${box.MOUNT_POINT} ' ${root}/proc/mounts && echo mounted`,
  `[ -n "$(find ${root}${IMPORT_DIR_ON_HOST} ${root}${RELINK_HOLD_DIR} -type f 2>&1 | ` +
    'grep -v "No such file" | head -n 1)" ] && echo moved',
  'echo "original=$(cat $home/memconfig.original 2>/dev/null)"',
  'echo complete',
].join('; ')

export const hasNoMemorySetting = ({MEMCONFIG}) => MEMCONFIG === undefined

export const areOlderCopies = (copies) => copies.every((copy) => hasNoMemorySetting(copy) &&
  [SERVICE_RUNLEVEL, FETCH_RUNLEVEL].includes(copy.RUNLEVEL)) &&
  box.sameApartFrom({copies, names: ['RUNLEVEL']})

export const isSetForFetchWithMemory = (copy) => copy.RUNLEVEL === FETCH_RUNLEVEL &&
  !hasNoMemorySetting(copy)

export const settingsChanged = () => withAdvice(
  Object.assign(new Error('The start-up settings of the box changed, so the box wasn\'t restarted.'),
    {code: SETTINGS_CHANGED}),
  'Leave the box on. Don\'t switch it off at the wall. To get help, run "freetvbox doctor ' +
    '<address>" and add its output to a bug report.')

export const SETTINGS_CHANGED = 'settings-changed'

const SERVICE_RUNLEVEL = '4'

const hasStockMemory = (memconfig) => !validateOriginal(memconfig) && !hasOurTokens(memconfig)

export const unusualStart = () => withAdvice(
  new Error('The start-up settings of the box aren\'t the usual ones of Service Mode.'),
  'Nothing was changed. Switch the box off and on at the wall, then try again. If you see this ' +
    'again, run "freetvbox doctor <address>" and add its output to a bug report.')

const filesOnOlderBox = () => withAdvice(
  new Error('This box has files of Freetvbox but no memory setting, so it can\'t go back to Fetch from here.'),
  'Nothing was changed. To get help, run "freetvbox doctor <address>" and add its output to a bug report.')

export const filesStay = () => withAdvice(
  new Error('Files of an earlier install are still on this box, and the installer can\'t remove them.'),
  'Nothing was changed. To get help, run "freetvbox doctor <address>" and add its output to a bug report.')

export const DRIVE_NEEDED = 'drive-needed'

export const driveNeeded = ({tryAgain = STOPPED_PART_WAY} = {}) => withAdvice(
  Object.assign(new Error('The installer can\'t read the hard drive of this box.'), {code: DRIVE_NEEDED}),
  'Nothing was changed. This box can\'t start Freetvbox yet. Before it can go back to Fetch, the ' +
    'installer has to remove the files of an earlier install from the hard drive. ' +
    `${tryAgain} If you see this again, the hard drive may be failing. ` +
    'To get help, run "freetvbox doctor <address>" and add its output to a bug report.')

export const fewFilesLeft = () => withAdvice(new Error('Only a few files of Freetvbox are left on this box.'),
  'Nothing was changed. To remove them and start the Fetch software, run "freetvbox start-fetch <address>".')

const filesInTheWay = () => withAdvice(new Error('This box can\'t go back to Fetch from this page.'),
  'Nothing was changed. Finish the install first, then choose Uninstall.')
