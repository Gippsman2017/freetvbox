import {chooseSource, fetchText, signedBy} from './kit-source.js'

export const VOICE_KIT_TAG = 'voice-kit-1'
export const VOICE_KIT_FILES = ['freetvbox-voice', 'ld-linux-armhf.so.3', 'libc.so.6', 'libm.so.6',
  'libstdc++.so.6', 'libgcc_s.so.1', 'libonnxruntime.so', 'libsherpa-onnx-c-api.so',
  'encoder_model.ort', 'decoder_model_merged.ort', 'tokens.txt', 'NOTICES.txt']

const DATA_DIR = '/tmp/sda1/freetvbox'
const KIT_DIR = `${DATA_DIR}/voice-kit`
const CHROOT = `${DATA_DIR}/alpine`
const CHROOT_INCOMING = '/var/cache/freetvbox-voice-kit'
const BOX_DOWNLOAD_TIMEOUT_MS = 30 * 60 * 1000

export const installVoiceKit = async ({shell, updateKeyHex, source, fetchImpl = fetch,
  env = process.env}) => {
  if (!updateKeyHex) return {skipped: 'no-update-key'}
  if (!await hasBluetoothChip(shell)) return {skipped: 'no-bluetooth'}
  const base = await chooseSource({shell, source, env})
  const kit = await fetchVerifiedKit({base, updateKeyHex, fetchImpl}).catch(() => null)
  if (!kit) return {skipped: 'offline'}
  const {code} = await shell.run(boxInstallCommand({base, kit}), {timeoutMs: BOX_DOWNLOAD_TIMEOUT_MS})
  return code === 0 ? {installed: kit.tag} : {skipped: 'download-failed'}
}

export const verifyVoiceKit = ({descriptor, signatureHex, updateKeyHex}) => {
  if (!signedBy({text: descriptor, signatureHex, updateKeyHex})) return null
  const kit = JSON.parse(descriptor)
  const names = (kit.files || []).map(({name}) => name)
  const complete = VOICE_KIT_FILES.every((name) => names.includes(name)) &&
    names.length === VOICE_KIT_FILES.length
  const wellFormed = (kit.files || []).every(({sha256, bytes}) =>
    /^[0-9a-f]{64}$/.test(sha256 || '') && Number.isInteger(bytes) && bytes > 0)
  const valid = kit.product === 'freetvbox-voice-kit' && kit.tag === VOICE_KIT_TAG && complete &&
    wellFormed
  return valid ? kit : null
}

export const boxInstallCommand = ({base, kit}) => {
  const incoming = `${CHROOT}${CHROOT_INCOMING}`
  const fetches = kit.files.map(({name, bytes}) =>
    `/sbin/chroot ${CHROOT} /usr/bin/curl -fsSL --connect-timeout 20 --max-time 1800 ` +
    `--max-filesize ${bytes} -o ${CHROOT_INCOMING}/${name} '${base}/download/${kit.tag}/${name}'`)
  const checks = kit.files.map(({name, sha256}) => `${sha256}  ${CHROOT_INCOMING}/${name}`)
  return [
    `rm -rf ${incoming}`,
    `mkdir -p ${incoming}`,
    `cp /etc/resolv.conf ${CHROOT}/etc/resolv.conf`,
    ...fetches,
    `printf '%s\\n' ${checks.map((line) => `'${line}'`).join(' ')} | ` +
      `/sbin/chroot ${CHROOT} sha256sum -c -s`,
    `chmod 755 ${incoming}/*`,
    `echo ${kit.tag} > ${incoming}/kit.tag`,
    'sync',
    `rm -rf ${KIT_DIR}`,
    `mv ${incoming} ${KIT_DIR}`,
    'sync',
  ].join(' && ')
}

const hasBluetoothChip = async (shell) => {
  const {output} = await shell.run('[ -d /home/hybroad/share/bluetooth ] && echo BLUETOOTH')
  return /BLUETOOTH/.test(output)
}

const fetchVerifiedKit = async ({base, updateKeyHex, fetchImpl}) => {
  const descriptor = await fetchText({url: `${base}/download/${VOICE_KIT_TAG}/voice-kit.json`,
    fetchImpl})
  const signatureHex = await fetchText({url: `${base}/download/${VOICE_KIT_TAG}/voice-kit.sig`,
    fetchImpl})
  return verifyVoiceKit({descriptor, signatureHex, updateKeyHex})
}
