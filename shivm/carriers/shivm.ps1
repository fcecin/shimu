<#
.SYNOPSIS
  carriers/shivm.ps1 — Stock Windows PowerShell / embedded C# .NET carrier for shivm/0.
  Zero WSL, zero Git Bash, zero GCC, zero chmod +x.
  Usage: powershell -NoProfile -ExecutionPolicy Bypass -File carriers\shivm.ps1 [--no-fs] [--ro-fs] [--max-steps N] <program.svm> [args...]
#>
$ErrorActionPreference = 'Stop'

$cs = @'
using System;
using System.IO;
using System.Text;
using System.Collections.Generic;

public static class ShivmRunner {
    const int MEM_INIT = 16 * 1024 * 1024;
    const int MEM_MAX = 0x7fff0000;
    const int PAGE_SIZE = 65536;
    public static Func<int, byte[], int, int, int, int, int> HostOp = null;
    const int STACK_MAX = 4096;
    const int CODE_MAX = 4194304;
    const int PATH_MAX_B = 1024;

    static int Trap(string msg, Stream stdout, Stream stderr) {
        if (stdout != null) stdout.Flush();
        if (stderr != null) stderr.Flush();
        Console.Error.WriteLine("shivm.ps1: " + msg);
        return 2;
    }

    static bool ParseUIntDigits(string s, int maxVal, out int val) {
        val = 0;
        if (string.IsNullOrEmpty(s)) return false;
        long acc = 0;
        for (int i = 0; i < s.Length; i++) {
            char c = s[i];
            if (c < '0' || c > '9') return false;
            acc = acc * 10 + (c - '0');
            if (acc > maxVal) return false;
        }
        val = (int)acc;
        return true;
    }

    static bool ParseI32Wrap(string s, out int val) {
        val = 0;
        if (string.IsNullOrEmpty(s)) return false;
        int i = 0;
        bool neg = false;
        if (s[0] == '-') { neg = true; i = 1; }
        if (i >= s.Length) return false;
        ulong acc = 0;
        for (; i < s.Length; i++) {
            char c = s[i];
            if (c < '0' || c > '9') return false;
            acc = (acc * 10UL + (ulong)(c - '0')) & 0xffffffffUL;
        }
        if (neg) acc = (0UL - acc) & 0xffffffffUL;
        val = unchecked((int)(uint)acc);
        return true;
    }

    static string ReadPath(byte[] mem, int memSize, int pp, int pn) {
        if (pp < 0 || pn <= 0 || pn >= PATH_MAX_B || pp > memSize - pn) return null;
        for (int i = 0; i < pn; i++) if (mem[pp + i] == 0) return null;
        return Encoding.UTF8.GetString(mem, pp, pn);
    }

