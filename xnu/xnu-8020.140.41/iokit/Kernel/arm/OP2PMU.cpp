/*
 * OnePlus 2 (MSM8994), iOS 15 / xnu-8020: a stand-in for the primary PMU service watchdogd needs.
 *
 * On an iPhone the PMU driver (Dialog PMU on SPMI) publishes IOPMUPrimary = 1. iOS 15's watchdogd looks it up first
 * thing (IOServiceMatching("IOService") + IOPropertyMatch {IOPMUPrimary: 1}) and asserts (SIGTRAP, brk #1 after
 * _os_crash) when nothing matches; it crashed and was restarted every few seconds. It uses the service only to
 * record boot progress there: IORegistryEntrySetCFProperty "IOPMUBootStage" (a number) and "IOPMUBootAppName" (the
 * foreground app). The real PM8994 PMIC is driven elsewhere (OP2Battery, RTC); nothing here touches hardware.
 *
 * Properties accepted by setProperties: IOPMUBootStage, IOPMUBootAppName (stored, logged a few times). Anything else:
 * kIOReturnUnsupported, as IOService does. No user client.
 */
#include <pexpert/arm64/board_config.h>

#if defined(ARM64_BOARD_CONFIG_MSM8994)
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSCollectionIterator.h>

#define OP2_PMU_LOG_MAX 12

class OP2PMU : public IOService {
	OSDeclareDefaultStructors(OP2PMU);
public:
	bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
	IOReturn setProperties(OSObject *properties) APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(OP2PMU, IOService);

bool
OP2PMU::start(IOService *provider)
{
	if (!IOService::start(provider)) {
		return false;
	}
	setProperty("IOPMUPrimary", 1ULL, 32);
	registerService();
	IOLog("OP2 PMU: stand-in registered (IOPMUPrimary = 1, accepts IOPMUBootStage / IOPMUBootAppName)\n");
	return true;
}

IOReturn
OP2PMU::setProperties(OSObject *properties)
{
	static int logged;
	OSDictionary *dict = OSDynamicCast(OSDictionary, properties);
	if (dict == NULL) {
		return kIOReturnBadArgument;
	}
	OSCollectionIterator *it = OSCollectionIterator::withCollection(dict);
	if (it == NULL) {
		return kIOReturnNoMemory;
	}
	IOReturn ret = kIOReturnSuccess;
	OSSymbol *key;
	while ((key = OSDynamicCast(OSSymbol, it->getNextObject())) != NULL) {
		OSObject *val = dict->getObject(key);
		OSNumber *num = OSDynamicCast(OSNumber, val);
		OSString *str = OSDynamicCast(OSString, val);
		if (key->isEqualTo("IOPMUBootStage") && num != NULL) {
			setProperty(key, num);
			if (logged++ < OP2_PMU_LOG_MAX) {
				IOLog("OP2 PMU: boot stage %llu\n", num->unsigned64BitValue());
			}
		} else if (key->isEqualTo("IOPMUBootAppName") && str != NULL) {
			setProperty(key, str);
			if (logged++ < OP2_PMU_LOG_MAX) {
				IOLog("OP2 PMU: boot app %s\n", str->getCStringNoCopy());
			}
		} else {
			ret = kIOReturnUnsupported;
		}
	}
	it->release();
	return ret;
}
#endif /* ARM64_BOARD_CONFIG_MSM8994 */
