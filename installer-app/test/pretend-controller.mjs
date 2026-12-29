export const calls = []

export const createController = () => new Proxy({}, {
  get: (_target, method) => (args) => {
    calls.push({method, args})
    return {}
  }
})
