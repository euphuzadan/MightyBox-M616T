import {HOLD_MUSIC_CREDIT, holdMusicToggleLabel} from './hold-music.js'
import {nameButton} from '../advice.js'
import {isBoxAway, stoppedNote} from './stopped-words.js'
import {planOf} from './run-progress.js'
import {TV_PHASES, usualMinutes} from '../../../installer/src/phases.js'
import {OWNERSHIP_TITLE, OWNERSHIP_BOX_LINE, OWNERSHIP_SUBSCRIPTION_LINE, OWNERSHIP_FETCH_LINE, OWNERSHIP_TICK,
  OWNERSHIP_LINK_LABEL, REPAIR_LABEL, UNINSTALL_LABEL, appBackToFetchParts}
  from '../../../installer/src/ownership.js'
import {DANGER, REMOTE_QUESTION, REMOTES, STAYS_BLACK}
  from '../../../installer/src/service-mode-words.js'
import {addressFromLastTime, DARK_TV, LOOKING, macEnd, NEARBY_BOX} from '../../../installer/src/reach-words.js'
import {FRIENDLY_TIME} from '../../../installer/src/friendly-time.js'
import {isInstallKey, BRING_IN_TITLE, RESTART_NOTE, answersFor, hasSourceToOffer, isFileMissing}
  from '../../../installer/src/source-choice.js'
import {OTHER_DEVICE} from '../../../installer/src/other-device.js'
import {phoneUses, tvStep} from '../../../installer/src/finish-words.js'
import {NO_REPLY, noReplyWords} from '../../../installer/src/no-reply-words.js'
import {FILES_STAY, STILL_IN_SERVICE_MODE, olderBoxWords} from '../../../installer/src/older-box-words.js'
import {READY_WITHOUT_TV} from '../../../installer/src/scan-words.js'
import {NO_SIGNAL} from '../../../installer/src/no-signal-words.js'
import {isBackInPart, readyTitle} from '../../../installer/src/came-back.js'
import {CLEAR_KEEPS, CLEAR_TITLE, CLEAR_WARNING, CLEAR_WORD, bringInFirst, clearSummary, freeLine,
  isClearAgreed} from '../../../installer/src/clear-fetch-words.js'
import {CHOSE_WITHOUT_TV, UNTESTED_WITHOUT_TV, offersTvChoice} from '../../../installer/src/tv-choice.js'
import {cameBackHtml, sourcesHtml, tvChoiceHtml} from './settings-source.js'

export const INSTALL_STEPS = ['Get ready', 'Find the box', 'Confirm', 'Install', 'Done']
export const DRIVE_STEPS = ['Get ready', 'Find the box', 'Set up the drive', 'Confirm', 'Install', 'Done']
export const INSTALLED_STEPS = ['Find the box', 'Choose', 'Run', 'Done']

const RUN_STEPS = {update: 'Update', repair: 'Repair', 'bring-in': 'Bring in', 'clear-fetch': 'Delete', uninstall: 'Uninstall',
  finish: 'Uninstall', follow: 'Uninstall'}

const SCAN_PHASE = 'Find TV channels'

export const renderParts = (state) => {
  const screen = SSH_SCREENS[state.sshStop?.stage] ?? questionScreen(state) ?? SCREENS[state.screen]
  return {
    steps: stepsHtml(state),
    view: keepTogether(screen.view(state)),
    actions: actionsHtml(screen.actions(state)),
    overlay: keepTogether(overlayHtml(state)),
    about: `Freetvbox Installer ${state.version ?? ''}`.trim()
  }
}

const keepTogether = (html) => html
  .replace(/(Service)\s+(Mode)|(port)\s+(22)/g, (words) => words.replace(/\s+/, '\u00a0'))

const overlayHtml = ({prompt, ownershipOpen, ownershipTicked}) => {
  if (['ssh-stop', NO_SIGNAL].includes(prompt?.kind)) return ''
  if (prompt) return promptHtml(prompt)
  return ownershipOpen ? ownershipHtml({ticked: Boolean(ownershipTicked)}) : ''
}

const start = () => `
  <section class="start">
    <h1 class="wordmark" aria-label="Freetvbox"><span class="is-blue">Free</span><span
      class="is-orange">tv</span><span class="is-yellow">box</span></h1>
    <p class="wordmark-sub">Installer</p>
    <p class="lead">Free-to-air TV on your old Fetch box,<br>rebuilt to be quick, simple and
      free.</p>
    <div class="paths">
      ${pathButton({title: 'Install Freetvbox', action: 'begin', main: true,
    detail: 'On a Fetch Mighty that doesn’t have it yet.'})}
      ${pathButton({title: REPAIR_LABEL, action: 'manage',
    detail: 'Update, repair, bring in recordings, free up space, copy a report or uninstall.'})}
    </div>
  </section>`

const pathButton = ({title, detail, action, main = false}) => `<button type="button"
  class="path${main ? ' is-main' : ''}" data-action="${action}">
  <span class="row-text"><span class="row-title">${title}</span>
    <span class="row-detail">${detail}</span></span>${lineIcon('chevron')}</button>`

const beforeYouStart = ({ownershipTicked}) => `
  <section class="get-ready">
    <h1>Before you start</h1>
    <p class="lead">Allow about half an hour. You’re only busy at the start.</p>
    <ul class="prep">
      ${prepTile({icon: 'cable', text: 'Run a network cable from INTERNET on the box to a LAN port on your router. Wi-Fi is off for the install.'})}
      ${prepTile({icon: 'aerial', text: 'If you have a TV aerial, check that its cable is in the RF IN socket on the back of the box.'})}
      ${prepTile({icon: 'tv', text: 'Turn on the TV and choose the input for the box.'})}
    </ul>
    <div class="group-title">
      <h2>${OWNERSHIP_TITLE}</h2>
      <button type="button" class="link is-inline" data-action="open-ownership">${OWNERSHIP_LINK_LABEL}</button>
    </div>
    <ul class="ownership-lines">
      <li>${OWNERSHIP_BOX_LINE}</li>
      <li>${OWNERSHIP_SUBSCRIPTION_LINE}</li>
      <li>${OWNERSHIP_FETCH_LINE}</li>
    </ul>
    ${ownershipTick(Boolean(ownershipTicked))}
    ${tickHint(ownershipTicked)}
  </section>`

const tickHint = (ticked) => `<p class="hint tick-hint${ticked ? ' placeholder" aria-hidden="true' : ''}">Tick this
      line to go on.</p>`

const ownershipTick = (ticked) => `<button type="button" class="choice ownership-tick"
      role="checkbox" aria-checked="${ticked}"
      data-action="toggle-ownership"><span class="tick">${lineIcon('check')}</span>
      <span class="row-text"><span class="row-title">${OWNERSHIP_TICK}</span></span></button>`

const serviceMode = ({remote}) => `
  <section class="service-mode">
    <h1>Put the box in Service Mode</h1>
    <h2 id="remote-question">${REMOTE_QUESTION}</h2>
    <ul class="remotes" role="radiogroup" aria-labelledby="remote-question">
      ${REMOTES.map(({id, title}) => optionRow({id, chosen: remote, title,
    action: 'choose-remote'})).join('')}
    </ul>
    ${remote ? serviceModeSteps(remote) : ''}
  </section>`

const serviceModeSteps = (remote) => `
    <ol class="sequence">
      <li><span class="sequence-body">Switch the box off and on at the wall.</span></li>
      <li><span class="sequence-body">Wait for “Welcome to Fetch” on the TV. You then have 14
        seconds for the keys.</span></li>
      <li><span class="sequence-body">${KEY_WORDS[remote]}
        ${keysHtml(SERVICE_MODE_KEYS[remote])}</span></li>
      <li><span class="sequence-body">The box restarts, and the TV shows the Service Mode screen,
        in Chinese. ${STAYS_BLACK}
        <span class="step-help">${NO_RESTART}</span></span></li>
    </ol>
    <div class="danger-note" role="note">
      ${SERVICE_SCREEN_SVG}
      <div><p class="notice-title">${lineIcon('warning')}<span>${DANGER.title}</span></p>
        <p class="notice-text">${DANGER.text}</p></div>
    </div>`

const NO_RESTART = 'No restart within a few seconds? Switch it off and on and try again. It often takes a few tries.'

const KEY_WORDS = {
  numbers: `Press these keys on the Fetch remote, in this order. The arrows are on the ring around
        OK.`,
  'button-123': `Press these keys in this order. The arrows are on the ring around OK, not on the
        number keys. Cup your hand over the top end of the remote each time you press 123, then
        take it away. That end is where its signal comes out. Go straight on to 6: the numbers
        work
        for\u00a0about\u00a04\u00a0seconds.`
}

const findTheBox = (state) => {
  const {searching, boxes = [], chosen, notice, checking, connecting, reaching, isNearby, flow,
    cleaned, leftoverAddress, platform, isAddressOpen, addressNotice, hiddenNotice,
    isFinding} = state
  const own = boxes.filter(({isOther}) => !isOther)
  const line = isQuietSearch(state) ? ''
    : searchLine({searching, checking, connecting, reaching, isFinding, isNearby})
  const isTyping = !own.length || isAddressOpen || Boolean(addressNotice)
  return `
  <section${searching ? ' aria-busy="true"' : ''}>
    <h1>Find the box</h1>
    ${line && (searching || checking ? busyLine(line)
    : `<div class="searching"><span>${line}</span></div>`)}
    ${notice && !checking ? pageNotice(notice) : ''}
    ${checking ? '' : lockedHtml(boxes.find(({host}) => host === chosen))}
    ${checking || notice ? '' : otherDeviceHtml(boxes.find(({host}) => host === chosen))}
    ${cleaned ? noticeHtml({kind: 'good', text: CLEANED_TEXT}) : ''}
    ${boxes.length ? `<ul class="table" role="radiogroup" aria-label="Boxes">
      ${boxes.map((box) => boxChoice({box, flow, checked: box.host === chosen,
    disabled: checking})).join('')}
    </ul>` : ''}
    ${checking || searching || isAddressOpen ? '' : withoutReplyHtml(boxes.find(({host}) => host === chosen))}
    ${boxes.filter(({kind}) => kind === 'installed').length > 1 ? `<p class="hint">Which one is
      which? On each TV, Settings › Network shows its IP address.</p>` : ''}
    ${isTyping ? addressPanel(state) : openAddress(checking)}
    ${isTyping && flow !== 'manage' ? hiddenBoxPanel(state) : ''}
    ${isTyping && !own.length && !searching && !addressNotice && !hiddenNotice && !isNearby &&
    flow !== 'manage' ? noBoxHelp({platform, checking}) : ''}
    ${leftoverAddress ? leftoverHtml({address: leftoverAddress, platform}) : ''}
  </section>`
}

