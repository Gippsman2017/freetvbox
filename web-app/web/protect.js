export const protectLabel = ({recording, name}) => recording.protected
  ? `Allow auto-delete of ${name}`
  : `Protect ${name} from auto-delete`

export const protectedToast = (protectedNow) => protectedNow
  ? 'Protected from auto-delete'
  : 'Auto-delete allowed'
