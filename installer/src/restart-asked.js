import fs from 'node:fs/promises'
import path from 'node:path'
import {boxDirectory, saveBoxFile} from './state.js'

export const START_ID_COMMAND = 'cat /proc/sys/kernel/random/boot_id'

export const isRestartStillNeeded = async ({shell, mac}) => {
  const {output} = await shell.run(START_ID_COMMAND).catch(() => ({output: ''}))
  const start = output.trim()
  const asked = await fs.readFile(fileOf(mac), 'utf8').then(JSON.parse).catch(() => null)
  if (asked) return Boolean(start) && asked.start === start
  await saveBoxFile({mac, name: FILE, data: `${JSON.stringify({start})}\n`})
  return true
}

export const forgetRestartAsked = (mac) => fs.rm(fileOf(mac), {force: true}).catch(() => {})

const FILE = 'restart-asked.json'

const fileOf = (mac) => path.join(boxDirectory(mac), FILE)
