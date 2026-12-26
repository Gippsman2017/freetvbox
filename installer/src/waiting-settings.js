import {DATA_DIR, INSTALL_DIR} from './box.js'
import {withAdvice} from './ui.js'

export const RESTORE_STAGING = `${DATA_DIR}/.kept-restore`

export const readBoxSetting = async ({shell, name}) => {
  const answer = await shell.run(`sh ${INSTALL_DIR}/uninstall.sh setting ${name} 2>/dev/null`)
  if (UNKNOWN_COMMAND.includes(answer.code)) {
    throw withAdvice(new Error(`The box couldn't read ${name}.`), 'Update Freetvbox on the box, then try again.')
  }
  return answer
}

export const writeBoxSetting = async ({shell, name, text}) => {
  const {output} = await shell.run(`if ${isWaiting(`${RESTORE_STAGING}/${name}`)}; then echo WAITING; fi`)
  const isLeftWaiting = /WAITING/.test(output)
  await shell.upload({data: Buffer.from(text), path: `${isLeftWaiting ? RESTORE_STAGING : DATA_DIR}/${name}`,
    mode: '644'})
  if (isLeftWaiting && name === 'settings.conf') await noteSettingsBefore({shell})
}

export const noteSettingsBefore = ({shell}) =>
  shell.run(`cat ${DATA_DIR}/settings.conf > ${RESTORE_STAGING}/settings.before 2>/dev/null; true`)

export const settingsWait = async ({shell}) =>
  /WAITING/.test((await shell.run(`if [ -f ${RESTORE_STAGING}/ready ]; then echo WAITING; fi`)).output)

const UNKNOWN_COMMAND = [2, 127]

const isWaiting = (file) => `[ -f ${RESTORE_STAGING}/ready ] && [ -f ${file} ]`