const lockedHtml = (box) => {
  if (box?.kind !== 'locked') return ''
  const {installedFrom, isUninstallKnown} = box
  const computer = installedFrom ? `${installedFrom}, the computer` : 'the computer'
  return noticeHtml(isUninstallKnown
    ? {kind: 'error', title: 'The saved password for this box is not on this computer.',
      text: `If the TV shows “Uninstall stopped”, open this installer on ${computer} that ` +
        'installed Freetvbox. Only that computer can finish the uninstall.'}
    : {kind: 'error',
      title: `Freetvbox was installed on this box from ${installedFrom ?? 'another computer'}.`,
      text: 'To update, repair or uninstall it, or to copy a report, open the installer on that ' +
        'computer.'})
}

export const CHECK_BOX_AGAIN = 'Try again'

export const isWithoutReply = (box) => Boolean(box?.isHung) && box.kind === 'service-mode' && !box.unfinished &&
  !box.problem && !box.isOlder

const withoutReplyHtml = (box) => isWithoutReply(box)
  ? warningHtml(noReplyWords(box), 'warning', 'status') : ''

const otherDeviceHtml = (box) => box?.isOther
  ? noticeHtml({kind: 'warning', title: OTHER_DEVICE.warning, text: curlyQuotes(OTHER_DEVICE.advice)})
  : ''

const openAddress = (checking) => `<p class="hint"><button type="button" class="link is-inline"
  data-action="show-address"${checking ? ' disabled' : ''}>My box isn’t in the list</button></p>`

const hiddenBoxPanel = ({checking, reaching, isFinding, hiddenNotice}) => `
    <div class="panel hidden-box" role="group" aria-labelledby="hidden-title">
      <div class="hidden-box-row">
        <div class="hidden-box-text">
          <h2 id="hidden-title">${DARK_TV.title}</h2>
          <p class="hint">${DARK_TV.text}</p>
        </div>
        ${isFinding ? cancelButton(reaching) : ''}
        <button type="button" class="btn" data-action="find-hidden"${
  checking ? ' disabled' : ''}>${isFinding ? 'Searching…' : DARK_TV.button}</button>
      </div>
      ${hiddenNotice && !checking ? `<div class="address-notice">${noticeHtml(hiddenNotice)}</div>` : ''}
    </div>`

const noBoxHelp = ({platform, checking}) => {
  const [title, text] = ['Still can’t connect?', 'Check that the network cable goes from ' +
    'the box to your router, and that this computer is on the same home network.' +
    `${platform === 'darwin' ? ' On a Mac, also check that Freetvbox Installer is on in System ' +
      'Settings › Privacy & Security › Local Network.' : ''}`]
  return `<div class="no-box-help${checking ? ' placeholder" aria-hidden="true' : ''}">${
    noticeHtml({kind: 'plain', title, text})}</div>`
}

const addressPanel = ({flow, address = '', checking, reaching, isFinding, addressNotice: notice}) => {
  const isConnecting = Boolean(reaching) && !isFinding
  const {heading, busy, example, hint} = ADDRESS_WORDS[flow] ?? ADDRESS_WORDS.install
  return `
    <form class="panel where${checking ? ' is-busy' : ''}" data-form="connect">
      <div class="where-text field">
        <label for="address">${checking
    ? `<span class="placeholder" aria-hidden="true">${heading}</span><span>${busy}</span>`
    : heading}</label>
        <div class="address-row">
          <input id="address" name="address" inputmode="decimal" placeholder="${example}"
            autocomplete="off" spellcheck="false" value="${escapeHtml(address)}"
            ${notice && !checking ? 'aria-describedby="address-notice"' : ''}${
  checking ? ` aria-label="${busy}" disabled` : ''}>
          <button type="submit" class="btn primary"${checking ? ' disabled' : ''}>${
  isConnecting ? 'Connecting…' : 'Connect'}</button>
          ${isConnecting ? cancelButton(reaching) : ''}
        </div>
        ${belowAddress({notice, hint, checking})}
      </div>
      ${flow === 'manage' ? '' : SERVICE_SCREEN_SVG}
    </form>`
}

const belowAddress = ({notice, hint, checking}) => {
  const isHidden = checking ? ' placeholder" aria-hidden="true' : ''
  return notice
    ? `<div class="address-notice${isHidden}" id="address-notice">${noticeHtml(notice)}</div>`
    : `<p class="hint${isHidden}">${hint}</p>`
}

const cancelButton = (reaching) => `<button type="button" class="btn quiet is-cancel"
  data-action="cancel-connect"${reaching === 'cancelling' ? ' disabled' : ''}>${
  reaching === 'cancelling' ? 'Cancelling…' : 'Cancel'}</button>`

const findPrimary = ({boxes, chosen, searching, checking, isAddressOpen}) => {
  if (isAddressOpen || boxes.length <= (checking ? 1 : 0)) return null
  if (boxes.every(({kind}) => kind === 'locked')) return QUIT
  const isAgain = isWithoutReply(boxes.find(({host}) => host === chosen))
  return {label: isAgain ? CHECK_BOX_AGAIN : 'Continue', action: 'continue',
    disabled: !isConnected({boxes, chosen}) || searching || checking}
}

const isConnected = ({boxes = [], chosen}) => {
  const box = boxes.find(({host}) => host === chosen)
  return Boolean(box) && !box.problem && box.kind !== 'locked'
}

const ADDRESS_WORDS = {
  install: {heading: 'Type the IP address shown on the TV', busy: 'IP address from the TV',
    example: '10.x.x.x',
    hint: 'It’s next to IP, at the top right of the Service Mode screen.'},
  manage: {heading: 'Type the IP address of the box', busy: 'IP address of the box', example: '192.168.x.x',
    hint: 'On the TV, choose Settings › Network.'}
}

const CLEANED_TEXT = 'A box you uninstalled earlier runs the Fetch software again. Its saved ' +
  'password is deleted from this computer.'

const leftoverHtml = ({address, platform}) => {
  const {message, advice} = addressFromLastTime({address, platform})
  return noticeHtml({kind: 'plain', title: message, text: advice})
}

export const isQuietSearch = ({flow, boxes = [], checking, isNearby}) =>
  flow !== 'manage' && boxes.every(({isOther}) => isOther) && !checking && !isNearby

export const searchLine = ({searching, checking, connecting, reaching, isFinding, isNearby}) => {
  if (reaching === 'cancelling') return isFinding ? 'Stopping the search…' : 'Stopping the connection…'
  if (isFinding) return connecting ?? LOOKING
  if (reaching) return connecting ?? 'Connecting to the box…'
  if (checking) return connecting ?? 'Checking the box…'
  if (searching) return 'Searching this network…'
  return isNearby ? NEARBY_BOX.message : ''
}

