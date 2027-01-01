import fs from 'node:fs/promises'
import os from 'node:os'
import path from 'node:path'
import {DATA_DIR} from './box.js'
import {DRIVE_GUIDE} from './drive-words.js'
import {COPY_SCRIPT_FILE, COPY_WORK_DIR, fetchCopyScript} from './fetch-copy-script.js'
import {UNREAD_CODE, firstReadable, isGone, readOrTell, readsWhole} from './readable-files.js'
import {withAdvice} from './ui.js'

export const FETCH_DATABASES_DIR = '/tmp/sda1/chrome_config/fetch-user/databases'
export const WEBSQL_RELATIVE = 'https_mw.fetchtv.com.au_0/1'
export const WEBSQL_FILE = `${FETCH_DATABASES_DIR}/${WEBSQL_RELATIVE}`
export const SNAPSHOT_DIR = `${DATA_DIR}/fetch-snapshot`
export const DUMP_TABLES = ['recordings', 'series_tag', 'data_store']
export const TEXT_FILES = {
  dvb: '/tmp/sda1/dvb.txt',
  userEnv: '/root/user_env.txt',
  output: '/root/yx_config_out.ini',
}

const DUMP_DIR = '/tmp/sda1'
const BUN_SQLITE = {module: 'bun:sqlite', className: 'Database', readOnlyOptions: {readonly: true}}
const NODE_SQLITE = {module: 'node:sqlite', className: 'DatabaseSync', readOnlyOptions: {readOnly: true}}
export const COPY_MS = 420000
export const SNAPSHOT_SOURCES = [
  ...Object.values(TEXT_FILES),
  ...DUMP_TABLES.map((table) => `${DUMP_DIR}/sql_backup_${table}.txt`),
  FETCH_DATABASES_DIR,
]
const KEPT_LOCAL_SETTINGS = ['GEN2_FAVORITE_CHANNELS', 'CAPTIONS', 'AUTO_RESOLUTION',
  'LAST_CHANNEL_ID', 'STB_RATING']
const KEPT_USER_ENV = ['time_zone', 'time_zone_change', 'subtitles']
const KEPT_OUTPUT = ['video_hd_tvsystem']
const KEPT_DATA_STORE = ['LOCAL_SETTINGS', 'LAST_WATCHED']

export const snapshotFetchData = async ({shell, ui, limits}) => {
  await shell.run(`mkdir -p ${COPY_WORK_DIR}`)
  await shell.upload({data: Buffer.from(fetchCopyScript({sources: SNAPSHOT_SOURCES, copy: SNAPSHOT_DIR,
    limits})),
    path: COPY_SCRIPT_FILE})
  const {output} = await shell.run(`sh ${COPY_SCRIPT_FILE}`, {timeoutMs: COPY_MS})
  await shell.run(`rm -rf ${COPY_WORK_DIR}`)
  const notCopied = [...output.matchAll(/^NOT_COPIED (.*)$/gm)].map(([, name]) => name.trim())
  notCopied.forEach((name) => ui?.note?.(`Not in the copy of the Fetch settings, because it couldn't be read: ${name}`))
  if (output.includes('SNAPSHOT_KEPT')) return {saved: false, directory: SNAPSHOT_DIR, notCopied}
  if (output.includes('SNAPSHOT_SAVED')) return {saved: true, directory: SNAPSHOT_DIR, notCopied}
  if (output.includes('SNAPSHOT_UNFINISHED')) {
    ui?.note?.('The copy of the Fetch settings is not finished, because the hard drive took too long or gave an error.')
    return {saved: false, isUnfinished: true, directory: SNAPSHOT_DIR, notCopied}
  }
  if (output.includes('SNAPSHOT_FULL')) {
    throw Object.assign(withAdvice(new Error(FULL_DISK[0]), FULL_DISK[1]), {code: 'drive-full'})
  }
  if (output.includes('SNAPSHOT_NOT_WRITTEN')) {
    throw withAdvice(new Error(UNWRITABLE_DRIVE[0]), UNWRITABLE_DRIVE[1])
  }
  ui?.note?.(`The copy of the Fetch settings ended with: ${output.slice(-300) || 'no reply'}`)
  throw new Error(`Could not save a copy of the Fetch settings in ${SNAPSHOT_DIR}.`)
}

export const FULL_DISK = ['The hard disk is full.', 'Delete some recordings, then try again.']
export const UNWRITABLE_DRIVE = ['The hard drive can\'t be written to.', 'Switch the box off and on at ' +
  'the wall, then try again. If you see this message again, the drive may be failing. ' +
  `Guide: ${DRIVE_GUIDE}`]

