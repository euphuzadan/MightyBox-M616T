import {test} from 'node:test'
import assert from 'node:assert/strict'
import {readFileSync} from 'node:fs'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

const web = path.join(path.dirname(fileURLToPath(import.meta.url)), '../web')
const read = (name) => readFileSync(path.join(web, name), 'utf8')

const embeddedPaths = () => {
  const script = readFileSync(path.join(web, '../embed-assets.sh'), 'utf8')
  return new Set([...script.matchAll(/^ {2}(\/\S*) \S+/gm)].map(([, route]) => route))
}

const LOCAL_URL = /(?:href|src)="(\/[^"#?]*)"|url\(["'](\/[^"')]+)["']|from '(\.{0,2}\/[^']+)'/g

const localUrls = (text, from = '/') => [...text.matchAll(LOCAL_URL)]
  .map(([, attribute, cssUrl, module]) =>
    attribute ?? cssUrl ?? path.posix.resolve(path.posix.dirname(from), module))

const manifestIcons = () => JSON.parse(read('manifest.webmanifest')).icons.map(({src}) => src)

const servedByApi = (route) => route.startsWith('/media/') || route.startsWith('/api/')

const withImports = (routes, seen = new Set()) => {
  const fresh = routes.filter((route) => !seen.has(route))
  if (!fresh.length) return seen
  fresh.forEach((route) => seen.add(route))
  const imported = fresh
    .filter((route) => route.endsWith('.js'))
    .flatMap((route) => localUrls(read(route.slice(1)), route))
  return withImports(imported, seen)
}

const everyReference = () => {
  const pages = ['index.html', 'api.html', 'style.css', 'api-page.css']
  const routes = [...pages.flatMap((name) => localUrls(read(name))), ...manifestIcons()]
  return [...withImports(routes)].filter((route) => !servedByApi(route))
}

test('every file the web app pages, scripts and manifest use is embedded in the server', () => {
  const embedded = embeddedPaths()
  const missing = everyReference().filter((route) => !embedded.has(route))
  assert.deepEqual(missing, [])
})

test('the browser and installed companion identify MightyBox', () => {
  const index = read('index.html')
  assert.match(index, /<title>MightyBox<\/title>/)
  assert.match(index, /name="apple-mobile-web-app-title" content="MightyBox"/)
  assert.match(index, /class="page-brand"[^>]*aria-label="MightyBox"/)
  assert.match(read('api.html'), /<title>API reference \| MightyBox<\/title>/)
  const manifest = JSON.parse(read('manifest.webmanifest'))
  assert.equal(manifest.name, 'MightyBox')
  assert.equal(manifest.short_name, 'MightyBox')
})

test('About distinguishes the source preview and credits the original project', () => {
  const about = read('index.html').match(/<section[^>]*id="about"[^>]*>(.*?)<\/section>/s)[1]
  assert.match(about, /MightyBox\s+<span[^>]*id="about-version"/)
  assert.match(about, /Fork by @euphuzadan/)
  assert.match(about, /Based on Freetvbox by James Furey/)
  assert.match(about, /href="https:\/\/github\.com\/furey\/freetvbox"/)
  assert.match(about, />RC3 source preview only\. No signed installer or automatic updates are available\./)
  assert.match(about, /GPL-3\.0/)
})

test('each installed app icon is a PNG of the size advertised in the manifest', () => {
  const {icons} = JSON.parse(read('manifest.webmanifest'))
  for (const {src, sizes} of icons) {
    const png = readFileSync(path.join(web, src))
    assert.equal(png.subarray(0, 8).toString('hex'), '89504e470d0a1a0a', src)
    assert.equal(`${png.readUInt32BE(16)}x${png.readUInt32BE(20)}`, sizes, src)
  }
})
