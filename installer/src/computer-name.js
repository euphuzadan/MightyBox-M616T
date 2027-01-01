import os from 'node:os'
import {DATA_DIR} from './box.js'

export const INSTALLED_FROM = 'installed-from'

export const computerName = (hostname = os.hostname()) => {
  const plain = String(hostname).replace(/\.(local|lan|home|localdomain)\.?$/i, '')
    .replace(/[^A-Za-z0-9 ._'()-]/g, '').replace(/^[^A-Za-z0-9]+/, '').trim()
  return plain.slice(0, LONGEST_NAME)
}

export const nameComputerCommand = ({dataDir = DATA_DIR, name = computerName()} = {}) => name
  ? `printf '%s\\n' '${name.replaceAll('\'', '\'\\\'\'')}' > ${dataDir}/${INSTALLED_FROM}`
  : `rm -f ${dataDir}/${INSTALLED_FROM}`

export const readInstallerComputer = async ({shell}) => {
  const {output} = await shell.run(`head -n 1 ${DATA_DIR}/${INSTALLED_FROM} 2>/dev/null; true`)
  const [name] = output.split('\n')
  return computerName(name) || null
}

export const installerComputerWords = (name) =>
  `${name ? `${name}, ` : ''}the computer that installed Freetvbox`

const LONGEST_NAME = 40
