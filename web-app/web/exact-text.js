export const exactParts = (text) => text.split('`')
  .map((words, index) => ({words, exact: index % 2 === 1}))
  .filter(({words}) => words)
