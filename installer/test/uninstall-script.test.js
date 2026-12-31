import {test, beforeEach, afterEach} from 'node:test'
import assert from 'node:assert/strict'
import {spawn, spawnSync} from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import {REPO, PROGRAMS, otherKey, makeSandbox, publishRelease, filesUnder}
  from './release-fixtures.js'

const SHELLS = [['sh'], ['dash'], ['bash'], ['/bin/bash'], ['zsh', '--emulate', 'sh']]
  .filter(([name]) => spawnSync(name, ['-c', 'true']).status === 0)
const HAS_PYTHON = spawnSync('python3', ['-c', 'import pty']).status === 0
const PROGRAM = `#!/bin/sh
[ "$1" = --help ] && exit 0
echo "from: $0"
echo "ran: $* once=$FREETVBOX_RUN_ONCE proxy=[$http_proxy]"
exit \${STUB_EXIT:-0}
`
let sandbox

const MKTEMP = `#!/bin/sh
[ "$*" = -d ] && exec /usr/bin/mktemp -d "$TMPDIR/work-XXXXXX"
exec /usr/bin/mktemp "$@"
`

beforeEach(() => {
  sandbox = makeSandbox()
  fs.mkdirSync(path.join(sandbox, 'bin'))
  fs.writeFileSync(path.join(sandbox, 'bin/mktemp'), MKTEMP, {mode: 0o755})
})
afterEach(() => fs.rmSync(sandbox, {recursive: true, force: true}))

const environment = (more = {}) => ({PATH: `${path.join(sandbox, 'bin')}:${process.env.PATH}`, NO_COLOR: '1', SHELL: '/bin/sh',
  HOME: path.join(sandbox, 'home'), TMPDIR: path.join(sandbox, 'temp'),
  http_proxy: 'http://proxy.example', FREETVBOX_RELEASES: `file://${path.join(sandbox, 'releases')}`,
  ...more})

const script = (name) => path.join(sandbox, 'scripts', name)

const pipeInto = ({shell = ['sh'], name = 'uninstall.sh', args = [], env}) =>
  spawnSync(shell[0], [...shell.slice(1), '-s', '--', ...args], {encoding: 'utf8', detached: true,
    input: fs.readFileSync(script(name)), env: environment(env)})

const nothingLeft = () => {
  assert.deepEqual(filesUnder(path.join(sandbox, 'home')), [])
  assert.deepEqual(filesUnder(path.join(sandbox, 'temp')), [])
}

for (const shell of SHELLS) {
  test(`${shell.join(' ')}: one line uninstalls and leaves nothing on the computer`, () => {
    publishRelease({sandbox, program: PROGRAM})
    const result = pipeInto({shell, args: ['--yes', '--delete-recordings']})
    assert.equal(result.status, 0, result.stderr)
    assert.match(result.stdout, /^Freetvbox uninstaller\nRemoves Freetvbox from the box/m)
    assert.match(result.stdout, /^ran: uninstall --yes --delete-recordings once=1 proxy=\[\]$/m)
    assert.doesNotMatch(result.stdout, /command is now on this computer/)
    nothingLeft()
  })

  test(`${shell.join(' ')}: a failed uninstall fails the line and leaves nothing`, () => {
    publishRelease({sandbox, program: PROGRAM})
    const result = pipeInto({shell, args: ['--yes'], env: {STUB_EXIT: '7'}})
    assert.equal(result.status, 7)
    nothingLeft()
  })
}

test('install.sh with the word uninstall does the same', () => {
  publishRelease({sandbox, program: PROGRAM})
  const result = pipeInto({name: 'install.sh', args: ['uninstall', '192.168.1.40', '--yes']})
  assert.equal(result.status, 0, result.stderr)
  assert.match(result.stdout, /^ran: uninstall 192\.168\.1\.40 --yes /m)
  nothingLeft()
})

test('uninstall.sh never installs, whatever its first word is', () => {
  publishRelease({sandbox, program: PROGRAM})
  for (const word of ['install', 'update']) {
    assert.match(pipeInto({args: [word, '--yes']}).stdout, new RegExp(`^ran: uninstall ${word} --yes`, 'm'))
  }
  nothingLeft()
})

test('no terminal and no --yes fails before any download', () => {
  const result = pipeInto({})
  assert.equal(result.status, 1)
  assert.match(result.stderr, /needs an answer.*Nothing was changed/)
  assert.match(result.stderr, /the box address, --yes and either --keep-recordings or --delete-recordings/)
  assert.doesNotMatch(result.stdout, /Downloading/)
  nothingLeft()
})

test('a bad signature and a damaged download change nothing and leave nothing', () => {
  publishRelease({sandbox, program: PROGRAM, signingKey: otherKey})
  const forged = pipeInto({args: ['--yes']})
  assert.notEqual(forged.status, 0)
  assert.match(forged.stderr, /signature does not match, so nothing was changed/)
  const directory = publishRelease({sandbox, program: PROGRAM})
  for (const name of PROGRAMS) fs.appendFileSync(path.join(directory, name), 'x')
  const damaged = pipeInto({args: ['--yes']})
  assert.notEqual(damaged.status, 0)
  assert.match(damaged.stderr, /checksum mismatch/)
  for (const {stdout} of [forged, damaged]) assert.doesNotMatch(stdout, /^ran:/m)
  nothingLeft()
})

