/*
 * OP2 ios15: compile Apple's libpthread-486.100.11 kernel part (bsd/pthread/op2_libpthread, the pthread.kext that
 * xnu-8020 expects to register in pthread_init) into the MSM8994 kernel, with its kext view of the BSD headers.
 * Same approach as main's xnu-4903 port (libpthread-330.250.2). It owns its full ksyn_waitq_element layout; the
 * kernel's opaque counterpart in sys/pthread_internal.h reserves that size. Everything else goes through the
 * pthread_functions/pthread_callbacks tables, as with the real kext.
 */
#ifndef OP2_PTHREAD_COMPAT_H
#define OP2_PTHREAD_COMPAT_H
#undef BSD_KERNEL_PRIVATE
#undef XNU_KERNEL_PRIVATE
#define __PTHREAD_EXPOSE_INTERNALS__ 1
#define NEEDS_SCHED_CALL_T 1

struct arm_saved_state;
typedef struct arm_saved_state arm_saved_state_t;

/* The kext API's vm_fault/mach_vm_map/mach_vm_allocate are the kernel's *_external variants. */
#define vm_fault vm_fault_external
#define mach_vm_map mach_vm_map_external
#define mach_vm_allocate mach_vm_allocate_external

/* Avoid collisions with the kernel side of the callback interface. */
#define pthread_kern op2_pthread_kern
#define current_uthread op2_pthread_current_uthread
#define pthread_start op2_pthread_start
#define pthread_stop op2_pthread_stop

void op2_pthread_register(void);
#endif