const emptyDrive = ({box, drive, driveTicked}) => `
  <section class="empty-drive">
    <h1>${drive.isUnfinished ? 'Finish setting up the hard drive' : 'Set up the empty hard drive'}</h1>
    <div class="facts">
      <p class="facts-box">${escapeHtml(drive.name)}</p>
      <p class="facts-detail">${drive.isUnfinished
    ? 'An earlier set-up of this drive didn’t finish.' : 'The drive is empty.'} It’s in the box at
        ${withExactText(`\`${box.host}\``)}.</p>
    </div>
    ${warningHtml('This feature is currently untested.')}
    ${drive.isBig ? warningHtml(BIG_DRIVE) : ''}
    <div class="panel">
      <h2>Have an AI assistant beside you</h2>
      <p>Use a current AI model. Give it the guide and each message you see here, and let it help
        you judge each step. Stop if something doesn’t match.</p>
      <p><button type="button" class="link is-inline" data-action="open-drive-guide">Open the
        hard drive guide</button></p>
    </div>
    <button type="button" class="choice ownership-tick" role="checkbox"
      aria-checked="${Boolean(driveTicked)}" data-action="toggle-drive">
      <span class="tick">${lineIcon('check')}</span>
      <span class="row-text"><span class="row-title">There’s nothing on this drive that I want to
        keep</span></span></button>
    ${tickHint(driveTicked)}
  </section>`

const usedDrive = ({box, drive, typed = ''}) => `
  <section class="empty-drive">
    <h1>${drive.erase.isCut ? 'Finish erasing this hard drive?' : 'Erase this hard drive?'}</h1>
    <div class="facts">
      <p class="facts-box">${escapeHtml(drive.name)}</p>
      <p class="facts-detail">${curly(drive.erase.contents)} It’s in the box at
        ${withExactText(`\`${box.host}\``)}.</p>
      ${drive.isBig ? `<p class="facts-detail">${BIG_DRIVE}</p>` : ''}
    </div>
    ${warningHtml(`<strong>${curly(drive.erase.warning)}</strong>`, drive.erase.isDoubtful ? 'error' : 'warning')}
    <div class="panel">
      <h2>Before you erase</h2>
      <p>${curly(drive.erase.advice)}</p>
      <p>Erasing a drive here is currently untested. <button type="button" class="link is-inline"
        data-action="open-drive-guide">Open the hard drive guide</button></p>
    </div>
    <form class="field" data-form="erase">
      <label for="erase-word">Type ${withExactText(`\`${drive.erase.word}\``)} to confirm</label>
      <input id="erase-word" name="typed" autocomplete="off" autocapitalize="off" spellcheck="false"
        value="${escapeHtml(typed)}">
    </form>
  </section>`

const curlyQuotes = (text) => text.replaceAll('\'', '’')

const curly = (text) => escapeHtml(curlyQuotes(text))

const BIG_DRIVE = `This drive is bigger than 1 TB. Some owners couldn’t get a 2 TB
      drive to work with the Fetch software.`

export const isWordTyped = ({drive, typed}) =>
  typed?.trim().toLowerCase() === drive.erase.word

export const isDriveRun = (action) => ['drive', 'erase-drive'].includes(action)

const confirm = ({box, facts, sources, source, answers = {}, notice, goingBack, withoutTv = false}) => `
  <section class="confirm">
    <h1>Install Freetvbox on this box?</h1>
    ${notice?.kind === 'good' ? pageNotice(notice) : ''}
    <div class="facts">
      <p class="facts-box">${escapeHtml(facts.model)} at
        ${withExactText(`\`${box.host}\``)}</p>
      <p class="facts-detail">${factsLine(facts)}</p>
      ${facts.canGoBack && !notice?.mustStayOn ? wayBack(goingBack) : ''}
    </div>
    ${notice && notice.kind !== 'good' && !notice.isAboutFile ? pageNotice(notice) : ''}
    ${facts.trial ? warningHtml(withoutTv ? UNTESTED_WITHOUT_TV : TRIAL_RULE) : ''}
    ${facts.phoenixNotice ? warningHtml(escapeHtml(facts.phoenixNotice)) : ''}
    ${offersTvChoice(sources) ? tvChoiceHtml({withoutTv, isOff: Boolean(goingBack)}) : ''}
    ${sourcesHtml({sources, source, answers, withoutTv, isOff: Boolean(goingBack)})}
    ${facts.canGoBack ? '' : `<p class="file-offer">${FINISH_FIRST}</p>`}
    ${notice?.isAboutFile ? pageNotice(notice) : ''}
  </section>`

const TRIAL_RULE = `Freetvbox is not tested on this factory version.
      The first start is a trial. If Freetvbox does not start, record and play TV, the box goes back to
      Service Mode, with the Fetch software and your recordings still on it.`

const wayBack = (goingBack) => `<p class="way-back">${goingBack ? BUSY_BAR : 'Changed your mind?'}
      ${linkButton({action: 'go-back-to-fetch', isOff: Boolean(goingBack),
    label: goingBack ? goingBackText(goingBack) : GO_BACK_BUTTON})}</p>`

const FINISH_FIRST = 'To go back to Fetch, finish the install first, then choose Uninstall.'

const factsLine = (facts) => [
  facts.tested ? '' : `Factory version ${escapeHtml(facts.factoryVersion)} (not tested)`,
  `${escapeHtml(facts.freeGb)} GB free on the hard drive`
].filter(Boolean).map((part) => `<span class="no-wrap">${part}</span>`).join(' · ')

const ownershipHtml = ({ticked}) => {
  const {before, start, between, uninstall, after} = appBackToFetchParts
  return `
  <div class="tint"></div>
  <div class="modal is-ownership" role="dialog" aria-modal="true" aria-labelledby="ownership-title">
    <h2 id="ownership-title">${OWNERSHIP_TITLE}</h2>
    <ul class="ownership-lines">
      <li>${OWNERSHIP_BOX_LINE}</li>
      <li>${OWNERSHIP_SUBSCRIPTION_LINE}</li>
      <li>${before} <strong>${escapeHtml(start)}</strong>${between}
        <strong>${escapeHtml(uninstall)}</strong>${after}</li>
    </ul>
    ${ownershipTick(ticked)}
    <p class="ownership-link"><button type="button" class="link" data-action="open-ownership">${
  OWNERSHIP_LINK_LABEL}</button></p>
    <div class="modal-actions">
      <button type="button" class="btn primary" data-action="confirm-install"${ticked ? ''
    : ' disabled'}>Install</button>
      <button type="button" class="btn quiet" data-action="cancel-install">Cancel</button>
    </div>
  </div>`
}

export const keepDatesTogether = (text) => escapeHtml(text)
  .replace(FRIENDLY_TIME, '<span class="no-wrap">$&</span>')

const progress = ({phases, failed, action, musicAudible, showSteps, isSlow, trial, lastRun, drive, box, skipsTv}) => {
  const music = {audible: Boolean(musicAudible)}
  const current = phases.findIndex(({status}) => ['running', 'failed'].includes(status))
  const buttons = failed ? labelsOf(stoppedActions({action, phases, trial})) : []
  const rows = phases.map((phase, index) => ({...phase, index, status: statusOf({phase, index, skipsTv}),
    advice: nameButton({text: phase.advice, buttons})}))
  const rowHtml = (phase) => phaseRow({...phase, isLive: !failed,
    music: action === 'install' && phase.title === SCAN_PHASE ? music : null})
  return `
  <section>
    <h1>${progressTitle({failed, action, box})}</h1>
    ${failed ? '' : overallHtml({phases, action, current, skipsTv})}
    ${isSlow && !failed ? slowHtml({action, index: current}) : ''}
    ${failed || isSlow ? '' : INSTALLS.includes(action) ? leaveHtml(current) : STAY_ON}
    ${phases.length ? '' : busyLine('Connecting to the box…')}
    ${showSteps ? `<ol class="phases">${rows.map(rowHtml).join('')}</ol>`
    : `<ol class="phases">${failed ? stepsDone(rows) : ''}${rows.filter(({index}) => index === current)
      .map(rowHtml).join('')}${failed ? '' : nextStep(rows.slice(current + 1).find(({status}) => status !== 'skipped'))}</ol>`}
    ${failed ? `<p class="stopped-note">${stoppedNote({action, trial, level: levelOf(lastRun),
    isUnfinished: drive?.isUnfinished,
    index: Math.max(current, 0), title: phases[current]?.title})}</p>` : ''}
    ${phases.length ? `<p class="hint step-links"><button type="button" class="link is-inline"
      data-action="toggle-steps">${showSteps ? 'Show less' : 'Show every step'}</button>${failed
  ? `<button type="button" class="link is-inline" data-action="copy-details">Copy the details for a
      bug report</button>` : ''}</p>` : ''}
  </section>`
}

const statusOf = ({phase: {status}, index, skipsTv}) => skipsTv && status === 'waiting' &&
  TV_PHASES.includes(index) ? 'skipped' : status

const levelOf = ({level, keep} = {}) => level ?? {true: 'a', false: 'b'}[keep] ?? null

const labelsOf = ({primary, quiet}) => [primary, ...[quiet].flat()].map(({label}) => label)

const overallHtml = ({phases, action, current, skipsTv}) => `
    <div class="overall">
      <span data-live="time">${usualWords(planOf(action, {skipsTv}))}</span>
      <span class="number">${phases.length ? `Step ${Math.max(current, 0) + 1} of ${phases.length}` : ''}</span>
    </div>
    <div class="progress is-overall"><span data-live="bar"></span></div>`

const usualWords = (plan) => plan?.usual ?? (plan
  ? `Usually about ${usualMinutes(plan.seconds)} minutes` : 'Usually a few minutes')

const leaveHtml = (current) => current < FIRST_STEP_ALONE
  ? `<p class="notice is-leave">Stay nearby for the first few minutes, until the box is back from
      its first restart. Leave the remote alone.</p>`
  : `<div class="notice is-leave is-good"><p class="notice-title">You can leave it now.</p>
      <p class="notice-text">Keep the box and this computer on, the lid open and this window open.
      You’ll get a message here when it’s done. Until then, leave the remote alone.</p></div>`

const STAY_ON = '<p class="notice is-leave">Leave the box switched on.</p>'

const FIRST_STEP_ALONE = 3

const slowHtml = ({action, index}) => warningHtml(`This is taking longer than usual. ${
  INSTALLS.includes(action) ? SLOW_WORDS[index] : 'Leave the box on.'}`)

const SLOW_WORDS = [
  'Check the network cable at both ends.',
  'Check the network cable at both ends.',
  'Leave the box on: the installer looks for it for 6 minutes.',
  'Check that your internet is working.',
  'Check that the aerial cable is in the RF IN socket on the back of the box.',
  'Leave the box on.',
  'Leave the box on. A lot of recordings can take a while.',
  'Switch the box off and on at the wall, once.'
]

const stepsDone = (rows) => {
  const count = rows.filter(({status}) => status === 'done').length
  if (!count) return ''
  return `<li class="phase is-done"><div class="phase-main"><span class="phase-icon">${
    lineIcon('check')}</span><span class="phase-title">${countWords(count, 'step')} done</span></div></li>`
}

const nextStep = (phase) => phase ? `<li class="phase is-waiting"><div class="phase-main">
    <span class="phase-icon"></span><span class="phase-title">Next: ${phase.title}</span></div></li>` : ''

const UNINSTALLS = ['uninstall', 'finish', 'follow']
const INSTALLS = ['install', 'update', 'repair']

const WAITING_PHASES = ['Uninstall Freetvbox', 'Start the Fetch software']

const isWaiting = ({action, phases}) => UNINSTALLS.includes(action) &&
  phases.some(({title, status}) => status === 'running' && WAITING_PHASES.includes(title))

const sshRemoved = ({removal: {message, advice}}) => `
  <section>
    <h1>${curly(message.replace(/\.$/, ''))}</h1>
    <p class="lead">${curly(advice)} Don’t press the number keys while the TV shows the Service Mode
      screen.</p>
  </section>`

const progressTitle = ({failed, action: started, box}) => {
  const action = started === 'update' && box?.isAnotherVersion ? 'install' : started
  if (UNINSTALLS.includes(action)) {
    return failed ? 'The uninstall stopped' : 'Uninstalling Freetvbox'
  }
  if (action === 'erase-drive') {
    return failed ? 'The erase stopped' : 'Erasing and setting up the hard drive'
  }
  if (action === 'drive') return failed ? 'The set-up stopped' : 'Setting up the hard drive'
  if (action === 'bring-in') {
    return failed ? 'Bringing in your recordings stopped' : 'Bringing in your recordings and settings'
  }
  if (action === 'clear-fetch') {
    return failed ? 'Deleting the recordings stopped' : 'Deleting the old Fetch recordings'
  }
  if (action === 'update') return failed ? 'The update stopped' : 'Updating Freetvbox'
  if (action === 'repair') return failed ? 'The repair stopped' : 'Repairing Freetvbox'
  return failed ? 'The install stopped' : 'Installing Freetvbox'
}

const done = (state) => {
  const {action, result} = state
  if (UPDATED[action]) return updated(state)
  if (result.isWithoutTv) return doneWithoutTv(state)
  if (!isBackInPart(result.across)) return `
  <section>
    <h1>${readyTitle(result.across)}</h1>
    ${nextSteps(result)}
    ${result.across ? cameBackHtml(result.across)
    : `<p class="done-facts">${countWords(result.channels, 'TV channel')}</p>`}
    ${weakChannelsWarning(result)}
    ${packagesWarning(result)}
    ${autoPicksHint(result)}
  </section>`
  return `
  <section>
    <h1>${readyTitle(result.across)}</h1>
    ${cameBackHtml(result.across)}
    ${weakChannelsWarning(result)}
    ${packagesWarning(result)}
    ${autoPicksHint(result)}
    ${nextSteps(result)}
  </section>`
}

const doneWithoutTv = ({result}) => `
  <section>
    <h1>${READY_WITHOUT_TV}</h1>
    ${withoutTvHtml(result)}
    ${packagesWarning(result)}
    ${nextSteps(result)}
  </section>`

const withoutTvHtml = ({withoutTv = []}) => withoutTv
  .map((line) => noticeHtml({kind: 'plain', ...line})).join('')

const UPDATED = {update: 'Freetvbox is updated', repair: 'Freetvbox is repaired'}

const updated = ({action, result}) => `
  <section>
    <h1>${UPDATED[action]}</h1>
    <p class="lead">Your recordings, channels and settings are as they were.${
  result.welcomeWaits ? ` ${tvStep(result)}` : ''}</p>
    ${withoutTvHtml(result)}
    ${weakChannelsWarning(result)}
    ${packagesWarning(result)}
  </section>`

const nextSteps = (result) => `
    <ul class="next-steps">
      ${nextThing({icon: 'tv', title: 'On the TV', html: tvStep(result)})}
      ${nextThing({icon: 'phone', title: 'On your phone', html: `Open
        ${withExactText(`\`${result.webApp}\``)} ${phoneUses(result)}. Type the
        six-digit code from the TV on that page. Your phone has to be on your home
        Wi-Fi.`})}
      ${nextThing({icon: 'cable', title: 'The network cable', html: result.wifiAddress
    ? 'The box is on Wi-Fi now, so you can unplug the cable.'
    : 'Leave it in, because the box isn’t on Wi-Fi. To change that, choose Settings › Network › ' +
      'Wi-Fi on the TV.'})}
    </ul>`

const nextThing = ({icon, title, html}) => `<li><span class="prep-icon">${lineIcon(icon)}</span>
        <div><h2>${title}</h2> <p>${html}</p></div></li>`

const weakChannelsWarning = ({weakNotice}) => weakNotice
  ? warningHtml(escapeHtml(weakNotice))
  : ''

const packagesWarning = ({packagesNotice}) => packagesNotice
  ? warningHtml(escapeHtml(packagesNotice))
  : ''

const autoPicksHint = ({autoPicks = []}) => autoPicks.length
  ? `<p class="hint">${countWords(autoPicks.length, 'favourite')} matched more than one channel. Click
      Copy the details to see which one Freetvbox uses.</p>` : ''

const countWords = (count, noun) => `${count} ${noun}${count === 1 ? '' : 's'}`

const installed = ({box, boxes, version, chosen, boxFacts: facts, notice, checking: disabled}) => `
  <section>
    <h1>Freetvbox ${escapeHtml(box.version ?? '')} is on this box</h1>
    ${boxCard({box, boxes})}
    ${notice ? pageNotice(notice) : ''}
    ${box.isAnotherVersion && !notice ? noticeHtml(anotherVersionNotice({version})) : ''}
    ${box.isSilent && !notice ? noticeHtml(silentNotice({box, version})) : ''}
    ${box.action === 'newer' && chosen !== 'report' ? warningHtml(`This box has a newer Freetvbox. Download the newest
      installer to ${chosen === 'uninstall' ? 'uninstall' : 'repair'} it.`) : ''}
    <ul class="options" role="radiogroup" aria-label="What to do">
      ${box.action === 'newer' ? '' : optionRow({id: 'keep', chosen, disabled,
    title: keepTitle({box, version}), detail: keepDetail({box, version})})}
      ${canBringIn({box, facts}) ? optionRow({id: 'bring-in', chosen, disabled, title: BRING_IN_TITLE,
    detail: escapeHtml(facts.needsScan ? BRING_IN_NEEDS_SCAN : facts.summary ?? BRING_IN_UNKNOWN)}) : ''}
      ${canClearFetch({box, facts}) ? optionRow({id: 'clear-fetch', chosen, disabled, title: CLEAR_TITLE,
    danger: true, detail: `${clearSummary(facts.fetchFiles)} ${freeLine(facts.fetchFiles)}`}) : ''}
      ${optionRow({id: 'report', chosen, disabled, title: 'Copy a report',
    detail: 'Details of this box, to paste into a question or a bug report. The box doesn’t restart.'})}
      ${optionRow({id: 'uninstall', chosen, disabled, title: UNINSTALL_LABEL, danger: true,
    detail: 'Go back to the Fetch software. Your Fetch recordings stay on the box.'})}
    </ul>
    ${disabled ? busyLine('Connecting to the box…') : ''}
  </section>`

const anotherVersionNotice = ({version}) => ({kind: 'plain', title: ANOTHER_VERSION_TITLE,
  text: `It isn’t a standard release. You can install Freetvbox ${version} over it.`})

const ANOTHER_VERSION_TITLE = 'This box has another version of Freetvbox'

const silentNotice = ({box, version}) => ({kind: 'plain', title: SILENT_TITLE,
  text: box.action === 'newer' ? '' : `Choose ${keepTitle({box, version})} to fix it.`})

const SILENT_TITLE = 'Freetvbox is on this box, but nothing shows on the TV.'

const BRING_IN_UNKNOWN = 'Look for recordings and settings that are still on the hard drive.'

const BRING_IN_NEEDS_SCAN = 'Needs TV channels first.'

const canBringIn = ({box, facts}) => Boolean(facts) && box.action !== 'newer' &&
  (!facts.sources || facts.sources.isFetchUnread || hasSourceToOffer(facts.sources))

const canClearFetch = ({box, facts}) => box.action !== 'newer' && facts?.fetchFiles?.recordings > 0

const keepTitle = ({box, version}) => {
  if (box.isAnotherVersion) return `Install Freetvbox ${version}`
  return box.action === 'repair' ? 'Repair' : `Update to ${version}`
}

const keepDetail = ({box, version}) => box.action === 'repair'
  ? `Install ${version} again over the top. Recordings, channels and settings stay.`
  : `Recordings, channels and settings stay. The box restarts during the ${
    box.isAnotherVersion ? 'install' : 'update'}.`

const bringIn = ({sources, source, answers = {}, notice, checking}) => `
  <section class="confirm bring-in">
    <h1>${BRING_IN_TITLE}</h1>
    ${sourcesHtml({sources, source, answers, isOff: Boolean(checking)})}
    ${deleteOffer({sources, checking})}
    ${notice ? pageNotice(notice) : ''}
    <p class="notice">${RESTART_NOTE}</p>
  </section>`

const deleteOffer = ({sources, checking}) => sources.lastInstall
  ? `<div class="delete-offer"><p>Don’t need the recordings and settings from your last install?</p>
      <button type="button" class="btn is-small"
      data-action="delete-kept"${checking ? ' disabled' : ''}>Delete them…</button></div>
    ${checking ? busyLine('This can take a minute.') : ''}` : ''

const clearFetch = ({box, boxFacts: {fetchFiles: files, sources}, typed = ''}) => `
  <section class="clear-fetch">
    <h1>Delete the old Fetch recordings?</h1>
    <div class="facts">
      <p class="facts-box">${clearSummary(files)}</p>
      <p class="facts-detail">They’re on the box at ${withExactText(`\`${box.host}\``)}.
        ${freeLine(files)}</p>
    </div>
    ${warningHtml(`<strong>${curly(CLEAR_WARNING)}</strong>`)}
    <p>${CLEAR_KEEPS}</p>
    ${bringInFirstHtml(sources ? sources.fetch?.recordings ?? 0 : null)}
    <form class="field" data-form="erase">
      <label for="erase-word">Type ${withExactText(`\`${CLEAR_WORD}\``)} to confirm</label>
      <input id="erase-word" name="typed" autocomplete="off" autocapitalize="off" spellcheck="false"
        value="${escapeHtml(typed)}">
    </form>
  </section>`

const bringInFirstHtml = (waiting) => bringInFirst(waiting)
  ? `<p>${bringInFirst(waiting)} <button type="button" class="link is-inline"
      data-action="bring-in-first">${BRING_IN_TITLE}</button></p>` : ''

const clearFetchDone = ({result: {recordings, freed, free, stays}}) => `
  <section>
    <h1>${recordings ? 'The old Fetch recordings are deleted' : 'No old Fetch recordings are left'}</h1>
    <p class="lead">${recordings ? `You got ${freed} back. ` : ''}The hard drive has ${free} free now.</p>
    ${stays ? `<p>${stays}</p>` : ''}
  </section>`

const bringInDone = ({result}) => `
  <section>
    <h1>Finished</h1>
    ${cameBackHtml(result.across)}
    ${autoPicksHint(result)}
  </section>`

export const reportTitle = ({isReading, error} = {}) => {
  if (isReading) return 'Reading the box'
  return error ? 'The report couldn’t be read' : 'The report is ready'
}

const report = ({box, boxes, report: found, isReportOpen}) => `
  <section class="report">
    <h1>${reportTitle(found)}</h1>
    ${found.text ? readyReport({...found, isOpen: Boolean(isReportOpen)})
    : `${boxCard({box, boxes, isAnswering: !found.error?.isNoReply})}${found.error ? reportStopped(found.error) : busyLine('This can take a minute or two.')}`}
  </section>`

const reportStopped = ({message, advice, isOtherComputer}) => noticeHtml({kind: 'error',
  title: message, text: nameButton({text: advice, buttons: ['Try again']}), hasDetails: !isOtherComputer})

const readyReport = ({text, isShort, saved, isNotSaved, isOpen}) => `
    <p class="lead">Send it with your question. Say what you did and what the TV showed.</p>
    ${isShort ? warningHtml('The hard drive couldn’t be read, so the report is short.') : ''}
    ${noticeHtml({kind: 'good', text: 'The report is copied, so you can paste it now.'})}
    ${factRows(REPORT_ROWS)}
    <div class="page-buttons">
      <button type="button" class="btn is-small" data-action="save-report">Save as a file</button>
      <button type="button" class="btn is-small" data-action="copy-report">Copy again</button>
    </div>
    ${saved || isNotSaved ? `<div class="save-result">${noticeHtml(saveNotice({saved, isNotSaved}))}</div>` : ''}
    <p class="hint"><button type="button" class="link is-inline" data-action="toggle-report"
      aria-expanded="${isOpen}">${isOpen ? 'Hide the report' : 'Show the report'}</button></p>
    ${isOpen ? `<pre class="report-text" tabindex="0" aria-label="The report">${escapeHtml(text)}</pre>` : ''}`

const saveNotice = ({saved, isNotSaved}) => isNotSaved
  ? {kind: 'error', title: 'The file couldn’t be saved.',
    text: 'Click Save as a file again and choose another folder.'}
  : {kind: 'good', text: `Saved as \`${saved.name}\` in ${saved.folder}.`}

