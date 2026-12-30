import {computed, createApp, nextTick, onMounted, onUnmounted, ref, watch, watchEffect}
  from '/vendor/vue.runtime.esm-browser.prod.js'
import {$} from '../dom.js'
import {isDesktop} from '../desktop.js'
import {countText, dateText, guideDayText, spanText, timeText} from '../format.js'
import {GRID_PIXELS_PER_MINUTE, GUIDE_WIDE_SCREEN, NO_INFORMATION, chooseDay,
  eventsOf, focusMoment, guideDays, guideState, guideSummary, loadGuide, markText, openChannel,
  openProgramme, pickChannel, refreshFavourites, shownChannels, timingClass, typeSearch}
  from '../guide.js'
import {emptyWords} from '../no-channels.js'
import {channelScanStore} from '../stores/channel-scan.js'
import {EmptyWords} from './empty-words.js'
import {StarButton} from './on-now-view.js'

const HALF_HOUR = 30 * 60
const GRID_FOCUS_LEAD_PX = 80
const CENTRED_TICK_REACH = {before: 64, after: 64}
const LEFT_TICK_REACH = {before: 96, after: 24}

export const mountGuideView = (target) => createApp(GuideView).mount(target)

const MarkDot = {
  props: {event: {type: Object, required: true}},
  template: `<span v-if="event.mark" :class="['mark', event.mark]" :aria-label="label"></span>`,
  setup: (props) => ({label: computed(() => markText(props.event))}),
}

const ProgressBar = {
  props: {event: {type: Object, required: true}, now: {type: Number, required: true}},
  template: `<span v-if="airing" class="progress" aria-hidden="true"><span
    :style="{width: share + '%'}"></span></span>`,
  setup(props) {
    const airing = computed(() => props.event.start <= props.now && props.now < props.event.stop)
    const share = computed(() => Math.round((props.now - props.event.start) /
      (props.event.stop - props.event.start) * 100))
    return {airing, share}
  },
}

const ProgrammeRow = {
  components: {MarkDot, ProgressBar},
  props: {event: {type: Object, required: true}, now: Number, subtitle: String},
  template: `
    <button :class="['programme-row', timing]" type="button" @click="open">
      <span class="programme-time">{{ time }}</span>
      <span class="programme-text">
        <span class="programme-title"><mark-dot :event="event" />{{ event.title }}</span>
        <span v-if="subtitle" class="programme-subtitle">{{ subtitle }}</span>
        <progress-bar :event="event" :now="now" />
      </span>
    </button>
  `,
  setup(props) {
    const timing = computed(() => timingClass(props.event, props.now))
    const time = computed(() => timeText(props.event.start, guideState.clock))
    return {timing, time, open: () => openProgramme(props.event)}
  },
}

const OverviewCard = {
  components: {ProgrammeRow, StarButton},
  props: {channel: {type: Object, required: true}, moment: Number},
  template: `
    <section class="card channel-card">
      <div class="channel-head">
        <button class="channel-header" type="button" @click="open">
          <span class="channel-number">{{ channel.number }}</span>
          <span class="channel-name">{{ channel.name }}</span>
          <span class="chevron" aria-hidden="true"></span>
        </button>
        <star-button :channel="channel" :favourite="favourite" :on-change="refreshFavourites" />
      </div>
      <programme-row v-for="event in shown" :key="eventKey(event)" :event="event"
        :now="state.guide.now" :subtitle="event.subtitle" />
      <div v-if="!shown.length" class="no-information">
        <span class="cell-title">{{ noInformation }}</span>
      </div>
    </section>
  `,
  setup(props) {
    const shown = computed(() => {
      const events = eventsOf(props.channel)
      const index = events.findIndex((event) => event.stop > props.moment)
      return index < 0 ? [] : events.slice(index, index + 2)
    })
    const favourite = computed(() => guideState.favourites.includes(props.channel.uuid))
    return {state: guideState, shown, favourite, refreshFavourites, eventKey,
      noInformation: NO_INFORMATION, open: () => openChannel(props.channel.uuid)}
  },
}

const ChannelDay = {
  components: {ProgrammeRow, StarButton},
  props: {channel: {type: Object, required: true}},
  template: `
    <section ref="card" class="card channel-card">
      <div class="channel-head">
        <h2>{{ channel.number + '  ' + channel.name }}</h2>
        <star-button :channel="channel" :favourite="favourite" :on-change="refreshFavourites" />
      </div>
      <programme-row v-for="event in events" :key="eventKey(event)" :event="event"
        :now="state.guide.now" :subtitle="event.subtitle" />
      <p v-if="!events.length" class="detail">{{ noInformation }}</p>
    </section>
  `,
  setup(props) {
    const card = ref(null)
    const events = computed(() => eventsOf(props.channel))
    const favourite = computed(() => guideState.favourites.includes(props.channel.uuid))
    const centre = () => {
      if (guideState.centredChannel === props.channel.uuid) return
      guideState.centredChannel = props.channel.uuid
      const current = card.value?.querySelector('.on-now')
      if (current && guideState.day === 0) current.scrollIntoView({block: 'center'})
    }
    onMounted(centre)
    watch(() => props.channel.uuid, () => nextTick(centre))
    return {card, state: guideState, events, favourite, refreshFavourites, eventKey,
      noInformation: NO_INFORMATION}
  },
}

