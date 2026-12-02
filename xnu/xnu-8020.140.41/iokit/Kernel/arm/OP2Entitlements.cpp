/*
 * OnePlus 2 (MSM8994), iOS 15 / xnu-8020: the entitlements half of the built-in AMFI stub (bsd/kern/op2_amfi.c).
 *
 * In xnu-8020 the kernel only sees a process's entitlements through AppleMobileFileIntegrity: AMFI attaches an
 * "OSEntitlements" object to each validated code signature (cs_blob->csb_entitlements) and registers an amfi_t
 * interface (libkern/amfi) that the kernel calls to query it (IOTaskHasEntitlement, IOUserClient entitlements,
 * csops CS_OPS_ENTITLEMENTS_BLOB). With no AMFI kext every entitlement check failed; the first one to stop iOS 15
 * was bindfs ("com.apple.private.bindfs-allow") in launchd's mount-phase-1 (EPERM, exit 77).
 *
 * This provider: op2_amfi's vnode_check_signature hook hands over the signature's XML entitlements blob; it is
 * parsed with OSUnserializeXML into an OSDictionary, kept with a copy of the blob in an OP2Entitlements object, and
 * attached to the blob. Queries are the CoreEntitlements operations the kernel sends (select key / index, match
 * bool / string / prefix / integer, string-allowed), evaluated on that dictionary.
 * Not implemented (not used with pmap_cs off): DER entitlements ("transmuted"), the CoreEntitlements der_vm
 * functions, query contexts. The entitlements' hash against the code directory is not checked (no real AMFI here).
 */
#include <pexpert/arm64/board_config.h>

#if defined(ARM64_BOARD_CONFIG_MSM8994)
#include <libkern/c++/OSObject.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSUnserialize.h>
#include <libkern/amfi/amfi.h>
#include <kern/cs_blobs.h>
#include <kern/kalloc.h>
#include <IOKit/IOLib.h>

