import { existsSync, readdirSync } from 'node:fs'
import { fileURLToPath } from 'node:url'
import { defineConfig } from 'vitepress'
import { keepLastWordsTogether } from './keepLastWordsTogether.js'
import {
  colourKeyDots, hideContentsList, keepPathArrowsOffLineStarts, scrollTablesInFrame,
  wrapCommandsAtSlashes, wrapLongCodeInTables
} from './markdownRules.js'
import { sourceCards } from './sourceCards.js'

const docsRoot = fileURLToPath(new URL('..', import.meta.url))

// A source checkout omits the generated upstream screenshots and films.
// Keep their descriptions readable without loading another project's media.
const localMedia = (path) => existsSync(docsRoot + 'public/' + path)
const describeMissingMedia = (source) => source
  .replace(/^!\[([^\]]+)\]\(\/(screens\/[\w./-]+)\)$/gm,
    (line, alt, path) => localMedia(path) ? line : '*' + alt + '*')
  .replace(/<img src="\/(screens\/[\w./-]+)" [^>]*alt="([^"]*)">/g,
    (tag, path, alt) => localMedia(path) ? tag : '<em>' + alt + '</em>')
  .replace(/^<FilmPlayer name="([\w-]+)" label="([^"]+)" \/>$/gm,
    (tag, name, label) => localMedia('media/' + name + '.mp4') ? tag : '*Video omitted — ' + label + '.*')

const sidebar = [
  {
    text: 'MightyBox RC5',
    items: [
      { text: 'Source preview', link: '/preview' },
      { text: 'Controllers', link: '/controllers' },
      { text: 'Network saves', link: '/network-saves' },
      { text: 'Tuner relay', link: '/relay' },
      { text: 'Forks', link: '/forks' }
    ]
  },
  {
    text: 'Freetvbox reference',
    items: [
      { text: 'What Freetvbox is', link: '/overview' },
      { text: 'Upstream installer', link: '/install' },
      { text: 'Service Mode', link: '/service-mode' },
      { text: 'First-run setup', link: '/first-run' },
      { text: 'Move from PhoenixDVR', link: '/from-phoenix' }
    ]
  },
  {
    text: 'Watch and record',
    items: [
      { text: 'Menu and remote', link: '/using' },
      { text: 'Live TV', link: '/live-tv' },
      { text: 'TV guide', link: '/tv-guide' },
      { text: 'Recordings', link: '/recordings' },
      { text: 'Channels and favourites', link: '/channels' },
      { text: 'Radio and streams', link: '/your-streams' },
      { text: 'Your media', link: '/your-media' },
      { text: 'Search and voice', link: '/search-and-voice' },
      { text: 'Games', link: '/games' }
    ]
  },
  {
    text: 'Set it up',
    items: [
      { text: 'Settings', link: '/settings' },
      { text: 'Remotes', link: '/remotes' },
      { text: 'TV power', link: '/tv-power' },
      { text: 'Kids menu', link: '/kids' },
      { text: 'Parental controls and PIN', link: '/parental-controls' }
    ]
  },
  {
    text: 'Phone and other screens',
    items: [
      { text: 'Web app', link: '/using-web-app' },
      { text: 'Away from home', link: '/away-from-home' },
      { text: 'Watch on other screens', link: '/other-screens' },
      { text: 'Use with Freetvarr', link: '/freetvarr' }
    ]
  },
  {
    text: 'Help',
    items: [
      { text: 'Troubleshooting', link: '/troubleshooting' },
      { text: 'FAQ', link: '/faq' },
      { text: 'Updates', link: '/updates' },
      { text: 'Back up and restore', link: '/backup' },
      { text: 'Reset settings', link: '/reset-settings' },
      { text: 'Failed hard drive', link: '/hard-drive' },
      { text: 'Uninstall', link: '/uninstall' },
      { text: 'Command line', link: '/command-line' }
    ]
  },
  {
    text: 'For developers',
    items: [
      { text: 'Developer tools', link: '/developer-tools' },
      { text: 'MCP server', link: '/mcp-server' },
      { text: 'HTTP API', link: '/http-api' },
      { text: 'SSH access', link: '/developer-mode' },
      { text: 'Building and deploying', link: '/building' }
    ]
  },
  {
    text: 'About',
    items: [{ text: 'Licences', link: '/licences' }]
  }
]

