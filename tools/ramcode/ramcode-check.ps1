# SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
# RAM-code check: no call, branch or load from .volatile_ram_code into flash.
# Usage, after build.bat or build.bat --package (both write build\dx7\sdk.elf and build\dx7\sdk.map):
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\ramcode\ramcode-check.ps1 -Elf build\dx7\sdk.elf -Map build\dx7\sdk.map
# Run it from the repo root, or pass full paths. -Objdump defaults to C:\JL\pi32\bin\llvm-objdump.exe.
# Exit 0 is PASS. Anything else is a FAIL or an error, and the output's last line says which.
# -Inject adds synthetic disassembly lines (a "name:" line, then " <hex addr>:    <bytes> `t<text>") to prove the check fails.
# -RangeLo and -RangeHi override the range the map gives.
param(
    [Parameter(Mandatory)][string]$Elf,
    [Parameter(Mandatory)][string]$Map,
    [string]$Objdump = 'C:\JL\pi32\bin\llvm-objdump.exe',
    [string]$Section = '.ram0_data',
    [string[]]$Inject = @(),
    [long]$RangeLo = -1,
    [long]$RangeHi = -1
)
$ErrorActionPreference = 'Stop'
$Elf = (Resolve-Path -LiteralPath $Elf).Path
$Map = (Resolve-Path -LiteralPath $Map).Path

# RAM per sdk/config/linker.ld.in: ram0 (with boot_info) and cache_ram. Flash is the rom window.
$ramRanges = @(@(0x01c00000, 0x01c80000), @(0x01f20000, 0x01f30000))
$flashLo = 0x02000000; $flashHi = 0x04000000
function Kind([long]$x) {
    foreach ($r in $ramRanges) { if ($x -ge $r[0] -and $x -lt $r[1]) { return 'ram' } }
    if ($x -ge $flashLo -and $x -lt $flashHi) { return 'flash' }
    return 'other'
}

# The range and owners of every .volatile_ram_code input section placed in the map.
$lines = [IO.File]::ReadAllLines($Map)
$begin = -1
for ($i = 0; $i -lt $lines.Count; ++$i) {
    if ($lines[$i] -match '^\s*\*\(\.volatile_ram_code \.volatile_ram_code\.\*\)') { $begin = $i }
}
if ($begin -lt 0) { throw 'No .volatile_ram_code placement in the map.' }
$owners = New-Object System.Collections.Generic.List[object]
for ($i = $begin + 1; $i -lt $lines.Count; ++$i) {
    if ($lines[$i] -match '^\s*\*\(') { break }
    if ($lines[$i] -match '^\s*\.volatile_ram_code\S*\s*$' -and $lines[$i+1] -match '^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$') {
        $owners.Add([pscustomobject]@{lo=[Convert]::ToInt64($matches[1],16); hi=[Convert]::ToInt64($matches[1],16)+[Convert]::ToInt64($matches[2],16); obj=$matches[3].Trim()})
    } elseif ($lines[$i] -match '^\s*\.volatile_ram_code\S*\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$') {
        $owners.Add([pscustomobject]@{lo=[Convert]::ToInt64($matches[1],16); hi=[Convert]::ToInt64($matches[1],16)+[Convert]::ToInt64($matches[2],16); obj=$matches[3].Trim()})
    }
}
if (!$owners.Count) { throw 'No .volatile_ram_code input sections found.' }
$lo = [long]($owners | Measure-Object lo -Minimum).Minimum
$hi = [long]($owners | Measure-Object hi -Maximum).Maximum
if ($RangeLo -ge 0) { $lo = $RangeLo; $hi = $RangeHi; $owners = @([pscustomobject]@{lo=$lo; hi=$hi; obj='(range override)'}) }
function Owner([long]$a) {
    foreach ($o in $owners) { if ($a -ge $o.lo -and $a -lt $o.hi) {
        if ($o.obj -match 'lto-llvm') { return 'app (LTO: app/*.c)' }
        if ($o.obj -match 'libfm1_engine') { return 'engine (closed)' }
        return $o.obj } }
    return '(gap)'
}

