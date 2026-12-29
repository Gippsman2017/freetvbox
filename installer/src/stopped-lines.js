export const NOTHING_LOST = 'Nothing was changed on the box, and your recordings are safe.'
export const ERASE_STOPPED = 'Some or all of the old files on the drive may be gone.'
export const NOTHING_THIS_TIME = 'Nothing on the drive was changed this time.'
export const SET_UP_STOPPED = 'You can start again.'
export const CLEAR_STOPPED = 'Your Freetvbox recordings are safe. Some of the old Fetch recordings may ' +
  'be deleted already.'
export const DRIVE_WAS_EMPTY = 'The drive was empty, so nothing is lost.'

export const uninstallStopped = (level) => ['a', 'c'].includes(level)
  ? 'Your Fetch and Freetvbox recordings are safe.' : 'Your Fetch recordings are safe.'

export const bringInStopped = (again) => 'Your recordings are still on the hard drive. Some may ' +
  `not show on the TV yet. ${again} to carry on with the rest.`

export const stoppedLineOf = ({stoppedLine, label}) => stoppedLine ??
  (DRIVE_STEPS.includes(label) ? DRIVE_WAS_EMPTY : null)

const DRIVE_STEPS = ['Set up the hard drive', 'Write and read a test file on the hard drive']
