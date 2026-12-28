import '../only-in-container.mjs'
import {test} from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {checkStorage} from '../../../src/box.js'
import {driveScript, WORK_DIR} from '../../../src/drive-script.js'
import {inspectDrive, setUpDrive} from '../../../src/drive-setup.js'
import {eraseWordFor} from '../../../src/drive-words.js'
import {wholeDiskCommand} from '../../../src/fetch-drive.js'
import {attach, BOX_PATH, codeOf, hashOf, isReady, makeImage, ONE_TB, partitionOf, POLL, setUp,
  shellFor, SMALL, tool, TOOLS, ui, USB, wantedFrom, withBadPart, writeAt} from './pretend-drive.mjs'

const MB = 1048576
const SECTORS = Math.floor(SMALL / 512)

const fill = ({image, offset, build}) => {
  const loop = tool(`losetup --show -f -o ${offset * 512} ${image}`)
  try {
    build(loop)
  } finally {
    tool(`losetup -d ${loop}`)
  }
}

const limited = ({image, offset, sectors, build}) => {
  const loop = tool(`losetup --show -f -o ${offset * 512} --sizelimit ${sectors * 512} ${image}`)
  try {
    build(loop)
  } finally {
    tool(`losetup -d ${loop}`)
  }
}

const mbr = ({type, build}) => (image) => {
  tool(`echo '2048,,${type}' | sfdisk -q ${image}`)
  fill({image, offset: 2048, build})
}

const windowsGpt = (image) => {
  writeAt(image, 0, Buffer.alloc(512))
  tool(`sgdisk -a 1 -n 1:34:32767 -t 1:0c01 -n 2:32768:100000767 -t 2:0700 -n 3:100000768:0 -t 3:2700 ${image}`)
  limited({image, offset: 32768, sectors: 99968000, build: (loop) => tool(`mkntfs -q -Q -F ${loop}`)})
  fill({image, offset: 100000768, build: (loop) => tool(`mkntfs -q -Q -F ${loop} ${
    Math.floor((SECTORS - 100000768 - 2048) / 8) * 8}`)})
}

const macGpt = (image) => {
  tool(`sgdisk -a 1 -n 1:40:409639 -t 1:ef00 -n 2:409640:0 -t 2:af0a ${image}`)
  limited({image, offset: 40, sectors: 409600, build: (loop) => tool(`mkfs.vfat -F 32 ${loop}`)})
  writeAt(image, 409640 * 512 + 32, Buffer.from('NXSB'))
}

const RAID_MAGIC = Buffer.from([0xfc, 0x4e, 0x2b, 0xa9])

const networkDrive = (image) => {
  tool(`sgdisk -n 1:2048:+2G -t 1:fd00 -n 2:0:+2G -t 2:fd00 -n 3:0:0 -t 3:fd00 ${image}`)
  for (const start of [2048, 4196352, 8390656]) writeAt(image, start * 512 + 4096, RAID_MAGIC)
  writeAt(image, SMALL - 65536 - (SMALL % 65536), RAID_MAGIC)
}

const fetchFiles = (loop) => {
  tool(`mkfs.xfs -q -f ${loop}; mkdir -p /mnt/fill; mount -t xfs ${loop} /mnt/fill; ` +
    'mkdir /mnt/fill/PVR; echo film > /mnt/fill/PVR/record1.mpg; umount /mnt/fill')
}

const fetchPartition = mbr({type: 83, build: fetchFiles})
const fetchWhole = (image) => fill({image, offset: 0, build: fetchFiles})

const ORIGINAL_SECTORS = 1953520064
const ORIGINAL_GROUPS = 'agcount = 4\nagblocks = 61047502\ndblocks = 244190008\nblocksize = 4096'
const oldXfs = ({groups = 4} = {}) => (loop) => tool(`mkfs.xfs -q -f -m crc=0 -d agcount=${groups} ${loop}`)

const originalPartition = (image) => {
  tool(`echo '1,${ORIGINAL_SECTORS},83' | sfdisk -q --force ${image}`)
  limited({image, offset: 1, sectors: ORIGINAL_SECTORS, build: oldXfs()})
}