export const readFetchSources = async ({shell}) => {
  const webSql = await readWebSql({shell})
  const tables = webSql.tables || await readDumps({shell})
  const isUnread = Boolean(tables.isUnread || (tables.source === 'none' && webSql.isUnread))
  const userEnv = await readUserEnv({shell})
  const output = keep(parseIni((await readText({shell, file: TEXT_FILES.output})).text), KEPT_OUTPUT)
  const dvb = parseDvb((await readText({shell, file: TEXT_FILES.dvb})).text)
  return {...tables, isUnread, userEnv, output, dvb}
}

export const userEnvCommand = () =>
  `${firstReadable([TEXT_FILES.userEnv, `${SNAPSHOT_DIR}/user_env.txt`])} | ` +
  `sed 's/"pin" *: *"[^"]*"/"pin":""/g'`

export const readUserEnv = async ({shell}) =>
  keep(parseJson((await shell.run(userEnvCommand())).output), KEPT_USER_ENV)

export const sqliteOpener = async ({versions = process.versions,
  importModule = (name) => import(name)} = {}) => {
  const runtime = versions.bun ? BUN_SQLITE : NODE_SQLITE
  const sqlite = await importModule(runtime.module).catch(() => null)
  return sqlite ? (file) => new sqlite[runtime.className](file, runtime.readOnlyOptions) : null
}

export const parseWebSql = async (data, {loadOpener = sqliteOpener} = {}) => {
  const open = await loadOpener()
  if (!open || !data?.length) return null
  const directory = await fs.mkdtemp(path.join(os.tmpdir(), 'freetvbox-fetch-'))
  const file = path.join(directory, 'fetch.db')
  try {
    await fs.writeFile(file, data, {mode: 0o600})
    const database = open(file)
    try {
      return tablesOf(database)
    } finally {
      database.close()
    }
  } catch {
    return null
  } finally {
    await fs.rm(directory, {recursive: true, force: true, maxRetries: 5}).catch(() => {})
  }
}

export const parseDumps = ({recordings = '', series_tag: seriesTag = '',
  data_store: dataStore = ''}) => {
  const metaOf = (rows) => rows.map((row) => parseJson(row.meta_data)).filter(Boolean)
  return {
    source: 'dumps',
    recordings: metaOf(parseDumpRows(recordings, 'recordings')),
    seriesTags: metaOf(parseDumpRows(seriesTag, 'series_tag')),
    ...dataStoreOf(parseDumpRows(dataStore, 'data_store')),
    guideTitles: new Map(),
    guideShows: new Map(),
  }
}

export const parseDumpRows = (sql, table) => {
  const rows = []
  const marker = `INSERT INTO ${table}(`
  let at = sql.indexOf(marker)
  while (at !== -1) {
    const columnsEnd = sql.indexOf(')', at)
    const columns = sql.slice(at + marker.length, columnsEnd).split(',').map((name) => name.trim())
    const valuesStart = sql.indexOf('(', columnsEnd + 1)
    const {values, end} = readValues(sql, valuesStart + 1)
    rows.push(Object.fromEntries(columns.map((column, index) => [column, values[index]])))
    at = sql.indexOf(marker, end)
  }
  return rows
}

export const parseDvb = (text) => (parseJson(text) || [])
  .filter((entry) => entry && Number.isInteger(Number(entry.lcn)) && entry.triplet)
  .map((entry) => {
    const [onid, tsid, sid] = String(entry.triplet).split(':').map(Number)
    return {lcn: Number(entry.lcn), onid, tsid, sid}
  })

export const parseIni = (text) => Object.fromEntries(String(text || '').split('\n')
  .map((line) => line.trim())
  .filter((line) => /^[\w.]+=/.test(line))
  .map((line) => [line.slice(0, line.indexOf('=')), line.slice(line.indexOf('=') + 1)]))

const readWebSql = async ({shell}) => {
  let isUnread = false
  for (const file of [WEBSQL_FILE, `${SNAPSHOT_DIR}/databases/${WEBSQL_RELATIVE}`]) {
    const {output} = await shell.run(webSqlStateCommand(file))
    if (output.includes('UNREAD')) isUnread = true
    if (!output.includes('PRESENT') || !shell.download) continue
    const tables = await parseWebSql(await shell.download(file).catch(() => null))
    if (tables) return {tables, isUnread: false}
    isUnread = true
  }
  return {tables: null, isUnread}
}

export const webSqlStateCommand = (file) => `if ${readsWhole(file)}; then ` +
  `[ ! -s ${file} ] || echo PRESENT; elif ! ${isGone(file)}; then echo UNREAD; fi`

