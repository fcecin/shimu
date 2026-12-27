/* ============================================================================
 * base/cc/stage2/s2_pe.c — Direct Windows x86_64 PE32+ (.exe) Emitter
 *
 * Emits a self-contained, non-ASLR PE32+ console executable (base VA
 * 5 GiB = 1<<32 + 0x40000000, Subsystem=3 CUI, NX_COMPAT without DYNAMIC_BASE) with 3
 * sections (.text, .rdata, .data) and a multi-DLL Import Directory Table,
 * Import Lookup Tables (ILT), contiguous Import Address Tables (IAT), and
 * automatic Win32/CRT DLL symbol routing — zero MSVC / MinGW / link.exe!
 * ============================================================================ */

#include "s2.h"

/* ---- Alignment & String Helpers ------------------------------------------ */

static s2_u64 pe_align(s2_u64 x, s2_u64 a) {
  return (x + a - (s2_u64)1) & ~(a - (s2_u64)1);
}

static int pe_tolower_ascii(int c) {
  if (c >= 'A' && c <= 'Z') return c + ('a' - 'A');
  return c;
}

static int pe_strieq(const char *a, const char *b) {
  while (*a && *b) {
    if (pe_tolower_ascii((unsigned char)*a) != pe_tolower_ascii((unsigned char)*b)) {
      return 0;
    }
    a++;
    b++;
  }
  return (*a == '\0' && *b == '\0');
}

static int pe_sym_in_list(const char *sym, const char * const *list) {
  long i;
  for (i = 0; list[i] != NULL; i++) {
    if (strcmp(sym, list[i]) == 0) return 1;
  }
  return 0;
}

/* ---- Automatic Windows DLL Routing Table --------------------------------- */

static const char * const PE_KERNEL32_SYMS[] = {
  "ExitProcess",
  "GetStdHandle",
  "SetConsoleMode",
  "GetConsoleMode",
  "WriteFile",
  "ReadFile",
  "CreateFileA",
  "CloseHandle",
  "VirtualAlloc",
  "VirtualFree",
  "GetCommandLineA",
  "LoadLibraryA",
  "GetProcAddress",
  "FreeLibrary",
  "Sleep",
  "GetTickCount",
  "GetTickCount64",
  "GetCurrentProcessId",
  "GetCurrentDirectoryA",
  "SetCurrentDirectoryA",
  "CreateDirectoryA",
  "RemoveDirectoryA",
  "DeleteFileA",
  "MoveFileExA",
  "GetFileAttributesA",
  "GetFileAttributesExA",
  "FindFirstFileA",
  "FindNextFileA",
  "FindClose",
  "CreateProcessA",
  "WaitForSingleObject",
  "GetExitCodeProcess",
  "TerminateProcess",
  "CreatePipe",
  "SetHandleInformation",
  "GetEnvironmentVariableA",
  "SetEnvironmentVariableA",
  "GetTempPathA",
  "GetFullPathNameA",
  "GetSystemInfo",
  "GetModuleHandleA",
  "GetLastError",
  "FormatMessageA",
  "QueryPerformanceCounter",
  "QueryPerformanceFrequency",
  "GetSystemTimeAsFileTime",
  "SetFilePointerEx",
  "GetFileSizeEx",
  "FlushFileBuffers",
  "DuplicateHandle",
  "PeekNamedPipe",
  "GetDiskFreeSpaceExA",
  "GetComputerNameA",
  /* Common additional KERNEL32 APIs with zero CRT overlap */
  "GetModuleFileNameA",
  "GetCurrentProcess",
  "GetCurrentThread",
  "GetCurrentThreadId",
  "SetLastError",
  "GetConsoleScreenBufferInfo",
  "SetConsoleOutputCP",
  "SetConsoleCP",
  "GlobalAlloc",
  "GlobalFree",
  "GlobalLock",
  "GlobalUnlock",
  "LocalFree",
  "GetProcessHeap",
  "HeapAlloc",
  "HeapFree",
  "HeapReAlloc",
  "CreateThread",
  "InitializeCriticalSection",
  "EnterCriticalSection",
  "LeaveCriticalSection",
  "DeleteCriticalSection",
  "MultiByteToWideChar",
  "WideCharToMultiByte",
  NULL
};