    public static int Run(string[] argv) {
        int argi = 0;
        bool noFs = false, roFs = false;
        long maxSteps = 0;
        var stdout = Console.OpenStandardOutput();
        var stderr = Console.OpenStandardError();
        var stdin = Console.OpenStandardInput();
        while (argi < argv.Length && argv[argi].StartsWith("--")) {
            string a = argv[argi];
            if (a == "--no-fs") { noFs = true; argi++; }
            else if (a == "--ro-fs") { roFs = true; argi++; }
            else if (a == "--max-steps" && argi + 1 < argv.Length) {
                string ms = argv[argi + 1];
                if (string.IsNullOrEmpty(ms)) return Trap("bad --max-steps", stdout, stderr);
                for (int k = 0; k < ms.Length; k++) if (ms[k] < '0' || ms[k] > '9') return Trap("bad --max-steps", stdout, stderr);
                if (!long.TryParse(ms, out maxSteps) || maxSteps < 0) return Trap("bad --max-steps", stdout, stderr);
                argi += 2;
            } else if (a == "--") { argi++; break; }
            else return Trap("unknown option " + a, stdout, stderr);
        }
        if (argi >= argv.Length) return Trap("usage: shivm.ps1 [--no-fs] [--ro-fs] [--max-steps N] <program.svm> [args...]", stdout, stderr);

        string text;
        try { text = File.ReadAllText(argv[argi], Encoding.UTF8); }
        catch { return Trap("cannot open " + argv[argi], stdout, stderr); }

        var toks = new List<string>();
        foreach (var rawLine in text.Split('\n')) {
            int hash = rawLine.IndexOf('#');
            string line = hash >= 0 ? rawLine.Substring(0, hash) : rawLine;
            foreach (var t in line.Split(new[] { ' ', '\t', '\r' }, StringSplitOptions.RemoveEmptyEntries))
                toks.Add(t);
        }
        if (toks.Count < 2 || toks[0] != "SHIV0") return Trap("bad magic", stdout, stderr);
        int codeLen;
        if (!ParseUIntDigits(toks[1], CODE_MAX, out codeLen)) return Trap("bad code length", stdout, stderr);
        if (toks.Count - 2 != codeLen) return Trap("image length mismatch", stdout, stderr);

        int[] CODE = new int[codeLen];
        for (int i = 0; i < codeLen; i++) {
            if (!ParseI32Wrap(toks[i + 2], out CODE[i])) return Trap("malformed int at " + i, stdout, stderr);
        }

        string[] progArgs = new string[argv.Length - (argi + 1)];
        Array.Copy(argv, argi + 1, progArgs, 0, progArgs.Length);

        int memSize = MEM_INIT;
        byte[] MEM = new byte[memSize];
        int[] S = new int[STACK_MAX];
        int[] R = new int[STACK_MAX];
        int pc = 0, sp = 0, rp = 0;
        long steps = 0;

        while (true) {
            if (maxSteps > 0 && ++steps > maxSteps) return Trap("step limit exceeded", stdout, stderr);
            if (pc < 0 || pc >= codeLen) return Trap("PC out of bounds", stdout, stderr);
            int op = CODE[pc++];
            switch (op) {
                case 0: if (sp < 1) return Trap("stack underflow", stdout, stderr); stdout.Flush(); return S[sp - 1] & 255;
                case 1: if (pc >= codeLen || sp >= STACK_MAX) return Trap("push trap", stdout, stderr); S[sp++] = CODE[pc++]; break;
                case 2: if (sp < 1 || sp >= STACK_MAX) return Trap("dup trap", stdout, stderr); S[sp] = S[sp - 1]; sp++; break;
                case 3: if (sp < 1) return Trap("stack underflow", stdout, stderr); sp--; break;
                case 4: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int t = S[sp-1]; S[sp-1] = S[sp-2]; S[sp-2] = t; } break;
                case 5: if (sp < 2 || sp >= STACK_MAX) return Trap("over trap", stdout, stderr); S[sp] = S[sp - 2]; sp++; break;
                case 6: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int b = S[--sp]; S[sp-1] = unchecked(S[sp-1] + b); } break;
                case 7: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int b = S[--sp]; S[sp-1] = unchecked(S[sp-1] - b); } break;
                case 8: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int b = S[--sp]; S[sp-1] = unchecked(S[sp-1] * b); } break;
                case 9: if (sp < 2) return Trap("stack underflow", stdout, stderr); {
                    int b = S[--sp], a = S[sp-1];
                    if (b == 0) return Trap("div by zero", stdout, stderr);
                    S[sp-1] = (a == int.MinValue && b == -1) ? int.MinValue : (a / b);
                } break;
                case 10: if (sp < 2) return Trap("stack underflow", stdout, stderr); {
                    int b = S[--sp], a = S[sp-1];
                    if (b == 0) return Trap("mod by zero", stdout, stderr);
                    S[sp-1] = (a == int.MinValue && b == -1) ? 0 : (a % b);
                } break;
                case 11: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int b = S[--sp]; S[sp-1] = S[sp-1] < b ? 1 : 0; } break;
                case 12: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int b = S[--sp]; S[sp-1] = S[sp-1] == b ? 1 : 0; } break;
                case 13: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int b = S[--sp]; S[sp-1] &= b; } break;
                case 14: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int b = S[--sp]; S[sp-1] |= b; } break;
                case 15: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int b = S[--sp]; S[sp-1] ^= b; } break;
                case 16: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int b = S[--sp]; S[sp-1] = S[sp-1] << (b & 31); } break;
                case 17: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int b = S[--sp]; S[sp-1] = unchecked((int)((uint)S[sp-1] >> (b & 31))); } break;
                case 18: if (sp < 1) return Trap("stack underflow", stdout, stderr); { int a = S[sp-1]; if (a < 0 || a >= memSize) return Trap("LD8 OOB", stdout, stderr); S[sp-1] = MEM[a]; } break;
                case 19: if (sp < 2) return Trap("stack underflow", stdout, stderr); { int v = S[--sp], a = S[--sp]; if (a < 0 || a >= memSize) return Trap("ST8 OOB", stdout, stderr); MEM[a] = (byte)(v & 255); } break;
                case 20: if (sp < 1) return Trap("stack underflow", stdout, stderr); {
                    int a = S[sp-1]; if (a < 0 || a > memSize - 4) return Trap("LD32 OOB", stdout, stderr);
                    S[sp-1] = MEM[a] | (MEM[a+1] << 8) | (MEM[a+2] << 16) | (MEM[a+3] << 24);
                } break;
                case 21: if (sp < 2) return Trap("stack underflow", stdout, stderr); {
                    int v = S[--sp], a = S[--sp]; if (a < 0 || a > memSize - 4) return Trap("ST32 OOB", stdout, stderr);
                    MEM[a] = (byte)(v & 255); MEM[a+1] = (byte)((v >> 8) & 255);
                    MEM[a+2] = (byte)((v >> 16) & 255); MEM[a+3] = (byte)((v >> 24) & 255);
                } break;
                case 22: if (pc >= codeLen) return Trap("JMP OOB", stdout, stderr); pc = CODE[pc]; break;
                case 23: if (pc >= codeLen || sp < 1) return Trap("JZ trap", stdout, stderr); { int t = CODE[pc++]; if (S[--sp] == 0) pc = t; } break;
                case 24: if (pc >= codeLen || rp >= STACK_MAX) return Trap("CALL trap", stdout, stderr); { int t = CODE[pc++]; R[rp++] = pc; pc = t; } break;
                case 25: if (rp < 1) return Trap("RET underflow", stdout, stderr); pc = R[--rp]; break;
                case 26: if (sp < 1 || rp >= STACK_MAX) return Trap("TOR trap", stdout, stderr); R[rp++] = S[--sp]; break;
                case 27: if (rp < 1 || sp >= STACK_MAX) return Trap("FROMR trap", stdout, stderr); S[sp++] = R[--rp]; break;
                case 28: if (sp < 1 || rp >= STACK_MAX) return Trap("ICALL trap", stdout, stderr); { int t = S[--sp]; R[rp++] = pc; pc = t; } break;
                case 29: {
                    if (sp < 1) return Trap("SYS underflow", stdout, stderr);
                    int sys = S[--sp];
                    if (sys == 0) { if (sp >= STACK_MAX) return Trap("stack overflow", stdout, stderr); S[sp++] = stdin.ReadByte(); }
                    else if (sys == 1) { if (sp < 1) return Trap("stack underflow", stdout, stderr); stdout.WriteByte((byte)(S[sp-1] & 255)); S[sp-1] = 0; }
                    else if (sys == 2) { if (sp < 1) return Trap("stack underflow", stdout, stderr); stderr.WriteByte((byte)(S[sp-1] & 255)); S[sp-1] = 0; }
                    else if (sys == 3) {
                        if (sp < 4) return Trap("stack underflow", stdout, stderr);
                        int maxN = S[--sp], dst = S[--sp], pn = S[--sp], pp = S[sp-1];
                        string p = noFs ? null : ReadPath(MEM, memSize, pp, pn);
                        if (p == null || dst < 0 || maxN < 0 || dst > memSize - maxN) S[sp-1] = -1;
                        else {
                            try {
                                using (var fs = File.OpenRead(p)) {
                                    int got = 0;
                                    while (got < maxN) {
                                        int n = fs.Read(MEM, dst + got, maxN - got);
                                        if (n <= 0) break;
                                        got += n;
                                    }
                                    S[sp-1] = got;
                                }
                            } catch { S[sp-1] = -1; }
                        }
                    } else if (sys == 4) {
                        if (sp < 4) return Trap("stack underflow", stdout, stderr);
                        int sn = S[--sp], spP = S[--sp], pn = S[--sp], pp = S[sp-1];
                        string p = (noFs || roFs) ? null : ReadPath(MEM, memSize, pp, pn);
                        if (p == null || spP < 0 || sn < 0 || spP > memSize - sn) S[sp-1] = -1;
                        else { try { using (var fs = File.Create(p)) fs.Write(MEM, spP, sn); S[sp-1] = sn; } catch { S[sp-1] = -1; } }
                    } else if (sys == 5) {
                        if (sp < 3) return Trap("stack underflow", stdout, stderr);
                        int maxN = S[--sp], dst = S[--sp], idx = S[sp-1];
                        if (idx < 0 || idx >= progArgs.Length || dst < 0 || maxN < 0 || dst > memSize - maxN) S[sp-1] = -1;
                        else { byte[] b = Encoding.UTF8.GetBytes(progArgs[idx]); int n = Math.Min(b.Length, maxN); Buffer.BlockCopy(b, 0, MEM, dst, n); S[sp-1] = n; }
                    } else if (sys == 6) { if (sp >= STACK_MAX) return Trap("stack overflow", stdout, stderr); S[sp++] = memSize; }
                    else if (sys == 7) {
                        if (sp < 1) return Trap("stack underflow", stdout, stderr);
                        int dp = S[sp-1];
                        if (dp == 0) S[sp-1] = memSize;
                        else if (dp < 0 || dp > (MEM_MAX - memSize) / PAGE_SIZE) S[sp-1] = -1;
                        else {
                            int newSize = memSize + dp * PAGE_SIZE;
                            try { Array.Resize(ref MEM, newSize); memSize = newSize; S[sp-1] = memSize; }
                            catch { S[sp-1] = -1; }
                        }
                    } else if (sys == 8) {
                        if (sp < 5) return Trap("stack underflow", stdout, stderr);
                        int respMax = S[--sp], respP = S[--sp], reqN = S[--sp], reqP = S[--sp], hop = S[sp-1];
                        if (HostOp == null || reqP < 0 || reqN < 0 || reqP > memSize - reqN ||
                            respP < 0 || respMax < 0 || respP > memSize - respMax) {
                            S[sp-1] = -1;
                        } else {
                            int r = HostOp(hop, MEM, reqP, reqN, respP, respMax);
                            S[sp-1] = (r < 0 || r > respMax) ? -1 : r;
                        }
                    } else return Trap("unknown sys " + sys, stdout, stderr);
                } break;
                default: return Trap("illegal opcode " + op, stdout, stderr);
            }
        }
    }
}
'@

if (-not ('ShivmRunner' -as [type])) { Add-Type -TypeDefinition $cs -Language CSharp }
$rc = [ShivmRunner]::Run([string[]]$args)
exit $rc
