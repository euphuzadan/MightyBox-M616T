import {computed, createApp} from '/vendor/vue.runtime.esm-browser.prod.js'
import {awayFact} from '../away.js'
import {countText, sizeText, timeText, tunerText} from '../format.js'
import {NO_RESPONSE} from '../status-text.js'
import {canRestore, confirmRestore, statusStore} from '../stores/settings.js'
import {InternetSpeed, SignalGroups} from './status-checks-view.js'

const HOUR = 60 * 60
const CHART_LOWEST = 40
const CHART_LOWEST_TOP = 80
const CHART_HIGHEST_TOP = 120
const CHART_TOP_STEP = 10
const CHART_SCALE_STEP = 20
const CHART_MINIMUM_HOURS = 2
const HOURS_SHOWN = 24
const HOUR_LABEL_STEP = 6

export const mountDashboard = (target) => createApp(Dashboard).mount(target)

const Fact = {
  props: {label: String, value: String},
  template: `<p class="fact"><span class="fact-label">{{ label }}</span><span
    class="fact-value">{{ value }}</span></p>`,
}

const Dashboard = {
  components: {Fact, InternetSpeed, SignalGroups},
  template: `
    <template v-if="reply">
      <section v-if="box?.player_stopped" class="card tile stopped-player">
        <h2>{{ box.player_stopped.title }}</h2>
        <p class="detail">{{ box.player_stopped.detail }}</p>
      </section>
      <section v-if="storage" class="card tile storage">
        <h2>Storage</h2>
        <p class="tile-figure">{{ storage.free }}<span class="tile-unit"> free</span></p>
        <p class="detail">{{ storage.detail }}</p>
        <div class="tile-meter" role="meter" :aria-valuenow="storage.percent" aria-valuemin="0"
          aria-valuemax="100" aria-label="Disk used"><span
          :style="{width: storage.percent + '%'}"></span></div>
        <div v-if="sensors" class="tile-facts">
          <fact label="Recordings" :value="String(sensors.recordings)" />
          <fact label="Guide" :value="countText(sensors.guide_programmes, 'programme')" />
          <fact v-if="sensors.disk?.hours > 0" label="Disk use"
            :value="countText(sensors.disk.hours, 'hour')" />
        </div>
      </section>
      <section v-if="sensors" class="card tile temperature">
        <h2>Temperature</h2>
        <div class="tile-pair">
          <p v-for="[label, celsius] in readings" :key="label" class="reading"><span
            class="reading-label">{{ label }}</span><span class="tile-figure">{{
            celsius > 0 ? celsius + '°C' : '–' }}</span></p>
        </div>
        <div v-if="chart" class="chart" role="img"
          aria-label="Disk and box temperature for the last 24 hours">
          <div class="chart-plot">
            <span v-for="step in chart.scale" :key="step.celsius" class="chart-scale"
              :style="{bottom: step.bottom}">{{ step.celsius }}°C</span>
            <div class="chart-slots">
              <span v-for="(slot, hour) in chart.slots" :key="hour" class="chart-slot"><span
                v-for="bar in slot" :key="bar.kind" :class="['chart-bar', bar.kind]"
                :style="{height: bar.height}"></span></span>
            </div>
            <p v-if="!chart.enough" class="chart-message">Graph appears after a few hours of
              readings.</p>
          </div>
          <div class="chart-hours" aria-hidden="true">
            <span v-for="(label, index) in chart.hours" :key="index">{{ label }}</span>
          </div>
          <div class="chart-legend" aria-hidden="true">
            <span class="legend-item disk">Disk</span><span class="legend-item box">Box</span>
          </div>
        </div>
      </section>
      <section class="card tile signal">
        <h2>Signal</h2>
        <signal-groups />
      </section>
      <section class="card tile tuners">
        <h2>Tuners</h2>
        <div v-if="box?.tuners" class="tuner-grid">
          <div v-for="(tuner, index) in box.tuners" :key="tuner.tuner"
            :class="['tuner', {busy: tuner.state !== 'idle'}]">
            <span class="tuner-name">Tuner {{ tuner.tuner }}</span>
            <span class="tuner-state">{{ tunerText(tuner) }}</span>
            <span v-if="tuner.state !== 'idle' && signalOf(index) > 0" class="tuner-signal"><span
              class="tile-meter small" aria-hidden="true"><span
              :style="{width: signalOf(index) + '%'}"></span></span>Signal {{
              signalOf(index) }}%</span>
          </div>
        </div>
        <p v-else class="detail">{{ noResponse }}</p>
      </section>
      <section class="card tile network">
        <h2>Network</h2>
        <p class="tile-figure small">{{ networkKind }}</p>
        <div class="tile-facts">
          <fact v-if="reply.network?.ssid" label="Wi-Fi network" :value="reply.network.ssid" />
          <fact v-if="reply.network?.address" label="Address" :value="reply.network.address" />
          <fact v-if="box?.tailnet" label="Away from home" :value="awayFact(box.tailnet)" />
          <fact v-if="sensors?.tv" label="TV" :value="tvText" />
        </div>
        <internet-speed />
      </section>
      <section class="card tile software">
        <h2>Software</h2>
        <p class="tile-figure small">{{ ('MightyBox ' + (box?.version || '')).trim() }}</p>
        <div class="tile-facts">
          <fact label="Recorder" :value="recorder" />
          <fact v-if="sensors?.uptime_seconds > 0" label="Running for"
            :value="uptimeText(sensors.uptime_seconds)" />
        </div>
        <button v-if="canRestore(box?.update)" class="button quiet" type="button"
          @click="confirmRestore(box.update)">Restore previous version</button>
      </section>
    </template>
  `,
  setup() {
    const reply = computed(() => statusStore.reply)
    const box = computed(() => reply.value?.freetvboxd)
    const sensors = computed(() => box.value?.sensors)
    const storage = computed(() => {
      const {disk} = reply.value
      if (!disk) return null
      const percent = disk.total_bytes
        ? Math.round(((disk.total_bytes - disk.free_bytes) / disk.total_bytes) * 100)
        : 0
      const hoursLeft = hoursOfRecording({free: disk.free_bytes, sensors: sensors.value})
      return {percent, free: sizeText(disk.free_bytes),
        detail: [`${percent}% used of ${sizeText(disk.total_bytes)}`,
          hoursLeft && `about ${countText(hoursLeft, 'hour')} of recording left`]
          .filter(Boolean).join(' · ')}
    })
    const readings = computed(() => [['Disk', sensors.value.disk?.celsius],
      ['Box', sensors.value.box_celsius]])
    const chart = computed(() => sensors.value?.temperatures && chartOf({
      history: sensors.value.temperatures, clock: Number(box.value?.settings?.clock)}))
    const signalOf = (index) => sensors.value?.signal_percent?.[index]
    const networkKind = computed(() =>
      ({wifi: 'Wi-Fi', ethernet: 'Ethernet'})[reply.value.network?.kind] || 'Offline')
    const tvText = computed(() => (sensors.value.tv.connected
      ? sensors.value.tv.name || 'Connected'
      : 'Not connected'))
    const recorder = computed(() =>
      reply.value.tvheadend?.sw_version?.split('~')[0] || NO_RESPONSE)
    return {reply, box, sensors, storage, readings, chart, signalOf, networkKind, tvText,
      recorder, countText, tunerText, awayFact, uptimeText, canRestore, confirmRestore,
      noResponse: NO_RESPONSE}
  },
}

