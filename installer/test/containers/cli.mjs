import './only-in-container.mjs'
import {existsSync} from 'node:fs'

// Only these two container suites provide simulated devices for CLI tests.
const reach = existsSync('/run/netns/computer') && existsSync('/box/login.sh')
const silent = process.env.FREETVBOX_HOME === '/var/tmp/computer' &&
  existsSync('/pretend/authorized_key')
const args = process.argv.slice(2).join(' ')
const permitted = (silent && args === 'find') || (reach && [
  'find', 'find --yes', 'fingerprint 10.204.236.90', 'fingerprint 10.204.236.90 --yes',
].includes(args))
if (!permitted) throw new Error('Expected a simulated box and a container test command.')

const {runCli} = await import('../cli-fixture.js')
await runCli({dispatch: (work) => work()})
