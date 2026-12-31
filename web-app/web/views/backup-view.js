import {computed, createApp, nextTick, ref} from '/vendor/vue.runtime.esm-browser.prod.js'
import {backupStore, readBackupFile, refreshAfterDownload, restartText, restoreBackup, restoredText,
  savedText, seriesChanges} from '../backup.js'
import {toast} from '../dom.js'
import {statusStore} from '../stores/settings.js'

export const mountBackupView = (target) => createApp(BackupView).mount(target)

const BackupView = {
  template: `
    <section class="card">
      <h2>Back up</h2>
      <p class="detail">Saves a file with your settings, favourites, series recordings and remote
        buttons. Recordings stay on the box and are not in the file.</p>
      <div class="row"><span class="row-label">Last backup</span><span
        class="row-value">{{ last }}</span></div>
      <a class="button primary" href="/api/v1/backup" download=""
        @click="refreshAfterDownload">Download a backup</a>
    </section>
    <section class="card">
      <h2>Restore</h2>
      <p class="detail">Replaces the settings on this box with the ones in a backup file.
        Keep a separate copy of your original backup.</p>
      <input ref="picker" type="file" accept=".json,application/json" aria-label="Backup file"
        hidden @change="choose($event.target)">
      <button class="button quiet" type="button" @click="picker.click()">Choose a backup
        file</button>
    </section>
    <dialog ref="sheet" class="sheet restore-sheet" aria-labelledby="restore-title"
      @close="forget">
      <template v-if="result">
        <h2 id="restore-title">Backup restored</h2>
        <p v-for="change in result.changes" :key="change" class="detail">{{ change }}</p>
        <p class="detail">{{ result.restart }}</p>
        <button class="button primary" type="button" @click="sheet.close()">Done</button>
      </template>
      <template v-else-if="store.chosen">
        <h2 id="restore-title">Restore this backup?</h2>
        <p class="detail">{{ store.chosen.name }}, saved {{ chosenDate }}.</p>
        <p class="detail">It replaces the settings, favourites, series recordings and remote
          buttons on this box. MightyBox restarts.</p>
        <p class="detail">Restore is unverified in this preview.</p>
        <div class="confirm-actions">
          <button class="button quiet" type="button" :disabled="store.restoring"
            @click="sheet.close()">Cancel</button>
          <button class="button danger" type="button" :disabled="store.restoring"
            @click="restore">Restore</button>
        </div>
      </template>
    </dialog>
  `,
  setup() {
    const store = backupStore
    const picker = ref(null)
    const sheet = ref(null)
    const result = ref(null)
    const clock = computed(() => Number(statusStore.reply?.freetvboxd?.settings?.clock))
    const last = computed(() => (store.savedAt === null ? '' : savedText(store.savedAt,
      clock.value)))
    const chosenDate = computed(() => savedText(store.chosen.savedAt, clock.value))
    const choose = async (field) => {
      const [file] = field.files
      field.value = ''
      if (!file) return
      try {
        store.chosen = await readBackupFile(file)
      } catch (error) {
        return toast(error.message)
      }
      await nextTick()
      sheet.value.showModal()
    }
    const restore = async () => {
      if (store.restoring) return
      store.restoring = true
      try {
        showRestored(await restoreBackup(store.chosen))
      } catch (error) {
        sheet.value.close()
        toast(error.message)
      } finally {
        store.restoring = false
      }
    }
    const showRestored = (restored) => {
      const changes = restored ? seriesChanges(restored) : []
      if (changes.length) {
        result.value = {changes, restart: restartText(restored.restarting)}
        if (!sheet.value.open) sheet.value.showModal()
        return
      }
      sheet.value.close()
      if (restored) toast(restoredText(restored))
    }
    const forget = () => {
      store.chosen = null
      result.value = null
    }
    return {store, picker, sheet, result, last, chosenDate, choose, restore, forget,
      refreshAfterDownload}
  },
}
