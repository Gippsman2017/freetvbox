#!/usr/bin/env node
import fs from 'node:fs'
import path from 'node:path'

const [folder, output] = process.argv.slice(2)
if (!folder || !output) {
  console.error('usage: embed-licences.mjs <licences-folder> <output.c>')
  process.exit(2)
}

const bytesOf = (data) => Array.from(data, (byte) => `0x${byte.toString(16).padStart(2, '0')}`)

const entryFor = (name, index) => {
  const data = fs.readFileSync(path.join(folder, name))
  const lines = []
  for (let at = 0; at < data.length; at += 16) {
    lines.push(`  ${bytesOf(data.subarray(at, at + 16)).join(',')},`)
  }
  return {
    body: `static const unsigned char licence_data_${index}[] = {\n${lines.join('\n')}\n  0};\n`,
    row: `  {"${name}", (const char *)licence_data_${index}, ${data.length}},`,
  }
}

const names = fs.readdirSync(folder).filter((name) => fs.statSync(path.join(folder, name)).isFile()).sort()
const entries = names.map(entryFor)
fs.writeFileSync(output, `#include "licence_files.h"
${entries.map(({body}) => body).join('')}
const struct licence_file licence_files[] = {
${entries.map(({row}) => row).join('\n')}
};
const size_t licence_file_count = ${entries.length};
`)