const REPORT_ROWS = [
  {title: 'In the report', html: `Freetvbox and Fetch versions, hard drive space, your TV channels
    and signal, your TV model, home network addresses, and the latest log lines, such as starts,
    standby and updates. Your channels show the area you live in.`},
  {title: 'Left out', html: `Passwords, serial numbers, MAC addresses, your Wi-Fi name and the
    titles of your recordings.`},
  {title: 'Where to send', html: `On GitHub, paste it into <button type="button"
    class="link is-inline" data-action="open-discussions">your discussion</button>. In Messenger or
    on Facebook, save it as a file and attach it.`}
]

const uninstallConfirm = ({box, boxes, keep, boxFacts: facts}) => `
  <section>
    <h1>Uninstall Freetvbox?</h1>
    ${boxCard({box, boxes})}
    <h2>Your Freetvbox recordings and settings</h2>
    <ul class="options" role="radiogroup" aria-label="Recordings and settings">
      ${optionRow({id: 'keep-recordings', chosen: keep ? 'keep-recordings' : 'delete-recordings',
    title: 'Keep them', detail: 'They stay on the hard drive of the box, ready for a reinstall.'})}
      ${optionRow({id: 'delete-recordings', chosen: keep ? 'keep-recordings' : 'delete-recordings',
    title: 'Delete them', danger: true, detail: deleteDetail(facts)})}
    </ul>
    <p class="notice">The box restarts, uninstalls Freetvbox, then starts the Fetch software.
      This takes about 5 minutes.${facts?.canFinish === false ? ` If it stops part way, only
      ${installerComputer(facts)} can finish it.` : ''}</p>
  </section>`

