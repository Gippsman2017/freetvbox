import {spawn} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import ssh2 from '../vendor/ssh2/ssh2.cjs'

const HOST_SHELL = '#!/bin/sh\nexec /bin/sh "$@"\n'
const MD5SUM = `#!/bin/sh
for tool in /usr/bin/md5sum /bin/md5sum; do [ ! -x $tool ] || exec $tool "$1"; done
printf '%s  %s\\n' "$(/sbin/md5 -q "$1")" "$1"
`

export const temporaryFolder = () =>
  fs.mkdtempSync(path.join(os.tmpdir(), `freetvbox-ssh-${process.pid}-`))

export const newHostKey = (type = 'ed25519', options = {}) =>
  ssh2.utils.generateKeyPairSync(type, options)

export const startSshServer = async ({folder, hostKeys, authorised, port = 0}) => {
  const bin = path.join(folder, 'bin')
  fs.mkdirSync(bin, {recursive: true})
  fs.writeFileSync(path.join(bin, 'host-shell'), HOST_SHELL, {mode: 0o755})
  fs.writeFileSync(path.join(bin, 'md5sum'), MD5SUM, {mode: 0o755})
  const clients = new Set()
  const server = new ssh2.Server({hostKeys: hostKeys.map((key) => key.private)}, (client) => {
    clients.add(client)
    client.on('error', () => {})
    client.on('close', () => clients.delete(client))
    client.on('authentication', (context) => authorises({context, authorised})
      ? context.accept()
      : context.reject(['publickey']))
    client.on('session', (accept) => accept().on('exec', (acceptExec, reject, {command}) =>
      runCommand({channel: acceptExec(), command, bin})))
  })
  await new Promise((resolve) => server.listen(port, '127.0.0.1', resolve))
  return {
    port: server.address().port,
    dropClients: () => clients.forEach((client) => client.end()),
    close: () => new Promise((resolve) => {
      clients.forEach((client) => client.end())
      server.close(resolve)
    }),
  }
}

const authorises = ({context, authorised}) => {
  if (context.method !== 'publickey' || context.username !== 'root') return false
  const key = ssh2.utils.parseKey(authorised())
  if (!key.getPublicSSH().equals(context.key.data)) return false
  return !context.signature ||
    key.verify(context.blob, context.signature, context.hashAlgo) === true
}

const runCommand = ({channel, command, bin}) => {
  const child = spawn('/bin/sh', ['-c', command],
    {detached: true, env: {...process.env, PATH: `${bin}:${process.env.PATH}`}})
  channel.pipe(child.stdin)
  child.stdin.on('error', () => {})
  channel.on('error', () => {})
  channel.on('close', () => endGroup(child))
  child.stdout.pipe(channel, {end: false})
  child.stderr.pipe(channel.stderr, {end: false})
  child.on('close', (code) => {
    channel.exit(code ?? 1)
    channel.end()
  })
}

const endGroup = ({pid}) => {
  try {
    process.kill(-pid)
  } catch (error) {
    if (error.code !== 'ESRCH') throw error
  }
}
