import assert from 'node:assert/strict'
import {execFileSync, spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {test} from 'node:test'
import {fileURLToPath} from 'node:url'

const HERE = path.dirname(fileURLToPath(import.meta.url))
const CHAINS = 'case "$1" in chains) echo one; echo two; echo end ;; esac'
const PLACES = 'case "$1" in places) echo alpine end ;; esac'
const SKIPPED = '﹣ a test that needs a file (0.46ms) # SKIP'
const EMPTY_SCRIPTS = ['ui/embed-fonts.sh', 'ui/embed-game-art.sh', 'ui/host/build-lvgl.sh',
  'ui/host/build-host.sh', 'tools/health/host-sanitize.sh', 'tools/health/host-soak.sh',
  'tools/health/host-plain-look.sh', 'tools/health/host-game-boards.sh', 'tools/health/host-voice.sh',
  'tools/health/web-tests.sh',
  'tools/health/stop-containers.sh', 'tools/health/free-processors.sh', 'tools/test-powershell.sh', 'tools/build-box.sh',
  'installer-app/test/e2e/container/run.sh', 'freetvbox-games/build-host.sh', 'freetvbox-games/tests/restored-colours.sh', 'freetvbox-games/tests/two-player.sh', 'freetvboxd/tests/run.sh',
  'bin/npm', 'bin/node', 'bin/docker']

const makeRepo = (t, scripts = {}) => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'preflight-'))
  t.after(() => fs.rmSync(root, {recursive: true, force: true}))
  const write = (name, text) => {
    fs.mkdirSync(path.dirname(path.join(root, name)), {recursive: true})
    fs.writeFileSync(path.join(root, name), text, {mode: 0o755})
  }
  const git = (...args) => execFileSync('git', ['-c', 'user.name=Test', '-c', 'user.email=test@example.com',
    '-c', 'commit.gpgsign=false', '-c', 'core.hooksPath=/dev/null', ...args], {cwd: root, encoding: 'utf8'})
  const all = {...Object.fromEntries(EMPTY_SCRIPTS.map((name) => [name, ''])),
    'tools/container-tests.sh': CHAINS, 'tools/shell-tests.sh': PLACES, ...scripts}
  for (const [name, text] of Object.entries(all)) if (text !== null) write(name, `#!/bin/sh\n${text}\n`)
  for (const name of ['preflight.sh', 'preflight-tier.sh', 'content-key.sh']) {
    write(`tools/health/${name}`, fs.readFileSync(path.join(HERE, name), 'utf8'))
  }
  write('freetvboxd/freetvboxd.c', '#define FREETVBOXD_VERSION "1.0.1"\n')
  write('installer/package.json', '{\n  "version": "1.0.1",\n  "type": "module"\n}\n')
  write('.gitignore', 'build/\n')
  const commit = (file) => {
    if (file) write(file, 'new\n')
    git('add', '-A')
    git('commit', '-q', '-m', 'A step.')
  }
  const run = (script, ...args) => {
    const {status, stdout, stderr} = spawnSync('sh', [`tools/health/${script}`, ...args], {cwd: root,
      encoding: 'utf8', env: {...process.env, FREETVBOX_LOCAL_ONLY: '1', FREETVBOX_SETTLE_SECONDS: '1', PATH: `${root}/bin:${process.env.PATH}`}})
    return {status, text: stdout + stderr}
  }
  git('init', '-q')
  commit()
  const read = (name) => fs.readFileSync(path.join(root, name), 'utf8')
  return {write, read, git, commit, run}
}

test('the full tier runs each chain and each place', (t) => {
  const {status, text} = makeRepo(t).run('preflight.sh')
  assert.equal(status, 0, text)
  for (const name of ['box-one', 'box-two', 'shell-alpine', 'box-programs', 'soak']) {
    assert.match(text, new RegExp(`^${name} +pass`, 'm'))
  }
  assert.doesNotMatch(text, /quick tier/)
})

const LISTS = {
  'container-list': 'tools/container-tests.sh',
  'shell-list': 'tools/shell-tests.sh',
}
const BROKEN = {
  'is missing': null,
  'is empty': '',
  'stops with an error': 'exit 1',
  'stops with an error after a part of it': 'echo one; echo end; exit 1',
  'ends short with no error': 'echo one',
  'has only its end': 'echo end',
}

