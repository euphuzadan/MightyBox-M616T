export const OWNERSHIP_TITLE = 'Is this box yours to change?'

export const REPAIR_LABEL = 'Freetvbox is already on my box'
export const UNINSTALL_LABEL = 'Uninstall'

export const OWNERSHIP_BOX_LINE = 'The box is yours: you bought it, or your internet provider ' +
  'let you keep it. Boxes on hire, or with instalments still owing, belong to the provider ' +
  'until paid off.'

export const OWNERSHIP_SUBSCRIPTION_LINE = 'Your Fetch account is closed, not just paused or ' +
  'suspended. While an account is open, Fetch’s terms limit changes to the box software.'

const FETCH_STAYS = 'Freetvbox runs instead of the Fetch software, which stays on the box.'
const BACK_TO_FETCH_START = `${FETCH_STAYS} To go back to Fetch at any time,`

export const OWNERSHIP_FETCH_LINE = `${FETCH_STAYS} You can go back to Fetch at any time.`

export const appBackToFetchParts = {
  before: `${BACK_TO_FETCH_START} open this installer, click`,
  start: REPAIR_LABEL,
  between: ', then',
  uninstall: UNINSTALL_LABEL,
  after: '.'
}

export const cliBackToFetchLine = `${BACK_TO_FETCH_START} run: freetvbox uninstall <address>`

export const cliOwnershipLines = [OWNERSHIP_BOX_LINE, OWNERSHIP_SUBSCRIPTION_LINE,
  cliBackToFetchLine]

export const OWNERSHIP_TICK = 'This box is mine to change, and my Fetch account is closed.'

export const OWNERSHIP_LINK_LABEL = 'How to check'

export const showOwnership = ({ui}) => {
  ui.title(OWNERSHIP_TITLE)
  for (const line of cliOwnershipLines) ui.info(line)
  ui.line()
}
