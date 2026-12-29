import fs from 'node:fs/promises'

export const fakeBoxShell = ({file, mac}) => ({
  run: async (command) => {
    await fs.appendFile(file, `${command}\n`)
    const [, output = ''] = REPLIES({mac}).find(([pattern]) => pattern.test(command)) ?? []
    return {code: 0, output}
  },
  upload: async ({path}) => { await fs.appendFile(file, `upload ${path}\n`) },
  close: () => {}
})

const REPLIES = ({mac}) => [
  [/^cat \/sys\/class\/net\/eth0\/address; echo "@@"/,
    [mac, 'Version 1.0.1832', '', '4', '', '0', 'installed', 'current', 'current', ''].join('\n@@\n')],
  [/freetvbox-clear\/run\.sh look$/, 'RECORDINGS 560\nFILES 1680\nBYTES 955630223360\nFREE 39845888\n' +
    'SIZE 976224256\nEND'],
  [/^tail -n 4 \/tmp\/freetvbox-clear\/log/, 'STOP not-mounted\nENDED'],
  [/^cat \/tmp\/freetvbox-drive\/log/, 'STOP busy\nENDED']
]