const GuideGrid = {
  components: {MarkDot, StarButton},
  props: {channels: {type: Array, required: true}},
  template: `
    <div ref="grid" class="guide-grid">
      <div class="guide-times">
        <div class="guide-corner">Channels</div>
        <div class="guide-ticks" :style="{width: trackWidth + 'px'}">
          <span v-for="tick in ticks" :key="tick.at"
            :class="{midnight: tick.midnight, covered: coveredByNow(tick)}"
            :style="{left: tick.left + 'px'}">{{ tick.label }}</span>
          <span v-if="nowShown" class="now-pill" :style="{left: offsetOf(guide.now) + 'px'}">{{
            nowLabel }}</span>
        </div>
      </div>
      <div class="guide-rows">
        <div v-for="channel in channels" :key="channel.uuid" class="guide-row">
          <div class="guide-channel">
            <span class="channel-number">{{ channel.number }}</span>
            <span class="channel-name">{{ channel.name }}</span>
            <star-button :channel="channel"
              :favourite="state.favourites.includes(channel.uuid)"
              :on-change="refreshFavourites" />
          </div>
          <div class="guide-track" :style="{width: trackWidth + 'px'}">
            <button v-for="event in eventsOf(channel)" :key="eventKey(event)"
              :class="['guide-cell', timingClass(event, guide.now)]" type="button"
              :aria-label="cellLabel(event)" :style="cellStyle(event)"
              @click="openProgramme(event)">
              <span class="cell-title"><mark-dot v-if="event.mark === 'scheduled'"
                :event="event" />{{ event.title }}</span>
              <span class="cell-time">{{ timeText(event.start, state.clock) }}</span>
            </button>
            <div v-if="!eventsOf(channel).length" class="guide-cell empty">
              <span class="cell-title">{{ noInformation }}</span>
            </div>
          </div>
        </div>
        <div v-if="nowShown" class="guide-now" aria-hidden="true"
          :style="{left: 'calc(var(--rail) + ' + offsetOf(guide.now) + 'px)'}"></div>
      </div>
    </div>
  `,
  setup() {
    const grid = ref(null)
    const guide = computed(() => guideState.guide)
    const offsetOf = (moment) => ((moment - guide.value.from) / 60) * GRID_PIXELS_PER_MINUTE
    const trackWidth = computed(() =>
      ((guide.value.to - guide.value.from) / 60) * GRID_PIXELS_PER_MINUTE)
    const nowShown = computed(() => guide.value.now > guide.value.from &&
      guide.value.now < guide.value.to)
    const nowLabel = computed(() => timeText(guide.value.now, guideState.clock)
      .replace(/[ap]m$/, ''))
    const ticks = computed(() => timeTicks(guide.value))
    const coveredByNow = ({left}) => {
      const gap = left - offsetOf(guide.value.now)
      const {before, after} = isDesktop() ? CENTRED_TICK_REACH : LEFT_TICK_REACH
      return nowShown.value && gap > -before && gap < after
    }
    const cellStyle = (event) => {
      const start = Math.max(event.start, guide.value.from)
      const stop = Math.min(event.stop, guide.value.to)
      return {left: `${offsetOf(start)}px`,
        width: `${Math.max(((stop - start) / 60) * GRID_PIXELS_PER_MINUTE - 2, 2)}px`}
    }
    const cellLabel = (event) =>
      `${event.title}, ${spanText(event.start, event.stop, guideState.clock)}` +
      `${event.mark ? `, ${markText(event)}` : ''}`
    const scrollToFocus = () => {
      if (!guideState.scrollTo || !grid.value?.clientWidth) return
      guideState.scrollTo = false
      grid.value.scrollLeft = Math.max(0, offsetOf(focusMoment()) - GRID_FOCUS_LEAD_PX)
      grid.value.scrollTop = 0
    }
    const sized = new ResizeObserver(() => scrollToFocus())
    onMounted(() => {
      guideState.scrollTo = true
      sized.observe(grid.value)
    })
    onUnmounted(() => sized.disconnect())
    watch(() => [guideState.scrollTo, guideState.guide], () => nextTick(() => scrollToFocus()))
    return {grid, guide, state: guideState, offsetOf, trackWidth, nowShown, nowLabel, ticks, coveredByNow,
      cellStyle, cellLabel, eventsOf, eventKey, timingClass, timeText, openProgramme,
      refreshFavourites, noInformation: NO_INFORMATION}
  },
}

