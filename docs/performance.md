# Windows release measurements

## Milestone 3 — Multiple profiles and direct SSH checks

Measured on 2026-12-30 from the working tree based on `f7deb1c`. The Windows 11 x64 machine, power plan, toolchain and [test procedure](#reproduce) match milestone 2. The unsigned standalone executable is 193,536 bytes (189 KiB), an increase of 9.5 KiB. Its SHA-256 is `FBA70E3D7AD8D1AC5B61C32A7CD8A4EB1EAEB6161920812DE79C344CD3EB57D6`. Python and AsyncSSH are only used for the integration test.

| Five repeat launches | Responsive window, median / slowest | Local data loaded, median / slowest | Theme switch, median / slowest |
|---|---:|---:|---:|
| Milestone 3, first run | 172.6 / 193.1 ms | 215.8 / 229.5 ms | 138.4 / 188.3 ms |
| Milestone 2, comparison run | 104.1 / 285.7 ms | 152.2 / 413.3 ms | 140.4 / 312.8 ms |
| Milestone 3, comparison run | 93.9 / 112.3 ms | 137.9 / 146.5 ms | 128.0 / 149.4 ms |
| Milestone 3, full benchmark rerun | 152.8 / 213.2 ms | 184.3 / 257.6 ms | 132.0 / 167.0 ms |

The first sample was slower than the historical baseline. Running the two builds back to back with `-Benchmark -LaunchOnly` did not reproduce that slowdown. The full rerun was slower again. These results vary too much to establish a speed improvement. The workload was an empty workspace on a shared desktop. First launch after reboot, a full profile list and active metrics streaming were not measured.

| Idle, 60 samples per state | Visible | Minimized |
|---|---:|---:|
| Average CPU, percentage of machine capacity | 0.0000% | 0.0000% |
| Total working set, median / peak | 14.365 / 16.199 MiB | 1.109 / 3.570 MiB |
| Private working set, median / peak | 0.844 / 1.199 MiB | 0.129 / 0.465 MiB |
| Process read and write bytes | 0 | 0 |

The first run stopped during minimized sampling with “Private working set unavailable” when the harness rejected a zero reading. The updated harness checks the Windows counter structure size and the private count against total resident bytes. The table uses the complete rerun. Windows can trim pages when memory is tight. Zero CPU means no change detectable with the process counters. Read and write totals cover the desktop process, with no separate disk or network trace. The SSH tests ran separately in other processes during part of sampling. No real server was used.

## Milestone 2 — Standalone workspace

Measured on 2026-12-30 from a clean copy of the pending source based on `3d5b275`. The native x64 build uses the Windows SQLite and data protection libraries. The unsigned executable is 183,808 bytes (179.5 KiB), up 7.5 KiB from milestone 1. SHA-256 of the measured binary is `47086A064971DD8E4EC037DE854D786D6FE3D797E93A1BECB186BA606F7497A6`.

| Five repeat launches | Median | Slowest |
|---|---:|---:|
| First responsive window | 107.7 ms | 130.0 ms |
| Local workspace loaded | 135.5 ms | 169.5 ms |
| Theme switch | 136.7 ms | 140.3 ms |

The first smoke launch in a new build folder took 795 ms. The first launch of the copied executable in the project output folder took 1,259 ms. Neither run followed a reboot. The five repeats used an isolated workspace with no saved server. The application opened and loaded local data without the former API or database service.

The repeat launch median falls between the two earlier measurements. Theme switches were slower than the original in-memory toggle. In the first local implementation a theme switch waited for the database update and took 187 ms at the median. The current build repaints before waiting for the background save. The benchmark checks the visible button state separately from the completion of that save.

| 60 samples | Visible | Minimized |
|---|---:|---:|
| Average CPU, percentage of machine capacity | 0.0000% | 0.0412% |
| Median private working set | 1.379 MiB | 1.143 MiB |
| Peak sampled private working set | 1.816 MiB | 1.219 MiB |
| Process read and write bytes | 0 | 0 |

Private working set excludes shared pages. Total working set in a separate visible spot check was 16.4 MiB. The measured process had no SSH operation in flight. Windows can trim resident pages and CPU counters have finite resolution. A previous build was also idle during part of this run. The desktop was shared with other workloads. No separate network trace, long-running leak test, real VPS or cold reboot was used.

### Reproduce

Use the same machine and power plan described below, with a release build outside a debugger. Run from the project root in Windows PowerShell.

```powershell
.\apps\desktop\build.ps1
.\tests\desktop.ps1
.\tests\desktop.ps1 -Benchmark
```

The [smoke test](../tests/desktop.ps1) sets a temporary Local AppData directory for the child, checks storage and restarts the executable. Benchmark mode launches five times, measures responsiveness and theme changes using a stopwatch and Windows messages, then measures process counters once per second for 60 seconds each, visible and minimized, after 30 seconds of settling in each state. Use `-Benchmark -LaunchOnly` for a shorter run.

## Milestone 1 — Historical API prototype

Measured on 2026-12-30 using the milestone 1 build. The unsigned x64 executable was 176,128 bytes (172 KiB), distributed as one file with no installer or companion process. SHA-256 of the measured file was `59CACA20A558CB79C6292EB6488265299407470E41D0EC9B5B953FAA3F44A86C`.

Windows 11 Home build 26300, 125% display scale, Core i5-12450H (12 logical processors), 7.65 GiB usable RAM, My Custom Plan 1. Visual Studio Build Tools 18, Windows SDK 10.0.26100.0, optimized static runtime build. The separate local API used Node.js 24.11.1 and PostgreSQL 17.12.

### Results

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
