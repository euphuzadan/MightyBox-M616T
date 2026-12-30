import {computed, createApp, ref, watch, watchEffect}
  from '/vendor/vue.runtime.esm-browser.prod.js'
import {$, toast} from '../dom.js'
import {countText} from '../format.js'
import {playOnTv} from '../on-tv.js'
import {PLAYLIST_BYTES, PLAYLIST_LIMIT} from '../playlist.js'
import {addChecked, addChosen, addStore, canAdd, checkAddress, confirmDelete, editAddress, initialsOf,
  itemText, kindOf, lastCheckText, logoAddress, movedTo, openPlaylist, pictureText,
  playlistStore, recheck, resetAdd, saveLogo, saveOrder, saveStream, stateText,
  stopPlaylist, streamsOf, streamsStore, toneOf, tryOnTv} from '../streams.js'
import {settingsStore} from '../stores/settings.js'
import {ExactText} from './exact-text.js'
import {CheckIcon, GripIcon} from './icons.js'

export const mountStreamsView = (target) => createApp(StreamsView).mount(target)

const NOTICE = 'Add only streams that their owner offers free to the\u00a0public.'

const clockOf = () => settingsStore.values?.clock

const StreamLogo = {
  props: {name: String, tone: String, picture: String, large: Boolean},
  template: `
    <span :class="['stream-logo', tone, {large, pictured: picture}]" aria-hidden="true">
      <img v-if="picture" :src="picture" alt="">
      <template v-else>{{ initials }}</template>
    </span>
  `,
  setup: (props) => ({initials: computed(() => initialsOf(props.name ?? ''))}),
}

const LogoField = {
  components: {StreamLogo},
  props: {name: String, tone: String, picture: String},
  emits: ['choose', 'remove'],
  template: `
    <span class="field-label stream-logo-label">Logo</span>
    <div class="stream-logo-row">
      <stream-logo large :name="name" :tone="tone" :picture="picture" />
      <input ref="picker" type="file" accept="image/png,image/jpeg,image/webp,image/gif" hidden
        aria-label="Logo picture" @change="choose($event.target)">
      <button class="small-button" type="button" @click="picker.click()">Choose a picture</button>
      <button class="small-button" type="button" :disabled="!picture"
        @click="$emit('remove')">Remove</button>
    </div>
  `,
  setup(props, {emit}) {
    const picker = ref(null)
    const choose = async (field) => {
      const [file] = field.files
      field.value = ''
      if (!file) return
      try {
        emit('choose', await pictureText(file))
      } catch (error) {
        toast(error.message)
      }
    }
    return {picker, choose}
  },
}