for (const [check, file] of Object.entries(LISTS)) {
  for (const [what, script] of Object.entries(BROKEN)) {
    test(`${check}: a list that ${what} fails both tiers`, (t) => {
      const {run} = makeRepo(t, {[file]: script})
      for (const args of [[], ['--quick']]) {
        const {status, text} = run('preflight.sh', ...args)
        assert.equal(status, 1, text)
        assert.match(text, new RegExp(`^${check} +FAIL`, 'm'))
        assert.match(text, new RegExp(`No whole list came from: sh ${file}`))
      }
    })
  }
}

test('the quick tier ends with the checks that it left out', (t) => {
  const {status, text} = makeRepo(t).run('preflight.sh', '--quick')
  assert.equal(status, 0, text)
  assert.equal(text.trim().split('\n').at(-1), 'NOT RUN in the quick tier: sanitize-leak-tests sanitize-leak-walk ' +
    'sanitize-asan-walk sanitize-asan-tests host-preview-1080 soak installer-window box-one box-two')
  assert.doesNotMatch(text, /^box-one/m)
})

test('a check whose process is killed fails the run, and the run ends', (t) => {
  const {run} = makeRepo(t, {'tools/container-tests.sh': `case "$1" in
    chains) echo one; echo two; echo end ;;
    run) [ $2 = one ] || { kill -9 $PPID; exec sleep 1; } ;;
  esac`})
  const {status, text} = run('preflight.sh')
  assert.equal(status, 1, text)
  assert.match(text, /^box-two +FAIL/m)
  assert.match(text, /stopped with no result/)
})

test('both tiers and the release name the chains that a copy without tvh-test can not run', (t) => {
  const repo = makeRepo(t, {'tools/container-tests.sh':
    'case "$1" in chains) echo one; echo end ;; missing) echo scan-1; echo scan-2 ;; esac'})
  repo.git('tag', 'v1.0.1')
  repo.commit('ui/a.c')
  for (const args of [['--quick'], []]) {
    const {status, text} = repo.run('preflight.sh', ...args)
    assert.equal(status, 0, text)
    assert.match(text, /^NOT RUN, because this copy has no tvh-test: box-scan-1 box-scan-2$/m)
    const release = repo.run('preflight-tier.sh', '1.0.2')
    assert.equal(release.status, 0, release.text)
    assert.match(release.text, /^NOT RUN for this tree.*: box-scan-1 box-scan-2$/m)
  }
})

test('a program that does not link fails both tiers', (t) => {
  const {run} = makeRepo(t, {'tools/build-box.sh': 'exit 1'})
  for (const args of [[], ['--quick']]) assert.equal(run('preflight.sh', ...args).status, 1)
})

test('a skipped test and a test left out by hand are named at the end, also in a failed run', (t) => {
  const chains = `${CHAINS}\necho 'NOT RUN: far.mjs: it needs a box'\necho '${SKIPPED}'`
  const {read, write, run} = makeRepo(t, {'tools/container-tests.sh': `[ "$1" = chains ] || {\n${chains}\nexit 0; }\n${CHAINS}`})
  const lines = [/^NOT RUN: far\.mjs: it needs a box$/m,
    /^NOT RUN: a test that needs a file: skipped in box-one \(SKIP\)$/m]
  const passed = run('preflight.sh')
  assert.equal(passed.status, 0, passed.text)
  for (const line of lines) assert.match(passed.text, line)
  write('tools/container-tests.sh',
    `#!/bin/sh\n[ "$2" != two ] || { sleep 3; exit 1; }\n${read('tools/container-tests.sh')}`)
  const failed = run('preflight.sh')
  assert.equal(failed.status, 1)
  for (const line of lines) assert.match(failed.text, line)
})

const chainsAtOnce = (t, freeProcessors) => {
  const chains = Array.from({length: 7}, (_, index) => `chain${index}`)
  const {run, read} = makeRepo(t, {
    'tools/health/free-processors.sh': `echo ${freeProcessors}`,
    'tools/container-tests.sh': `case "$1" in
      chains) printf '%s\\n' ${chains.join(' ')} end ;;
      run) mkdir -p build/now; : > build/now/$2; ls build/now | wc -l >> build/counts; sleep 6; rm build/now/$2 ;;
    esac`})
  const {status, text} = run('preflight.sh')
  assert.equal(status, 0, text)
  for (const chain of chains) assert.match(text, new RegExp(`^box-${chain} +pass`, 'm'))
  return Math.max(...read('build/counts').trim().split('\n').map(Number))
}

