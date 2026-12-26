const PART_NAMES = [
  ['series', 'Series recordings'],
  ['leftOut', 'Series recordings that aren\'t in the backup file'], ['favourites', 'Favourite channels'],
  ['scheduled', 'Scheduled recordings'], ['reminders', 'Reminders'],
  ['buttons', 'Remote buttons'], ['stopped', 'Episodes you had stopped'],
  ['unreadable', 'Entries that can\'t be read'],
  ['damaged', 'Settings that can\'t be read any more, from the install of'],
  ['unread', 'Files the box couldn\'t read at the uninstall'],
  ['renamed', 'Titles of these recordings, so the file name shows'],
]

export const missingItems = (missing = {}) => PART_NAMES
  .filter(([key]) => missing[key]?.length)
  .map(([key, title]) => ({text: `${title}${key === 'damaged' ? '' : ':'} ${missing[key].join(', ')}.`,
    isChannel: !['leftOut', 'damaged', 'unreadable', 'unread', 'renamed'].includes(key)}))

export const missingLines = (missing) => missingItems(missing).map(({text}) => text)
