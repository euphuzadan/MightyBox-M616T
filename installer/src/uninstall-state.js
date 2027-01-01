import {INSTALL_DIR} from './box.js'
import {skipsMemorySetting} from './memconfig.js'
import {withAdvice} from './ui.js'

export const UNINSTALL_PHASES = {none: 'none', waiting: 'waiting', running: 'running',
  stopped: 'stopped'}

export const readUninstallState = async ({shell, timeoutMs}) => {
  const {code, output} = await shell.run(stateCommand(), {timeoutMs})
  if (code !== 0 || !/^state complete$/m.test(output)) {
    throw withAdvice(new Error('The state of the box could not be read.'),
      'Nothing was changed. Run this command again.')
  }
  return parseUninstallState(output)
}

export const stateCommand = ({root = ''} = {}) => [
  `home=${root}${INSTALL_DIR}/`,
  `echo "mac $(cat ${root}/sys/class/net/eth0/address 2>/dev/null)"`,
  `echo "running start $(cat ${root}/proc/cmdline 2>/dev/null)"`,
  '[ -f "$home"boot.sh ] && echo "installed yes"',
  '[ -f "$home"uninstall.sh ] && sh "$home"uninstall.sh status 2>/dev/null',
  `for file in ${root}/proc/[0-9]*/cmdline; do tr "\\\\000" " " < $file 2>/dev/null; echo; done | ` +
    'grep -Eq "freetvbox/(boot|uninstall)[.]sh" && echo "live yes"',
  'echo "state complete"',
].join('; ')

export const parseUninstallState = (output) => {
  const text = String(output)
  const [, level = null] = /^requested ([abc]) /m.exec(text) || []
  const [, mac = null] = /^mac ([0-9a-f]{2}(?::[0-9a-f]{2}){5})$/im.exec(text) || []
  const [, start = ''] = /^running start (.*)$/m.exec(text) || []
  return {mac, level, installed: /^installed yes$/m.test(text), phase: phaseOf({text, level}),
    neverStarts: skipsMemorySetting(start)}
}

export const phaseToShow = ({phase, neverStarts}) =>
  phase === UNINSTALL_PHASES.waiting && neverStarts ? UNINSTALL_PHASES.stopped : phase

const phaseOf = ({text, level}) => {
  if (!level) return UNINSTALL_PHASES.none
  if (/^live yes$/m.test(text)) return UNINSTALL_PHASES.running
  return /^started no$/m.test(text) ? UNINSTALL_PHASES.waiting : UNINSTALL_PHASES.stopped
}
