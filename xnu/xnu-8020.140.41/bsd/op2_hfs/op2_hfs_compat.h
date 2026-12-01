/*
 * Compile Apple's HFS kext sources inside OP2 the way the kext is built:
 * with the kext (KPI) view of the kernel headers, and with only HFS's own
 * kext-config.h deciding features. The kernel's -DCONFIG_* options are not
 * visible to a kext build, so the ones HFS tests are cleared first.
 */
#ifndef OP2_HFS_COMPAT_H
#define OP2_HFS_COMPAT_H
#undef BSD_KERNEL_PRIVATE
#undef XNU_KERNEL_PRIVATE
#undef CONFIG_PROTECT
#undef CONFIG_SEARCHFS
#undef CONFIG_HFS_DIRLINK
#undef CONFIG_SECLUDED_RENAME
#undef CONFIG_MACF
#undef CONFIG_HFS_RBTREE
#undef QUOTA
#undef NAMEDSTREAMS
#undef FIFO
#undef HFS_COMPRESSION

struct arm_saved_state;
typedef struct arm_saved_state arm_saved_state_t;

#include "core/kext-config.h"
#include <IOKit/IOLib.h>

/* ios15: IOMallocZero is declared by xnu-8020's IOLib.h (main's 4903 kernel lacked it). */

#ifndef IOMallocType
#define IOMallocType(type) IOMallocZero(sizeof(type))
#endif

#ifndef IOFreeType
#define IOFreeType(ptr, type) IOFree((ptr), sizeof(type))
#endif

#ifndef IOMallocZeroType
#define IOMallocZeroType(type) IOMallocZero(sizeof(type))
#endif

#ifndef IONewZero
#define IONewZero(type, number) \
( ((number) != 0 && ((vm_size_t) ((sizeof(type) * (number) / (number))) != sizeof(type)) \
  ? 0 \
  : ((type*)IOMallocZero(sizeof(type) * (number)))) )
#endif

#ifndef IOMallocData
#define IOMallocData(size) IOMalloc(size)
#endif

#ifndef IOMallocZeroData
#define IOMallocZeroData(size) IOMallocZero(size)
#endif

#ifndef IONewData
#define IONewData(type, count) IONew(type, count)
#endif

#ifndef IONewZeroData
#define IONewZeroData(type, count) IONewZero(type, count)
#endif

#ifndef IOFreeData
#define IOFreeData(ptr, size) IOFree((ptr), (size))
#endif

#ifndef IODeleteData
#define IODeleteData(ptr, type, count) IODelete((ptr), type, (count))
#endif

/*
 * ios15: main's shims for task_update_physical_writes (+ TASK_PHYSICAL_WRITE_METADATA, TASK_BALANCE_CREDIT),
 * struct fsioc_cas_bsdflags / FSIOC_CAS_BSDFLAGS, vn_getpath_ext, ZC_NOENCRYPT and zone_create are gone: xnu-8020
 * has all of them (TASK_* and ZC_NOENCRYPT as enum values, which an #ifndef cannot see, so the 4903 shims would
 * have overwritten them with 0).
 */

/* Built in, not a loadable kext (see op2_hfs_iokit.c). */
#define OSKextGetCurrentLoadTag op2_hfs_current_load_tag
#endif