static const char * const PE_USER32_SYMS[] = {
  "RegisterClassA",
  "RegisterClassExA",
  "CreateWindowExA",
  "DefWindowProcA",
  "DestroyWindow",
  "ShowWindow",
  "UpdateWindow",
  "AdjustWindowRect",
  "GetDC",
  "ReleaseDC",
  "SetWindowTextA",
  "PeekMessageA",
  "GetMessageA",
  "TranslateMessage",
  "DispatchMessageA",
  "PostQuitMessage",
  "InvalidateRect",
  "GetClientRect",
  "GetWindowRect",
  "GetCursorPos",
  "ScreenToClient",
  "SetCursor",
  "LoadCursorA",
  "GetAsyncKeyState",
  "OpenClipboard",
  "CloseClipboard",
  "EmptyClipboard",
  "GetClipboardData",
  "SetClipboardData",
  "MessageBoxA",
  "SetWindowLongPtrA",
  "GetWindowLongPtrA",
  NULL
};

static const char * const PE_GDI32_SYMS[] = {
  "StretchDIBits",
  "SetDIBitsToDevice",
  "CreateDIBSection",
  "CreateCompatibleDC",
  "DeleteDC",
  "SelectObject",
  "BitBlt",
  "DeleteObject",
  "GetStockObject",
  NULL
};

static const char * const PE_WS2_32_SYMS[] = {
  "WSAStartup",
  "WSACleanup",
  "WSAGetLastError",
  "socket",
  "closesocket",
  "bind",
  "listen",
  "accept",
  "connect",
  "send",
  "recv",
  "sendto",
  "recvfrom",
  "setsockopt",
  "getsockopt",
  "getsockname",
  "getpeername",
  "shutdown",
  "ioctlsocket",
  "select",
  "WSAPoll",
  "getaddrinfo",
  "freeaddrinfo",
  "inet_ntop",
  "inet_pton",
  "htons",
  "ntohs",
  "htonl",
  "ntohl",
  "gethostname",
  NULL
};

static const char * const PE_ADVAPI32_SYMS[] = {
  "GetUserNameA",
  "CryptAcquireContextA",
  "CryptGenRandom",
  "CryptReleaseContext",
  NULL
};

static const char *pe_pick_dll(const char *sym) {
  if (!sym) return "msvcrt.dll";
  if (pe_sym_in_list(sym, PE_KERNEL32_SYMS)) return "KERNEL32.dll";
  if (pe_sym_in_list(sym, PE_USER32_SYMS))   return "USER32.dll";
  if (pe_sym_in_list(sym, PE_GDI32_SYMS))    return "GDI32.dll";
  if (pe_sym_in_list(sym, PE_WS2_32_SYMS))   return "WS2_32.dll";
  if (pe_sym_in_list(sym, PE_ADVAPI32_SYMS)) return "ADVAPI32.dll";
  return "msvcrt.dll";
}

/* ---- Per-DLL Import Grouping --------------------------------------------- */

typedef struct PeDll {
  const char *name;
  long       *imps;
  long        count;
  long        cap;
  s2_u64      iat_off;
  s2_u64      ilt_off;
  s2_u64      name_off;
} PeDll;

static void pe_dll_add_imp(PeDll *d, long imp_idx) {
  if (d->count >= d->cap) {
    d->cap = d->cap ? (d->cap * 2L) : 16L;
    d->imps = (long *)s2_realloc(d->imps, d->cap * (long)sizeof(long));
  }
  d->imps[d->count++] = imp_idx;
}

/* ---- Relocation Patching ------------------------------------------------- */

