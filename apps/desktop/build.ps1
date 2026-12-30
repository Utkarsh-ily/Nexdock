$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot\..\.."
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw "Install Visual Studio C++ Build Tools and the Windows SDK." }

# Use the API's exact wire format. No embedded browser or JSON runtime.
$contract = Get-Content packages/shared/src/health.json -Raw | ConvertFrom-Json
New-Item dist -ItemType Directory -Force | Out-Null
@"
constexpr auto endpoint = L"127.0.0.1:$($contract.port)";
constexpr auto port = $($contract.port);
constexpr auto readinessPath = L"$($contract.ready)";
constexpr auto onlineBody = R"($($contract.online | ConvertTo-Json -Compress))";
constexpr auto offlineBody = R"($($contract.offline | ConvertTo-Json -Compress))";
"@ | Set-Content dist/wire.h -Encoding Ascii

Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
& cl.exe /nologo /std:c++17 /utf-8 /W4 /WX /O2 /MT /EHsc /DUNICODE /D_UNICODE /Idist /Fo:dist\ /Fe:dist\Nexdock.exe apps\desktop\main.cpp user32.lib gdi32.lib gdiplus.lib dwmapi.lib winhttp.lib /link /SUBSYSTEM:WINDOWS
exit $LASTEXITCODE