const originalWhole = (image) => fill({image, offset: 0, build: oldXfs()})

const windowsOnBigDrive = (image) => {
  writeAt(image, 0, Buffer.alloc(512))
  tool(`sgdisk -a 1 -n 1:34:32767 -t 1:0c01 -n 2:32768:0 -t 2:0700 ${image}`)
  limited({image, offset: 32768, sectors: 1953490944, build: (loop) => tool(`mkntfs -q -Q -F ${loop}`)})
}

const quickFormat = ({image, format}) =>
  limited({image, offset: 1, sectors: ORIGINAL_SECTORS, build: (loop) => tool(`${format} ${loop}`)})

const exfatMbr = mbr({type: 7, build: (loop) => tool(`mkfs.exfat ${loop}`)})

const newTable = ({image, build}) => {
  writeAt(image, 0, Buffer.alloc(512))
  build(image)
}

const newGpt = (image) => {
  writeAt(image, 0, Buffer.alloc(512))
  tool(`sgdisk -a 1 -n 1:34:32767 -t 1:0c01 ${image}`)
}

const wipe = ({image, from, bytes}) =>
  tool(`dd if=/dev/zero of=${image} bs=1M seek=${from / MB} count=${bytes / MB} conv=notrunc`)

const clean = (image) => {
  wipe({image, from: 0, bytes: MB})
  writeAt(image, Math.floor(fs.statSync(image).size / 512) * 512 - MB, Buffer.alloc(MB))
}

const windowsMbr = mbr({type: 7, build: (loop) => tool(`mkntfs -q -Q -F ${loop}`)})

