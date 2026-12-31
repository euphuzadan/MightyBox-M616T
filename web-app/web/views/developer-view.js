import {computed, createApp, onMounted, onUnmounted, ref, watch, watchEffect}
  from '/vendor/vue.runtime.esm-browser.prod.js'
import {setupsFor} from '../agent-setups.js'
import {MCP_PAGE, NAME_LIMIT, agentsStore, confirmRemove, copyOrSelect, forgetNewKey,
  lastUsedText, makeKey, newKey, refreshAgents} from '../agents.js'
import {$} from '../dom.js'
import {setSettingsSummary} from '../settings.js'
import {developerSummary, onOff, pageAddress, pagesUnder} from '../settings-routes.js'
import {settingsStore, statusStore} from '../stores/settings.js'
import {ExactText} from './exact-text.js'
import {TrashIcon} from './icons.js'
import {IndexRow} from './index-row.js'

const REFRESH_MS = 10000
const GUIDE = 'https://furey.github.io/freetvbox/http-api'

export const mountDeveloperViews = () => {
  createApp(DeveloperParts).mount($('developer'))
  createApp(McpServer).mount($('mcp-server'))
  createApp(HttpApi).mount($('http-api'))
  window.addEventListener('pagehide', forgetNewKey)
}

const DeveloperParts = {
  components: {IndexRow},
  template: `
    <index-row v-for="page in pages" :key="page.key" :page="page.key" :label="page.label"
      :href="pageAddress(page)" />
  `,
  setup() {
    watchEffect(() => {
      const mcp = agentsStore.loaded && agentsStore.enabled
      if (agentsStore.loaded) setSettingsSummary('mcp-server', onOff(mcp))
      if (!statusStore.reply) return
      const ssh = statusStore.reply.freetvboxd?.developer?.enabled
      setSettingsSummary('developer', developerSummary({ssh, mcp}))
    })
    return {pages: pagesUnder('developer'), pageAddress}
  },
}

const CodeField = {
  props: {block: {type: Object, required: true}},
  template: `
    <p v-if="block.label" class="field-label code-label">{{ block.label }}</p>
    <pre ref="field" :class="['code-text', {long: lines.length > 1}]"><span
      v-for="(line, row) in lines" :key="row"
      class="code-line" :style="{paddingLeft: line.indent + 'ch'}"><span
      v-for="(part, index) in line.parts" :key="index"
      :class="{flag: part.startsWith('--')}">{{ part }}</span></span></pre>
    <button :class="['button', block.main ? 'primary' : 'quiet']" type="button"
      @click="copy">{{ block.copy }}</button>
  `,
  setup(props) {
    const field = ref(null)
    const lines = computed(() => props.block.code.split('\n').map((line) => ({
      indent: line.search(/\S/),
      parts: line.trimStart().split(/(--[a-z-]+)/).filter(Boolean),
    })))
    const copy = () => copyOrSelect({text: props.block.code, field: field.value,
      copied: props.block.copied, select: props.block.select})
    return {field, lines, copy}
  },
}

const ConnectApp = {
  components: {CodeField, ExactText},
  template: `
    <section class="card">
      <p ref="warning" class="key-warning" tabindex="-1">The key shows only once. Copy it before
        you leave this&nbsp;page.</p>
      <div class="segments setup-tabs" role="group" aria-label="App">
        <button v-for="setup in setups" :key="setup.key" class="side-tab" type="button"
          :aria-pressed="setup.key === shown.key" @click="chosen = setup.key">{{
          setup.label }}</button>
      </div>
      <div :key="shown.key" class="setup-blocks">
        <template v-for="(block, index) in shown.blocks" :key="index">
          <code-field v-if="block.code" :block="block" />
          <ol v-else-if="block.steps" class="steps">
            <li v-for="step in block.steps" :key="step"><exact-text :text="step" /></li>
          </ol>
          <p v-else class="detail"><exact-text :text="block.text" /></p>
        </template>
      </div>
    </section>
    <button class="button quiet" type="button" @click="done">Done</button>
  `,
  setup() {
    const warning = ref(null)
    const chosen = ref('claude-code')
    const setups = computed(() => setupsFor({address: location.host, key: newKey.text}))
    const shown = computed(() => setups.value.find(({key}) => key === chosen.value))
    const done = () => $('settings-back').click()
    onMounted(() => warning.value.focus({preventScroll: true}))
    return {warning, chosen, setups, shown, done}
  },
}

