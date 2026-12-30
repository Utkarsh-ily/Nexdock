# Nexdock

Nexdock is a standalone Windows desktop app for managing your own VPS. Open the x64 executable to save a server profile, switch themes or check SSH access. There is no Nexdock account, central server, local web service or database setup.

## Run

Open `Nexdock.exe` on Windows 11 x64. The unsigned executable can run by itself. The first launch creates a small SQLite database for your Windows user. You can work offline.

1. Enter an SSH address such as `alice@example.invalid` or `alice@example.invalid:2222`. Replace the example with your own username and server. Use a DNS hostname or IPv4 address. The default port is 22.
2. Choose **Save**. This records a single profile on this PC. Editing and saving replaces that profile. Saving never connects to the server.
3. To verify access, choose **Test connection**. The check uses the Windows OpenSSH client and a key already loaded in your Windows SSH agent. The server must already have a verified host key in OpenSSH's known hosts. Nexdock will not approve a new or changed host key for you.
4. A successful check runs the fixed command `true` and disconnects. It confirms access at that moment. There is no background polling.

If a check fails, confirm the address and port, verify your server's host key independently and check your [Windows OpenSSH key setup](https://learn.microsoft.com/en-us/windows-server/administration/openssh/openssh_keymanagement). The check ignores SSH config aliases and jump hosts. It supports direct public-key authentication only. Never paste a password or private key into the address field.

## Local data

`%LOCALAPPDATA%\Nexdock\workspace.sqlite3` contains the theme and a [Windows DPAPI](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata) protected address, including the SSH username. The theme is plain. The address is visible in the app to the signed-in Windows user. Keep using the same Windows profile on the same computer to reopen it. Copying the executable to a different computer leaves this data behind.

## Build and test

Install Visual Studio Build Tools with Desktop development with C++ and the Windows 11 SDK. Run in Windows PowerShell from the repository root.

```powershell
.\apps\desktop\build.ps1
.\tests\desktop.ps1
.\dist\Nexdock.exe
```

The build compiles the app and runs native storage, validation and process tests. The desktop smoke test uses an isolated profile and a reserved example address. No VPS or personal SSH key is required. The optional pnpm aliases are `pnpm test`, `pnpm desktop` and `pnpm desktop:bench`. There are no package dependencies to install.

The [roadmap](docs/roadmap.md) covers planned monitoring and deployment features. See the [performance report](docs/performance.md) for release measurements.