const USED = {
  'an NTFS partition': {kinds: ['windows'], build: windowsMbr},
  'a Windows drive with a GPT and three partitions': {kinds: ['windows'], build: windowsGpt},
  'an exFAT partition': {kinds: ['computer'],
    build: mbr({type: 7, build: (loop) => tool(`mkfs.exfat ${loop}`)})},
  'a FAT32 partition': {kinds: ['computer'],
    build: mbr({type: 'c', build: (loop) => tool(`mkfs.vfat -F 32 ${loop}`)})},
  'a Mac drive with a GPT': {kinds: ['computer', 'mac'], build: macGpt},
  'an ext4 partition': {kinds: ['linux'],
    build: mbr({type: 83, build: (loop) => tool(`mkfs.ext4 -q -F ${loop}`)})},
  'a btrfs partition': {kinds: ['linux'],
    build: mbr({type: 83, build: (loop) => tool(`mkfs.btrfs -q -f ${loop}`)})},
  'a network drive with RAID marks': {kinds: ['linux'], build: networkDrive},
  'ext4 on the whole drive': {kinds: ['linux'], build: (image) => tool(`mkfs.ext4 -q -F ${image}`)},
  'NTFS on the whole drive': {kinds: ['windows'], build: (image) => tool(`mkntfs -q -Q -F ${image}`)},
  'an NTFS drive after "diskpart clean"': {kinds: ['windows'],
    build: (image) => { windowsMbr(image); clean(image) }},
  'random data and no table': {kinds: [], word: 'erase anyway', build: (image) =>
    tool(`dd if=/dev/urandom of=${image} bs=1M count=600 conv=notrunc; ` +
      `dd if=/dev/urandom of=${image} bs=1M count=200 seek=70000 conv=notrunc`)},
  'a GPT with no partition': {kinds: [], word: 'erase anyway', build: (image) => tool(`sgdisk -o ${image}`)},
  'the mark of another drive': {kinds: [], word: 'erase anyway', build: (image) =>
    writeAt(image, 1044480, Buffer.from('FREETVBOX DRIVE SETUP 1 sectors=5 model=X\n'))},
  'a Fetch drive that got NTFS on a computer': {kinds: ['windows'], word: 'erase anyway',
    hasFetchTrace: true, build: (image) => { fetchPartition(image); windowsMbr(image) }},
  'a Fetch drive that got a GPT on a computer': {kinds: ['windows'], word: 'erase anyway',
    hasFetchTrace: true, build: (image) => { fetchPartition(image); windowsGpt(image) }},
  'an original Fetch drive that got NTFS on a computer': {kinds: ['windows'], word: 'erase anyway', bytes: ONE_TB,
    hasFetchTrace: true, build: (image) => { originalPartition(image); windowsMbr(image) }},
  'an original Fetch drive that got a GPT and NTFS': {kinds: ['windows'], word: 'erase anyway', bytes: ONE_TB,
    hasFetchTrace: true, build: (image) => { originalPartition(image); windowsOnBigDrive(image) }},
  'an original Fetch drive with no table that got NTFS': {kinds: ['windows'], word: 'erase anyway', bytes: ONE_TB,
    hasFetchTrace: true, build: (image) => {
      originalWhole(image)
      writeAt(image, 0, Buffer.alloc(512))
      windowsMbr(image)
    }},
  'an original Fetch drive with no table that got a GPT and NTFS': {kinds: ['windows'], word: 'erase anyway',
    bytes: ONE_TB, hasFetchTrace: true, build: (image) => { originalWhole(image); windowsOnBigDrive(image) }},
  'an original Fetch drive with a quick NTFS format': {kinds: ['windows'], word: 'erase anyway', bytes: ONE_TB,
    hasFetchTrace: true, build: (image) => {
      originalPartition(image)
      quickFormat({image, format: 'mkntfs -q -Q -F'})
    }},
  'an original Fetch drive with a quick exFAT format': {kinds: ['computer'], word: 'erase anyway', bytes: ONE_TB,
    hasFetchTrace: true, build: (image) => {
      originalPartition(image)
      quickFormat({image, format: 'mkfs.exfat'})
    }},
  'an original Fetch drive with a new table and a quick exFAT format': {kinds: ['computer'], word: 'erase anyway',
    bytes: ONE_TB, hasFetchTrace: true, build: (image) => {
      originalPartition(image)
      newTable({image, build: exfatMbr})
    }},
  'an original Fetch drive with no table that got a quick exFAT format': {kinds: ['computer'], word: 'erase anyway',
    bytes: ONE_TB, hasFetchTrace: true, build: (image) => {
      originalWhole(image)
      newTable({image, build: exfatMbr})
    }},
  'an original Fetch drive with no table that got NTFS and kept its first bytes': {kinds: ['windows'],
    word: 'erase anyway', bytes: ONE_TB, hasFetchTrace: true, build: (image) => {
      originalWhole(image)
      windowsMbr(image)
    }},
  'an XFS drive with 16 groups that got NTFS': {kinds: ['windows'], word: 'erase anyway', hasFetchTrace: true,
    build: (image) => { mbr({type: 83, build: oldXfs({groups: 16})})(image); windowsMbr(image) }},
  'an XFS drive with 32 groups that got NTFS': {kinds: ['windows'], word: 'erase anyway', hasFetchTrace: true,
    build: (image) => { mbr({type: 83, build: oldXfs({groups: 32})})(image); windowsMbr(image) }},
}

const signsOn = (device) => tool(`wipefs -n -O TYPE --noheadings ${device}`).split('\n')
  .map((line) => line.trim().split(/\s+/)[0]).filter(Boolean)

const requireOnlyOurs = (image) => {
  const box = attach({image})
  try {
    assert.deepEqual(signsOn(box.loop), ['dos'])
    assert.deepEqual(signsOn(partitionOf(box)), ['xfs'])
    assert.match(tool(`blkid -p -s TYPE -o value ${partitionOf(box)}`), /^xfs$/)
    assert.match(spawnSync('/usr/sbin/sgdisk', ['-p', box.loop], {encoding: 'utf8', env: {PATH: TOOLS}}).stdout +
      tool(`fdisk -l ${box.loop}`), /Disklabel type: dos/)
  } finally {
    box.close()
  }
}