static void pe_apply_relocs(s2_u64 text_va, s2_u64 ro_va,
                            s2_u64 data_va, s2_u64 bss_va,
                            const s2_u64 *imp_iat_va) {
  long i;
  for (i = 0; i < G_NRELS; i++) {
    S2Reloc *r = &G_RELS[i];
    s2_u64 target = 0;
    S2Buf *dst;
    s2_u64 loc_va;

    if (r->tsec == RT_DATA) {
      target = data_va + (s2_u64)r->addend;
    } else if (r->tsec == RT_RODATA) {
      target = ro_va + (s2_u64)r->addend;
    } else if (r->tsec == RT_BSS) {
      target = bss_va + (s2_u64)r->addend;
    } else if (r->tsec == RT_TEXT) {
      target = text_va + (s2_u64)r->addend;
    } else if (r->tsec == RT_GOT) {
      if (r->sym_id < 0 || r->sym_id >= G_NIMPS || !imp_iat_va) {
        s2_die("pe64: invalid import index in RT_GOT relocation");
      }
      target = imp_iat_va[r->sym_id] + (s2_u64)r->addend;
    } else if (r->tsec == RT_GLOB) {
      S2Global *g;
      if (r->sym_id < 0 || r->sym_id >= G_NGLOBS) {
        s2_die("pe64: invalid global index in RT_GLOB relocation");
      }
      g = &G_GLOBS[r->sym_id];
      if (!g->is_defined) {
        if (g->imp_idx < 0 || g->imp_idx >= G_NIMPS) {
          s2_die2("undefined symbol: ", g->name);
        }
        if (g->is_func) {
          if (G_IMPS[g->imp_idx].thunk_off < 0) {
            s2_die2("pe64: missing import thunk: ", g->name);
          }
          target = text_va + (s2_u64)G_IMPS[g->imp_idx].thunk_off;
        } else {
          if (!imp_iat_va) s2_die2("pe64: missing IAT slot: ", g->name);
          target = imp_iat_va[g->imp_idx];
        }
      } else if (g->is_func) {
        long foff = (g->fn_idx >= 0 && g->fn_idx < G_NFUNCS)
                      ? G_FUNCS[g->fn_idx].text_off
                      : g->off;
        target = text_va + (s2_u64)foff;
      } else if (g->is_bss) {
        target = bss_va + (s2_u64)g->off;
      } else {
        target = data_va + (s2_u64)g->off;
      }
      target += (s2_u64)r->addend;
    } else {
      s2_die("pe64: unknown relocation target section");
    }

    dst = (r->sec == RSEC_TEXT) ? &G_TEXT : &G_DATA;
    loc_va = ((r->sec == RSEC_TEXT) ? text_va : data_va) + (s2_u64)r->off;

    if (r->kind == RK_ABS64) {
      patch_u64(dst, r->off, target);
    } else if (r->kind == RK_REL32 || r->kind == RK_RIP32) {
      patch_u32(dst, r->off, (unsigned long)(target - (loc_va + (s2_u64)4)));
    } else {
      s2_die("pe64: unsupported relocation kind for x86_64 PE32+");
    }
  }
}

/* ---- PE Header Helpers --------------------------------------------------- */

static void pe_put_name8(S2Buf *b, const char *name) {
  long n = (long)strlen(name);
  if (n > 8L) n = 8L;
  buf_n(b, name, n);
  if (n < 8L) buf_zero(b, 8L - n);
}

static void pe_put_shdr(S2Buf *b, const char *name,
                        s2_u64 vsz, s2_u64 rva,
                        s2_u64 raw_sz, s2_u64 raw_off,
                        unsigned long chars) {
  pe_put_name8(b, name);
  buf_u32(b, (unsigned long)vsz);
  buf_u32(b, (unsigned long)rva);
  buf_u32(b, (unsigned long)raw_sz);
  buf_u32(b, (unsigned long)raw_off);
  buf_u32(b, 0UL); /* PointerToRelocations */
  buf_u32(b, 0UL); /* PointerToLinenumbers */
  buf_u16(b, 0UL); /* NumberOfRelocations */
  buf_u16(b, 0UL); /* NumberOfLinenumbers */
  buf_u32(b, chars);
}

/* ---- Main PE32+ Emitter -------------------------------------------------- */

