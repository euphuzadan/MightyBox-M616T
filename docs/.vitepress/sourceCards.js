const firstMarker = '<!-- source cards -->'
const lastMarker = '<!-- end of source cards -->'
const factLabel = /^([^:]+):\s*/
const choiceLabel = /^Address by (.+)$/
const unbrokenText = /CC BY[-A-Z]*[ \u00a0]\d\.\d|\d[\d.]*[ \u00a0](?:GB|MB|kbps)/g
const lastSpace = / (?=\S+$)/
const longestUnbrokenCode = 26

export const sourceCards = (md) => {
  md.core.ruler.push('source-cards', (state) => {
    const html = (content) => Object.assign(new state.Token('html_block', '', 0), { content })
    const { escapeHtml } = md.utils
    state.tokens = withCards({ tokens: state.tokens, html, escapeHtml })
  })
}

const withCards = ({ tokens, html, escapeHtml }) => {
  const start = tokens.findIndex((token) => isMarker(token, firstMarker))
  const length = tokens.slice(start).findIndex((token) => isMarker(token, lastMarker))
  if (start === -1 || length === -1) return tokens
  const end = start + length
  return [
    ...tokens.slice(0, start),
    html('<div class="source-cards">\n'),
    ...splitAtHeadings(tokens.slice(start + 1, end))
      .flatMap((card) => cardTokens({ tokens: card, html, escapeHtml })),
    html('</div>\n'),
    ...withCards({ tokens: tokens.slice(end + 1), html, escapeHtml })
  ]
}

const cardTokens = ({ tokens, html, escapeHtml }) => {
  const heading = tokens.slice(0, 3)
  const listStart = tokens.findIndex(({ type }) => type === 'bullet_list_open')
  const paragraphs = chunk(tokens.slice(3, listStart), 3)
  const picture = paragraphs.find(isPicture)
  const credit = paragraphs.find(isCredit)
  const about = paragraphs.filter((paragraph) => paragraph !== picture && paragraph !== credit)
  const { facts, addresses, choice, page } = readList(tokens.slice(listStart))
  const props = Object.entries({ title: heading[1].content, choice, page })
    .filter(([, value]) => value)
    .map(([name, value]) => `${name}="${escapeHtml(value)}"`)
    .join(' ')
  const slot = (name, content) => content?.length
    ? [html(`<template #${name}>`), ...content, html('</template>\n')]
    : []
  return [
    html(`<SourceCard ${props} :addresses="${escapeHtml(JSON.stringify(addresses))}">\n`),
    ...slot('picture', picture?.slice(1, 2)),
    ...slot('credit', credit),
    ...slot('title', heading),
    ...slot('about', about.flat()),
    ...slot('facts', facts.flatMap(({ label, value }) => [
      html(`<div><dt>${escapeHtml(label)}</dt><dd>`),
      withTidyBreaks(value, escapeHtml),
      html('</dd></div>\n')
    ])),
    html('</SourceCard>\n')
  ]
}

const readList = (tokens) => {
  const items = listItems(tokens)
  const isAddress = ({ label }) => label === 'Address' || choiceLabel.test(label)
  const address = items.find(isAddress)
  return {
    facts: items.filter((item) => !isAddress(item) && item.label !== 'Page'),
    choice: address.label.match(choiceLabel)?.[1],
    addresses: address.children.length
      ? address.children.map(({ label, value }) => ({ name: label, url: linkIn(value) }))
      : [{ name: '', url: linkIn(address.value) }],
    page: linkIn(items.find(({ label }) => label === 'Page')?.value)
  }
}

const listItems = (tokens) => {
  const level = tokens[0].level + 1
  const starts = tokens.flatMap((token, index) =>
    token.type === 'list_item_open' && token.level === level ? [index] : [])
  return starts.map((start, position) => {
    const item = tokens.slice(start, starts[position + 1])
    const nested = item.findIndex(({ type }) => type === 'bullet_list_open')
    const value = item.find(({ type }) => type === 'inline')
    return {
      label: takeLabel(value),
      value,
      children: nested === -1 ? [] : listItems(item.slice(nested))
    }
  })
}

const takeLabel = (inline) => {
  const [first] = inline.children
  const [match, label] = first.content.match(factLabel) ?? ['', '']
  first.content = first.content.slice(match.length)
  return label
}

const withTidyBreaks = (inline, escapeHtml) => {
  inline.children.forEach((child) => {
    if (child.type === 'text' && child.content.match(unbrokenText)) {
      child.type = 'html_inline'
      child.content = escapeHtml(child.content.replace(lastSpace, '\u00a0'))
        .replace(unbrokenText, (text) => `<span class="no-break">${text}</span>`)
    }
    if (child.type === 'code_inline') {
      child.type = 'html_inline'
      child.content = codeHtml(escapeHtml(child.content))
    }
  })
  return inline
}

const codeHtml = (name) => name.length <= longestUnbrokenCode
  ? `<code class="no-break">${name}</code>`
  : `<code>${name.replace(/(?<=[_-])/g, '<wbr>')}</code>`

const linkIn = (inline) =>
  inline?.children.find(({ type }) => type === 'link_open')?.attrGet('href')

const isPicture = ([, inline]) =>
  inline.children.length === 1 && inline.children[0].type === 'image'

const isCredit = ([, inline]) =>
  inline.children.some(({ content }) => content.startsWith('Picture: '))

const isMarker = ({ type, content }, marker) => type === 'html_block' && content.trim() === marker

const splitAtHeadings = (tokens) =>
  tokens.reduce((cards, token) => {
    if (token.type === 'heading_open') return [...cards, [token]]
    cards.at(-1)?.push(token)
    return cards
  }, [])

const chunk = (items, size) =>
  Array.from({ length: items.length / size }, (_, index) =>
    items.slice(index * size, (index + 1) * size))