for (const [name, {build, bytes, kinds, word = 'erase', hasFetchTrace = false}] of Object.entries(USED)) {
  test(`erased and set up: ${name}`, async () => {
    const image = makeImage({bytes, build})
    const before = hashOf(image)
    const box = attach({image})
    const drive = await inspectDrive({shell: shellFor(box), ...POLL})
    box.close()
    assert.equal(hashOf(image), before, 'the look changed the drive')
    assert.deepEqual([drive.state, drive.kinds.sort(), drive.hasFetchTrace, drive.isCut, eraseWordFor(drive)],
      ['used', kinds, hasFetchTrace, false, word])
    const {inspected, code} = await setUp({image})
    assert.deepEqual([inspected.print, code], [drive.print, 'done'])
    assert.ok(isReady({image}) > (bytes === ONE_TB ? 976000000 : 117000000))
    requireOnlyOurs(image)
    fs.rmSync(image)
  })
}

test('a used 2 TB drive with a partition behind the first TiB is erased to its last sector', async () => {
  const sectors = 3907029168
  const start = 3000000512
  const image = makeImage({bytes: sectors * 512, build: (file) => {
    tool(`sgdisk -o -n 1:2048:+4G -n 2:${start}:0 ${file}`)
    for (const offset of [2048, start]) {
      limited({image: file, offset, sectors: 8388608, build: (loop) => tool(`mkfs.ext4 -q -F ${loop}`)})
    }
  }})
  const {inspected, code} = await setUp({image, shims: {fdisk: 'kill -9 $PPID'}})
  assert.deepEqual([inspected.state, inspected.kinds, inspected.isBig], ['used', ['linux'], true])
  assert.notEqual(code, 'done')
  const isZero = (offset, bytes) => {
    const data = Buffer.alloc(bytes, 1)
    const file = fs.openSync(image, 'r')
    fs.readSync(file, data, 0, bytes, offset)
    fs.closeSync(file)
    return data.every((byte) => byte === 0)
  }
  assert.ok(isZero(start * 512, MB) && isZero(sectors * 512 - 16 * MB, 16 * MB))
  assert.equal((await setUp({image})).code, 'done')
  assert.ok(isReady({image}) > 1950000000)
  requireOnlyOurs(image)
  fs.rmSync(image)
})

const printOf = (box) => {
  const script = driveScript({root: box.root, path: `${box.root}/shims:${BOX_PATH}`})
    .replace(/\nmain\n$/, `\nmkdir -p ${WORK_DIR}; read_drive_facts; print_of_drive\n`)
  return spawnSync('/bin/sh', ['-c', script], {encoding: 'utf8'}).stdout.trim()
}

const KEPT = {
  'a partitioned Fetch drive': {build: fetchPartition},
  'a Fetch drive with XFS on all of it': {build: fetchWhole},
  'a Fetch drive with a damaged file system': {build: (image) => {
    fetchPartition(image)
    writeAt(image, MB + 8, Buffer.alloc(200, 9))
  }},
  'a Fetch drive with no table': {build: (image) => { fetchPartition(image); writeAt(image, 0, Buffer.alloc(512)) }},
  'a Fetch drive after "diskpart clean"': {build: (image) => { fetchPartition(image); clean(image) }},
  'a Fetch drive with its first 2 GB wiped': {build: (image) => {
    fetchPartition(image)
    wipe({image, from: 0, bytes: 2048 * MB})
  }},
  'a whole Fetch drive with its first 2 GB wiped': {build: (image) => {
    fetchWhole(image)
    wipe({image, from: 0, bytes: 2048 * MB})
  }},
  'XFS in the second partition of a GPT': {build: (image) => {
    tool(`sgdisk -n 1:2048:+4G -n 2:0:0 ${image}`)
    limited({image, offset: 2048, sectors: 8388608, build: (loop) => tool(`mkntfs -q -Q -F ${loop}`)})
    fill({image, offset: 8390656, build: (loop) => tool(`mkfs.xfs -q -f ${loop}`)})
  }},
  'an original Fetch drive': {bytes: ONE_TB, build: originalPartition},
  'an original Fetch drive with a damaged start': {bytes: ONE_TB, build: (image) => {
    originalPartition(image)
    writeAt(image, 512, Buffer.alloc(4096))
  }},
  'an original Fetch drive after "diskpart clean"': {bytes: ONE_TB, build: (image) => {
    originalPartition(image)
    clean(image)
  }},
  'an original Fetch drive with a new GPT and no format': {bytes: ONE_TB, build: (image) => {
    originalPartition(image)
    newGpt(image)
  }},
  'an original Fetch drive with no table': {bytes: ONE_TB, build: originalWhole},
  'an original Fetch drive with no table and a damaged start': {bytes: ONE_TB, build: (image) => {
    originalWhole(image)
    writeAt(image, 0, Buffer.alloc(4096))
  }},
  'an original Fetch drive with no table and then a new GPT': {bytes: ONE_TB, build: (image) => {
    originalWhole(image)
    newGpt(image)
  }},
}

