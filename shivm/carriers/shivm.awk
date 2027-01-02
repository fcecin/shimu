#!/usr/bin/awk -f
# carriers/shivm.awk — Strict POSIX awk carrier for shivm/0 (mawk / gawk / busybox awk)
# Killer noexec / no-chmod+x / read-only-disk fallback: ~30-100x faster than dash!

function trap(msg) {
  print "shivm.awk: " msg > "/dev/stderr"
  exit 2
}

function u32(x) {
  x = x % 4294967296
  if (x < 0) x += 4294967296
  return x
}

function wrap32(x) {
  x = x % 4294967296
  if (x < 0) x += 4294967296
  if (x >= 2147483648) x -= 4294967296
  return x
}

function mul32(a, b,   ua, ub, al, ah, bl, bh, lo, mid) {
  ua = u32(a); ub = u32(b)
  al = ua % 65536; ah = int(ua / 65536)
  bl = ub % 65536; bh = int(ub / 65536)
  lo = al * bl
  mid = (ah * bl + al * bh) % 65536
  return wrap32(lo + mid * 65536)
}

function bitop(op, a, b,   ua, ub, res, mult, i, na, nb) {
  ua = u32(a); ub = u32(b)
  res = 0; mult = 1
  for (i = 0; i < 8; i++) {
    na = ua % 16; ua = int(ua / 16)
    nb = ub % 16; ub = int(ub / 16)
    if (op == 13) res += N_AND[na, nb] * mult
    else if (op == 14) res += N_OR[na, nb] * mult
    else res += N_XOR[na, nb] * mult
    mult *= 16
  }
  return wrap32(res)
}