const installerComputer = ({installedFrom} = {}) => installedFrom
  ? `<span class="no-wrap">${escapeHtml(installedFrom)}</span>, the computer that installed Freetvbox,`
  : 'the computer that installed Freetvbox'

const deleteDetail = ({recordings, kept} = {}) => {
  const older = kept?.recordings ? `, including ${kept.recordings} from an earlier install`
    : kept?.hasSettings ? ', and the settings from an earlier install' : ''
  return recordings
    ? `Deletes ${countWords(recordings, 'Freetvbox recording')} for good${older}. Fetch recordings stay.`
    : `Deletes them for good${older}. Fetch recordings stay.`
}

const unfinished = ({box, boxes, notice}) => `
  <section>
    <h1>The last uninstall didn’t finish</h1>
    ${boxCard({box, boxes})}
    ${notice ? pageNotice(notice) : ''}
    <p class="lead">Finish it to ${box.level === 'c' ? 'put the box in Service Mode'
    : 'go back to the Fetch software'}. Keep the network cable in the box.</p>
    ${FINISH_EFFECTS[box.level] ? `<p>${FINISH_EFFECTS[box.level]}</p>` : ''}
  </section>`

const FINISH_EFFECTS = {
  a: 'Your Freetvbox recordings and settings stay.',
  b: 'You chose to delete your Freetvbox recordings and settings, so they go for good.',
  c: 'Your Freetvbox recordings and settings stay.'
}

const uninstalled = ({result, folder, platform}) => `
  <section>
    <h1>Freetvbox is uninstalled</h1>
    <p class="lead">${result.outcome === 'service-mode'
    ? 'The box restarts in Service Mode, ready for a new install.'
    : `The box runs the Fetch software again${result.filesStay ? '' : ', with your Fetch recordings'}.`}</p>
    ${factRows([{title: 'On the box', html: boxLine(result)},
    {title: 'On this computer', html: computerLine({result, folder})}])}
    <p class="hint">${platform === 'win32'
    ? 'To delete this installer too, quit it, open Settings, then Apps, and uninstall Freetvbox Installer.'
    : 'To delete this installer too, quit it and drag Freetvbox Installer to the Trash.'}</p>
  </section>`

const boxLine = ({level, filesStay, outcome}) => {
  if (filesStay) return FILES_STAY
  if (!level) return null
  const isSeen = filesStay === false || outcome === 'service-mode'
  if (level === 'b') {
    return isSeen ? 'Your Freetvbox recordings and settings are deleted.'
      : 'You chose to delete your Freetvbox recordings and settings. The box deletes them as it ' +
        'uninstalls.'
  }
  return isSeen
    ? `Your Freetvbox recordings and settings are kept on the hard drive. To get them back,
      install Freetvbox again.`
    : `You chose to keep your Freetvbox recordings and settings. To get them back, install
      Freetvbox again.`
}

const computerLine = ({result, folder}) => {
  const where = `\`${folder}\``
  if (result.outcome === 'service-mode') return 'The saved password for this box stays for a new install.'
  const {loginDeleted, artDeleted, settingsKept} = result.computer
  if (!loginDeleted) return withExactText(`The saved password for this box couldn’t be deleted from ${where}.`)
  const deleted = artDeleted
    ? 'The saved password for this box and the downloaded game art are deleted.'
    : 'The saved password for this box is deleted.'
  return withExactText(settingsKept ? `${deleted} A copy of your settings
    stays in ${where}, for a reinstall.` : deleted)
}

const noReply = ({box, checking, boxFacts, isWaitStopped}) => `
  <section>
    <h1>${isWaitStopped && !checking ? 'You stopped the wait' : 'No reply from the box yet'}</h1>
    <p class="lead">The uninstall takes about 5 minutes and can still be running. Look at the TV.</p>
    ${factRows([box?.level === 'c'
    ? {title: 'Service Mode', html: 'The uninstall is finished. You can quit.'}
    : {title: '“Welcome to Fetch”', html: boxFacts?.canFinish === false
    ? 'The uninstall is finished. You can quit.'
    : `The uninstall is finished.${checking ? '' : ' Click Check again.'}`},
    {title: '“Uninstall stopped”',
      html: boxFacts?.canFinish === false
        ? 'Plug a network cable into the box. Then open this installer on ' +
          `${installerComputer(boxFacts)} to finish the uninstall.`
        : `Plug a network cable into the box${checking ? '' : ', then click Check again'}.`}])}
    ${checking ? busyLine('Checking the box. If it still uninstalls, this installer waits for the end.') : ''}
  </section>`

const factRows = (rows) => `<dl class="after">${rows.filter(({html}) => html).map(({title, html}) =>
  `<div><dt>${title}</dt><dd>${html}</dd></div>`).join('')}</dl>`

const unfinishedInstall = ({box, boxes, notice, checking}) => `
  <section>
    <h1>The last ${box.unfinished.action} didn’t finish</h1>
    ${boxCard({box, boxes})}
    ${notice ? pageNotice(notice) : ''}
    <p class="lead">Finish it now. Every step runs again, with the choices you made last time.</p>
    ${box.unfinished.withoutTv ? `<p>${CHOSE_WITHOUT_TV}</p>` : ''}
    <p>Your recordings are still on the hard drive.</p>
    <p class="hint"><button type="button" class="link is-inline" data-action="other-way"${
  checking ? ' disabled' : ''}>${
  box.kind === 'installed' ? 'Repair or uninstall instead' : 'Change my choices'}</button></p>
    ${checking ? busyLine('Checking the box…') : ''}
  </section>`

