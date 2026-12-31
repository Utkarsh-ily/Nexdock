# Architecture decisions

## Product requirements

The primary interface is a Windows desktop `.exe`. It must launch quickly, respond promptly and minimize CPU, memory, network and disk use. The application runs locally under the signed-in Windows user. A VPS is optional until the user chooses to connect. Decision 11 concerns the remote server OS.

The desktop uses the Windows SDK directly (Win32, GDI+, Windows SQLite and DPAPI) with a statically linked C++ runtime. This keeps the x64 executable portable without adding a UI framework or a background process. Custom drawing requires testing keyboard access, scaling and accessible text. The [Windows release benchmark](performance.md) records the baseline and how to reproduce it.

## Architecture choices

Accepted decisions guide implementation. Proposed choices remain open for discussion.

| # | Topic | Choice | Why | Status |
|---|---|---|---|---|
| 1 | Execution | Docker images | One output format to test | Accepted |
| 2 | Server link | User-initiated direct connection to the VPS | No central service or enrollment required | Accepted |
| 3 | Git | Public GitHub repositories at a full commit SHA, manual workflow requests through GitHub CLI | No source credentials. Private repositories and the GitHub App are deferred | Accepted |
| 4 | Build | Dockerfile only, BuildKit on a fresh GitHub-hosted Ubuntu runner | Isolate the build from desktop and VPS credentials. Save a short-lived image artifact and logs | Accepted |
| 5 | Image delivery | Verify a GitHub Actions artifact and stream it over SSH to a fixed Ubuntu helper | Avoid a registry service and registry credentials. Supply runtime values through memory only | Accepted |
| 6 | Proxy | Caddy | Automatic HTTPS, config through an API | Proposed |
| 7 | Accounts | Current Windows user, no Nexdock login or teams | Local single-user desktop app | Accepted |
| 8 | Monorepo | pnpm workspaces | The native app now builds directly. Optional pnpm aliases remain | Superseded |
| 9 | Data | Embedded SQLite per Windows user | Replaces PostgreSQL and Drizzle without a database service | Accepted |
| 10 | Queue | BullMQ on Redis | A server-side queue would add an always-on dependency | Deferred |
| 11 | Host OS | Ubuntu LTS first | One remote target for metrics and testing | Accepted |
| 12 | Name | Nexdock (working) | Check trademark, npm, GitHub, domain | Proposed |

## Local storage and access

The standalone build replaces the milestone 1 API and PostgreSQL prototype. Its database contained an empty application schema. No data migration or removal of existing PostgreSQL volumes is required.

The first implementation uses the Windows OpenSSH client for a bounded access check. Windows manages the keys. The app only stores a list of DPAPI-protected connection addresses and the user's preferred theme in SQLite. It does not expose an API or persist an authenticated session.

The user can also request an Ubuntu LTS usage snapshot through the same SSH client. A fixed command reads aggregate CPU counters twice, one second apart, then reads memory counters and root filesystem usage. The desktop accepts a complete reply of at most 512 bytes within a ten-second process deadline. Only the current profile's latest sample is displayed. Its receipt time is UTC and its 60-second expiry uses elapsed time. No background connection, agent deployment or storage change is needed.

## Image builds

The optional GitHub CLI dispatches a fixed workflow on the Nexdock repository's main branch. The user must already have access. No GitHub token is stored by Nexdock. Windows SQLite schema 3 stores the last submitted public run ID separately from profile edits. The desktop queries that exact ID on request. It never automatically retries a dispatch or polls while idle.

The [workflow](../.github/workflows/image.yml) checks out the trusted coordinator without persisted credentials. On a fresh hosted runner it anonymously fetches the requested commit into a bare repository. It passes only a validated tar archive to the runner's BuildKit instance. No host directories, agent sockets, secrets or extra entitlements are passed to the build. The disposable VM bounds CPU, memory and disk. Additional time and size limits apply to the job, fetch, archive and export. No shared cache, registry or VPS access is required for artifact delivery. Base images may require a public registry download.

The workflow records run and attempt numbers, commit, planned instructions, bounded progress and image identity. GitHub retains the logs and artifact. A versioned image tag includes commit, run and attempt.

## Private deployment

The Windows build embeds [the helper](../tools/deploy.py) in the executable. The fixed Python command runs under the SSH user with isolated Python imports. It is independent of the checkout at runtime. Only the final confirmation sends a deployment. The desktop checks the main-branch image workflow, dispatch event, conclusion, source, revision and current attempt against GitHub. The authenticated GitHub CLI can append archive bytes to a pipe. Only SSH receives the read handle. The helper checks byte count and [GitHub's SHA-256 digest](https://docs.github.com/en/rest/actions/artifacts), a single uncompressed image.tar entry, the expected tag, config and Linux architecture. Docker loads the public archive locally and starts the config by SHA-256 with pulls disabled. Trust in the coordinator and repository administrators remains necessary.

The request begins with `DEPLOY1 source revision run attempt size digest count`, followed by zero to two line-delimited assignments and the binary ZIP. `CHECK1 source revision run` only inspects the selected container and requests HTTP. Fields are bounded ASCII and travel on standard input. Status responses have fixed codes, with a private IPv4 address only after a successful probe. The desktop limits stdout to 64 bytes and discards diagnostics. There is no log of application output. The code and synthetic fixture are public. User values never enter the source, workflow, process arguments, image configuration, SQLite or Docker logs.

Docker runs a non-root process without capabilities, elevated privileges, host mounts, a restart policy or published ports. Variables cross a FIFO on tmpfs into the application process. Startup requires a complete end marker and times out on a broken feed. Docker's [internal bridge](https://docs.docker.com/reference/cli/docker/network/create/#network-internal-mode---internal) permits direct host access to the container and can expose host gateway services to the app. This is not a sandbox for hostile code. The user must trust the selected image with its runtime values.

The source determines the container name on each server. A matching release can be checked again. A different release cannot replace it. Failed starts clean up the newly created candidate where possible. A named, empty internal network with the matching application label can be reused. A disconnect can leave resources behind, so the desktop reports an unknown result and offers an explicit status check. The saved public run ID is shared across profiles and can be replaced by a later build. No deployment history, traffic switch, crash-proof queue or rollback is implied.
