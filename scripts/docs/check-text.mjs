import { execFileSync } from 'node:child_process'
import { readdirSync, readFileSync } from 'node:fs'
import { extname, join } from 'node:path'
import { pathToFileURL } from 'node:url'

const TEXT_FILES = new Set(['.txt', '.md', '.json', '.xml'])
const SEARCH_INDEX = /localSearchIndex.*\.js$/
const SHORTEST_RUN = 12
const COMPARED_LENGTH = 24
const ADDRESS_OR_CODE = /[/\\.@_<>=]|--/
const WORD_JOINS = /[a-z?*#…\d][A-Z]|[A-Za-z]\d|\d[A-Za-z]/g

export const findJoinedWords = (text) => text.split(/\s+/)
  .filter((word) => word.length >= 20 && !ADDRESS_OR_CODE.test(word))
  .filter((word) => (word.match(WORD_JOINS) ?? []).length >= 3)

export const drawingLabels = (html) => [...html.matchAll(/<svg\b[\s\S]*?<\/svg>/g)]
  .map(([svg]) => [...svg.matchAll(/<text\b[^>]*>([\s\S]*?)<\/text>/g)]
    .map(([, label]) => textBetweenTags(label)).join(''))
  .map(withoutSpaces)
  .filter((labels) => labels.length >= SHORTEST_RUN)

export const findLabels = ({ text, labels }) => {
  const joined = withoutSpaces(text)
  return labels.filter((run) => joined.includes(run.slice(0, COMPARED_LENGTH))
    || joined.includes(run.slice(-COMPARED_LENGTH)))
}

const main = ([dist, pdf]) => {
  if (!dist || !pdf) throw new Error('Use: check-text.mjs <dist-folder> <guide.pdf>')
  const files = readdirSync(dist, { recursive: true }).map((name) => join(dist, name))
  const labels = [...new Set(files.filter((name) => extname(name) === '.html')
    .flatMap((name) => drawingLabels(readFileSync(name, 'utf8'))))]
  const guide = execFileSync('pdftotext', [pdf, '-'], { encoding: 'utf8', maxBuffer: 1e9 })
  const texts = [
    { name: pdf, text: guide },
    ...files.filter((name) => TEXT_FILES.has(extname(name)) || SEARCH_INDEX.test(name))
      .map((name) => ({ name, text: readFileSync(name, 'utf8') }))
  ]
  const problems = [
    ...texts.flatMap(({ name, text }) => findLabels({ text, labels }).map((run) => `${name}: ${run}`)),
    ...findJoinedWords(guide).map((word) => `${pdf}: ${word}`)
  ]
  problems.forEach((problem) => console.error(`Labels of a drawing in the text: ${problem}`))
  if (problems.length) process.exit(1)
  console.log(`No labels of drawings in ${texts.length} text versions (${labels.length} drawings with labels).`)
}

const textBetweenTags = (html) => [...`>${html}<`.matchAll(/>([^<>]*)</g)]
  .map(([, text]) => text).join('')

const withoutSpaces = (text) => text.replace(/\s+/g, '').toLowerCase()

if (import.meta.url === pathToFileURL(process.argv[1] ?? '').href) main(process.argv.slice(2))
