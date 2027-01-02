# src/host/shimu_host_win.ps1 — Windows PowerShell/.NET SYS 8: HOST_OP Bridge for shimu.svm
# Attaches directly to [ShivmRunner]::HostOp in shivm/carriers/shivm.ps1 (zero env vars in shivm/).
# Replaces the old 88-builtin C# Lisp subset with the full 513-builtin shimu.svm engine on Windows!

$shimuWinHostCs = @'
using System;
using System.Collections;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;

public static class ShimuWinHost {
    static void PutU16(byte[] b, int o, int v) { b[o] = (byte)(v & 255); b[o+1] = (byte)((v >> 8) & 255); }
    static void PutU32(byte[] b, int o, uint v) {
        b[o] = (byte)(v & 255); b[o+1] = (byte)((v >> 8) & 255);
        b[o+2] = (byte)((v >> 16) & 255); b[o+3] = (byte)((v >> 24) & 255);
    }
    static void PutU64(byte[] b, int o, ulong v) { PutU32(b, o, (uint)v); PutU32(b, o+4, (uint)(v >> 32)); }
    static int GetU16(byte[] b, int o) { return b[o] | (b[o+1] << 8); }
    static uint GetU32(byte[] b, int o) { return (uint)b[o] | ((uint)b[o+1] << 8) | ((uint)b[o+2] << 16) | ((uint)b[o+3] << 24); }
    static ulong GetU64(byte[] b, int o) { return (ulong)GetU32(b, o) | ((ulong)GetU32(b, o+4) << 32); }
    static int PutStr(byte[] b, int pos, int end, string s) {
        byte[] sb = Encoding.UTF8.GetBytes(s ?? "");
        if (sb.Length > 65535 || pos + 2 + sb.Length > end) return -1;
        PutU16(b, pos, sb.Length);
        Buffer.BlockCopy(sb, 0, b, pos + 2, sb.Length);
        return pos + 2 + sb.Length;
    }

