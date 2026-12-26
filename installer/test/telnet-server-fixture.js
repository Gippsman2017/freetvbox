import net from 'node:net'

export const startTelnetServer = async ({name, accepts = null}) => {
  const received = []
  const server = net.createServer((socket) => {
    const lines = []
    socket.on('error', () => {})
    socket.write(`${name} login: `)
    socket.on('data', (data) => {
      for (const line of data.toString().split(/\r\n/).filter(Boolean)) {
        lines.push(line)
        received.push(line)
        if (lines.length === 1) socket.write('Password: ')
        else if (lines.length === 2) socket.write(line === accepts ? '# ' : 'Login incorrect\r\n')
        else answerMarkers({socket, line})
      }
    })
  })
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve))
  return {port: server.address().port, received,
    close: () => new Promise((resolve) => server.close(resolve))}
}

const answerMarkers = ({socket, line}) => {
  const marker = /^echo "(__FM_[0-9a-f]+__)/.exec(line)?.[1]
  if (marker) socket.write(`${marker}0${marker}\r\n`)
}
