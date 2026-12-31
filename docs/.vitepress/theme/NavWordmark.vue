<script setup>
import { computed } from 'vue'
import { useData } from 'vitepress'

const { frontmatter } = useData()
const isHome = computed(() => frontmatter.value.layout === 'home')
</script>

<template>
  <span class="ftv-nav-wordmark">
    <span v-if="isHome" class="ftv-mark" role="img" aria-label="MightyBox"><i></i><i></i><i></i></span>
    <span v-else class="ftv-wordmark" role="img" aria-label="MightyBox">
      <span class="ftv-wordmark-free" aria-hidden="true">Mighty</span><span class="ftv-wordmark-box" aria-hidden="true">Box</span>
    </span>
  </span>
</template>
