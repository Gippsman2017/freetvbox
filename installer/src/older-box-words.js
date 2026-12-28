export const OLDER_BOX = {
  title: 'Freetvbox can’t go on this box yet',
  reason: 'This box is missing a memory setting that Freetvbox needs.',
  untouched: 'Nothing was changed.',
  hope: 'An update from Fetch may add the setting',
  plan: 'The box starts in Service Mode until you go back to the Fetch software. Go back, let ' +
    'Fetch update the box, then install Freetvbox.',
  doubt: 'This is currently untested, so it may not help.',
  risk: 'An update can also close Service Mode. If it does, you can’t get back in to install Freetvbox.',
  again: 'If you’ve already done this, the update didn’t help. Copy the details and post them on GitHub.',
}

export const olderBoxSteps = ({installAgain}) => [
  'Leave the box on, with its network cable in your router.',
  'Wait for the Fetch software to start. If the TV shows “System Update”, don’t switch the box ' +
    'off. It can take a while, and the box restarts when it’s done.',
  'If you see no update, leave the box on for an hour.',
  'Put the box in Service Mode again.',
  installAgain,
]

export const STILL_IN_SERVICE_MODE = 'If the TV still shows the Service Mode screen after 5 ' +
  'minutes, switch the box off and on at the wall.'
