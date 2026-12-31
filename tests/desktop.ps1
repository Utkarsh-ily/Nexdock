param([switch]$Benchmark,[switch]$LaunchOnly,[switch]$Screenshot,[switch]$Live,[string]$Server,
      [switch]$HostedSample,[switch]$DeploymentFixture,
      [string]$Fixture,[ValidateRange(1,65535)][int]$Port,[switch]$ExpectAccess)
$ErrorActionPreference = 'Stop'
if ($DeploymentFixture -and (!$Fixture -or !$ExpectAccess)) { throw 'Deployment tests require the isolated fixture.' }
if ($HostedSample -and ($env:CI -or $Fixture -or $Live -or $Benchmark -or $LaunchOnly -or $Port -or $ExpectAccess)) {
    throw 'The public GitHub sample must run separately and outside CI.'
}
if ($Server -and !$Live) { throw 'A server address requires an explicit -Live run.' }
if ($Live -and ($env:CI -or $Fixture -or $Benchmark -or $LaunchOnly -or $Screenshot -or $Port -or $ExpectAccess)) {
    throw 'Live checks must run separately on your desktop.'
}
Set-Location "$PSScriptRoot\.."
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class Desktop {
    [DllImport("user32", CharSet=CharSet.Unicode)]
    public static extern IntPtr SendMessage(IntPtr hwnd, int msg, int w, string value);
    [DllImport("user32")] public static extern bool IsWindowEnabled(IntPtr hwnd);
    [DllImport("user32")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
    [DllImport("user32")] public static extern IntPtr GetDlgItem(IntPtr hwnd, int id);
    [DllImport("user32")] public static extern IntPtr GetLastActivePopup(IntPtr hwnd);
    [DllImport("user32")] public static extern bool ShowWindow(IntPtr hwnd, int cmd);
    [DllImport("user32")] public static extern bool PostMessage(IntPtr hwnd, int msg, int key, int flags);
    [DllImport("user32")] public static extern bool SetWindowPos(IntPtr hwnd, IntPtr after, int x, int y, int width, int height, int flags);
    [DllImport("user32")] public static extern bool PrintWindow(IntPtr hwnd, IntPtr dc, int flags);
    [DllImport("user32")] public static extern bool GetClientRect(IntPtr hwnd, [Out] int[] rect);
    [DllImport("user32", CharSet=CharSet.Unicode)] static extern IntPtr SendMessageTimeout(
        IntPtr hwnd, int msg, int w, StringBuilder buffer, int flags, int wait, out IntPtr result);
    public static string Send(IntPtr hwnd, int msg) {
        var text = new StringBuilder(512);
        IntPtr result;
        if (SendMessageTimeout(hwnd,msg,text.Capacity,text,2,5000,out result)==IntPtr.Zero)
            throw new Exception("Window did not respond");
        return text.ToString();
    }
    [DllImport("psapi")] static extern bool GetProcessMemoryInfo(IntPtr h, [Out] ulong[] info, int size);
    [DllImport("kernel32")] static extern bool GetProcessIoCounters(IntPtr h, [Out] ulong[] info);
    public static double[] MemoryMiB(IntPtr h) {
        // x64 PROCESS_MEMORY_COUNTERS_EX2, PrivateWorkingSetSize at offset 80.
        var counters = new ulong[12];
        if (!GetProcessMemoryInfo(h,counters,96) || (uint)counters[0]!=96 || counters[10]>counters[2])
            throw new Exception("Private working set unavailable");
        // Windows can trim all private pages. Include total resident pages for context.
        return new double[] { counters[10]/1048576.0, counters[2]/1048576.0 };
    }
    public static ulong TransferBytes(IntPtr h) {
        var counters = new ulong[6];
        if (!GetProcessIoCounters(h,counters)) throw new Exception("I/O counters unavailable");
        return counters[3]+counters[4];
    }
}
'@

function Save-ClientImage($Window, $Name) {
    $previous = [Desktop]::SetThreadDpiAwarenessContext([IntPtr](-4))
    $rect = New-Object int[] 4
    [void][Desktop]::GetClientRect($Window,$rect)
    $image = [Drawing.Bitmap]::new($rect[2],$rect[3])
    $graphics = [Drawing.Graphics]::FromImage($image)
    $dc = $graphics.GetHdc()
    [void][Desktop]::PrintWindow($Window,$dc,1)
    $graphics.ReleaseHdc($dc)
    $graphics.Dispose()
    $image.Save("$PWD\dist\$Name.png",[Drawing.Imaging.ImageFormat]::Png)
    $image.Dispose()
    [void][Desktop]::SetThreadDpiAwarenessContext($previous)
}

function Measure-Idle($App, $Mode) {
    Start-Sleep -Seconds 30
    if ($App.HasExited) { throw "$Mode process exited while settling (code $($App.ExitCode))" }
    $App.Refresh()
    $time = $App.TotalProcessorTime
    $io = [Desktop]::TransferBytes($App.Handle)
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $samples = foreach ($i in 1..60) {
        Start-Sleep -Milliseconds ([Math]::Max(0, [int]($i*1000-$clock.ElapsedMilliseconds)))
        if ($App.HasExited) { throw "$Mode process exited at sample $i (code $($App.ExitCode))" }
        $memory = [Desktop]::MemoryMiB($App.Handle)
        [PSCustomObject]@{ PrivateMiB=$memory[0]; TotalMiB=$memory[1] }
    }
    $App.Refresh()
    $cpu = ($App.TotalProcessorTime-$time).TotalSeconds * 100 / $clock.Elapsed.TotalSeconds / [Environment]::ProcessorCount
    $total = $samples.TotalMiB | Sort-Object
    $samples = $samples.PrivateMiB | Sort-Object
    "$Mode total working set median {0:F3} MiB peak {1:F3} MiB" -f (($total[29]+$total[30])/2),$total[-1]
    "$Mode CPU {0:F4}% median {1:F3} MiB peak {2:F3} MiB read/write {3} bytes" -f $cpu,(($samples[29]+$samples[30])/2),$samples[-1],([Desktop]::TransferBytes($App.Handle)-$io)
}

function Wait-Text($Control, $Expected) {
    $clock = [Diagnostics.Stopwatch]::StartNew()
    do {
        $text = [Desktop]::Send($Control,13)
        if ($text.StartsWith($Expected)) {return}
        Start-Sleep -Milliseconds 5
    } while ($clock.ElapsedMilliseconds -lt 13000)
    throw "Expected $Expected but read $text"
}

function Assert-Reading($Pattern) {
    $text = [Desktop]::Send($summary,13)
    if ($text -notmatch $Pattern) { throw "Expected $Pattern but read $text at line $($MyInvocation.ScriptLineNumber)" }
}

function Wait-Ready($Theme, $Timeout = 5000) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while (![Desktop]::IsWindowEnabled($Theme)) {
        if ($timer.ElapsedMilliseconds -gt $Timeout) { throw 'Desktop operation timed out' }
        Start-Sleep -Milliseconds 5
    }
}