const olderBox = ({box, boxes, notice, goingBack}) => {
  const words = olderBoxWords(box)
  return `
  <section class="older-box">
    <h1>${words.title}</h1>
    <p class="lead">${words.reason}${notice ? '' : ` ${words.untouched}`}</p>
    ${boxCard({box, boxes})}
    ${notice ? pageNotice({...notice, hasLog: false}) : `<div class="panel">
      <h2>${words.recommended}</h2>
      ${words.choices.map((text) => `<p>${text}</p>`).join('')}
      ${warningHtml(words.risk)}
    </div>`}
    ${notice && !notice.mustStayOn && !isUntouched(notice) ? '<p class="hint">If the TV shows the Fetch software, the box went back.</p>' : ''}
    <p class="hint log-links">${logLinks(Boolean(goingBack))}</p>
    ${goingBack ? busyLine(goingBackText(goingBack)) : ''}
  </section>`
}

const isUntouched = ({text}) => /^Nothing was changed/.test(text)

const backToFetch = ({box, filesStay}) => `
  <section>
    <h1>The box is going back to Fetch</h1>
    <p class="lead">Wait for “Welcome to Fetch” on the TV.${filesStay ? '' : ' Your Fetch recordings are still there.'}</p>
    ${filesStay ? `<p>${FILES_STAY}</p>` : ''}
    <p>${box?.isOlder ? STILL_IN_SERVICE_MODE : `If the TV shows the Service Mode screen again, open this installer, find the box
      and click ${GO_BACK_BUTTON} again.`}</p>
  </section>`

const goingBackText = (goingBack) => goingBack === true ? 'Going back to Fetch…' : escapeHtml(goingBack)

export const GO_BACK_BUTTON = 'Go back to Fetch'

const BACK_TO_START = {label: 'Back', action: 'start-over'}
const START_AGAIN = {label: 'Back to the start', action: 'start-over'}

const SCREENS = {
  start: {view: start, actions: () => null},
  'before-you-start': {view: beforeYouStart,
    actions: ({ownershipTicked}) => ({quiet: BACK_TO_START,
      primary: {label: 'Next', action: 'show-service-mode', disabled: !ownershipTicked}})},
  'service-mode': {view: serviceMode,
    actions: ({remote}) => ({quiet: {label: 'Back', action: 'begin-again'},
      primary: {label: 'Find the box', action: 'find', disabled: !remote}})},
  'find-the-box': {view: findTheBox,
    actions: ({chosen, searching, checking, reaching, flow, isAddressOpen, boxes = []}) => ({
      quiet: [{...(flow === 'manage' ? BACK_TO_START : {label: 'Back', action: 'back-to-ready'}),
        disabled: Boolean(reaching)},
      ...(flow !== 'manage' && !boxes.length ? []
        : [{label: 'Search again', action: 'search', disabled: searching || checking}])],
      primary: findPrimary({boxes, chosen, searching, checking, isAddressOpen})
    })},
  'empty-drive': {view: emptyDrive,
    actions: ({driveTicked}) => ({quiet: {label: 'Back', action: 'back'},
      primary: {label: 'Set up the drive', action: 'set-up-drive', disabled: !driveTicked}})},
  'used-drive': {view: usedDrive,
    actions: ({drive, typed}) => ({quiet: {label: 'Back', action: 'back'},
      primary: {label: 'Erase and set up', action: 'erase-drive', danger: true,
        disabled: !isWordTyped({drive, typed})}})},
  confirm: {view: confirm,
    actions: ({sources, source, withoutTv, goingBack: disabled = false}) => ({
      quiet: {label: 'Back', action: 'back', disabled},
      primary: {label: 'Install', action: 'install',
        disabled: disabled || (!withoutTv && isFileMissing({sources, source}))}})},
  progress: {view: progress, actions: ({failed, action, phases, stopping, trial}) => failed
    ? stoppedActions({action, phases, trial})
    : {quiet: isWaiting({action, phases}) ? stopWaiting(stopping) : []}},
  'ssh-removed': {view: sshRemoved, actions: () => ({quiet: FIND_AGAIN, primary: QUIT})},
  'older-box': {view: olderBox, actions: ({goingBack: disabled = false, notice}) => ({
    quiet: [{label: 'Back', action: 'back', disabled}, {label: 'Quit', action: 'quit', disabled}],
    primary: {label: GO_BACK_BUTTON, action: 'go-back-to-fetch',
      disabled: disabled || Boolean(notice?.mustStayOn)}})},
  'back-to-fetch': {view: backToFetch, actions: () => ({primary: {label: 'Quit', action: 'quit'}})},
  'unfinished-install': {view: unfinishedInstall, actions: ({box, checking}) => ({
    quiet: {label: 'Back', action: 'back'},
    primary: {label: `Finish the ${box.unfinished.action}`, action: 'carry-on', disabled: checking}})},
  done: {view: done, actions: () => ({quiet: {label: 'Copy the details', action: 'copy-details'},
    primary: {label: 'Quit', action: 'quit'}})},
  installed: {view: installed, actions: ({box, version, chosen, checking}) => ({
    quiet: {label: 'Back', action: 'back', disabled: checking},
    primary: {...installedPrimary({box, version, chosen}), disabled: checking}})},
  'bring-in': {view: bringIn, actions: ({sources, source, answers, checking}) => ({
    quiet: {label: 'Back', action: 'back', disabled: checking},
    primary: {label: 'Bring in', action: 'bring-in',
      disabled: checking || !bringsAnything({sources, source, answers})}})},
  'bring-in-done': {view: bringInDone, actions: () => ({
    quiet: {label: 'Copy the details', action: 'copy-details'},
    primary: {label: 'Quit', action: 'quit'}})},
  'clear-fetch': {view: clearFetch, actions: ({boxFacts, typed}) => ({
    quiet: {label: 'Back', action: 'back'},
    primary: {label: `Delete ${countWords(boxFacts.fetchFiles.recordings, 'recording')}`,
      action: 'clear-fetch', danger: true, disabled: !isClearAgreed(typed)}})},
  'clear-fetch-done': {view: clearFetchDone, actions: () => ({quiet: START_AGAIN,
    primary: {label: 'Quit', action: 'quit'}})},
  report: {view: report, actions: ({report: {isReading, error}}) => ({
    quiet: {label: 'Back', action: 'back'},
    primary: reportPrimary({isReading, error})})},
  'uninstall-confirm': {view: uninstallConfirm, actions: () => ({
    quiet: {label: 'Back', action: 'back'},
    primary: {label: UNINSTALL_LABEL, action: 'uninstall', danger: true}})},
  unfinished: {view: unfinished, actions: () => ({quiet: {label: 'Back', action: 'back'},
    primary: {label: 'Finish the uninstall', action: 'finish-uninstall'}})},
  uninstalled: {view: uninstalled, actions: () => ({primary: {label: 'Quit', action: 'quit'}})},
  'no-reply': {view: noReply, actions: ({checking, stopping, boxFacts}) => {
    const check = {label: 'Check again', action: 'check-again', disabled: checking}
    const quit = {label: 'Quit', action: 'quit'}
    const [primary, other] = boxFacts?.canFinish === false
      ? [{...quit, disabled: checking}, check] : [check, quit]
    return {quiet: checking ? stopWaiting(stopping) : other, primary}
  }}
}

const sshStop = ({sshStop: {page: {title, message, tvLine, cause, kept}}}) => `
  <section class="ssh-stop">
    <h1>${curly(title)}</h1>
    <p class="lead">${curly([message, tvLine].filter(Boolean).join(' '))}</p>
    ${noticeHtml({kind: 'plain', title: 'What stopped it', text: cause, hasDetails: true})}
    ${noticeHtml({kind: 'warning', title: kept[0], text: kept.slice(1).join(' ')})}
  </section>`

const questionScreen = ({prompt}) => prompt?.kind === NO_SIGNAL ? {view: noSignal, actions: noSignalActions} : null

const noSignal = ({prompt: {page}}) => `
  <section class="no-signal">
    <h1>${page.title}</h1>
    <p class="lead">${page.message}</p>
    ${noticeHtml({kind: 'plain', title: page.isRepair ? 'No aerial at the moment?' : 'No aerial?',
    text: page.without})}
    ${page.later ? noticeHtml({kind: 'plain', title: 'Recordings and settings', text: page.later}) : ''}
    ${page.untested ? noticeHtml({kind: 'warning', title: 'TV isn’t tested', text: page.untested}) : ''}
  </section>`

const noSignalActions = ({prompt: {page}}) => ({
  quiet: [page.backLabel && {label: page.backLabel, action: 'signal-stop'},
    {label: page.continueLabel, action: 'signal-continue'}].filter(Boolean),
  primary: {label: 'Try again', action: 'signal-again'}
})

const sshStopActions = ({prompt}) => {
  const disabled = prompt?.kind !== 'ssh-stop'
  return {quiet: [{label: 'Quit', action: 'ssh-leave', disabled},
    {label: 'Remove Freetvbox', action: 'ssh-remove', disabled}],
  primary: {label: 'Try again', action: 'ssh-again', disabled}}
}

const removingFreetvbox = () => `
  <section>
    <h1>Removing Freetvbox</h1>
    <p class="lead">This can take a few minutes. Leave the box switched on.</p>
  </section>`

const SSH_SCREENS = {asking: {view: sshStop, actions: sshStopActions},
  removing: {view: removingFreetvbox, actions: () => null}}

const bringsAnything = ({sources, source, answers}) => isInstallKey(source) ||
  Object.values(answersFor({sources, source, ticks: answers})).some((answer) => answer === true)

const FIND_AGAIN = {label: 'Find the box again', action: 'find-again'}
const TRY_AGAIN = {label: 'Try again', action: 'try-again'}

const QUIT = {label: 'Quit', action: 'quit'}

