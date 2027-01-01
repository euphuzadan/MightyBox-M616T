export const REPORT_LIMIT = 60000

export const reportText = ({report, limit = REPORT_LIMIT}) => {
  const room = limit - inCodeBlock('').length
  const texts = CUTS.map((cut) => JSON.stringify(shortened({value: report, ...cut}), null, 2))
  return texts.find((text) => text.length <= room) ??
    `${JSON.stringify(factsFirst(shortened({value: report, ...CUTS.at(-1)})), null, 2)
      .slice(0, room - CUT_MARK.length)}${CUT_MARK}`
}

const CUT_MARK = '\n… The report was too long and was cut here …'

const factsFirst = (report) => {
  const {details, ...rest} = report
  const isFact = ([name]) => NEVER_CUT.includes(name)
  const entries = [...Object.entries(rest), ...Object.entries(details ?? {}).filter(isFact)]
  return Object.fromEntries([...entries.filter(isFact), ...entries.filter((entry) => !isFact(entry)),
    ...(details ? [['details', Object.fromEntries(Object.entries(details).filter((entry) => !isFact(entry)))]] : [])])
}

export const wholeReport = (report) => JSON.stringify(report, null, 2)

export const inCodeBlock = (text) => `\`\`\`json\n${text}\n\`\`\`\n`

const NEVER_CUT = ['bootSettings', 'startFacts', 'beforeRestart', 'libraryFacts', 'lastRecordingLines']
const CUT_LAST = [...NEVER_CUT, 'lastPictureInPictureLines', 'videoLibraryErrorLines']
const CUTS = [
  ...[Infinity, 100, 70, 50, 35, 25].map((lines) => ({lines, whole: CUT_LAST})),
  ...[25, 15, 8].map((lines) => ({lines, whole: NEVER_CUT})),
]

const shortened = ({value, lines, whole}) => {
  if (typeof value === 'string') return withoutMiddle({all: value.split('\n'), lines}).join('\n')
  if (Array.isArray(value)) {
    return value.every((entry) => typeof entry === 'string') ? withoutMiddle({all: value, lines}) : value
  }
  if (!value || typeof value !== 'object') return value
  return Object.fromEntries(Object.entries(value)
    .map(([name, entry]) =>
      [name, whole.includes(name) ? entry : shortened({value: entry, lines, whole})]))
}

const withoutMiddle = ({all, lines}) => {
  if (all.length <= lines) return all
  const first = Math.floor(lines / 3)
  const last = lines - first
  return [...all.slice(0, first), `… ${all.length - lines} lines were cut here …`, ...all.slice(-last)]
}
