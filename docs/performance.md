# Windows release baseline

Measured on 2026-12-30 using the milestone 1 build. The unsigned x64 executable was 176,128 bytes (172 KiB), distributed as one file with no installer or companion process. SHA-256 of the measured file was `59CACA20A558CB79C6292EB6488265299407470E41D0EC9B5B953FAA3F44A86C`.

Windows 11 Home build 26300, 125% display scale, Core i5-12450H (12 logical processors), 7.65 GiB usable RAM, My Custom Plan 1. Visual Studio Build Tools 18, Windows SDK 10.0.26100.0, optimized static runtime build. The separate local API used Node.js 24.11.1 and PostgreSQL 17.12.

## Results

| Five repeat launches | API ready | API stopped |
|---|---:|---:|
| Median time to a responsive window | 132.8 ms | 81.2 ms |
| Median time to a confirmed status | 250.2 ms | 2,132.3 ms |
| Median theme change | 83.1 ms | 33.4 ms |
| Slowest theme change | 116.3 ms | 74.0 ms |

The readiness check runs off the UI thread. With the API stopped, the window responds before the connection attempt finishes. These small samples describe separate runs on a shared desktop. They do not establish that the API caused a difference in rendering time. The first launch of a newly built copy in a separate checkout took 929 ms in one smoke test. A first boot after restart was not measured.

| Connected, 60 samples | Visible | Minimized |
|---|---:|---:|
| Average CPU, percentage of machine capacity | 0.0000% | 0.0195% |
| Median private working set | 0.449 MiB | 0.785 MiB |
| Peak sampled private working set | 0.727 MiB | 2.070 MiB |
| Process read and write bytes | 0 | 0 |

Private working set counts only resident pages private to this process. Windows may trim these pages. A separate minimized spot check showed 12,201,984 bytes of total working set and 3,751,936 bytes of private commit. CPU time has finite resolution. Zero in this table means no change detectable in that sample.

The API log showed no idle probes. The process I/O counters combine read and write transfers across devices. Network and disk traffic were not independently instrumented. The server and database are outside these client measurements. Streaming workloads, long-term memory growth and a cold reboot remain unmeasured.

## Reproduce

Build from the repository root on x64 Windows without a debugger. Use the [local setup](../README.md) to start the API in a separate terminal.

```powershell
pnpm desktop:build
pnpm desktop:bench -Expect Ready
```

Stop the API and run `pnpm desktop:bench -LaunchOnly` for the five offline launches. Omit `-LaunchOnly` to collect additional offline idle samples.

The [test script](../tests/desktop.ps1) uses a stopwatch from process creation to a responsive main window, then reads the status label. It times a theme button click through synchronous repaint, excluding monitor scan-out. After 30 seconds to settle in each state, it samples once per second for 60 seconds using Windows process counters. Every run checks retry or refresh, minimize, restore and clean exit. Use the same machine and power plan to compare future builds. Investigate sustained idle work and repeatable slowdowns before setting hard budgets.
