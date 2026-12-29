import {describeFailure} from './advice.js'

export const OTHER_COMPUTER = 'other-computer'
export const NO_REPLY = 'no-reply'

export const describeReportFailure = (error) => {
  const {message, advice} = PROBLEMS[error.reportStop] ?? describeFailure(error)
  return {message, advice: advice || TRY_LATER, isOtherComputer: error.reportStop === OTHER_COMPUTER,
    isNoReply: error.reportStop === NO_REPLY}
}

const TRY_LATER = 'Wait 2 minutes, then click Try again.'

const PROBLEMS = {
  [NO_REPLY]: {message: 'No reply from the box.',
    advice: 'Check that the box is on and connected to your network. If it’s restarting, wait 5 ' +
      'minutes. Then click Try again.'},
  [OTHER_COMPUTER]: {message: 'The password for this box isn’t on this computer.',
    advice: 'Open this installer on the computer that installed Freetvbox, then choose Copy a ' +
      'report. If you don’t have that computer any more, send your question without the report.'}
}