const readDumps = async ({shell}) => {
  const texts = {}
  let isUnread = false
  for (const table of DUMP_TABLES) {
    const read = await readText({shell, file: `${DUMP_DIR}/sql_backup_${table}.txt`,
      timeoutMs: 180000})
    texts[table] = read.text
    isUnread ||= read.isUnread
  }
  if (!Object.values(texts).some(Boolean)) {
    return {source: 'none', isUnread, recordings: [], seriesTags: [], localSettings: {}, lastWatched: [],
      guideTitles: new Map(), guideShows: new Map()}
  }
  return {...parseDumps(texts), isUnread}
}

const readText = async ({shell, file, timeoutMs = 120000}) => {
  const copy = `${SNAPSHOT_DIR}/${path.posix.basename(file)}`
  const {code, output} = await shell.run(readOrTell([file, copy]), {timeoutMs})
  return {text: code === 0 ? output : '', isUnread: code === UNREAD_CODE}
}

const tablesOf = (database) => {
  const has = (table) => rowsOf(database,
    "SELECT name FROM sqlite_master WHERE type = 'table' AND name = ?", table).length > 0
  const metaOf = (table) => has(table)
    ? rowsOf(database, `SELECT meta_data FROM ${table}`)
      .map((row) => parseJson(row.meta_data)).filter(Boolean)
    : []
  const dataStore = has('data_store')
    ? rowsOf(database, `SELECT name, value FROM data_store WHERE name IN (${
      KEPT_DATA_STORE.map(() => '?').join(', ')})`, ...KEPT_DATA_STORE)
    : []
  return {
    source: 'websql',
    recordings: metaOf('recordings'),
    seriesTags: metaOf('series_tag'),
    ...dataStoreOf(dataStore),
    guideTitles: has('programs') ? guideTitlesOf(database) : new Map(),
    guideShows: has('programs') ? guideShowsOf(database) : new Map(),
  }
}

const rowsOf = (database, sql, ...values) => {
  const statement = database.prepare(sql)
  try {
    return statement.all(...values)
  } finally {
    statement.finalize?.()
  }
}

const guideTitlesOf = (database) => {
  const titles = new Map()
  for (const {epg_id: epgId, title} of rowsOf(database,
    'SELECT epg_id, title FROM programs WHERE title IS NOT NULL')) {
    const key = String(epgId)
    if (!titles.has(key)) titles.set(key, new Set())
    titles.get(key).add(String(title).trim().toLowerCase())
  }
  return titles
}

const guideShowsOf = (database) => {
  const shows = new Map()
  for (const {epg_id: epgId, title} of rowsOf(database,
    'SELECT epg_id, TRIM(title) AS title, COUNT(*) AS airings FROM programs ' +
    'WHERE title IS NOT NULL GROUP BY epg_id, TRIM(title) ORDER BY airings DESC, title')) {
    const key = String(epgId)
    if (!shows.has(key)) shows.set(key, [])
    shows.get(key).push(title)
  }
  return shows
}

const dataStoreOf = (rows) => {
  const byName = Object.fromEntries(rows.filter((row) => KEPT_DATA_STORE.includes(row.name))
    .map((row) => [row.name, parseJson(row.value)]))
  return {
    localSettings: keep(byName.LOCAL_SETTINGS, KEPT_LOCAL_SETTINGS),
    lastWatched: (Array.isArray(byName.LAST_WATCHED) ? byName.LAST_WATCHED : [])
      .filter((entry) => entry?.type === 'CHANNEL')
      .map((entry) => ({id: String(entry.id), title: String(entry.title || '')})),
  }
}

const readValues = (sql, start) => {
  const values = []
  let at = start
  while (at < sql.length) {
    while (sql[at] === ' ' || sql[at] === ',') at++
    if (sql[at] === ')') return {values, end: at + 1}
    if (sql[at] === '"' || sql[at] === "'") {
      const quote = sql[at]
      let text = ''
      at++
      while (at < sql.length) {
        if (sql[at] === quote && sql[at + 1] === quote) {
          text += quote
          at += 2
        } else if (sql[at] === quote) {
          at++
          break
        } else {
          text += sql[at++]
        }
      }
      values.push(text)
    } else {
      const end = sql.slice(at).search(/[,)]/)
      const bare = sql.slice(at, end === -1 ? sql.length : at + end).trim()
      values.push(bare === 'NULL' ? null : Number.isNaN(Number(bare)) ? bare : Number(bare))
      at = end === -1 ? sql.length : at + end
    }
  }
  return {values, end: at}
}

const keep = (object, keys) => Object.fromEntries(keys
  .filter((key) => object && object[key] !== undefined)
  .map((key) => [key, object[key]]))

const parseJson = (text) => {
  try {
    return JSON.parse(text)
  } catch {
    return null
  }
}
