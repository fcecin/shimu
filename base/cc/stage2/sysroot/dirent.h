#ifndef _S2_DIRENT_H
#define _S2_DIRENT_H
#include <sys/types.h>
#define DT_UNKNOWN 0
#define DT_FIFO 1
#define DT_CHR 2
#define DT_DIR 4
#define DT_BLK 6
#define DT_REG 8
#define DT_LNK 10
#define DT_SOCK 12
#if defined(_WIN32)
#include <stdlib.h>
struct dirent { unsigned long long d_ino; unsigned char d_type; char d_name[260]; };
struct __s2_finddata64 { unsigned int attrib; long long tc, ta, tw, sz; char name[260]; };
typedef struct { long long h; int first; struct __s2_finddata64 fd; struct dirent ent; } DIR;
long long _findfirst64(const char *, struct __s2_finddata64 *);
int _findnext64(long long, struct __s2_finddata64 *), _findclose(long long);
static inline DIR *opendir(const char *nm) {
  DIR *d; char *p; size_t n = 0, i;
  if (!nm || !*nm) return NULL;
  while (nm[n]) n++;
  p = (char *)malloc(n + 3); if (!p) return NULL;
  for (i = 0; i < n; i++) p[i] = nm[i];
  if (n && p[n - 1] != '/' && p[n - 1] != '\\') p[n++] = '/';
  p[n++] = '*'; p[n] = '\0';
  d = (DIR *)calloc(1, sizeof(DIR)); if (!d) { free(p); return NULL; }
  d->h = _findfirst64(p, &d->fd); free(p);
  if (d->h == -1LL) { free(d); return NULL; }
  d->first = 1; return d;
}
static inline struct dirent *readdir(DIR *d) {
  size_t i = 0;
  if (!d || d->h == -1LL) return NULL;
  if (d->first) d->first = 0;
  else if (_findnext64(d->h, &d->fd)) return NULL;
  d->ent.d_ino = 0; d->ent.d_type = (d->fd.attrib & 0x10U) ? DT_DIR : DT_REG;
  while (i < 259 && d->fd.name[i]) { d->ent.d_name[i] = d->fd.name[i]; i++; }
  d->ent.d_name[i] = '\0'; return &d->ent;
}
static inline int closedir(DIR *d) { if (!d) return -1; if (d->h != -1LL) _findclose(d->h); free(d); return 0; }
static inline int dirfd(DIR *d) { (void)d; return -1; }
#else
#if defined(__APPLE__)
struct dirent { unsigned long d_ino, d_seekoff; unsigned short d_reclen, d_namlen; unsigned char d_type; char d_name[1024]; };
#else
struct dirent { ino_t d_ino; off_t d_off; unsigned short d_reclen; unsigned char d_type; char d_name[256]; };
#endif
typedef struct __s2_dir DIR;
DIR *opendir(const char *);
struct dirent *readdir(DIR *);
int closedir(DIR *), dirfd(DIR *);
void rewinddir(DIR *);
#endif
#endif
