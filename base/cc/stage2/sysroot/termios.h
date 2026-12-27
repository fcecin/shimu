#ifndef _S2_TERMIOS_H
#define _S2_TERMIOS_H
#define TCSANOW 0
#define TCSADRAIN 1
#define TCSAFLUSH 2
#if defined(__APPLE__)
typedef unsigned long tcflag_t, speed_t;
typedef unsigned char cc_t;
#define VMIN 16
#define VTIME 17
#define IGNBRK 0x0001UL
#define BRKINT 0x0002UL
#define PARMRK 0x0008UL
#define ISTRIP 0x0020UL
#define INLCR 0x0040UL
#define IGNCR 0x0080UL
#define ICRNL 0x0100UL
#define IXON 0x0200UL
#define OPOST 0x0001UL
#define CSIZE 0x0300UL
#define CS8 0x0300UL
#define PARENB 0x1000UL
#define ECHO 0x0008UL
#define ECHONL 0x0010UL
#define ISIG 0x0080UL
#define ICANON 0x0100UL
#define IEXTEN 0x0400UL
struct termios {
  tcflag_t c_iflag, c_oflag, c_cflag, c_lflag;
  cc_t c_cc[20];
  speed_t c_ispeed, c_ospeed;
};
#else
typedef unsigned int tcflag_t, speed_t;
typedef unsigned char cc_t;
#define VTIME 5
#define VMIN 6
#define IGNBRK 0000001U
#define BRKINT 0000002U
#define PARMRK 0000010U
#define ISTRIP 0000040U
#define INLCR 0000100U
#define IGNCR 0000200U
#define ICRNL 0000400U
#define IXON 0002000U
#define OPOST 0000001U
#define CSIZE 0000060U
#define CS8 0000060U
#define PARENB 0000400U
#define ISIG 0000001U
#define ICANON 0000002U
#define ECHO 0000010U
#define ECHONL 0000100U
#define IEXTEN 0100000U
struct termios {
  tcflag_t c_iflag, c_oflag, c_cflag, c_lflag;
  cc_t c_line, c_cc[32];
  speed_t c_ispeed, c_ospeed;
};
#endif
int tcgetattr(int, struct termios *);
int tcsetattr(int, int, const struct termios *);
#endif
