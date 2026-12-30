param(
    [switch]$Benchmark,
    [switch]$LaunchOnly,
    [switch]$Screenshot,
    [ValidateSet('Offline','Ready','Unavailable','Invalid')]$Expect = 'Offline'
)
$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot\.."
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class Desktop {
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
    public static double PrivateMiB(IntPtr h) {
        // x64 PROCESS_MEMORY_COUNTERS_EX2, PrivateWorkingSetSize at offset 80.
        var counters = new ulong[12];
        if (!GetProcessMemoryInfo(h,counters,96) || counters[10]==0)
            throw new Exception("Private working set unavailable");
        return counters[10]/1048576.0;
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
        [Desktop]::PrivateMiB($App.Handle)
    }
    $App.Refresh()
    $cpu = ($App.TotalProcessorTime-$time).TotalSeconds * 100 / $clock.Elapsed.TotalSeconds / [Environment]::ProcessorCount
    $samples = $samples | Sort-Object
    "$Mode CPU {0:F4}% median {1:F3} MiB peak {2:F3} MiB read/write {3} bytes" -f $cpu,(($samples[29]+$samples[30])/2),$samples[-1],([Desktop]::TransferBytes($App.Handle)-$io)
}

function Assert-Status($Window) {
    $expectedText = @{Ready='All systems ready';Offline='Control plane offline';Unavailable='Database unavailable';Invalid='Unexpected response'}
    $label = [Desktop]::GetDlgItem($Window,3)
    $clock = [Diagnostics.Stopwatch]::StartNew()
    do {
        $text = [Desktop]::Send($label,13)
        if ($text.StartsWith($expectedText[$Expect])) {return}
        Start-Sleep -Milliseconds 15
    } while ($clock.ElapsedMilliseconds -lt 7000)
    throw "Expected $Expect but read $text"
}

$repeats = if ($Benchmark) {5} else {1}
foreach ($run in 1..$repeats) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $app = [Diagnostics.Process]::Start("$PWD\dist\Nexdock.exe")
    try {
        if (!$app.WaitForInputIdle(8000)) { throw 'Launch timed out' }
        do {
            $app.Refresh()
            $window = $app.MainWindowHandle
            if (!$window.ToInt64()) { Start-Sleep -Milliseconds 5 }
        } until ($window.ToInt64() -or $timer.ElapsedMilliseconds -gt 8000)
        [void][Desktop]::Send($window,0)
        $launch = $timer.Elapsed.TotalMilliseconds
        Assert-Status $window
        $ready = $timer.Elapsed.TotalMilliseconds
        $theme = [Desktop]::GetDlgItem($window,2)
        if ($Screenshot) { Save-ClientImage $window 'dark' }
        $timer.Restart()
        [void][Desktop]::Send($theme,245)
        $toggle = $timer.Elapsed.TotalMilliseconds
        if ([Desktop]::Send($theme,13) -ne 'Dark mode') { throw 'Theme did not change' }
        if ($Screenshot) { Save-ClientImage $window 'light' }
        [void][Desktop]::Send($theme,245)
        if (!$Benchmark) {
            # WM_KEYDOWN Enter is routed through the app's keyboard handler.
            [void][Desktop]::PostMessage($theme,256,13,0)
            $timer.Restart()
            while ([Desktop]::Send($theme,13) -ne 'Dark mode') {
                if ($timer.ElapsedMilliseconds -gt 2000) { throw 'Enter did not activate theme' }
                Start-Sleep -Milliseconds 15
            }
            [void][Desktop]::SetWindowPos($window,[IntPtr]::Zero,0,0,720,550,6)
            if ($Screenshot) { Save-ClientImage $window 'compact' }
        }
        [void][Desktop]::Send([Desktop]::GetDlgItem($window,1),245)
        Assert-Status $window
        "$Expect run $run launch {0:F1} ms status {1:F1} ms theme {2:F1} ms" -f $launch,$ready,$toggle
        $sample = $Benchmark -and !$LaunchOnly -and $run -eq $repeats
        if ($sample) { Measure-Idle $app 'Visible' }
        [void][Desktop]::ShowWindow($window,6)
        if ($sample) { Measure-Idle $app 'Minimized' }
        [void][Desktop]::ShowWindow($window,9)
        Assert-Status $window
    } finally {
        [void]$app.CloseMainWindow()
        if (!$app.WaitForExit(4000) -or $app.ExitCode -ne 0) { throw 'Unclean exit' }
        $app.Dispose()
    }
}
