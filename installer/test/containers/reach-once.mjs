import './only-in-container.mjs'
import {reachBox} from '../../src/reach.js'

const [host] = process.argv.slice(2)
const reached = await reachBox({host, ask: async () => true, tell: (text) => console.log(text),
  pick: () => 88,
  isSilent: process.env.FIRST_TRY !== '1',
  ...(process.env.ANSWER_MS && {answerMs: Number(process.env.ANSWER_MS)})})
  .catch((error) => {
    if (error.cause) console.log(error.cause.message)
    return {failure: error.code}
  })
console.log(JSON.stringify(reached.failure ? reached : {host: reached.host,
  kind: reached.found?.kind, isLeftover: reached.isLeftover}))
process.exit()
