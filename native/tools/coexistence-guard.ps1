# Checks path literals in recognized operations. Paths held in variables are beyond this text check.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$forbiddenApi = '\b(?:OpenProcess|ReadProcessMemory|WriteProcessMemory|VirtualAllocEx|' +
    'CreateRemoteThread|SetWindowsHookEx|SendInput|keybd_event|mouse_event|timeBeginPeriod|' +
    'NtSetTimerResolution|PowerSetActiveScheme|RIDEV_INPUTSINK|SHFileOperation)(?:[AW])?\b|\bNvAPI_DRS_\w*'
$snapshotApi = '\b(?:CreateToolhelp32Snapshot|Process32First[AW]?|Process32Next[AW]?|' +
    '(?:K32)?EnumProcesses|NtQuerySystemInformation|WTSEnumerateProcesses(?:Ex)?[AW]?)\b'
$snapshotFile = 'engine/platform/include/av/platform/valorant_running.hpp'
$snapshotLines = @(
    'const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);',
    'for (BOOL found = Process32FirstW(snapshot, &process); found;',
    'found = Process32NextW(snapshot, &process)) {'
)
$writeOperation = '(?:\b(?:w?ofstream|basic_ofstream|w?fstream|_?w?fopen(?:_s)?|_wfsopen|_?w?freopen(?:_s)?|' +
    '_wopen|CreateFile(?:[AW]|2)?|WriteFile|ReplaceFile[AW]|CreateHardLink[AW]|SetFileAttributes[AW]|' +
    'WriteAll(?:Text|Bytes)|writeFile(?:Sync)?|copyFile(?:Sync)?|CopyFile(?:Ex)?[AW]|CopyFile2|copy_file|resize_file|' +
    'MoveFile(?:Ex)?[AW]?|DeleteFile[AW]?|rename(?:Sync)?|remove(?:_all|Sync)?|unlink(?:Sync)?|' +
    'appendFile(?:Sync)?|createWriteStream|create_director(?:y|ies)|mkdir(?:Sync)?|' +
    '(?:fs|filesystem)::copy)\b[^;]{0,600}|(?:Set|Add|Out)-Content[^\r\n]*|' +
    '(?:New|Move|Copy|Remove)-Item[^\r\n]*)'
$protectedPath = '["''][^"''\r\n]*(?:Riot Games|VALORANT)[^"''\r\n]*["'']'

function Assert-CoexistenceSource([string]$Path, [string]$Source) {
    if ($Source -match $forbiddenApi) { throw "Disallowed coexistence API in ${Path}: $($Matches[0])" }
    foreach ($line in $Source -split '\r?\n' | Where-Object { $_ -match $snapshotApi }) {
        if ($Path -cne $snapshotFile -or $line.Trim() -cnotin $snapshotLines) {
            throw "Disallowed process enumeration in ${Path}: $($line.Trim())"
        }
    }
    foreach ($operation in [regex]::Matches($Source, $writeOperation, 'IgnoreCase')) {
        if ($operation.Value -notmatch $protectedPath) { continue }
        $riotPath = $Matches[0]
        $readOnly = $operation.Value -match '^CreateFile[AW]?\s*\([^,]+,\s*GENERIC_READ\s*,[^,]+,[^,]+,\s*OPEN_EXISTING\s*,' -and
            $operation.Value -notmatch '\b(?:GENERIC_WRITE|FILE_FLAG_DELETE_ON_CLOSE)\b'
        if (-not $readOnly) {
            throw "Disallowed write to a Riot path in ${Path}: $riotPath"
        }
    }
}

$reject = @(
    'std::wofstream file{L"VALORANT/Saved/test"};'
    '_wfopen_s(&file, L"VALORANT/file", L"wb");'
    'fopen_s(&file, "Riot Games/file", "wb");'
    'CopyFileW(source, L"Riot Games/target", FALSE);'
    'CreateFileW(L"VALORANT/file", GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_FLAG_DELETE_ON_CLOSE, nullptr);'
    'fs::copy(source, "Riot Games/target");'
    'std::fstream file{L"VALORANT/Saved/test", std::ios::out};'
    '_wopen(L"VALORANT/file", _O_WRONLY);'
    'CreateFile2(L"Riot Games/file", GENERIC_WRITE, 0, OPEN_EXISTING, nullptr);'
    'fs::resize_file("VALORANT/file", 0);'
    '_wfsopen(L"VALORANT/file", L"wb", _SH_DENYNO);'
    'freopen("Riot Games/file", "wb", stdout);'
    'std::basic_ofstream<wchar_t> file(L"VALORANT/file");'
    'ReplaceFileW(L"Riot Games/file", source, nullptr, 0, nullptr, nullptr);'
    'CreateHardLinkW(L"Riot Games/file", source, nullptr);'
    'SetFileAttributesW(L"VALORANT/file", FILE_ATTRIBUTE_NORMAL);'
    'SHFileOperationW(&SHFILEOPSTRUCTW{0, FO_DELETE, L"Riot Games/file"});'
    'op.pFrom = riotPath; SHFileOperationW(&op);'
    'CreateFileW(L"VALORANT/file", GENERIC_WRITE | GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);'
    'CreateFileW(L"VALORANT/file", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);'
    'EnumProcesses(ids, size, &written);'
    'K32EnumProcesses(ids, size, &written);'
    'NtQuerySystemInformation(SystemProcessInformation, data, size, nullptr);'
    'WTSEnumerateProcessesW(server, 0, 1, &rows, &count);'
    'WTSEnumerateProcessesExW(server, &level, session, &rows, &count);'
) + $snapshotLines
foreach ($fixture in $reject) {
    try {
        Assert-CoexistenceSource 'apps/coexistence-fixture.cpp' $fixture
    } catch {
        if ($_.Exception.Message -notlike 'Disallowed *') { throw }
        continue
    }
    throw "Coexistence guard accepted fixture: $fixture"
}
Assert-CoexistenceSource $snapshotFile ($snapshotLines -join [Environment]::NewLine)
$readFixture = 'CreateFileW(L"VALORANT/file", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);'
Assert-CoexistenceSource 'game/coexistence-fixture.cpp' $readFixture

$sourcePaths = & git -C $root ls-files --cached --others --exclude-standard -- apps engine game services
if ($LASTEXITCODE -ne 0) { throw 'Could not enumerate coexistence guard sources.' }
foreach ($path in $sourcePaths) {
    $fullPath = Join-Path $root $path
    if ($path -notmatch '\.(?:c|cc|cpp|cxx|h|hh|hpp|hxx|inl|js|cjs|mjs|ts|ps1|py|cs|rs)$' -or
        -not (Test-Path -LiteralPath $fullPath -PathType Leaf)) { continue }
    Assert-CoexistenceSource $path (Get-Content -LiteralPath $fullPath -Raw -Encoding UTF8)
}
