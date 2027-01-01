export const NO_REPLY = 'No reply from the box'

const OFF_AND_ON = 'off and on at the wall, wait 2 minutes, then'

export const noReplyWords = ({hasTriedAgain = false} = {}) => hasTriedAgain
  ? `The box still didn’t answer. Switch it ${OFF_AND_ON} click Search again.`
  : 'The box is on your network but didn’t answer in time. Click Try again. If it still doesn’t ' +
    `answer, switch the box ${OFF_AND_ON} click Search again.`

export const noReplyLine = (host) => `The box at ${host} didn’t answer in time. Run this command again. If it ` +
  `still doesn’t answer, switch the box ${OFF_AND_ON} run it again.`

export const noReplyInUninstall = (host) => `The box at ${host} didn’t answer in time. Press Enter to look again. If ` +
  `it still doesn’t answer, switch the box ${OFF_AND_ON} press Enter.`

export const hasNoReply = (error) => ['timeout', 'closed', 'connect'].includes(error?.code)
