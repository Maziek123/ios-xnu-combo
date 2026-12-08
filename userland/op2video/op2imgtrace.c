/*
 * op2imgtrace (2026-12-08): what decodes images and video in the processes libop2video.dylib is inserted into.
 * HEIC wallpapers stayed black although the HEVC decoder registered (no session was ever created), so log, through
 * the kernel log like the decoder's own lines (log_line, OP2H264Decoder.c):
 *   VTDecompressionSessionCreate: codec, decoder specification keys, result
 *   CGImageSourceCreateWithURL / WithData: path or size, type
 *   CGImageSourceCreateImageAtIndex / CreateThumbnailAtIndex: type, index, image size or NULL
 * dyld interposing (works for inserted libraries); 60 lines per call kind per process.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMedia/CoreMedia.h>
#include <ImageIO/ImageIO.h>
#include <VideoToolbox/VideoToolbox.h>
#include <stdio.h>

void op2_video_log(const char *fmt, ...);   /* OP2H264Decoder.c */

#define INTERPOSE(repl, orig) \
	__attribute__((used)) static const struct { const void *r; const void *o; } interpose_##orig \
	__attribute__((section("__DATA,__interpose"))) = { (const void *)(unsigned long)&repl, (const void *)(unsigned long)&orig };

static void
cfstr(CFStringRef s, char *b, size_t n)
{
	b[0] = 0;
	if (s && CFGetTypeID(s) == CFStringGetTypeID())
		CFStringGetCString(s, b, (CFIndex)n, kCFStringEncodingUTF8);
}

static void
keys(CFDictionaryRef d, char *b, size_t n)
{
	b[0] = 0;
	if (!d || CFGetTypeID(d) != CFDictionaryGetTypeID())
		return;
	CFIndex c = CFDictionaryGetCount(d);
	const void *k[16];
	if (c > 16) c = 16;
	CFDictionaryGetKeysAndValues(d, k, NULL);
	size_t o = 0;
	for (CFIndex i = 0; i < c && o + 2 < n; i++) {
		char t[64];
		cfstr(k[i], t, sizeof t);
		o += (size_t)snprintf(b + o, n - o, "%s%s", i ? "," : "", t);
	}
}

static OSStatus
my_VTDecompressionSessionCreate(CFAllocatorRef a, CMVideoFormatDescriptionRef fd, CFDictionaryRef spec,
                                CFDictionaryRef attrs, const VTDecompressionOutputCallbackRecord *cb,
                                VTDecompressionSessionRef *out)
{
	OSStatus st = VTDecompressionSessionCreate(a, fd, spec, attrs, cb, out);
	static unsigned n;
	if (n++ < 60) {
		FourCharCode c = fd ? CMFormatDescriptionGetMediaSubType(fd) : 0;
		CMVideoDimensions dim = fd ? CMVideoFormatDescriptionGetDimensions(fd) : (CMVideoDimensions){ 0, 0 };
		char k[96];
		keys(spec, k, sizeof k);
		op2_video_log("VTDecompressionSessionCreate '%c%c%c%c' %dx%d spec {%s} -> %d", (char)(c >> 24), (char)(c >> 16),
		              (char)(c >> 8), (char)c, dim.width, dim.height, k, (int)st);
	}
	return st;
}
INTERPOSE(my_VTDecompressionSessionCreate, VTDecompressionSessionCreate)

static unsigned sSrc;

static CGImageSourceRef
my_CGImageSourceCreateWithURL(CFURLRef url, CFDictionaryRef opts)
{
	CGImageSourceRef s = CGImageSourceCreateWithURL(url, opts);
	if (sSrc++ < 60) {
		char p[160] = "", t[48] = "";
		if (url) {
			CFStringRef ps = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle);
			cfstr(ps, p, sizeof p);
			if (ps) CFRelease(ps);
		}
		if (s) cfstr(CGImageSourceGetType(s), t, sizeof t);
		const char *base = strrchr(p, '/');
		op2_video_log("CGImageSource URL %s type %s %s", base ? base + 1 : p, t, s ? "" : "NULL");
	}
	return s;
}
INTERPOSE(my_CGImageSourceCreateWithURL, CGImageSourceCreateWithURL)

static CGImageSourceRef
my_CGImageSourceCreateWithData(CFDataRef data, CFDictionaryRef opts)
{
	CGImageSourceRef s = CGImageSourceCreateWithData(data, opts);
	if (sSrc++ < 60) {
		char t[48] = "";
		if (s) cfstr(CGImageSourceGetType(s), t, sizeof t);
		if (strstr(t, "heic") || strstr(t, "heif") || !s)
			op2_video_log("CGImageSource data %ld bytes type %s %s", data ? (long)CFDataGetLength(data) : 0L, t, s ? "" : "NULL");
	}
	return s;
}
INTERPOSE(my_CGImageSourceCreateWithData, CGImageSourceCreateWithData)

static void
log_image(const char *what, CGImageSourceRef src, size_t i, CGImageRef img)
{
	static unsigned n;
	char t[48] = "";
	if (src) cfstr(CGImageSourceGetType(src), t, sizeof t);
	if (!img || strstr(t, "heic") || strstr(t, "heif"))
		if (n++ < 60)
			op2_video_log("%s %s #%zu -> %zux%zu%s", what, t, i, img ? CGImageGetWidth(img) : 0,
			              img ? CGImageGetHeight(img) : 0, img ? "" : " NULL");
}

static CGImageRef
my_CGImageSourceCreateImageAtIndex(CGImageSourceRef src, size_t i, CFDictionaryRef opts)
{
	CGImageRef img = CGImageSourceCreateImageAtIndex(src, i, opts);
	log_image("CreateImageAtIndex", src, i, img);
	return img;
}
INTERPOSE(my_CGImageSourceCreateImageAtIndex, CGImageSourceCreateImageAtIndex)

static CGImageRef
my_CGImageSourceCreateThumbnailAtIndex(CGImageSourceRef src, size_t i, CFDictionaryRef opts)
{
	CGImageRef img = CGImageSourceCreateThumbnailAtIndex(src, i, opts);
	log_image("CreateThumbnailAtIndex", src, i, img);
	return img;
}
INTERPOSE(my_CGImageSourceCreateThumbnailAtIndex, CGImageSourceCreateThumbnailAtIndex)
