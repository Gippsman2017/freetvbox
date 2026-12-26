import * as box from './box.js'

export const copyDiskMessage = async ({shell, ui}) => {
  const {code} = await shell.run(copyDiskMessageCommand(), {timeoutMs: 120000})
    .catch(() => ({code: 1}))
  if (code !== 0) ui.warn('The message for a dead hard drive was not saved. Freetvbox works as normal.')
}

export const copyDiskMessageCommand = ({program = `${box.DATA_DIR}/freetvboxd`,
  target = `${box.INSTALL_DIR}/disk-screen`} = {}) => [
  `( program=${program}; target=${target}`,
  'rm -f $target.new',
  '[ -s $program ] || exit 1',
  'cmp -s $program $target && [ -x $target ] && exit 0',
  `needed=$(( $(wc -c < $program) / 512 + ${SPARE_KB} ))`,
  'free=$(df -P -k ${target%/*} | awk \'NR > 1 { print $4 }\')',
  '[ "$free" -ge $needed ] || exit 1',
  'cp $program $target.new && cmp -s $program $target.new && chmod 755 $target.new && sync && ' +
    'mv $target.new $target && sync && exit 0',
  'rm -f $target.new; exit 1 )',
].join('; ')

const SPARE_KB = 65
