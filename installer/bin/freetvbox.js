#!/usr/bin/env node
import metadata from '../package.json' with {type: 'json'}

// Keep this entry point independent of the installer, saved logins and device discovery.
const preview = 'MightyBox source preview'
const refusal = 'All device commands are disabled. See installer/README.md for the review instructions.'
const args = process.argv.slice(2)

if (!args.length || (args.length === 1 && ['--help', '-h', 'help'].includes(args[0]))) {
  console.log(`${preview}\n${refusal}\n\nUsage: freetvbox --help | --version`)
} else if (args.length === 1 && ['--version', '-v'].includes(args[0])) {
  console.log(metadata.version)
} else {
  console.error(`${preview}. ${refusal}`)
  process.exitCode = 1
}
