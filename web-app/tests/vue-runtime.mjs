import {registerHooks} from 'node:module'

const VUE_RUNTIME = '/vendor/vue.runtime.esm-browser.prod.js'
const VUE_FILE = new URL('../web/vendor/vue.runtime.esm-browser.prod.js', import.meta.url).href

registerHooks({
  resolve: (specifier, context, nextResolve) => (specifier === VUE_RUNTIME
    ? {url: VUE_FILE, shortCircuit: true}
    : nextResolve(specifier, context)),
})
