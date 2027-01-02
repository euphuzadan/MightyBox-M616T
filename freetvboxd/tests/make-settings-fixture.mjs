import {readFileSync, writeFileSync} from 'node:fs'

const main = () => {
  const settings = readFileSync('ui/ui_settings.c', 'utf8')
  const voice = readFileSync('ui/ui_voice.c', 'utf8')
  writeFileSync(process.argv[2], [
    '#include <stdio.h>', '#include <string.h>', '#include "ui.h"',
    watchlistName(readFileSync('ui/ui_internal.h', 'utf8')),
    define(settings, 'GROUP_ROW_LIMIT'), define(settings, 'GROUP_COUNT'),
    block(settings, 'enum level {', '\n};'),
    'typedef const char *(*summary_fn)(void);',
    block(settings, 'struct setting_row {', '\n};'),
    block(settings, 'struct setting_group {', '\n};'),
    withoutSummaries(block(settings, 'static const struct setting_group groups[', '\n};')),
    'static void write_group_path(enum level shown, char *out, size_t size);',
    block(settings, '\nint ui_settings_row_name(', '\n}'),
    block(settings, '\nstatic void write_group_path(enum level shown, char *out, size_t size) {', '\n}'),
    block(voice, 'struct place_name {', '\n};'),
    block(voice, 'static const struct place_name place_names[', '\n};'),
    block(voice, '\nvoid ui_place_name(', '\n}'), '',
  ].join('\n'))
}

const block = (source, opening, ending) => {
  const start = source.indexOf(opening)
  if (start < 0) throw new Error(`no "${opening.trim()}" in the source`)
  return source.slice(start, source.indexOf(ending, start) + ending.length)
}

const define = (source, name) => new RegExp(`^#define ${name} .*$`, 'm').exec(source)[0]

const watchlistName = (source) => define(source, 'UI_WATCHLIST_NAME')

const withoutSummaries = (table) => table
  .replace(/(LEVEL_\w+), \w+, \w+, \{/g, '$1, NULL, NULL, {')
  .replace(/(LEVEL_\w+), \w+\}/g, '$1, NULL}')

main()
