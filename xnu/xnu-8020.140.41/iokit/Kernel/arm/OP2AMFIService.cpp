/*
 * OnePlus 2 (MSM8994), iOS 15 / xnu-8020: the I/O Kit face of the built-in AMFI stub (bsd/kern/op2_amfi.c,
 * iokit/Kernel/arm/OP2Entitlements.cpp).
 *
 * On an iPhone the AppleMobileFileIntegrity kext publishes an IOService of that class; user space talks to its user
 * client. The first caller on iOS 15 is launchd's boot task launchd_cache_loader: it checks the detached signature of
 * /System/Library/xpc/launchd.plist itself (Security.framework), then opens AppleMobileFileIntegrity and calls
 * selector 6 with one scalar (1) and the plist's code-directory hash (kSecCodeInfoUnique, 20 bytes) as the input
 * structure, no outputs: AMFI is told to trust that cdhash. With no such service it aborted ("Unable to find AMFI")
 * and launchd panicked.
 *
 * This stand-in accepts every selector with success and empty outputs, and logs each call ("OP2 AMFI-UC:", at most
 * OP2_AMFI_UC_LOG_MAX lines) so the next callers and selectors show up in the boot log. There is nothing to record
 * for selector 6: the policy in op2_amfi.c already treats every signed binary as a platform binary.
 */
#include <pexpert/arm64/board_config.h>

#if defined(ARM64_BOARD_CONFIG_MSM8994)
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <sys/proc.h>

#define OP2_AMFI_UC_LOG_MAX     100

class AppleMobileFileIntegrity : public IOService {
	OSDeclareDefaultStructors(AppleMobileFileIntegrity);
public:
	bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(AppleMobileFileIntegrity, IOService);

bool
AppleMobileFileIntegrity::start(IOService *provider)
{
	if (!IOService::start(provider)) {
		return false;
	}
	setProperty(kIOUserClientClassKey, "AppleMobileFileIntegrityUserClient");
	registerService();
	IOLog("OP2 AMFI: AppleMobileFileIntegrity service registered (user client accepts every selector)\n");
	return true;
}

class AppleMobileFileIntegrityUserClient : public IOUserClient {
	OSDeclareDefaultStructors(AppleMobileFileIntegrityUserClient);
public:
	IOReturn clientClose(void) APPLE_KEXT_OVERRIDE;
	IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *args,
	    IOExternalMethodDispatch *dispatch, OSObject *target, void *reference) APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(AppleMobileFileIntegrityUserClient, IOUserClient);

IOReturn
AppleMobileFileIntegrityUserClient::clientClose(void)
{
	terminate();
	return kIOReturnSuccess;
}

IOReturn
AppleMobileFileIntegrityUserClient::externalMethod(uint32_t selector, IOExternalMethodArguments *args,
    __unused IOExternalMethodDispatch *dispatch, __unused OSObject *target, __unused void *reference)
{
	static uint32_t logged;
	uint32_t in_scalars = args->scalarInputCount;
	uint32_t in_struct = args->structureInputDescriptor != NULL ?
	    (uint32_t)args->structureInputDescriptor->getLength() : args->structureInputSize;
	uint32_t out_scalars = args->scalarOutputCount;
	uint32_t out_struct = args->structureOutputDescriptor != NULL ?
	    (uint32_t)args->structureOutputDescriptor->getLength() : args->structureOutputSize;
	uint64_t arg0 = in_scalars > 0 ? args->scalarInput[0] : 0;

	/* first 8 bytes of a small input structure (selector 6: the cdhash) */
	uint8_t head[8] = { 0 };
	if (args->structureInput != NULL && in_struct > 0 && args->structureInputDescriptor == NULL) {
		memcpy(head, args->structureInput, in_struct < sizeof(head) ? in_struct : sizeof(head));
	}

	for (uint32_t i = 0; i < out_scalars; i++) {
		args->scalarOutput[i] = 0;
	}
	args->scalarOutputCount = 0;
	if (args->structureOutputDescriptor != NULL) {
		args->structureOutputDescriptorSize = 0;
	} else {
		args->structureOutputSize = 0;
	}

	if (logged < OP2_AMFI_UC_LOG_MAX) {
		logged++;
		char name[32] = { 0 };
		proc_selfname(name, sizeof(name));
		IOLog("OP2 AMFI-UC: %s sel %u arg0 %llu in %u/%u [%02x%02x%02x%02x%02x%02x%02x%02x] out %u/%u -> 0x0\n",
		    name, selector, arg0, in_scalars, in_struct, head[0], head[1], head[2], head[3], head[4], head[5],
		    head[6], head[7], out_scalars, out_struct);
	}
	return kIOReturnSuccess;
}
#endif /* ARM64_BOARD_CONFIG_MSM8994 */
