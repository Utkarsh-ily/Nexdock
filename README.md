# Nexdock

Nexdock is a standalone Windows desktop app for managing your own VPS. Open the x64 executable to manage server profiles, switch themes or check SSH access. There is no Nexdock account, central server, local web service or database setup.

## Run

Open `Nexdock.exe` on Windows 11 x64. The unsigned executable can run by itself. The first launch creates a small SQLite database for your Windows user. You can work offline.

1. Enter an SSH address such as `alice@example.invalid` or `alice@example.invalid:2222`. Replace the example with your own username and server. Use a DNS hostname or IPv4 address. The default port is 22.
2. Choose **Save**. Choose **New** to add another address. With multiple profiles, use the list to select one. Edit its address and save to update it, or choose **Cancel** to discard edits. Saving stays offline.
3. To verify access, choose **Test connection**. The check uses the Windows OpenSSH client and a key already loaded in your Windows SSH agent. The server must already have a verified host key in OpenSSH's known hosts. Nexdock will not approve a new or changed host key for you.
4. A successful check runs the fixed command `true` and disconnects. It confirms access at that moment. There is no background polling.
5. To forget a saved address, select it and choose **Remove**, then **Confirm**. This leaves the VPS, SSH keys and known hosts unchanged.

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

The [roadmap](docs/roadmap.md) covers planned monitoring and deployment features. See the [performance report](docs/performance.md) for release measurements.
