import {DATA_DIR, INSTALL_DIR} from './box.js'
import {endsInTime, isGone, readsWhole} from './readable-files.js'
import {withAdvice} from './ui.js'

export const RESTORE_STAGING = `${DATA_DIR}/.kept-restore`

export const readBoxSetting = async ({shell, name}) => {
  const answer = await shell.run(`sh ${INSTALL_DIR}/uninstall.sh setting ${name} 2>/dev/null`)
  if (UNKNOWN_COMMAND.includes(answer.code)) {
    throw withAdvice(new Error(`The box couldn't read ${name}.`), 'Update Freetvbox on the box, then try again.')
  }
  return answer
}

export const isSettingReadable = async ({shell, name}) => {
  const checks = [DATA_DIR, RESTORE_STAGING].map((folder) => `${folder}/${name}`)
    .map((file) => `${readsWhole(file)} || ${isGone(file)} || echo UNREAD`)
  return !(await shell.run(checks.join('; '), {timeoutMs: 120000})).output.includes('UNREAD')
}

export const SETTING_FILES = ['settings.conf', 'favourites.txt', 'reminders.txt', 'recorded-episodes.txt',
  'stopped-episodes.txt', 'remote-buttons', 'recording-priority.txt', 'remote-keys.txt', 'hidden-channels.txt',
  'streams.json']
export const RECORDING_FILES = ['progress.txt', 'deleted.txt', 'pinned.txt']

export const unreadBoxFiles = async ({shell, names}) => {
  if (await areAllReadable({shell, names})) return []
  const unread = []
  for (const name of names) if (!await isSettingReadable({shell, name})) unread.push(name)
  return unread
}

const areAllReadable = async ({shell, names}) => {
  const files = `for name in ${names.join(' ')}; do for file in ${DATA_DIR}/$name ${RESTORE_STAGING}/$name; do ` +
    'cat $file || ls -d $file 2>&1 | grep -q "No such file" || exit 1; done; done'
  return (await shell.run(`${endsInTime(`( ${files} ) > /dev/null 2>&1`)} && echo ALL_READ`)).output.includes('ALL_READ')
}

export const withoutUnread = ({files, unread}) =>
  Object.fromEntries(Object.entries(files).filter(([name]) => !unread.includes(name)))

export const writeBoxSetting = async ({shell, name, text}) => {
  const {output} = await shell.run(`if ${isWaiting(`${RESTORE_STAGING}/${name}`)}; then echo WAITING; fi`)
  const isLeftWaiting = /WAITING/.test(output)
  await shell.upload({data: Buffer.from(text), path: `${isLeftWaiting ? RESTORE_STAGING : DATA_DIR}/${name}`,
    mode: '644'})
  if (isLeftWaiting && name === 'settings.conf') await noteSettingsBefore({shell})
}

export const noteSettingsBefore = ({shell}) =>
  shell.run(`cat ${DATA_DIR}/settings.conf > ${RESTORE_STAGING}/settings.before 2>/dev/null; true`)

export const settingsWait = async ({shell}) =>
  /WAITING/.test((await shell.run(`if [ -f ${RESTORE_STAGING}/ready ]; then echo WAITING; fi`)).output)

const UNKNOWN_COMMAND = [2, 127]

const isWaiting = (file) => `[ -f ${RESTORE_STAGING}/ready ] && [ -f ${file} ]`