    public static int HostOp(int op, byte[] mem, int reqP, int reqN, int respP, int respMax) {
        try {
            int respEnd = respP + respMax;
            switch (op) {
            case 1: { // SYS_INFO
                if (respMax < 24) return -1;
                PutU32(mem, respP + 0, (uint)Process.GetCurrentProcess().Id);
                PutU32(mem, respP + 4, (uint)Math.Max(1, Environment.ProcessorCount));
                PutU32(mem, respP + 8, 15U);
                int p = respP + 12;
                p = PutStr(mem, p, respEnd, "windows"); if (p < 0) return -1;
                p = PutStr(mem, p, respEnd, Environment.Is64BitOperatingSystem ? "x86_64" : "x86"); if (p < 0) return -1;
                p = PutStr(mem, p, respEnd, Environment.MachineName); if (p < 0) return -1;
                return p - respP;
            }
            case 2: { // ENV_GET
                string k = Encoding.UTF8.GetString(mem, reqP, reqN);
                string v = Environment.GetEnvironmentVariable(k);
                if (v == null) return -1;
                byte[] vb = Encoding.UTF8.GetBytes(v);
                if (vb.Length > respMax) return -1;
                Buffer.BlockCopy(vb, 0, mem, respP, vb.Length);
                return vb.Length;
            }
            case 3: { // ENV_MUT
                if (reqN < 1) return -1;
                byte sub = mem[reqP];
                if (sub == 0 && reqN >= 5) {
                    int kl = GetU16(mem, reqP + 1);
                    int vl = GetU16(mem, reqP + 3 + kl);
                    string k = Encoding.UTF8.GetString(mem, reqP + 3, kl);
                    string v = Encoding.UTF8.GetString(mem, reqP + 5 + kl, vl);
                    Environment.SetEnvironmentVariable(k, v);
                    return 0;
                } else if (sub == 1 && reqN >= 3) {
                    int kl = GetU16(mem, reqP + 1);
                    string k = Encoding.UTF8.GetString(mem, reqP + 3, kl);
                    Environment.SetEnvironmentVariable(k, null);
                    return 0;
                } else if (sub == 2) {
                    int p = respP;
                    foreach (DictionaryEntry de in Environment.GetEnvironmentVariables()) {
                        byte[] kb = Encoding.UTF8.GetBytes(Convert.ToString(de.Key) ?? "");
                        byte[] vb = Encoding.UTF8.GetBytes(Convert.ToString(de.Value) ?? "");
                        if (kb.Length > 65535 || vb.Length > 65535 || p + 4 + kb.Length + vb.Length > respEnd) break;
                        PutU16(mem, p, kb.Length); p += 2;
                        Buffer.BlockCopy(kb, 0, mem, p, kb.Length); p += kb.Length;
                        PutU16(mem, p, vb.Length); p += 2;
                        Buffer.BlockCopy(vb, 0, mem, p, vb.Length); p += vb.Length;
                    }
                    return p - respP;
                }
                return -1;
            }
            case 4: { // CLOCK
                if (reqN < 4 || respMax < 16) return -1;
                DateTimeOffset now = DateTimeOffset.UtcNow;
                long sec = now.ToUnixTimeSeconds();
                long nsec = (now.Ticks % TimeSpan.TicksPerSecond) * 100L;
                PutU64(mem, respP + 0, (ulong)sec);
                PutU64(mem, respP + 8, (ulong)nsec);
                return 16;
            }
            case 5: { // SLEEP
                if (reqN < 16 || respMax < 4) return -1;
                long sec = (long)GetU64(mem, reqP);
                long nsec = (long)GetU64(mem, reqP + 8);
                int ms = (int)Math.Min(int.MaxValue, sec * 1000L + nsec / 1000000L);
                if (ms > 0) System.Threading.Thread.Sleep(ms);
                PutU32(mem, respP, 0);
                return 4;
            }
            case 6: { // RANDOM
                if (reqN < 4) return -1;
                int n = (int)GetU32(mem, reqP);
                if (n < 0 || n > 256 || n > respMax) return -1;
                byte[] rb = new byte[n];
                using (var rng = RandomNumberGenerator.Create()) rng.GetBytes(rb);
                Buffer.BlockCopy(rb, 0, mem, respP, n);
                return n;
            }
            case 7: { // FS_STAT
                if (reqN < 2 || respMax < 48) return -1;
                string path = Encoding.UTF8.GetString(mem, reqP + 1, reqN - 1);
                bool isDir = Directory.Exists(path);
                bool isFile = !isDir && File.Exists(path);
                if (!isDir && !isFile) { PutU32(mem, respP, 2); return 48; }
                uint mode = isDir ? (0x4000U | 0x1EDU) : (0x8000U | 0x1A4U);
                ulong sz = isFile ? (ulong)(new FileInfo(path).Length) : 0UL;
                DateTimeOffset mt = new DateTimeOffset(isDir ? Directory.GetLastWriteTimeUtc(path) : File.GetLastWriteTimeUtc(path), TimeSpan.Zero);
                PutU32(mem, respP + 0, 0);
                PutU32(mem, respP + 4, mode);
                PutU64(mem, respP + 8, sz);
                PutU64(mem, respP + 16, (ulong)mt.ToUnixTimeSeconds());
                PutU64(mem, respP + 24, 0UL);
                PutU64(mem, respP + 32, 0UL);
                PutU32(mem, respP + 40, 0U);
                PutU32(mem, respP + 44, 0U);
                return 48;
            }
            case 8: { // FS_DIR
                string path = Encoding.UTF8.GetString(mem, reqP, reqN);
                if (!Directory.Exists(path)) return -1;
                int p = respP;
                foreach (string e in Directory.EnumerateFileSystemEntries(path)) {
                    byte dt = Directory.Exists(e) ? (byte)4 : (byte)8;
                    byte[] nb = Encoding.UTF8.GetBytes(Path.GetFileName(e));
                    if (nb.Length > 65535 || p + 3 + nb.Length > respEnd) break;
                    mem[p] = dt; PutU16(mem, p + 1, nb.Length);
                    Buffer.BlockCopy(nb, 0, mem, p + 3, nb.Length);
                    p += 3 + nb.Length;
                }
                return p - respP;
            }
            case 9: { // FS_MUT
                if (reqN < 1) return -1;
                byte sub = mem[reqP];
                if (sub == 8) {
                    byte[] cb = Encoding.UTF8.GetBytes(Directory.GetCurrentDirectory());
                    if (cb.Length > respMax) return -1;
                    Buffer.BlockCopy(cb, 0, mem, respP, cb.Length);
                    return cb.Length;
                }
                if (sub == 3 && reqN >= 5 && respMax >= 4) {
                    int al = GetU16(mem, reqP + 1); int bl = GetU16(mem, reqP + 3 + al);
                    string a = Encoding.UTF8.GetString(mem, reqP + 3, al);
                    string b = Encoding.UTF8.GetString(mem, reqP + 5 + al, bl);
                    if (File.Exists(b)) File.Delete(b);
                    File.Move(a, b); PutU32(mem, respP, 0); return 4;
                }
                if (reqN >= 6 && respMax >= 4) {
                    string path = Encoding.UTF8.GetString(mem, reqP + 5, reqN - 5);
                    if (sub == 0) Directory.CreateDirectory(path);
                    else if (sub == 1) Directory.Delete(path, false);
                    else if (sub == 2) File.Delete(path);
                    else if (sub == 9) Directory.SetCurrentDirectory(path);
                    else if (sub == 10) { PutU32(mem, respP, (File.Exists(path) || Directory.Exists(path)) ? 0U : 2U); return 4; }
                    PutU32(mem, respP, 0); return 4;
                }
                return -1;
            }
            case 10: { // PROC exec_capture
                if (reqN < 12 || mem[reqP] != 0) return -1;
                bool mergeErr = (mem[reqP + 1] & 1) != 0;
                bool hasCwd = (mem[reqP + 1] & 4) != 0;
                int toMs = (int)GetU32(mem, reqP + 2);
                int ac = GetU16(mem, reqP + 6);
                int p = reqP + 8;
                string[] av = new string[ac];
                for (int i = 0; i < ac; i++) {
                    int l = (int)GetU32(mem, p); p += 4;
                    av[i] = Encoding.UTF8.GetString(mem, p, l); p += l;
                }
                int ne = GetU16(mem, p); p += 2;
                var psi = new ProcessStartInfo(av[0]);
                psi.UseShellExecute = false;
                psi.RedirectStandardInput = true;
                psi.RedirectStandardOutput = true;
                psi.RedirectStandardError = true;
                var argSb = new StringBuilder();
                for (int i = 1; i < ac; i++) {
                    if (i > 1) argSb.Append(' ');
                    string a = av[i];
                    if (a.Length == 0 || a.IndexOfAny(new char[] { ' ', '\t', '"' }) >= 0)
                        argSb.Append('"').Append(a.Replace("\"", "\\\"")).Append('"');
                    else
                        argSb.Append(a);
                }
                psi.Arguments = argSb.ToString();
                for (int i = 0; i < ne; i++) {
                    int kl = GetU16(mem, p); p += 2; string k = Encoding.UTF8.GetString(mem, p, kl); p += kl;
                    int vl = (int)GetU32(mem, p); p += 4; string v = Encoding.UTF8.GetString(mem, p, vl); p += vl;
                    if (k.StartsWith("!")) psi.EnvironmentVariables.Remove(k.Substring(1));
                    else psi.EnvironmentVariables[k] = v;
                }
                if (hasCwd) { int cl = GetU16(mem, p); p += 2; psi.WorkingDirectory = Encoding.UTF8.GetString(mem, p, cl); p += cl; }
                int inLen = (int)GetU32(mem, p); p += 4;
                byte[] inBytes = new byte[inLen];
                if (inLen > 0) Buffer.BlockCopy(mem, p, inBytes, 0, inLen);
                using (var proc = Process.Start(psi)) {
                    if (inLen > 0) proc.StandardInput.BaseStream.Write(inBytes, 0, inLen);
                    proc.StandardInput.Close();
                    var seTask = proc.StandardError.ReadToEndAsync();
                    string so = proc.StandardOutput.ReadToEnd();
                    string se = seTask.Result;
                    bool ok = true;
                    if (toMs > 0) ok = proc.WaitForExit(toMs);
                    else proc.WaitForExit();
                    if (!ok) { try { proc.Kill(); } catch {} }
                    if (mergeErr) { so = so + se; se = ""; }
                    byte[] ob = Encoding.UTF8.GetBytes(so);
                    byte[] eb = Encoding.UTF8.GetBytes(se);
                    if (13 + ob.Length + eb.Length > respMax) return -1;
                    PutU32(mem, respP + 0, (uint)(ok ? proc.ExitCode : 124));
                    mem[respP + 4] = (byte)(ok ? 0 : 1);
                    PutU32(mem, respP + 5, (uint)ob.Length);
                    Buffer.BlockCopy(ob, 0, mem, respP + 9, ob.Length);
                    PutU32(mem, respP + 9 + ob.Length, (uint)eb.Length);
                    Buffer.BlockCopy(eb, 0, mem, respP + 13 + ob.Length, eb.Length);
                    return 13 + ob.Length + eb.Length;
                }
            }
            case 11: { // NET
                if (reqN < 1) return -1;
                if (reqN >= 2 && mem[reqP] == 0) {
                    string host = Encoding.UTF8.GetString(mem, reqP + 1, reqN - 1);
                    var addrs = Dns.GetHostAddresses(host);
                    var sb = new StringBuilder();
                    foreach (var a in addrs) sb.Append(a.ToString()).Append('\n');
                    byte[] rb = Encoding.UTF8.GetBytes(sb.ToString());
                    if (rb.Length > respMax) return -1;
                    Buffer.BlockCopy(rb, 0, mem, respP, rb.Length);
                    return rb.Length;
                }
                return -1;
            }
            case 12: { // TTY
                if (reqN >= 5 && mem[reqP] == 0 && respMax >= 4) {
                    int fd = (int)GetU32(mem, reqP + 1);
                    bool tty = (fd == 0) ? !Console.IsInputRedirected : ((fd == 1) ? !Console.IsOutputRedirected : !Console.IsErrorRedirected);
                    PutU32(mem, respP, tty ? 1U : 0U);
                    return 4;
                }
                return -1;
            }
            default:
                return -1;
            }
        } catch {
            return -1;
        }
    }
}
'@

if (-not ('ShimuWinHost' -as [type])) { Add-Type -TypeDefinition $shimuWinHostCs -Language CSharp }
if ('ShivmRunner' -as [type]) {
    [ShivmRunner]::HostOp = [Delegate]::CreateDelegate(
        [ShivmRunner].GetField('HostOp').FieldType,
        [ShimuWinHost].GetMethod('HostOp')
    )
}
