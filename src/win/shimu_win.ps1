# ============================================================================
# shimu Windows Stock Host Bootstrap & Native .NET C# Runtime (Zero Git Bash)
# Runs via Windows built-in powershell.exe -NoProfile -ExecutionPolicy Bypass
# ============================================================================
param([Parameter(ValueFromRemainingArguments=$true)][string[]]$CliArgs)
$ErrorActionPreference = "Stop"

if ((-not $CliArgs -or $CliArgs.Count -eq 0) -and $env:SHIMU_RAW_ARGS) {
  $parsed = New-Object System.Collections.Generic.List[string]
  $raw = $env:SHIMU_RAW_ARGS
  $cur = New-Object System.Text.StringBuilder
  $inQ = $false
  $hasTok = $false
  for ($i = 0; $i -lt $raw.Length; $i++) {
    $ch = $raw[$i]
    if ($ch -eq '\' -and ($i + 1) -lt $raw.Length -and $raw[$i + 1] -eq '"') {
      [void]$cur.Append('"'); $i++; $hasTok = $true
    } elseif ($ch -eq '"') {
      $inQ = -not $inQ; $hasTok = $true
    } elseif ((-not $inQ) -and ($ch -eq ' ' -or $ch -eq "`t")) {
      if ($hasTok) { $parsed.Add($cur.ToString()); [void]$cur.Clear(); $hasTok = $false }
    } else {
      [void]$cur.Append($ch); $hasTok = $true
    }
  }
  if ($hasTok) { $parsed.Add($cur.ToString()) }
  $CliArgs = $parsed.ToArray()
}
if (-not $CliArgs) { $CliArgs = @() }

$SelfPath = $env:SHIMU_SELF
if (-not $SelfPath) { $SelfPath = Join-Path (Get-Location) "shimu.cmd" }
$SelfDir = Split-Path -Parent $SelfPath
$BuildId = "@@SHIMU_BUILD_ID@@"

$ForceWin = $false
$ForceWeb = $false
$ForcePure = $false
foreach ($a in $CliArgs) {
  if ($a -eq "--win-native") { $ForceWin = $true }
  elseif ($a -eq "--web") { $ForceWeb = $true }
  elseif ($a -eq "--pure-sh") { $ForcePure = $true }
  elseif ($a -eq "--" -or (-not $a.StartsWith("-"))) { break }
}

# 1. --web (or double-clicked with no args and no redirected stdin): open offline Browser Studio
if ($ForceWeb -or ($CliArgs.Count -eq 0 -and -not [Console]::IsInputRedirected -and $env:PROMPT -eq $null)) {
  $tmpHtml = Join-Path ([IO.Path]::GetTempPath()) "shimu_studio.html"
  Copy-Item -LiteralPath $SelfPath -Destination $tmpHtml -Force
  Start-Process $tmpHtml
  exit 0
}

# 2. Matching native C99 accelerator (shimu-native.exe)
if (-not $ForceWin -and -not $ForcePure) {
  $cand = @(
    (Join-Path $SelfDir "shimu-native.exe"),
    (Join-Path $env:USERPROFILE ".local\bin\shimu-native.exe")
  )
  foreach ($nb in $cand) {
    if (Test-Path -LiteralPath $nb) {
      $idFile = "$nb.id"
      $ok = $true
      if (Test-Path -LiteralPath $idFile) {
        $gotId = (Get-Content -LiteralPath $idFile -TotalCount 1).Trim()
        if ($gotId -ne $BuildId) { $ok = $false }
      }
      if ($ok) {
        & $nb @CliArgs
        exit $LASTEXITCODE
      }
    }
  }
}

# 3. Delegate to POSIX sh if present on Windows (Git Bash / MSYS2 / Cygwin) unless --win-native
if (-not $ForceWin) {
  $shCmd = Get-Command sh.exe -ErrorAction SilentlyContinue
  if ($shCmd) {
    & $shCmd.Source $SelfPath @CliArgs
    exit $LASTEXITCODE
  }
}

# 4. Stock naked Windows (zero Git Bash, zero GCC): compile plain-text C# runtime in memory via built-in .NET
$FilteredArgs = @($CliArgs | Where-Object { $_ -ne "--win-native" })

$CsSource = @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;

