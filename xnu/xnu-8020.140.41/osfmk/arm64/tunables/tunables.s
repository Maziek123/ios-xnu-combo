/*
 * OP2 ios15: osfmk/arm64/start.s includes this file, which the open-source xnu-8020 release does not contain.
 * Apple's version applies per-SoC chicken-bit tunables for Apple CPUs, selected by MIDR. MSM8994's
 * Cortex-A57/A53 need none from the kernel (the bootloader sets up the CPU), so APPLY_TUNABLES does nothing.
 */
.macro APPLY_TUNABLES midr, tmp1, tmp2
.endmacro
