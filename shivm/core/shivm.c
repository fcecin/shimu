/* core/shivm.c — Sealed portable C99 reference carrier for shivm/0 (zero external deps) */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>

#define MEM_INIT   (16 * 1024 * 1024)
#define MEM_MAX    0x7fff0000u /* 2 GiB - 64 KiB (32767 x 64 KiB pages, fits in signed i32) */
#define PAGE_SIZE  65536u
#define STACK_MAX  4096
#define CODE_MAX   (4 * 1024 * 1024)
#define PATH_MAX_B 1024

static int32_t  CODE[CODE_MAX];
static int32_t  CODE_LEN = 0;
#ifdef SHIVM_HOST_OP
extern int32_t shivm_host_op(int32_t op, const uint8_t *req, int32_t req_n, uint8_t *resp, int32_t resp_max);
#endif

static uint8_t *MEM = NULL;
static int32_t  MEM_SIZE = MEM_INIT;
static int32_t  S[STACK_MAX];
static int32_t  R[STACK_MAX];

static int skip_ws_cmt(FILE *f) {
    int c;
    for (;;) {
        c = fgetc(f);
        if (c == '#') {
            while ((c = fgetc(f)) != EOF && c != '\n') {}
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c == EOF) return EOF;
        ungetc(c, f);
        return c;
    }
}

static int parse_i32_tok(FILE *f, int32_t *out) {
    int c = skip_ws_cmt(f);
    int neg = 0, digits = 0;
    uint64_t acc = 0;
    if (c == EOF) return -1;
    c = fgetc(f);
    if (c == '-') {
        neg = 1;
        c = fgetc(f);
    }
    while (c >= '0' && c <= '9') {
        digits = 1;
        acc = (acc * 10u + (uint64_t)(c - '0')) & 0xffffffffull;
        c = fgetc(f);
    }
    if (!digits) return -1;
    if (c != EOF && c != ' ' && c != '\t' && c != '\r' && c != '\n' && c != '#') return -1;
    if (c != EOF) ungetc(c, f);
    if (neg) acc = (0u - acc) & 0xffffffffull;
    *out = (int32_t)(uint32_t)acc;
    return 0;
}

static int read_magic(FILE *f) {
    static const char want[6] = "SHIV0";
    int i, c;
    if (skip_ws_cmt(f) == EOF) return -1;
    for (i = 0; i < 5; i++) {
        c = fgetc(f);
        if (c != want[i]) return -1;
    }
    c = fgetc(f);
    if (c != EOF && c != ' ' && c != '\t' && c != '\r' && c != '\n' && c != '#') return -1;
    if (c != EOF) ungetc(c, f);
    return 0;
}

static int parse_len_tok(FILE *f, int32_t *out) {
    int c = skip_ws_cmt(f);
    int digits = 0;
    uint64_t acc = 0;
    if (c == EOF) return -1;
    c = fgetc(f);
    while (c >= '0' && c <= '9') {
        digits = 1;
        acc = acc * 10u + (uint64_t)(c - '0');
        if (acc > (uint64_t)CODE_MAX) return -1;
        c = fgetc(f);
    }
    if (!digits) return -1;
    if (c != EOF && c != ' ' && c != '\t' && c != '\r' && c != '\n' && c != '#') return -1;
    if (c != EOF) ungetc(c, f);
    *out = (int32_t)acc;
    return 0;
}

static int load_svm(const char *path) {
    FILE *f = fopen(path, "rb");
    int32_t i, n;
    if (!f) { fprintf(stderr, "shivm.c: cannot open %s\n", path); return -1; }
    if (read_magic(f) != 0) {
        fprintf(stderr, "shivm.c: bad magic\n");
        fclose(f);
        return -1;
    }
    if (parse_len_tok(f, &n) != 0 || n < 0 || n > CODE_MAX) {
        fprintf(stderr, "shivm.c: bad code length\n");
        fclose(f);
        return -1;
    }
    CODE_LEN = n;
    for (i = 0; i < CODE_LEN; i++) {
        if (parse_i32_tok(f, &CODE[i]) != 0) {
            fprintf(stderr, "shivm.c: truncated or malformed image at word %d\n", i);
            fclose(f);
            return -1;
        }
    }
    if (skip_ws_cmt(f) != EOF) {
        fprintf(stderr, "shivm.c: trailing garbage in image\n");
        fclose(f);
        return -1;
    }
    fclose(f);
    return 0;
}

static int mem_path(int32_t p, int32_t n, char *out, size_t out_sz) {
    int32_t i;
    if (p < 0 || n <= 0 || (size_t)n >= out_sz || p > MEM_SIZE - n) return -1;
    for (i = 0; i < n; i++) {
        if (MEM[p + i] == 0) return -1;
    }
    memcpy(out, MEM + p, (size_t)n);
    out[n] = '\0';
    return 0;
}