const stoppedActions = ({action, phases, trial}) => {
  if (isDriveRun(action)) {
    return {quiet: action === 'erase-drive' ? QUIT : [QUIT, START_AGAIN], primary: {label: 'Search again', action: 'find'}}
  }
  if (!INSTALLS.includes(action)) return {quiet: [QUIT, START_AGAIN], primary: TRY_AGAIN}
  const index = phases.findIndex(({status}) => status === 'failed')
  const [primary, other] = isBoxAway({action, index, trial}) ? [FIND_AGAIN, TRY_AGAIN]
    : [TRY_AGAIN, FIND_AGAIN]
  return {quiet: [QUIT, other], primary}
}

const stopWaiting = (stopping) => ({label: stopping ? 'Stopping…' : 'Stop waiting',
  action: 'stop-waiting', disabled: stopping})

const reportPrimary = ({isReading, error}) => {
  if (isReading) return null
  return !error || error.isOtherComputer ? QUIT : {label: 'Try again', action: 'read-report'}
}

const installedPrimary = ({box, version, chosen}) => {
  if (chosen === 'report') return {label: 'Copy the report', action: 'read-report'}
  if (box.action === 'newer') return {label: 'Get the newest installer', action: 'open-newest'}
  if (chosen === 'uninstall') return {label: 'Next', action: 'choose-uninstall'}
  if (chosen === 'bring-in') return {label: 'Next', action: 'choose-bring-in'}
  if (chosen === 'clear-fetch') return {label: 'Next', action: 'choose-clear-fetch'}
  return {label: keepTitle({box, version}), action: 'update'}
}

const promptHtml = ({kind, title, detail, yesLabel, noLabel, options = [], chosen = 0, code,
  cautious, warning}) => `
  <div class="tint"></div>
  <div class="modal" role="dialog" aria-modal="true" aria-labelledby="prompt-question">
    <form data-form="prompt">
      ${warning ? `<span class="modal-icon">${lineIcon('warning')}</span>` : ''}
      <h2 id="prompt-question">${withExactText(title)}</h2>
      ${detail ? `<p class="modal-detail">${withExactText(detail)}</p>` : ''}
      ${kind === 'text' ? `<div class="field"><input name="answer" autocomplete="off"
        spellcheck="false" ${code ? CODE_INPUT : ''}></div>` : ''}
      ${kind === 'choose' ? `<ul class="options" role="radiogroup">
        ${options.map((option, index) => optionRow({id: `option-${index}`,
    chosen: `option-${chosen}`, title: escapeHtml(option)})).join('')}</ul>` : ''}
      <div class="modal-actions">
        <button type="submit" class="btn primary">${escapeHtml(cautious ? noLabel : primaryLabel({kind, yesLabel}))}
        </button>
        ${kind === 'confirm' ? otherButton({cautious, yesLabel, noLabel}) : ''}
        ${code ? `<button type="button" class="btn quiet" data-answer="cancel">${
    escapeHtml(noLabel)}</button>` : ''}
      </div>
    </form>
  </div>`

const primaryLabel = ({kind, yesLabel}) => {
  if (kind === 'confirm') return yesLabel ?? 'Yes'
  return yesLabel && yesLabel !== 'Yes' ? yesLabel : 'Continue'
}

const CODE_INPUT = 'inputmode="numeric" maxlength="8" class="is-code" required'

const otherButton = ({cautious, yesLabel = 'Yes', noLabel = 'No'}) => `<button type="button"
  class="btn quiet" data-answer="${cautious ? 'yes' : 'no'}">${
  escapeHtml(cautious ? yesLabel : noLabel)}</button>`

const ARROW_KEYS = [{arrow: 'up'}, {arrow: 'down'}, {arrow: 'left'}, {arrow: 'right'}]
const NUMBER_KEYS = [{digit: '6'}, {digit: '9'}, {digit: '1'}, {digit: '5'}]
const COVERED_KEY = {digit: '123', isCovered: true}

const SERVICE_MODE_KEYS = {
  numbers: [...ARROW_KEYS, ...NUMBER_KEYS, {colour: 'red'}],
  'button-123': [...ARROW_KEYS, COVERED_KEY, ...NUMBER_KEYS, COVERED_KEY, {colour: 'red'}]
}

const ARROW_PATHS = {
  up: 'm5 12 7-7 7 7M12 19V5', down: 'M12 5v14m7-7-7 7-7-7',
  left: 'm12 19-7-7 7-7M19 12H5', right: 'M5 12h14m-7-7 7 7-7 7'
}

const LINE_ICONS = {
  cable: '<rect x="6" y="3" width="12" height="11" rx="1.5"/>' +
    '<path d="M9.5 6.5v3M12 6.5v3M14.5 6.5v3M12 14v7"/>',
  aerial: '<path d="M12 21V8M3 8h18M5 5v6M9 5v6M15 5v6M19 5v6"/>',
  tv: '<rect x="3" y="5" width="18" height="12" rx="1.5"/><path d="M9 21h6M12 17v4"/>',
  check: '<path d="M5 12.5l4.5 4.5L19 7.5"/>',
  phone: '<rect x="7" y="3" width="10" height="18" rx="2"/><path d="M11 18h2"/>',
  chevron: '<path d="M9.5 5.5L16 12l-6.5 6.5"/>',
  cross: '<path d="M7 7l10 10M17 7L7 17"/>',
  warning: '<path d="M10.09 6.44a2.2 2.2 0 0 1 3.82 0l6.11 10.67a2.2 2.2 0 0 1-1.91 3.29H5.89a2.2 2.2 0 0 1-1.91-3.29z"/>' +
    '<path d="M12 10v4M12 17v.1"/>'
}

const SPEAKER_BODY = '<path d="M3 8v4h3l4 3.5v-11L6 8z"/>'

const speakerSvg = (marks) => `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor"
  stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"
  aria-hidden="true">${SPEAKER_BODY}${marks}</svg>`

const SPEAKER_ON_SVG = speakerSvg('<path d="M13 7.5a3.5 3.5 0 0 1 0 5M15.2 5.3a6.6 6.6 0 0 1 0 9.4"/>')

const SPEAKER_OFF_SVG = speakerSvg('<path d="M13.5 7.5l4 5M17.5 7.5l-4 5"/>')

const NOTES_SVG = `<svg class="music-notes" viewBox="0 0 24 16" fill="currentColor"
  aria-hidden="true"><g class="music-note"><ellipse cx="3.6" cy="12.6" rx="2.4" ry="1.8"/>
  <rect x="5.2" y="3" width="1.2" height="9.6"/><path d="M5.2 3h1.2l3.4 2.6-1 1.1-2.4-1.8z"/></g>
  <g class="music-note"><ellipse cx="13.6" cy="11.6" rx="2.2" ry="1.7"/>
  <ellipse cx="20.6" cy="10.2" rx="2.2" ry="1.7"/><rect x="15" y="2.6" width="1.1" height="9"/>
  <rect x="22" y="1.2" width="1.1" height="9"/><path d="M15 2.6l7-1.4v2l-7 1.4z"/></g></svg>`

const SERVICE_SCREEN_SVG = `<svg viewBox="0 0 200 124" aria-hidden="true">
  <rect x="2" y="2" width="196" height="112" rx="6" fill="#26323e"/>
  <rect x="8" y="8" width="184" height="100" rx="3" fill="#0b1117"/>
  <rect x="16" y="14" width="118" height="8" rx="2" fill="#3ba4ff" opacity="0.55"/>
  <rect x="138" y="14" width="46" height="8" rx="2" fill="#3ba4ff" opacity="0.35"/>
  <rect x="130" y="28" width="54" height="12" rx="3" fill="#3ba4ff"/>
  <text x="135" y="37.5" font-family="Figtree" font-size="9" font-weight="700"
    fill="#04201a">IP 10.x.x.x</text>
  <rect x="126" y="24" width="62" height="20" rx="5" fill="none" stroke="#5ce1c6" stroke-width="2"/>
  <rect x="16" y="50" width="44" height="6" rx="2" fill="#3ba4ff" opacity="0.35"/>
  <rect x="16" y="59" width="44" height="6" rx="2" fill="#3ba4ff" opacity="0.35"/>
  <rect x="16" y="68" width="44" height="6" rx="2" fill="#3ba4ff" opacity="0.35"/>
  <rect x="16" y="77" width="44" height="6" rx="2" fill="#3ba4ff" opacity="0.35"/>
  <rect x="66" y="50" width="118" height="6" rx="2" fill="#3ba4ff" opacity="0.35"/>
  <rect x="66" y="59" width="118" height="6" rx="2" fill="#3ba4ff" opacity="0.35"/>
  <rect x="66" y="68" width="118" height="15" rx="2" fill="#3ba4ff" opacity="0.25"/>
  <rect x="16" y="88" width="112" height="6" rx="2" fill="#f5c542" opacity="0.7"/>
  <rect x="16" y="97" width="112" height="6" rx="2" fill="#f5c542" opacity="0.7"/>
  <rect x="88" y="114" width="24" height="6" fill="#26323e"/>
</svg>`

const RUN_CHOICES = {keep: 'Repair', 'bring-in': 'Bring in', 'clear-fetch': 'Delete', report: 'Report', uninstall: 'Uninstall'}

const runStepName = ({action, chosen, box, screen}) => {
  if (UNINSTALL_SCREENS.includes(screen)) return 'Uninstall'
  if (screen === 'report') return RUN_CHOICES.report
  if (RUN_STEPS[action] && screen !== 'installed' && screen !== 'find-the-box') return RUN_STEPS[action]
  if (chosen === 'keep' && box?.isAnotherVersion) return 'Install'
  if (chosen === 'keep' && box?.action === 'update') return 'Update'
  return RUN_CHOICES[chosen] ?? 'Repair or uninstall'
}

const UNINSTALL_SCREENS = ['uninstall-confirm', 'unfinished', 'uninstalled', 'no-reply']