class OP2Entitlements : public OSObject
{
	OSDeclareDefaultStructors(OP2Entitlements);
public:
	OSDictionary *dict;     /* parsed entitlements (never NULL once created) */
	uint8_t      *blob;     /* copy of the CS_GenericBlob: magic, big-endian length, XML */
	size_t        blob_len;
	bool          invalid;
	bool init() APPLE_KEXT_OVERRIDE { return OSObject::init(); }
	void free() APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(OP2Entitlements, OSObject);

/* called from bsd/kern/op2_amfi.c */
extern "C" void op2_entitlements_register_amfi(void);
extern "C" void *op2_entitlements_create(const void *raw);

void
OP2Entitlements::free()
{
	OSSafeReleaseNULL(dict);
	if (blob) {
		kfree_data(blob, blob_len);
		blob = NULL;
	}
	OSObject::free();
}

/* distinct, non-NULL error values; the kernel only compares against kNoError */
static const char op2_ce_errors[6] = { 0 };
#define OP2_CE_ERR(i) ((CEError_t)(const void *)&op2_ce_errors[i])

static OSObject *
op2_ce_select_key(OSObject *cur, const uint8_t *key, size_t len)
{
	OSDictionary *d = OSDynamicCast(OSDictionary, cur);
	char buf[CE_MAX_KEY_SIZE + 1];
	if (d == NULL || key == NULL || len > CE_MAX_KEY_SIZE) {
		return NULL;
	}
	memcpy(buf, key, len);
	buf[len] = 0;
	return d->getObject(buf);
}

static bool
op2_ce_string_is(OSObject *o, const uint8_t *s, size_t len, bool prefix)
{
	OSString *str = OSDynamicCast(OSString, o);
	if (str == NULL) {
		return false;
	}
	size_t sl = str->getLength();
	if (prefix ? sl < len : sl != len) {
		return false;
	}
	return memcmp(str->getCStringNoCopy(), s, len) == 0;
}

/* string, or array containing such a string */
static bool
op2_ce_string_allowed(OSObject *o, const uint8_t *s, size_t len, bool prefix)
{
	if (op2_ce_string_is(o, s, len, prefix)) {
		return true;
	}
	OSArray *a = OSDynamicCast(OSArray, o);
	for (unsigned i = 0; a != NULL && i < a->getCount(); i++) {
		if (op2_ce_string_is(a->getObject(i), s, len, prefix)) {
			return true;
		}
	}
	return false;
}

static CEError_t
op2_ent_query(void *osent, __unused uint8_t cdhash[CS_CDHASH_LEN], CEQuery_t query, size_t n)
{
	OP2Entitlements *e = OSDynamicCast(OP2Entitlements, (OSObject *)osent);
	if (e == NULL || e->invalid) {
		return OP2_CE_ERR(2);   /* kInvalidArgument */
	}
	OSObject *cur = e->dict;
	for (size_t i = 0; i < n && cur != NULL; i++) {
		const CEQueryOperation_t *op = &query[i];
		bool dyn = (op->opcode & kCEOpDynamic) != 0;
		const uint8_t *sp = dyn ? op->parameters.dynamicParameter.data : op->parameters.stringParameter.data;
		size_t sl = dyn ? op->parameters.dynamicParameter.length : op->parameters.stringParameter.length;
		switch ((uint64_t)op->opcode & ~(uint64_t)kCEOpDynamic) {
		case kCEOpNoop:
			break;
		case kCEOpSelectKey:
			cur = op2_ce_select_key(cur, sp, sl);
			break;
		case kCEOpSelectIndex: {
			OSArray *a = OSDynamicCast(OSArray, cur);
			int64_t idx = op->parameters.numericParameter;
			cur = (a != NULL && idx >= 0 && (uint64_t)idx < a->getCount()) ? a->getObject((unsigned)idx) : NULL;
			break;
		}
		case kCEOpMatchString:
			cur = op2_ce_string_is(cur, sp, sl, false) ? cur : NULL;
			break;
		case kCEOpMatchStringPrefix:
			cur = op2_ce_string_is(cur, sp, sl, true) ? cur : NULL;
			break;
		case kCEOpMatchBool: {
			OSBoolean *b = OSDynamicCast(OSBoolean, cur);
			cur = (b != NULL && b->isTrue() == (op->parameters.numericParameter != 0)) ? cur : NULL;
			break;
		}
		case kCEOpMatchInteger: {
			OSNumber *num = OSDynamicCast(OSNumber, cur);
			cur = (num != NULL && (int64_t)num->unsigned64BitValue() == op->parameters.numericParameter) ? cur : NULL;
			break;
		}
		case kCEOpStringValueAllowed:
			cur = op2_ce_string_allowed(cur, sp, sl, false) ? cur : NULL;
			break;
		case kCEOpStringPrefixValueAllowed:
			cur = op2_ce_string_allowed(cur, sp, sl, true) ? cur : NULL;
			break;
		default:
			cur = NULL;
			break;
		}
	}
	return cur != NULL ? OP2_CE_ERR(0) : OP2_CE_ERR(5);   /* kNoError : kQueryCannotBeSatisfied */
}

static void
op2_ent_invalidate(void *osent)
{
	OP2Entitlements *e = OSDynamicCast(OP2Entitlements, (OSObject *)osent);
	if (e != NULL) {
		e->invalid = true;
	}
}

/* caller owns the result (kern_cs.c csblob_entitlements_dictionary_copy) */
static void *
op2_ent_asdict(void *osent)
{
	OP2Entitlements *e = OSDynamicCast(OP2Entitlements, (OSObject *)osent);
	if (e == NULL || e->dict == NULL) {
		return NULL;
	}
	e->dict->retain();
	return e->dict;
}

/* caller frees the copy with kfree_data(blob, ntohl(blob->length)) (kern_proc.c CS_OPS_ENTITLEMENTS_BLOB) */
static bool
op2_ent_get_xml(void *osent, CS_GenericBlob **out)
{
	OP2Entitlements *e = OSDynamicCast(OP2Entitlements, (OSObject *)osent);
	if (e == NULL || e->blob == NULL || out == NULL) {
		return false;
	}
	uint8_t *copy = (uint8_t *)kalloc_data(e->blob_len, Z_WAITOK);
	if (copy == NULL) {
		return false;
	}
	memcpy(copy, e->blob, e->blob_len);
	*out = (CS_GenericBlob *)copy;
	return true;
}

static bool
op2_ent_get_transmuted(__unused void *osent, __unused const CS_GenericBlob **out)
{
	return false;           /* no DER form; csops then reports no DER entitlements */
}

static amfi_t op2_amfi_iface;

extern "C" void
op2_entitlements_register_amfi(void)
{
	op2_amfi_iface.OSEntitlements_invalidate = op2_ent_invalidate;
	op2_amfi_iface.OSEntitlements_asdict = op2_ent_asdict;
	op2_amfi_iface.OSEntitlements_query = op2_ent_query;
	op2_amfi_iface.OSEntitlements_get_transmuted = op2_ent_get_transmuted;
	op2_amfi_iface.OSEntitlements_get_xml = op2_ent_get_xml;
	op2_amfi_iface.CoreEntitlements.version = CE_BRIDGE_STRUCT_VERSION;
	op2_amfi_iface.CoreEntitlements.kNoError = OP2_CE_ERR(0);
	op2_amfi_iface.CoreEntitlements.kAPIMisuse = OP2_CE_ERR(1);
	op2_amfi_iface.CoreEntitlements.kInvalidArgument = OP2_CE_ERR(2);
	op2_amfi_iface.CoreEntitlements.kAllocationFailed = OP2_CE_ERR(3);
	op2_amfi_iface.CoreEntitlements.kMalformedEntitlements = OP2_CE_ERR(4);
	op2_amfi_iface.CoreEntitlements.kQueryCannotBeSatisfied = OP2_CE_ERR(5);
	amfi_interface_register(&op2_amfi_iface);
	printf("OP2 AMFI: entitlements interface registered (XML entitlements, CoreEntitlements queries)\n");
}

/*
 * From op2_amfi's vnode_check_signature: blob is the signature's raw entitlements blob (CSMAGIC_EMBEDDED_ENTITLEMENTS,
 * big-endian length including the 8-byte header, then XML). Returns a new object (+1) or NULL.
 */
extern "C" void *
op2_entitlements_create(const void *raw)
{
	const CS_GenericBlob *b = (const CS_GenericBlob *)raw;
	if (b == NULL || ntohl(b->magic) != CSMAGIC_EMBEDDED_ENTITLEMENTS) {
		return NULL;
	}
	size_t len = ntohl(b->length);
	if (len < sizeof(CS_GenericBlob) || len > 1024 * 1024) {
		return NULL;
	}
	OP2Entitlements *e = OSTypeAlloc(OP2Entitlements);
	if (e == NULL || !e->init()) {
		OSSafeReleaseNULL(e);
		return NULL;
	}
	e->blob = (uint8_t *)kalloc_data(len, Z_WAITOK);
	size_t xml_len = len - sizeof(CS_GenericBlob);
	char *xml = (char *)kalloc_data(xml_len + 1, Z_WAITOK);
	if (e->blob == NULL || xml == NULL) {
		if (xml != NULL) {
			kfree_data(xml, xml_len + 1);
		}
		e->release();
		return NULL;
	}
	memcpy(e->blob, b, len);
	e->blob_len = len;
	memcpy(xml, b->data, xml_len);
	xml[xml_len] = 0;
	OSString *err = NULL;
	OSObject *obj = OSUnserializeXML(xml, &err);
	kfree_data(xml, xml_len + 1);
	e->dict = OSDynamicCast(OSDictionary, obj);
	if (e->dict == NULL) {
		static int complaints;
		if (complaints++ < 8) {
			printf("OP2 AMFI: entitlements did not parse as a dictionary (%s)\n",
			    err ? err->getCStringNoCopy() : "no error text");
		}
		OSSafeReleaseNULL(obj);
		e->dict = OSDictionary::withCapacity(1);
	}
	OSSafeReleaseNULL(err);
	return e;
}
#endif /* ARM64_BOARD_CONFIG_MSM8994 */
