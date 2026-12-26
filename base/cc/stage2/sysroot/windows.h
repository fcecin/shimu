#ifndef _S2_WINDOWS_H
#define _S2_WINDOWS_H
#include <stddef.h>
#include <stdint.h>
#define WINAPI
#define CALLBACK
#define APIENTRY
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
typedef void *HANDLE, *HWND, *HDC, *HMODULE, *HINSTANCE, *HBRUSH, *HCURSOR, *HICON, *HMENU, *LPVOID;
typedef const void *LPCVOID;
typedef unsigned char BYTE;
typedef unsigned short WORD, ATOM;
typedef unsigned int DWORD, UINT, ULONG;
typedef int BOOL, LONG;
typedef unsigned long long WPARAM, ULONGLONG, ULONG_PTR, SIZE_T;
typedef long long LPARAM, LRESULT, (*FARPROC)(void);
typedef const char *LPCSTR;
typedef char *LPSTR;
typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
#define INVALID_HANDLE_VALUE ((HANDLE)(long long)-1)
#define STD_INPUT_HANDLE ((DWORD)-10)
#define STD_OUTPUT_HANDLE ((DWORD)-11)
#define STD_ERROR_HANDLE ((DWORD)-12)
#define ENABLE_ECHO_INPUT 0x0004U
#define LOWORD(l) ((WORD)((ULONG_PTR)(l) & 0xFFFFU))
#define HIWORD(l) ((WORD)(((ULONG_PTR)(l) >> 16) & 0xFFFFU))
#define WM_DESTROY 0x0002U
#define WM_CLOSE 0x0010U
#define WM_QUIT 0x0012U
#define WM_KEYDOWN 0x0100U
#define WM_KEYUP 0x0101U
#define WM_CHAR 0x0102U
#define WM_MOUSEMOVE 0x0200U
#define WM_LBUTTONDOWN 0x0201U
#define WM_LBUTTONUP 0x0202U
#define WM_RBUTTONDOWN 0x0204U
#define WM_RBUTTONUP 0x0205U
#define WM_MBUTTONDOWN 0x0207U
#define WM_MBUTTONUP 0x0208U
#define WM_MOUSEWHEEL 0x020AU
#define VK_BACK 0x08U
#define VK_TAB 0x09U
#define VK_RETURN 0x0DU
#define VK_SHIFT 0x10U
#define VK_CONTROL 0x11U
#define VK_MENU 0x12U
#define VK_ESCAPE 0x1BU
#define VK_SPACE 0x20U
#define VK_LEFT 0x25U
#define VK_UP 0x26U
#define VK_RIGHT 0x27U
#define VK_DOWN 0x28U
#define WS_VISIBLE 0x10000000U
#define WS_OVERLAPPEDWINDOW 0x00CF0000U
#define CW_USEDEFAULT ((int)0x80000000)
#define PM_REMOVE 0x0001U
#define SW_SHOW 5
#define BI_RGB 0U
#define DIB_RGB_COLORS 0U
#define SRCCOPY 0x00CC0020U
typedef struct tagRECT { LONG left, top, right, bottom; } RECT;
typedef struct tagPOINT { LONG x, y; } POINT;
typedef struct tagMSG { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; } MSG;
typedef struct tagWNDCLASSA {
  UINT style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra;
  HINSTANCE hInstance; HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground;
  LPCSTR lpszMenuName, lpszClassName;
} WNDCLASSA;
typedef struct tagRGBQUAD { BYTE rgbBlue, rgbGreen, rgbRed, rgbReserved; } RGBQUAD;
typedef struct tagBITMAPINFOHEADER {
  DWORD biSize; LONG biWidth, biHeight; WORD biPlanes, biBitCount;
  DWORD biCompression, biSizeImage; LONG biXPelsPerMeter, biYPelsPerMeter;
  DWORD biClrUsed, biClrImportant;
} BITMAPINFOHEADER;
typedef struct tagBITMAPINFO { BITMAPINFOHEADER bmiHeader; RGBQUAD bmiColors[1]; } BITMAPINFO;
typedef struct _PROCESS_INFORMATION { HANDLE hProcess, hThread; DWORD dwProcessId, dwThreadId; } PROCESS_INFORMATION;
typedef struct _STARTUPINFOA {
  DWORD cb; LPSTR lpReserved, lpDesktop, lpTitle;
  DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
  WORD wShowWindow, cbReserved2; BYTE *lpReserved2;
  HANDLE hStdInput, hStdOutput, hStdError;
} STARTUPINFOA;
HANDLE GetStdHandle(DWORD);
BOOL GetConsoleMode(HANDLE, DWORD *), SetConsoleMode(HANDLE, DWORD), FreeLibrary(HMODULE), CloseHandle(HANDLE),
     CreateProcessA(LPCSTR, LPSTR, LPVOID, LPVOID, BOOL, DWORD, LPVOID, LPCSTR, STARTUPINFOA *, PROCESS_INFORMATION *),
     GetExitCodeProcess(HANDLE, DWORD *), DestroyWindow(HWND), AdjustWindowRect(RECT *, DWORD, BOOL),
     SetWindowTextA(HWND, LPCSTR), ShowWindow(HWND, int), UpdateWindow(HWND),
     PeekMessageA(MSG *, HWND, UINT, UINT, UINT), GetMessageA(MSG *, HWND, UINT, UINT), TranslateMessage(const MSG *);
HMODULE LoadLibraryA(LPCSTR), GetModuleHandleA(LPCSTR);
FARPROC GetProcAddress(HMODULE, LPCSTR);
DWORD GetModuleFileNameA(HMODULE, LPSTR, DWORD), GetLastError(void), WaitForSingleObject(HANDLE, DWORD), GetCurrentProcessId(void);
void Sleep(DWORD), ExitProcess(UINT), PostQuitMessage(int);
ULONGLONG GetTickCount64(void);
ATOM RegisterClassA(const WNDCLASSA *);
HWND CreateWindowExA(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
LRESULT DefWindowProcA(HWND, UINT, WPARAM, LPARAM), DispatchMessageA(const MSG *);
HDC GetDC(HWND);
int ReleaseDC(HWND, HDC),
    StretchDIBits(HDC, int, int, int, int, int, int, int, int, const void *, const BITMAPINFO *, UINT, DWORD);
#endif
