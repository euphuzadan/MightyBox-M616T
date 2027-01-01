import {test} from 'node:test'
import assert from 'node:assert/strict'
import {execFile} from 'node:child_process'
import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'
import {promisify} from 'node:util'
import {parentalPlan, parentalSummary, parentalOutcomeText, readParentalStatus,
  importParentalLock, parentalStatusCommand, importParentalCommand} from '../src/fetch-parental.js'
import {userEnvCommand, TEXT_FILES, SNAPSHOT_DIR} from '../src/fetch-sources.js'

const SECRET_PIN = '7391'
const READY = {fetchPin: true, freetvboxPin: false, answered: true}

const FAKE_CURL = `#!/bin/sh
echo "$*" >> "$LOG_DIR/argv"
method=GET
while [ $# -gt 1 ]; do [ "$1" = -X ] && method=$2; shift; done
case "$method $1" in
  "GET "*/settings-lock) cat "$LOG_DIR/lock-state" ;;
  "PUT "*/settings-lock) cat > "$LOG_DIR/put-body"; echo '{"on":true,"wait_seconds":0}' ;;
  "PATCH "*/parental) cat > "$LOG_DIR/patch-body"
    sed -n 's/.*"rating_limit":"\\([a-z]*\\)".*/{"lock_on":true,"rating_limit":"\\1"}/p' \\
      "$LOG_DIR/patch-body" ;;
esac
`

const boxFixture = async ({lockState = '{"on":false,"wait_seconds":0}', lockFile = false} = {}) => {
  const directory = await fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-parental-'))
  await fs.writeFile(path.join(directory, 'user_env.txt'),
    `{"appState":{},"pin":"${SECRET_PIN}","time_zone":"600","subtitles":false}`)
  await fs.writeFile(path.join(directory, 'curl.sh'), FAKE_CURL)
  await fs.writeFile(path.join(directory, 'lock-state'), lockState)
  if (lockFile) await fs.writeFile(path.join(directory, 'settings-lock'), 'salt=00\nhash=00\n')
  const commands = []
  const shell = {
    run: async (command) => {
      commands.push(command)
      const {stdout} = await promisify(execFile)('sh', ['-c', command],
        {env: {...process.env, LOG_DIR: directory}})
      return {code: 0, output: stdout}
    },
  }
  const paths = {
    userEnvFiles: [path.join(directory, 'missing.txt'), path.join(directory, 'user_env.txt')],
    lockFile: path.join(directory, 'settings-lock'),
    curl: `sh ${path.join(directory, 'curl.sh')}`,
    api: 'http://127.0.0.1:9990',
  }
  const read = (name) => fs.readFile(path.join(directory, name), 'utf8').catch(() => '')
  return {directory, shell, commands, paths, read}
}

test('maps the Fetch levels that Freetvbox can match to a rating limit', () => {
  const limitOf = (level) => parentalPlan({localSettings: {STB_RATING: level}, status: READY})
  assert.deepEqual([20, 40, 60, 65].map((level) => limitOf(level).limit),
    ['g', 'pg', 'm', 'ma15'])
  assert.ok([20, 40, 60, 65].every((level) => limitOf(level).action === 'import'))
  assert.equal(limitOf('60').limit, 'm')
})

test('imports nothing when Fetch restrictions were off or the level is unknown', () => {
  const reasonOf = (localSettings) => parentalPlan({localSettings, status: READY})
  assert.deepEqual(reasonOf({STB_RATING: 70}), {action: 'skip', reason: 'off', level: 70,
    limit: null})
  assert.equal(reasonOf({}).reason, 'missing')
  assert.equal(reasonOf({STB_RATING: 30}).reason, 'unknown')
  assert.equal(reasonOf({STB_RATING: 0}).reason, 'unknown')
})