const StreamList = {
  components: {GripIcon, StreamLogo},
  template: `
    <p v-if="store.problem && !store.loaded" class="detail">{{ store.problem }}</p>
    <template v-else-if="store.loaded && !store.list.length">
      <section class="card">
        <h2>No streams yet</h2>
        <p class="detail">Add internet radio stations and TV channels by their address, or from a
          playlist file. They show in Radio and Live TV on the TV.</p>
        <a class="button primary" href="#settings/streams/add">Add a stream</a>
      </section>
      <p class="detail stream-note">{{ notice }}</p>
    </template>
    <template v-else-if="store.loaded">
      <div class="segments stream-kinds" role="group" aria-label="Kind of stream">
        <button v-for="[key, label] in kinds" :key="key" class="side-tab" type="button"
          :aria-pressed="kind === key" @click="kind = key">{{ label }}
          {{ countOf(key) }}</button>
      </div>
      <section v-if="shown.length" ref="card" class="card stream-list">
        <div v-for="stream in shown" :key="stream.id"
          :class="['stream-row', {lifted: stream.id === lifted}]" :data-id="stream.id">
          <button class="stream-grip" type="button" :aria-label="'Move ' + stream.name"
            @pointerdown="lift($event, stream.id)" @pointermove="drag" @pointerup="drop"
            @pointercancel="cancel" @keydown.up.prevent="step(stream.id, -1)"
            @keydown.down.prevent="step(stream.id, 1)"><grip-icon /></button>
          <a class="stream-link" :href="'#settings/streams/' + stream.id">
            <stream-logo :name="stream.name" :tone="toneOf(stream.id)"
              :picture="logoAddress(stream)" />
            <span class="stream-text">
              <span class="stream-name">{{ stream.name }}</span>
              <span :class="['stream-state', {warning: stream.state === 'silent'}]">{{
                rowText(stream) }}</span>
            </span>
            <svg viewBox="0 0 24 24" class="index-chevron" aria-hidden="true"><path
              d="M9 6l6 6-6 6"/></svg>
          </a>
        </div>
      </section>
      <p v-else class="detail stream-none">{{ kind === 'radio' ? 'No radio streams.'
        : 'No TV streams.' }}</p>
      <a class="button primary" href="#settings/streams/add">Add a stream</a>
      <p v-if="store.list.length" class="detail stream-note">Drag <grip-icon class="inline-grip" />
        to change the order. Your streams show in Radio and Live TV on the TV, after the channels
        from the&nbsp;aerial.</p>
    </template>
  `,
  setup() {
    const store = streamsStore
    const chosenKind = ref(null)
    const card = ref(null)
    const lifted = ref(null)
    const dragged = ref(null)
    const countOf = (key) => streamsOf(store.list, key).length
    const kind = computed({get: () => chosenKind.value ?? (countOf('radio') || !countOf('tv')
      ? 'radio'
      : 'tv'), set: (value) => { chosenKind.value = value }})
    const shown = computed(() => dragged.value ?? streamsOf(store.list, kind.value))
    const rowText = (stream) => [stream.number, stateText(stream, clockOf())].filter(Boolean)
      .join(' · ')
    const lift = (event, id) => {
      if (event.button) return
      event.currentTarget.setPointerCapture(event.pointerId)
      lifted.value = id
      dragged.value = shown.value
    }
    const drag = (event) => {
      if (!lifted.value) return
      const rows = [...card.value.querySelectorAll('.stream-row')]
        .filter((row) => row.dataset.id !== lifted.value)
      const before = rows.filter((row) => middleOf(row) < event.clientY).length
      dragged.value = movedTo({list: dragged.value, id: lifted.value, before})
    }
    const cancel = () => {
      lifted.value = null
      dragged.value = null
    }
    const save = (list) => {
      const changed = list.some(({id}, index) =>
        id !== streamsOf(store.list, kind.value)[index]?.id)
      return changed ? saveOrder({kind: kind.value, list}) : null
    }
    const drop = () => {
      const list = dragged.value
      cancel()
      if (list) save(list)
    }
    const step = (id, by) => {
      const list = shown.value
      const at = list.findIndex((stream) => stream.id === id)
      const before = Math.min(list.length - 1, Math.max(0, at + by))
      save(movedTo({list, id, before}))
    }
    return {store, kind, kinds: [['radio', 'Radio'], ['tv', 'TV']], countOf, shown, card, lifted,
      lift, drag, drop, cancel, step, rowText, toneOf, logoAddress, notice: NOTICE}
  },
}

const middleOf = (row) => {
  const {top, height} = row.getBoundingClientRect()
  return top + height / 2
}

