#ifndef FREETVBOX_CHILD_LIMITS_H
#define FREETVBOX_CHILD_LIMITS_H

#define CHILD_LIMITS_NO_ADDRESS_LIMIT 0LL
#define CHILD_LIMITS_AD_SCAN_BYTES (512LL * 1024 * 1024)
#define CHILD_LIMITS_PICTURE_MAKER_BYTES (160LL * 1024 * 1024)
#define CHILD_LIMITS_PICTURE_TOOL_BYTES (256LL * 1024 * 1024)
#define CHILD_LIMITS_OOM_SCORE_FILE "/proc/self/oom_score_adj"

void child_limits_expendable(long long address_space_bytes);
void child_limits_ordinary(void);

#endif
