import {blocksOf, curlOf, groupByTag, inlineParts, matchesQuery, operationsOf} from './api-docs.js'

const SPECS = [
  {id: 'web-app', label: 'Web app', file: '/openapi/web-app.json', base: 'http://<box-ip>'},
  {id: 'freetvboxd', label: 'freetvboxd', file: '/openapi/freetvboxd.json', base: 'http://<box-ip>:9990'},
]

const state = {spec: SPECS[0], documents: {}, query: ''}

const element = (tag, className, ...children) => {
  const node = document.createElement(tag)
  if (className) node.className = className
  node.append(...children.filter((child) => child !== null && child !== undefined))
  return node
}

const inline = (text) => inlineParts(text).map(({kind, text: value}) =>
  kind === 'text' ? value : element(kind, '', value))

const prose = (markdown) => blocksOf(markdown || '').map((block) => {
  if (block.kind === 'p') return element('p', '', ...inline(block.text))
  if (block.kind === 'table') return table(block)
  return element(block.kind, '', ...block.items.map((item) => element('li', '', ...inline(item))))
})

const table = ({head, rows}) => element('div', 'table-scroll', element('table', '',
  element('thead', '', tableRow('th', head)),
  element('tbody', '', ...rows.map((cells) => tableRow('td', cells)))))

const tableRow = (tag, cells) => element('tr', '',
  ...cells.map((cell) => element(tag, '', ...inline(cell))))

const json = (value) => JSON.stringify(value, null, 2)

const codeBlock = (text) => element('pre', 'code', element('code', '', text))

const pill = (className, text) => element('span', `pill ${className}`, text)

const parameterTable = (parameters) => {
  const rows = parameters.map((parameter) => element('div', 'param',
    element('span', 'param-name', parameter.name),
    element('span', 'param-meta', `${parameter.where}${parameter.required ? ', required' : ''}`),
    element('span', 'param-type', parameter.type),
    element('span', 'param-text', ...inline(parameter.description))))
  return element('div', 'params', ...rows)
}

const responseBlock = (response) => {
  const heading = element('div', 'response-head',
    pill(`status s${response.status[0]}`, response.status),
    element('span', 'response-text', ...inline(response.description)),
    response.contentType && response.example === undefined
      ? element('span', 'param-meta', response.contentType) : null)
  const example = response.example === undefined ? null : codeBlock(json(response.example))
  return element('div', 'response', heading, example)
}

const section = (title, ...children) => element('section', 'op-section',
  element('h4', '', title), ...children)

const operationBody = (spec, operation) => {
  const authText = operation.auth.needsToken
    ? 'Send the pairing token as Authorization: Bearer <token>.'
    : operation.auth.label === 'Box only'
      ? 'No token. Works only from the box itself, for example through an authorised SSH session.'
      : 'No token needed.'
  return element('div', 'op-body',
    ...prose(operation.description),
    element('p', 'auth-note', element('strong', '', 'Auth: '), authText),
    operation.parameters.length ? section('Parameters', parameterTable(operation.parameters)) : null,
    operation.requestBody?.example !== undefined
      ? section('Request body', codeBlock(json(operation.requestBody.example))) : null,
    section('Responses', ...operation.responses.map(responseBlock)),
    section('Example request', codeBlock(curlOf(spec, operation, state.spec.base))))
}

const operationRow = (spec, operation) => {
  const summary = element('summary', 'op-summary',
    pill(`method ${operation.method.toLowerCase()}`, operation.method),
    element('code', 'op-path', operation.path),
    element('span', 'op-title', operation.summary),
    pill(operation.auth.needsToken ? 'auth token' : 'auth none', operation.auth.label))
  const row = element('details', 'op', summary, operationBody(spec, operation))
  row.id = `${state.spec.id}${operation.method}${operation.path}`
  return row
}

const tagGroup = (spec, group) => element('section', 'tag-group',
  element('h2', '', group.name),
  group.description ? element('p', 'detail', ...inline(group.description)) : null,
  element('div', 'ops', ...group.operations.map((operation) => operationRow(spec, operation))))

const securityNotes = (spec) => Object.entries(spec.components?.securitySchemes || {})
  .map(([name, scheme]) => element('p', 'detail', element('strong', '', `${name}: `),
    ...inline(scheme.description || '')))

const render = () => {
  const spec = state.documents[state.spec.id]
  const operations = operationsOf(spec).filter((operation) => matchesQuery(operation, state.query))
  const groups = groupByTag(spec, operations)
  document.title = spec.info.title
  document.getElementById('api-intro').replaceChildren(
    element('h1', '', spec.info.title),
    element('p', 'lead', ...inline(spec.info.summary || '')),
    pill('version', `Version ${spec.info.version}`),
    element('details', 'about-api', element('summary', '', 'About this API'),
      ...prose(spec.info.description), ...securityNotes(spec)))
  document.getElementById('api-groups').replaceChildren(...(groups.length
    ? groups.map((group) => tagGroup(spec, group))
    : [element('p', 'empty', 'No endpoint matches the search.')]))
  document.getElementById('api-count').textContent = `${operations.length} endpoints`
}

const loadSpec = async (entry) => {
  if (!state.documents[entry.id]) {
    const response = await fetch(entry.file)
    state.documents[entry.id] = await response.json()
  }
  state.spec = entry
  render()
}

const markTab = () => document.querySelectorAll('[data-spec]').forEach((button) =>
  button.setAttribute('aria-pressed', String(button.dataset.spec === state.spec.id)))

const chooseSpec = async (id) => {
  const entry = SPECS.find((candidate) => candidate.id === id) || SPECS[0]
  await loadSpec(entry)
  markTab()
  history.replaceState(null, '', `#${entry.id}`)
}

const wire = () => {
  document.querySelectorAll('[data-spec]').forEach((button) =>
    button.addEventListener('click', () => chooseSpec(button.dataset.spec)))
  document.getElementById('api-search').addEventListener('input', (event) => {
    state.query = event.target.value
    render()
  })
}

const start = () => {
  wire()
  chooseSpec(location.hash.slice(1)).catch(() => {
    document.getElementById('api-groups').replaceChildren(
      element('p', 'empty', 'The API description did not load. Reload the page.'))
  })
}

if (typeof document !== 'undefined') start()