test('at most three other checks run at once', (t) => {
  const busy = 'mkdir -p build/now; : > build/now/$$; ls build/now | wc -l >> build/counts; sleep 2; rm build/now/$$'
  const {read, run} = makeRepo(t, Object.fromEntries(['tools/health/host-soak.sh',
    'tools/health/host-plain-look.sh', 'tools/health/host-game-boards.sh', 'tools/health/host-voice.sh',
    'tools/health/web-tests.sh',
    'tools/test-powershell.sh', 'tools/build-box.sh', 'ui/host/build-host.sh'].map((name) => [name, busy])))
  const {status, text} = run('preflight.sh')
  assert.equal(status, 0, text)
  const counts = read('build/counts').trim().split('\n').map(Number)
  assert.ok(counts.length >= 7 && Math.max(...counts) <= 3, String(counts))
})

test('the chains start after every other check has ended', (t) => {
  const {read, run} = makeRepo(t, {
    'tools/health/host-soak.sh': 'sleep 3; mkdir -p build; echo soak >> build/order',
    'tools/container-tests.sh': `case "$1" in
      chains) echo one; echo two; echo end ;;
      run) mkdir -p build; echo "$2" >> build/order ;;
    esac`})
  const {status, text} = run('preflight.sh')
  assert.equal(status, 0, text)
  assert.equal(read('build/order').trim().split('\n')[0], 'soak')
})

test('three chains run side by side on a busy machine', (t) => {
  assert.equal(chainsAtOnce(t, 0), 3)
})

test('more chains run side by side while processors are free', (t) => {
  assert.ok(chainsAtOnce(t, 4) > 3)
})

const releaseAfter = (t, change) => {
  const repo = makeRepo(t)
  repo.git('tag', 'v1.0.1')
  repo.git('tag', 'voice-kit-1')
  repo.write('freetvboxd/freetvboxd.c', '#define FREETVBOXD_VERSION "1.0.2"\n')
  repo.write('installer/package.json', '{\n  "version": "1.0.2",\n  "type": "module"\n}\n')
  for (const file of change) repo.write(file, 'new\n')
  repo.commit()
  return repo
}

test('a patch release may use the quick tier when only other files changed', (t) => {
  const {git, run} = releaseAfter(t, ['ui/ui_games.c', 'web-app/api.c'])
  assert.equal(run('preflight.sh', '--quick').status, 0)
  git('tag', 'v1.0.2')
  const {status, text} = run('preflight-tier.sh', '1.0.2')
  assert.equal(status, 0, text)
  assert.match(text, /the quick tier passed/)
})

for (const file of ['installer/src/install.js', 'installer-app/src/main.js', 'install.sh', 'boot-hook/update.sh',
  'boot-hook/uninstall.sh', 'freetvboxd/updates.c', 'freetvboxd/uninstall.c', 'freetvboxd/channel_scan_move.c']) {
  test(`a release that changes ${file} needs the full tier`, (t) => {
    const {run} = releaseAfter(t, [file])
    assert.equal(run('preflight.sh', '--quick').status, 0)
    const quick = run('preflight-tier.sh', '1.0.2')
    assert.equal(quick.status, 1)
    assert.ok(quick.text.includes(`since v1.0.1`) && quick.text.includes(file), quick.text)
    assert.equal(run('preflight.sh').status, 0)
    assert.equal(run('preflight-tier.sh', '1.0.2').status, 0)
  })
}

test('a deleted installer file, and a repository with no release tag, need the full tier', (t) => {
  const {git, run, commit} = releaseAfter(t, ['installer/src/old.js'])
  git('tag', 'v1.0.2')
  git('rm', '-q', 'installer/src/old.js')
  commit()
  assert.equal(run('preflight.sh', '--quick').status, 0)
  assert.match(run('preflight-tier.sh', '1.0.3').text, /installer\/src\/old\.js/)
  git('tag', '-d', 'v1.0.1', 'v1.0.2')
  assert.match(run('preflight-tier.sh', '1.0.3').text, /no earlier release tag/)
})
