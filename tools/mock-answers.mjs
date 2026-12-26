export const createAnswers = ({readBody, names}) => {
  const seen = []
  const fixed = new Map()

  const fix = async (name, request, response) => {
    const {path, ...answer} = JSON.parse(await readBody(request))
    if (answer.status || answer.delay) fixed.set(`${name} ${path}`, answer)
    else fixed.delete(`${name} ${path}`)
    response.end('{}')
  }

  const give = async (response, {status, body, base64, after = 0}) => {
    await new Promise((resolve) => setTimeout(resolve, after))
    response.writeHead(status, {'Content-Type': 'application/json'})
    response.end(base64 ? Buffer.from(base64, 'base64') : JSON.stringify(body ?? {}))
  }

  const answerFor = (name) => async (request, response, url) => {
    if (url.pathname === '/mock/seen') {
      response.end(JSON.stringify(seen))
      return true
    }
    if (url.pathname === '/mock/answer') {
      await fix(name, request, response)
      return true
    }
    if (url.pathname.startsWith('/mock/')) return false
    seen.push(`${name} ${request.method} ${url.pathname}`)
    const answer = fixed.get(`${name} ${url.pathname}`)
    if (!answer) return false
    if (answer.delay) {
      await new Promise((resolve) => setTimeout(resolve, answer.delay))
      return false
    }
    await give(response, answer)
    return true
  }

  return Object.fromEntries(names.map((name) => [name, answerFor(name)]))
}
