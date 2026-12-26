import {escapeHtml, fileName, keepDatesTogether, lineIcon} from './views.js'
import {FETCH_TITLE, FILE_CONTENTS, FILE_QUESTION, OTHERS_STAY, RECORDINGS_TITLE, SOURCE_TITLE,
  fetchSettingRows, hasSourceChoice, isOlderFile, nothingToBring, recordingRows, sourceNote,
  sourceRows} from '../../../installer/src/source-choice.js'
import {SCAN_AGAIN, hasMissingChannels} from '../../../installer/src/came-back.js'

const UNTICKED_STAYS = 'Anything you untick stays on the hard drive.'

export const sourcesHtml = ({sources, source, answers = {}, isOff = false}) => {
  const view = {sources, source, answers, isOff}
  return `<div class="sources">${hasSourceChoice(sources) ? choiceOfSource(view)
    : firstInstall(view)}</div>`
}

const firstInstall = ({sources, answers, isOff}) => {
  const rows = [...recordingRows(sources), ...fetchSettingRows(sources)]
  return `
  ${rows.length ? `
    ${groupTitle({id: 'fetch-title', title: FETCH_TITLE, hint: UNTICKED_STAYS})}
    ${ticksHtml({labelledBy: 'fetch-title', answers, rows, isOff})}` : `
    <h2>Your recordings and settings</h2>
    <p class="group-hint">${nothingToBring(sources)}</p>`}
  <p class="file-offer">${FILE_QUESTION} ${fileButton({label: 'Choose file', isOff})}<br>
    <span class="row-detail">${FILE_CONTENTS}</span></p>`
}

const choiceOfSource = ({sources, source, answers, isOff}) => `
  ${recordingsHtml({sources, answers, isOff})}
  ${sourceRows(sources).length > 1 ? sourceListHtml({sources, source, answers, isOff}) : ''}`

const sourceListHtml = ({sources, source, answers, isOff}) => `
  ${groupTitle({id: 'source-title', title: SOURCE_TITLE, hint: OTHERS_STAY})}
  <div class="source-list" role="radiogroup" aria-labelledby="source-title">
    ${sourceRows(sources).map((row) => sourceRow({...row, source, sources, answers, isOff})).join('')}
  </div>
  ${noteHtml({sources, source, ticks: answers})}`

const recordingsHtml = ({sources, answers, isOff}) => {
  const rows = recordingRows(sources)
  if (!rows.length) return ''
  return `${groupTitle({id: 'recordings-title', title: RECORDINGS_TITLE, hint: UNTICKED_STAYS})}
  ${ticksHtml({labelledBy: 'recordings-title', rows, answers, isOff})}`
}

const groupTitle = ({id, title, hint}) => `<div class="group-title">
    <h2 id="${id}">${title}</h2><p class="group-hint">${hint}</p></div>`

const ticksHtml = ({rows, answers, labelledBy, isOff}) => `
  <div class="ticks" role="group" aria-labelledby="${labelledBy}">
    ${rows.map((row) => tickRow({...row, isOff, on: answers[row.key] !== false})).join('')}
  </div>`

const tickRow = ({key, title, detail, ifForgotten, on, isOff}) => `
  <button type="button" class="choice" role="checkbox" aria-checked="${on}"
    data-action="toggle-choice" data-choice="${key}"${isOff ? ' disabled' : ''}>
    <span class="tick">${lineIcon('check')}</span>
    <span class="row-text"><span class="row-title">${escapeHtml(title)}</span>
      ${detail ? `<span class="row-detail">${detail}${
  ifForgotten ? ` Untick it if ${ifForgotten}` : ''}</span>` : ''}</span>
  </button>`