void write_pe64(const char *out_path) {
  s2_u64 base_va = S2_U64_C(1UL, 0x40000000UL);
  s2_u64 sec_align = 4096UL;
  s2_u64 file_align = 512UL;
  s2_u64 size_of_headers = 512UL;

  s2_u64 text_rva = 0x1000UL;
  s2_u64 text_vsz;
  s2_u64 text_raw_sz;
  s2_u64 rdata_rva;
  s2_u64 rdata_vsz;
  s2_u64 rdata_raw_sz;
  s2_u64 data_rva;
  s2_u64 data_len;
  s2_u64 bss_len;
  s2_u64 data_vsz;
  s2_u64 data_raw_sz;
  s2_u64 size_of_image;

  s2_u64 text_raw_off;
  s2_u64 rdata_raw_off;
  s2_u64 data_raw_off;

  s2_u64 text_va;
  s2_u64 ro_va;
  s2_u64 data_va;
  s2_u64 bss_va;

  PeDll *dlls = NULL;
  long ndlls = 0;
  s2_u64 *imp_iat_va = NULL;
  s2_u64 *imp_hn_rva = NULL;

  s2_u64 iat_start_rva = 0;
  s2_u64 iat_total_size = 0;
  s2_u64 idt_off = 0;
  s2_u64 idt_rva = 0;
  s2_u64 idt_size = 0;
  s2_u64 ro_off_in_rdata = 0;

  S2Buf rdata;
  S2Buf pe;
  long i, d, k;
  int dd;

  /* 1. Compute .text geometry */
  text_vsz = (G_TEXT.len > 0) ? (s2_u64)G_TEXT.len : (s2_u64)1;
  text_raw_sz = pe_align(text_vsz, file_align);
  rdata_rva = pe_align(text_rva + text_vsz, sec_align);
  text_va = base_va + text_rva;

  /* 2. Group external imports by target Windows DLL */
  if (G_NIMPS > 0) {
    dlls = (PeDll *)s2_alloc(G_NIMPS * (long)sizeof(PeDll));
    imp_iat_va = (s2_u64 *)s2_alloc(G_NIMPS * (long)sizeof(s2_u64));
    imp_hn_rva = (s2_u64 *)s2_alloc(G_NIMPS * (long)sizeof(s2_u64));

    for (i = 0; i < G_NIMPS; i++) {
      const char *dname = NULL;
      long gid = G_IMPS[i].gid;
      long found = -1;

      if (gid >= 0 && gid < G_NGLOBS && G_GLOBS[gid].dll_hint && G_GLOBS[gid].dll_hint[0]) {
        dname = G_GLOBS[gid].dll_hint;
      } else if (G_IMPS[i].dll && G_IMPS[i].dll[0]) {
        dname = G_IMPS[i].dll;
      } else {
        dname = pe_pick_dll(G_IMPS[i].name);
      }
      G_IMPS[i].dll = s2_strdup(dname);

      for (d = 0; d < ndlls; d++) {
        if (pe_strieq(dlls[d].name, dname)) {
          found = d;
          break;
        }
      }
      if (found < 0) {
        found = ndlls++;
        dlls[found].name = G_IMPS[i].dll;
        dlls[found].imps = NULL;
        dlls[found].count = 0;
        dlls[found].cap = 0;
      }
      pe_dll_add_imp(&dlls[found], i);
      G_IMPS[i].dll_idx = (int)found;
      G_IMPS[i].ord_in_dll = (int)(dlls[found].count - 1L);
    }
  }

  /* 3. Pass 1: lay out .rdata (IATs + IDT + ILTs + DLL names + Hint/Names + .rodata) */
  if (G_NIMPS > 0) {
    s2_u64 cur = 0;

    /* Contiguous IATs for all DLLs at start of .rdata (covered by DataDirectory[12]) */
    iat_start_rva = rdata_rva + cur;
    for (d = 0; d < ndlls; d++) {
      dlls[d].iat_off = cur;
      for (k = 0; k < dlls[d].count; k++) {
        long imp_i = dlls[d].imps[k];
        imp_iat_va[imp_i] = base_va + rdata_rva + cur;
        cur += (s2_u64)8;
      }
      cur += (s2_u64)8; /* Null terminator QWORD for DLL d's IAT */
    }
    iat_total_size = cur;

    /* Import Directory Table (one 20-byte descriptor per DLL + 20-byte null terminator) */
    cur = pe_align(cur, (s2_u64)4);
    idt_off = cur;
    idt_rva = rdata_rva + idt_off;
    idt_size = (s2_u64)(ndlls + 1L) * (s2_u64)20;
    cur += idt_size;

    /* Import Lookup Tables (8-byte aligned, exact mirror of IATs) */
    cur = pe_align(cur, (s2_u64)8);
    for (d = 0; d < ndlls; d++) {
      dlls[d].ilt_off = cur;
      cur += (s2_u64)(dlls[d].count + 1L) * (s2_u64)8;
    }

    /* DLL ASCII name strings */
    for (d = 0; d < ndlls; d++) {
      dlls[d].name_off = cur;
      cur += (s2_u64)strlen(dlls[d].name) + (s2_u64)1;
    }

    /* 2-byte aligned Hint/Name entries (uint16 Hint=0 + ASCII name + NUL + optional pad) */
    for (d = 0; d < ndlls; d++) {
      for (k = 0; k < dlls[d].count; k++) {
        long imp_i = dlls[d].imps[k];
        cur = pe_align(cur, (s2_u64)2);
        imp_hn_rva[imp_i] = rdata_rva + cur;
        cur += (s2_u64)2 + (s2_u64)strlen(G_IMPS[imp_i].name) + (s2_u64)1;
        cur = pe_align(cur, (s2_u64)2);
      }
    }

    cur = pe_align(cur, (s2_u64)16);
    ro_off_in_rdata = cur;
  } else {
    iat_start_rva = 0;
    iat_total_size = 0;
    idt_rva = 0;
    idt_size = 0;
    ro_off_in_rdata = 0;
  }

  /* 4. Pass 2: emit .rdata bytes */
  buf_init(&rdata);
  if (G_NIMPS > 0) {
    /* IATs */
    for (d = 0; d < ndlls; d++) {
      for (k = 0; k < dlls[d].count; k++) {
        buf_u64(&rdata, imp_hn_rva[dlls[d].imps[k]]);
      }
      buf_u64(&rdata, (s2_u64)0);
    }

    /* Import Directory Table */
    buf_align(&rdata, 4L);
    for (d = 0; d < ndlls; d++) {
      buf_u32(&rdata, (unsigned long)(rdata_rva + dlls[d].ilt_off));  /* OriginalFirstThunk (ILT) */
      buf_u32(&rdata, 0UL);                                           /* TimeDateStamp */
      buf_u32(&rdata, 0UL);                                           /* ForwarderChain */
      buf_u32(&rdata, (unsigned long)(rdata_rva + dlls[d].name_off)); /* Name RVA */
      buf_u32(&rdata, (unsigned long)(rdata_rva + dlls[d].iat_off));  /* FirstThunk (IAT) */
    }
    buf_zero(&rdata, 20L); /* Null terminator IMAGE_IMPORT_DESCRIPTOR */

    /* ILTs */
    buf_align(&rdata, 8L);
    for (d = 0; d < ndlls; d++) {
      for (k = 0; k < dlls[d].count; k++) {
        buf_u64(&rdata, imp_hn_rva[dlls[d].imps[k]]);
      }
      buf_u64(&rdata, (s2_u64)0);
    }

    /* DLL ASCII names */
    for (d = 0; d < ndlls; d++) {
      buf_s(&rdata, dlls[d].name);
      buf_b(&rdata, 0);
    }

    /* Hint/Name entries */
    for (d = 0; d < ndlls; d++) {
      for (k = 0; k < dlls[d].count; k++) {
        long imp_i = dlls[d].imps[k];
        buf_align(&rdata, 2L);
        buf_u16(&rdata, 0UL); /* Hint = 0 */
        buf_s(&rdata, G_IMPS[imp_i].name);
        buf_b(&rdata, 0);
        buf_align(&rdata, 2L);
      }
    }

    buf_align(&rdata, 16L);
    if ((s2_u64)rdata.len != ro_off_in_rdata) {
      s2_die("pe64: internal .rdata layout mismatch");
    }
  }

  /* Append .rodata (string literals & constants) */
  if (G_RODATA.len > 0) {
    buf_n(&rdata, G_RODATA.d, G_RODATA.len);
  }

  /* 5. Compute .rdata, .data/.bss, and overall image geometry */
  rdata_vsz = (rdata.len > 0) ? (s2_u64)rdata.len : (s2_u64)8;
  rdata_raw_sz = pe_align(rdata_vsz, file_align);
  ro_va = base_va + rdata_rva + ro_off_in_rdata;

  /* Keep .bss 16-byte aligned after initialized .data */
  buf_align(&G_DATA, 16L);
  data_len = (s2_u64)G_DATA.len;
  bss_len = (G_BSS_LEN > 0) ? (s2_u64)G_BSS_LEN : (s2_u64)0;

  data_rva = pe_align(rdata_rva + rdata_vsz, sec_align);
  data_vsz = data_len + bss_len;
  if (data_vsz < (s2_u64)8) data_vsz = 8;
  data_raw_sz = pe_align((data_len > 0) ? data_len : (s2_u64)8, file_align);

  data_va = base_va + data_rva;
  bss_va = data_va + data_len;

  size_of_image = pe_align(data_rva + data_vsz, sec_align);

  text_raw_off = size_of_headers;
  rdata_raw_off = text_raw_off + text_raw_sz;
  data_raw_off = rdata_raw_off + rdata_raw_sz;

  /* 6. Apply all relocations to G_TEXT and G_DATA */
  pe_apply_relocs(text_va, ro_va, data_va, bss_va, imp_iat_va);

  /* 7. Emit PE32+ headers and 3 sections */
  buf_init(&pe);

  /* 64-byte DOS Header */
  buf_b(&pe, 'M');
  buf_b(&pe, 'Z');
  buf_zero(&pe, 58L);
  buf_u32(&pe, 64UL); /* e_lfanew */

  /* PE\0\0 Signature (4 bytes) */
  buf_b(&pe, 'P');
  buf_b(&pe, 'E');
  buf_b(&pe, 0);
  buf_b(&pe, 0);

  /* COFF File Header (20 bytes) */
  buf_u16(&pe, 0x8664UL); /* Machine: AMD64 */
  buf_u16(&pe, 3UL);      /* NumberOfSections: .text, .rdata, .data */
  buf_u32(&pe, 0UL);      /* TimeDateStamp */
  buf_u32(&pe, 0UL);      /* PointerToSymbolTable */
  buf_u32(&pe, 0UL);      /* NumberOfSymbols */
  buf_u16(&pe, 240UL);    /* SizeOfOptionalHeader (PE32+) */
  buf_u16(&pe, 0x0023UL); /* RELOCS_STRIPPED | EXECUTABLE_IMAGE | LARGE_ADDRESS_AWARE */

  /* Optional Header PE32+ (240 bytes) */
  buf_u16(&pe, 0x020BUL);                                    /* Magic: PE32+ */
  buf_b(&pe, 1);                                             /* MajorLinkerVersion */
  buf_b(&pe, 0);                                             /* MinorLinkerVersion */
  buf_u32(&pe, (unsigned long)text_raw_sz);                  /* SizeOfCode */
  buf_u32(&pe, (unsigned long)(rdata_raw_sz + data_raw_sz)); /* SizeOfInitializedData */
  buf_u32(&pe, (unsigned long)bss_len);                      /* SizeOfUninitializedData */
  buf_u32(&pe, (unsigned long)(text_rva + (s2_u64)G_ENTRY_OFF)); /* AddressOfEntryPoint */
  buf_u32(&pe, (unsigned long)text_rva);                     /* BaseOfCode */
  buf_u64(&pe, base_va);                                     /* ImageBase = 5 GiB (1<<32 + 0x40000000) */
  buf_u32(&pe, (unsigned long)sec_align);                    /* SectionAlignment = 4096 */
  buf_u32(&pe, (unsigned long)file_align);                   /* FileAlignment = 512 */
  buf_u16(&pe, 6UL);                                         /* MajorOperatingSystemVersion */
  buf_u16(&pe, 0UL);                                         /* MinorOperatingSystemVersion */
  buf_u16(&pe, 0UL);                                         /* MajorImageVersion */
  buf_u16(&pe, 0UL);                                         /* MinorImageVersion */
  buf_u16(&pe, 6UL);                                         /* MajorSubsystemVersion */
  buf_u16(&pe, 0UL);                                         /* MinorSubsystemVersion */
  buf_u32(&pe, 0UL);                                         /* Win32VersionValue */
  buf_u32(&pe, (unsigned long)size_of_image);                /* SizeOfImage */
  buf_u32(&pe, (unsigned long)size_of_headers);              /* SizeOfHeaders = 512 */
  buf_u32(&pe, 0UL);                                         /* CheckSum */
  buf_u16(&pe, 3UL);                                         /* Subsystem: WINDOWS_CUI (console) */
  buf_u16(&pe, 0x0100UL);                                    /* DllCharacteristics: NX_COMPAT (non-ASLR) */
  buf_u64(&pe, (s2_u64)8388608UL);                           /* SizeOfStackReserve: 8 MiB */
  buf_u64(&pe, (s2_u64)262144UL);                            /* SizeOfStackCommit: 256 KiB */
  buf_u64(&pe, (s2_u64)1048576UL);                           /* SizeOfHeapReserve: 1 MiB */
  buf_u64(&pe, (s2_u64)4096UL);                              /* SizeOfHeapCommit: 4 KiB */
  buf_u32(&pe, 0UL);                                         /* LoaderFlags */
  buf_u32(&pe, 16UL);                                        /* NumberOfRvaAndSizes */

  /* 16 Data Directories (128 bytes) */
  for (dd = 0; dd < 16; dd++) {
    if (dd == 1) {
      buf_u32(&pe, (unsigned long)idt_rva);
      buf_u32(&pe, (unsigned long)idt_size);
    } else if (dd == 12) {
      buf_u32(&pe, (unsigned long)iat_start_rva);
      buf_u32(&pe, (unsigned long)iat_total_size);
    } else {
      buf_u32(&pe, 0UL);
      buf_u32(&pe, 0UL);
    }
  }

  /* 3 Section Headers (120 bytes total; headers end at offset 448 <= 512) */
  pe_put_shdr(&pe, ".text",  text_vsz,  text_rva,  text_raw_sz,  text_raw_off,  0x60000020UL);
  pe_put_shdr(&pe, ".rdata", rdata_vsz, rdata_rva, rdata_raw_sz, rdata_raw_off, 0x40000040UL);
  pe_put_shdr(&pe, ".data",  data_vsz,  data_rva,  data_raw_sz,  data_raw_off,  0xC0000040UL);

  /* Pad headers to SizeOfHeaders (512) */
  if ((s2_u64)pe.len > text_raw_off) {
    s2_die("pe64: PE headers exceeded SizeOfHeaders");
  }
  buf_zero(&pe, (long)text_raw_off - pe.len);

  /* Section 1: .text */
  if (G_TEXT.len > 0) buf_n(&pe, G_TEXT.d, G_TEXT.len);
  buf_zero(&pe, (long)rdata_raw_off - pe.len);

  /* Section 2: .rdata */
  if (rdata.len > 0) buf_n(&pe, rdata.d, rdata.len);
  buf_zero(&pe, (long)data_raw_off - pe.len);

  /* Section 3: .data (raw bytes only; .bss is zero-filled by loader) */
  if (G_DATA.len > 0) buf_n(&pe, G_DATA.d, G_DATA.len);
  buf_zero(&pe, (long)(data_raw_off + data_raw_sz) - pe.len);

  s2_write_file(out_path, pe.d, pe.len, 1);

  /* Clean up temporary allocations */
  if (pe.d) s2_free(pe.d);
  if (rdata.d) s2_free(rdata.d);
  if (imp_hn_rva) s2_free(imp_hn_rva);
  if (imp_iat_va) s2_free(imp_iat_va);
  if (dlls) {
    for (d = 0; d < ndlls; d++) {
      if (dlls[d].imps) s2_free(dlls[d].imps);
    }
    s2_free(dlls);
  }
}