test('the pretend Fetch drive has the places of a real one', () => {
  const image = makeImage({bytes: ONE_TB, build: originalPartition})
  limited({image, offset: 1, sectors: ORIGINAL_SECTORS, build: (loop) =>
    assert.equal(tool(`xfs_db -r -c 'sb 0' -c 'p agcount agblocks dblocks blocksize' ${loop}`), ORIGINAL_GROUPS)})
  for (const group of [0, 1, 2, 3]) {
    assert.equal(tool(`dd if=${image} bs=512 skip=${1 + group * 488380016} count=1 2> /dev/null | head -c 4`), 'XFSB')
  }
  fs.rmSync(image)
})

for (const [name, {bytes, build}] of Object.entries(KEPT)) {
  test(`no way to erase, and nothing changed: ${name}`, async () => {
    const image = makeImage({bytes, build})
    const before = hashOf(image)
    const box = attach({image})
    const shell = shellFor(box)
    assert.equal(await codeOf(inspectDrive({shell, ...POLL})), 'keep-drive')
    const drive = {...wantedFrom(box), state: 'used', print: printOf(box)}
    assert.match(drive.print, /^[0-9a-f]{32}$/)
    assert.equal(await codeOf(setUpDrive({shell, ui, drive, ...POLL})), 'keep-drive')
    box.close()
    assert.equal(hashOf(image), before)
    fs.rmSync(image)
  })
}

test('the look at an XFS drive after a power cut does not replay its log', async () => {
  const image = makeImage({build: fetchPartition})
  const cutLoop = tool(`losetup --show -f -o ${MB} ${image}`)
  tool(`mkdir -p /mnt/fill; mount -t xfs ${cutLoop} /mnt/fill; echo new > /mnt/fill/new; ` +
    `xfs_io -x -c 'syncfs' -c 'shutdown -f' /mnt/fill; umount /mnt/fill; losetup -d ${cutLoop}`)
  const before = hashOf(image)
  const box = attach({image})
  assert.equal(await codeOf(inspectDrive({shell: shellFor(box), ...POLL})), 'keep-drive')
  box.close()
  assert.equal(hashOf(image), before)
  fs.rmSync(image)
})

const refusesErase = async ({image, layout, expected, change = () => {}}) => {
  const first = attach({image})
  const drive = await inspectDrive({shell: shellFor(first), ...POLL})
  first.close()
  change(image)
  const before = hashOf(image)
  const box = attach({image, ...layout})
  assert.equal(await codeOf(setUpDrive({shell: shellFor(box), ui, drive, ...POLL})), expected)
  box.close()
  assert.equal(hashOf(image), before, 'the drive changed')
  fs.rmSync(image)
}

test('another drive with the same model and size is not erased', () => refusesErase({
  image: makeImage({build: windowsMbr}), expected: 'changed', change: windowsMbr}))

test('a drive that changed after the look is not erased', () => refusesErase({
  image: makeImage({build: windowsMbr}), expected: 'changed',
  change: (image) => writeAt(image, SMALL / 2, Buffer.from('new'))}))

test('a drive that became a Fetch drive after the look is not erased', () => refusesErase({
  image: makeImage({build: windowsMbr}), expected: 'changed', change: fetchPartition}))

test('a used drive is not erased while a USB drive is in the box', () => refusesErase({
  image: makeImage({build: windowsMbr}), expected: 'more-drives', layout: {others: [{name: 'sdb', bus: USB}]}}))