const hoursOfRecording = ({free, sensors}) => {
  const perHour = sensors?.recording_gb_per_hour
  return perHour > 0 ? Math.floor(free / (perHour * 1e9)) : 0
}

const chartOf = ({history, clock}) => {
  const {box_hourly: box = [], disk_hourly: disk = [], hours_with_data: hours = 0} = history
  const top = chartTop([...box, ...disk])
  const heightOf = (celsius) => `${((clamp(celsius, top) - CHART_LOWEST) /
    (top - CHART_LOWEST)) * 100}%`
  const enough = hours >= CHART_MINIMUM_HOURS
  const slots = Array.from({length: HOURS_SHOWN}, (_, hour) => [
    enough && box[hour] > 0 && {kind: 'box', height: heightOf(box[hour])},
    enough && disk[hour] > 0 && {kind: 'disk', height: heightOf(disk[hour])},
  ].filter(Boolean))
  const scale = scaleSteps(top).map((celsius) => ({celsius, bottom: heightOf(celsius)}))
  return {enough, slots, scale, hours: hourLabels(clock)}
}

const chartTop = (readings) => {
  const highest = Math.max(0, ...readings)
  const rounded = Math.ceil(highest / CHART_TOP_STEP) * CHART_TOP_STEP
  return Math.min(CHART_HIGHEST_TOP, Math.max(CHART_LOWEST_TOP, rounded))
}

const clamp = (celsius, top) => Math.min(top, Math.max(CHART_LOWEST, celsius))

const scaleSteps = (top) => Array.from(
  {length: Math.floor((top - CHART_LOWEST) / CHART_SCALE_STEP) + 1},
  (_, step) => CHART_LOWEST + step * CHART_SCALE_STEP)

const hourLabels = (clock) => {
  const now = new Date()
  return Array.from({length: HOURS_SHOWN / HOUR_LABEL_STEP + 1}, (_, step) => {
    if (step === HOURS_SHOWN / HOUR_LABEL_STEP) return 'Now'
    const moment = now.getTime() / 1000 - (HOURS_SHOWN - step * HOUR_LABEL_STEP) * HOUR
    return timeText(Math.floor(moment / HOUR) * HOUR, clock, true)
  })
}

const uptimeText = (seconds) => {
  const days = Math.floor(seconds / (24 * HOUR))
  if (days) return countText(days, 'day')
  const hours = Math.floor(seconds / HOUR)
  return hours ? countText(hours, 'hour') : 'under an hour'
}
