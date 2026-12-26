export const METHODS = ['get', 'post', 'put', 'patch', 'delete']

export const resolveRef = (spec, node) => {
  if (!node?.$ref) return node
  const target = node.$ref.replace(/^#\//, '').split('/').reduce((here, key) => here?.[key], spec)
  return resolveRef(spec, target)
}

export const sampleFromSchema = (spec, schema, depth = 0) => {
  const node = resolveRef(spec, schema)
  if (!node || depth > 6) return null
  if (node.example !== undefined) return node.example
  if (node.const !== undefined) return node.const
  if (node.enum) return node.enum[0]
  if (node.allOf) return Object.assign({}, ...node.allOf.map((part) => sampleFromSchema(spec, part, depth + 1)))
  if (node.oneOf || node.anyOf) return sampleFromSchema(spec, (node.oneOf || node.anyOf)[0], depth + 1)
  const type = [].concat(node.type || []).find((name) => name !== 'null') || (node.properties ? 'object' : '')
  if (type === 'object') return sampleObject(spec, node, depth)
  if (type === 'array') return [sampleFromSchema(spec, node.items, depth + 1)]
  if (type === 'integer' || type === 'number') return 0
  if (type === 'boolean') return false
  if (type === 'string') return node.format === 'uri' ? 'http://example' : 'string'
  return null
}

const sampleObject = (spec, node, depth) => {
  const entries = Object.entries(node.properties || {})
    .map(([name, schema]) => [name, sampleFromSchema(spec, schema, depth + 1)])
  const extra = node.additionalProperties && typeof node.additionalProperties === 'object'
    ? [['key', sampleFromSchema(spec, node.additionalProperties, depth + 1)]]
    : []
  return Object.fromEntries([...entries, ...extra])
}

export const exampleOf = (spec, media) => {
  if (!media) return undefined
  if (media.example !== undefined) return media.example
  const named = Object.values(media.examples || {})[0]
  if (named) return resolveRef(spec, named).value
  return media.schema ? sampleFromSchema(spec, media.schema) : undefined
}

export const schemaLabel = (spec, schema) => {
  const node = resolveRef(spec, schema)
  if (!node) return ''
  if (schema.$ref) return schema.$ref.split('/').pop()
  if (node.enum) return node.enum.map(String).join(' | ')
  if (node.type === 'array') return `${schemaLabel(spec, node.items) || 'any'}[]`
  return [].concat(node.type || 'any').join(' | ')
}

const tagDescription = (spec, tag) => (spec.tags || []).find((entry) => entry.name === tag)?.description || ''

export const authOf = (spec, operation) => {
  const requirements = operation.security ?? spec.security ?? []
  if (requirements.length) return {label: 'Pairing token', needsToken: true}
  const boxOnly = /box-only/i.test(`${operation.description || ''} ${tagDescription(spec, operation.tags?.[0])}`)
  return {label: boxOnly ? 'Box only' : 'None', needsToken: false}
}

export const parametersOf = (spec, pathItem, operation) =>
  [...(pathItem.parameters || []), ...(operation.parameters || [])]
    .map((parameter) => resolveRef(spec, parameter))
    .map((parameter) => ({
      name: parameter.name,
      where: parameter.in,
      required: Boolean(parameter.required) || parameter.in === 'path',
      type: schemaLabel(spec, parameter.schema),
      description: parameter.description || '',
      example: parameter.example ?? parameter.schema?.enum?.[0],
    }))

export const responsesOf = (spec, operation) =>
  Object.entries(operation.responses || {}).map(([status, raw]) => {
    const response = resolveRef(spec, raw)
    const [contentType, media] = Object.entries(response.content || {})[0] || []
    return {status, description: response.description || '', contentType, example: exampleOf(spec, media)}
  })

export const requestBodyOf = (spec, operation) => {
  const body = resolveRef(spec, operation.requestBody)
  if (!body) return null
  const [contentType, media] = Object.entries(body.content || {})[0] || []
  return {contentType, required: Boolean(body.required), example: exampleOf(spec, media)}
}

export const operationsOf = (spec) =>
  Object.entries(spec.paths || {}).flatMap(([path, pathItem]) =>
    METHODS.filter((method) => pathItem[method]).map((method) => {
      const operation = pathItem[method]
      return {
        method: method.toUpperCase(),
        path,
        tag: operation.tags?.[0] || 'Other',
        summary: operation.summary || '',
        description: operation.description || '',
        auth: authOf(spec, operation),
        parameters: parametersOf(spec, pathItem, operation),
        requestBody: requestBodyOf(spec, operation),
        responses: responsesOf(spec, operation),
      }
    }))

export const groupByTag = (spec, operations) => {
  const order = (spec.tags || []).map((tag) => tag.name)
  const names = [...new Set([...order, ...operations.map((operation) => operation.tag)])]
  return names
    .map((name) => ({name, description: tagDescription(spec, name),
      operations: operations.filter((operation) => operation.tag === name)}))
    .filter((group) => group.operations.length)
}

export const matchesQuery = (operation, query) => {
  const needle = query.trim().toLowerCase()
  if (!needle) return true
  return `${operation.method} ${operation.path} ${operation.summary} ${operation.description}`
    .toLowerCase().includes(needle)
}

export const curlOf = (spec, operation, baseUrl) => {
  const path = operation.path.replace(/\{(\w+)\}/g, '<$1>')
  const lines = [`curl${operation.method === 'GET' ? '' : ` -X ${operation.method}`} ${baseUrl}${path}`]
  if (operation.auth.needsToken) lines.push('  -H "Authorization: Bearer $TOKEN"')
  const headers = requiredHeadersOf(operation)
  for (const {name, example} of headers) lines.push(`  -H "${name}: ${example}"`)
  if (operation.requestBody?.example !== undefined) {
    lines.push('  -H "Content-Type: application/json"')
    lines.push(`  -d '${JSON.stringify(operation.requestBody.example)}'`)
  }
  return lines.join(' \\\n')
}

const requiredHeadersOf = (operation) => (operation.parameters || [])
  .filter(({where, required, example}) =>
    where === 'header' && required && example !== undefined)

export const inlineParts = (text) =>
  text.split(/(`[^`]+`|\*\*[^*]+\*\*)/).filter(Boolean).map((part) => {
    if (part.startsWith('`')) return {kind: 'code', text: part.slice(1, -1)}
    if (part.startsWith('**')) return {kind: 'strong', text: part.slice(2, -2)}
    return {kind: 'text', text: part}
  })

export const blocksOf = (markdown) =>
  markdown.trim().split(/\n\s*\n/).filter(Boolean).map((chunk) => {
    const lines = chunk.split('\n')
    if (isTable(lines)) return tableOf(lines)
    const bullet = lines.every((line) => /^\s*-\s/.test(line))
    const numbered = lines.every((line) => /^\s*\d+\.\s/.test(line))
    if (bullet || numbered) {
      const items = lines.map((line) => line.replace(/^\s*(-|\d+\.)\s+/, ''))
      return {kind: numbered ? 'ol' : 'ul', items}
    }
    return {kind: 'p', text: lines.map((line) => line.trim()).join(' ')}
  })

const isTable = (lines) => lines.length > 2 && /^[\s|:-]+$/.test(lines[1]) &&
  lines.every((line) => /^\s*\|.*\|\s*$/.test(line))

const tableOf = ([head, , ...rows]) => ({kind: 'table', head: cellsOf(head),
  rows: rows.map(cellsOf)})

const cellsOf = (line) => line.trim().slice(1, -1).split(/(?<!\\)\|/)
  .map((cell) => cell.replaceAll('\\|', '|').trim())
