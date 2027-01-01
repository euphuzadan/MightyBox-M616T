import {MOUNT_POINT} from './box.js'
import {PHOENIX_DVR} from './phoenix-dvr-names.js'
import {withAdvice} from './ui.js'

export const STICK_MESSAGE = 'The PhoenixDVR USB stick is in the box.'
export const STICK_QUESTION = 'Install with this USB stick in the box?'

export const findPhoenixSigns = async ({shell, environment}) => {
  const {output} = await shell.run(phoenixSignsCommand()).catch(() => ({output: ''}))
  return phoenixSigns({output, environment})
}

export const phoenixSignsCommand = ({root = '', names = PHOENIX_DVR} = {}) => [
  'while read -r device folder format rest; do',
  `[ "$format" = ${names.stick.fileSystem} ] || continue;`,
  `case "$(readlink "${root}/sys/class/block/\${device##*/}")" in */usb*) ;; *) continue ;; esac;`,
  `id=; read -r id 2>/dev/null < "${root}$folder/${names.stick.idFile}";`,
  `[ "$id" = ${names.stick.id} ] && echo PHOENIX_STICK;`,
  `done 2>/dev/null < ${root}/proc/mounts;`,
  `for name in ${names.folders.join(' ')}; do`,
  `[ -d "${root}${MOUNT_POINT}/$name" ] && echo "PHOENIX_FOLDER $name"; done; true`,
].join(' ')

export const phoenixSigns = ({output = '', environment = {}, names = PHOENIX_DVR}) => {
  const lines = String(output).split('\n').map((line) => line.trim())
  const folders = names.folders.filter((name) => lines.includes(`PHOENIX_FOLDER ${name}`))
  const startUp = String(environment[names.startUpSetting.name] ?? '')
  const signs = {
    stick: lines.includes('PHOENIX_STICK'),
    files: folders.length > 0,
    recordings: folders.includes(names.recordingsFolder),
    startUpSetting: startUp.includes(names.startUpSetting.contains),
  }
  return Object.values(signs).some(Boolean) ? signs : null
}

export const startedWithStick = () => withAdvice(new Error(STICK_MESSAGE), 'Nothing was changed. Take the ' +
  'stick out of the box, switch the box off and on at the wall, then try again.')

export const stickInBox = () => withAdvice(new Error(STICK_MESSAGE),
  'Nothing was changed. Take the stick out of the box, then try again.')

export const requireNoStick = async ({shell, stop = startedWithStick}) => {
  if ((await findPhoenixSigns({shell}))?.stick) throw stop()
}

export const phoenixNotice = (signs) => {
  if (signs?.files) {
    return 'PhoenixDVR files are on the hard drive. The install leaves them there. ' +
      'Keep the PhoenixDVR USB stick out of the box.'
  }
  if (signs?.startUpSetting) {
    return 'The box still has a PhoenixDVR start-up setting. The install leaves it there. ' +
      'Keep the PhoenixDVR USB stick out of the box.'
  }
  return null
}

export const requireStickOut = async ({signs, ui, ignore = false}) => {
  if (!signs?.stick || ignore) return
  if (ui.interactive?.()) {
    ui.warn(STICK_MESSAGE)
    if (await ui.confirm(STICK_QUESTION)) return
  }
  throw withAdvice(new Error(STICK_MESSAGE), 'Nothing was changed. Take the stick out of the ' +
    'box, then try again. With the stick in, PhoenixDVR starts at the next restart, and the ' +
    'install can\'t finish. If this is not a PhoenixDVR stick, run install again with ' +
    '--ignore-phoenix-stick.')
}
