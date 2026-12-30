# Nexdock

Nexdock is a standalone Windows desktop app for managing your own VPS. Open the x64 executable to manage server profiles, switch themes, check SSH access or view server usage. There is no Nexdock account, central server, local web service or database setup.

## Run

Open `Nexdock.exe` on Windows 11 x64. The unsigned executable can run by itself. The first launch creates a small SQLite database for your Windows user. You can work offline.

1. Enter an SSH address such as `alice@example.invalid` or `alice@example.invalid:2222`. Replace the example with your own username and server. Use a DNS hostname or IPv4 address. The default port is 22.
2. Choose **Save**. Choose **New** to add another address. With multiple profiles, use the list to select one. Edit its address and save to update it, or choose **Cancel** to discard edits. Saving stays offline.
3. To verify access, choose **Test connection**. The check uses the Windows OpenSSH client and a key already loaded in your Windows SSH agent. The server must already have a verified host key in OpenSSH's known hosts. Nexdock will not approve a new or changed host key for you.
4. A successful check runs the fixed command `true` and disconnects. It confirms access at that moment. There is no background polling.
5. Choose **Refresh metrics** on a saved Ubuntu LTS profile to read CPU, RAM and root disk usage over a separate SSH connection. This uses the same trust and key requirements as the access check. It requires no installation or elevated privileges.
6. To forget a saved address, select it and choose **Remove**, then **Confirm**. This leaves the VPS, SSH keys and known hosts unchanged.

### Reading the dashboard

CPU shows the percentage of time outside idle and I/O wait across all CPUs over a one-second interval. RAM shows the share of total memory unavailable for new work. Root disk shows used space divided by total space on the filesystem mounted at `/`. Values are rounded to whole percentages. A dash means no reading is available.

The timestamp is the time your PC received the snapshot in UTC. **Stale** means 60 seconds have passed or the latest refresh failed. The previous values remain visible until a successful refresh, a profile change or an address edit. Snapshots stay in memory only. Restoring the window checks the age without reconnecting.

If metrics are unavailable, test access and check that the server can read `/proc/stat` and `/proc/meminfo` and run GNU `df`. Extra output from shell startup files can also invalidate the response.

If a check fails, confirm the address and port, verify your server's host key independently and check your [Windows OpenSSH key setup](https://learn.microsoft.com/en-us/windows-server/administration/openssh/openssh_keymanagement). The check ignores SSH config aliases and jump hosts. It supports direct public-key authentication only. Never paste a password or private key into the address field.

## Local data

`%LOCALAPPDATA%\Nexdock\workspace.sqlite3` contains the theme and up to 64 addresses and SSH usernames protected by [Windows DPAPI](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata). The theme is plain. Each address is visible in the app to the signed-in Windows user. Keep using the same Windows profile on the same computer to reopen it. Copying the executable to a different computer leaves this data behind.

The app upgrades a single saved profile automatically. Older versions cannot open the upgraded database. If another window has changed the profiles, **Reload** opens the latest saved list and discards unsaved edits in the current window.

## Build and test

Install Visual Studio Build Tools with Desktop development with C++ and the Windows 11 SDK. Run in Windows PowerShell from the repository root.

```powershell
.\apps\desktop\build.ps1
.\tests\desktop.ps1
.\dist\Nexdock.exe
```

The build compiles the app and runs native storage, validation and process tests. The desktop smoke test uses an isolated profile and a reserved example address. No VPS or personal SSH key is required. The optional pnpm aliases are `pnpm test`, `pnpm desktop` and `pnpm desktop:bench`. The desktop executable has no package dependencies.

For the separate SSH integration test, install Windows OpenSSH Client and use Python with [AsyncSSH](https://asyncssh.readthedocs.io/en/latest/api.html). With uv installed, run the following from the project root.

```powershell
.\apps\desktop\build.ps1 -Loopback
uv run --isolated --no-project --with asyncssh==2.25.0 python tests\ssh.py
```

This builds a test-only executable restricted to a loopback address. The test creates temporary keys and a private known-hosts file, exercises the desktop buttons and checks the disposable server's authentication and command events. The release executable uses the Windows SSH agent and the normal known-hosts file.

### Optional live check

Only run this on a server you own and have authorized for testing. Verify its host key and load the correct key into the Windows SSH agent first. The first command below saves the address in a separate Windows user profile under `%LOCALAPPDATA%\Nexdock\LiveTest` using the same DPAPI protection as the app. Replace the reserved example with your SSH address. Subsequent runs can reuse the saved profile with the second command.

```powershell
.\tests\desktop.ps1 -Live -Server user@example.invalid
.\tests\desktop.ps1 -Live
```

Each run uses the release executable to check access and request a single read-only snapshot. It refuses a different address once configured. Keep host details, keys and live results out of source control. Offline tests, benchmarks and CI do not use the live profile.

The [roadmap](docs/roadmap.md) covers planned deployment features. See the [performance report](docs/performance.md) for release measurements.
