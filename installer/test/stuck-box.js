import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {STOCK, BOOT_SCRIPT, SCRIPT, at, hostShell, makeBox, runShell, write} from './uninstall-fixtures.js'

process.env.FREETVBOX_HOME = fs.mkdtempSync(path.join(os.tmpdir(), 'stuck-box-'))
const {namesSettingCommand} = await import('../src/boot-facts.js')
export const {goBackToFetch} = await import('../src/back-to-fetch.js')
const {returnStateCommand} = await import('../src/fetch-return.js')
const {stateCommand} = await import('../src/uninstall-state.js')
const {DRY_RUN_SCRIPT, uninstall} = await import('../src/uninstall.js')

export const MAC = '0c:56:5c:00:00:01'
const SKIPPED = 'HYBROAD_7252 rw runlevel=4 HYBROAD_SECURE_BOOT'
export const isBoxShell = fs.existsSync('/box/busybox')
export const onlyInBoxShell = {skip: !isBoxShell}

const CHECK_ANSWERS = [[namesSettingCommand(), 'NOT_NAMED'], ['[ -b /dev/sda1 ]', 'present'],
  ["grep ' /tmp/sda1 '", 'xfs'], ['df -k ', '/dev/sda1 976000000 1 500000000 1% /tmp/sda1'],
  ["grep ' /root '", 'ext4'], ['while read -r device', ''], ['{ echo "@@copy1"', ''], ['( {', '']]

export const stuckBox = ({hasPending = true, ...facts} = {}) => {
  const box = makeBox(facts)
  if (hasPending) write(box.root, 'root/freetvbox/pending', '')
  write(box.root, 'proc/cmdline', `${SKIPPED}\n`)
  write(box.root, 'proc/mounts', '/dev/sda1 /tmp/sda1 xfs rw 0 0\n')
  for (const copy of [box.p1, box.p2]) fs.appendFileSync(copy, 'BOLT_VERSION=1.05.915\n')
  const shell = hostShell(box)
  const run = async (command, ...rest) => {
    const ofState = [returnStateCommand, stateCommand].find((build) => build() === command)
    if (ofState) {
      const {stdout} = await runShell({command: ofState({root: box.root}), env: box.environment})
      return {code: 0, output: stdout.trim()}
    }
    if (command.startsWith('cat /sys/class/net/eth0/address; echo')) {
      return {code: 0, output: [MAC, 'Version 1.0.2167', SKIPPED, '4', '', '1',
        fs.existsSync(at(box, 'root/freetvbox/boot.sh')) ? 'installed' : 'absent', 'current', 'current',
        '10.1.2.3/8'].join('\n@@\n')}
    }
    const [, copy] = /^strings \/dev\/mmcblk0p([12]) /.exec(command) ?? []
    if (copy) return {code: 0, output: fs.readFileSync(box[`p${copy}`], 'utf8')}
    if (command.startsWith('dd if=/dev/mmcblk0p3')) {
      return {code: 0, output: ['M616T', 'brcm,bcm7439b0', '0000000 162 122 000 000', 'v1.05',
        'Version 1.0.2167'].join('\n@@\n')}
    }
    if (command.startsWith('echo mac=')) {
      return {code: 0, output: ['mac=' + MAC, 'uptime=300', 'hooked=0', 'mounted=1', 'running=0', 'retrying=0',
        'staysOn=0', 'reachedData=0', 'uninstalling=0', 'uninstallFailures=', 'diskReboots=',
        `original=${STOCK}`].join('\n')}
    }
    if (command.includes('mount -t xfs')) return {code: 0, output: ''}
    const answer = CHECK_ANSWERS.find(([start]) => command.startsWith(start))
    if (answer) return {code: 0, output: answer[1]}
    return shell.run(command.replaceAll(DRY_RUN_SCRIPT, `${box.root}${DRY_RUN_SCRIPT}`), ...rest)
  }
  return {box, shell: {...shell, run, host: '10.1.2.3'}}
}

export const PAYLOAD = {home: {'uninstall.sh': fs.readFileSync(SCRIPT), 'boot.sh': fs.readFileSync(BOOT_SCRIPT)},
  data: {freetvboxd: Buffer.from('x')}, copy: {}}
export const readPayload = async () => PAYLOAD
export const quietUi = {step: async (_label, work) => work(), ask: async () => 'uninstall', confirm: async () => true,
  title: () => {}, table: () => {}, line: () => {}, info: () => {}, warn: () => {}, interactive: () => true,
  canAnswer: () => true}

export const remove = ({shell}, options = {deleteRecordings: true}) => uninstall({host: 'h', ui: quietUi, options,
  connect: async () => shell, readPayload, loadState: async () => null, saveState: async () => {},
  saveCopy: async () => null, dropCopies: async () => []})

export const goBack = ({shell}) => goBackToFetch({host: 'h', mac: MAC, connect: async () => shell, readPayload})
