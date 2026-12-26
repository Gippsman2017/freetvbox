import fs from 'node:fs'
import path from 'node:path'
import {fileURLToPath} from 'node:url'

const folder = path.join(path.dirname(fileURLToPath(import.meta.url)), 'mcp-schemas')
const schemas = Object.fromEntries(['2025-11-25', '2026-07-28'].map((revision) =>
  [revision, JSON.parse(fs.readFileSync(path.join(folder, `schema-${revision}.json`), 'utf8'))]))
const NOTES = ['description', 'title', 'default', 'examples', '$comment', 'format', 'deprecated']

export const officialProblems = (revision, name, value) => {
  const root = schemas[revision]
  if (!root.$defs[name]) throw new Error(`No ${name} in the schema of ${revision}`)
  return problemsOf({schema: {$ref: `#/$defs/${name}`}, value, root, at: '$'})
}

export const problemsOf = ({schema, value, root = schema, at = '$'}) => {
  if (typeof schema === 'boolean') return schema ? [] : [`${at} is not allowed`]
  return Object.entries(schema).flatMap(([word, wanted]) => {
    if (NOTES.includes(word)) return []
    const rule = rules[word]
    if (!rule) throw new Error(`The schema word ${word} at ${at} has no check`)
    return rule({wanted, value, root, at, schema})
  })
}

const typeOf = (value) => value === null ? 'null'
  : Array.isArray(value) ? 'array'
    : Number.isInteger(value) ? 'integer' : typeof value

const isType = (value, type) => typeOf(value) === type ||
  (type === 'number' && typeOf(value) === 'integer')

const when = (failed, text) => failed ? [text] : []
const isObject = (value) => typeOf(value) === 'object'

const passing = ({wanted, value, root, at}) =>
  wanted.filter((schema) => !problemsOf({schema, value, root, at}).length).length

const rules = {
  $ref: ({wanted, value, root, at}) => {
    const schema = wanted.split('/').slice(1).reduce((found, key) => found[key], root)
    return problemsOf({schema, value, root, at})
  },
  type: ({wanted, value, at}) => when(![wanted].flat().some((type) => isType(value, type)),
    `${at} is ${typeOf(value)}, not ${wanted}`),
  const: ({wanted, value, at}) => when(value !== wanted, `${at} is not ${wanted}`),
  enum: ({wanted, value, at}) => when(!wanted.includes(value), `${at} is not in ${wanted}`),
  minimum: ({wanted, value, at}) => when(value < wanted, `${at} is under ${wanted}`),
  maximum: ({wanted, value, at}) => when(value > wanted, `${at} is over ${wanted}`),
  minLength: ({wanted, value, at}) => when([...value].length < wanted, `${at} is too short`),
  maxLength: ({wanted, value, at}) => when([...value].length > wanted, `${at} is too long`),
  minItems: ({wanted, value, at}) => when(value.length < wanted, `${at} has too few items`),
  maxItems: ({wanted, value, at}) => when(value.length > wanted, `${at} has too many items`),
  items: ({wanted, value, root, at}) => Array.isArray(value)
    ? value.flatMap((item, index) =>
      problemsOf({schema: wanted, value: item, root, at: `${at}[${index}]`}))
    : [],
  required: ({wanted, value, at}) => isObject(value)
    ? wanted.filter((name) => !(name in value)).map((name) => `${at} has no ${name}`)
    : [],
  properties: ({wanted, value, root, at}) => isObject(value)
    ? Object.entries(wanted).filter(([name]) => name in value).flatMap(([name, schema]) =>
      problemsOf({schema, value: value[name], root, at: `${at}.${name}`}))
    : [],
  additionalProperties: ({wanted, value, root, at, schema}) => isObject(value)
    ? Object.keys(value).filter((name) => !(name in (schema.properties ?? {}))).flatMap((name) =>
      problemsOf({schema: wanted, value: value[name], root, at: `${at}.${name}`}))
    : [],
  allOf: ({wanted, value, root, at}) =>
    wanted.flatMap((schema) => problemsOf({schema, value, root, at})),
  anyOf: (rule) => when(!passing(rule), `${rule.at} fits no choice`),
  oneOf: (rule) => when(passing(rule) !== 1, `${rule.at} fits ${passing(rule)} choices, not one`),
}
