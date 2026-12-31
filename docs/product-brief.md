# Nexdock product and engineering brief

## 1. Product vision

Nexdock is a standalone Windows application for deploying and managing applications on a developer's own VPS. The desktop app owns the local workspace. There is no Nexdock account, team service, central server or resident local web API.

The user opens the executable, manages saved server profiles and chooses when to connect directly. Opening the app, changing preferences and saving a profile work offline. Windows user accounts provide the local boundary. Access to a remote server is a separate authorization decision.

### Desktop experience and resource use

Keep the window responsive during local storage and network operations. Load expensive views on demand, bound log and metric history and suspend unnecessary refreshes when minimized. Closing Nexdock releases local resources. Workloads already deployed to a VPS must continue independently. A closed app cannot collect live metrics or receive events.

Compare builds using the [Windows release benchmark](performance.md). Measure launch and interaction latency alongside memory, CPU, network traffic and disk costs before setting budgets.

## 2. Naming
Working name: Nexdock. Also considered: Dockyard, Forge, Shipyard, Launchpad, IronStack, Deployr, Portside. Trademarks, GitHub organisation and repository, package names and domains are not yet verified.

## 3. Feature scope (full vision, not the MVP)

### 3.1 Application deployment
- Public GitHub sources at a specific commit through the signed-in GitHub CLI. Private repositories and a GitHub App are deferred.
- Deploy from connected repositories on demand. Unattended deployments would require separate infrastructure.
- Branch-based deployments; multiple applications per server
- Planned runtimes: Node.js, Python, Java, Go, PHP
- Dockerfile and Docker Compose support; buildpacks possibly later
- Configurable build and start commands
- Build and runtime logs
- Cancellation, manual redeploy, history and commit metadata

### 3.2 Server management
- Register and manage multiple VPS instances
- On-demand direct connections using an existing trusted server identity
- Connectivity and health status; CPU, RAM, disk and network metrics
- Container inventory and lifecycle; per-application resource monitoring
- Controlled restart, maintenance and diagnostics
- Optional terminal access, only with strict authorization and audit logging

