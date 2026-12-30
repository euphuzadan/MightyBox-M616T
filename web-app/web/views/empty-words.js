import {onMounted, onUnmounted} from '/vendor/vue.runtime.esm-browser.prod.js'
import {followChannelScan} from '../stores/channel-scan.js'

export const EmptyWords = {
  props: {words: {type: Object, required: true}, refresh: {type: Function, required: true}},
  template: `
    <div class="empty">
      <p class="empty-title">{{ words.title }}</p>
      <div v-if="words.percent !== undefined" class="progress scan-progress" role="progressbar"
        aria-label="Channel scan" :aria-valuenow="Math.round(words.percent)">
        <span :style="{width: words.percent + '%'}"></span>
      </div>
      <p v-if="words.detail">{{ words.detail }}</p>
    </div>
  `,
  setup(props) {
    let leave = () => {}
    onMounted(() => { leave = followChannelScan(() => props.refresh()) })
    onUnmounted(() => leave())
  },
}
