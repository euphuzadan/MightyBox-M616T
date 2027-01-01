import {test} from 'node:test'
import assert from 'node:assert/strict'
import {REPORT_LIMIT, inCodeBlock, reportText, wholeReport} from '../src/report-text.js'

const GITHUB_LIMIT = 65536
const partsOf = JSON.parse
const lines = (count) => Array.from({length: count}, (_, index) => `line ${index} ${'x'.repeat(90)}`)

test('a report that fits is kept whole, with no code block', () => {
  const report = {host: '192.168.1.50', log: lines(200).join('\n'), list: lines(20)}
  const text = reportText({report})
  assert.match(text, /^\{/)
  assert.deepEqual(partsOf(text), report)
})

test('a long report loses the middle of its long logs and still fits in a GitHub post', () => {
  const report = {host: '192.168.1.50', short: lines(4), frequencies: [{frequency: 1}, {frequency: 2}],
    details: Object.fromEntries(['a', 'b', 'c', 'd', 'e'].map((name) => [name, lines(300)])),
    log: lines(300).join('\n')}
  const text = reportText({report})
  assert.ok(inCodeBlock(text).length <= REPORT_LIMIT && REPORT_LIMIT < GITHUB_LIMIT)
  const parts = partsOf(text)
  assert.deepEqual([parts.host, parts.short, parts.frequencies], [report.host, report.short, report.frequencies])
  assert.equal(parts.details.a[0], report.details.a[0])
  assert.equal(parts.details.a.at(-1), report.details.a.at(-1))
  assert.match(parts.details.a.join('\n'), /… 2\d\d lines were cut here …/)
  assert.match(parts.log, /^line 0 [^]*lines were cut here[^]*line 299 x+$/)
})

const pasted = (report) => inCodeBlock(reportText({report})).length
const reportOf = ({logs, recording = 40, pip = 90}) => ({host: '192.168.1.50',
  details: {lastRecordingLines: lines(recording), lastPictureInPictureLines: lines(pip),
    videoLibraryErrorLines: lines(20), lastLines: lines(150)},
  starts: Object.fromEntries(Array.from({length: logs}, (_, index) => [`log ${index}`, lines(120).join('\n')]))})

test('a report for a file has every line', () => {
  const report = reportOf({logs: 45})
  assert.deepEqual(partsOf(wholeReport(report)), report)
})

test('the lines of recordings, small pictures and the video library stay whole while logs are cut', () => {
  const report = reportOf({logs: 8})
  const {details, starts} = partsOf(reportText({report}))
  for (const name of ['lastRecordingLines', 'lastPictureInPictureLines', 'videoLibraryErrorLines']) {
    assert.deepEqual(details[name], report.details[name])
  }
  assert.match(details.lastLines.join('\n'), /lines were cut here/)
  assert.match(starts['log 0'], /lines were cut here/)
  assert.ok(pasted(report) <= REPORT_LIMIT)
})

test('the lines of recordings stay whole at the smallest size of the rest', () => {
  for (const logs of [15, 20, 30, 45]) {
    const report = reportOf({logs})
    const {details} = partsOf(reportText({report}))
    assert.deepEqual(details.lastRecordingLines, report.details.lastRecordingLines)
    assert.ok(pasted(report) <= REPORT_LIMIT)
  }
})

test('a report that is cut at the limit still holds every fact of the start and of the libraries', () => {
  const facts = ['first fact', 'last fact']
  const long = Object.fromEntries(Array.from({length: 900}, (_, index) => [`part ${index}`, 'x'.repeat(200)]))
  const text = reportText({report: {...long, details: {...long, startFacts: facts,
    lastRecordingLines: ['recording line']}, libraryFacts: ['library fact']}})
  for (const fact of [...facts, 'library fact', 'recording line']) assert.ok(text.includes(fact), fact)
})

test('a report that is cut at the limit keeps the end of its code block', () => {
  const report = Object.fromEntries(Array.from({length: 900}, (_, index) => [`part ${index}`, 'x'.repeat(200)]))
  const pasted = inCodeBlock(reportText({report}))
  assert.equal(pasted.length, REPORT_LIMIT)
  assert.match(pasted, /^```json\n\{[^]*x\n… The report was too long and was cut here …\n```\n$/)
})
