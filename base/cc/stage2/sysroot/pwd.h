#ifndef _S2_PWD_H
#define _S2_PWD_H
#include <sys/types.h>
#if defined(__APPLE__)
struct passwd {
  char *pw_name, *pw_passwd;
  uid_t pw_uid; gid_t pw_gid;
  time_t pw_change;
  char *pw_class, *pw_gecos, *pw_dir, *pw_shell;
  time_t pw_expire;
};
struct passwd *getpwuid(uid_t);
struct passwd *getpwnam(const char *);
#elif defined(_WIN32)
struct passwd { char *pw_name, *pw_passwd; uid_t pw_uid; gid_t pw_gid; char *pw_gecos, *pw_dir, *pw_shell; };
static inline struct passwd *getpwuid(uid_t u) { (void)u; return NULL; }
static inline struct passwd *getpwnam(const char *n) { (void)n; return NULL; }
#else
struct passwd { char *pw_name, *pw_passwd; uid_t pw_uid; gid_t pw_gid; char *pw_gecos, *pw_dir, *pw_shell; };
struct passwd *getpwuid(uid_t);
struct passwd *getpwnam(const char *);
#endif
#endif
