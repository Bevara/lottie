/*
 *  Functions of the C and C++ libraries that ThorVG calls but that the player's
 *  solvers do not all export: without these the module still loads, but the
 *  first call would end it. A side module has one thread, hence locks that do
 *  nothing. A native build keeps its own libraries.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */
#ifdef __EMSCRIPTEN__

#include <stddef.h>
#include <math.h>
#include <stdlib.h>

#define LOCAL __attribute__((visibility("hidden")))

/* ---- numbers ---- */

LOCAL float atan2f(float y, float x) { return (float)atan2(y, x); }
LOCAL float cosf(float x) { return (float)cos(x); }
LOCAL float sinf(float x) { return (float)sin(x); }
LOCAL float tanf(float x) { return (float)tan(x); }

/* exact: each step takes the largest multiple y * 2^n off x */
static double rest(double x, double y, int *odd)
{
	double a = __builtin_fabs(x);
	const double b = __builtin_fabs(y);
	*odd = 0;
	if (b == 0 || a != a || b != b || a > 1.7976931348623157e308)
		return __builtin_nan("");
	if (b > 1.7976931348623157e308)
		return a;
	while (a >= b)
	{
		double step = b;
		while (step <= a / 2)
			step *= 2;
		if (step == b)
			*odd = !*odd;
		a -= step;
	}
	return a;
}

LOCAL float fmodf(float x, float y)
{
	int odd;
	return (float)__builtin_copysign(rest(x, y, &odd), x);
}

/* what is left of x once the nearest multiple of y is taken off, the even one
 * when two are as near */
LOCAL float remainderf(float x, float y)
{
	int odd;
	double r = rest(x, y, &odd);
	const double b = __builtin_fabs((double)y);
	if (2 * r > b || (2 * r == b && odd))
		r -= b;
	return (float)(x < 0 ? -r : r);
}

/* only draws the numbers of the "random" text selectors */
static unsigned int seed = 1;
LOCAL int rand(void)
{
	seed = seed * 1103515245u + 12345u;
	return (int)(seed >> 1);
}

LOCAL unsigned long strtoul(const char *s, char **end, int base)
{
	const char *p = s;
	unsigned long v = 0;
	int minus = 0, any = 0, over = 0;
	while (*p == ' ' || (*p >= '\t' && *p <= '\r'))
		p++;
	if (*p == '+' || *p == '-')
		minus = *p++ == '-';
	if ((!base || base == 16) && p[0] == '0' && (p[1] | 32) == 'x')
	{
		p += 2;
		base = 16;
	}
	if (!base)
		base = *p == '0' ? 8 : 10;
	for (;; p++)
	{
		const int d = *p >= '0' && *p <= '9' ? *p - '0' : (*p | 32) >= 'a' && (*p | 32) <= 'z' ? (*p | 32) - 'a' + 10 : 99;
		if (d >= base)
			break;
		any = 1;
		if (v > (~0ul - (unsigned long)d) / (unsigned long)base)
			over = 1;
		v = v * (unsigned long)base + (unsigned long)d;
	}
	if (end)
		*end = (char *)(any ? p : s);
	return over ? ~0ul : minus ? 0 - v : v;
}

/* ---- the C++ library, under its mangled names ---- */

/* std::mutex: lock(), unlock() and its destructor */
LOCAL void _ZNSt3__25mutex4lockEv(void *m) { (void)m; }
LOCAL void _ZNSt3__25mutex6unlockEv(void *m) { (void)m; }
LOCAL void *_ZNSt3__25mutexD1Ev(void *m) { return m; }

/* std::__hash_memory(const void *, size_t): FNV-1a */
LOCAL size_t _ZNSt3__213__hash_memoryEPKvm(const void *data, size_t n)
{
	const unsigned char *p = (const unsigned char *)data;
	unsigned int h = 2166136261u;
	while (n--)
		h = (h ^ *p++) * 16777619u;
	return h;
}

/* what a thread destroys when it ends: the module lives as long as the page */
LOCAL int __cxa_thread_atexit(void (*f)(void *), void *object, void *dso)
{
	(void)f;
	(void)object;
	(void)dso;
	return 0;
}

#endif
