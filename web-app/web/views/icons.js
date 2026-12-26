import {ICON_PATHS} from '../dom.js'

const lineIcon = (pathData) => ({
  template: `<svg viewBox="0 0 24 24"><path :d="pathData"/></svg>`,
  setup: () => ({pathData}),
})

export const TrashIcon = lineIcon(ICON_PATHS.trash)

export const DownloadIcon = lineIcon(ICON_PATHS.download)

export const PlayIcon = lineIcon(ICON_PATHS.play)

export const LockIcon = lineIcon(ICON_PATHS.lock)

export const RestoreIcon = lineIcon(ICON_PATHS.restore)

export const CheckIcon = lineIcon(ICON_PATHS.check)

export const GripIcon = lineIcon(ICON_PATHS.grip)

export const StarIcon = lineIcon(ICON_PATHS.star)

export const SortArrow = {
  props: {descending: {type: Boolean, default: false}},
  template: `<svg viewBox="0 0 24 24" class="sort-arrow" aria-hidden="true">
    <path :d="descending ? 'M6 9l6 6 6-6' : 'M6 15l6-6 6 6'"/></svg>`,
}
