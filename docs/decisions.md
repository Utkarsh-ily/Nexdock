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
| 5 | Image delivery | Private self-hosted registry | Gives agents pull by digest and rollback | Proposed |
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

The workflow records run and attempt numbers, commit, planned instructions, bounded progress and image identity. GitHub retains the logs and artifact. A versioned image tag includes commit, run and attempt. Deployment and registry decisions remain separate.
