import {test} from 'node:test'
import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import {readFileSync} from 'node:fs'
import {authOf, blocksOf, curlOf, groupByTag, matchesQuery, operationsOf, sampleFromSchema}
  from '../web/api-docs.js'

const specFromYaml = (name) => JSON.parse(execFileSync('ruby', ['-ryaml', '-rjson', '-e',
  'puts JSON.generate(YAML.load_file(ARGV[0]))', `docs/api/${name}.openapi.yaml`]))

const webApp = specFromYaml('web-app')
const daemon = specFromYaml('freetvboxd')

test('the API reference identifies both MightyBox services', () => {
  assert.equal(webApp.info.title, 'MightyBox web app API')
  assert.equal(daemon.info.title, 'MightyBox daemon API')
  for (const spec of [webApp, daemon]) {
    assert.match(spec.info.description, /MightyBox RC4 source preview/)
  }
})

test('Every path and method in both files becomes an operation', () => {
  for (const spec of [webApp, daemon]) {
    const expected = Object.values(spec.paths)
      .flatMap((item) => Object.keys(item).filter((key) => ['get', 'post', 'put', 'patch', 'delete'].includes(key)))
    assert.equal(operationsOf(spec).length, expected.length)
  }
})

test('Pairing routes need no token and other web app routes need the pairing token', () => {
  const operations = operationsOf(webApp)
  const start = operations.find(({path}) => path === '/api/v1/pair/start')
  const status = operations.find(({path}) => path === '/api/v1/status')
  assert.equal(start.auth.needsToken, false)
  assert.equal(status.auth.label, 'Pairing token')
})

test('Box-only freetvboxd routes are labelled', () => {
  const key = operationsOf(daemon).find(({path}) => path.startsWith('/key/'))
  assert.equal(authOf(daemon, daemon.paths[key.path].get).label, 'Box only')
})

test('Every response resolves to a status and an example when it has a schema', () => {
  const status = operationsOf(webApp).find(({path}) => path === '/api/v1/status')
  assert.ok(status.responses.some(({status: code, example}) => code === '200' && example))
})

test('A schema with a reference and a list yields a sample', () => {
  const spec = {components: {schemas: {Item: {type: 'object', properties: {id: {type: 'integer'}}}}}}
  const sample = sampleFromSchema(spec, {type: 'array', items: {$ref: '#/components/schemas/Item'}})
  assert.deepEqual(sample, [{id: 0}])
})

test('Search matches the path, method and summary', () => {
  const operations = operationsOf(webApp)
  assert.ok(operations.filter((operation) => matchesQuery(operation, 'guide')).length > 1)
  assert.equal(operations.filter((operation) => matchesQuery(operation, 'zzzz')).length, 0)
})

test('Groups follow the tag order and hold every operation', () => {
  const operations = operationsOf(webApp)
  const groups = groupByTag(webApp, operations)
  assert.equal(groups.flatMap(({operations: inside}) => inside).length, operations.length)
  assert.equal(groups[0].name, webApp.tags[0].name)
})

test('The curl example carries the token only for token routes', () => {
  const operations = operationsOf(webApp)
  const status = operations.find(({path}) => path === '/api/v1/status')
  const start = operations.find(({path}) => path === '/api/v1/pair/start')
  assert.match(curlOf(webApp, status, 'http://box'), /Authorization: Bearer/)
  assert.doesNotMatch(curlOf(webApp, start, 'http://box'), /Authorization/)
  assert.match(curlOf(webApp, start, 'http://box'), /-H "X-Freetvbox: 1"/)
  assert.doesNotMatch(curlOf(webApp, status, 'http://box'), /X-Freetvbox/)
})

test('Markdown blocks split into paragraphs and lists', () => {
  const blocks = blocksOf('One\ntwo\n\n- a\n- b\n\n1. x\n2. y')
  assert.deepEqual(blocks.map(({kind}) => kind), ['p', 'ul', 'ol'])
  assert.equal(blocks[0].text, 'One two')
})

test('A markdown table becomes a head and rows, and no file leaves a raw table in its text', () => {
  assert.deepEqual(blocksOf('| Name | Code |\n| --- | --- |\n| a \\| b | `1` |'),
    [{kind: 'table', head: ['Name', 'Code'], rows: [['a | b', '`1`']]}])
  for (const spec of [webApp, daemon]) {
    for (const {description} of operationsOf(spec)) {
      const texts = blocksOf(description || '').filter(({kind}) => kind === 'p')
      for (const {text} of texts) assert.doesNotMatch(text, /\| ?---/)
    }
  }
})

test('Every exact route in api.c is in the web app file', () => {
  const source = readFileSync('web-app/api.c', 'utf8')
  const routes = [...source.matchAll(/is\(request, "(\w+)", API_PREFIX "([^"]+)"\)/g)]
  assert.ok(routes.length > 10)
  for (const [, method, path] of routes) {
    const item = webApp.paths[`/api/v1/${path}`]
    assert.ok(item?.[method.toLowerCase()], `${method} /api/v1/${path}`)
  }
})

test('The routes for our own tests are in no public API file', () => {
  for (const name of ['freetvboxd.openapi.yaml', 'web-app.openapi.yaml', 'README.md']) {
    assert.doesNotMatch(readFileSync(`docs/api/${name}`, 'utf8'), /experiment/i, name)
  }
})