function Assert-Protected {
    $database = [IO.File]::ReadAllBytes("$root\Nexdock\workspace.sqlite3")
    $pattern = 'example\.invalid|second\.invalid|127\.0\.0\.1|synthetic-marker'
    if ([Text.Encoding]::Unicode.GetString($database) -match $pattern -or
        [Text.Encoding]::Unicode.GetString($database,1,$database.Length-1) -match $pattern -or
        [Text.Encoding]::ASCII.GetString($database) -match $pattern) { throw 'Plaintext address found' }
}

$root = Join-Path $env:TEMP ('nexdock-test-'+[guid]::NewGuid().ToString('N'))
if ($Live) {
    $root = Join-Path $env:LOCALAPPDATA 'Nexdock\LiveTest'
    $saved = Test-Path -LiteralPath "$root\Nexdock\workspace.sqlite3"
    if (!$saved -and !$Server) { throw 'For first use, supply -Live -Server user@host.' }
}
$start = [Diagnostics.ProcessStartInfo]::new("$PWD\dist\Nexdock.exe")
$start.UseShellExecute = $false
$start.EnvironmentVariables['LOCALAPPDATA'] = $root
if ($Fixture) {
    if (!$Port) { throw 'Missing fixture port' }
    $start.FileName = "$PWD\dist\LoopbackTests.exe"
    $start.WorkingDirectory = $Fixture
}
$repeats = if ($DeploymentFixture) {2} elseif ($Fixture -or $Live) {1} elseif ($Benchmark) {5} else {2}
foreach ($run in 1..$repeats) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $app = [Diagnostics.Process]::Start($start)
    $failed = $false
    try {
        if (!$app.WaitForInputIdle(8000)) { throw 'Launch timed out' }
        do {
            $app.Refresh()
            $window = $app.MainWindowHandle
            if (!$window.ToInt64()) { Start-Sleep -Milliseconds 5 }
        } until ($window.ToInt64() -or $timer.ElapsedMilliseconds -gt 8000)
        [void][Desktop]::Send($window,0)
        $launch = $timer.Elapsed.TotalMilliseconds
        $summary = [Desktop]::GetDlgItem($window,3)
        $save = [Desktop]::GetDlgItem($window,1)
        $theme = [Desktop]::GetDlgItem($window,2)
        $address = [Desktop]::GetDlgItem($window,4)
        $test = [Desktop]::GetDlgItem($window,5)
        $refresh = [Desktop]::GetDlgItem($window,10)
        if ($Live) {
            Wait-Ready $theme
            $current = [Desktop]::Send($address,13)
            if (!$current) {
                if (!$Server) { throw 'No live profile. Supply -Live -Server user@host.' }
                [void][Desktop]::SendMessage($address,12,0,$Server)
                [void][Desktop]::Send($save,245)
                Wait-Text $summary 'Server saved'
                $current = [Desktop]::Send($address,13)
            }
            if (!$current -or ($Server -and $current -cne $Server)) { throw 'Live profile mismatch.' }
            foreach ($control in $test,$refresh) {
                if (![Desktop]::IsWindowEnabled($control) -or [Desktop]::Send($address,13) -cne $current) {
                    throw 'Live profile changed or unavailable.'
                }
                $timer.Restart()
                [void][Desktop]::Send($control,245)
                Wait-Ready $theme 13000
                $status = [Desktop]::Send($summary,13)
                if ($control -eq $test) {
                    if (!$status.StartsWith('Connection verified')) { throw "Access check failed. $status" }
                    "Access verified in {0:F0} ms" -f $timer.Elapsed.TotalMilliseconds
                } else {
                    if (!$status.StartsWith('Server usage')) { throw "Metrics failed. $status" }
                    Assert-Reading 'Updated .* UTC\. CPU \d+%\. RAM \d+%\. Root disk \(/\) \d+%'
                    "Snapshot in {0:F0} ms. {1}" -f $timer.Elapsed.TotalMilliseconds,$status.Substring($status.IndexOf('Updated'))
                }
            }
            continue
        }
        $expected = if ($Benchmark -or $HostedSample -or $run -eq 1) {'Add your first server'} else {'Server saved'}
        Wait-Text $summary $expected
        $ready = $timer.Elapsed.TotalMilliseconds
        if ($HostedSample) {
            [void][Desktop]::Send([Desktop]::GetDlgItem($window,11),245)
            if ($run -eq 1) { Wait-Text $summary 'Build history' }
            else { Wait-Text $summary 'Saved run' }
            $sha = 'b32cfdaa93ba07cb13860f6259b9d91de31f689d'
            $repo = 'Utkarsh-ily/Nexdock/examples/hello'
            if ($run -eq 1) {
                [void][Desktop]::SendMessage([Desktop]::GetDlgItem($window,12),12,0,$repo)
                [void][Desktop]::SendMessage([Desktop]::GetDlgItem($window,13),12,0,$sha)
                $button = [Desktop]::GetDlgItem($window,14)
                [void][Desktop]::Send($button,245)
                if ([Desktop]::IsWindowEnabled($button)) { throw 'Duplicate dispatch allowed' }
                Wait-Ready $theme 17000
                $message = [Desktop]::Send($summary,13)
                if ($message -notmatch '^Build requested.* Run (\d+) ') { throw $message }
                $id = $Matches[1]
                "Dispatched $id. Closing the desktop before inspecting the result."
                if ($Screenshot) { Save-ClientImage $window 'build-request' }
            } else {
                if (!([Desktop]::Send($summary,13)).Contains("Run $id ")) { throw 'Wrong saved run' }
                $confirm = [Desktop]::GetDlgItem($window,16)
                [void][Desktop]::Send($confirm,245)
                Wait-Ready $theme 17000
                for ($attempt=0; $attempt -lt 20; ++$attempt) {
                    $message = [Desktop]::Send($summary,13)
                    if (!$message.EndsWith("Run $id $repo $sha")) { throw "Unexpected run. $message" }
                    if ($message.StartsWith('Image built')) { break }
                    if ($message -notmatch '^Build (in progress|requested)') { throw $message }
                    Start-Sleep -Seconds 5
                    [void][Desktop]::Send($confirm,245)
                    Wait-Ready $theme 17000
                }
                Wait-Text $summary 'Image built'
                Wait-Text ([Desktop]::GetDlgItem($window,12)) $repo
                Wait-Text ([Desktop]::GetDlgItem($window,13)) $sha
                if (![Desktop]::IsWindowEnabled([Desktop]::GetDlgItem($window,17))) {throw 'Missing logs link'}
                [void][Desktop]::Send($theme,245)
                Wait-Ready $theme
                [void][Desktop]::SetWindowPos($window,[IntPtr]::Zero,0,0,720,615,6)
                if ($Screenshot) { Save-ClientImage $window 'build-success' }
                "Recovered and verified build $id."
            }
            continue
        }
        if ($DeploymentFixture) {
            if ($run -eq 1) {
                [void][Desktop]::SendMessage($address,12,0,"tester@127.0.0.1:$Port")
                [void][Desktop]::Send($save,245)
                Wait-Text $summary 'Server saved'
            }
            [void][Desktop]::Send([Desktop]::GetDlgItem($window,11),245)
            if ($run -eq 1) {
                [void][Desktop]::Send([Desktop]::GetDlgItem($window,15),245)
            } else {
                Wait-Text $summary 'Saved run'
                [void][Desktop]::Send([Desktop]::GetDlgItem($window,16),245)
            }
            Wait-Text $summary 'Image built'
            [void][Desktop]::PostMessage([Desktop]::GetDlgItem($window,18),256,13,0)
            Wait-Text $summary 'Ready to review'
            $launchApp = [Desktop]::GetDlgItem($window,20)
            if ($run -eq 2) {
                [void][Desktop]::Send([Desktop]::GetDlgItem($window,19),245)
                Wait-Text $summary 'App responded'
                Assert-Reading '172\.18\.0\.2:8080'
                if ([Desktop]::IsWindowEnabled($launchApp)) { throw 'Duplicate deploy enabled' }
                if ($Screenshot) { Save-ClientImage $window 'deployment-status' }
                continue
            }
            $name = [Desktop]::GetDlgItem($window,30)
            $value = [Desktop]::GetDlgItem($window,31)
            [void][Desktop]::SendMessage($name,12,0,'PATH')
            [void][Desktop]::SendMessage($value,12,0,'synthetic-marker $x ; & =')
            [void][Desktop]::Send($launchApp,245)
            Wait-Text $summary 'Check the variables'
            [void][Desktop]::SendMessage($name,12,0,'APP_TEST')
            Wait-Text $summary 'Ready to review'
            [void][Desktop]::SetWindowPos($window,[IntPtr]::Zero,0,0,720,615,6)
            Start-Sleep -Milliseconds 150
            if (![Desktop]::SendMessage($value,210,0,$null).ToInt64()) { throw 'Unmasked value' }
            if ($Screenshot) { Save-ClientImage $window 'deployment-fields' }
            [void][Desktop]::PostMessage($launchApp,245,0,0)
            $clock = [Diagnostics.Stopwatch]::StartNew()
            do {
                Start-Sleep -Milliseconds 20
                $popup = [Desktop]::GetLastActivePopup($window)
            } while ($popup -eq $window -and $clock.ElapsedMilliseconds -lt 5000)
            if ($popup -eq $window -or [Desktop]::Send($popup,13) -ne 'Confirm deployment') {
                throw 'Missing deployment confirmation'
            }
            [void][Desktop]::PostMessage([Desktop]::GetDlgItem($popup,6),245,0,0)
            Wait-Text $summary 'Deploying the image'
            if ([Desktop]::IsWindowEnabled($launchApp) -or [Desktop]::Send($name,13)) {
                throw 'Form was not cleared and locked'
            }
            continue # finally closes the window during transfer, then the second pass reopens it.
        }
        if ($Fixture) {
            # Exercise the selected second profile. The test build refuses any other destination.
            [void][Desktop]::SendMessage($address,12,0,'alice@example.invalid')
            [void][Desktop]::Send($save,245)
            Wait-Text $summary 'Server saved'
            [void][Desktop]::Send([Desktop]::GetDlgItem($window,8),245)
            Wait-Text $summary 'Add a server'
            [void][Desktop]::SendMessage($address,12,0,"tester@127.0.0.1:$Port")
            [void][Desktop]::Send($save,245)
            Wait-Text $summary 'Server saved'
            [void][Desktop]::Send($test,245)
            $result = if ($ExpectAccess) {'Connection verified'} else {'Could not connect'}
            Wait-Text $summary $result
            Assert-Reading 'No readings yet'
            if (!$ExpectAccess) {
                [void][Desktop]::Send($refresh,245)
                Wait-Text $summary 'Could not connect'
                Assert-Reading 'No readings yet'
                continue
            }
            $picker = [Desktop]::GetDlgItem($window,7)
            $timer.Restart()
            [void][Desktop]::PostMessage($refresh,256,13,0) # Enter
            Wait-Text $summary 'Reading server usage'
            "Refresh feedback {0:F1} ms" -f $timer.Elapsed.TotalMilliseconds
            if ([Desktop]::IsWindowEnabled($refresh) -or [Desktop]::IsWindowEnabled($picker)) {
                throw 'Overlapping refresh or profile change enabled'
            }
            [void][Desktop]::Send($refresh,245)
            $times = foreach ($i in 1..5) {
                $probe = [Diagnostics.Stopwatch]::StartNew()
                [void][Desktop]::Send($window,0)
                $probe.Elapsed.TotalMilliseconds
                Start-Sleep -Milliseconds 50
            }
            $sorted = $times | Sort-Object
            "Window response during SSH median {0:F2} ms slowest {1:F2} ms" -f $sorted[2],$sorted[-1]
            Wait-Text $summary 'Server usage'
            Assert-Reading 'Updated .* UTC\. CPU 25%\. RAM 75%\. Root disk \(/\) 40%'
            if ($Screenshot) { Save-ClientImage $window 'metrics' }
            # Expiry must happen in the visible window without a second request or input.
            Start-Sleep -Seconds 61
            Assert-Reading 'Stale .* UTC\. CPU 25%\. RAM 75%\. Root disk \(/\) 40%'
            'Visible expiry passed.'
            [void][Desktop]::Send($refresh,245)
            Wait-Text $summary 'Server usage'
            Assert-Reading 'Updated .* UTC\. CPU 25%\. RAM 75%\. Root disk \(/\) 40%'
            foreach ($case in 'partial','oversize') {
                [void][Desktop]::Send($refresh,245)
                Wait-Text $summary 'Metrics unavailable'
                Assert-Reading 'Stale .* UTC\. CPU 25%\. RAM 75%\. Root disk \(/\) 40%'
            }
            [void][Desktop]::Send($theme,245)
            Wait-Ready $theme
            [void][Desktop]::SetWindowPos($window,[IntPtr]::Zero,0,0,720,615,6)
            if ($Screenshot) { Save-ClientImage $window 'metrics-stale' }
            [void][Desktop]::Send($refresh,245)
            Wait-Text $summary 'Server usage'
            Assert-Reading 'Updated .* UTC\. CPU 25%\. RAM 75%\. Root disk \(/\) 60%'
            'Recovery passed. Checking expiry on restore.'
            [void][Desktop]::ShowWindow($window,6)
            Start-Sleep -Seconds 61
            [void][Desktop]::ShowWindow($window,9)
            Assert-Reading 'Stale .* UTC\. CPU 25%\. RAM 75%\. Root disk \(/\) 60%'
            [void][Desktop]::SendMessage($address,12,0,'other@example.invalid')
            Wait-Text $summary 'Unsaved changes'
            Assert-Reading 'No readings yet'
            if ([Desktop]::IsWindowEnabled($refresh)) { throw 'Edited profile can refresh' }
            [void][Desktop]::Send([Desktop]::GetDlgItem($window,8),245)
            Wait-Text $summary 'Server saved'
            [void][Desktop]::Send($refresh,245)
            Wait-Text $summary 'Server usage'
            Assert-Reading 'Updated .* UTC\. CPU 25%\. RAM 75%\. Root disk \(/\) 40%'
            [void][Desktop]::SendMessage($picker,334,0,$null)
            [void][Desktop]::SendMessage($window,273,65543,$null)
            Wait-Text $address 'alice@example.invalid'
            Assert-Reading 'No readings yet'
            continue
        }
        if ($run -eq 2 -and !$Benchmark) {
            Wait-Text $theme 'Dark mode'
            Wait-Text $address 'alice@example.invalid:2222'
            if (![Desktop]::IsWindowEnabled($test)) { throw 'Saved profile cannot be tested' }
            if (![Desktop]::IsWindowEnabled($refresh)) { throw 'Saved profile cannot refresh' }
            if ($Screenshot) { Save-ClientImage $window 'saved' }
            $picker = [Desktop]::GetDlgItem($window,7)
            $new = [Desktop]::GetDlgItem($window,8)
            $remove = [Desktop]::GetDlgItem($window,9)
            [void][Desktop]::Send($new,245)
            Wait-Text $summary 'Add a server'
            [void][Desktop]::SendMessage($address,12,0,'alice@EXAMPLE.invalid:02222')
            [void][Desktop]::Send($save,245)
            Wait-Text $summary 'Already saved'
            if ([Desktop]::IsWindowEnabled($test)) { throw 'Unsaved profile can connect' }
            if ([Desktop]::IsWindowEnabled($refresh)) { throw 'Unsaved profile can refresh' }
            [void][Desktop]::SendMessage($address,12,0,'bob@second.invalid')
            [void][Desktop]::Send($save,245)
            Wait-Text $summary 'Server saved'
            if (![Desktop]::IsWindowEnabled($picker)) { throw 'Cannot select profiles' }
            Assert-Protected
            if ($Screenshot) { Save-ClientImage $window 'profiles' }
            [void][Desktop]::SendMessage($picker,334,0,$null) # CB_SETCURSEL
            [void][Desktop]::SendMessage($window,273,65543,$null) # CBN_SELCHANGE
            Wait-Text $address 'alice@example.invalid:2222'
            [void][Desktop]::SendMessage($address,12,0,'alice@edited.invalid')
            [void][Desktop]::Send($save,245)
            Wait-Text $summary 'Server saved'
            Wait-Text $address 'alice@edited.invalid'
            [void][Desktop]::Send($remove,245)
            Wait-Text $summary 'Remove this profile?'
            if ($Screenshot) { Save-ClientImage $window 'confirm' }
            [void][Desktop]::Send($remove,245)
            Wait-Text $summary 'Server saved'
            Wait-Text $address 'alice@edited.invalid'
            [void][Desktop]::Send($remove,245)
            [void][Desktop]::Send($new,245)
            Wait-Text $summary 'Server saved'
            Wait-Text $address 'bob@second.invalid'
            [void][Desktop]::Send($remove,245)
            [void][Desktop]::Send($new,245)
            $expected = 'Add your first server'
            Wait-Text $summary $expected
            if ([Desktop]::IsWindowEnabled($test)) { throw 'Removed profile can connect' }
        } else {
            if ([Desktop]::IsWindowEnabled($test)) { throw 'Empty profile must not connect' }
            if ([Desktop]::IsWindowEnabled($refresh)) { throw 'Empty profile can refresh' }
            if ($Screenshot) { Save-ClientImage $window 'dark' }
            $timer.Restart()
            [void][Desktop]::Send($theme,245)
            Wait-Text $theme 'Dark mode'
            Wait-Text $summary $expected
            $toggle = $timer.Elapsed.TotalMilliseconds
            Wait-Ready $theme
            if ($Screenshot) { Save-ClientImage $window 'light' }
            [void][Desktop]::Send($theme,245)
            Wait-Text $theme 'Light mode'
            Wait-Ready $theme
            Wait-Text $summary $expected
            if (!$Benchmark) {
                $builds = [Desktop]::GetDlgItem($window,11)
                [void][Desktop]::PostMessage($builds,256,13,0)
                Wait-Text $summary 'Build history'
                $source = [Desktop]::GetDlgItem($window,12)
                $revision = [Desktop]::GetDlgItem($window,13)
                $submit = [Desktop]::GetDlgItem($window,14)
                [void][Desktop]::SendMessage($source,12,0,'example/repo/../unsafe')
                [void][Desktop]::SendMessage($revision,12,0,('a' * 40))
                [void][Desktop]::Send($submit,245)
                Wait-Text $summary 'Check the source'
                [void][Desktop]::SendMessage($source,12,0,'example/repo')
                [void][Desktop]::SendMessage($revision,12,0,'main')
                [void][Desktop]::Send($submit,245)
                Wait-Text $summary 'Check the source'
                if ([Desktop]::IsWindowEnabled([Desktop]::GetDlgItem($window,17))) {throw 'Invalid logs link'}
                if ($Screenshot) { Save-ClientImage $window 'build-invalid' }
                [void][Desktop]::Send([Desktop]::GetDlgItem($window,18),245)
                Wait-Text $summary 'Choose a successful build'
                foreach ($id in 19,20,30,31,32,33) {
                    if ([Desktop]::IsWindowEnabled([Desktop]::GetDlgItem($window,$id))) { throw 'Invalid deployment enabled' }
                }
                [void][Desktop]::Send($builds,245)
                Wait-Text $summary $expected
                [void][Desktop]::PostMessage($theme,256,13,0)
                Wait-Text $theme 'Dark mode'
                Wait-Ready $theme
                Wait-Text $summary $expected
                [void][Desktop]::SetWindowPos($window,[IntPtr]::Zero,0,0,720,615,6)
                if ($Screenshot) { Save-ClientImage $window 'compact' }
                [void][Desktop]::SendMessage($address,12,0,'missing-host')
                [void][Desktop]::Send($save,245)
                Wait-Text $summary 'Check the address'
                [void][Desktop]::SendMessage($address,12,0,'alice@example.invalid:2222')
                [void][Desktop]::Send($save,245)
                Wait-Text $summary 'Server saved'
                $expected = 'Server saved'
            }
            "Run $run launch {0:F1} ms loaded {1:F1} ms theme {2:F1} ms" -f $launch,$ready,$toggle
        }
        $sample = $Benchmark -and !$LaunchOnly -and $run -eq $repeats
        if ($sample) { Measure-Idle $app 'Visible' }
        [void][Desktop]::ShowWindow($window,6)
        if ($sample) { Measure-Idle $app 'Minimized' }
        [void][Desktop]::ShowWindow($window,9)
        Wait-Text $summary $expected
    } catch {
        $failed = $true
        throw
    } finally {
        try {
            if (!$app.HasExited) {
                [void]$app.CloseMainWindow()
                if (!$app.WaitForExit(4000) -or $app.ExitCode -ne 0) { throw 'Unclean exit' }
            } elseif (!$failed) {
                throw "Unexpected early exit (code $($app.ExitCode))"
            }
        } finally { $app.Dispose() }
    }
}
if (!$Live) { Assert-Protected }
'Local desktop checks passed.'
