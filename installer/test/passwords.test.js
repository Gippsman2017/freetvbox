import {test} from 'node:test'
import assert from 'node:assert/strict'
import {sha512Crypt, randomPassword} from '../src/passwords.js'

test('matches the SHA-512 crypt reference vectors', () => {
  assert.equal(sha512Crypt({password: 'Hello world!', salt: 'saltstring'}),
    '$6$saltstring$svn8UoSVapNtMuq1ukKS4tPQd8iKwSMHWjl/O817G3uBnIFNjnQJuesI68u4OTLiBFdcbYEdFCoEOfaS35inz1')
  assert.equal(sha512Crypt({password: 'Hello world!', salt: 'saltstringsaltstring', rounds: 10000}),
    '$6$rounds=10000$saltstringsaltst$OW1/O6BYHV6BcXZu8QVeXbDWra3Oeqh0sbHbbMCVNSnCM/UrjmM0Dp8vOuZeHBy/YTBmSK6H9qs/y3RnOaw5v.')
})

test('random passwords avoid look-alike characters', () => {
  const password = randomPassword(200)
  assert.equal(password.length, 200)
  assert.doesNotMatch(password, /[0O1lI]/)
})