const McpKeys = {
  components: {TrashIcon},
  template: `
    <section v-if="store.agents.length" class="card">
      <h2>Keys</h2>
      <div v-for="agent in store.agents" :key="agent.id" class="episode">
        <div class="episode-text">
          <p class="episode-name">{{ agent.name }}</p>
          <p class="detail">{{ lastUsedText(agent.used_at, clock) }}</p>
        </div>
        <button class="icon-button" type="button" :aria-label="'Remove ' + agent.name"
          @click="confirmRemove(agent)"><trash-icon /></button>
      </div>
    </section>
    <section class="card">
      <h2>Add a key</h2>
      <p class="detail">Each AI app has its own key, so you can remove one and keep
        the&nbsp;others.</p>
      <form class="key-form" @submit.prevent="submit">
        <label class="field-label" for="agent-name">Name</label>
        <input ref="field" class="text-input" id="agent-name" autocomplete="off"
          :maxlength="nameLimit" placeholder="Claude Code on my laptop" v-model="name">
        <button class="button primary" type="submit" :disabled="busy">Make a key</button>
      </form>
    </section>
    <section class="card">
      <h2>What AI apps can do</h2>
      <p class="detail">Search the guide, book recordings, play things on the TV and check the box.
        They can't change parental controls or see a PIN.<template v-if="!store.deleteAllowed">
        Deleting recordings is off. You can allow it on the&nbsp;TV.</template></p>
    </section>
  `,
  setup() {
    const field = ref(null)
    const name = ref('')
    const busy = ref(false)
    const clock = computed(() => settingsStore.values?.clock)
    const submit = async () => {
      if (busy.value) return
      busy.value = true
      const made = await makeKey(name.value)
      busy.value = false
      if (!made) field.value?.focus()
    }
    return {store: agentsStore, field, name, busy, clock, submit, confirmRemove, lastUsedText,
      nameLimit: NAME_LIMIT}
  },
}

const McpOff = {
  template: `
    <section class="card">
      <p class="detail">Off. Turn it on on the TV first: <strong>Settings › System › Developer ›
        MCP&nbsp;server</strong>.</p>
    </section>
    <section class="card">
      <h2>What it does</h2>
      <p class="detail">Lets AI apps on your computer, such as Claude, search the guide, book
        recordings and play things on the&nbsp;TV.</p>
    </section>
  `,
}

const McpServer = {
  components: {ConnectApp, McpKeys, McpOff},
  template: `
    <template v-if="sub !== null">
      <connect-app v-if="sub === 'connect' && newKey.text" />
      <section v-else-if="!store.loaded && store.problem" class="card">
        <p class="detail">{{ store.problem }}</p>
      </section>
      <mcp-keys v-else-if="store.loaded && store.enabled" />
      <mcp-off v-else-if="store.loaded" />
    </template>
  `,
  setup() {
    const sub = computed(() => settingsStore.page.key === 'mcp-server'
      ? settingsStore.page.sub ?? ''
      : null)
    watch([() => settingsStore.page, () => newKey.text], () => {
      const onSubPage = Boolean(sub.value) && location.hash.startsWith(`${MCP_PAGE}/`)
      if (onSubPage && !newKey.text) location.replace(MCP_PAGE)
    }, {immediate: true})
    const refreshWhileShown = () => {
      if (sub.value === '' && location.hash === MCP_PAGE && !document.hidden) {
        refreshAgents().catch(() => {})
      }
    }
    let timer = 0
    onMounted(() => { timer = setInterval(refreshWhileShown, REFRESH_MS) })
    onUnmounted(() => clearInterval(timer))
    return {store: agentsStore, newKey, sub}
  },
}

const HttpApi = {
  components: {CodeField},
  template: `
    <section class="card">
      <p class="detail">Lets your own programs and scripts use the box. Each one is paired once,
        like a&nbsp;phone.</p>
      <code-field :block="address" />
    </section>
    <section class="card">
      <h2>Documentation</h2>
      <p class="detail">The API reference runs on this box. The original Freetvbox guide has
        examples for the upstream software.</p>
      <a class="button primary" href="/api">Open the reference</a>
      <a class="button quiet" :href="guide" target="_blank" rel="noopener noreferrer">Open the
        Freetvbox guide</a>
    </section>
  `,
  setup: () => ({guide: GUIDE, address: {label: 'Address', code: `${location.origin}/api/v1/`,
    copy: 'Copy the address', copied: 'Address copied',
    select: 'Select the address, then copy it.'}}),
}