$dis = & $Objdump -d -j $Section $Elf
if ($LASTEXITCODE) { throw "objdump failed: $LASTEXITCODE" }
$dis = @($dis) + $Inject

$func = ''
$n = 0; $direct = 0; $literals = 0
$bad = New-Object System.Collections.Generic.List[string]
$other = New-Object System.Collections.Generic.List[string]
$indirect = New-Object System.Collections.Generic.List[string]
foreach ($l in $dis) {
    if ($l -match '^([A-Za-z_.$][\w.$]*):\s*$') { $func = $matches[1]; continue }
    if ($l -notmatch '^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*\t(.*)$') { continue }
    $a = [Convert]::ToInt64($matches[1],16)
    if ($a -lt $lo -or $a -ge $hi) { continue }
    $len = ($matches[2].Trim() -split ' ').Count
    $t = $matches[3]
    ++$n
    $where = '{0:x} {1} [{2}]: {3}' -f $a, $func, (Owner $a), ($t -replace '\s+',' ').Trim()
    # Direct calls and branches: target = address + length + offset.
    if ($t -match '\b(call|goto)\s+(-?\d+)\b') {
        ++$direct
        $target = $a + $len + [long]$matches[2]
        $k = Kind $target
        if ($k -eq 'flash') { $bad.Add(('branch to flash 0x{0:x}: ' -f $target) + $where) }
        elseif ($k -ne 'ram') { $other.Add(('branch to 0x{0:x}: ' -f $target) + $where) }
    }
    if ($t -match '\b(call|callns|goto)\s+r\d+\b') { $indirect.Add($where) }
    # Every address the instruction names: symbolized targets and wide literals.
    foreach ($m in [regex]::Matches($t, ':\s*([0-9a-f]+)\s*>')) {
        $x = [Convert]::ToInt64($m.Groups[1].Value,16)
        if ((Kind $x) -eq 'flash') { $bad.Add(('names flash 0x{0:x}: ' -f $x) + $where) }
    }
    $plain = $t -replace '<[^>]*>',''
    foreach ($m in [regex]::Matches($plain, '(?<![\w+\-])(0x[0-9a-fA-F]+|\d{7,})\b')) {
        ++$literals
        $v = $m.Groups[1].Value
        $x = if ($v -like '0x*') { [Convert]::ToInt64($v.Substring(2),16) } else { [long]$v }
        $x = $x -band 0xFFFFFFFF
        if ((Kind $x) -eq 'flash') { $bad.Add(('literal in flash 0x{0:x}: ' -f $x) + $where) }
    }
}
'range 0x{0:x} to 0x{1:x} ({2} bytes, {3} input sections), {4} instructions, {5} direct calls/branches, {6} wide literals' -f $lo, $hi, ($hi-$lo), $owners.Count, $n, $direct, $literals
# The closed engine is M-VAVE's, pinned by hash, so its references are counted, not judged.
$isEngine = { param($s) $s -match '\[engine \(closed\)\]' }
$appBad = @($bad | Where-Object { !(& $isEngine $_) })
$engBad = @($bad | Where-Object { & $isEngine $_ })
$engSites = @($engBad | ForEach-Object { ($_ -split ': ',2)[1] } | Sort-Object -Unique)
"engine (closed) instructions naming flash: $($engSites.Count), calling: $(($engSites | ForEach-Object { if ($_ -match '<(\w+) :') { $matches[1] } } | Sort-Object -Unique) -join ', ')"
"app flash references: $($appBad.Count)"
$appBad | Select-Object -First 40
"non-RAM, non-flash direct targets: $($other.Count)"
$other | Select-Object -First 20
"indirect calls/branches (register targets, not resolvable statically): $($indirect.Count)"
$indirect | Group-Object { ($_ -split '\[')[1].Split(']')[0] } | ForEach-Object { "  $($_.Count) in $($_.Name)" }
$indirect | Where-Object { !(& $isEngine $_) }
if ($n -eq 0) { 'FAIL: no instructions in range'; exit 2 }
if ($appBad.Count) { 'FAIL'; exit 1 } else { 'PASS (app RAM code)' }