const stepsHtml = ({steps, step, failed, ...rest}) => steps.map((name, index) => {
  const label = name === 'Run' ? runStepName(rest) : name
  const number = index + 1
  const isFailed = number === step && failed
  const stateClass = number < step ? 'is-done' : isFailed ? 'is-failed' : ''
  const state = stateClass ? ` class="${stateClass}"` : ''
  const current = number === step ? ' aria-current="step"' : ''
  return `<li${state}${current}><span class="step-bar"></span>${label}</li>`
}).join('')

const actionsHtml = (actions) => {
  if (!actions) return ''
  const {quiet = [], primary} = actions
  if (![quiet].flat().length && !primary) return ''
  return `<div class="actions-inner">
  ${[quiet].flat().map((button) => buttonHtml({...button, kind: 'quiet'})).join('')}
  ${primary ? buttonHtml({...primary, kind: primary.danger ? 'danger' : 'primary'}) : ''}
</div>`
}

const buttonHtml = ({label, action, kind, disabled}) =>
  `<button type="button" class="btn ${kind}"
    data-action="${action}"${disabled ? ' disabled' : ''}>${label}</button>`

const pageNotice = (notice) => noticeHtml({...notice, id: 'page-notice'})

const noticeHtml = ({id, kind, title, text, hasGuide, hasLog, hasDetails, hasDiscussion}) => `<div class="notice is-${kind}" role="status"${
  id ? ` id="${id}"` : ''}>
  ${title ? `<p class="notice-title">${withExactText(curlyQuotes(title))}</p>` : ''}
  ${text ? `<p class="notice-text">${withExactText(curlyQuotes(text))}</p>` : ''}
  ${hasGuide || hasDiscussion ? `<p class="notice-text log-links">${helpLinks({hasGuide, hasDiscussion})}</p>` : ''}
  ${hasLog ? `<p class="notice-text log-links">${logLinks()}</p>` : ''}
  ${hasDetails ? `<p class="notice-text log-links">${detailsLink()}</p>` : ''}</div>`

const helpLinks = ({hasGuide, hasDiscussion}) => [
  hasGuide && ['open-drive-guide', 'Open the hard drive guide'],
  hasDiscussion && ['post-on-github', 'Start a discussion on GitHub']].filter(Boolean)
  .map(([action, label]) => `<button type="button" class="link is-inline"
    data-action="${action}">${label}</button>`).join('')

const linkButton = ({action, label, isOff}) => `<button type="button"
    class="link is-inline" data-action="${action}"${isOff ? ' disabled' : ''}>${label}</button>`

const detailsLink = (isOff = false) =>
  linkButton({action: 'copy-details', label: 'Copy the details for a bug report', isOff})

const logLinks = (isOff = false) => detailsLink(isOff) +
  linkButton({action: 'post-on-github', label: 'Post it on GitHub', isOff})

const warningHtml = (html, kind = 'warning', role = null) => `<p class="notice is-${kind} has-icon"${
  role ? ` role="${role}"` : ''}>${lineIcon('warning')}
  <span>${html}</span></p>`

const prepTile = ({icon, text}) =>
  `<li><span class="prep-icon">${lineIcon(icon)}</span><span>${withExactText(text)}</span></li>`

const keysHtml = (keys) =>
  `<span class="keys" role="img" aria-label="${keys.map(keyName).join(', ')}">
  ${keys.map(keyCap).join('')}</span>`

const keyName = ({arrow, digit, colour, isCovered}) => isCovered
  ? `${digit} with the remote covered` : arrow ?? digit ?? `${colour} key`

const keyCap = ({arrow, digit, colour, isCovered}) => {
  if (arrow) {
    return `<span class="key"><svg viewBox="0 0 24 24" class="line-icon">
      <path d="${ARROW_PATHS[arrow]}"/></svg></span>`
  }
  if (colour) return `<span class="key"><span class="key-dot is-${colour}"></span></span>`
  if (isCovered) return `<span class="key is-covered">${digit}<span class="key-note">cover</span></span>`
  return `<span class="key">${digit}</span>`
}

const hasFreetvboxWords = (flow) => flow === 'manage' ? '' : 'Has Freetvbox'

const UNINSTALL_TITLES = {stopped: 'Fetch Mighty with an unfinished uninstall',
  running: 'Fetch Mighty, uninstalling', waiting: 'Fetch Mighty, about to uninstall'}

const UNINSTALL_SIDES = {stopped: 'Finish the uninstall', running: 'Uninstalling now',
  waiting: 'Waiting to restart'}

const boxChoice = ({box, flow, checked, disabled}) => {
  if (box.unfinished) box = {...box, problem: `The ${box.unfinished.action} didn’t finish`}
  const isInstalled = box.kind === 'installed'
  const isUnfinished = box.kind === 'unfinished'
  const isLocked = box.kind === 'locked'
  const isReady = !(disabled && checked) && !isInstalled && !isUnfinished && !isLocked && !box.problem && !box.isOlder && !box.isOther && !isWithoutReply(box)
  const title = isInstalled ? `Freetvbox ${escapeHtml(box.version ?? '')}`.trim()
    : isUnfinished ? UNINSTALL_TITLES[box.uninstall]
      : isLocked ? 'Fetch Mighty with Freetvbox' : box.isOther ? OTHER_DEVICE.title
        : 'Fetch Mighty in Service Mode'
  const side = disabled && checked ? 'Checking…' : box.problem ? escapeHtml(box.problem) : isInstalled ? hasFreetvboxWords(flow) : isUnfinished
    ? UNINSTALL_SIDES[box.uninstall] : isLocked ? 'Saved password not on this computer'
      : box.isOlder ? 'Can’t install yet' : box.isOther ? OTHER_DEVICE.side
        : isWithoutReply(box) ? `${lineIcon('warning')}${NO_REPLY}` : `${lineIcon('check')}Ready to install`
  return `<li class="row">
  <button type="button" class="choice" role="radio" aria-checked="${checked}"
    data-action="choose-box" data-host="${escapeHtml(box.host)}"${disabled ? ' disabled' : ''}>
    <span class="radio"></span>
    <span class="row-text"><span class="row-title">${title}</span>
      <span class="row-detail number">${escapeHtml(box.host)} · ${box.network}${
  isReady && box.mac ? ` · MAC ends in ${escapeHtml(macEnd(box.mac))}` : ''}</span></span>
    <span class="row-side${isReady ? ' is-ready' : ''}${side.includes(NO_REPLY) ? ' is-no-reply' : ''}${box.problem ? ' is-problem' : ''}">${side}</span>
  </button></li>`
}

const boxCard = ({box, boxes = [], isAnswering = true}) => `<div class="box-card">
  <span class="box-dot${isAnswering ? '' : ' is-silent'}"></span>
  <span class="row-text">
    <span class="row-title number">${escapeHtml(box.host)}</span>
    <span class="row-detail">${box.network}${box.mac && boxes.length > 1 ? ` · MAC ${escapeHtml(box.mac)}` : ''}</span>
  </span>
</div>`

const BUSY_BAR = '<span class="progress is-busy"><span></span></span>'

const busyLine = (words) => `<div class="searching">${BUSY_BAR}<span>${words}</span></div>`

const phaseRow = ({title, status, detail, error, advice, music, isLive}) => {
  const icon = {done: lineIcon('check'), skipped: '–', failed: lineIcon('cross')}[status] ?? ''
  const label = {done: '', skipped: 'Skipped', failed: 'Stopped', running: '', waiting: ''}[status]
  const liveHtml = status === 'running' && isLive ? `<div class="live">
    <span class="live-main" data-live="main">${withExactText(detail ?? '')}</span>
    <span class="live-side number" data-live="side"></span>
    <span class="live-quiet number" data-live="quiet"></span></div>` : ''
  const adviceHtml = error ? `<div class="advice"><p class="advice-error">${withExactText(curlyQuotes(error))}</p>
    ${advice ? `<p class="advice-text">${withExactText(curlyQuotes(advice))}</p>` : ''}</div>` : ''
  return `<li class="phase is-${status}"><div class="phase-main">
    <span class="phase-icon">${icon}</span><span class="phase-title">${title}</span>
    ${status === 'running' && music ? musicControl(music) : ''}
    <span class="phase-status">${label}</span></div>${liveHtml}${adviceHtml}</li>`
}

const musicControl = ({audible}) => `<span class="music${audible ? ' is-audible' : ''}">
  <button type="button" class="music-toggle" data-action="toggle-music"
    aria-label="${holdMusicToggleLabel(audible)}" title="${HOLD_MUSIC_CREDIT}">${audible ? SPEAKER_ON_SVG : SPEAKER_OFF_SVG}
  </button>${NOTES_SVG}</span>`

const optionRow = ({id, chosen, title, detail, danger, disabled, action = 'choose-option'}) => `<li>
  <button type="button" class="choice" role="radio" aria-checked="${id === chosen}"
    data-action="${action}" data-option="${id}"${disabled ? ' disabled' : ''}>
    <span class="radio"></span>
    <span class="row-text"><span class="row-title${danger ? ' is-danger' : ''}">${title}</span>
      ${detail ? `<span class="row-detail">${detail}</span>` : ''}</span>
  </button></li>`

export const lineIcon = (name) => `<svg viewBox="0 0 24 24" width="20" height="20" class="line-icon"
  aria-hidden="true">${LINE_ICONS[name]}</svg>`

const withExactText = (text) => escapeHtml(text).replace(/`([^`]+)`([.,;:]?)/g,
  '<span class="no-wrap"><span class="exact-text">$1</span>$2</span>')
  .replaceAll('Wi-Fi', '<span class="no-wrap">Wi-Fi</span>')

export const fileName = (name) => withExactText(`\`${name}\``)

export const escapeHtml = (value) => String(value ?? '').replace(/[&<>"']/g, (character) =>
  ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'})[character])
