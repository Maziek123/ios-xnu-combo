/* OP2 ios15: built-in pthread provider, Apple libpthread-486.100.11 (macOS 12.5 / iOS 15.6, pairs with xnu-8020.140.41). */
#if defined(ARM64_BOARD_CONFIG_MSM8994)
#include "op2_pthread_compat.h"
#include "op2_libpthread/kern/kern_init.c"

/* The provider's full layout must fit the kernel's reserved storage (sys/pthread_internal.h). */
_Static_assert(sizeof(struct ksyn_waitq_element) == 56,
    "update the OP2 ksyn storage in sys/pthread_internal.h");

#define XNU_KERNEL_PRIVATE 1
#include <pexpert/pexpert.h>

/* Called from pthread_init() (pthread_shims.c) when no pthread kext has registered: this kernel loads no kexts. */
void
op2_pthread_register(void)
{
	kern_return_t kr = op2_pthread_start(NULL, NULL);
	if (kr != KERN_SUCCESS || op2_pthread_kern == NULL) {
		panic("OP2: pthread provider registration failed: %d", kr);
	}
	kprintf("OP2 pthread: libpthread-486.100.11 registered\n");
}
#endif /* ARM64_BOARD_CONFIG_MSM8994 */
