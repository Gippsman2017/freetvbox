import http from 'node:http'
import {promisify} from 'node:util'
import zlib from 'node:zlib'

export const withoutBody = async (response) => {
  await response.body?.cancel().catch(() => null)
  return response
}

export const askOnce = (url, {method = 'GET', headers, body, signal} = {}) =>
  new Promise((resolve, reject) => {
    const request = http.request(url, {method, signal, agent: false, headers: {
      ...(body && {'content-type': FORM_TYPE, 'content-length': Buffer.byteLength(String(body))}),
      'accept-encoding': 'gzip', ...headers, connection: 'close'}},
    (reply) => readReply(reply).then(resolve, reject))
    request.on('error', reject)
    request.end(body && String(body))
  })

const FORM_TYPE = 'application/x-www-form-urlencoded;charset=UTF-8'

const gunzip = promisify(zlib.gunzip)

const readReply = async (reply) => {
  const {statusCode: status, headers} = reply
  const chunks = []
  for await (const chunk of reply) chunks.push(chunk)
  const raw = Buffer.concat(chunks)
  const data = raw.length && headers['content-encoding'] === 'gzip' ? await gunzip(raw) : raw
  return {status, ok: status >= 200 && status < 300, headers, text: data.toString('utf8')}
}