test('keeps a Freetvbox PIN and needs a Fetch PIN and an answering TV menu', () => {
  const reasonOf = (status) => parentalPlan({localSettings: {STB_RATING: 40},
    status: {...READY, ...status}}).reason
  assert.equal(reasonOf({freetvboxPin: true}), 'kept')
  assert.equal(reasonOf({fetchPin: false}), 'no-pin')
  assert.equal(reasonOf({answered: false}), 'unreachable')
})

test('words the summary line for each case', () => {
  const summaryOf = (localSettings, status = READY) =>
    parentalSummary(parentalPlan({localSettings, status}))
  assert.equal(summaryOf({STB_RATING: 60}), 'import from Fetch (rating limit M and below)')
  assert.equal(summaryOf({STB_RATING: 70}), 'off on Fetch, not imported')
  assert.equal(summaryOf({STB_RATING: 40}, {...READY, freetvboxPin: true}),
    'Freetvbox PIN already set, not changed')
  assert.equal(summaryOf({STB_RATING: 65}),
    'import from Fetch (rating limit MA15+ and below)')
  assert.equal(parentalOutcomeText({plan: {limit: 'pg'}, outcome: 'imported'}),
    'Parental lock: imported from Fetch (rating limit PG and below)')
})

test('sends the Fetch PIN to freetvboxd on stdin and never in a command, log or summary', async () => {
  const box = await boxFixture()
  try {
    const status = await readParentalStatus({shell: box.shell, paths: box.paths})
    assert.deepEqual(status, READY)
    const plan = parentalPlan({localSettings: {STB_RATING: 60}, status})
    const outcome = await importParentalLock({shell: box.shell, plan, paths: box.paths})
    assert.equal(outcome, 'imported')
    assert.deepEqual(JSON.parse(await box.read('put-body')), {pin: SECRET_PIN})
    assert.deepEqual(JSON.parse(await box.read('patch-body')),
      {pin: SECRET_PIN, rating_limit: 'm'})
    const shown = [...box.commands, await box.read('argv'), parentalSummary(plan),
      parentalOutcomeText({plan, outcome}), JSON.stringify(plan), JSON.stringify(status)]
    assert.ok(shown.every((text) => !text.includes(SECRET_PIN)))
  } finally {
    await fs.rm(box.directory, {recursive: true, force: true})
  }
})

test('leaves an existing Freetvbox PIN alone and sends no PUT', async () => {
  for (const fixture of [{lockFile: true}, {lockState: '{"on":true,"wait_seconds":0}'}]) {
    const box = await boxFixture(fixture)
    try {
      const status = await readParentalStatus({shell: box.shell, paths: box.paths})
      assert.equal(parentalPlan({localSettings: {STB_RATING: 20}, status}).reason, 'kept')
      if (fixture.lockFile) {
        const outcome = await importParentalLock({shell: box.shell,
          plan: {level: 20, limit: 'g'}, paths: box.paths})
        assert.equal(outcome, 'kept')
      }
      assert.equal(await box.read('put-body'), '')
    } finally {
      await fs.rm(box.directory, {recursive: true, force: true})
    }
  }
})

test('builds box commands that hold no PIN digits', () => {
  for (const command of [parentalStatusCommand(), importParentalCommand({limit: 'm'})]) {
    assert.doesNotMatch(command, /"pin":"\d{4}"/)
    assert.match(command, /\/sbin\/chroot \/tmp\/sda1\/freetvbox\/alpine \/usr\/bin\/curl/)
  }
})

test('reads the Fetch user settings with the PIN blanked on the box', async () => {
  const box = await boxFixture()
  try {
    const command = userEnvCommand()
      .replaceAll(TEXT_FILES.userEnv, path.join(box.directory, 'user_env.txt'))
      .replaceAll(`${SNAPSHOT_DIR}/user_env.txt`, path.join(box.directory, 'missing.txt'))
    const {output} = await box.shell.run(command)
    assert.ok(!output.includes(SECRET_PIN))
    assert.equal(JSON.parse(output).time_zone, '600')
  } finally {
    await fs.rm(box.directory, {recursive: true, force: true})
  }
})
