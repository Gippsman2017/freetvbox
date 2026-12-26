import {readFileSync, writeFileSync} from 'node:fs'
import Module, {createRequire} from 'node:module'
import {fileURLToPath} from 'node:url'

export const VUE_RUNTIME = '/vendor/vue.runtime.esm-browser.prod.js'

const PACKAGES = fileURLToPath(new URL('./vue-compiler/packages', import.meta.url))
process.env.NODE_PATH = PACKAGES
Module._initPaths()
const {compile} = createRequire(import.meta.url)('@vue/compiler-dom')

const TEMPLATE = /template:\s*`([^`]*)`/g
const HELPER_IMPORT = /^import \{([^}]*)\} from "[^"]*"\n/m

export const compiledModule = (source, file = 'module') => {
  const helpers = new Set()
  const renders = []
  const output = source.replace(TEMPLATE, (_, template) => {
    if (template.includes('${')) throw new Error(`${file}: a template has a \${} substitution`)
    const index = renders.length + 1
    renders.push(renderFunction({template, index, helpers, file}))
    return `render: render_${index}`
  })
  if (!renders.length) return source
  const imports = `import {${[...helpers].join(', ')}} from '${VUE_RUNTIME}'\n`
  return `${imports}${output}\n${renders.join('\n')}`
}

const renderFunction = ({template, index, helpers, file}) => {
  const {code} = compile(template, {mode: 'module', prefixIdentifiers: true, hoistStatic: true,
    cacheHandlers: true, runtimeModuleName: VUE_RUNTIME,
    onError: (error) => { throw new Error(`${file}: ${error.message}`) }})
  const [line, names = ''] = code.match(HELPER_IMPORT) ?? []
  names.split(',').map((name) => name.trim()).filter(Boolean).forEach((name) => helpers.add(name))
  return code.replace(line ?? '', '')
    .replaceAll('_hoisted_', `_hoisted_${index}_`)
    .replace('export function render(', `function render_${index}(`)
}

const [input, output] = process.argv.slice(2)
if (input && output) writeFileSync(output, compiledModule(readFileSync(input, 'utf8'), input))
