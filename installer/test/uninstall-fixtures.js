import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import crypto from 'node:crypto'
import {spawn, spawnSync} from 'node:child_process'
import {fileURLToPath} from 'node:url'

export const REPO = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
export const SCRIPT = path.join(REPO, 'boot-hook/uninstall.sh')
export const BOOT_SCRIPT = path.join(REPO, 'boot-hook/boot.sh')
export const STOCK = 'vmalloc=380m bmem=768m@1279m bmem=970m@2099m'
export const INSTALLED = `${STOCK} runlevel=9 LD_PRELOAD=/root/freetvbox/hook.so`
export const SPLASH_BLOCKS = 256 + 1620
export const STOPPED = 137
export const CANCELLED = 3
export const IMPORTED_NAME = "Show's Night - S01E01 - 2026-02-19.ts"

export const makeBox = ({envToolFails = false} = {}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'uninstall-'))
  const tools = path.join(root, 'tools')
  fs.mkdirSync(tools)
  const home = 'root/freetvbox'
  write(root, `${home}/hook.so`, 'hook')
  fs.copyFileSync(BOOT_SCRIPT, at({root}, `${home}/boot.sh`))
  fs.copyFileSync(BOOT_SCRIPT, at({root}, `${home}/boot.sh.good`))
  fs.copyFileSync(SCRIPT, at({root}, `${home}/uninstall.sh`))
  write(root, `${home}/memconfig.original`, `${STOCK}\n`)
  write(root, `${home}/root.hash`, '$6$hash')
  write(root, `${home}/udhcpc.script`, '#!/bin/sh\n')
  write(root, `${home}/mode`, 'run\n')
  write(root, `${home}/update.sh`, '#!/bin/sh\n')
  write(root, `${home}/update/installed`, '0.63.3\n')
  write(root, `${home}/backup/mmcblk0p1.img`, 'env backup')
  write(root, 'root/hybroad_wifi.ini', 'fetch wifi')
  write(root, 'root/mighty/old.txt', 'legacy')
  write(root, 'tmp/sda1/PVR/record44.mpg', 'fetch duplicate 44')
  write(root, 'tmp/sda1/PVR/record44.mda', 'mda 44')
  write(root, 'tmp/sda1/PVR/fetch-originals/record54.mda', 'mda 54')
  write(root, 'tmp/sda1/PVR/fetch-originals/record54.nav', 'nav 54')
  write(root, 'tmp/sda1/PVR/fetch-originals/record99.mda', 'orphan mda')
  write(root, 'tmp/sda1/chrome_config/fetch-user/db', 'fetch database')
  write(root, 'tmp/sda1/dvb.txt', 'dvb')
  write(root, 'tmp/sda1/phoenix-pvr/recordings/x.ts', 'phoenix video')
  write(root, 'tmp/sda1/alpine-system/storage-id.txt', 'phoenix system')
  const data = 'tmp/sda1/freetvbox'
  write(root, `${data}/alpine/recordings/Imported/${IMPORTED_NAME}`, 'fetch video 54')
  write(root, `${data}/alpine/recordings/Imported/${IMPORTED_NAME.replace('.ts', '.edl')}`, 'edl')
  write(root, `${data}/alpine/recordings/Mine.ts`, 'freetvbox video')
  write(root, `${data}/alpine/var/lib/tvheadend/dvr/log/entry-1`, dvrEntry({
    comment: 'fetch-import 540623765 record54',
    filename: `/recordings/Imported/${IMPORTED_NAME}`.replace(/\//g, '\\/')}))
  write(root, `${data}/alpine/var/lib/tvheadend/dvr/log/entry-2`, dvrEntry({
    comment: '', filename: '/recordings/Mine.ts', title: MINE_TITLE_JSON}))
  write(root, `${data}/alpine/var/lib/tvheadend/dvr/log/entry-3`, dvrEntry({
    comment: 'fetch-import 1 record77', filename: '/recordings/Imported/Gone.ts'}))
  write(root, `${data}/wifi.conf`, 'ssid=Home\npsk=secret\n')
  write(root, `${data}/web/tokens.txt`, 'token')
  write(root, `${data}/tailnet/state/key`, 'key')
  write(root, `${data}/licences/LICENSE`, 'GPL')
  write(root, `${data}/voice-kit/model`, 'model')
  write(root, `${data}/bluetooth/remote.bond`, 'bond')
  write(root, `${data}/clock.saved`, '1765000000')
  write(root, `${data}/tvheadend-admin.password`, 'admin-secret')
  write(root, `${data}/tvheadend-apps.password`, 'apps-secret')
  write(root, `${data}/ssh/maintenance_keys`, 'ssh-ed25519 AAAA computer')
  write(root, `${data}/ssh/computers`, '0123456789abcdef 1765000000 192.168.1.31 Laptop')
  write(root, `${data}/start-freetvboxd.sh`, '#!/bin/sh\n')
  writeKeptSettings(root, data)
  fs.symlinkSync('freetvbox', at({root}, 'tmp/sda1/mighty'))
  const p1 = path.join(root, 'env-p1')
  const p2 = path.join(root, 'env-p2')
  for (const copy of [p1, p2]) fs.writeFileSync(copy, `MEMCONFIG=${INSTALLED}\nRUNLEVEL=4\nMIGHTYTEST=alpha\n`)
  const p3 = path.join(root, 'splash-p3')
  const p4 = path.join(root, 'splash-p4')
  fs.writeFileSync(p3, splashImage(0x11))
  fs.writeFileSync(p4, splashImage(0x22))
  const mounts = path.join(root, 'mounts')
  fs.writeFileSync(mounts, `/dev/sda1 ${at({root}, 'tmp/sda1')} xfs rw 0 0\n` +
    `/dev/mmcblk0p11 ${at({root}, 'root')} ext4 rw 0 0\n`)
  const upcoming = path.join(root, 'upcoming.json')
  fs.writeFileSync(upcoming, '{"entries":[]}')
  const envLog = path.join(root, 'env-writes')
  const rebootLog = path.join(root, 'reboots')
  const failFlag = path.join(root, 'env-tool-fails')
  if (envToolFails) fs.writeFileSync(failFlag, '')
  writeTool(tools, 'env-tool', `[ -f '${failFlag}' ] && { echo 'write failed'; exit 1; }
echo "$1" >> '${envLog}'
for copy in '${p1}' '${p2}'; do
  sed "s|^$1=.*|$1=$2|" "$copy" > "$copy.new" && mv "$copy.new" "$copy"
done
echo 'congratulation, ok'`)
  writeTool(tools, 'reboot', `echo reboot >> '${rebootLog}'`)
  writeTool(tools, 'pidof', 'exit 1')
  writeTool(tools, 'sync', 'exit 0')
  if (!hasCommand('setsid')) writeTool(tools, 'setsid', 'exec "$@"')
  writeTool(tools, 'grep', GREP_OF_THE_BOX)
  writeTool(tools, 'find', FIND_OF_THE_BOX)
  if (!hasCommand('md5sum')) {
    writeTool(tools, 'md5sum', 'if [ $# -eq 0 ]; then echo "$(md5 -q)  -"; else for f; do echo "$(md5 -q "$f")  $f"; done; fi')
  }
  const environment = {
    ...process.env,
    PATH: `${tools}:${process.env.PATH}`,
    UNINSTALL_ROOT: root,
    UNINSTALL_MOUNTS: mounts,
    UNINSTALL_ENV_COPIES: `${p1} ${p2}`,
    UNINSTALL_SPLASH_TARGET: p3,
    UNINSTALL_SPLASH_SOURCE: p4,
    UNINSTALL_ENV_TOOL: path.join(tools, 'env-tool'),
    UNINSTALL_REBOOT: path.join(tools, 'reboot'),
    UNINSTALL_UPCOMING_FILE: upcoming,
    UNINSTALL_CHANNELS_FILE: path.join(root, CHANNEL_GRID),
    UNINSTALL_RAM_NOTE: path.join(root, 'ram-note'),
    UNINSTALL_NO_RETRY: '1',
    UNINSTALL_ENV_RETRY_WAIT: '0',
    UNINSTALL_RETRY_WAIT: '0',
    FREETVBOX_TICK: '0.2',
  }
  const box = {
    root, p1, p2, p3, p4, mounts, upcoming, tools, environment,
    sh: (args, extra = {}) => spawnSync('sh', [at({root}, `${home}/uninstall.sh`), ...args],
      {encoding: 'utf8', env: {...environment, ...extra}}),
    envWrites: () => fs.existsSync(envLog) ? fs.readFileSync(envLog, 'utf8').split('\n').filter(Boolean) : [],
    reboots: () => fs.existsSync(rebootLog) ? fs.readFileSync(rebootLog, 'utf8').split('\n').filter(Boolean).length : 0,
    fixEnvTool: () => fs.rmSync(failFlag, {force: true}),
  }
  return box
}

export const requestOk = (box, level) => {
  const result = box.sh(['request', level])
  assert.equal(result.status, 0, result.stdout + result.stderr)
  return result
}

export const boot = (box, extra = {}) => {
  const check = box.sh(['check'], extra)
  if (check.status === CANCELLED) return check
  return box.sh(['run'], extra)
}

export const resumeUntilDone = (box, level) => {
  for (let attempt = 0; attempt < 5; attempt++) {
    const env = envOf(box.p1)
    if (env.MEMCONFIG === INSTALLED) {
      assert.notEqual(boot(box).status, CANCELLED)
      continue
    }
    if (!fs.existsSync(at(box, 'root/freetvbox/uninstall.sh'))) return
    if (env.RUNLEVEL === '4' && level === 'b') {
      assert.equal(box.sh(['run', '--finish']).status, 0)
      continue
    }
    return
  }
  assert.fail('the uninstall did not finish in 5 boots')
}

export const assertBootable = (box, level) => {
  for (const copy of [box.p1, box.p2]) {
    const env = envOf(copy)
    if (env.MEMCONFIG === INSTALLED) {
      for (const file of ['hook.so', 'uninstall/requested', 'uninstall/plan']) {
        assert.ok(fs.existsSync(at(box, `root/freetvbox/${file}`)), `hooked box lacks ${file}`)
      }
      for (const file of ['boot.sh', 'boot.sh.good', 'uninstall.sh']) {
        const parse = spawnSync('sh', ['-n', at(box, `root/freetvbox/${file}`)])
        assert.equal(parse.status, 0, `${file} does not parse`)
      }
      assert.match(read(box, 'root/freetvbox/boot.sh'), /uninstall_boot/)
      continue
    }
    assert.equal(env.MEMCONFIG, STOCK, 'MEMCONFIG is neither installed nor stock')
    assert.ok(['1', '4'].includes(env.RUNLEVEL), `RUNLEVEL ${env.RUNLEVEL}`)
    if (env.RUNLEVEL === '4' && level === 'b') {
      assert.ok(fs.existsSync(at(box, 'root/freetvbox/uninstall.sh')),
        'Service Mode before the end of level b needs uninstall.sh for --finish')
    }
  }
}

export const assertUninstalled = (box, {runlevel}) => {
  for (const copy of [box.p1, box.p2]) {
    assert.equal(envOf(copy).MEMCONFIG, STOCK)
    assert.equal(envOf(copy).RUNLEVEL, runlevel)
    assert.equal(envOf(copy).MIGHTYTEST, 'alpha')
  }
  for (const gone of ['root/freetvbox', 'root/mighty', 'tmp/sda1/freetvbox', 'tmp/sda1/mighty']) {
    assert.equal(fs.existsSync(at(box, gone)) || isLink(at(box, gone)), false, `${gone} remains`)
  }
  assert.equal(read(box, 'root/hybroad_wifi.ini'), 'fetch wifi')
}

export const finishedTree = (level) => {
  const box = makeBox()
  requestOk(box, level)
  assert.equal(boot(box).status, 0)
  return finalTree(box)
}

export const finalTree = (box) => {
  const hashes = treeHashes(box.root, ['tools', 'env-writes', 'reboots', 'ram-note', 'mounts',
    'root/freetvbox', 'tmp/freetvbox-uninstall-run.log'])
  const kept = Object.entries(hashes).map(([name, hash]) =>
    [name.replace(/freetvbox-kept\/\d+\//, 'freetvbox-kept/ID/'),
      name.endsWith('/settings.txt') ? settingsWithoutTime(path.join(box.root, name)) : hash])
  return Object.fromEntries(kept)
}

export const settingsWithoutTime = (file) => fs.readFileSync(file, 'utf8').replace(/^kept .*\n/m, '')

export const stockHashes = (box) => {
  const all = treeHashes(box.root, ['tools', 'env-p1', 'env-p2', 'splash-p3', 'root/freetvbox',
    'tmp/sda1/freetvbox', 'tmp/sda1/mighty', 'tmp/sda1/freetvbox-kept', 'root/mighty',
    'tmp/sda1/PVR', 'env-writes', 'reboots', 'mounts', 'upcoming.json', 'ram-note'])
  return all
}

export const treeHashes = (root, skip = []) => {
  const out = {}
  const walk = (relative) => {
    if (skip.some((prefix) => relative === prefix || relative.startsWith(`${prefix}/`))) return
    const full = path.join(root, relative)
    const stat = fs.lstatSync(full)
    if (stat.isSymbolicLink()) out[relative] = `link:${fs.readlinkSync(full)}`
    else if (stat.isDirectory()) {
      if (relative) out[`${relative}/`] = 'dir'
      for (const name of fs.readdirSync(full).sort()) walk(relative ? `${relative}/${name}` : name)
    } else out[relative] = crypto.createHash('md5').update(fs.readFileSync(full)).digest('hex')
  }
  walk('')
  return out
}

export const dvrEntry = ({comment, filename, title = "Show's Night", start = 1765000000,
  channel = 'old-nine', channelname = '9HD Sydney'}) => [
  '{', '\t"enabled": true,', `\t"start": ${start},`, `\t"stop": ${start + 3600},`,
  `\t"channel": "${channel}",`, `\t"channelname": "${channelname}",`,
  '\t"title": {', `\t\t"eng": "${title}"`, '\t},', `\t"comment": "${comment}",`,
  ...(filename ? ['\t"files": [', '\t\t{', `\t\t\t"filename": "${filename}",`,
    '\t\t\t"size": 14', '\t\t}', '\t],'] : []),
  '\t"playposition": 0', '}', ''].join('\n')

export const MINE_TITLE_JSON = 'Mine \\"quoted\\" back\\\\slash\\ttab é'
export const MINE_TITLE = 'Mine "quoted" back\\slash\ttab é'
export const FUTURE_START = 4102444800
export const DLNA_NAME = 'Lounge’s “box” \\ é\n'

const writeKeptSettings = (root, data) => {
  const tvheadend = `${data}/alpine/var/lib/tvheadend`
  write(root, `${data}/settings.conf`, 'clock=12\nsubtitles=1\n')
  write(root, `${data}/favourites.txt`, 'old-ten\t10\t10 HD\nold-nine\t9\t9HD Sydney\n')
  write(root, `${data}/reminders.txt`, [
    [FUTURE_START, FUTURE_START + 1800, 9, 77, 'old-nine', '9HD Sydney', 'Future news'],
    [1700000000, 1700001800, 10, 78, 'old-ten', '10 HD', 'Old news'],
  ].map((fields) => `${fields.join('\t')}\n`).join(''))
  write(root, `${data}/recording-priority.txt`, 'one-offs\nold-rule\ngone-rule\n')
  write(root, `${data}/remote-keys.txt`, 'up\t0000c200\ndown\t0000c400\n')
  write(root, `${data}/dlna-name`, DLNA_NAME)
  write(root, `${data}/dlna-disabled`, '')
  write(root, `${data}/progress.txt`, 'entry-2\t60000\t0\nentry-gone\t1\t1\n')
  write(root, `${data}/deleted.txt`, 'entry-2\t1700000000\t1\tkept\t/recordings/mine.ts\nentry-gone\t1\t1\tkept\t/recordings/gone.ts\n')
  write(root, `${data}/pinned.txt`, 'recording:entry-2\nrecording:entry-gone\nseries:Gogglebox\n')
  write(root, `${data}/stopped-episodes.txt`, `old-entry old-nine ${FUTURE_START} nine.com.au/G_9\nx old-gone 1\n`)
  write(root, `${data}/recorded-episodes.txt`, '1700000000 abc.net.au/HQ_1\n1700600000 nine.com.au/G_8\n')
  write(root, `${data}/games/scores.txt`, 'blocks=1200\n')
  write(root, `${data}/games/saves/blocks.sav`, 'save')
  write(root, `${data}/games/files/Added Game.gb`, 'rom')
  write(root, `${data}/web/media-key.txt`, 'media secret')
  writeChannel({root, tvheadend, uuid: 'old-nine', number: 9, name: '9HD Sydney'})
  writeChannel({root, tvheadend, uuid: 'old-ten', number: 10, name: '10 HD'})
  write(root, `${tvheadend}/dvr/autorec/old-rule`, JSON.stringify({enabled: true, name: 'Gogglebox',
    title: '^Gogglebox( ?[-:(].*)?$', channel: 'old-ten', config_name: 'old-config', record: 14,
    start_extra: 2, stop_extra: 10, weekdays: [1, 2, 3, 4, 5, 6, 7]}, null, '\t'))
  write(root, `${tvheadend}/dvr/log/entry-4`, dvrEntry({comment: '', title: 'Future show',
    start: FUTURE_START}))
}

export const reinstall = (box) => {
  fs.mkdirSync(at(box, 'root/freetvbox'), {recursive: true})
  fs.copyFileSync(SCRIPT, at(box, 'root/freetvbox/uninstall.sh'))
  const data = 'tmp/sda1/freetvbox'
  fs.mkdirSync(at(box, `${data}/alpine/recordings`), {recursive: true})
  fs.mkdirSync(at(box, `${data}/alpine/var/lib/tvheadend`), {recursive: true})
  write(box.root, `${data}/wifi.conf`, 'ssid=Home\npsk=secret\n')
  write(box.root, `${data}/settings.conf`, 'clock=24\nvolume=5\n')
  write(box.root, `${data}/start-freetvboxd.sh`, '#!/bin/sh\n')
}

export const runShell = ({command, env = process.env}) => new Promise((resolve) => {
  const child = spawn('sh', ['-c', command], {env, stdio: ['ignore', 'pipe', 'pipe']})
  const said = {stdout: [], stderr: []}
  child.stdout.on('data', (data) => said.stdout.push(data))
  child.stderr.on('data', (data) => said.stderr.push(data))
  child.on('close', (status) => {
    const [stdout, stderr] = [said.stdout, said.stderr].map((parts) => Buffer.concat(parts).toString('utf8'))
    resolve({status, stdout, output: `${stdout}${stderr}`.trim()})
  })
})

export const hostShell = (box, {stopAt} = {}) => ({
  run: async (command) => {
    const stopping = stopAt && command.includes(` ${stopAt.command} `)
    const result = await runShell({command: onHost(box.root, command),
      env: {...box.environment, ...(stopping ? {UNINSTALL_STOP_AT: String(stopAt.action)} : {})}})
    if (stopping && result.status === STOPPED) throw Object.assign(new Error('stopped'), {stopped: true})
    return {code: result.status, output: result.output}
  },
  upload: async ({data, path: target}) => {
    fs.writeFileSync(`${box.root}${target}.part`, data)
    fs.renameSync(`${box.root}${target}.part`, `${box.root}${target}`)
  },
  close: () => {},
})

const onHost = (root, command) =>
  command.replace(/(^|[\s'"=])(\/(?:tmp\/sda1|tmp\/freetvbox-uninstall-run\.log|root\/freetvbox))(?=[/\s'";)]|$)/g, `$1${root}$2`)

export const TVHEADEND = 'tmp/sda1/freetvbox/alpine/var/lib/tvheadend'

export const writeChannel = ({root, tvheadend = TVHEADEND, uuid, number, name}) => {
  writeTvheadendFile(root, `${tvheadend}/channel/config/${uuid}`, {enabled: true, number: 0,
    epgauto: true, epglimit: 0, dvr_pre_time: 0, dvr_pst_time: 0, epg_running: -1,
    services: [`service-${uuid}`], tags: ['tag-tv', 'tag-hd'], bouquet: ''})
  fs.appendFileSync(at({root}, CHANNEL_LIST), `${uuid}\t${number}\t${name}\n`)
  const grid = at({root}, CHANNEL_GRID)
  const {entries} = fs.existsSync(grid) ? JSON.parse(fs.readFileSync(grid, 'utf8')) : {entries: []}
  entries.push({uuid, enabled: true, autoname: false, name, number, epgauto: true, epggrab: [],
    services: [`service-${uuid}`], tags: ['tag-tv'], bouquet: ''})
  fs.writeFileSync(grid, JSON.stringify({entries, total: entries.length}))
}

export const CHANNEL_GRID = 'channel-grid.json'
export const CHANNEL_LIST = 'tmp/sda1/freetvbox/channel-list.txt'

const writeTvheadendFile = (root, file, conf) =>
  write(root, file, `${JSON.stringify(conf, null, '\t')}\n`)

export const splashImage = (fill) => {
  const image = Buffer.alloc(SPLASH_BLOCKS * 512, fill)
  const header = Buffer.alloc(128, 0xff)
  header.write('M616T', 4)
  header.writeUInt32LE(256, 56)
  header.writeUInt16LE(1, 64)
  header.writeUInt16LE(720, 66)
  header.writeUInt16LE(576, 68)
  header.writeUInt16LE(2, 70)
  header.writeUInt32LE(829440, 88)
  let sum = 0
  for (let i = 4; i < 128; i++) sum += header[i]
  header.writeUInt32LE(sum, 0)
  header.copy(image, 0)
  return image
}

export const corruptHeader = (file) => {
  const image = fs.readFileSync(file)
  image.writeUInt16LE(1280, 66)
  fs.writeFileSync(file, image)
}

export const sliceHash = (file, firstBlock, blocks) => crypto.createHash('md5')
  .update(fs.readFileSync(file).subarray(firstBlock * 512, (firstBlock + blocks) * 512)).digest('hex')

export const envOf = (file) => Object.fromEntries(fs.readFileSync(file, 'latin1').split(/[\n\0]/)
  .filter((line) => /^[A-Z][A-Z0-9_]*=/.test(line))
  .map((line) => [line.slice(0, line.indexOf('=')), line.slice(line.indexOf('=') + 1)]))

export const screen = (box) => read(box, 'root/freetvbox/uninstall/screen')
export const planPath = (box) => at(box, 'root/freetvbox/uninstall/plan')
export const at = (box, relative) => path.join(box.root, relative)
export const read = (box, relative) => fs.readFileSync(at(box, relative), 'utf8')
export const isLink = (file) => { try { return fs.lstatSync(file).isSymbolicLink() } catch { return false } }
export const hasCommand = (name) => spawnSync('sh', ['-c', `command -v ${name}`]).status === 0

export const write = (root, relative, text) => {
  const full = path.join(root, relative)
  fs.mkdirSync(path.dirname(full), {recursive: true})
  fs.writeFileSync(full, text)
}

const GREP_OF_THE_BOX = `flags=
for word; do case "$word" in --|[!-]*) break ;; -*) flags=$flags$word ;; esac; done
case $flags in *F*) ;; *x*) exit 1 ;; esac
PATH=\${PATH#*:} exec grep "$@"`

const FIND_OF_THE_BOX = `for word; do case "$word" in
  -follow|-xdev|-a|-o|-name|-iname|-type|-perm|-mtime|-mmin|-print|-print0|-exec) ;;
  -*) echo "find: unrecognized: $word" >&2; exit 1 ;;
esac; done
PATH=\${PATH#*:} exec find "$@"`

export const writeTool = (directory, name, body) => {
  fs.writeFileSync(path.join(directory, name), `#!/bin/sh\n${body}\n`, {mode: 0o755})
}