test('a used USB drive is never erased', () => refusesErase({
  image: makeImage({build: windowsMbr}), expected: 'only-usb', layout: {bus: USB}}))

test('a drive in use is not erased', () => refusesErase({
  image: makeImage({build: windowsMbr}), expected: 'mounted', layout: {isMounted: true}}))

const BAD_PARTS = {
  'the start': {from: 0, length: 8},
  'one place deep in the drive': {from: 100000000, length: 600000},
  'the place of an old copy of the file system': {from: Math.floor(SECTORS / 4), length: 8},
  'the last sector': {from: SECTORS - 8, length: 8},
}

for (const [name, bad] of Object.entries(BAD_PARTS)) {
  test(`a used drive with a read error at ${name} is not erased`, async () => {
    const image = makeImage({build: windowsMbr})
    const before = hashOf(image)
    const box = attach({image, over: withBadPart(bad)})
    assert.equal(await codeOf(inspectDrive({shell: shellFor(box), ...POLL})), 'read-error')
    box.close()
    assert.equal(hashOf(image), before)
    fs.rmSync(image)
  })
}

test('a set-up of an empty drive never becomes an erase', async () => {
  const image = makeImage({build: windowsMbr})
  const before = hashOf(image)
  const box = attach({image})
  const drive = {...wantedFrom(box), state: 'empty'}
  assert.equal(await codeOf(setUpDrive({shell: shellFor(box), ui, drive, ...POLL})), 'has-partition')
  box.close()
  assert.equal(hashOf(image), before)
  fs.rmSync(image)
})

test('the storage check leaves an NTFS partition unchanged and says that it can not be mounted', async () => {
  const image = makeImage({build: windowsMbr})
  const before = hashOf(image)
  const box = attach({image})
  partitionOf(box)
  tool(`mknod ${box.root}/dev/sda1 b $(tr ':' ' ' < ${box.root}/sys/block/sda/sda1/dev)`)
  const shell = {run: async (command) => {
    const {status, stdout} = spawnSync('/bin/sh', ['-c', command.replaceAll('/dev/sda', `${box.root}/dev/sda`)
      .replaceAll('/tmp/sda1', `${box.root}/mount`)], {encoding: 'utf8', env: {PATH: BOX_PATH}})
    return {code: status, output: stdout.trim()}
  }}
  assert.deepEqual(await checkStorage(shell), {ok: false, reason: 'mount-failed', device: '/dev/sda1'})
  box.close()
  assert.equal(hashOf(image), before)
  fs.rmSync(image)
})

const writeCount = path.join('/var/tmp', `writes-${process.pid}`)
const countWrite = `echo >> ${writeCount}; number=$(wc -l < ${writeCount})`
const TEARS = {
  'before it': 'kill -9 $PPID; exit 1',
  'half way through it': `half=
for word; do case $word in count=*) half="$half count=$((\${word#count=} / 2))" ;; *) half="$half $word" ;; esac; done
/box/dd $half; kill -9 $PPID; exit 1`,
}
const cutAt = ({number, tear}) => `case " $* " in *" of="*/dev/sda*) ${countWrite}
if [ $number -eq ${number} ]; then
${TEARS[tear]}
fi ;; esac
case " $* " in *" conv="*) exit 1 ;; esac
exec /box/dd "$@"`

const DRIVES_TO_CUT = {
  'a Windows drive': {tear: 'before it', build: windowsGpt},
  'an old Fetch drive with NTFS': {tear: 'half way through it', build: (image) => {
    fetchPartition(image)
    windowsMbr(image)
  }},
}

for (const [name, {tear, build}] of Object.entries(DRIVES_TO_CUT)) {
  test(`a power cut at each write, ${tear}, on ${name}: the next run starts again`, async () => {
    let cuts = 0
    for (let number = 1; ; number++) {
      const image = makeImage({build})
      fs.rmSync(writeCount, {force: true})
      const {code} = await setUp({image, shims: {dd: cutAt({number, tear})}})
      if (code === 'done') {
        fs.rmSync(image)
        break
      }
      cuts++
      const {inspected, code: secondCode} = await setUp({image})
      assert.equal(secondCode, 'done', `cut ${number}: ${inspected.code ?? inspected.state}`)
      assert.ok(['used', 'unfinished'].includes(inspected.state))
      isReady({image})
      requireOnlyOurs(image)
      fs.rmSync(image)
    }
    console.log(`${cuts} cuts on ${name}`)
    assert.ok(cuts >= 9, `${cuts} cuts`)
  })
}

