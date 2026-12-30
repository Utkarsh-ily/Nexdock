param([switch]$Benchmark,[switch]$LaunchOnly,[switch]$Screenshot,
      [string]$Fixture,[ValidateRange(1,65535)][int]$Port,[switch]$ExpectAccess)
$ErrorActionPreference = 'Stop'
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
    $App.Refresh()
    $time = $App.TotalProcessorTime
    $io = [Desktop]::TransferBytes($App.Handle)
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $samples = foreach ($i in 1..60) {
        Start-Sleep -Milliseconds ([Math]::Max(0, [int]($i*1000-$clock.ElapsedMilliseconds)))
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

function Wait-Saved($Theme) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while (![Desktop]::IsWindowEnabled($Theme)) {
        if ($timer.ElapsedMilliseconds -gt 5000) { throw 'Settings did not finish saving' }
        Start-Sleep -Milliseconds 5
    }
}

function Assert-Protected {
    $database = [IO.File]::ReadAllBytes("$root\Nexdock\workspace.sqlite3")
    $pattern = 'example\.invalid|second\.invalid|127\.0\.0\.1'
    if ([Text.Encoding]::Unicode.GetString($database) -match $pattern -or
        [Text.Encoding]::Unicode.GetString($database,1,$database.Length-1) -match $pattern -or
        [Text.Encoding]::ASCII.GetString($database) -match $pattern) { throw 'Plaintext address found' }
}

$root = Join-Path $env:TEMP ('nexdock-test-'+[guid]::NewGuid().ToString('N'))
$start = [Diagnostics.ProcessStartInfo]::new("$PWD\dist\Nexdock.exe")
$start.UseShellExecute = $false
$start.EnvironmentVariables['LOCALAPPDATA'] = $root
if ($Fixture) {
    if (!$Port) { throw 'Missing fixture port' }
    $start.FileName = "$PWD\dist\LoopbackTests.exe"
    $start.WorkingDirectory = $Fixture
}
$repeats = if ($Fixture) {1} elseif ($Benchmark) {5} else {2}
foreach ($run in 1..$repeats) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $app = [Diagnostics.Process]::Start($start)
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
        $expected = if ($Benchmark -or $run -eq 1) {'Add your first server'} else {'Server saved'}
        Wait-Text $summary $expected
        $ready = $timer.Elapsed.TotalMilliseconds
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
            continue
        }
        if ($run -eq 2 -and !$Benchmark) {
            Wait-Text $theme 'Dark mode'
            Wait-Text $address 'alice@example.invalid:2222'
            if (![Desktop]::IsWindowEnabled($test)) { throw 'Saved profile cannot be tested' }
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
            if ($Screenshot) { Save-ClientImage $window 'dark' }
            $timer.Restart()
            [void][Desktop]::Send($theme,245)
            Wait-Text $theme 'Dark mode'
            Wait-Text $summary $expected
            $toggle = $timer.Elapsed.TotalMilliseconds
            Wait-Saved $theme
            if ($Screenshot) { Save-ClientImage $window 'light' }
            [void][Desktop]::Send($theme,245)
            Wait-Text $theme 'Light mode'
            Wait-Saved $theme
            Wait-Text $summary $expected
            if (!$Benchmark) {
                [void][Desktop]::PostMessage($theme,256,13,0)
                Wait-Text $theme 'Dark mode'
                Wait-Saved $theme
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
    } finally {
        [void]$app.CloseMainWindow()
        if (!$app.WaitForExit(4000) -or $app.ExitCode -ne 0) { throw 'Unclean exit' }
        $app.Dispose()
    }
}
Assert-Protected
'Local desktop checks passed.'
