export const BOOT_SPLASH_FILE = 'boot-splash.raw'
export const BOOT_SPLASH_TARGET = '/dev/mmcblk0p3'
export const BOOT_SPLASH_ORIGINAL = '/dev/mmcblk0p4'
export const FREETVBOX_SPLASH_MD5S = ['2d7e41c0008a3c658ef7da46073ff6c2',
  '03895a66c2f064756da3c7ca2313db2a', '007b13edf1ca2f85d36f8a554499fa2e',
  '65ee795d5bd9cfe6a81142a753ff670f']
export const SPLASH_RESULTS = {
  already: 'SPLASH_ALREADY', written: 'SPLASH_WRITTEN', putBack: 'SPLASH_PUT_BACK',
  badImage: 'SPLASH_BAD_IMAGE', badHeader: 'SPLASH_BAD_HEADER', unknown: 'SPLASH_UNKNOWN_PICTURE',
}

export const showBootSplash = async ({shell, image, target = BOOT_SPLASH_TARGET,
  original = BOOT_SPLASH_ORIGINAL}) => {
  const script = `${image}.sh`
  await shell.upload({data: Buffer.from(showBootSplashScript({image, target, original})),
    path: script, mode: '755'})
  const {output} = await shell.run(`sh ${script}; rm -f ${script}`, {timeoutMs: 120000})
  return splashResultIn(output)
}

export const showBootSplashScript = ({image, target, original}) => [
  `image=${image}; target=${target}; original=${original}`,
  `first=${SPLASH_FIRST_BLOCK}; blocks=${SPLASH_BLOCKS}; bytes=${SPLASH_BYTES}`,
  `known="${FREETVBOX_SPLASH_MD5S.join(' ')}"`,
  'pixels() { dd if=$1 bs=512 skip=$first count=$blocks 2>/dev/null | md5sum | cut -d" " -f1; }',
  'header() { dd if=$1 bs=512 count=$first 2>/dev/null | md5sum | cut -d" " -f1; }',
  'drop_caches() { { echo 3 > /proc/sys/vm/drop_caches; } 2>/dev/null; return 0; }',
  `header_valid() { ${headerValidScript()}; }`,
  'freetvbox_picture() { case " $known " in *" $1 "*) return 0 ;; esac; return 1; }',
  'run() {',
  `  [ -f $image ] && [ "$(wc -c < $image)" -eq $bytes ] || { echo ${SPLASH_RESULTS.badImage}; return; }`,
  `  header_valid $target && header_valid $original || { echo ${SPLASH_RESULTS.badHeader}; return; }`,
  '  local wanted=$(md5sum < $image | cut -d" " -f1) now=$(pixels $target)',
  `  [ "$now" = "$wanted" ] && { echo ${SPLASH_RESULTS.already}; return; }`,
  '  [ "$now" = "$(pixels $original)" ] || freetvbox_picture "$now" ||',
  `    { echo ${SPLASH_RESULTS.unknown}; return; }`,
  '  local before=$(header $target)',
  '  dd if=$image of=$target bs=512 seek=$first count=$blocks 2>/dev/null; sync; drop_caches',
  '  [ "$(pixels $target)" = "$wanted" ] && [ "$(header $target)" = "$before" ] &&',
  `    { echo ${SPLASH_RESULTS.written}; return; }`,
  '  dd if=$original of=$target bs=512 skip=$first seek=$first count=$blocks 2>/dev/null; sync',
  `  echo ${SPLASH_RESULTS.putBack}`,
  '}',
  'run',
  '',
].join('\n')

export const splashResultIn = (output = '') => {
  const lines = output.split(/\r?\n/).map((line) => line.trim())
  return Object.values(SPLASH_RESULTS).find((result) => lines.includes(result)) || null
}

export const splashShown = (result) =>
  result === SPLASH_RESULTS.already || result === SPLASH_RESULTS.written

const SPLASH_FIRST_BLOCK = 256
const SPLASH_BLOCKS = 1620
const SPLASH_BYTES = 829440
const SPLASH_WIDTH = 720
const SPLASH_HEIGHT = 576
const SPLASH_FORMAT_RGB565 = 2

const headerValidScript = () =>
  'dd if=$1 bs=128 count=1 2>/dev/null | od -v -b | awk ' +
  `-v width=${SPLASH_WIDTH} -v height=${SPLASH_HEIGHT} -v format=${SPLASH_FORMAT_RGB565} ` +
  `-v block=${SPLASH_FIRST_BLOCK} -v bytes=${SPLASH_BYTES} '` +
  'function octal(text, value, i) { value = 0; ' +
  'for (i = 1; i <= length(text); i++) value = value * 8 + substr(text, i, 1); return value } ' +
  '{ for (i = 2; i <= NF; i++) b[n++] = octal($i) } ' +
  'function u16(at) { return b[at] + 256 * b[at + 1] } ' +
  'function u32(at) { return u16(at) + 65536 * u16(at + 2) } ' +
  'END { if (n < 128) exit 1; sum = 0; for (i = 4; i < 128; i++) sum += b[i]; ' +
  'ok = u32(0) == sum && u16(66) == width && u16(68) == height && u16(70) == format && ' +
  "u32(56) == block && u32(88) == bytes; exit !ok }'"
