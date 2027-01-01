export const olderBoxWords = ({hasFiles = false, isPhoenix = false, hadSetting = false} = {}) => ({
  title: 'Freetvbox can’t go on this box yet',
  untouched: 'Nothing was changed.',
  risk: CLOSED_LATER,
  ...(isPhoenix ? phoenixWords : olderWords)(hasFiles ? ` ${FILES_LEFT}` : ''),
  ...(hadSetting && {reason: WITHOUT_SETTING}),
})

const WITHOUT_SETTING = 'This box started without a memory setting that Freetvbox needs (MEMCONFIG).'

const olderWords = (filesLeft) => ({
  reason: 'It’s one of a few older boxes that can’t start Freetvbox.',
  recommended: 'We recommend going back to Fetch',
  until: `Until you go back to Fetch, the TV shows only the Service\u00a0Mode screen.${filesLeft}`,
  choices: [`Until you do, the TV shows only the Service\u00a0Mode screen.${filesLeft}`],
})

const phoenixWords = (filesLeft) => ({
  reason: WITHOUT_SETTING,
  recommended: 'Go back to PhoenixDVR or to Fetch',
  until: `Leave the PhoenixDVR USB stick out of the box.${filesLeft}`,
  choices: ['For PhoenixDVR, switch the box off, put its USB stick back and switch the box on.',
    `For the Fetch software, leave the stick out and click Go\u00a0back\u00a0to\u00a0Fetch.${filesLeft}`],
})

export const CLOSED_LATER = 'A future update from Fetch may close Service\u00a0Mode. If that happens, you won’t ' +
  'be able to install Freetvbox later.'

const FILES_LEFT = 'An earlier install left files on the box, and going back removes them.'

export const FILES_STAY = 'Some Freetvbox files couldn’t be removed, so they stay on the hard drive. ' +
  'Any Fetch recordings among them are kept, but the Fetch software doesn’t show them.'

export const LEAVE_IT_ON = 'Leave the box on for 5 minutes. If the TV then still shows the Service Mode screen, ' +
  'run this command again.'

export const STILL_IN_SERVICE_MODE = 'If the TV still shows the Service Mode screen after 5 ' +
  'minutes, switch the box off and on at the wall.'
