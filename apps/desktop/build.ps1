param([switch]$Loopback)
$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot\..\.."
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw "Install Visual Studio C++ Build Tools and the Windows SDK." }

New-Item dist -ItemType Directory -Force | Out-Null
Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
$flags = @('/nologo','/std:c++17','/utf-8','/W4','/WX','/O2','/MT','/EHsc','/DUNICODE','/D_UNICODE','/Fo:dist\', 'winsqlite3.lib','crypt32.lib')
$desktop = @('apps\desktop\main.cpp','user32.lib','gdi32.lib','gdiplus.lib','dwmapi.lib','shell32.lib','/link','/SUBSYSTEM:WINDOWS')
if ($Loopback) {
    & cl.exe @flags /DNEXDOCK_LOOPBACK_TEST /Fe:dist\LoopbackTests.exe @desktop
    exit $LASTEXITCODE
}
& cl.exe @flags /Fe:dist\Nexdock.exe @desktop
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& cl.exe @flags /Fe:dist\LocalTests.exe tests\local.cpp
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& .\dist\LocalTests.exe
exit $LASTEXITCODE
