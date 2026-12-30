# Windows release measurements

## Milestone 5 — Public GitHub image builds

Measured on 2026-12-30 from the staged desktop changes based on `59db6c9` on the same Windows 11 machine, toolchain and power plan as milestone 4. The unsigned standalone executable is 247,808 bytes (242 KiB), up 34.5 KiB for the new view, request handling and saved run ID. SHA-256 is `1BC66B04CFFFB421194DCB64C9BCAE92722E5A3F6EEDBF2796A21001BB0A7B9C`. GitHub CLI 2.102.0 was used only for build requests and status. No Docker engine or permanent helper runs on the desktop.

| Five repeat launches | Responsive window, median / slowest | Local data loaded, median / slowest | Theme switch, median / slowest |
|---|---:|---:|---:|
| Milestone 5, before compact view adjustments | 107.1 / 149.4 ms | 136.7 / 196.1 ms | 103.9 / 121.8 ms |
| Milestone 5, final release | 178.1 / 315.5 ms | 231.7 / 353.9 ms | 220.9 / 267.3 ms |
| Milestone 4, paired comparison | 158.7 / 182.1 ms | 195.6 / 221.5 ms | 151.1 / 222.1 ms |
| Milestone 5, paired comparison | 172.0 / 192.5 ms | 225.2 / 249.7 ms | 167.6 / 203.5 ms |

The clean checkout's first offline smoke launch took 1,764.1 ms. That was the first execution at that path, not a reboot measurement. Following the slower theme result we compared the two releases directly with `-Benchmark -LaunchOnly`. The paired medians rose 13.3 ms for launch, 29.6 ms for local load and 16.5 ms for the theme change. Startup now creates additional native controls, and a new database performs one more schema upgrade. The empty-workspace test never starts GitHub CLI. Timings varied substantially across runs, so these possible contributors have not been isolated.

| Final release, 60 samples per state | Visible | Minimized |
|---|---:|---:|
| Average CPU, percentage of machine capacity | 0.0000% | 0.0000% |
| Total working set, median / peak | 16.813 / 18.305 MiB | 16.203 / 16.605 MiB |
| Private working set, median / peak | 0.625 / 2.117 MiB | 0.012 / 0.414 MiB |
| Process read and write bytes | 0 | 0 |

Compared with milestone 4, total median resident memory rose 0.622 MiB visible and 0.191 MiB minimized. Private pages are subject to trimming. Before the compact view adjustments, median private memory was 0.656 / 0.363 MiB and sampled CPU was 0.0195 / 0.0022 percent visible / minimized. The final run recorded no detectable CPU change. Both runs passed through restore and clean exit. Other test processes overlapped sampling. The counters cover the idle release process only.

The [hosted sample](https://github.com/Utkarsh-ily/Nexdock/actions/runs/52753808413) ran independently on Ubuntu. The Windows test closed and reopened before checking the exact run. The runner saved an image archive of 4,673,024 bytes. No image was transferred to the desktop. The test did not measure runner CPU, network traffic, GitHub CLI peak memory, a continuous log stream, long-term leaks or a cold reboot.

## Milestone 4 — On-demand Ubuntu metrics

Measured on 2026-12-30 from the working tree based on `31f56a2` with the same Windows 11 x64 machine, power plan, toolchain and [procedure](#reproduce). The unsigned standalone executable is 212,480 bytes (207.5 KiB), up 18.5 KiB for collection, validation and display. SHA-256 is `EC2159E1A44E200938CF98AF1A0E757922537B25D0C289760888E5BF015A8763`. An intermediate build with C runtime timestamp formatting was 243,200 bytes. Switching to Windows date and time formatting saved 30 KiB. The desktop has no new runtime dependencies.

| Five repeat launches | Responsive window, median / slowest | Local data loaded, median / slowest | Theme switch, median / slowest |
|---|---:|---:|---:|
| Milestone 4, first launch series | 216.9 / 319.1 ms | 294.4 / 362.9 ms | 159.9 / 223.1 ms |
| Milestone 3, paired run | 148.8 / 166.0 ms | 194.7 / 208.6 ms | 168.5 / 188.0 ms |
| Milestone 4, paired run | 128.7 / 141.9 ms | 167.2 / 183.3 ms | 105.5 / 187.0 ms |
| Milestone 4, second launch series | 170.7 / 278.8 ms | 202.2 / 333.1 ms | 206.4 / 259.1 ms |
| Milestone 4, third launch series | 175.8 / 197.3 ms | 221.1 / 238.8 ms | 153.8 / 219.7 ms |

The first series was slower than milestone 3's published benchmark. To check this, we rebuilt the previous release under `dist/` and ran `-Benchmark -LaunchOnly` on each build back to back in separate Windows PowerShell processes. The slowdown did not repeat in that comparison. Launches and theme switches varied across runs on the shared desktop. All three longer runs had higher theme-switch medians than milestone 3's 132.0 ms. The empty workspace has no active metrics timer or SSH operation. These results do not establish a consistent speed change.

Two initial idle runs ended with “Process has exited” during cleanup. The harness had been sampling process counters even after the window closed. We discarded both minimized measurements. The harness now checks for early exit after settling and at every sample, records the exit code on failure and preserves errors during cleanup. The cause of those exits is unknown.

| Completed rerun, 60 samples per state | Visible | Minimized |
|---|---:|---:|
| Average CPU, percentage of machine capacity | 0.0000% | 0.0000% |
| Total working set, median / peak | 16.191 / 16.559 MiB | 16.012 / 16.016 MiB |
| Private working set, median / peak | 0.578 / 0.945 MiB | 0.395 / 0.398 MiB |
| Process read and write bytes | 0 | 0 |

The third run passed through restore and clean exit. Compared with milestone 3, median private memory fell 0.266 MiB visible and rose 0.266 MiB minimized. Total resident memory rose 1.826 MiB visible and 14.903 MiB minimized. Most of the minimized difference was shared pages. Windows trimmed much less of the working set in this run. We did not isolate why, so the earlier low minimized footprint should not be assumed. Zero CPU means no change detectable at the process counter resolution. The separate loopback tests overlapped part of sampling. The figures cover only the idle release process. Independent network and disk traces, SSH client resource costs, cold boot, long-term memory growth and a real VPS workload were not measured.

The [loopback test](../tests/ssh.py) ran against a separate desktop build with a disposable SSH identity. With the first reply delayed by one second, pressing Enter on **Refresh metrics** took 107.8 and 87.0 ms to update the status text in two complete runs. During those requests five synchronous window message probes per run took 0.94 and 0.17 ms at the median and 1.34 and 0.54 ms at the slowest. These measure message handling, not frame presentation. The test waited 61 seconds each while visible and minimized and verified the exact SSH event sequence, including no automatic reconnect. There is no continuous update stream.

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