int main(int argc, char **argv) {
    int32_t pc = 0, sp = 0, rp = 0;
    int argi = 1;
    int no_fs = 0, ro_fs = 0;
    uint64_t max_steps = 0, steps = 0;
    int prog_argc;
    char **prog_argv;

    while (argi < argc && argv[argi][0] == '-' && argv[argi][1] == '-') {
        if (strcmp(argv[argi], "--no-fs") == 0) {
            no_fs = 1; argi++;
        } else if (strcmp(argv[argi], "--ro-fs") == 0) {
            ro_fs = 1; argi++;
        } else if (strcmp(argv[argi], "--max-steps") == 0 && argi + 1 < argc) {
            const char *ms = argv[argi + 1];
            const char *p;
            char *endp = NULL;
            if (!*ms) { fprintf(stderr, "shivm.c: bad --max-steps\n"); return 2; }
            for (p = ms; *p; p++) {
                if (*p < '0' || *p > '9') { fprintf(stderr, "shivm.c: bad --max-steps\n"); return 2; }
            }
            errno = 0;
            max_steps = strtoull(ms, &endp, 10);
            if (errno == ERANGE || !endp || *endp != '\0') { fprintf(stderr, "shivm.c: bad --max-steps\n"); return 2; }
            argi += 2;
        } else if (strcmp(argv[argi], "--") == 0) {
            argi++; break;
        } else {
            fprintf(stderr, "shivm.c: unknown option %s\n", argv[argi]);
            return 2;
        }
    }

    if (argi >= argc) {
        fprintf(stderr, "usage: shivm [--no-fs] [--ro-fs] [--max-steps N] <program.svm> [args...]\n");
        return 2;
    }
    if (load_svm(argv[argi]) != 0) return 2;
    MEM = (uint8_t *)calloc(1, (size_t)MEM_INIT);
    if (!MEM) { fprintf(stderr, "shivm.c: out of memory\n"); return 2; }
    MEM_SIZE = MEM_INIT;
    prog_argc = argc - (argi + 1);
    prog_argv = argv + (argi + 1);

    for (;;) {
        int32_t op, a, b, t;
        uint32_t u;
        if (max_steps > 0 && ++steps > max_steps) {
            fprintf(stderr, "shivm.c: step limit exceeded\n");
            return 2;
        }
        if (pc < 0 || pc >= CODE_LEN) {
            fprintf(stderr, "shivm.c: PC out of bounds: %d\n", pc);
            return 2;
        }
        op = CODE[pc++];
        switch (op) {
        case 0: /* HALT */
            if (sp < 1) { fprintf(stderr, "shivm.c: stack underflow\n"); return 2; }
            return (int)(S[sp - 1] & 255);
        case 1: /* PUSH */
            if (pc >= CODE_LEN || sp >= STACK_MAX) { fprintf(stderr, "shivm.c: push trap\n"); return 2; }
            S[sp++] = CODE[pc++];
            break;
        case 2: /* DUP */
            if (sp < 1 || sp >= STACK_MAX) { fprintf(stderr, "shivm.c: dup trap\n"); return 2; }
            S[sp] = S[sp - 1]; sp++;
            break;
        case 3: /* DROP */
            if (sp < 1) { fprintf(stderr, "shivm.c: stack underflow\n"); return 2; }
            sp--;
            break;
        case 4: /* SWAP */
            if (sp < 2) { fprintf(stderr, "shivm.c: stack underflow\n"); return 2; }
            t = S[sp - 1]; S[sp - 1] = S[sp - 2]; S[sp - 2] = t;
            break;
        case 5: /* OVER */
            if (sp < 2 || sp >= STACK_MAX) { fprintf(stderr, "shivm.c: over trap\n"); return 2; }
            S[sp] = S[sp - 2]; sp++;
            break;
        case 6: /* ADD */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            S[sp - 1] = (int32_t)((uint32_t)a + (uint32_t)b);
            break;
        case 7: /* SUB */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            S[sp - 1] = (int32_t)((uint32_t)a - (uint32_t)b);
            break;
        case 8: /* MUL */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            S[sp - 1] = (int32_t)((uint32_t)a * (uint32_t)b);
            break;
        case 9: /* DIV */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            if (b == 0) { fprintf(stderr, "shivm.c: div by zero\n"); return 2; }
            if (a == INT32_MIN && b == -1) S[sp - 1] = INT32_MIN;
            else S[sp - 1] = a / b;
            break;
        case 10: /* MOD */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            if (b == 0) { fprintf(stderr, "shivm.c: mod by zero\n"); return 2; }
            if (a == INT32_MIN && b == -1) S[sp - 1] = 0;
            else S[sp - 1] = a % b;
            break;
        case 11: /* LT */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            S[sp - 1] = (a < b) ? 1 : 0;
            break;
        case 12: /* EQ */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            S[sp - 1] = (a == b) ? 1 : 0;
            break;
        case 13: /* BAND */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            S[sp - 1] = a & b;
            break;
        case 14: /* BOR */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            S[sp - 1] = a | b;
            break;
        case 15: /* BXOR */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            S[sp - 1] = a ^ b;
            break;
        case 16: /* SHL */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            S[sp - 1] = (int32_t)((uint32_t)a << ((uint32_t)b & 31u));
            break;
        case 17: /* SHR */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[sp - 1];
            S[sp - 1] = (int32_t)((uint32_t)a >> ((uint32_t)b & 31u));
            break;
        case 18: /* LD8 */
            if (sp < 1) return 2;
            a = S[sp - 1];
            if (a < 0 || a >= MEM_SIZE) { fprintf(stderr, "shivm.c: LD8 OOB\n"); return 2; }
            S[sp - 1] = (int32_t)MEM[a];
            break;
        case 19: /* ST8 */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[--sp];
            if (a < 0 || a >= MEM_SIZE) { fprintf(stderr, "shivm.c: ST8 OOB\n"); return 2; }
            MEM[a] = (uint8_t)(b & 255);
            break;
        case 20: /* LD32 */
            if (sp < 1) return 2;
            a = S[sp - 1];
            if (a < 0 || a > MEM_SIZE - 4) { fprintf(stderr, "shivm.c: LD32 OOB\n"); return 2; }
            u = (uint32_t)MEM[a] | ((uint32_t)MEM[a+1] << 8) |
                ((uint32_t)MEM[a+2] << 16) | ((uint32_t)MEM[a+3] << 24);
            S[sp - 1] = (int32_t)u;
            break;
        case 21: /* ST32 */
            if (sp < 2) return 2;
            b = S[--sp]; a = S[--sp];
            if (a < 0 || a > MEM_SIZE - 4) { fprintf(stderr, "shivm.c: ST32 OOB\n"); return 2; }
            u = (uint32_t)b;
            MEM[a]   = (uint8_t)(u & 255u);
            MEM[a+1] = (uint8_t)((u >> 8) & 255u);
            MEM[a+2] = (uint8_t)((u >> 16) & 255u);
            MEM[a+3] = (uint8_t)((u >> 24) & 255u);
            break;
        case 22: /* JMP */
            if (pc >= CODE_LEN) return 2;
            pc = CODE[pc];
            break;
        case 23: /* JZ */
            if (pc >= CODE_LEN || sp < 1) return 2;
            t = CODE[pc++];
            if (S[--sp] == 0) pc = t;
            break;
        case 24: /* CALL */
            if (pc >= CODE_LEN || rp >= STACK_MAX) return 2;
            t = CODE[pc++];
            R[rp++] = pc;
            pc = t;
            break;
        case 25: /* RET */
            if (rp < 1) return 2;
            pc = R[--rp];
            break;
        case 26: /* TOR */
            if (sp < 1 || rp >= STACK_MAX) return 2;
            R[rp++] = S[--sp];
            break;
        case 27: /* FROMR */
            if (rp < 1 || sp >= STACK_MAX) return 2;
            S[sp++] = R[--rp];
            break;
        case 28: /* ICALL */
            if (sp < 1 || rp >= STACK_MAX) return 2;
            t = S[--sp];
            R[rp++] = pc;
            pc = t;
            break;
        case 29: { /* SYS */
            int32_t sys;
            if (sp < 1) return 2;
            sys = S[--sp];
            switch (sys) {
            case 0: { /* GETC */
                int ch;
                if (sp >= STACK_MAX) return 2;
                ch = fgetc(stdin);
                S[sp++] = (ch == EOF) ? -1 : ch;
                break;
            }
            case 1: { /* PUTC */
                if (sp < 1) return 2;
                fputc(S[sp - 1] & 255, stdout);
                S[sp - 1] = 0;
                break;
            }
            case 2: { /* ERRC */
                if (sp < 1) return 2;
                fputc(S[sp - 1] & 255, stderr);
                S[sp - 1] = 0;
                break;
            }
            case 3: { /* READ_FILE */
                char pbuf[PATH_MAX_B];
                int32_t max_n, dst_p, pn, pp;
                FILE *rf;
                size_t got;
                if (sp < 4) return 2;
                max_n = S[--sp]; dst_p = S[--sp]; pn = S[--sp]; pp = S[sp - 1];
                if (no_fs || mem_path(pp, pn, pbuf, sizeof pbuf) != 0 ||
                    dst_p < 0 || max_n < 0 || dst_p > MEM_SIZE - max_n) {
                    S[sp - 1] = -1; break;
                }
                rf = fopen(pbuf, "rb");
                if (!rf) { S[sp - 1] = -1; break; }
                got = fread(MEM + dst_p, 1, (size_t)max_n, rf);
                {
                    int rerr = ferror(rf);
                    fclose(rf);
                    S[sp - 1] = rerr ? -1 : (int32_t)got;
                }
                break;
            }
            case 4: { /* WRITE_FILE */
                char pbuf[PATH_MAX_B];
                int32_t sn, sp_p, pn, pp;
                FILE *wf;
                size_t put;
                if (sp < 4) return 2;
                sn = S[--sp]; sp_p = S[--sp]; pn = S[--sp]; pp = S[sp - 1];
                if (no_fs || ro_fs || mem_path(pp, pn, pbuf, sizeof pbuf) != 0 ||
                    sp_p < 0 || sn < 0 || sp_p > MEM_SIZE - sn) {
                    S[sp - 1] = -1; break;
                }
                wf = fopen(pbuf, "wb");
                if (!wf) { S[sp - 1] = -1; break; }
                put = fwrite(MEM + sp_p, 1, (size_t)sn, wf);
                {
                    int werr = ferror(wf) || (put != (size_t)sn);
                    if (fclose(wf) != 0) werr = 1;
                    S[sp - 1] = werr ? -1 : (int32_t)put;
                }
                break;
            }
            case 5: { /* ARG */
                int32_t max_n, dst_p, idx;
                size_t alen;
                if (sp < 3) return 2;
                max_n = S[--sp]; dst_p = S[--sp]; idx = S[sp - 1];
                if (idx < 0 || idx >= prog_argc || dst_p < 0 || max_n < 0 || dst_p > MEM_SIZE - max_n) {
                    S[sp - 1] = -1; break;
                }
                alen = strlen(prog_argv[idx]);
                if (alen > (size_t)max_n) alen = (size_t)max_n;
                memcpy(MEM + dst_p, prog_argv[idx], alen);
                S[sp - 1] = (int32_t)alen;
                break;
            }
            case 6: { /* MEM_SIZE */
                if (sp >= STACK_MAX) return 2;
                S[sp++] = MEM_SIZE;
                break;
            }
            case 7: { /* MEM_GROW (delta_pages -- new_size | -1) */
                int32_t dp;
                uint64_t new_sz;
                uint8_t *nmem;
                if (sp < 1) return 2;
                dp = S[sp - 1];
                if (dp == 0) { S[sp - 1] = MEM_SIZE; break; }
                if (dp < 0) { S[sp - 1] = -1; break; }
                new_sz = (uint64_t)(uint32_t)MEM_SIZE + (uint64_t)(uint32_t)dp * (uint64_t)PAGE_SIZE;
                if (new_sz > (uint64_t)MEM_MAX) { S[sp - 1] = -1; break; }
                nmem = (uint8_t *)realloc(MEM, (size_t)new_sz);
                if (!nmem) { S[sp - 1] = -1; break; }
                memset(nmem + (size_t)MEM_SIZE, 0, (size_t)(new_sz - (uint64_t)(uint32_t)MEM_SIZE));
                MEM = nmem;
                MEM_SIZE = (int32_t)new_sz;
                S[sp - 1] = MEM_SIZE;
                break;
            }
            case 8: { /* HOST_OP (op req_p req_n resp_p resp_max -- resp_len | -1) */
                int32_t resp_max, resp_p, req_n, req_p, hop;
                if (sp < 5) return 2;
                resp_max = S[--sp]; resp_p = S[--sp]; req_n = S[--sp]; req_p = S[--sp]; hop = S[sp - 1];
                if (req_p < 0 || req_n < 0 || (uint64_t)(uint32_t)req_p + (uint64_t)(uint32_t)req_n > (uint64_t)(uint32_t)MEM_SIZE ||
                    resp_p < 0 || resp_max < 0 || (uint64_t)(uint32_t)resp_p + (uint64_t)(uint32_t)resp_max > (uint64_t)(uint32_t)MEM_SIZE) {
                    S[sp - 1] = -1;
                } else {
#ifdef SHIVM_HOST_OP
                    int32_t r = shivm_host_op(hop, MEM + req_p, req_n, MEM + resp_p, resp_max);
                    S[sp - 1] = (r < 0 || r > resp_max) ? -1 : r;
#else
                    (void)hop;
                    S[sp - 1] = -1;
#endif
                }
                break;
            }
            default:
                fprintf(stderr, "shivm.c: unknown sys %d\n", sys);
                return 2;
            }
            break;
        }
        default:
            fprintf(stderr, "shivm.c: illegal opcode %d at pc=%d\n", op, pc - 1);
            return 2;
        }
    }
}
