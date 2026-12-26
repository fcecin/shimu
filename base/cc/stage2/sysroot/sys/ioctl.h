#ifndef _S2_SYS_IOCTL_H
#define _S2_SYS_IOCTL_H
#if defined(__APPLE__)
#define TIOCGWINSZ 0x40087468UL
#else
#define TIOCGWINSZ 0x5413UL
#endif
struct winsize { unsigned short ws_row, ws_col, ws_xpixel, ws_ypixel; };
int ioctl(int, unsigned long, ...);
#endif