const publishedPages = new Set([
  'index.md',
  ...sidebar.flatMap((group) => group.items.map((item) => `${item.link.slice(1)}.md`))
])

const isSkippedFolder = (name) => name.startsWith('.') || name === 'node_modules' || name === 'public'

const markdownFiles = (folder, prefix = '') =>
  readdirSync(folder, { withFileTypes: true }).flatMap((entry) => {
    const path = `${prefix}${entry.name}`
    if (entry.isDirectory()) {
      return isSkippedFolder(entry.name) ? [] : markdownFiles(`${folder}/${entry.name}`, `${path}/`)
    }
    return path.endsWith('.md') ? [path] : []
  })

const unpublishedPages = markdownFiles(docsRoot).filter((path) => !publishedPages.has(path))

const keepLastWordOnLine = (text) => text?.replace(/ (\S+)\s*$/, '\u00a0$1')

const withUnbrokenFeatureEndings = (pageData) => {
  const { features } = pageData.frontmatter
  if (!features) return
  pageData.frontmatter.features = features.map((feature) => ({
    ...feature,
    details: keepLastWordOnLine(feature.details)
  }))
}

export default defineConfig({
  base: '/MightyBox/',
  lang: 'en-AU',
  title: 'MightyBox',
  description:
    'MightyBox RC5 source preview for the Fetch Mighty M616T, based on Freetvbox v1.0.17.',
  appearance: 'dark',
  cleanUrls: true,
  lastUpdated: true,
  metaChunk: true,
  // The layout checker reads local preview paths from this sitemap.
  sitemap: { hostname: 'http://localhost:4173/MightyBox/' },
  scrollOffset: { selector: '.ftv-bar-ruler', padding: 16 },

  srcExclude: unpublishedPages,

  markdown: {
    codeTransformers: [wrapCommandsAtSlashes],
    config: (md) => {
      md.use(sourceCards)
      md.use(hideContentsList)
      md.use(keepPathArrowsOffLineStarts)
      md.use(keepLastWordsTogether)
      md.use(colourKeyDots)
      md.use(wrapLongCodeInTables)
      md.use(scrollTablesInFrame)
      md.core.ruler.before('block', 'local-media', (state) => {
        state.src = describeMissingMedia(state.src)
      })
      md.core.ruler.before('normalize', 'strip-alert-title-br', (state) => {
        state.src = state.src.replace(
          /(\[!(?:NOTE|TIP|IMPORTANT|WARNING|CAUTION)\])<br\s*\/?>/g,
          '$1'
        )
      })
    }
  },

  head: [
    ['link', { rel: 'icon', type: 'image/svg+xml', href: '/MightyBox/favicon.svg' }],
    ['meta', { name: 'theme-color', content: '#0b1117' }]
  ],

  transformPageData: withUnbrokenFeatureEndings,

  themeConfig: {
    siteTitle: 'MightyBox',

    nav: [{ text: 'RC5 checklist', link: '/preview' }],

    sidebar,

    outline: { level: [2, 3], label: 'On this page' },

    search: { provider: 'local' },

    lastUpdated: {
      text: 'Updated',
      formatOptions: { dateStyle: 'medium', timeStyle: 'short' }
    },

    notFound: {
      title: 'Page not found',
      quote: 'This address has no page. Use Search, or start from the home page.',
      linkText: 'Go to the home page',
      linkLabel: 'Go to the home page'
    },

    docFooter: { prev: 'Previous', next: 'Next' },

    footer: {
      message: 'MightyBox RC5 is for source review only. No supported installer or firmware is available.',
      copyright: 'Based on James Furey’s Freetvbox v1.0.17 under GPL-3.0. Independent of Fetch TV and Telstra.'
    }
  }
})
