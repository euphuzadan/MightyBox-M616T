export const phoneUses = ({isWithoutTv}) => isWithoutTv
  ? 'to add radio and TV streams or use your phone as a remote'
  : 'to record, browse the guide or use your phone as a remote'

export const tvStep = ({remoteLearnt, welcomeWaits}) => {
  if (remoteLearnt === false) return 'Pick up the remote and follow the steps on the screen.'
  return welcomeWaits
    ? 'Pick up the remote and press OK to watch the welcome video, or Back to skip it.'
    : 'Pick up the remote. The arrows and OK work the menu.'
}

export const PACKAGES_NOT_UPDATED = 'The recorder packages on the box were not updated, because ' +
  'no download server answered. The packages that were already on the box stay in use. To update ' +
  'them, do the repair again when the internet works.'

export const packagesNotice = (alpine) => alpine?.isUpdated === false ? PACKAGES_NOT_UPDATED : ''
