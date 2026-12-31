const fs = require('node:fs')
const path = require('node:path')

const version = fs.readFileSync(path.join(__dirname, 'build', 'version.txt'), 'utf8').trim()

const plainNamesByArchName = {
  'Freetvbox-Installer-Mac-arm64.dmg': 'Freetvbox-Installer-Mac-Apple-silicon.dmg',
  'Freetvbox-Installer-Mac-x64.dmg': 'Freetvbox-Installer-Mac-Intel.dmg'
}

module.exports = {
  appId: 'io.github.euphuzadan.mightybox-installer',
  productName: 'MightyBox Installer',
  copyright: 'Copyright © James Furey. GPL-3.0-or-later. An independent project, not made, ' +
    'endorsed, or supported by Fetch TV.',
  directories: {output: '../build/desktop-installer', buildResources: 'resources'},
  files: ['dist/**/*', 'package.json'],
  asar: true,
  electronLanguages: ['en', 'en-GB', 'en_GB'],
  extraMetadata: {main: 'dist/main.mjs', version},
  publish: null,
  electronFuses: {
    runAsNode: false,
    enableCookieEncryption: true,
    enableNodeOptionsEnvironmentVariable: false,
    onlyLoadAppFromAsar: true,
    loadBrowserProcessSpecificV8Snapshot: false
  },
  mac: {
    target: [{target: 'dmg', arch: ['arm64', 'x64']}],
    icon: 'resources/icon.png',
    identity: '-',
    hardenedRuntime: false,
    gatekeeperAssess: false,
    category: 'public.app-category.utilities',
    extendInfo: {
      NSLocalNetworkUsageDescription: 'MightyBox Installer looks for your Fetch box on your ' +
        'home network and installs MightyBox on it.'
    }
  },
  dmg: {
    sign: false,
    format: 'ULFO',
    title: 'MightyBox Installer ${version}',
    artifactName: 'Freetvbox-Installer-Mac-${arch}.${ext}'
  },
  win: {
    target: [{target: 'nsis', arch: ['x64']}],
    icon: 'resources/icon.png',
    signAndEditExecutable: process.platform === 'win32'
  },
  nsis: {
    oneClick: true,
    perMachine: false,
    deleteAppDataOnUninstall: false,
    shortcutName: 'MightyBox Installer',
    artifactName: 'Freetvbox-Installer-Windows.${ext}'
  },
  afterAllArtifactBuild: ({artifactPaths}) => {
    artifactPaths.forEach(renameToPlainName)
    return []
  }
}

const renameToPlainName = (artifactPath) => {
  const plainName = plainNamesByArchName[path.basename(artifactPath)]
  if (!plainName) return
  fs.renameSync(artifactPath, path.join(path.dirname(artifactPath), plainName))
}