const AddStream = {
  components: {CheckIcon, ExactText, LogoField},
  template: `
    <section class="card">
      <form class="stream-fields" @submit.prevent="checkAddress">
        <label class="field-label" for="stream-address">Address of the stream or playlist</label>
        <input class="text-input" id="stream-address" type="url" inputmode="url"
          placeholder="https://" autocomplete="off" autocapitalize="off" autocorrect="off"
          spellcheck="false" maxlength="1024" :value="store.address" :readonly="store.checking"
          @input="editAddress($event.target.value)">
        <button class="button primary" type="submit" :disabled="store.checking">
          <span v-if="store.checking" class="button-spinner" aria-hidden="true"></span>{{
            store.checking ? 'Checking' : 'Check' }}</button>
      </form>
    </section>
    <div role="status">
      <section v-if="refusal" class="card">
        <p class="stream-refused">This address doesn't play</p>
        <p class="detail"><exact-text :text="refusal" /></p>
      </section>
      <section v-else-if="store.result" class="card">
        <p class="stream-plays"><check-icon />This {{ radio ? 'radio' : 'TV' }} stream plays</p>
        <div class="stream-fields">
          <label class="field-label" for="stream-name">Name</label>
          <input class="text-input" id="stream-name" autocomplete="off" maxlength="63"
            v-model="store.name">
          <logo-field :name="store.name" :picture="picture" @choose="(text) => store.logo = text"
            @remove="store.logo = ''" />
        </div>
        <button class="button primary" type="button" :disabled="store.busy || !store.name.trim()"
          @click="addChecked">Add to {{ radio ? 'Radio' : 'Live TV' }}</button>
        <button class="button quiet" type="button" :disabled="!store.name.trim()"
          @click="tryIt">Play on the TV</button>
      </section>
    </div>
    <section v-if="!refusal && !store.result" class="card">
      <h2>From a file</h2>
      <p class="detail">A playlist file (<span class="exact-text">.m3u</span>) can add many
        streams at once.</p>
      <input ref="picker" type="file" accept=".m3u,.m3u8,.pls,audio/x-mpegurl,audio/x-scpls" hidden
        aria-label="Playlist file" @change="chooseFile($event.target)">
      <button class="button quiet" type="button" @click="picker.click()">Choose a playlist
        file</button>
    </section>
    <p class="detail stream-note">{{ notice }}</p>
  `,
  setup() {
    const store = addStore
    const picker = ref(null)
    const radio = computed(() => store.result?.kind === 'radio')
    const refusal = computed(() => store.problem ||
      (store.result && !store.result.plays ? store.result.reason : ''))
    const picture = computed(() => store.logo ? `data:image/png;base64,${store.logo}` : '')
    const tryIt = () => tryOnTv({name: store.name.trim(), address: store.address,
      radio: radio.value})
    const chooseFile = async (field) => {
      const [file] = field.files
      field.value = ''
      if (!file) return
      const text = file.size <= PLAYLIST_BYTES ? await file.text().catch(() => '') : ''
      if (!openPlaylist({title: file.name, text})) toast('That file has no streams.')
    }
    return {store, picker, radio, refusal, picture, tryIt, chooseFile, editAddress, checkAddress,
      addChecked, notice: NOTICE}
  },
}

const AddPlaylist = {
  components: {CheckIcon},
  template: `
    <template v-if="store.items.length">
      <div class="list-head">
        <p class="summary">{{ summary }}</p>
        <button class="button quiet head-button" type="button" @click="toggleAll">{{
          chosen ? 'Select none' : 'Select all' }}</button>
      </div>
      <p v-if="store.total > store.items.length" class="detail">Only the first {{ limit }} of
        {{ store.total }} streams are shown.</p>
      <section class="card stream-list">
        <label v-for="item in store.items" :key="item.address" class="stream-row stream-pick">
          <input class="visually-hidden" type="checkbox" v-model="item.chosen"
            :disabled="!canAdd(item)">
          <span class="stream-mark" aria-hidden="true"><check-icon v-if="item.chosen" /></span>
          <span class="stream-text">
            <span class="stream-name">{{ item.name }}</span>
            <span :class="['stream-state', {warning: item.state === 'silent'}]">{{
              itemText(item) }}</span>
          </span>
        </label>
      </section>
      <button class="button primary" type="button" :disabled="!chosen || store.busy"
        @click="addChosen">Add {{ countText(chosen, 'stream') }}</button>
      <p class="detail stream-note">{{ notice }}</p>
    </template>
  `,
  setup() {
    const store = playlistStore
    const chosen = computed(() => store.items.filter((item) => item.chosen).length)
    const summary = computed(() => `${store.title} · ${countText(store.total, 'stream')}`)
    const toggleAll = () => {
      const wanted = !chosen.value
      for (const item of store.items) item.chosen = wanted && canAdd(item)
    }
    return {store, chosen, summary, toggleAll, itemText, canAdd, addChosen, countText,
      limit: PLAYLIST_LIMIT, notice: NOTICE}
  },
}