const CUT = 'kill -9 $PPID'
const STOPS = {
  'before the table': [{fdisk: CUT}, 'used'],
  'after the table': [{fdisk: `/box/fdisk "$@"\n${CUT}`}, 'unfinished'],
  'before the format': [{'mkfs.xfs': CUT}, 'unfinished'],
  'in the middle of the format': [{'mkfs.xfs': '/new/mkfs.xfs "$@"\nfor part; do :; done\n' +
    `printf '\\001' | dd of=$part bs=1 seek=126\n${CUT}`}, 'unfinished'],
  'after the format': [{mount: CUT}, 'unfinished'],
  'with the test file on the drive': [{umount: CUT}, 'unfinished'],
  'by a format that fails': [{'mkfs.xfs': 'exit 1'}, 'unfinished'],
  'by an fdisk that writes nothing': [{fdisk: 'exit 1'}, 'used'],
  'by an fdisk that writes the table and then fails': [{fdisk: '/box/fdisk "$@"\nexit 1'}, 'unfinished'],
}

for (const [name, [shims, state]] of Object.entries(STOPS)) {
  test(`an erase that stopped ${name} goes on at the next run`, async () => {
    const image = makeImage({build: networkDrive})
    assert.notEqual((await setUp({image, shims})).code, 'done')
    const {inspected, code} = await setUp({image})
    assert.deepEqual([inspected.state, code], [state, 'done'])
    isReady({image})
    requireOnlyOurs(image)
    fs.rmSync(image)
  })
}

for (const [name, {bytes, build}] of Object.entries(USED)) {
  test(`after the erase no tool finds a file system or a table: ${name}`, async () => {
    const image = makeImage({bytes, build})
    await setUp({image, shims: {fdisk: CUT}})
    const box = attach({image})
    try {
      assert.deepEqual(signsOn(box.loop), [])
      assert.equal(spawnSync('/usr/sbin/blkid', ['-p', box.loop]).stdout.toString(), '')
      assert.match(tool(`sgdisk -p ${box.loop}`), /Creating new GPT entries/)
      assert.deepEqual(fs.readdirSync(`/sys/block/${path.basename(box.loop)}`).filter((entry) => /p\d$/.test(entry)), [])
      const command = wholeDiskCommand().replaceAll('/dev/sda', `${box.root}/dev/sda`)
        .replaceAll('/sys/block', `${box.root}/sys/block`)
      assert.equal(spawnSync('/bin/sh', ['-c', command], {encoding: 'utf8', env: {PATH: BOX_PATH}}).stdout, '')
    } finally {
      box.close()
    }
    fs.rmSync(image)
  })
}

const cutAfterFormat = async () => {
  const image = makeImage({build: windowsMbr})
  await setUp({image, shims: {mount: CUT}})
  return image
}

test('a drive with an erase mark and new files is not erased', async () => {
  const image = await cutAfterFormat()
  const box = attach({image})
  tool(`mkdir -p /mnt/ready; mount -t xfs ${partitionOf(box)} /mnt/ready; ` +
    'echo film > /mnt/ready/film.ts; umount /mnt/ready')
  box.close()
  assert.equal((await setUp({image})).code, 'done')
  isReady({image, files: ['film.ts']})
  fs.rmSync(image)
})

