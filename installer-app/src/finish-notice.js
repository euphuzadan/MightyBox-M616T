import {NO_SIGNAL} from '../../installer/src/no-signal-words.js'

export const finishNotice = ({action, reply}) => {
  const words = WORDS[action]
  if (!words || reply?.cancelled) return null
  const {name, stopped = `The ${name} stopped`, done, doneText} = words
  if (reply.error) return {title: stopped, body: 'Open the installer to see what to do.'}
  const isDone = !reply.result?.outcome || DONE_OUTCOMES.includes(reply.result.outcome)
  return isDone ? {title: done, body: doneText}
    : {title: `The ${name} needs you`, body: 'Open the installer to see what to do.'}
}

export const stopNotice = (event) => event.type === 'prompt' && ['ssh-stop', NO_SIGNAL].includes(event.kind)
  ? {title: event.page.title, body: 'Open the installer to see what to do.'} : null

const DONE_OUTCOMES = ['fetch', 'service-mode']

const UNINSTALL = {name: 'uninstall', done: 'Freetvbox is uninstalled',
  doneText: 'Open the installer to see what is where.'}

const AS_BEFORE = 'Your recordings, channels and settings are as they were.'

const DRIVE = {name: 'hard drive set-up', done: 'The hard drive is ready',
  doneText: 'Open the installer to go on.'}

const WORDS = {
  update: {name: 'update', done: 'Freetvbox is updated', doneText: AS_BEFORE},
  repair: {name: 'repair', done: 'Freetvbox is repaired', doneText: AS_BEFORE},
  install: {name: 'install', done: 'Freetvbox is ready', doneText: 'Pick up the remote and look at the TV.'},
  uninstall: UNINSTALL,
  finish: UNINSTALL,
  'bring-in': {name: 'transfer', stopped: 'Bringing in your recordings stopped', done: 'Your recordings and settings are in',
    doneText: 'Open the installer to see what came over.'},
  'clear-fetch': {name: 'delete', stopped: 'Deleting the old Fetch recordings stopped',
    done: 'The old Fetch recordings are deleted', doneText: 'Open the installer to see the free space.'},
  drive: DRIVE,
  'erase-drive': {...DRIVE, done: 'The hard drive is erased and ready'},
}
