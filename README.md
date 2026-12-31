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

## Build a public repository

The **Builds** page uses [GitHub CLI](https://cli.github.com/) in its standard Windows location under Program Files. Sign in with `gh auth login` for github.com. Starting a build requires workflow dispatch access to **Utkarsh-ily/Nexdock**. The repository, run name, commit, filtered log and resulting image are public to people with access to the workflow. Only submit public material you are authorized to build and share. GitHub Actions usage can count against the repository's quota.

1. Open **Builds** and enter a public GitHub source such as `Utkarsh-ily/Nexdock/examples/hello`. The folder is optional and sets the entire build context.
2. Paste a full lowercase commit SHA. For the sample use `b32cfdaa93ba07cb13860f6259b9d91de31f689d`.
3. Choose **Build image**. The workflow runs on a disposable GitHub-hosted Ubuntu VM. You can close the app after the run number appears.
4. Choose **Refresh** to check that run, including after restarting Nexdock. **Latest run** retrieves the repository's most recent manual image build, which may belong to another user or lag behind a new request. If submission status is unknown, check GitHub before retrying.
5. **Logs & image** opens the run in your browser. Download the artifact within three days to obtain `image.tar`. The build never starts the image on your PC or VPS. Deployment requires a separate confirmation.

The [build policy](tools/build_image.py) accepts one ASCII Dockerfile stage using `scratch`, an Alpine version or a BusyBox version such as `busybox:1.37.0`. Supported instructions after FROM are COPY, WORKDIR, RUN, CMD, ENTRYPOINT, EXPOSE, USER, ENV and LABEL. Use one instruction per line. No external frontend, ADD, instruction flags, heredocs, links or submodules are supported. RUN has no network. The source commit is pinned but base image version tags can change.

Limits include 4,096 entries, a 64 MiB context archive, a 32 KiB Dockerfile, 64 instructions, a five-minute build and a 512 MiB image and export limit. Logs show planned instructions, filtered progress, the resulting image ID or a failure category. Command output is withheld.

## Deploy to a private server network

Use an x64 Ubuntu LTS server with Python 3 at `/usr/bin/python3`, Docker Engine 28 or newer at `/usr/bin/docker` and access to the local system Docker socket. Docker access grants extensive control of the host. Nexdock never installs Docker, changes user permissions or exposes its socket. Allow space for both the archive and its contents while Docker loads the image.

1. In **Servers**, select and save the target profile. In **Builds**, refresh a successful run or choose **Latest run**. Check the source and commit carefully.
2. Open **Deploy**. The sample serves `/` on port 8080. Compatible images run as UID and GID 65534 with a read-only root, a 1 MiB temporary directory, 128 MiB memory, 64 processes and half a CPU. Include a startup command and a BusyBox-compatible `/bin/sh`, `mkfifo`, `sleep` and `cat`. Images requiring volumes are unsupported.
3. Optionally supply up to two different names starting with `APP_`, followed by uppercase letters, digits or underscores, up to 63 characters total. Each value takes 1–256 printable ASCII characters. Leave unused rows empty. Use only values the application is allowed to read. Anyone with sufficient privileges on the server can also access process memory.
4. Choose **Review deploy**. Confirm the complete address, public source, commit and run number before continuing. The app streams the archive from GitHub through SSH. It saves only the run ID for recovery. Values are masked and cleared on submission or when leaving the page.
5. **App responded** means the server received HTTP 2xx on the private Docker bridge. The displayed address is for the server. No host port or public route is created. **Check status** requests another HTTP check without redeploying or sending variables.

Closing the window during transfer lets the worker finish. To resume, select the same profile, refresh the saved build and choose **Deploy → Check status**. A running container keeps its original values. A second launch cannot replace it. If the container exits, its values are lost. Enter them again for a new start. Loaded images and the private bridge can remain on the server. Public routing, restarts after reboot and rollback are outside this release.

## Local data

`%LOCALAPPDATA%\Nexdock\workspace.sqlite3` contains the theme and up to 64 addresses and SSH usernames protected by [Windows DPAPI](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata). The theme is plain. Each address is visible in the app to the signed-in Windows user. Keep using the same Windows profile on the same computer to reopen it. Copying the executable to a different computer leaves this data behind.

Schema version 3 stores the last submitted or deployment-selected public build ID in plain text. Upgrades preserve existing profiles and preferences. Older versions cannot open the upgraded database. If another window has changed the profiles, **Reload** opens the latest saved list and discards unsaved edits in the current window.

## Build and test

Install Visual Studio Build Tools with Desktop development with C++ and the Windows 11 SDK. Run in Windows PowerShell from the repository root.

```powershell
.\apps\desktop\build.ps1
.\tests\desktop.ps1
python -I -B tests\deployment.py
.\dist\Nexdock.exe
```

The build compiles the app and runs native storage, validation and process tests. The desktop smoke test uses an isolated profile and a reserved example address. No VPS or personal SSH key is required. The optional pnpm aliases are `pnpm test`, `pnpm desktop` and `pnpm desktop:bench`. The desktop executable has no package dependencies.

For the separate SSH integration test, install Windows OpenSSH Client and use Python with [AsyncSSH](https://asyncssh.readthedocs.io/en/latest/api.html). With uv installed, run the following from the project root.

```powershell
.\apps\desktop\build.ps1 -Loopback
uv run --isolated --no-project --with asyncssh==2.25.0 python tests\ssh.py
```

This builds a test-only executable restricted to a loopback address. The test creates temporary keys and a private known-hosts file, exercises the desktop buttons and checks the disposable server's authentication and command events. The release executable uses the Windows SSH agent and the normal known-hosts file.

### Optional build checks

`python -I -B tests/image.py` tests input and archive validation offline. The separate `.\tests\desktop.ps1 -HostedSample` check starts a **public GitHub Actions run** for the pinned sample and verifies the same run after closing and reopening the release executable. It requires the GitHub CLI access described above. CI does not trigger this check.

### Optional deployment check

The SSH integration test also validates the exact embedded command and a synthetic binary transfer with an offline GitHub CLI stand-in. It closes the window during transfer and resumes with an explicit status check. For a real Docker run, the manual [Disposable deployment test](.github/workflows/deploy-test.yml) on main uses a fresh GitHub-hosted VM. Supply an unexpired hello image workflow run number, or leave the input blank to build the public sample from main. This consumes Actions resources. The test uses synthetic values and requires no VPS access.

### Optional live check

Only run this on a server you own and have authorized for testing. Verify its host key and load the correct key into the Windows SSH agent first. The first command below saves the address in a separate Windows user profile under `%LOCALAPPDATA%\Nexdock\LiveTest` using the same DPAPI protection as the app. Replace the reserved example with your SSH address. Subsequent runs can reuse the saved profile with the second command.

```powershell
.\tests\desktop.ps1 -Live -Server user@example.invalid
.\tests\desktop.ps1 -Live
```

Each run uses the release executable to check access and request a single read-only snapshot. It refuses a different address once configured. Keep host details, keys and live results out of source control. Offline tests, benchmarks and CI do not use the live profile.

The [roadmap](docs/roadmap.md) covers planned deployment features. See the [performance report](docs/performance.md) for release measurements.
