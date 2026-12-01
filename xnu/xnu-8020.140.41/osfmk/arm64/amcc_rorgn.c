/*
 * OP2 ios15: osfmk/conf/files.arm64 lists this file for every arm64 kernel, but the open-source xnu-8020
 * release does not contain it. Apple's version locks the kernel text with the KTRR/CTRR read-only region
 * hardware of Apple SoCs (rorgn_stash_range, rorgn_lockdown). MSM8994 has neither, and amcc_rorgn.h declares
 * those only under KERNEL_INTEGRITY_KTRR/CTRR, so this translation unit is empty for MSM8994.
 */
#include <arm64/amcc_rorgn.h>

#if defined(KERNEL_INTEGRITY_KTRR) || defined(KERNEL_INTEGRITY_CTRR)
#error "amcc_rorgn.c: Apple's KTRR/CTRR lockdown code is not in the open-source release"
#endif