const GuideView = {
  components: {ChannelDay, EmptyWords, GuideGrid, OverviewCard, ProgrammeRow},
  template: `
    <p class="summary" id="guide-summary">{{ summary }}</p>
    <div class="days" id="guide-days" role="group" aria-label="Day" :hidden="searching">
      <template v-for="(day, index) in days" :key="day.key">
        <span v-if="index === 7" class="day-gap" aria-hidden="true"></span>
        <button class="day" type="button" :aria-pressed="String(day.pressed)"
          @click="chooseDay(day.day, day.moment)">{{ day.label }}</button>
      </template>
    </div>
    <p class="legend" id="guide-legend" :hidden="searching || wide"><span><span
      class="mark recording" aria-hidden="true"></span>Recording now</span><span><span
      class="mark scheduled" aria-hidden="true"></span>Scheduled</span></p>
    <div class="guide-search-field">
      <label class="field-label" for="guide-search">Search programmes</label>
      <input class="search-input" id="guide-search" type="search" enterkeyhint="search"
        autocomplete="off" autocapitalize="off" autocorrect="off" spellcheck="false"
        placeholder="Title, like Bluey" :value="state.typed"
        @input="typeSearch($event.target.value)">
    </div>
    <div class="guide-channel-field" id="guide-channel-field" :hidden="searching || wide">
      <label class="field-label" for="guide-channel">Channel</label>
      <select class="select" id="guide-channel" :value="pickedChannel"
        @change="pickChannel($event.target.value)">
        <option value="">All channels</option>
        <option v-for="channel in channels" :key="channel.uuid" :value="channel.uuid">{{
          channel.number + '  ' + channel.name }}</option>
      </select>
    </div>
    <div id="guide-body" :class="{loading: state.loading}"
      :aria-busy="state.loading ? 'true' : null" :inert="state.loading || null">
      <template v-if="searching">
        <p v-if="!found.length" class="empty">No programmes match “{{ state.search }}”.</p>
        <template v-else>
          <p class="guide-moment">{{ countText(found.length, 'programme') }}</p>
          <div class="card search-results">
            <programme-row v-for="item in found" :key="eventKey(item.event)" :event="item.event"
              :now="state.found.now" :subtitle="item.subtitle" />
          </div>
        </template>
      </template>
      <template v-else-if="state.guide">
        <empty-words v-if="!channels.length" :words="words" :refresh="loadGuide" />
        <guide-grid v-else-if="wide" :channels="channels" />
        <channel-day v-else-if="pickedChannelData" :channel="pickedChannelData" />
        <template v-else>
          <p class="guide-moment">{{ momentText }}</p>
          <div class="list">
            <overview-card v-for="channel in channels" :key="channel.uuid" :channel="channel"
              :moment="moment" />
          </div>
        </template>
      </template>
    </div>
  `,
  setup() {
    const state = guideState
    const wide = useMatchMedia(GUIDE_WIDE_SCREEN)
    const searching = computed(() => Boolean(state.search && state.found))
    const channels = computed(() => (state.guide ? shownChannels(state.guide) : []))
    const pickedChannelData = computed(() =>
      channels.value.find((channel) => channel.uuid === state.channel))
    const pickedChannel = computed(() => (pickedChannelData.value ? state.channel : ''))
    const summary = computed(() => {
      if (searching.value || !state.guide) return ''
      return guideSummary({wide: wide.value})
    })
    const days = computed(() => guideDays())
    const moment = computed(() => (state.guide ? focusMoment() : 0))
    const momentText = computed(() => (moment.value === state.guide?.now
      ? 'On now and next'
      : `From ${timeText(moment.value, state.clock)}`))
    const found = computed(() => {
      if (!searching.value) return []
      const listed = shownChannels(state.found)
      const channelOf = (event) => listed.find((channel) => channel.uuid === event.channel)
      return state.found.events.filter(channelOf).map((event) => ({event,
        subtitle: [guideDayText(event.start), channelOf(event).name].join(' · ')}))
    })
    watchEffect(() => {
      $('view-guide').classList.toggle('wide', wide.value && !searching.value)
    })
    return {state, wide, searching, channels, pickedChannelData, pickedChannel, summary, days,
      moment, momentText, found, chooseDay, typeSearch, pickChannel, countText, eventKey,
      words: computed(() => emptyWords({guide: state.guide, kind: state.kind,
        scan: channelScanStore.scan})), loadGuide: () => loadGuide()}
  },
}

const eventKey = (event) => event.id ?? `${event.channel}:${event.start}`

const timeTicks = ({from, to}) => {
  const ticks = []
  for (let tick = Math.ceil(from / HALF_HOUR) * HALF_HOUR; tick < to; tick += HALF_HOUR) {
    const date = new Date(tick * 1000)
    const midnight = date.getHours() === 0 && date.getMinutes() === 0
    ticks.push({at: tick, midnight, left: ((tick - from) / 60) * GRID_PIXELS_PER_MINUTE,
      label: midnight ? dateText(tick, false) : timeText(tick, guideState.clock, true)})
  }
  return ticks
}

const useMatchMedia = (query) => {
  const list = matchMedia(query)
  const matches = ref(list.matches)
  const follow = () => { matches.value = list.matches }
  list.addEventListener('change', follow)
  onUnmounted(() => list.removeEventListener('change', follow))
  return matches
}