const EditStream = {
  components: {LogoField},
  props: {stream: {type: Object, required: true}},
  template: `
    <section class="card">
      <form class="stream-fields" @submit.prevent="save">
        <label class="field-label" for="edit-name">Name</label>
        <input class="text-input" id="edit-name" autocomplete="off" maxlength="63" v-model="name">
        <logo-field :name="name" :tone="toneOf(stream.id)" :picture="logoAddress(stream)"
          @choose="(text) => saveLogo(stream.id, text)" @remove="saveLogo(stream.id, '')" />
        <label class="field-label stream-address-label" for="edit-address">Address</label>
        <input class="text-input" id="edit-address" type="url" inputmode="url" autocomplete="off"
          autocapitalize="off" autocorrect="off" spellcheck="false" maxlength="1024"
          v-model="address">
        <button class="button primary" type="submit"
          :disabled="busy || !name.trim() || !address.trim()">Save</button>
      </form>
    </section>
    <section class="card stream-facts">
      <div class="row"><span class="row-label">Channel number</span><span class="row-value">{{
        stream.number }}</span></div>
      <div class="row"><span class="row-label">Last check</span><span class="row-value">{{
        checking ? 'Checking' : lastCheck }}</span></div>
      <button class="button quiet" type="button" :disabled="checking" @click="checkAgain">Check
        again</button>
      <button class="button quiet" type="button" @click="play">Play on the TV</button>
      <button class="button danger" type="button" @click="confirmDelete(stream)">Delete</button>
    </section>
  `,
  setup(props) {
    const name = ref(props.stream.name)
    const address = ref(props.stream.address)
    const busy = ref(false)
    const checking = ref(false)
    const lastCheck = computed(() => lastCheckText(props.stream, clockOf()))
    const save = async () => {
      busy.value = true
      await saveStream({id: props.stream.id, name: name.value, address: address.value})
      busy.value = false
    }
    const checkAgain = async () => {
      checking.value = true
      await recheck(props.stream.id)
      checking.value = false
    }
    const play = () => playOnTv({channel: props.stream.id, name: props.stream.name})
    return {name, address, busy, checking, lastCheck, save, checkAgain, play, confirmDelete,
      saveLogo, toneOf, logoAddress}
  },
}

const StreamsView = {
  components: {AddPlaylist, AddStream, EditStream, StreamList},
  template: `
    <template v-if="sub !== null">
      <add-stream v-if="sub === 'add'" />
      <add-playlist v-else-if="sub === 'playlist' && playlist.items.length" />
      <edit-stream v-else-if="stream" :key="stream.id" :stream="stream" />
      <stream-list v-else />
    </template>
  `,
  setup() {
    const sub = computed(() => settingsStore.page.key === 'streams'
      ? settingsStore.page.sub ?? ''
      : null)
    const stream = computed(() => streamsStore.list.find(({id}) => id === sub.value))
    const gone = computed(() => sub.value === 'playlist'
      ? !playlistStore.items.length
      : Boolean(sub.value) && sub.value !== 'add' && streamsStore.loaded && !stream.value)
    watchEffect(() => {
      const {key} = settingsStore.page
      if (key === 'streams' && stream.value) $('settings-title').textContent = stream.value.name
    }, {flush: 'post'})
    watch(gone, (isGone) => { if (isGone) location.hash = '#settings/streams' },
      {immediate: true})
    watch(sub, (now, before) => {
      if (before === 'playlist') stopPlaylist()
      if (before === 'add' && now !== 'playlist' && !addStore.checking) resetAdd()
    })
    return {sub, stream, playlist: playlistStore}
  },
}
