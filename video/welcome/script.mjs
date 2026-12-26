export const ELEVEN = {
  voice: 'AsGY6GCuJNcXklospqtq',
  model: 'eleven_multilingual_v2',
  settings: {stability: 0.7, similarity_boost: 0.8, style: 0, use_speaker_boost: true, speed: 1},
}

export const SAY_VOICE = 'Karen'

export const SCENES = [
  {
    id: 'welcome',
    title: 'Welcome',
    lines: [
      'Welcome to {Freetvbox}. Your box is now a free-to-air TV box, with nothing to pay each month.',
      'Here\'s how to use it with the remote. It takes about two minutes.',
    ],
    shots: [{tour: 'welcome'}],
  },
  {
    id: 'menu',
    title: 'The menu',
    lines: [
      'Everything starts at the menu. Press Up and Down to choose a section, and OK to open it.',
      'Press Back to go back a step, as far as the menu.',
    ],
    shots: [{tour: 'menu'}],
  },
  {
    id: 'live',
    title: 'Live TV',
    lines: [
      'Live TV lists every channel, with what\'s on now and next. Press OK to watch.',
      'Change the channel with Up and Down, or the Channel buttons.',
      'Press Pause to pause live TV, and press it again to carry on.',
    ],
    shots: [{tour: 'live'}],
  },
  {
    id: 'guide',
    title: 'Guide and recording',
    lines: [
      'The Guide shows what\'s on now and later. Move to a programme and press OK.',
      'You can record one episode, or record the whole series.',
    ],
    shots: [{tour: 'guide'}],
  },
  {
    id: 'recordings',
    title: 'Recordings',
    lines: [
      'Your shows are in Recordings, and each series has its own folder.',
      'Press OK to play. If you stopped part way, choose Continue to carry on from there.',
    ],
    shots: [{tour: 'recordings'}],
  },
  {
    id: 'keys',
    title: 'Colour keys and Help',
    lines: [
      'The coloured dots at the bottom of the screen match the coloured buttons on the remote.',
      'The blue button opens Help, with the buttons for the screen you\'re on.',
    ],
    shots: [{tour: 'keys'}],
  },
  {
    id: 'voice',
    title: 'Voice',
    lines: [
      'If you have the Fetch voice remote, pair it in Settings first.',
      'Then hold the mic button, say a channel, a show or a setting, and let go.',
    ],
    shots: [{tour: 'voice'}],
  },
  {
    id: 'settings',
    title: 'Settings',
    lines: [
      'Settings has Wi-Fi, subtitles, the remote, and everything else you can change.',
      'You can watch this video again from Settings, too.',
    ],
    shots: [{tour: 'settings'}],
  },
  {
    id: 'web-app',
    title: 'Web app',
    lines: [
      'To use a phone as a remote, open Settings, then Network, then Web app. Scan the code with the phone\'s camera.',
      'The web app also has the guide and your recordings. It works in any browser on your home network.',
    ],
    shots: [{tour: 'web-app', phone: 'remote.png'}, {tour: 'web-app', phone: 'guide.png'}],
  },
  {
    id: 'close',
    title: 'Close',
    lines: ['That\'s all you need to know. Enjoy your TV.'],
    minimum: 5,
    shots: [{card: 'end'}],
  },
]

export const CARDS = {
  end: {wordmark: true, lines: ['Enjoy your TV'], footnotes: ['Not affiliated with Fetch TV, Telstra, Freeview or any broadcaster.']},
}

export const SPOKEN_TEXT = (line) => line
  .replace(/\{Freetvbox\}/g, 'Free TV Box')
  .replace(/\b([Ll])ive TV\b/g, (_, l) => `${l === 'L' ? 'Lyve' : 'lyve'} TV`)

export const CAPTION_TEXT = (line) => line.replace(/\{(\w+)\}/g, '$1')
