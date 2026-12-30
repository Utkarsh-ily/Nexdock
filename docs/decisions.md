# Architecture decisions

## Product requirements

The primary interface is a Windows desktop `.exe`. It must launch quickly, respond promptly and minimize CPU, memory, network and disk use. The desktop client talks to the self-hosted control plane. Decision 11 concerns the server OS.

Milestone 1 uses the Windows SDK directly (Win32, GDI+ and WinHTTP) with a statically linked C++ runtime. This keeps the x64 executable portable without adding a UI framework or a background process. Custom drawing requires testing keyboard access, scaling and accessible text. The [Windows release benchmark](performance.md) records the baseline and how to reproduce it.

## Architecture choices

Accepted decisions guide implementation. Proposed choices remain open for discussion.

| # | Topic | Choice | Why | Status |
|---|---|---|---|---|
| 1 | Execution | Docker only | One path to test | Proposed |
| 2 | Server link | Agent connects out over WebSocket/TLS | No control port or stored SSH keys | Proposed |
| 3 | Git | GitHub App only | Scoped, short-lived tokens | Proposed |
| 4 | Build | Dockerfile only, separate BuildKit builder | Smaller scope, better isolation | Proposed |
| 5 | Image delivery | Private self-hosted registry | Gives agents pull by digest and rollback | Proposed |
| 6 | Proxy | Caddy | Automatic HTTPS, config through an API | Proposed |
| 7 | Accounts | One local admin, ownership columns kept | Teams can come later | Proposed |
| 8 | Monorepo | pnpm workspaces | Simple | Accepted |
| 9 | Data | PostgreSQL with Drizzle | Typed, SQL-like | Accepted |
| 10 | Queue | BullMQ on Redis | Retries and concurrency built in | Proposed |
| 11 | Host OS | Ubuntu LTS first | One target to support | Proposed |
| 12 | Name | Nexdock (working) | Check trademark, npm, GitHub, domain | Proposed |