public static class ShimuWinRt {
  [StructLayout(LayoutKind.Sequential)]
  private struct W32Rect { public int Left, Top, Right, Bottom; }
  [StructLayout(LayoutKind.Sequential)]
  private struct W32Pt { public int X, Y; }
  [StructLayout(LayoutKind.Sequential)]
  private struct W32Msg { public IntPtr hwnd; public uint message; public UIntPtr wParam; public IntPtr lParam; public uint time; public W32Pt pt; }
  [StructLayout(LayoutKind.Sequential)]
  private struct W32BmiHdr { public uint biSize; public int biWidth; public int biHeight; public ushort biPlanes; public ushort biBitCount; public uint biCompression; public uint biSizeImage; public int biXPelsPerMeter; public int biYPelsPerMeter; public uint biClrUsed; public uint biClrImportant; }
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Ansi)]
  private struct W32WndClass { public uint style; public W32WndProc lpfnWndProc; public int cbClsExtra; public int cbWndExtra; public IntPtr hInstance; public IntPtr hIcon; public IntPtr hCursor; public IntPtr hbrBackground; public string lpszMenuName; public string lpszClassName; }
  private delegate IntPtr W32WndProc(IntPtr hWnd, uint msg, UIntPtr wParam, IntPtr lParam);

  [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] private static extern IntPtr GetModuleHandleA(string lpModuleName);
  [DllImport("user32.dll", CharSet = CharSet.Ansi)] private static extern ushort RegisterClassA(ref W32WndClass lpWndClass);
  [DllImport("user32.dll", CharSet = CharSet.Ansi)] private static extern IntPtr CreateWindowExA(uint exStyle, string cls, string title, uint style, int x, int y, int w, int h, IntPtr parent, IntPtr menu, IntPtr inst, IntPtr param);
  [DllImport("user32.dll")] private static extern IntPtr DefWindowProcA(IntPtr hWnd, uint msg, UIntPtr wParam, IntPtr lParam);
  [DllImport("user32.dll")] private static extern bool AdjustWindowRect(ref W32Rect lpRect, uint style, bool menu);
  [DllImport("user32.dll")] private static extern IntPtr GetDC(IntPtr hWnd);
  [DllImport("user32.dll")] private static extern int ReleaseDC(IntPtr hWnd, IntPtr hDC);
  [DllImport("user32.dll")] private static extern bool DestroyWindow(IntPtr hWnd);
  [DllImport("user32.dll", CharSet = CharSet.Ansi)] private static extern bool SetWindowTextA(IntPtr hWnd, string text);
  [DllImport("user32.dll")] private static extern bool PeekMessageA(out W32Msg lpMsg, IntPtr hWnd, uint fMin, uint fMax, uint rem);
  [DllImport("user32.dll")] private static extern bool TranslateMessage(ref W32Msg lpMsg);
  [DllImport("user32.dll")] private static extern IntPtr DispatchMessageA(ref W32Msg lpMsg);
  [DllImport("gdi32.dll")] private static extern int StretchDIBits(IntPtr hdc, int dx, int dy, int dw, int dh, int sx, int sy, int sw, int sh, byte[] bits, ref W32BmiHdr bmi, uint usage, uint rop);

  [StructLayout(LayoutKind.Sequential, Pack = 1)]
  private struct W32WaveFmtEx { public ushort wFormatTag, nChannels; public uint nSamplesPerSec, nAvgBytesPerSec; public ushort nBlockAlign, wBitsPerSample, cbSize; }
  [StructLayout(LayoutKind.Sequential)]
  private struct W32WaveHdr { public IntPtr lpData; public uint dwBufferLength, dwBytesRecorded; public UIntPtr dwUser; public uint dwFlags, dwLoops; public IntPtr lpNext; public UIntPtr reserved; }
  [DllImport("winmm.dll")] private static extern uint waveOutOpen(out IntPtr phwo, uint uDeviceID, ref W32WaveFmtEx pwfx, UIntPtr dwCallback, UIntPtr dwInstance, uint fdwOpen);
  [DllImport("winmm.dll")] private static extern uint waveOutPrepareHeader(IntPtr hwo, IntPtr pwh, uint cbwh);
  [DllImport("winmm.dll")] private static extern uint waveOutWrite(IntPtr hwo, IntPtr pwh, uint cbwh);
  [DllImport("winmm.dll")] private static extern uint waveOutUnprepareHeader(IntPtr hwo, IntPtr pwh, uint cbwh);
  [DllImport("winmm.dll")] private static extern uint waveOutReset(IntPtr hwo);
  [DllImport("winmm.dll")] private static extern uint waveOutClose(IntPtr hwo);

  private sealed class AudioStream {
    public int Id, Rate, Channels; public string Backend;
    public long SamplesWritten, Peak;
    public IntPtr Hwo;
    public GCHandle[] DataPins = new GCHandle[4];
    public GCHandle[] HdrPins = new GCHandle[4];
    public W32WaveHdr[] Hdrs = new W32WaveHdr[4];
    public bool[] Used = new bool[4];
    public int Next;
  }

  private sealed class GfxFb { public int Id, W, H; public uint[] Px; }
  private sealed class GfxWin {
    public int Id, W, H, Btns; public string Backend, Title;
    public IntPtr Hwnd, Hdc;
    public Queue<Val> Evq = new Queue<Val>();
  }
  private static readonly byte[,] GfxFont = new byte[95, 8] {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},{0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00},{0x66,0x66,0x24,0x00,0x00,0x00,0x00,0x00},{0x36,0x36,0x7F,0x36,0x7F,0x36,0x36,0x00},
    {0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0x00},{0x00,0x63,0x33,0x18,0x0C,0x66,0x63,0x00},{0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0x00},{0x18,0x18,0x0C,0x00,0x00,0x00,0x00,0x00},
    {0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0x00},{0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0x00},{0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00},{0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x0C},{0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00},{0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00},{0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0x00},
    {0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0x00},{0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0x00},{0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0x00},{0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0x00},
    {0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0x00},{0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0x00},{0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0x00},{0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0x00},
    {0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0x00},{0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0x00},{0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x00},{0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x0C},
    {0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0x00},{0x00,0x00,0x7E,0x00,0x00,0x7E,0x00,0x00},{0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00},{0x1E,0x33,0x30,0x18,0x0C,0x00,0x0C,0x00},
    {0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0x00},{0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0x00},{0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0x00},{0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0x00},
    {0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0x00},{0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0x00},{0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0x00},{0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0x00},
    {0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0x00},{0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},{0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0x00},{0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0x00},
    {0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0x00},{0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0x00},{0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0x00},{0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0x00},
    {0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0x00},{0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0x00},{0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0x00},{0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0x00},
    {0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},{0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0x00},{0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0x00},{0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00},
    {0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0x00},{0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0x00},{0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0x00},{0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0x00},
    {0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0x00},{0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0x00},{0x08,0x1C,0x36,0x63,0x00,0x00,0x00,0x00},{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF},
    {0x0C,0x0C,0x18,0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x1E,0x30,0x3E,0x33,0x6E,0x00},{0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0x00},{0x00,0x00,0x1E,0x33,0x03,0x33,0x1E,0x00},
    {0x38,0x30,0x30,0x3E,0x33,0x33,0x6E,0x00},{0x00,0x00,0x1E,0x33,0x3F,0x03,0x1E,0x00},{0x1C,0x36,0x06,0x0F,0x06,0x06,0x0F,0x00},{0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x1F},
    {0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0x00},{0x0C,0x00,0x0E,0x0C,0x0C,0x0C,0x1E,0x00},{0x30,0x00,0x30,0x30,0x30,0x33,0x33,0x1E},{0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0x00},
    {0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},{0x00,0x00,0x33,0x7F,0x7F,0x6B,0x63,0x00},{0x00,0x00,0x1F,0x33,0x33,0x33,0x33,0x00},{0x00,0x00,0x1E,0x33,0x33,0x33,0x1E,0x00},
    {0x00,0x00,0x3B,0x66,0x66,0x3E,0x06,0x0F},{0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x78},{0x00,0x00,0x3B,0x6E,0x66,0x06,0x0F,0x00},{0x00,0x00,0x3E,0x03,0x1E,0x30,0x1F,0x00},
    {0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0x00},{0x00,0x00,0x33,0x33,0x33,0x33,0x6E,0x00},{0x00,0x00,0x33,0x33,0x33,0x1E,0x0C,0x00},{0x00,0x00,0x63,0x6B,0x7F,0x7F,0x36,0x00},
    {0x00,0x00,0x63,0x36,0x1C,0x36,0x63,0x00},{0x00,0x00,0x33,0x33,0x33,0x3E,0x30,0x1F},{0x00,0x00,0x3F,0x19,0x0C,0x26,0x3F,0x00},{0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0x00},
    {0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00},{0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0x00},{0x6E,0x3B,0x00,0x00,0x00,0x00,0x00,0x00}
  };
  private static readonly byte[,] GfxFont5 = new byte[95, 8] {
    {0,0,0,0,0,0,0,0}, {4,4,4,4,4,0,4,0}, {10,10,0,0,0,0,0,0}, {10,31,10,10,31,10,0,0},
    {4,30,5,14,20,15,4,0}, {19,11,4,2,25,24,0,0}, {6,9,6,21,9,9,14,0}, {4,4,2,0,0,0,0,0},
    {8,4,2,2,2,4,8,0}, {2,4,8,8,8,4,2,0}, {0,10,14,31,14,10,0,0}, {0,4,4,31,4,4,0,0},
    {0,0,0,0,0,4,4,2}, {0,0,0,15,0,0,0,0}, {0,0,0,0,0,4,4,0}, {16,8,8,4,2,2,1,0},
    {14,25,21,21,19,17,14,0}, {4,6,4,4,4,4,14,0}, {14,17,16,12,2,1,31,0}, {14,17,16,12,16,17,14,0},
    {8,12,10,9,31,8,8,0}, {31,1,15,16,16,17,14,0}, {14,1,15,17,17,17,14,0}, {31,16,8,4,2,2,2,0},
    {14,17,17,14,17,17,14,0}, {14,17,17,30,16,8,14,0}, {0,4,4,0,4,4,0,0}, {0,4,4,0,4,4,2,0},
    {8,4,2,1,2,4,8,0}, {0,0,31,0,31,0,0,0}, {2,4,8,16,8,4,2,0}, {14,17,16,12,4,0,4,0},
    {14,17,29,21,29,1,14,0}, {14,17,17,31,17,17,17,0}, {15,17,17,15,17,17,15,0}, {14,17,1,1,1,17,14,0},
    {7,9,17,17,17,9,7,0}, {31,1,1,15,1,1,31,0}, {31,1,1,15,1,1,1,0}, {14,17,1,29,17,17,14,0},
    {17,17,17,31,17,17,17,0}, {14,4,4,4,4,4,14,0}, {28,8,8,8,9,9,6,0}, {17,9,5,3,5,9,17,0},
    {1,1,1,1,1,1,31,0}, {17,27,21,21,17,17,17,0}, {17,19,21,25,17,17,17,0}, {14,17,17,17,17,17,14,0},
    {15,17,17,15,1,1,1,0}, {14,17,17,17,21,9,14,16}, {15,17,17,15,5,9,17,0}, {14,17,1,14,16,17,14,0},
    {31,4,4,4,4,4,4,0}, {17,17,17,17,17,17,14,0}, {17,17,17,17,17,10,4,0}, {17,17,17,21,21,27,17,0},
    {17,17,10,4,10,17,17,0}, {17,17,10,4,4,4,4,0}, {31,16,8,4,2,1,31,0}, {14,2,2,2,2,2,14,0},
    {1,2,2,4,8,8,16,0}, {14,8,8,8,8,8,14,0}, {4,10,17,0,0,0,0,0}, {0,0,0,0,0,0,31,0},
    {2,4,0,0,0,0,0,0}, {0,0,14,16,30,17,30,0}, {1,1,15,17,17,17,15,0}, {0,0,14,1,1,17,14,0},
    {16,16,30,17,17,17,30,0}, {0,0,14,17,31,1,14,0}, {12,2,15,2,2,2,2,0}, {0,0,30,17,17,30,16,14},
    {1,1,15,17,17,17,17,0}, {4,0,4,4,4,4,4,0}, {8,0,8,8,8,9,9,6}, {1,1,9,5,3,5,9,0},
    {4,4,4,4,4,4,12,0}, {0,0,11,21,21,21,17,0}, {0,0,15,17,17,17,17,0}, {0,0,14,17,17,17,14,0},
    {0,0,15,17,17,15,1,1}, {0,0,30,17,17,30,16,16}, {0,0,13,19,1,1,1,0}, {0,0,30,1,14,16,15,0},
    {2,2,15,2,2,18,12,0}, {0,0,17,17,17,17,30,0}, {0,0,17,17,17,10,4,0}, {0,0,17,21,21,21,10,0},
    {0,0,17,10,4,10,17,0}, {0,0,17,17,17,30,16,14}, {0,0,31,8,4,2,31,0}, {12,2,2,1,2,2,12,0},
    {4,4,4,4,4,4,4,0}, {6,8,8,16,8,8,6,0}, {2,21,8,0,0,0,0,0},
  };
  private static GfxWin _activeW32 = null;
  private static W32WndProc _w32Proc = null;
  private static IntPtr W32Proc(IntPtr hwnd, uint msg, UIntPtr wp, IntPtr lp) {
    var w = _activeW32;
    if (msg == 0x0010 || msg == 0x0002) {
      if (w != null) { var m = new Dictionary<string, Val>(StringComparer.Ordinal); m["type"] = MkStr("close"); w.Evq.Enqueue(MkMap(m)); }
      return IntPtr.Zero;
    }
    if (w != null && (msg == 0x0200 || msg == 0x0201 || msg == 0x0202 || msg == 0x0204 || msg == 0x0205 || msg == 0x0207 || msg == 0x0208 || msg == 0x020A)) {
      long l = lp.ToInt64(); int x = (short)(l & 0xFFFF), y = (short)((l >> 16) & 0xFFFF);
      int btn = 0; string act = w.Btns != 0 ? "drag" : "move";
      if (msg == 0x0201) { w.Btns |= 1; btn = 1; act = "down"; }
      else if (msg == 0x0202) { w.Btns &= ~1; btn = 1; act = "up"; }
      else if (msg == 0x0207) { w.Btns |= 2; btn = 2; act = "down"; }
      else if (msg == 0x0208) { w.Btns &= ~2; btn = 2; act = "up"; }
      else if (msg == 0x0204) { w.Btns |= 4; btn = 3; act = "down"; }
      else if (msg == 0x0205) { w.Btns &= ~4; btn = 3; act = "up"; }
      else if (msg == 0x020A) { short d = (short)((wp.ToUInt64() >> 16) & 0xFFFF); act = d >= 0 ? "wheel-up" : "wheel-down"; }
      var m = new Dictionary<string, Val>(StringComparer.Ordinal);
      m["type"] = MkStr("mouse"); m["action"] = MkStr(act); m["button"] = MkInt(btn); m["buttons"] = MkInt(w.Btns);
      m["x"] = MkInt(x); m["y"] = MkInt(y); m["ctrl"] = VFalse; m["alt"] = VFalse; m["shift"] = VFalse;
      w.Evq.Enqueue(MkMap(m));
      return IntPtr.Zero;
    }
    if (w != null && (msg == 0x0100 || msg == 0x0101)) {
      ulong vk = wp.ToUInt64(); string k = vk == 13 ? "enter" : vk == 27 ? "escape" : vk == 32 ? "space" : vk == 8 ? "backspace" : vk == 9 ? "tab" : (vk >= 32 && vk <= 126 ? ((char)char.ToLowerInvariant((char)vk)).ToString() : "vk-" + vk);
      var m = new Dictionary<string, Val>(StringComparer.Ordinal);
      m["type"] = MkStr("key"); m["action"] = MkStr(msg == 0x0100 ? "down" : "up"); m["key"] = MkStr(k);
      m["text"] = MkStr(k == "space" ? " " : (k.Length == 1 ? k : "")); m["code"] = MkInt(k == "space" ? 32 : (k.Length == 1 ? (long)k[0] : 0));
      m["ctrl"] = VFalse; m["alt"] = VFalse; m["shift"] = VFalse;
      w.Evq.Enqueue(MkMap(m));
      return IntPtr.Zero;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
  }
  private static uint GfxParseColor(Val v) {
    if (v == null) return 0x000000FFu;
    if (v.T == "int") return (v.I >= 0 && v.I <= 0xFFFFFF) ? (((uint)v.I << 8) | 0xFFu) : (uint)(v.I & 0xFFFFFFFFL);
    if (v.T == "str") {
      string s = v.S;
      if (s.StartsWith("#")) {
        string h = s.Substring(1);
        if (h.Length == 3 || h.Length == 4) {
          uint r = Convert.ToUInt32(h.Substring(0, 1), 16) * 17u, g = Convert.ToUInt32(h.Substring(1, 1), 16) * 17u, b = Convert.ToUInt32(h.Substring(2, 1), 16) * 17u;
          uint a = h.Length == 4 ? Convert.ToUInt32(h.Substring(3, 1), 16) * 17u : 255u;
          return (r << 24) | (g << 16) | (b << 8) | a;
        }
        if (h.Length == 6) return (Convert.ToUInt32(h, 16) << 8) | 0xFFu;
        if (h.Length == 8) return Convert.ToUInt32(h, 16);
      }
      string lo = s.ToLowerInvariant();
      if (lo == "transparent" || lo == "none") return 0u;
      if (lo == "black") return 0x000000FFu; if (lo == "white") return 0xFFFFFFFFu;
      if (lo == "red") return 0xFF0000FFu; if (lo == "green") return 0x008000FFu;
      if (lo == "lime") return 0x00FF00FFu; if (lo == "blue") return 0x0000FFFFu;
      if (lo == "yellow") return 0xFFFF00FFu; if (lo == "cyan") return 0x00FFFFFFu;
      if (lo == "magenta") return 0xFF00FFFFu; if (lo == "gray" || lo == "grey") return 0x808080FFu;
      if (lo == "silver") return 0xC0C0C0FFu; if (lo == "tkgray" || lo == "tk-gray") return 0xD9D9D9FFu;
      if (lo == "navy") return 0x000080FFu; if (lo == "orange") return 0xFFA500FFu; if (lo == "purple") return 0x800080FFu;
    }
    throw new Exception("gfx: invalid color");
  }
  private static void GfxPut(GfxFb fb, int x, int y, uint src) {
    if (x < 0 || y < 0 || x >= fb.W || y >= fb.H) return;
    uint sa = src & 255u; if (sa == 0u) return;
    int idx = y * fb.W + x;
    if (sa == 255u) { fb.Px[idx] = src; return; }
    uint dst = fb.Px[idx], ia = 255u - sa;
    uint rr = (((src >> 24) & 255u) * sa + ((dst >> 24) & 255u) * ia) / 255u;
    uint rg = (((src >> 16) & 255u) * sa + ((dst >> 16) & 255u) * ia) / 255u;
    uint rb = (((src >> 8) & 255u) * sa + ((dst >> 8) & 255u) * ia) / 255u;
    uint ra = Math.Min(255u, sa + ((dst & 255u) * ia) / 255u);
    fb.Px[idx] = (rr << 24) | (rg << 16) | (rb << 8) | ra;
  }
  private static void GfxFillRect(GfxFb fb, int x, int y, int w, int h, uint c) {
    if (w <= 0 || h <= 0) return;
    int x0 = Math.Max(0, x), y0 = Math.Max(0, y), x1 = Math.Min(fb.W, x + w), y1 = Math.Min(fb.H, y + h);
    for (int ry = y0; ry < y1; ry++) for (int rx = x0; rx < x1; rx++) GfxPut(fb, rx, ry, c);
  }
  private static void GfxLine(GfxFb fb, int x0, int y0, int x1, int y1, uint c, int th) {
    th = Math.Max(1, th);
    int dx = Math.Abs(x1 - x0), dy = Math.Abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx - dy, half = th / 2;
    for (;;) {
      if (th == 1) GfxPut(fb, x0, y0, c); else GfxFillRect(fb, x0 - half, y0 - half, th, th, c);
      if (x0 == x1 && y0 == y1) break;
      int e2 = err * 2;
      if (e2 > -dy) { err -= dy; x0 += sx; }
      if (e2 < dx)  { err += dx; y0 += sy; }
    }
  }
  public sealed class Val {
    public string T;
    public bool B;
    public long I;
    public string S;
    public List<Val> L;
    public Dictionary<string, Val> M;
    public Func<List<Val>, Env, Val> Builtin;
    public List<string> Params;
    public List<Val> Body;
    public Env Closure;
    public string Name;
  }

  public sealed class Env {
    public Env Parent;
    public Dictionary<string, Val> Bind = new Dictionary<string, Val>(StringComparer.Ordinal);
    public Env(Env p) { Parent = p; }
    public Val Get(string k) {
      for (Env e = this; e != null; e = e.Parent) {
        Val v;
        if (e.Bind.TryGetValue(k, out v)) return v;
      }
      return null;
    }
    public bool Set(string k, Val v) {
      for (Env e = this; e != null; e = e.Parent) {
        if (e.Bind.ContainsKey(k)) { e.Bind[k] = v; return true; }
      }
      return false;
    }
  }

  static readonly Val VNil = new Val { T = "nil" };
  static readonly Val VTrue = new Val { T = "bool", B = true };
  static readonly Val VFalse = new Val { T = "bool", B = false };
  static Val MkBool(bool b) { return b ? VTrue : VFalse; }
  static Val MkInt(long n) { return new Val { T = "int", I = n }; }
  static Val MkStr(string s) { return new Val { T = "str", S = s ?? "" }; }
  static Val MkSym(string s) { return new Val { T = "sym", S = s }; }
  static Val MkList(List<Val> xs) { return new Val { T = "list", L = xs }; }
  static Val MkMap(Dictionary<string, Val> m) { return new Val { T = "map", M = m }; }
  static bool Truthy(Val v) { return !(v.T == "nil" || (v.T == "bool" && !v.B)); }

  static string EscStr(string s) {
    var sb = new StringBuilder("\"");
    foreach (char c in s) {
      if (c == '\\') sb.Append("\\\\");
      else if (c == '"') sb.Append("\\\"");
      else if (c == '\n') sb.Append("\\n");
      else if (c == '\t') sb.Append("\\t");
      else if (c == '\r') sb.Append("\\r");
      else sb.Append(c);
    }
    sb.Append('"');
    return sb.ToString();
  }

  public static string ValStr(Val v, bool repr) {
    if (v.T == "nil") return "nil";
    if (v.T == "bool") return v.B ? "true" : "false";
    if (v.T == "int") return v.I.ToString();
    if (v.T == "str") return repr ? EscStr(v.S) : v.S;
    if (v.T == "sym") return v.S;
    if (v.T == "list") {
      var parts = new List<string>(v.L.Count);
      foreach (var x in v.L) parts.Add(ValStr(x, true));
      return "(" + string.Join(" ", parts) + ")";
    }
    if (v.T == "map") {
      var parts = new List<string>(v.M.Count);
      foreach (var kv in v.M) parts.Add(EscStr(kv.Key) + " " + ValStr(kv.Value, true));
      return "{" + string.Join(" ", parts) + "}";
    }
    return "<" + v.T + " " + (v.Name ?? "anon") + ">";
  }

  public static string ValJson(Val v) {
    if (v.T == "nil") return "null";
    if (v.T == "bool") return v.B ? "true" : "false";
    if (v.T == "int") return v.I.ToString();
    if (v.T == "str" || v.T == "sym") return EscStr(v.S);
    if (v.T == "list") {
      var parts = new List<string>(v.L.Count);
      foreach (var x in v.L) parts.Add(ValJson(x));
      return "[" + string.Join(",", parts) + "]";
    }
    if (v.T == "map") {
      var parts = new List<string>(v.M.Count);
      foreach (var kv in v.M) parts.Add(EscStr(kv.Key) + ":" + ValJson(kv.Value));
      return "{" + string.Join(",", parts) + "}";
    }
    return EscStr(ValStr(v, false));
  }

  static bool DeepEq(Val a, Val b) {
    if (ReferenceEquals(a, b)) return true;
    if (a.T != b.T) return false;
    if (a.T == "nil") return true;
    if (a.T == "bool") return a.B == b.B;
    if (a.T == "int") return a.I == b.I;
    if (a.T == "str" || a.T == "sym") return a.S == b.S;
    if (a.T == "list") {
      if (a.L.Count != b.L.Count) return false;
      for (int i = 0; i < a.L.Count; i++) if (!DeepEq(a.L[i], b.L[i])) return false;
      return true;
    }
    if (a.T == "map") {
      if (a.M.Count != b.M.Count) return false;
      foreach (var kv in a.M) {
        Val bv;
        if (!b.M.TryGetValue(kv.Key, out bv) || !DeepEq(kv.Value, bv)) return false;
      }
      return true;
    }
    return false;
  }

  static List<Val> Parse(string src) {
    int i = 0, len = src.Length, line = 1;
    if (src.StartsWith("#!")) { while (i < len && src[i] != '\n') i++; }
    Action skipWs = () => {
      while (i < len) {
        char c = src[i];
        if (c == ' ' || c == '\t' || c == '\r') i++;
        else if (c == '\n') { i++; line++; }
        else if (c == ';') { while (i < len && src[i] != '\n') i++; }
        else break;
      }
    };
    Func<Val> parseForm = null;
    parseForm = () => {
      skipWs();
      if (i >= len) return null;
      char c = src[i];
      if (c == '(') {
        int sl = line; i++;
        var xs = new List<Val>();
        while (true) {
          skipWs();
          if (i >= len) throw new Exception("parse error (line " + sl + "): unclosed '('");
          if (src[i] == ')') { i++; return MkList(xs); }
          xs.Add(parseForm());
        }
      }
      if (c == ')') throw new Exception("parse error (line " + line + "): unexpected ')'");
      if (c == '\'') { i++; return MkList(new List<Val> { MkSym("quote"), parseForm() }); }
      if (c == '"') {
        int sl = line; i++;
        var sb = new StringBuilder();
        while (i < len) {
          char ch = src[i++];
          if (ch == '"') return MkStr(sb.ToString());
          if (ch == '\n') line++;
          if (ch == '\\') {
            if (i >= len) throw new Exception("parse error (line " + sl + "): unterminated escape");
            char e = src[i++];
            if (e == 'n') sb.Append('\n');
            else if (e == 't') sb.Append('\t');
            else if (e == 'r') sb.Append('\r');
            else sb.Append(e);
          } else sb.Append(ch);
        }
        throw new Exception("parse error (line " + sl + "): unterminated string");
      }
      int st = i;
      while (i < len && !char.IsWhiteSpace(src[i]) && "();\"'`,".IndexOf(src[i]) < 0) i++;
      string tok = src.Substring(st, i - st);
      if (tok == "nil") return VNil;
      if (tok == "true") return VTrue;
      if (tok == "false") return VFalse;
      long n;
      if (long.TryParse(tok, out n)) return MkInt(n);
      return MkSym(tok);
    };
    var outList = new List<Val>();
    while (true) {
      skipWs();
      if (i >= len) break;
      outList.Add(parseForm());
    }
    return outList;
  }

  static Val ParseJson(string s) {
    int i = 0, n = s.Length;
    Action ws = () => { while (i < n && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++; };
    Func<string> pstr = () => {
      i++; var sb = new StringBuilder();
      while (i < n) {
        char c = s[i++];
        if (c == '"') return sb.ToString();
        if (c == '\\' && i < n) {
          char e = s[i++];
          if (e == 'n') sb.Append('\n'); else if (e == 't') sb.Append('\t');
          else if (e == 'r') sb.Append('\r'); else sb.Append(e);
        } else sb.Append(c);
      }
      throw new Exception("json/parse: unterminated string");
    };
    Func<Val> pv = null;
    pv = () => {
      ws(); if (i >= n) throw new Exception("json/parse: unexpected EOF");
      char c = s[i];
      if (c == '"') return MkStr(pstr());
      if (c == '[') {
        i++; ws(); var xs = new List<Val>();
        if (i < n && s[i] == ']') { i++; return MkList(xs); }
        while (true) { xs.Add(pv()); ws(); if (i < n && s[i] == ',') { i++; continue; } if (i < n && s[i] == ']') { i++; return MkList(xs); } throw new Exception("json/parse: expected ']'"); }
      }
      if (c == '{') {
        i++; ws(); var m = new Dictionary<string, Val>(StringComparer.Ordinal);
        if (i < n && s[i] == '}') { i++; return MkMap(m); }
        while (true) { ws(); string k = pstr(); ws(); if (i >= n || s[i++] != ':') throw new Exception("json/parse: expected ':'"); m[k] = pv(); ws(); if (i < n && s[i] == ',') { i++; continue; } if (i < n && s[i] == '}') { i++; return MkMap(m); } throw new Exception("json/parse: expected '}'"); }
      }
      if (s.Substring(i).StartsWith("true")) { i += 4; return VTrue; }
      if (s.Substring(i).StartsWith("false")) { i += 5; return VFalse; }
      if (s.Substring(i).StartsWith("null")) { i += 4; return VNil; }
      int st = i;
      while (i < n && "0123456789-+.eE".IndexOf(s[i]) >= 0) i++;
      string num = s.Substring(st, i - st);
      long lv; if (long.TryParse(num, out lv)) return MkInt(lv);
      return MkStr(num);
    };
    return pv();
  }

  static string BytesHex(byte[] b) {
    var sb = new StringBuilder(b.Length * 2);
    foreach (byte x in b) sb.Append(x.ToString("x2"));
    return sb.ToString();
  }

  public static int RunCli(string[] args, string buildId) {
    bool jsonOut = false, checkOnly = false, isMd = false, printLast = false;
    string mode = "auto", code = "", file = "", fsRoot = "";
    HashSet<string> allow = null;
    var deny = new HashSet<string>(StringComparer.Ordinal);
    var scriptArgs = new List<Val>();

    for (int i = 0; i < args.Length; i++) {
      string a = args[i];
      if (a == "--json") jsonOut = true;
      else if (a == "--check") checkOnly = true;
      else if (a == "--md") isMd = true;
      else if (a == "--version") { Console.WriteLine("shimu 0.2.0 (runtime: windows-dotnet)"); return 0; }
      else if (a == "--build-id") { Console.WriteLine(buildId); return 0; }
      else if (a == "-h" || a == "--help") {
        Console.WriteLine("shimu 0.2.0 (runtime: windows-dotnet — stock Windows, zero Git Bash)");
        Console.WriteLine("Usage: shimu.cmd [options] [file.shimu | -] [args...]");
        Console.WriteLine("       shimu.cmd [options] -e|-p <code> [args...]");
        Console.WriteLine("       shimu.cmd --web   (launch offline Browser Studio)");
        return 0;
      } else if (a == "-e" && i + 1 < args.Length) { mode = "eval"; code = args[++i]; }
      else if (a == "-p" && i + 1 < args.Length) { mode = "eval"; printLast = true; code = args[++i]; }
      else if (a == "--allow" && i + 1 < args.Length) {
        var next = new HashSet<string>(StringComparer.Ordinal);
        foreach (var c in args[++i].Split(',')) if (!string.IsNullOrEmpty(c)) next.Add(c.Trim());
        if (allow == null) allow = next; else allow.IntersectWith(next);
      } else if (a == "--deny" && i + 1 < args.Length) {
        foreach (var c in args[++i].Split(',')) if (!string.IsNullOrEmpty(c)) deny.Add(c.Trim());
      } else if (a == "--fs-root" && i + 1 < args.Length) {
        string cand = Path.GetFullPath(args[++i]);
        if (!string.IsNullOrEmpty(fsRoot)) {
          string prevR = fsRoot.TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
          if (!cand.Equals(fsRoot, StringComparison.OrdinalIgnoreCase) && !cand.StartsWith(prevR, StringComparison.OrdinalIgnoreCase)) {
            Console.Error.WriteLine("shimu: --fs-root cannot widen existing jail");
            return 2;
          }
        }
        fsRoot = cand;
      } else if (a == "--caps") {
        Console.WriteLine("{\"core\":\"windows-dotnet\",\"fs-read\":\"builtin\",\"fs-write\":\"builtin\",\"crypto-hash\":\"builtin\",\"base64\":\"builtin\",\"env\":\"builtin\",\"gui\":\"win32\"}");
        return 0;
      } else if (a == "--") {
        if (mode == "auto" && i + 1 < args.Length) { mode = "file"; file = args[++i]; }
        for (int j = i + 1; j < args.Length; j++) scriptArgs.Add(MkStr(args[j]));
        break;
      } else if (mode == "auto" && a.StartsWith("-") && a != "-") {
        Console.Error.WriteLine("shimu: unknown option in windows-dotnet runtime: " + a);
        return 2;
      } else if (mode == "auto" && !a.StartsWith("-")) {
        mode = "file"; file = a;
        for (int j = i + 1; j < args.Length; j++) scriptArgs.Add(MkStr(args[j]));
        break;
      } else if (mode == "eval") {
        for (int j = i; j < args.Length; j++) scriptArgs.Add(MkStr(args[j]));
        break;
      }
    }

    Func<string, bool> capOk = (cap) => {
      if (cap == "core") return true;
      if (deny.Contains(cap)) return false;
      if (allow != null && !allow.Contains(cap)) return false;
      return true;
    };
    Action<string> reqCap = (cap) => { if (!capOk(cap)) throw new Exception("capability denied: " + cap); };
    Func<string, string> checkFsRoot = (p) => {
      string full = Path.GetFullPath(p);
      if (!string.IsNullOrEmpty(fsRoot)) {
        string r = fsRoot.TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
        if (!full.Equals(fsRoot, StringComparison.OrdinalIgnoreCase) && !full.StartsWith(r, StringComparison.OrdinalIgnoreCase))
          throw new Exception("path outside fs-root: " + p);
      }
      return full;
    };

    var outBuf = new StringBuilder();
    var root = new Env(null);
    Action<string, Func<List<Val>, Env, Val>> defB = (n, fn) => {
      root.Bind[n] = new Val { T = "builtin", Name = n, Builtin = fn };
    };

    defB("+", (xs, e) => { long a = 0; foreach (var x in xs) a = unchecked(a + x.I); return MkInt(a); });
    defB("-", (xs, e) => { if (xs.Count == 1) return MkInt(unchecked(-xs[0].I)); long a = xs[0].I; for (int k = 1; k < xs.Count; k++) a = unchecked(a - xs[k].I); return MkInt(a); });
    defB("*", (xs, e) => { long a = 1; foreach (var x in xs) a = unchecked(a * x.I); return MkInt(a); });
    defB("/", (xs, e) => { long a = xs[0].I; for (int k = 1; k < xs.Count; k++) a /= xs[k].I; return MkInt(a); });
    defB("%", (xs, e) => MkInt(xs[0].I % xs[1].I));
    defB("=", (xs, e) => { for (int k = 1; k < xs.Count; k++) if (!DeepEq(xs[0], xs[k])) return VFalse; return VTrue; });
    defB("!=", (xs, e) => MkBool(!DeepEq(xs[0], xs[1])));
    defB("<", (xs, e) => MkBool(xs[0].T == "int" ? xs[0].I < xs[1].I : string.CompareOrdinal(xs[0].S, xs[1].S) < 0));
    defB("<=", (xs, e) => MkBool(xs[0].T == "int" ? xs[0].I <= xs[1].I : string.CompareOrdinal(xs[0].S, xs[1].S) <= 0));
    defB(">", (xs, e) => MkBool(xs[0].T == "int" ? xs[0].I > xs[1].I : string.CompareOrdinal(xs[0].S, xs[1].S) > 0));
    defB(">=", (xs, e) => MkBool(xs[0].T == "int" ? xs[0].I >= xs[1].I : string.CompareOrdinal(xs[0].S, xs[1].S) >= 0));
    defB("not", (xs, e) => MkBool(!Truthy(xs[0])));
    defB("str", (xs, e) => { var sb = new StringBuilder(); foreach (var x in xs) sb.Append(ValStr(x, false)); return MkStr(sb.ToString()); });
    defB("println", (xs, e) => {
      var parts = new List<string>(xs.Count);
      foreach (var x in xs) parts.Add(ValStr(x, false));
      string ln = string.Join(" ", parts) + "\n";
      if (jsonOut) outBuf.Append(ln); else Console.Write(ln);
      return VNil;
    });
    defB("list", (xs, e) => MkList(new List<Val>(xs)));
    defB("len", (xs, e) => MkInt(xs[0].T == "list" ? xs[0].L.Count : xs[0].T == "map" ? xs[0].M.Count : Encoding.UTF8.GetByteCount(xs[0].S)));
    defB("nth", (xs, e) => xs[0].L[(int)xs[1].I]);
    defB("first", (xs, e) => xs[0].L.Count > 0 ? xs[0].L[0] : VNil);
    defB("rest", (xs, e) => MkList(xs[0].L.Count > 1 ? xs[0].L.GetRange(1, xs[0].L.Count - 1) : new List<Val>()));
    defB("map", (xs, e) => {
      var m = new Dictionary<string, Val>(StringComparer.Ordinal);
      for (int k = 0; k + 1 < xs.Count; k += 2) m[ValStr(xs[k], false)] = xs[k + 1];
      return MkMap(m);
    });
    defB("get", (xs, e) => { Val v; return xs[0].M.TryGetValue(ValStr(xs[1], false), out v) ? v : (xs.Count > 2 ? xs[2] : VNil); });
    defB("json/encode", (xs, e) => MkStr(ValJson(xs[0])));
    defB("json/parse", (xs, e) => ParseJson(xs[0].S));
    defB("list/sort", (xs, e) => {
      var res = new List<Val>(xs[0].L);
      res.Sort((a, b) => a.T == "int" && b.T == "int" ? a.I.CompareTo(b.I) : string.CompareOrdinal(ValStr(a, false), ValStr(b, false)));
      return MkList(res);
    });
    defB("hash/sha256", (xs, e) => { reqCap("crypto-hash"); using (var h = SHA256.Create()) return MkStr(BytesHex(h.ComputeHash(Encoding.UTF8.GetBytes(xs[0].S)))); });
    defB("hash/sha256-bytes", (xs, e) => {
      reqCap("crypto-hash");
      var b = new byte[xs[0].L.Count]; for (int i = 0; i < b.Length; i++) b[i] = (byte)(xs[0].L[i].I & 255);
      using (var h = SHA256.Create()) return MkStr(BytesHex(h.ComputeHash(b)));
    });
    defB("hash/sha512", (xs, e) => { reqCap("crypto-hash"); using (var h = SHA512.Create()) return MkStr(BytesHex(h.ComputeHash(Encoding.UTF8.GetBytes(xs[0].S)))); });
    defB("b64/encode", (xs, e) => { reqCap("base64"); return MkStr(Convert.ToBase64String(Encoding.UTF8.GetBytes(xs[0].S))); });
    defB("b64/decode", (xs, e) => { reqCap("base64"); return MkStr(Encoding.UTF8.GetString(Convert.FromBase64String(xs[0].S))); });
    defB("b64/encode-bytes", (xs, e) => {
      reqCap("base64");
      var b = new byte[xs[0].L.Count]; for (int i = 0; i < b.Length; i++) b[i] = (byte)(xs[0].L[i].I & 255);
      return MkStr(Convert.ToBase64String(b));
    });
    defB("b64/decode-bytes", (xs, e) => {
      reqCap("base64");
      var b = Convert.FromBase64String(xs[0].S); var l = new List<Val>(b.Length);
      for (int i = 0; i < b.Length; i++) l.Add(MkInt(b[i]));
      return MkList(l);
    });
    defB("hex/encode", (xs, e) => MkStr(BytesHex(Encoding.UTF8.GetBytes(xs[0].S))));
    defB("fs/read", (xs, e) => { reqCap("fs-read"); return MkStr(File.ReadAllText(checkFsRoot(xs[0].S), Encoding.UTF8)); });
    defB("fs/write", (xs, e) => { reqCap("fs-write"); File.WriteAllText(checkFsRoot(xs[0].S), xs[1].S, new UTF8Encoding(false)); return VTrue; });
    defB("fs/read-bytes", (xs, e) => {
      reqCap("fs-read"); var b = File.ReadAllBytes(checkFsRoot(xs[0].S)); var l = new List<Val>(b.Length);
      for (int i = 0; i < b.Length; i++) l.Add(MkInt(b[i]));
      return MkList(l);
    });
    defB("fs/write-bytes", (xs, e) => {
      reqCap("fs-write"); var b = new byte[xs[1].L.Count]; for (int i = 0; i < b.Length; i++) b[i] = (byte)(xs[1].L[i].I & 255);
      File.WriteAllBytes(checkFsRoot(xs[0].S), b); return VTrue;
    });
    defB("fs/exists?", (xs, e) => { reqCap("fs-read"); string p = checkFsRoot(xs[0].S); return MkBool(File.Exists(p) || Directory.Exists(p)); });
    defB("fs/file?", (xs, e) => { reqCap("fs-read"); return MkBool(File.Exists(checkFsRoot(xs[0].S))); });
    defB("fs/dir?", (xs, e) => { reqCap("fs-read"); return MkBool(Directory.Exists(checkFsRoot(xs[0].S))); });
    defB("fs/rm", (xs, e) => {
      reqCap("fs-write"); string p = checkFsRoot(xs[0].S);
      if (File.Exists(p)) File.Delete(p); else if (Directory.Exists(p)) Directory.Delete(p, true);
      return VTrue;
    });
    defB("path/basename", (xs, e) => MkStr(Path.GetFileName(xs[0].S.TrimEnd('/', '\\'))));
    defB("env/get", (xs, e) => { reqCap("env"); string v = Environment.GetEnvironmentVariable(xs[0].S); return v == null ? VNil : MkStr(v); });
    defB("sys/runtime", (xs, e) => MkStr("windows-dotnet"));
    defB("sys/os", (xs, e) => MkStr("windows"));
    defB("sys/pid", (xs, e) => MkInt(System.Diagnostics.Process.GetCurrentProcess().Id));
    var monoSw = System.Diagnostics.Stopwatch.StartNew();
    defB("sys/mono-ms", (xs, e) => MkInt(monoSw.ElapsedMilliseconds));
    defB("sys/sleep", (xs, e) => { int ms = (int)xs[0].I; if (ms > 0) System.Threading.Thread.Sleep(ms); return VNil; });
    defB("sys/exit", (xs, e) => { Environment.Exit(xs.Count >= 1 ? (int)xs[0].I : 0); return VNil; });
    defB("sys/which", (xs, e) => {
      reqCap("fs-read"); string cmd = xs[0].S;
      string pathEnv = Environment.GetEnvironmentVariable("PATH") ?? "";
      string[] exts = cmd.Contains(".") ? new[] { "" } : new[] { "", ".exe", ".cmd", ".bat" };
      foreach (var dir in pathEnv.Split(';')) {
        if (string.IsNullOrEmpty(dir)) continue;
        foreach (var ext in exts) {
          string full = Path.Combine(dir.Trim('"'), cmd + ext);
          if (File.Exists(full)) return MkStr(full);
        }
      }
      return VNil;
    });
    defB("sys/args", (xs, e) => MkList(scriptArgs));

    var winProcs = new Dictionary<int, System.Diagnostics.Process>();
    int winNextProc = 1;
    Func<List<Val>, System.Diagnostics.ProcessStartInfo> mkPsi = (argv) => {
      var psi = new System.Diagnostics.ProcessStartInfo {
        FileName = argv[0].S, UseShellExecute = false,
        RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true,
        CreateNoWindow = true
      };
      var sb = new StringBuilder();
      for (int k = 1; k < argv.Count; k++) {
        if (k > 1) sb.Append(' ');
        string a = ValStr(argv[k], false);
        if (a.Length == 0 || a.IndexOfAny(new[] { ' ', '\t', '"' }) >= 0) {
          sb.Append('"');
          int bs = 0;
          for (int ci = 0; ci < a.Length; ci++) {
            if (a[ci] == '\\') { bs++; }
            else if (a[ci] == '"') { sb.Append('\\', bs * 2 + 1).Append('"'); bs = 0; }
            else { if (bs > 0) { sb.Append('\\', bs); bs = 0; } sb.Append(a[ci]); }
          }
          if (bs > 0) sb.Append('\\', bs * 2);
          sb.Append('"');
        } else sb.Append(a);
      }
      psi.Arguments = sb.ToString();
      return psi;
    };
    defB("proc/run", (xs, e) => {
      reqCap("exec");
      var psi = mkPsi(xs[0].L);
      using (var p = System.Diagnostics.Process.Start(psi)) {
        p.StandardInput.Close();
        var errSb = new StringBuilder();
        p.ErrorDataReceived += (s, ev) => { if (ev.Data != null) errSb.Append(ev.Data).Append('\n'); };
        p.BeginErrorReadLine();
        string so = p.StandardOutput.ReadToEnd();
        p.WaitForExit();
        string se = errSb.ToString();
        var m = new Dictionary<string, Val>(StringComparer.Ordinal);
        m["code"] = MkInt(p.ExitCode); m["out"] = MkStr(so); m["err"] = MkStr(se);
        return MkMap(m);
      }
    });
    defB("proc/spawn", (xs, e) => {
      reqCap("exec");
      var p = System.Diagnostics.Process.Start(mkPsi(xs[0].L));
      int id = winNextProc++; winProcs[id] = p;
      var m = new Dictionary<string, Val>(StringComparer.Ordinal);
      m["id"] = MkInt(id); m["pid"] = MkInt(p.Id);
      return MkMap(m);
    });
    defB("proc/write", (xs, e) => {
      reqCap("exec");
      var p = winProcs[(int)xs[0].M["id"].I];
      p.StandardInput.Write(xs[1].S); p.StandardInput.Flush();
      return VTrue;
    });
    defB("proc/read-line", (xs, e) => {
      reqCap("exec");
      var p = winProcs[(int)xs[0].M["id"].I];
      string ln = p.StandardOutput.ReadLine();
      return ln == null ? VNil : MkStr(ln);
    });
    defB("proc/wait", (xs, e) => {
      reqCap("exec");
      int id = (int)xs[0].M["id"].I; var p = winProcs[id];
      int to = xs.Count >= 2 ? (int)xs[1].I : 10000;
      if (!p.WaitForExit(to)) { try { p.Kill(); } catch {} }
      int rc = p.HasExited ? p.ExitCode : -1;
      p.Dispose(); winProcs.Remove(id);
      var m = new Dictionary<string, Val>(StringComparer.Ordinal);
      m["code"] = MkInt(rc);
      return MkMap(m);
    });
    defB("proc/kill", (xs, e) => {
      reqCap("exec");
      int id = (int)xs[0].M["id"].I; System.Diagnostics.Process p;
      if (winProcs.TryGetValue(id, out p)) { try { if (!p.HasExited) p.Kill(); } catch {} p.Dispose(); winProcs.Remove(id); }
      return VTrue;
    });

    var gfxFbs = new Dictionary<int, GfxFb>();
    var gfxWins = new Dictionary<int, GfxWin>();
    int gfxNextFb = 1, gfxNextWin = 1;
    Func<Val, GfxFb> getFb = (v) => { return gfxFbs[(int)v.M["id"].I]; };
    Func<Val, GfxWin> getWin = (v) => { return gfxWins[(int)v.M["id"].I]; };
    defB("gfx/backends", (xs, e) => {
      var m = new Dictionary<string, Val>(StringComparer.Ordinal);
      m["wayland"] = VFalse; m["x11"] = VFalse; m["cocoa"] = VFalse; m["win32"] = VTrue;
      m["web"] = VFalse; m["tty"] = VFalse; m["browser"] = VFalse; m["headless"] = VTrue; m["default"] = MkStr("win32");
      return MkMap(m);
    });
    defB("gfx/fb", (xs, e) => {
      int w = (int)xs[0].I, h = (int)xs[1].I;
      uint c = xs.Count >= 3 ? GfxParseColor(xs[2]) : 0x000000FFu;
      int id = gfxNextFb++;
      var px = new uint[w * h]; for (int k = 0; k < px.Length; k++) px[k] = c;
      gfxFbs[id] = new GfxFb { Id = id, W = w, H = h, Px = px };
      var m = new Dictionary<string, Val>(StringComparer.Ordinal);
      m["id"] = MkInt(id); m["w"] = MkInt(w); m["h"] = MkInt(h);
      return MkMap(m);
    });
    defB("gfx/fb-free", (xs, e) => { gfxFbs.Remove((int)xs[0].M["id"].I); return VTrue; });
    defB("gfx/clear", (xs, e) => { var fb = getFb(xs[0]); uint c = GfxParseColor(xs[1]); for (int k = 0; k < fb.Px.Length; k++) fb.Px[k] = c; return xs[0]; });
    defB("gfx/pixel", (xs, e) => { GfxPut(getFb(xs[0]), (int)xs[1].I, (int)xs[2].I, GfxParseColor(xs[3])); return xs[0]; });
    defB("gfx/get-pixel", (xs, e) => { var fb = getFb(xs[0]); int x = (int)xs[1].I, y = (int)xs[2].I; return MkInt((x < 0 || y < 0 || x >= fb.W || y >= fb.H) ? 0L : (long)fb.Px[y * fb.W + x]); });
    defB("gfx/rect", (xs, e) => {
      var fb = getFb(xs[0]); int x = (int)xs[1].I, y = (int)xs[2].I, w = (int)xs[3].I, h = (int)xs[4].I; uint c = GfxParseColor(xs[5]);
      bool fill = xs.Count >= 7 ? Truthy(xs[6]) : true;
      if (fill) GfxFillRect(fb, x, y, w, h, c);
      else if (w > 0 && h > 0) { GfxFillRect(fb, x, y, w, 1, c); if (h > 1) GfxFillRect(fb, x, y + h - 1, w, 1, c); if (h > 2) { GfxFillRect(fb, x, y + 1, 1, h - 2, c); if (w > 1) GfxFillRect(fb, x + w - 1, y + 1, 1, h - 2, c); } }
      return xs[0];
    });
    defB("gfx/line", (xs, e) => { GfxLine(getFb(xs[0]), (int)xs[1].I, (int)xs[2].I, (int)xs[3].I, (int)xs[4].I, GfxParseColor(xs[5]), xs.Count >= 7 ? (int)xs[6].I : 1); return xs[0]; });
    defB("gfx/circle", (xs, e) => {
      var fb = getFb(xs[0]); int cx = (int)xs[1].I, cy = (int)xs[2].I, r = (int)xs[3].I; uint c = GfxParseColor(xs[4]); bool fill = xs.Count >= 6 ? Truthy(xs[5]) : true;
      if (r == 0) GfxPut(fb, cx, cy, c);
      else if (r > 0) {
        if (fill) { long r2 = (long)r * r; for (int dy = -r; dy <= r; dy++) { int dx = 0; while ((long)(dx + 1) * (dx + 1) + (long)dy * dy <= r2) dx++; GfxFillRect(fb, cx - dx, cy + dy, dx * 2 + 1, 1, c); } }
        else { int x = r, y = 0, d = 1 - r; while (x >= y) { GfxPut(fb, cx+x, cy+y, c); GfxPut(fb, cx+y, cy+x, c); GfxPut(fb, cx-y, cy+x, c); GfxPut(fb, cx-x, cy+y, c); GfxPut(fb, cx-x, cy-y, c); GfxPut(fb, cx-y, cy-x, c); GfxPut(fb, cx+y, cy-x, c); GfxPut(fb, cx+x, cy-y, c); y++; if (d < 0) d += 2*y + 1; else { x--; d += 2*(y - x) + 1; } } }
      }
      return xs[0];
    });
    defB("gfx/ellipse", (xs, e) => {
      var fb = getFb(xs[0]); int cx = (int)xs[1].I, cy = (int)xs[2].I, rx = (int)xs[3].I, ry = (int)xs[4].I; uint c = GfxParseColor(xs[5]); bool fill = xs.Count >= 7 ? Truthy(xs[6]) : true;
      if (rx > 0 && ry > 0) {
        long rx2 = (long)rx * rx, ry2 = (long)ry * ry, lim = rx2 * ry2; int pdx = -1;
        for (int dy = -ry; dy <= ry; dy++) {
          long ty = (long)dy * dy * rx2; int dx = 0; while ((long)(dx + 1) * (dx + 1) * ry2 + ty <= lim) dx++;
          if (fill || dy == -ry || dy == ry) GfxFillRect(fb, cx - dx, cy + dy, dx * 2 + 1, 1, c);
          else { int lo = Math.Min(dx, pdx >= 0 ? pdx : dx), hi = Math.Max(dx, pdx >= 0 ? pdx : dx); GfxFillRect(fb, cx - hi, cy + dy, hi - lo + 1, 1, c); GfxFillRect(fb, cx + lo, cy + dy, hi - lo + 1, 1, c); }
          pdx = dx;
        }
      }
      return xs[0];
    });
    defB("gfx/poly", (xs, e) => {
      var fb = getFb(xs[0]); var pts = xs[1].L; uint c = GfxParseColor(xs[2]); bool fill = xs.Count >= 4 ? Truthy(xs[3]) : true; int n = pts.Count;
      if (n < 2) return xs[0];
      if (!fill || n < 3) { for (int i = 0; i < n; i++) GfxLine(fb, (int)pts[i].L[0].I, (int)pts[i].L[1].I, (int)pts[(i+1)%n].L[0].I, (int)pts[(i+1)%n].L[1].I, c, 1); }
      else {
        int minY = (int)pts[0].L[1].I, maxY = minY;
        for (int i = 1; i < n; i++) { int py = (int)pts[i].L[1].I; if (py < minY) minY = py; if (py > maxY) maxY = py; }
        minY = Math.Max(0, minY); maxY = Math.Min(fb.H - 1, maxY);
        for (int y = minY; y <= maxY; y++) {
          var nodes = new List<int>();
          for (int i = 0, j = n - 1; i < n; j = i++) {
            int yi = (int)pts[i].L[1].I, yj = (int)pts[j].L[1].I;
            if ((yi < y && yj >= y) || (yj < y && yi >= y)) nodes.Add((int)pts[i].L[0].I + (int)(((long)(y - yi) * ((int)pts[j].L[0].I - (int)pts[i].L[0].I)) / (yj - yi)));
          }
          nodes.Sort();
          for (int i = 0; i + 1 < nodes.Count; i += 2) if (nodes[i+1] >= nodes[i]) GfxFillRect(fb, nodes[i], y, nodes[i+1] - nodes[i] + 1, 1, c);
        }
      }
      return xs[0];
    });
    Func<string, int> parseFont = (fn) => {
      if (string.IsNullOrEmpty(fn) || fn == "8x8") return 0;
      if (fn == "5x7") return 1;
      if (fn == "sans") return 2;
      if (fn == "8x16") return 3;
      throw new Exception("gfx/text: unknown font '" + fn + "' (expected 8x8, 5x7, sans, or 8x16)");
    };
    Action<int, int[]> f5Bounds = (gi, outLH) => {
      int lo = 5, hi = -1;
      for (int r = 0; r < 8; r++) { byte b = GfxFont5[gi, r]; if (b == 0) continue; for (int ci = 0; ci < 5; ci++) if (((b >> ci) & 1) != 0) { if (ci < lo) lo = ci; if (ci > hi) hi = ci; } }
      outLH[0] = lo; outLH[1] = hi;
    };
    defB("gfx/text", (xs, e) => {
      var fb = getFb(xs[0]); int x = (int)xs[1].I, y = (int)xs[2].I; string s = xs[3].S; uint c = GfxParseColor(xs[4]);
      int sc = Math.Max(1, Math.Min(16, (xs.Count >= 6 && xs[5].T != "nil") ? (int)xs[5].I : 1));
      int fid = (xs.Count >= 7 && xs[6].T != "nil") ? parseFont(xs[6].S) : 0;
      int cx = x, cy = y, lh = (fid == 3 ? 16 : (fid == 2 ? 9 : 8)) * sc, tabw = (fid == 1 ? 24 : (fid == 2 ? 16 : 32)) * sc;
      var lhBuf = new int[2];
      foreach (char ch in s) {
        if (ch == '\n') { cx = x; cy += lh; continue; }
        if (ch == '\r') continue;
        if (ch == '\t') { cx += tabw; continue; }
        int gi = (ch >= 32 && ch <= 126) ? (ch - 32) : ('?' - 32);
        if (fid == 0) {
          for (int r = 0; r < 8; r++) { byte bits = GfxFont[gi, r]; if (bits == 0) continue; for (int ci = 0; ci < 8; ci++) if (((bits >> ci) & 1) != 0) { if (sc == 1) GfxPut(fb, cx + ci, cy + r, c); else GfxFillRect(fb, cx + ci * sc, cy + r * sc, sc, sc, c); } }
          cx += 8 * sc;
        } else if (fid == 1) {
          for (int r = 0; r < 8; r++) { byte bits = GfxFont5[gi, r]; if (bits == 0) continue; for (int ci = 0; ci < 5; ci++) if (((bits >> ci) & 1) != 0) { if (sc == 1) GfxPut(fb, cx + ci, cy + r, c); else GfxFillRect(fb, cx + ci * sc, cy + r * sc, sc, sc, c); } }
          cx += 6 * sc;
        } else if (fid == 2) {
          if (ch == ' ') { cx += 3 * sc; continue; }
          f5Bounds(gi, lhBuf); int lo = lhBuf[0], hi = lhBuf[1];
          if (hi < lo) { cx += 3 * sc; continue; }
          for (int r = 0; r < 8; r++) { byte bits = GfxFont5[gi, r]; if (bits == 0) continue; for (int ci = lo; ci <= hi; ci++) if (((bits >> ci) & 1) != 0) { int dx = ci - lo; if (sc == 1) GfxPut(fb, cx + dx, cy + r, c); else GfxFillRect(fb, cx + dx * sc, cy + r * sc, sc, sc, c); } }
          cx += (hi - lo + 2) * sc;
        } else {
          for (int r = 0; r < 8; r++) {
            byte bits = GfxFont[gi, r]; if (bits == 0) continue; byte bn = r < 7 ? GfxFont[gi, r + 1] : (byte)0;
            int py0 = cy + (1 + r * 2) * sc;
            for (int ci = 0; ci < 8; ci++) if (((bits >> ci) & 1) != 0) {
              int px0 = cx + ci * sc;
              if (sc == 1) GfxPut(fb, px0, py0, c); else GfxFillRect(fb, px0, py0, sc, sc, c);
              int lf = ci > 0 ? ((bits >> (ci - 1)) & 1) : 0, rt = ci < 7 ? ((bits >> (ci + 1)) & 1) : 0, bl = (bn >> ci) & 1;
              if (bl != 0 || (lf & rt) == 0) { if (sc == 1) GfxPut(fb, px0, py0 + 1, c); else GfxFillRect(fb, px0, py0 + sc, sc, sc, c); }
            }
          }
          cx += 8 * sc;
        }
      }
      return xs[0];
    });
    defB("gfx/text-size", (xs, e) => {
      string s = xs[0].S;
      int sc = Math.Max(1, Math.Min(16, (xs.Count >= 2 && xs[1].T != "nil") ? (int)xs[1].I : 1));
      int fid = (xs.Count >= 3 && xs[2].T != "nil") ? parseFont(xs[2].S) : 0;
      int lh = (fid == 3 ? 16 : (fid == 2 ? 9 : 8)) * sc, tabw = (fid == 1 ? 24 : (fid == 2 ? 16 : 32)) * sc;
      int cx = 0, mx = 0, lines = 1; var lhBuf = new int[2];
      foreach (char ch in s) {
        if (ch == '\n') { if (cx > mx) mx = cx; cx = 0; lines++; continue; }
        if (ch == '\r') continue;
        if (ch == '\t') { cx += tabw; continue; }
        int gi = (ch >= 32 && ch <= 126) ? (ch - 32) : ('?' - 32);
        if (fid == 0 || fid == 3) cx += 8 * sc;
        else if (fid == 1) cx += 6 * sc;
        else if (ch == ' ') cx += 3 * sc;
        else { f5Bounds(gi, lhBuf); cx += (lhBuf[1] < lhBuf[0] ? 3 : (lhBuf[1] - lhBuf[0] + 2)) * sc; }
      }
      if (cx > mx) mx = cx;
      var rm = new Dictionary<string, Val>(StringComparer.Ordinal);
      rm["w"] = MkInt(mx); rm["h"] = MkInt(lines * lh);
      return MkMap(rm);
    });
    defB("gfx/blit", (xs, e) => {
      var dst = getFb(xs[0]); var src = getFb(xs[1]); int dx = (int)xs[2].I, dy = (int)xs[3].I;
      int sx = 0, sy = 0, sw = src.W, sh = src.H, sc = 1;
      if (xs.Count >= 5 && xs[4].T == "map") {
        Val o;
        if (xs[4].M.TryGetValue("sx", out o)) sx = (int)o.I; if (xs[4].M.TryGetValue("sy", out o)) sy = (int)o.I;
        if (xs[4].M.TryGetValue("sw", out o)) sw = (int)o.I; if (xs[4].M.TryGetValue("sh", out o)) sh = (int)o.I;
        if (xs[4].M.TryGetValue("scale", out o)) sc = Math.Max(1, Math.Min(32, (int)o.I));
      }
      for (int y = 0; y < sh && sy + y < src.H; y++) for (int x = 0; x < sw && sx + x < src.W; x++) {
        uint c = src.Px[(sy + y) * src.W + sx + x]; if ((c & 255u) == 0u) continue;
        if (sc == 1) GfxPut(dst, dx + x, dy + y, c); else GfxFillRect(dst, dx + x * sc, dy + y * sc, sc, sc, c);
      }
      return xs[0];
    });
    defB("gfx/blit-indexed", (xs, e) => {
      var fb = getFb(xs[0]); var pixl = xs[1].L; int npix = fb.W * fb.H; var pal = new uint[256];
      if (xs.Count < 3 || xs[2].T == "nil") {
        if (pixl.Count < npix + 768) throw new Exception("gfx/blit-indexed: expected pixels+768-byte RGB palette");
        for (int i = 0; i < 256; i++) pal[i] = (((uint)(pixl[npix + i * 3].I & 255)) << 24) | (((uint)(pixl[npix + i * 3 + 1].I & 255)) << 16) | (((uint)(pixl[npix + i * 3 + 2].I & 255)) << 8) | 255u;
      } else {
        var pl = xs[2].L;
        if (pl.Count == 768) for (int i = 0; i < 256; i++) pal[i] = (((uint)(pl[i * 3].I & 255)) << 24) | (((uint)(pl[i * 3 + 1].I & 255)) << 16) | (((uint)(pl[i * 3 + 2].I & 255)) << 8) | 255u;
        else for (int i = 0; i < Math.Min(256, pl.Count); i++) pal[i] = GfxParseColor(pl[i]);
      }
      int lim = Math.Min(npix, pixl.Count);
      for (int i = 0; i < lim; i++) fb.Px[i] = pal[(int)(pixl[i].I & 255)];
      return xs[0];
    });
    defB("gfx/blit-rgb", (xs, e) => {
      var fb = getFb(xs[0]); int npix = fb.W * fb.H;
      if (xs[1].T == "list") {
        var bl = xs[1].L; int lim = Math.Min(npix, bl.Count / 3);
        for (int i = 0; i < lim; i++) fb.Px[i] = (((uint)(bl[i*3].I & 255)) << 24) | (((uint)(bl[i*3+1].I & 255)) << 16) | (((uint)(bl[i*3+2].I & 255)) << 8) | 255u;
        return xs[0];
      }
      if (xs[1].T == "str") {
        reqCap("fs-read");
        var b = File.ReadAllBytes(checkFsRoot(xs[1].S)); int lim = Math.Min(npix, b.Length / 3);
        for (int i = 0; i < lim; i++) fb.Px[i] = (((uint)b[i*3]) << 24) | (((uint)b[i*3+1]) << 16) | (((uint)b[i*3+2]) << 8) | 255u;
        return xs[0];
      }
      throw new Exception("gfx/blit-rgb: expected RGB byte-list or file path string");
    });
    defB("gfx/to-bmp", (xs, e) => {
      var fb = getFb(xs[0]); int rb = fb.W * 3, pad = (4 - (rb & 3)) & 3, st = rb + pad, isz = st * fb.H, tot = 54 + isz;
      var b = new byte[tot]; b[0] = 66; b[1] = 77;
      BitConverter.GetBytes((uint)tot).CopyTo(b, 2); BitConverter.GetBytes(54u).CopyTo(b, 10);
      BitConverter.GetBytes(40u).CopyTo(b, 14); BitConverter.GetBytes(fb.W).CopyTo(b, 18); BitConverter.GetBytes(fb.H).CopyTo(b, 22);
      BitConverter.GetBytes((ushort)1).CopyTo(b, 26); BitConverter.GetBytes((ushort)24).CopyTo(b, 28); BitConverter.GetBytes((uint)isz).CopyTo(b, 34);
      for (int y = 0; y < fb.H; y++) { int so = (fb.H - 1 - y) * fb.W, d0 = 54 + y * st; for (int x = 0; x < fb.W; x++) { uint c = fb.Px[so + x]; b[d0 + x*3] = (byte)((c>>8)&255); b[d0 + x*3+1] = (byte)((c>>16)&255); b[d0 + x*3+2] = (byte)((c>>24)&255); } }
      var outL = new List<Val>(tot); for (int i = 0; i < tot; i++) outL.Add(MkInt(b[i])); return MkList(outL);
    });
    defB("gfx/to-ppm", (xs, e) => {
      var fb = getFb(xs[0]); byte[] hdr = Encoding.ASCII.GetBytes("P6\n" + fb.W + " " + fb.H + "\n255\n");
      var outL = new List<Val>(hdr.Length + fb.Px.Length * 3);
      foreach (byte b in hdr) outL.Add(MkInt(b));
      foreach (uint c in fb.Px) { outL.Add(MkInt((c>>24)&255)); outL.Add(MkInt((c>>16)&255)); outL.Add(MkInt((c>>8)&255)); }
      return MkList(outL);
    });
    defB("gfx/to-ansi", (xs, e) => {
      var fb = getFb(xs[0]); var sb = new StringBuilder();
      for (int y = 0; y < fb.H; y += 2) {
        int y1 = y + 1 < fb.H ? y + 1 : -1;
        for (int x = 0; x < fb.W; x++) {
          uint ct = fb.Px[y * fb.W + x]; uint cb = y1 >= 0 ? fb.Px[y1 * fb.W + x] : 0u;
          if (y1 >= 0) sb.AppendFormat("\x1b[38;2;{0};{1};{2};48;2;{3};{4};{5}m\u2580", (ct>>24)&255, (ct>>16)&255, (ct>>8)&255, (cb>>24)&255, (cb>>16)&255, (cb>>8)&255);
          else sb.AppendFormat("\x1b[38;2;{0};{1};{2};49m\u2580", (ct>>24)&255, (ct>>16)&255, (ct>>8)&255);
        }
        sb.Append("\x1b[0m"); if (y + 2 < fb.H) sb.Append('\n');
      }
      return MkStr(sb.ToString());
    });
    defB("gfx/open", (xs, e) => {
      reqCap("gui");
      int w = (int)xs[0].I, h = (int)xs[1].I, sc = 1; string title = "shimu", bk = "auto";
      if (xs.Count >= 3 && xs[2].T == "map") { Val o; if (xs[2].M.TryGetValue("title", out o)) title = o.S; if (xs[2].M.TryGetValue("backend", out o)) bk = o.S; if (xs[2].M.TryGetValue("scale", out o) && o.T == "int" && o.I >= 1 && o.I <= 8) sc = (int)o.I; }
      if (bk == "auto") bk = "win32";
      int id = gfxNextWin++;
      var win = new GfxWin { Id = id, W = w * sc, H = h * sc, Title = title, Backend = bk };
      if (bk == "win32") {
        _w32Proc = new W32WndProc(W32Proc);
        var wc = new W32WndClass { lpfnWndProc = _w32Proc, hInstance = GetModuleHandleA(null), lpszClassName = "ShimuWinGfx" };
        RegisterClassA(ref wc);
        var rc = new W32Rect { Left = 0, Top = 0, Right = win.W, Bottom = win.H };
        AdjustWindowRect(ref rc, 0x00CF0000u, false);
        _activeW32 = win;
        win.Hwnd = CreateWindowExA(0u, "ShimuWinGfx", title, 0x10CF0000u, unchecked((int)0x80000000), unchecked((int)0x80000000), rc.Right - rc.Left, rc.Bottom - rc.Top, IntPtr.Zero, IntPtr.Zero, wc.hInstance, IntPtr.Zero);
        if (win.Hwnd != IntPtr.Zero) win.Hdc = GetDC(win.Hwnd); else win.Backend = "headless";
      }
      gfxWins[id] = win;
      var m = new Dictionary<string, Val>(StringComparer.Ordinal);
      m["id"] = MkInt(id); m["backend"] = MkStr(win.Backend); m["w"] = MkInt(w); m["h"] = MkInt(h); m["scale"] = MkInt(sc); m["title"] = MkStr(title);
      return MkMap(m);
    });
    defB("gfx/present", (xs, e) => {
      reqCap("gui");
      var win = getWin(xs[0]); var fb = getFb(xs[1]);
      if (win.Hdc != IntPtr.Zero) {
        var bmi = new W32BmiHdr { biSize = 40u, biWidth = fb.W, biHeight = -fb.H, biPlanes = 1, biBitCount = 32, biCompression = 0u };
        var bgra = new byte[fb.Px.Length * 4];
        for (int i = 0; i < fb.Px.Length; i++) { uint c = fb.Px[i]; bgra[i*4] = (byte)((c>>8)&255); bgra[i*4+1] = (byte)((c>>16)&255); bgra[i*4+2] = (byte)((c>>24)&255); bgra[i*4+3] = 255; }
        StretchDIBits(win.Hdc, 0, 0, win.W, win.H, 0, 0, fb.W, fb.H, bgra, ref bmi, 0u, 0x00CC0020u);
      }
      return VTrue;
    });
    defB("gfx/push-event", (xs, e) => { reqCap("gui"); getWin(xs[0]).Evq.Enqueue(xs[1]); return VTrue; });
    defB("gfx/poll-event", (xs, e) => {
      reqCap("gui");
      var win = getWin(xs[0]);
      if (win.Hwnd != IntPtr.Zero) { W32Msg m; while (PeekMessageA(out m, win.Hwnd, 0u, 0u, 1u)) { TranslateMessage(ref m); DispatchMessageA(ref m); } }
      return win.Evq.Count > 0 ? win.Evq.Dequeue() : VNil;
    });
    defB("gfx/set-title", (xs, e) => { reqCap("gui"); var win = getWin(xs[0]); win.Title = xs[1].S; if (win.Hwnd != IntPtr.Zero) SetWindowTextA(win.Hwnd, win.Title); return VTrue; });
    defB("gfx/close", (xs, e) => { reqCap("gui"); int id = (int)xs[0].M["id"].I; GfxWin w; if (gfxWins.TryGetValue(id, out w)) { if (w.Hwnd != IntPtr.Zero) { if (w.Hdc != IntPtr.Zero) ReleaseDC(w.Hwnd, w.Hdc); DestroyWindow(w.Hwnd); } gfxWins.Remove(id); } return VTrue; });

    var audStreams = new Dictionary<int, AudioStream>();
    int audNextId = 1;
    Action<AudioStream, byte[]> audWriteRaw = (st, pcm) => {
      int ns = pcm.Length / 2;
      for (int i = 0; i < ns; i++) {
        short s = (short)(pcm[i * 2] | (pcm[i * 2 + 1] << 8));
        long av = s < 0 ? -(long)s : (long)s;
        if (av > st.Peak) st.Peak = av;
      }
      st.SamplesWritten += ns;
      if (st.Backend != "winmm" || st.Hwo == IntPtr.Zero || ns == 0) return;
      int idx = st.Next;
      if (st.Used[idx]) {
        int spins = 0;
        while ((st.Hdrs[idx].dwFlags & 1u) == 0u && spins < 200) { System.Threading.Thread.Sleep(2); spins++; }
        if ((st.Hdrs[idx].dwFlags & 1u) == 0u) return;
        waveOutUnprepareHeader(st.Hwo, st.HdrPins[idx].AddrOfPinnedObject(), (uint)Marshal.SizeOf(typeof(W32WaveHdr)));
        st.HdrPins[idx].Free(); st.DataPins[idx].Free(); st.Used[idx] = false;
      }
      var copy = new byte[ns * 2]; Buffer.BlockCopy(pcm, 0, copy, 0, ns * 2);
      st.DataPins[idx] = GCHandle.Alloc(copy, GCHandleType.Pinned);
      st.Hdrs[idx] = new W32WaveHdr { lpData = st.DataPins[idx].AddrOfPinnedObject(), dwBufferLength = (uint)(ns * 2) };
      st.HdrPins[idx] = GCHandle.Alloc(st.Hdrs[idx], GCHandleType.Pinned);
      uint hsz = (uint)Marshal.SizeOf(typeof(W32WaveHdr));
      if (waveOutPrepareHeader(st.Hwo, st.HdrPins[idx].AddrOfPinnedObject(), hsz) == 0u &&
          waveOutWrite(st.Hwo, st.HdrPins[idx].AddrOfPinnedObject(), hsz) == 0u) {
        st.Used[idx] = true; st.Next = (idx + 1) & 3;
      } else {
        st.HdrPins[idx].Free(); st.DataPins[idx].Free();
      }
    };
    defB("audio/backends", (xs, e) => {
      var m = new Dictionary<string, Val>(StringComparer.Ordinal);
      m["pipe"] = VFalse; m["coreaudio"] = VFalse; m["winmm"] = VTrue; m["webaudio"] = VFalse; m["headless"] = VTrue; m["default"] = MkStr("winmm");
      return MkMap(m);
    });
    defB("audio/open", (xs, e) => {
      reqCap("audio");
      int rate = 22050, ch = 1; string req = "auto";
      if (xs.Count >= 1 && xs[0].T == "map") {
        Val o;
        if (xs[0].M.TryGetValue("rate", out o)) rate = (int)o.I;
        if (xs[0].M.TryGetValue("channels", out o)) ch = (int)o.I;
        if (xs[0].M.TryGetValue("backend", out o)) req = o.S;
      }
      if (rate < 8000 || rate > 48000) throw new Exception("audio/open: rate must be int 8000..48000");
      if (ch != 1 && ch != 2) throw new Exception("audio/open: channels must be 1 or 2");
      var st = new AudioStream { Id = audNextId++, Rate = rate, Channels = ch, Backend = "headless" };
      if (req == "auto" || req == "winmm") {
        var wfx = new W32WaveFmtEx { wFormatTag = 1, nChannels = (ushort)ch, nSamplesPerSec = (uint)rate, nBlockAlign = (ushort)(ch * 2), nAvgBytesPerSec = (uint)(rate * ch * 2), wBitsPerSample = 16, cbSize = 0 };
        IntPtr hwo;
        if (waveOutOpen(out hwo, 0xFFFFFFFFu, ref wfx, UIntPtr.Zero, UIntPtr.Zero, 0u) == 0u && hwo != IntPtr.Zero) {
          st.Hwo = hwo; st.Backend = "winmm";
        } else if (req == "winmm") {
          throw new Exception("audio/open: backend unavailable: winmm");
        }
      } else if (req != "headless") {
        throw new Exception("audio/open: backend unavailable: " + req);
      }
      audStreams[st.Id] = st;
      var m = new Dictionary<string, Val>(StringComparer.Ordinal);
      m["id"] = MkInt(st.Id); m["rate"] = MkInt(st.Rate); m["channels"] = MkInt(st.Channels); m["backend"] = MkStr(st.Backend);
      return MkMap(m);
    });
    defB("audio/write", (xs, e) => {
      reqCap("audio");
      int id = (int)xs[0].M["id"].I;
      AudioStream st; if (!audStreams.TryGetValue(id, out st)) throw new Exception("audio/write: audio stream is closed or unknown");
      var ls = xs[1].L; var pcm = new byte[ls.Count * 2];
      for (int i = 0; i < ls.Count; i++) {
        long sv = ls[i].I; if (sv < -32768 || sv > 32767) throw new Exception("audio/write: sample must be int -32768..32767");
        ushort u = (ushort)(short)sv; pcm[i * 2] = (byte)(u & 255); pcm[i * 2 + 1] = (byte)((u >> 8) & 255);
      }
      audWriteRaw(st, pcm);
      return MkInt(ls.Count);
    });
    defB("audio/write-pcm", (xs, e) => {
      reqCap("audio");
      int id = (int)xs[0].M["id"].I;
      AudioStream st; if (!audStreams.TryGetValue(id, out st)) throw new Exception("audio/write-pcm: audio stream is closed or unknown");
      var ls = xs[1].L; if ((ls.Count & 1) != 0) throw new Exception("audio/write-pcm: s16le byte list must have even length");
      var pcm = new byte[ls.Count];
      for (int i = 0; i < ls.Count; i++) pcm[i] = (byte)(ls[i].I & 255);
      audWriteRaw(st, pcm);
      return MkInt(ls.Count / 2);
    });
    defB("audio/close", (xs, e) => {
      reqCap("audio");
      int id = (int)xs[0].M["id"].I;
      AudioStream st; if (!audStreams.TryGetValue(id, out st)) throw new Exception("audio/close: audio stream is closed or unknown");
      if (st.Hwo != IntPtr.Zero) {
        waveOutReset(st.Hwo);
        uint hsz = (uint)Marshal.SizeOf(typeof(W32WaveHdr));
        for (int i = 0; i < 4; i++) if (st.Used[i]) { waveOutUnprepareHeader(st.Hwo, st.HdrPins[i].AddrOfPinnedObject(), hsz); st.HdrPins[i].Free(); st.DataPins[i].Free(); st.Used[i] = false; }
        waveOutClose(st.Hwo); st.Hwo = IntPtr.Zero;
      }
      audStreams.Remove(id);
      var m = new Dictionary<string, Val>(StringComparer.Ordinal);
      m["samples"] = MkInt(st.SamplesWritten); m["peak"] = MkInt(st.Peak); m["backend"] = MkStr(st.Backend);
      return MkMap(m);
    });

    Func<Val, Env, Val> eval = null;
    Func<Val, List<Val>, Env, Val> call = (fn, evArgs, env) => {
      if (fn.T == "builtin") return fn.Builtin(evArgs, env);
      if (fn.T == "fn") {
        var f = new Env(fn.Closure);
        for (int k = 0; k < fn.Params.Count; k++) f.Bind[fn.Params[k]] = k < evArgs.Count ? evArgs[k] : VNil;
        Val r = VNil;
        foreach (var b in fn.Body) r = eval(b, f);
        return r;
      }
      throw new Exception("not callable: " + ValStr(fn, true));
    };
    defB("list/reduce", (xs, e) => {
      Val acc = xs[1];
      foreach (var item in xs[2].L) acc = call(xs[0], new List<Val> { acc, item }, e);
      return acc;
    });
    defB("gfx/loop", (xs, e) => {
      reqCap("gui");
      int wid = (int)xs[0].M["id"].I;
      int fps = (int)xs[1].I; if (fps < 1 || fps > 240) throw new Exception("gfx/loop: fps must be 1..240");
      int fms = Math.Max(1, 1000 / fps);
      long frame = 0;
      var sw = System.Diagnostics.Stopwatch.StartNew();
      while (gfxWins.ContainsKey(wid)) {
        long t0 = sw.ElapsedMilliseconds;
        Val rv = call(xs[2], new List<Val> { MkInt(frame) }, e);
        frame++;
        if (rv.T == "nil" || (rv.T == "bool" && !rv.B) || !gfxWins.ContainsKey(wid)) break;
        if (gfxWins[wid].Backend != "headless") {
          int rem = fms - (int)(sw.ElapsedMilliseconds - t0);
          if (rem > 0) System.Threading.Thread.Sleep(rem);
        }
      }
      return MkInt(frame);
    });

    eval = (node, env) => {
      if (node.T == "sym") {
        var v = env.Get(node.S);
        if (v == null) throw new Exception("unbound symbol: " + node.S);
        return v;
      }
      if (node.T != "list" || node.L.Count == 0) return node;
      var h = node.L[0];
      if (h.T == "sym") {
        if (h.S == "quote") return node.L[1];
        if (h.S == "def") { var v = eval(node.L[2], env); env.Bind[node.L[1].S] = v; return v; }
        if (h.S == "set!") { var v = eval(node.L[2], env); if (!env.Set(node.L[1].S, v)) throw new Exception("unbound: " + node.L[1].S); return v; }
        if (h.S == "fn") {
          var ps = new List<string>();
          foreach (var p in node.L[1].L) ps.Add(p.S);
          return new Val { T = "fn", Name = "anon", Params = ps, Body = node.L.GetRange(2, node.L.Count - 2), Closure = env };
        }
        if (h.S == "defn") {
          var ps = new List<string>();
          foreach (var p in node.L[2].L) ps.Add(p.S);
          var fn = new Val { T = "fn", Name = node.L[1].S, Params = ps, Body = node.L.GetRange(3, node.L.Count - 3), Closure = env };
          env.Bind[node.L[1].S] = fn; return fn;
        }
        if (h.S == "let") {
          var f = new Env(env);
          foreach (var pair in node.L[1].L) f.Bind[pair.L[0].S] = eval(pair.L[1], f);
          Val r = VNil;
          for (int k = 2; k < node.L.Count; k++) r = eval(node.L[k], f);
          return r;
        }
        if (h.S == "if") return Truthy(eval(node.L[1], env)) ? eval(node.L[2], env) : (node.L.Count > 3 ? eval(node.L[3], env) : VNil);
        if (h.S == "do") { Val r = VNil; for (int k = 1; k < node.L.Count; k++) r = eval(node.L[k], env); return r; }
        if (h.S == "and") { Val r = VTrue; for (int k = 1; k < node.L.Count; k++) { r = eval(node.L[k], env); if (!Truthy(r)) return r; } return r; }
        if (h.S == "or") { Val r = VFalse; for (int k = 1; k < node.L.Count; k++) { r = eval(node.L[k], env); if (Truthy(r)) return r; } return r; }
        if (h.S == "try") {
          var last = node.L[node.L.Count - 1];
          bool hasCatch = last.T == "list" && last.L.Count >= 2 && last.L[0].T == "sym" && last.L[0].S == "catch";
          int end = hasCatch ? node.L.Count - 1 : node.L.Count;
          try { Val r = VNil; for (int k = 1; k < end; k++) r = eval(node.L[k], env); return r; }
          catch (Exception ex) {
            if (!hasCatch) throw;
            var cf = new Env(env); cf.Bind[last.L[1].S] = MkStr(ex.Message);
            Val r = VNil; for (int k = 2; k < last.L.Count; k++) r = eval(last.L[k], cf); return r;
          }
        }
      }
      var callee = eval(h, env);
      var ea = new List<Val>(node.L.Count - 1);
      for (int k = 1; k < node.L.Count; k++) ea.Add(eval(node.L[k], env));
      return call(callee, ea, env);
    };

    try {
      string src = mode == "eval" ? code : (mode == "file" ? File.ReadAllText(file, Encoding.UTF8) : Console.In.ReadToEnd());
      var blocks = new List<string>();
      if (isMd) {
        bool inB = false; var cur = new StringBuilder();
        foreach (var raw in src.Split('\n')) {
          string ln = raw.TrimEnd('\r');
          if (!inB) { if (ln.Trim().StartsWith("```shimu")) { inB = true; cur.Clear(); } }
          else { if (ln.Trim() == "```") { blocks.Add(cur.ToString()); inB = false; } else cur.AppendLine(ln); }
        }
      } else blocks.Add(src);

      var userEnv = new Env(root);
      Val lastVal = VNil;
      int formCount = 0;
      foreach (var blk in blocks) {
        var forms = Parse(blk);
        formCount += forms.Count;
        if (!checkOnly) foreach (var f in forms) lastVal = eval(f, userEnv);
      }
      if (checkOnly) {
        if (jsonOut) Console.WriteLine("{\"ok\":true,\"runtime\":\"windows-dotnet\",\"value\":{\"ok\":true,\"forms\":" + formCount + "}}");
        else Console.WriteLine("shimu check OK (" + formCount + " forms)");
        return 0;
      }
      if (jsonOut) {
        string so = outBuf.Length > 0 ? ",\"stdout\":" + EscStr(outBuf.ToString()) : "";
        Console.WriteLine("{\"ok\":true,\"runtime\":\"windows-dotnet\",\"value\":" + ValJson(lastVal) + so + "}");
      } else if (printLast) {
        Console.WriteLine(ValStr(lastVal, true));
      }
      return 0;
    } catch (Exception ex) {
      if (jsonOut) Console.WriteLine("{\"ok\":false,\"runtime\":\"windows-dotnet\",\"error\":" + EscStr(ex.Message) + "}");
      else Console.Error.WriteLine("shimu error: " + ex.Message);
      return 1;
    }
  }
}
'@

Add-Type -TypeDefinition $CsSource -Language CSharp
$rc = [ShimuWinRt]::RunCli($FilteredArgs, $BuildId)
exit $rc
