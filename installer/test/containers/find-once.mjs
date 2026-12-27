import {findHiddenBoxes} from '../../src/find-hidden-box.js'


const found = await findHiddenBoxes({ask: async () => { console.log('ASKED'); return true },
  tell: (text) => console.log(text),
  ...(process.env.LISTEN_MS && {listenMs: Number(process.env.LISTEN_MS)})})
  .catch((error) => ({failure: error.code, advice: error.advice}))
console.log(JSON.stringify(found.failure ? {failure: found.failure}
  : {boxes: found.boxes.map(({host, mac, kind}) => ({host, mac, kind})),
    isLeftover: found.isLeftover}))
process.exit()
