# src/carrier/shimu_win_entry.ps1 — Windows PowerShell Entrypoint for shimu.cmd
# Runs the canonical embedded shimu.svm via shivm/carriers/shivm.ps1 + src/host/shimu_host_win.ps1
# (zero duplicate C# Lisp engine; full 512-builtin Shimu parity on Windows!)

$ErrorActionPreference = 'Stop'
$buildId = '@@SHIMU_BUILD_ID@@'
$selfPath = $env:SHIMU_SELF

$cacheDir = Join-Path ([IO.Path]::GetTempPath()) ("shimu-win-" + $buildId)
if (-not (Test-Path $cacheDir)) { New-Item -ItemType Directory -Path $cacheDir -Force | Out-Null }
$svmPath = Join-Path $cacheDir 'shimu.svm'

if (-not (Test-Path $svmPath)) {
    $raw = [IO.File]::ReadAllText($selfPath, [Text.Encoding]::UTF8)
    $mStart = "SHIMU_SVM_BEGIN`n"
    $i0 = $raw.IndexOf($mStart)
    if ($i0 -lt 0) { $mStart = "SHIMU_SVM_BEGIN`r`n"; $i0 = $raw.IndexOf($mStart) }
    $i1 = if ($i0 -ge 0) { $raw.IndexOf("SHIMU_SVM_END", $i0 + $mStart.Length) } else { -1 }
    if ($i0 -lt 0 -or $i1 -lt 0) { [Console]::Error.WriteLine("shimu: embedded shimu.svm not found"); exit 2 }
    $tmpSvm = $svmPath + ".tmp." + $PID
    [IO.File]::WriteAllText($tmpSvm, $raw.Substring($i0 + $mStart.Length, $i1 - $i0 - $mStart.Length), [Text.Encoding]::ASCII)
    Move-Item -Force $tmpSvm $svmPath
}

@@SHIMU_WIN_SHIVM_CS@@
@@SHIMU_WIN_HOST_CS@@

# Parse raw Windows cmd.exe arguments using standard CRT quoting/backslash rules
$argList = New-Object System.Collections.Generic.List[string]
$argList.Add($svmPath)
$rawArgs = $env:SHIMU_RAW_ARGS
if ($null -ne $rawArgs -and $rawArgs.Length -gt 0) {
    $i = 0; $n = $rawArgs.Length
    while ($i -lt $n) {
        while ($i -lt $n -and [char]::IsWhiteSpace($rawArgs[$i])) { $i++ }
        if ($i -ge $n) { break }
        $sb = New-Object System.Text.StringBuilder
        $inQ = $false
        while ($i -lt $n) {
            $ch = $rawArgs[$i]
            if (-not $inQ -and [char]::IsWhiteSpace($ch)) { break }
            if ($ch -eq '\') {
                $bs = 0
                while ($i -lt $n -and $rawArgs[$i] -eq '\') { $bs++; $i++ }
                if ($i -lt $n -and $rawArgs[$i] -eq '"') {
                    for ($b = 0; $b -lt [int]($bs / 2); $b++) { $sb.Append('\') | Out-Null }
                    if (($bs % 2) -eq 1) { $sb.Append('"') | Out-Null; $i++ }
                    else { $inQ = -not $inQ; $i++ }
                } else {
                    for ($b = 0; $b -lt $bs; $b++) { $sb.Append('\') | Out-Null }
                }
            } elseif ($ch -eq '"') {
                $inQ = -not $inQ; $i++
            } else {
                $sb.Append($ch) | Out-Null; $i++
            }
        }
        $tok = $sb.ToString()
        if ($argList.Count -eq 1 -and $tok -eq '--win-native') { continue }
        $argList.Add($tok)
    }
}

$rc = [ShivmRunner]::Run($argList.ToArray())
exit $rc
