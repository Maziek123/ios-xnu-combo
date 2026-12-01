/*
 * OnePlus 2, iOS 15 bring-up (branch ios15, milestone I6): the smallest possible process 1.
 *
 * Installed as /sbin/launchd on the test RAM disk (tools/mk-ios15-test-rd.sh) to show that the xnu-8020 kernel can
 * exec and run user code before a real iOS 15 root exists. No libc, no dyld: raw system calls only.
 * It opens /dev/console, writes one line (it lands in the ramoops console log), then reports once every 5 seconds
 * and otherwise sleeps, so process 1 stays alive until op2_deadline resets the phone.
 *
 * Build: tools/mk-ios15-test-rd.sh (static, PIE, arm64, iOS 15 target, Xcode 13.4.1 clang).
 */
typedef unsigned long u64;

#define SYS_exit    1
#define SYS_write   4
#define SYS_open    5
#define SYS_getpid  20
#define SYS_select  93

static long
sys3(long n, long a, long b, long c)
{
	register long x0 __asm__("x0") = a;
	register long x1 __asm__("x1") = b;
	register long x2 __asm__("x2") = c;
	register long x16 __asm__("x16") = n;
	/* Darwin arm64: carry flag set on error; x0 then holds errno. Return -errno in that case. */
	__asm__ volatile ("svc #0x80\n"
	                  "b.cc 1f\n"
	                  "neg x0, x0\n"
	                  "1:"
	                  : "+r"(x0) : "r"(x1), "r"(x2), "r"(x16) : "memory", "cc");
	return x0;
}

static long
sys5(long n, long a, long b, long c, long d, long e)
{
	register long x0 __asm__("x0") = a;
	register long x1 __asm__("x1") = b;
	register long x2 __asm__("x2") = c;
	register long x3 __asm__("x3") = d;
	register long x4 __asm__("x4") = e;
	register long x16 __asm__("x16") = n;
	__asm__ volatile ("svc #0x80\n"
	                  "b.cc 1f\n"
	                  "neg x0, x0\n"
	                  "1:"
	                  : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x16) : "memory", "cc");
	return x0;
}

static u64
slen(const char *s)
{
	u64 n = 0;
	while (s[n]) {
		n++;
	}
	return n;
}

static void
put(long fd, const char *s)
{
	sys3(SYS_write, fd, (long)s, (long)slen(s));
}

/* decimal for small non-negative or negative numbers */
static void
put_num(long fd, long v)
{
	char buf[24];
	int i = sizeof(buf) - 1, neg = v < 0;
	u64 u = neg ? (u64)(-v) : (u64)v;
	buf[i] = 0;
	do {
		buf[--i] = (char)('0' + u % 10);
		u /= 10;
	} while (u && i > 1);
	if (neg) {
		buf[--i] = '-';
	}
	put(fd, &buf[i]);
}

struct timeval64 {
	long tv_sec;
	int tv_usec;
};

__attribute__((noreturn)) void
_start(void)
{
	long fd = sys3(SYS_open, (long)"/dev/console", 1 /* O_WRONLY */, 0);
	if (fd < 0) {
		/* nowhere to report: exit with a recognisable status (the kernel logs process 1's exit) */
		sys3(SYS_exit, 70, 0, 0);
	}
	put(fd, "\nOP2 TESTINIT: user space runs on the iOS 15 kernel (pid ");
	put_num(fd, sys3(SYS_getpid, 0, 0, 0));
	put(fd, ", fd ");
	put_num(fd, fd);
	put(fd, ")\n");

	for (long n = 1;; n++) {
		struct timeval64 tv = { 5, 0 };
		long r = sys5(SYS_select, 0, 0, 0, 0, (long)&tv);
		put(fd, "OP2 TESTINIT: alive ");
		put_num(fd, n * 5);
		put(fd, " s (select ");
		put_num(fd, r);
		put(fd, ")\n");
	}
}