### 3.3 Domains and networking
- Custom domains, several per application; subdomain routing
- Automatic HTTPS through ACME (such as Let's Encrypt) and HTTP redirects
- Reverse-proxy routing, port mapping, configuration validation
- Optional Cloudflare integration
- Certificate renewal monitoring and failure reporting

### 3.4 Environments and secrets
- Per-application variables; production, staging and development
- Encrypted secret storage; bulk import and export with clear warnings
- Configuration history; masking in logs and API responses
- Keep application settings separate across projects
- Never expose secrets in build output, logs, desktop preferences, browser storage or errors

### 3.5 Lifecycle and reliability
- Zero-downtime deployment where runtime and infrastructure support it
- Keep the previous healthy release until the new one passes health checks
- Rollback; preview deployments for pull requests; build caching
- Configurable health checks and restart policies
- Queue and concurrency controls; scheduled deployments later
- Explicit deployment states and failure reasons
- Idempotent operations and recovery from interrupted jobs

### 3.6 Monitoring, logs and alerts
- Live, build and error logs; crash reporting
- HTTP response and latency metrics where collection is enabled
- Uptime, health, per-application CPU and memory
- Deployment history and duration
- Discord and generic webhook notifications; alert rules
- Log search and filtering; administrator-set retention and storage limits

### 3.7 Differentiating features
- **Pipelines:** install, build, test, deploy, verify stages; templates; stage logs; manual approvals later
- **Infrastructure graph:** servers, apps, databases, networks and dependencies; read-only at first
- **CLI:** authenticate, list resources, deploy, roll back, stream logs, inspect status, manage configuration safely
- **Resource limits:** CPU, RAM, disk and build limits so one workload cannot exhaust a host
- **Service templates:** MongoDB, Redis, PostgreSQL, MinIO and others, declaring image, ports, volumes, variables, health checks and persistence. Distinguish persistent services from disposable apps. Backup and restore guidance comes before calling database templates production-ready.

## 4. Architecture

### Desktop

A native Win32 window uses GDI+ for drawing and Windows controls for text and keyboard input. A short-lived worker handles storage, a connection check or a requested usage snapshot. No browser engine, package manager, database server or background process is needed at launch.

### Local storage

The Windows SQLite library maintains a versioned database under the current user's Local AppData folder. One settings row stores the theme, a revision number for detecting conflicting profile edits and a protected list of up to 64 server addresses. Windows Data Protection binds the list to the current Windows user. Nexdock does not import SSH keys or collect VPS passwords. Settings are accessible to the same signed-in Windows user, so a shared computer should use separate Windows profiles.

### Server access

The app invokes Windows OpenSSH only when requested. Use a previously verified host key and an existing SSH agent key. Disable interactive prompts, user-supplied commands and forwarding. The user can check access or read CPU, RAM and root disk usage from an Ubuntu LTS host. Both operations disconnect after completion. Neither installs software or changes the VPS.

### Deployment today

Run builds away from the desktop and its credentials. The user can request a Dockerfile build on a disposable GitHub-hosted runner and retrieve a short-lived image artifact. Treat source, Dockerfiles, scripts and dependency hooks as untrusted. The desktop never executes the resulting image. A connectivity check grants no ongoing authorization to run jobs.

## 5. Repository structure

- `apps/desktop/` contains the native window, local settings, direct connection check and build script.
- `tests/` contains native unit and storage tests, desktop smoke tests and a disposable loopback SSH server for integration testing.
- `.github/workflows/` builds and tests the standalone executable.
- `docs/` contains decisions, the roadmap and performance measurements.

## 6. Main user journeys

**Setup** — Open the executable, choose a theme, save an SSH address and test access when ready. No server is needed for setup. Select a saved Ubuntu LTS server and choose **Refresh metrics** to see a timestamped snapshot.

**Build** — Choose a public GitHub repository and commit, request a build, then check its run and logs. The desktop retains the last submitted or deployment-selected run ID for manual refresh.

**Deploy** — Review a successful image run and saved server, optionally provide two masked runtime variables and confirm startup. The fixed Ubuntu helper verifies the archive and checks HTTP on a private Docker bridge. A separate status request can check the app after reopening the desktop. Switching releases and public routing are future work.

**Recover** — Select an earlier healthy release, check compatibility and verify the replacement before switching traffic. Application data recovery is separate from rolling back an image.

## 7. MVP

1. Standalone Windows desktop executable with local settings
2. Protected connection profile and manual SSH check
3. Verified direct VPS access and profile management
4. Connection status and CPU, RAM, disk metrics
5. Create an application from a Git repository
6. Build from a Dockerfile
7. Deploy to the connected VPS
8. Build and deployment logs
9. Application port and basic reverse-proxy routing
10. Secure environment variables
11. Basic health check
12. Deployment history and basic rollback
13. Install, upgrade, backup and recovery documentation

**Deferred until the core is reliable:** Kubernetes, multi-region, visual pipeline editor, managed cloud, billing and team plans, advanced analytics, broad buildpack support, arbitrary remote terminal, one-click production databases without backup and restore.

## 8. Phases

See the [roadmap](roadmap.md) for current acceptance tests. Local setup and reliable direct connections come before monitoring, isolated builds, deployments and rollback.

## 9. Data model candidates

- **Settings** holds the local theme and protected connection profiles.
- **Server** describes the target VPS and its last observed connection state.
- **Project, Application:** grouping; deployment configuration and target
- **RepositoryConnection:** provider and repository metadata
- **Deployment, Build:** immutable attempt and status; inputs, image, logs, result
- **Environment, EnvironmentVariable:** named environment; encrypted or plain values
- **Domain, HealthCheck:** verification, routing, certificate; check config and history
- **ServiceTemplate, NotificationEndpoint:** versioned service; Discord or webhook target
- **AuditEvent:** actor, action, target, time, result

Store timestamps in UTC. Keep secrets out of normal serialization, preserve deployment history and define retention limits for local logs, builds and artifacts.

## 10. Security and operations

- Encrypt sensitive settings at rest and keep SSH private keys under Windows management.
- Validate server addresses on entry and after loading. Verify host identity and use least-privilege OS accounts.
- Keep remote operations fixed and bounded. Never expose the Docker socket or an arbitrary remote shell.
- Isolate untrusted builds from local credentials and files.
- Test migrations, backup and restore procedures. Document what remains tied to a particular Windows user.
- Verify traffic switching before claiming zero downtime.

## 11. Windows desktop dashboard
Support keyboard navigation, window resizing, display scaling and minimize/restore. Refresh stale state on resume without duplicating subscriptions. Keep input responsive as logs or metrics arrive.

Navigation: Overview, Projects, Applications, Deployments, Servers, Services, Domains, Monitoring, Activity, Settings.
Application tabs: Overview, Deployments, Logs, Environment, Domains, Metrics, Settings.
Prioritise deployment state, current release, server health, logs and clear failures. Consistent dark and light themes, responsive, accessible, helpful empty states.

## 12. Open decisions

The remaining choices include additional VPS operating systems, Git providers, proxy, signing and desktop updates. See the [decision log](decisions.md).