for (const [name, type, command] of [['ext4', 83, 'mkfs.ext4 -q -F'], ['NTFS', 7, 'mkntfs -q -Q -F']]) {
  test(`a drive with an erase mark and a new ${name} asks for the erase again`, async () => {
    const image = await cutAfterFormat()
    tool(`sfdisk -q --part-type ${image} 1 ${type}`)
    fill({image, offset: 2048, build: (loop) => tool(`${command} ${loop}`)})
    const before = hashOf(image)
    const box = attach({image})
    const drive = await inspectDrive({shell: shellFor(box), ...POLL})
    assert.deepEqual([drive.state, drive.isCut, drive.kinds.length], ['used', false, 1])
    assert.notEqual(await codeOf(setUpDrive({shell: shellFor(box), ui, drive: {...drive, state: 'unfinished'}, ...POLL})), 'done')
    box.close()
    assert.equal(hashOf(image), before)
    fs.rmSync(image)
  })
}

test('a drive with an erase mark and a wiped file system start needs the longer word', async () => {
  const image = await cutAfterFormat()
  writeAt(image, MB, Buffer.alloc(4096))
  const before = hashOf(image)
  const box = attach({image})
  const shell = shellFor(box)
  const drive = await inspectDrive({shell, ...POLL})
  assert.deepEqual([drive.state, drive.hasFetchTrace, eraseWordFor(drive)], ['used', true, 'erase anyway'])
  assert.equal(await codeOf(setUpDrive({shell, ui, drive: {...drive, state: 'unfinished'}, ...POLL})), 'other-data')
  box.close()
  assert.equal(hashOf(image), before)
  assert.equal((await setUp({image})).code, 'done')
  requireOnlyOurs(image)
  fs.rmSync(image)
})

const isGo = (command) => command.startsWith(': >')

const lostAtGo = (shell) => ({...shell, run: async (command) => {
  if (isGo(command)) throw new Error('connection closed')
  return shell.run(command)
}})

const LOST = {'an erase': {build: windowsMbr}, 'a set-up of an empty drive': {}}

for (const [name, {build}] of Object.entries(LOST)) {
  test(`${name} never starts when the connection stops before the signal`, async () => {
    const image = makeImage({build})
    const before = hashOf(image)
    const box = attach({image})
    const shell = shellFor({...box, goSeconds: 3})
    const drive = await inspectDrive({shell, ...POLL})
    await assert.rejects(setUpDrive({shell: lostAtGo(shell), ui, drive, ...POLL}), /connection closed/)
    await new Promise((resolve) => setTimeout(resolve, 6000))
    assert.match(fs.readFileSync(`${WORK_DIR}/log`, 'utf8'), /STAGE ready\nSTOP no-signal\n$/)
    box.close()
    assert.equal(hashOf(image), before)
    assert.equal((await setUp({image})).code, 'done')
    fs.rmSync(image)
  })
}

const NO_MKFS = BOX_PATH.replace('/new:', '')
const TRUSTED = {
  'a tool that is not there': {expected: 'missing-tool', tools: NO_MKFS},
  'a dd that reads past the end': {expected: 'bad-tool',
    shims: {dd: `case " $* " in *" skip=${SECTORS} "*) echo data; exit 0 ;; esac\nexec /box/dd "$@"`}},
  'a grep that finds nothing': {expected: 'bad-tool', shims: {grep: `case "$*" in *XFSB*) exit 1 ;; esac\nexec /box/grep "$@"`}},
  'a tr that loses its input': {expected: 'bad-tool', shims: {tr: `[ "$1" = '\\000' ] && exit 0\nexec /box/tr "$@"`}},
  'an od that writes nothing': {expected: 'bad-tool', shims: {od: 'cat > /dev/null'}},
}

for (const [name, {expected, ...layout}] of Object.entries(TRUSTED)) {
  test(`nothing is decided and nothing changes with ${name}`, async () => {
    const image = makeImage({build: windowsMbr})
    const first = attach({image})
    const drive = await inspectDrive({shell: shellFor(first), ...POLL})
    first.close()
    const before = hashOf(image)
    const box = attach({image})
    const shell = shellFor({...box, ...layout})
    assert.equal(await codeOf(inspectDrive({shell, ...POLL})), expected)
    for (const state of ['used', 'empty']) {
      assert.equal(await codeOf(setUpDrive({shell, ui, drive: {...drive, state}, ...POLL})), expected, state)
    }
    box.close()
    assert.equal(hashOf(image), before)
    fs.rmSync(image)
  })
}
