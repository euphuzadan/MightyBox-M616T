export const DRIVE_GUIDE = 'https://github.com/euphuzadan/MightyBox-M616T/blob/main/docs/hard-drive.md'
export const ERASE_WORD = 'erase'
export const ERASE_ANYWAY_WORD = 'erase anyway'

export const eraseWordFor = (drive) =>
  isDoubtful(drive) ? ERASE_ANYWAY_WORD : ERASE_WORD

export const isDoubtful = (drive) => drive.hasFetchTrace || isUnknown(drive)

export const isEraseAgreed = ({drive, typed}) =>
  typeof typed === 'string' && typed.trim().toLowerCase() === eraseWordFor(drive)

export const dataLine = (drive) => {
  if (drive.isCut) return 'An earlier erase of this drive didn\'t finish.'
  if (isUnknown(drive)) return 'There\'s something on it in a format that isn\'t known.'
  const format = `It's formatted for ${formatNames(drive.kinds)}`
  return drive.hasFetchTrace
    ? `${format}, but it looks like it was in a Fetch box before that.`
    : `${format}.`
}

export const eraseAdvice = (drive) => {
  if (drive.isCut && !drive.hasFetchTrace) return CHECK_NAME
  return isDoubtful(drive)
    ? `${CHECK_NAME} If you might want old recordings from it, don't erase it. Read the guide first.`
    : `${CHECK_NAME} If you want anything on it, take the drive out and copy it to a computer first.`
}

const CHECK_NAME = 'Check that the name and size match the drive in the box.'

export const eraseWarning = (drive) => {
  if (drive.hasFetchTrace) return `Old TV recordings may still be on this drive. ${GONE_FOR_GOOD}`
  if (drive.isCut) return `Some or all of its old files are already gone. ${GONE_FOR_GOOD}`
  if (!isUnknown(drive)) return `Everything on this drive will be deleted. ${NO_UNDO}`
  return 'If this is the drive that came with the box, stop here: your recordings may still be ' +
    `on it. ${GONE_FOR_GOOD}`
}

const NO_UNDO = 'You can\'t undo this.'
const GONE_FOR_GOOD = 'Erasing deletes everything for good.'

const isUnknown = ({kinds, isCut}) => !kinds.length && !isCut

const formatNames = (kinds) => {
  const names = kinds.filter((kind) => kind !== 'computer').map((kind) => FORMAT_NAMES[kind])
  return names.length ? names.join(' and ') : FORMAT_NAMES.computer
}

const FORMAT_NAMES = {windows: 'Windows', mac: 'a Mac', linux: 'Linux or a network drive',
  computer: 'a computer'}

export const KINDS = Object.keys(FORMAT_NAMES)

export const driveName = ({model, sectors}) => [model, sizeName(sectors)].filter(Boolean).join(', ')

const sizeName = (sectors) => {
  const gigabytes = Math.round(Number(sectors) * 512 / 1e9)
  return gigabytes < 1000 ? `${gigabytes} GB` : `${Number((gigabytes / 1000).toFixed(1))} TB`
}

const RESTART = 'Switch the box off and on at the wall and put it in Service Mode again. Then ' +
  'run install again.'
export const STOPPED_PART_WAY = `The drive isn't ready yet. ${RESTART}`

const NOT_EMPTY = ['There\'s something on the hard drive that wasn\'t there before.',
  `Nothing was erased. ${RESTART} If you see this message again, wipe the drive on a computer. ` +
  `Guide: ${DRIVE_GUIDE}`]

const KEEP = ['There may be Fetch or Freetvbox recordings on this hard drive, but the box can\'t open it.',
  'You can\'t erase it here. If you want the recordings, start a discussion on GitHub before you ' +
  'try anything else. If you don\'t, format the drive on a computer, then put it back. ' +
  `Guide: ${DRIVE_GUIDE}`]

const GET_HELP = 'Nothing was erased. Start a discussion on GitHub.'

export const PROBLEMS = {
  'no-drive': ['The box has no internal hard drive; Freetvbox needs one for TV recordings.',
    'If you just put a drive in, unplug the box and check that the drive is pushed all the way ' +
    `in. Guide: ${DRIVE_GUIDE}`],
  'only-usb': ['The box has a USB drive but no internal hard drive.',
    'Freetvbox needs a drive inside the box. Take the USB drive out.'],
  'more-drives': ['More than one drive is connected to the box.',
    `Take every USB drive out of the box. ${RESTART}`],
  'unknown-port': ['The hard drive is on a connection the installer doesn\'t recognise.',
    'Start a discussion on GitHub and add this text: '],
  'not-service-mode': ['The box isn\'t in Service Mode, so its hard drive can\'t be set up.',
    'Put the box in Service Mode, then run install again.'],
  'too-small': ['The hard drive is too small.', 'The installer sets up drives from 100 GB to 2 TB.'],
  'too-big': ['The hard drive is too big.', 'The installer sets up drives from 100 GB to 2 TB.'],
  'sector-size': ['The box can\'t use this type of hard drive.',
    'Use a drive with 512-byte sectors (512n or 512e, not 4Kn).'],
  'read-only': ['The hard drive can\'t be written to.', 'Try another drive.'],
  'read-error': ['The hard drive has a read error.', 'The drive may be failing or not pushed all ' +
    'the way in. If there are recordings on it, copy them to a computer while you still can.'],
  'keep-drive': KEEP,
  'has-partition': NOT_EMPTY,
  'not-empty': NOT_EMPTY,
  'other-mark': NOT_EMPTY,
  'other-table': NOT_EMPTY,
  'other-data': NOT_EMPTY,
  mounted: ['The hard drive is in use.', RESTART],
  changed: ['The hard drive isn\'t the same as before.', RESTART],
  'still-running': ['An earlier check or set-up of the hard drive is still running.',
    'Wait 5 minutes, then run install again.'],
  'missing-tool': ['The box is missing a tool for the set-up.', GET_HELP],
  'bad-tool': ['A tool on the box gave a wrong result.', GET_HELP],
  'no-signal': ['The connection to the box stopped before the set-up began.',
    `Nothing was erased. ${RESTART}`],
  'restart-needed': ['The box hasn\'t picked up the changes to the hard drive yet.',
    STOPPED_PART_WAY],
  'write-failed': ['The hard drive didn\'t save what was written to it.', STOPPED_PART_WAY],
  'format-failed': ['The hard drive couldn\'t be formatted.', STOPPED_PART_WAY],
  'no-partition-file': ['The hard drive couldn\'t be formatted.', STOPPED_PART_WAY],
  'test-failed': ['The test file on the hard drive didn\'t work.', STOPPED_PART_WAY],
}

export const UNKNOWN = ['The hard drive check stopped for an unknown reason.', RESTART]
