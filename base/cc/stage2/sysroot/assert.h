#ifndef _S2_ASSERT_H
#define _S2_ASSERT_H
#if defined(_WIN32)
void _assert(const char *, const char *, unsigned int);
#elif defined(__APPLE__)
void __assert_rtn(const char *, const char *, int, const char *);
#else
void __assert_fail(const char *, const char *, int, const char *);
#endif
#endif
#undef assert
#ifdef NDEBUG
#define assert(e) ((void)0)
#elif defined(_WIN32)
#define assert(e) ((e) ? (void)0 : _assert(#e, __FILE__, (unsigned int)__LINE__))
#elif defined(__APPLE__)
#define assert(e) ((e) ? (void)0 : __assert_rtn("", __FILE__, __LINE__, #e))
#else
#define assert(e) ((e) ? (void)0 : __assert_fail(#e, __FILE__, __LINE__, ""))
#endif