const sourceRow = ({id, title, detail, warning, source, sources, answers,
  isOff}) => {
  const isChosen = id === source
  return `<div class="ticks${id === 'file' ? ' has-file' : ''}">
    <button type="button" class="choice" role="radio" aria-checked="${isChosen}"
      tabindex="${isChosen ? 0 : -1}" data-action="choose-source" data-choice="${id}"${isOff ? ' disabled' : ''}>
      <span class="radio"></span>
      <span class="row-text"><span class="row-title">${title}</span>
        <span class="row-detail">${keepDatesTogether(detail)}${
  warning ? ` <span class="is-older">${warning}</span>` : ''}</span></span>
    </button>
    ${id === 'file' ? `<p class="source-file">${chosenFile({...sources, isOff})}</p>` : ''}
    ${id === 'fetch' ? fetchFold({sources, isChosen, answers, isOff}) : ''}
  </div>`
}

const chosenFile = ({file, isOff}) => file
  ? `${fileName(file.name)} ${fileButton({label: 'Change', spokenLabel: 'Change the backup file', isOff})}`
  : fileButton({label: 'Choose file', spokenLabel: 'Choose a backup file', isOff})

const fileButton = ({label, spokenLabel, isOff}) => `<button type="button" class="link is-inline"
  data-action="choose-file" data-choice="choose-file"${
  spokenLabel ? ` aria-label="${spokenLabel}"` : ''}${isOff ? ' disabled' : ''}>${label}</button>`

const fetchFold = ({sources, isChosen, answers, isOff}) => `
  <div class="fold source-extra"${isChosen ? '' : ' inert'}>
    <span id="fetch-fold-title" hidden>${FETCH_TITLE}</span>
    ${ticksHtml({labelledBy: 'fetch-fold-title', answers, isOff, rows: fetchSettingRows(sources)})}
  </div>`

const noteHtml = (view) => {
  const {kind, lines} = sourceNote(view)
  if (!lines.length) return ''
  return `<div class="notice source-note${kind === 'warning' ? ' is-warning has-icon' : ''}">
    ${kind === 'warning' ? lineIcon('warning') : ''}
    <div>${lines.map((line) => `<p>${keepDatesTogether(line)}</p>`).join('')}</div></div>`
}

export const spokenNote = ({sources, source, answers}) => [
  source === 'fetch' ? 'The Fetch settings are shown.' : '',
  source === 'file' && isOlderFile(sources) ? 'This file is older than your last install.' : '',
  ...sourceNote({sources, source, ticks: answers}).lines
].filter(Boolean).join(' ')

export const cameBackHtml = ({isBack, cameBack, missing, setAgain, onDrive, onComputer, later,
  mustRestart}) => `
  ${missing.length ? missingHtml(missing) : ''}
  ${mustRestart ? `<p class="notice is-warning has-icon">${lineIcon('warning')}<span>${RESTART_LEFT}</span></p>` : ''}
  <dl class="after came-back">
    ${backRow({title: isBack ? 'Back on the TV' : 'Added',
    lines: cameBack.length ? cameBack : ['Nothing was added.']})}
    ${setAgain.length ? `<div><dt>If you used these, set them up again</dt><dd><ul>${
  setAgain.map(({title, place}) => `<li><span>${escapeHtml(title)}</span>
    <span class="place">${escapeHtml(place)}</span></li>`).join('')}</ul></dd></div>` : ''}
    ${onDrive.length ? backRow({title: 'Still on the hard drive', lines: onDrive}) : ''}
    ${onComputer.length ? backRow({title: 'Still on this computer', lines: onComputer}) : ''}
  </dl>
  ${later ? `<p class="hint">${later}</p>` : ''}`

const RESTART_LEFT = 'The box is recording, so it didn’t restart. Your settings show after the next ' +
  'restart: Settings › System › Restart and reset on the TV.'

const backRow = ({title, lines}) => `<div><dt>${title}</dt><dd>${lines.map((line) =>
  `<p>${keepDatesTogether(line)}</p>`).join('')}</dd></div>`

const missingHtml = (missing) => `<div class="notice is-warning has-icon missing">
  ${lineIcon('warning')}<div>
    <p class="notice-title">${missing.length === 1 ? 'This' : 'These'} didn’t come back</p>
    <ul>${missing.map(({text}) => `<li>${escapeHtml(text)}</li>`).join('')}</ul>
    ${hasMissingChannels(missing) ? `<p>${SCAN_AGAIN}</p>` : ''}</div></div>`
