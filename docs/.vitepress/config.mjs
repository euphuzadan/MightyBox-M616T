import { readdirSync } from 'node:fs'
import { fileURLToPath } from 'node:url'
import { defineConfig } from 'vitepress'
import { keepLastWordsTogether } from './keepLastWordsTogether.js'
import {
  colourKeyDots, hideContentsList, keepPathArrowsOffLineStarts, scrollTablesInFrame,
  wrapCommandsAtSlashes, wrapLongCodeInTables
} from './markdownRules.js'
import { sourceCards } from './sourceCards.js'

const repo = 'https://github.com/furey/freetvbox'
const site = 'https://furey.github.io/freetvbox/'
const docsRoot = fileURLToPath(new URL('..', import.meta.url))

const sidebar = [
  {
    text: 'Start here',
    items: [
      { text: 'What Freetvbox is', link: '/overview' },
      { text: 'Install', link: '/install' },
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
      { text: 'Forks', link: '/forks' },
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

const pageUrl = (relativePath) => {
  const path = relativePath.replace(/(^|\/)index\.md$/, '$1').replace(/\.md$/, '')
  return `${site}${path}`
}

const socialTitle = ({ pageData, siteData }) => {
  const isHome = pageData.frontmatter.layout === 'home'
  return isHome || !pageData.title ? siteData.title : `${pageData.title} | ${siteData.title}`
}

const socialHead = ({ pageData, siteData }) => {
  const title = socialTitle({ pageData, siteData })
  const description = pageData.description || siteData.description
  const url = pageUrl(pageData.relativePath)
  const image = `${site}social/default.jpg`
  const imageAlt = 'Freetvbox: free-to-air TV on your old Fetch box, with its menu on a TV'
  return [
    ['link', { rel: 'canonical', href: url }],
    ['meta', { property: 'og:type', content: 'website' }],
    ['meta', { property: 'og:site_name', content: siteData.title }],
    ['meta', { property: 'og:locale', content: 'en_AU' }],
    ['meta', { property: 'og:url', content: url }],
    ['meta', { property: 'og:title', content: title }],
    ['meta', { property: 'og:description', content: description }],
    ['meta', { property: 'og:image', content: image }],
    ['meta', { property: 'og:image:type', content: 'image/jpeg' }],
    ['meta', { property: 'og:image:width', content: '1200' }],
    ['meta', { property: 'og:image:height', content: '630' }],
    ['meta', { property: 'og:image:alt', content: imageAlt }],
    ['meta', { name: 'twitter:card', content: 'summary_large_image' }],
    ['meta', { name: 'twitter:title', content: title }],
    ['meta', { name: 'twitter:description', content: description }],
    ['meta', { name: 'twitter:image', content: image }],
    ['meta', { name: 'twitter:image:alt', content: imageAlt }]
  ]
}

export default defineConfig({
  base: '/freetvbox/',
  lang: 'en-AU',
  title: 'Freetvbox',
  description:
    'Turn an old Fetch Mighty set-top box into a free-to-air TV box: Live TV, a TV guide, four-tuner recording, games, voice search and a web app.',
  appearance: 'dark',
  cleanUrls: true,
  lastUpdated: true,
  metaChunk: true,
  sitemap: { hostname: site },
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
      md.core.ruler.before('normalize', 'strip-alert-title-br', (state) => {
        state.src = state.src.replace(
          /(\[!(?:NOTE|TIP|IMPORTANT|WARNING|CAUTION)\])<br\s*\/?>/g,
          '$1'
        )
      })
    }
  },

  head: [
    ['link', { rel: 'icon', type: 'image/svg+xml', href: '/freetvbox/favicon.svg' }],
    ['meta', { name: 'theme-color', content: '#0b1117' }]
  ],

  transformPageData: withUnbrokenFeatureEndings,

  transformHead: ({ pageData, siteData }) => socialHead({ pageData, siteData }),

  themeConfig: {
    siteTitle: 'Freetvbox',

    nav: [{ text: 'Install', link: '/install' }],

    sidebar,

    outline: { level: [2, 3], label: 'On this page' },

    socialLinks: [{ icon: 'github', link: repo }],

    editLink: {
      pattern: `${repo}/edit/main/docs/:path`,
      text: 'Edit this page on GitHub'
    },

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
      message: 'GPL-3.0. Not affiliated with or endorsed by Fetch TV or Telstra.<span class="footer-fineprint">Programme titles in screenshots are sample data for demonstration only.</span>',
      copyright: `<a href="${repo}">Source on GitHub</a>`
    }
  }
})