test('a script that was cut short does nothing', () => {
  publishRelease({sandbox, program: PROGRAM})
  const text = fs.readFileSync(script('uninstall.sh'), 'utf8')
  for (const share of [0.2, 0.5, 0.9]) {
    fs.writeFileSync(script('cut.sh'), text.slice(0, Math.floor(text.length * share)))
    assert.doesNotMatch(pipeInto({name: 'cut.sh', args: ['--yes']}).stdout, /ran:|Downloading/)
  }
  nothingLeft()
})

const ONLY_OUTSIDE_TEMP = PROGRAM.replace('[ "$1" = --help ]', `case "$0" in */temp/*) exit 126 ;; esac
[ "$1" = --help ]`)

test('a temporary folder that starts no programs is no dead end', () => {
  publishRelease({sandbox, program: ONLY_OUTSIDE_TEMP})
  const result = pipeInto({args: ['--yes']})
  assert.equal(result.status, 0, result.stderr)
  assert.equal(result.stdout.match(/^ran:/gm).length, 1)
  assert.match(result.stdout, /^from: .*\/home\/\.freetvbox-uninstall-/m)
  nothingLeft()
})

test('--cancel and --finish need no terminal', () => {
  publishRelease({sandbox, program: PROGRAM})
  for (const option of ['--cancel', '--finish']) {
    assert.match(pipeInto({args: ['192.168.1.40', option]}).stdout, /^ran: /m)
  }
})

test('a program that starts nowhere stops with the reason', () => {
  publishRelease({sandbox, program: '#!/bin/sh\nexit 126\n'})
  const result = pipeInto({args: ['--yes']})
  assert.equal(result.status, 1)
  assert.match(result.stderr, /did not start the uninstaller\. Nothing was changed/)
  nothingLeft()
})

test('a freetvbox command from an earlier install stays as it is', () => {
  publishRelease({sandbox, program: PROGRAM})
  const saved = path.join(sandbox, 'home/.local/bin/freetvbox')
  fs.mkdirSync(path.dirname(saved), {recursive: true})
  fs.writeFileSync(saved, 'saved')
  pipeInto({args: ['--yes']})
  assert.deepEqual(filesUnder(path.join(sandbox, 'home')),
    ['.local', '.local/bin', '.local/bin/freetvbox'])
})

for (const signal of ['SIGINT', 'SIGTERM', 'SIGHUP']) {
  const title = `${signal} while the uninstaller runs leaves nothing on the computer`
  test(title, {timeout: 30000}, async () => {
    publishRelease({sandbox, program: `#!/bin/sh
[ "$1" = --help ] && exit 0
echo ready
exec sleep 20
`})
    const child = spawn('sh', [script('uninstall.sh'), '--yes'], {env: environment(), detached: true})
    await new Promise((resolve) => child.stdout.on('data', (data) => {
      if (/ready/.test(data)) resolve()
    }))
    process.kill(-child.pid, signal)
    await new Promise((resolve) => child.on('close', resolve))
    nothingLeft()
  })
}

const IN_A_TERMINAL = `
import os, pty, sys, time
child, terminal = pty.fork()
if child == 0:
    os.execvp("sh", ["sh", "-c", 'cat "$0" | sh', sys.argv[1]])
seen, answered = b"", False
while True:
    try:
        data = os.read(terminal, 4096)
    except OSError:
        break
    if not data:
        break
    seen += data
    if b"Type k or d" in seen and not answered:
        os.write(terminal, b"d\\r")
        answered = True
sys.stdout.write(seen.decode())
sys.exit(os.waitpid(child, 0)[1] >> 8)
`

test('in a terminal window, the questions read the keyboard and not the pipe',
  {skip: !HAS_PYTHON && 'python3 is not here'}, () => {
    publishRelease({sandbox, program: `#!/bin/sh
[ "$1" = --help ] && exit 0
printf 'Type k or d: '
read -r answer
echo "answer=$answer args=$*"
`})
    const {status, stdout} = spawnSync('python3', ['-c', IN_A_TERMINAL, script('uninstall.sh')],
      {encoding: 'utf8', timeout: 60000, env: environment({PYTHONDONTWRITEBYTECODE: '1'})})
    assert.equal(status, 0, stdout)
    assert.match(stdout, /answer=d args=uninstall/)
    nothingLeft()
  })

test('each uninstall script differs from its install script in one line', () => {
  for (const extension of ['sh', 'ps1']) {
    const [install, uninstall] = ['install', 'uninstall'].map((name) =>
      fs.readFileSync(script(`${name}.${extension}`), 'utf8').split('\n'))
    assert.equal(install.length, uninstall.length)
    assert.equal(install.filter((line, index) => line !== uninstall[index]).length, 1)
  }
})

test('the uninstall scripts are not made from a script without its default command', () => {
  fs.writeFileSync(script('install.sh'), '#!/bin/sh\n')
  const result = spawnSync(path.join(REPO, 'tools/make-uninstall-scripts.sh'),
    [path.join(sandbox, 'scripts'), path.join(sandbox, 'temp')], {encoding: 'utf8'})
  assert.notEqual(result.status, 0)
  assert.match(result.stderr, /needs exactly one line/)
})

test('the preview cannot sign or publish uninstallers', () => {
  const script = path.join(sandbox, 'build-installer-release.sh')
  fs.copyFileSync(path.join(REPO, 'tools/build-installer-release.sh'), script)
  const stopped = spawnSync('sh', [script], {encoding: 'utf8', env: environment()})
  assert.notEqual(stopped.status, 0)
  assert.match(stopped.stderr, /Installer signing is disabled for the MightyBox source preview/)
})
