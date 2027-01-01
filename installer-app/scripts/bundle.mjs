import fs from 'node:fs/promises'
import path from 'node:path'
import {fileURLToPath} from 'node:url'
import {parseArgs} from 'node:util'

const appRoot = path.dirname(path.dirname(fileURLToPath(import.meta.url)))
const repoRoot = path.dirname(appRoot)
const distDir = path.join(appRoot, 'dist')
const buildDir = path.join(appRoot, 'build')

const main = async () => {
  const {values} = parseArgs({options: {'no-payload': {type: 'boolean'}}})
  if (!values['no-payload']) {
    console.error('Desktop installer builds are disabled in the MightyBox source preview. ' +
      'Use --no-payload for the simulator.')
    process.exitCode = 1
    return
  }
  const version = process.env.VERSION || await freetvboxdVersion()
  if (!/^[1-9]\d*\.\d+\.\d+-mighty$/.test(version) || version.length > 15) {
    console.error('Use a MightyBox version such as 1.0.16-mighty, at most 15 characters.')
    process.exitCode = 1
    return
  }
  const {build} = await import('esbuild')
  await fs.rm(distDir, {recursive: true, force: true})
  await fs.mkdir(distDir, {recursive: true})
  await fs.mkdir(buildDir, {recursive: true})
  await bundleMain({version, build})
  await bundleRenderer(build)
  await fs.copyFile(path.join(appRoot, 'src', 'preload.cjs'), path.join(distDir, 'preload.cjs'))
  await fs.writeFile(path.join(buildDir, 'version.txt'), `${version}\n`)
  console.log(`Bundled MightyBox Installer ${version} for simulation only`)
}

const freetvboxdVersion = async () => {
  const source = await fs.readFile(path.join(repoRoot, 'freetvboxd', 'freetvboxd.c'), 'utf8')
  const version = /^#define FREETVBOXD_VERSION "(.*)"/m.exec(source)?.[1]
  if (!version) throw new Error('No FREETVBOXD_VERSION in freetvboxd/freetvboxd.c; set VERSION.')
  return version
}

const bundleMain = async ({version, build}) => {
  await build({
    entryPoints: [path.join(appRoot, 'src', 'main.js')],
    outfile: path.join(distDir, 'main.mjs'),
    bundle: true,
    platform: 'node',
    format: 'esm',
    target: 'node22',
    external: ['electron'],
    define: {APP_VERSION: JSON.stringify(version)},
    banner: {js: "import {createRequire as freetvboxCreateRequire} from 'node:module'; " +
      'const require = freetvboxCreateRequire(import.meta.url);'},
    legalComments: 'none',
    logLevel: 'warning'
  })
}

const bundleRenderer = async (build) => {
  const source = path.join(appRoot, 'src', 'renderer')
  const target = path.join(distDir, 'renderer')
  await fs.mkdir(target, {recursive: true})
  await build({
    entryPoints: [path.join(source, 'app.js')],
    outfile: path.join(target, 'app.js'),
    bundle: true,
    platform: 'browser',
    format: 'esm',
    target: 'chrome140',
    legalComments: 'none',
    logLevel: 'warning'
  })
  await fs.copyFile(path.join(source, 'index.html'), path.join(target, 'index.html'))
  await fs.copyFile(path.join(source, 'styles.css'), path.join(target, 'styles.css'))
  await fs.cp(path.join(source, 'fonts'), path.join(target, 'fonts'), {recursive: true})
  await fs.cp(path.join(source, 'audio'), path.join(target, 'audio'), {recursive: true})
}

await main()
