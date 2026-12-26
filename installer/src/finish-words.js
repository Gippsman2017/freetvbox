export const tvStep = ({remoteLearnt, welcomeWaits}) => {
  if (remoteLearnt === false) return 'Pick up the remote and follow the steps on the screen.'
  return welcomeWaits
    ? 'Pick up the remote and press OK to watch the welcome video, or Back to skip it.'
    : 'Pick up the remote. The arrows and OK work the menu.'
}