function sh_quote(s,   r) {
  r = s
  gsub(/'/, "'\\''", r)
  return "'" r "'"
}

function read_path(pp, pn,   i, b, s) {
  if (pp < 0 || pn <= 0 || pn >= 1024 || pp > MEM_SIZE - pn) return ""
  s = ""
  for (i = 0; i < pn; i++) {
    b = MEM[pp + i] + 0
    if (b == 0) return ""
    s = s CHR[b]
  }
  if (substr(s, 1, 6) == "/inet/") return ""
  return s
}

function parse_len_tok(tok,   i, len, acc, d) {
  if (tok !~ /^[0-9]+$/) trap("bad code length: " tok)
  acc = 0; len = length(tok)
  for (i = 1; i <= len; i++) {
    d = substr(tok, i, 1) + 0
    acc = acc * 10 + d
    if (acc > CODE_MAX) trap("code length OOB")
  }
  return acc
}

function parse_i32_tok(tok,   neg, i, len, acc, d) {
  if (tok !~ /^-?[0-9]+$/) trap("malformed int: " tok)
  neg = 0; i = 1; len = length(tok); acc = 0
  if (substr(tok, 1, 1) == "-") { neg = 1; i = 2 }
  for (; i <= len; i++) {
    d = substr(tok, i, 1) + 0
    acc = (acc * 10 + d) % 4294967296
  }
  if (neg) acc = (4294967296 - acc) % 4294967296
  if (acc >= 2147483648) acc -= 4294967296
  return acc
}

function load_svm(path,   line, n, i, tok, got_hdr, ci, rc) {
  got_hdr = 0; ci = 0; CODE_LEN = 0
  while ((rc = (getline line < path)) > 0) {
    sub(/#.*$/, "", line)
    n = split(line, toks, /[ \t\r\n]+/)
    for (i = 1; i <= n; i++) {
      tok = toks[i]
      if (tok == "") continue
      if (got_hdr == 0) {
        if (tok != "SHIV0") trap("bad magic: " tok)
        got_hdr = 1
      } else if (got_hdr == 1) {
        CODE_LEN = parse_len_tok(tok)
        got_hdr = 2
      } else {
        if (ci >= CODE_LEN) trap("trailing garbage in image")
        CODE[ci] = parse_i32_tok(tok)
        ci++
      }
    }
  }
  close(path)
  if (rc < 0) trap("cannot open " path)
  if (got_hdr < 2 || ci != CODE_LEN) trap("truncated image")
}

BEGIN {
  MEM_SIZE = 16777216
  MEM_MAX = 2147418112
  STACK_MAX = 4096
  CODE_MAX = 4194304
  NO_FS = 0; RO_FS = 0; MAX_STEPS = 0

  # Precompute powers of 2, byte<->char tables, and 16x16 nibble bitop tables
  p = 1
  for (i = 0; i <= 32; i++) { POW2[i] = p; p *= 2 }
  for (i = 0; i < 256; i++) {
    c = sprintf("%c", i)
    CHR[i] = c
    if (i > 0) ORD[c] = i
  }
  for (i = 0; i < 16; i++) {
    for (j = 0; j < 16; j++) {
      a0 = i; b0 = j; ra = 0; ro = 0; rx = 0; bm = 1
      for (k = 0; k < 4; k++) {
        ba = a0 % 2; a0 = int(a0 / 2)
        bb = b0 % 2; b0 = int(b0 / 2)
        if (ba && bb) ra += bm
        if (ba || bb) ro += bm
        if (ba != bb) rx += bm
        bm *= 2
      }
      N_AND[i, j] = ra; N_OR[i, j] = ro; N_XOR[i, j] = rx
    }
  }

  # Parse CLI flags from ARGV[1..ARGC-1]
  argi = 1
  while (argi < ARGC && substr(ARGV[argi], 1, 2) == "--") {
    a = ARGV[argi]
    if (a == "--no-fs") { NO_FS = 1; argi++ }
    else if (a == "--ro-fs") { RO_FS = 1; argi++ }
    else if (a == "--max-steps" && argi + 1 < ARGC) {
      if (ARGV[argi + 1] !~ /^[0-9]+$/) trap("bad --max-steps")
      MAX_STEPS = ARGV[argi + 1] + 0; argi += 2
    } else if (a == "--") { argi++; break }
    else trap("unknown option " a)
  }
  if (argi >= ARGC) trap("usage: shivm.awk [--no-fs] [--ro-fs] [--max-steps N] <program.svm> [args...]")

  PROG = ARGV[argi]
  PROG_ARGC = ARGC - (argi + 1)
  for (i = 0; i < PROG_ARGC; i++) PROG_ARGV[i] = ARGV[argi + 1 + i]
  ARGC = 1 # prevent awk from opening program args as input files

  load_svm(PROG)

  STDIN_LOADED = 0; STDIN_POS = 0; STDIN_LEN = 0
  pc = 0; sp = 0; rp = 0; steps = 0

  while (1) {
    if (MAX_STEPS > 0) {
      steps++
      if (steps > MAX_STEPS) trap("step limit exceeded")
    }
    if (pc < 0 || pc >= CODE_LEN) trap("PC out of bounds: " pc)
    op = CODE[pc]; pc++

    if (op == 0) { # HALT
      if (sp < 1) trap("stack underflow")
      exit (u32(S[sp - 1]) % 256)
    } else if (op == 1) { # PUSH
      if (pc >= CODE_LEN || sp >= STACK_MAX) trap("push trap")
      S[sp] = CODE[pc]; pc++; sp++
    } else if (op == 2) { # DUP
      if (sp < 1 || sp >= STACK_MAX) trap("dup trap")
      S[sp] = S[sp - 1]; sp++
    } else if (op == 3) { # DROP
      if (sp < 1) trap("stack underflow")
      sp--
    } else if (op == 4) { # SWAP
      if (sp < 2) trap("stack underflow")
      t = S[sp - 1]; S[sp - 1] = S[sp - 2]; S[sp - 2] = t
    } else if (op == 5) { # OVER
      if (sp < 2 || sp >= STACK_MAX) trap("over trap")
      S[sp] = S[sp - 2]; sp++
    } else if (op == 6) { # ADD
      if (sp < 2) trap("stack underflow")
      b = S[--sp]; S[sp - 1] = wrap32(S[sp - 1] + b)
    } else if (op == 7) { # SUB
      if (sp < 2) trap("stack underflow")
      b = S[--sp]; S[sp - 1] = wrap32(S[sp - 1] - b)
    } else if (op == 8) { # MUL
      if (sp < 2) trap("stack underflow")
      b = S[--sp]; S[sp - 1] = mul32(S[sp - 1], b)
    } else if (op == 9) { # DIV
      if (sp < 2) trap("stack underflow")
      b = S[--sp]; a = S[sp - 1]
      if (b == 0) trap("division by zero")
      if (a == -2147483648 && b == -1) S[sp - 1] = -2147483648
      else S[sp - 1] = int(a / b)
    } else if (op == 10) { # MOD
      if (sp < 2) trap("stack underflow")
      b = S[--sp]; a = S[sp - 1]
      if (b == 0) trap("modulo by zero")
      if (a == -2147483648 && b == -1) S[sp - 1] = 0
      else S[sp - 1] = a - int(a / b) * b
    } else if (op == 11) { # LT
      if (sp < 2) trap("stack underflow")
      b = S[--sp]; S[sp - 1] = (S[sp - 1] < b) ? 1 : 0
    } else if (op == 12) { # EQ
      if (sp < 2) trap("stack underflow")
      b = S[--sp]; S[sp - 1] = (S[sp - 1] == b) ? 1 : 0
    } else if (op == 13 || op == 14 || op == 15) { # BAND / BOR / BXOR
      if (sp < 2) trap("stack underflow")
      b = S[--sp]; S[sp - 1] = bitop(op, S[sp - 1], b)
    } else if (op == 16) { # SHL
      if (sp < 2) trap("stack underflow")
      b = S[--sp]; sh = u32(b) % 32
      S[sp - 1] = wrap32(u32(S[sp - 1]) * POW2[sh])
    } else if (op == 17) { # SHR (logical)
      if (sp < 2) trap("stack underflow")
      b = S[--sp]; sh = u32(b) % 32
      S[sp - 1] = wrap32(int(u32(S[sp - 1]) / POW2[sh]))
    } else if (op == 18) { # LD8
      if (sp < 1) trap("stack underflow")
      a = S[sp - 1]
      if (a < 0 || a >= MEM_SIZE) trap("LD8 OOB")
      S[sp - 1] = MEM[a] + 0
    } else if (op == 19) { # ST8
      if (sp < 2) trap("stack underflow")
      v = S[--sp]; a = S[--sp]
      if (a < 0 || a >= MEM_SIZE) trap("ST8 OOB")
      MEM[a] = u32(v) % 256
    } else if (op == 20) { # LD32
      if (sp < 1) trap("stack underflow")
      a = S[sp - 1]
      if (a < 0 || a > MEM_SIZE - 4) trap("LD32 OOB")
      w = (MEM[a] + 0) + (MEM[a+1] + 0) * 256 + (MEM[a+2] + 0) * 65536 + (MEM[a+3] + 0) * 16777216
      S[sp - 1] = wrap32(w)
    } else if (op == 21) { # ST32
      if (sp < 2) trap("stack underflow")
      v = u32(S[--sp]); a = S[--sp]
      if (a < 0 || a > MEM_SIZE - 4) trap("ST32 OOB")
      MEM[a]   = v % 256; v = int(v / 256)
      MEM[a+1] = v % 256; v = int(v / 256)
      MEM[a+2] = v % 256; v = int(v / 256)
      MEM[a+3] = v % 256
    } else if (op == 22) { # JMP
      if (pc >= CODE_LEN) trap("JMP OOB")
      pc = CODE[pc]
    } else if (op == 23) { # JZ
      if (pc >= CODE_LEN || sp < 1) trap("JZ trap")
      t = CODE[pc]; pc++
      if (S[--sp] == 0) pc = t
    } else if (op == 24) { # CALL
      if (pc >= CODE_LEN || rp >= STACK_MAX) trap("CALL trap")
      t = CODE[pc]; pc++
      R[rp] = pc; rp++; pc = t
    } else if (op == 25) { # RET
      if (rp < 1) trap("RET underflow")
      pc = R[--rp]
    } else if (op == 26) { # TOR
      if (sp < 1 || rp >= STACK_MAX) trap("TOR trap")
      R[rp] = S[--sp]; rp++
    } else if (op == 27) { # FROMR
      if (rp < 1 || sp >= STACK_MAX) trap("FROMR trap")
      S[sp] = R[--rp]; sp++
    } else if (op == 28) { # ICALL
      if (sp < 1 || rp >= STACK_MAX) trap("ICALL trap")
      t = S[--sp]; R[rp] = pc; rp++; pc = t
    } else if (op == 29) { # SYS
      if (sp < 1) trap("SYS underflow")
      sys = S[--sp]
      if (sys == 0) { # GETC
        if (sp >= STACK_MAX) trap("stack overflow")
        if (!STDIN_LOADED) {
          STDIN_LOADED = 1
          cmd = "od -An -tu1 -v"
          while ((cmd | getline line) > 0) {
            n = split(line, bs, /[ \t]+/)
            for (i = 1; i <= n; i++) if (bs[i] != "") { STDIN_BUF[STDIN_LEN] = bs[i] + 0; STDIN_LEN++ }
          }
          close(cmd)
        }
        if (STDIN_POS < STDIN_LEN) { S[sp] = STDIN_BUF[STDIN_POS]; STDIN_POS++ }
        else S[sp] = -1
        sp++
      } else if (sys == 1) { # PUTC
        if (sp < 1) trap("stack underflow")
        printf "%c", (u32(S[sp - 1]) % 256)
        S[sp - 1] = 0
      } else if (sys == 2) { # ERRC
        if (sp < 1) trap("stack underflow")
        printf "%c", (u32(S[sp - 1]) % 256) > "/dev/stderr"
        S[sp - 1] = 0
      } else if (sys == 3) { # READ_FILE
        if (sp < 4) trap("stack underflow")
        max_n = S[--sp]; dst = S[--sp]; pn = S[--sp]; pp = S[sp - 1]
        p = NO_FS ? "" : read_path(pp, pn)
        if (p == "" || dst < 0 || max_n < 0 || dst > MEM_SIZE - max_n) {
          S[sp - 1] = -1
        } else {
          # Verify regular readable file first
          cmd = "test -f " sh_quote(p) " && test -r " sh_quote(p)
          if (system(cmd) != 0) {
            S[sp - 1] = -1
          } else if (max_n == 0) {
            S[sp - 1] = 0
          } else {
            blks = int((max_n + 4095) / 4096)
            cmd = "dd if=" sh_quote(p) " bs=4096 count=" blks " 2>/dev/null | od -An -tu1 -v"
            rn = 0
            while ((cmd | getline line) > 0) {
              n = split(line, bs, /[ \t]+/)
              for (i = 1; i <= n; i++) {
                if (bs[i] != "") {
                  if (rn >= max_n) break
                  MEM[dst + rn] = bs[i] + 0; rn++
                }
              }
              if (rn >= max_n) break
            }
            close(cmd)
            S[sp - 1] = rn
          }
        }
      } else if (sys == 4) { # WRITE_FILE
        if (sp < 4) trap("stack underflow")
        sn = S[--sp]; sp_p = S[--sp]; pn = S[--sp]; pp = S[sp - 1]
        p = (NO_FS || RO_FS) ? "" : read_path(pp, pn)
        if (p == "" || sp_p < 0 || sn < 0 || sp_p > MEM_SIZE - sn) {
          S[sp - 1] = -1
        } else {
          # Pre-validate & truncate safely (awk > p aborts fatally on dir/EACCES!)
          if (system("test ! -d " sh_quote(p) " && ( : > " sh_quote(p) " ) 2>/dev/null") != 0) {
            S[sp - 1] = -1
          } else {
            printf "" > p
            for (i = 0; i < sn; i++) printf "%c", (MEM[sp_p + i] + 0) > p
            if (close(p) != 0) S[sp - 1] = -1
            else S[sp - 1] = sn
          }
        }
      } else if (sys == 5) { # ARG
        if (sp < 3) trap("stack underflow")
        max_n = S[--sp]; dst = S[--sp]; idx = S[sp - 1]
        if (idx < 0 || idx >= PROG_ARGC || dst < 0 || max_n < 0 || dst > MEM_SIZE - max_n) {
          S[sp - 1] = -1
        } else {
          av = PROG_ARGV[idx]; al = length(av)
          if (al > max_n) al = max_n
          for (i = 1; i <= al; i++) {
            ch = substr(av, i, 1)
            MEM[dst + i - 1] = (ch in ORD) ? ORD[ch] : 63
          }
          S[sp - 1] = al
        }
      } else if (sys == 6) { # MEM_SIZE
        if (sp >= STACK_MAX) trap("stack overflow")
        S[sp] = MEM_SIZE; sp++
      } else if (sys == 7) { # MEM_GROW (delta_pages -- new_size | -1)
        if (sp < 1) trap("stack underflow")
        dp = S[sp - 1]
        if (dp == 0) {
          S[sp - 1] = MEM_SIZE
        } else if (dp < 0 || dp > int((MEM_MAX - MEM_SIZE) / 65536)) {
          S[sp - 1] = -1
        } else {
          MEM_SIZE += dp * 65536
          S[sp - 1] = MEM_SIZE
        }
      } else if (sys == 8) { # HOST_OP (op req_p req_n resp_p resp_max -- resp_len | -1; default unsupported)
        if (sp < 5) trap("stack underflow")
        sp -= 4
        S[sp - 1] = -1
      } else trap("unknown sys " sys)
    } else trap("illegal opcode " op " at pc=" (pc - 1))
  }
}
