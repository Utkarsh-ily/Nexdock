# Nexdock: Product and Engineering Brief

**Status:** Initial concept, decisions still need confirmation
**Working name:** Nexdock
**Category:** Self-hosted Platform as a Service (PaaS) / deployment manager
**Primary interface:** Windows desktop application (`.exe`)
**Implementation:** TypeScript / Node.js for the control plane. The first desktop build uses C++ and the Windows SDK.

## 1. Product vision
Nexdock is an open-source, self-hosted deployment and infrastructure management platform. Developers deploy, operate and monitor applications on their own VPS or servers without manually configuring Docker, reverse proxies, SSL certificates, process managers and deployment scripts.

Intended experience:
1. Install the Nexdock control plane on a management server and connect to it from the Windows desktop app.
2. Connect one or more VPS instances.
3. Connect a Git provider or supply a repository.
4. Configure build settings and environment variables.
5. Nexdock builds and deploys the application.
6. Nexdock configures routing and HTTPS, monitors health and exposes logs.
7. Redeploy, roll back, inspect and manage from the desktop dashboard. A CLI can follow later.

### Desktop experience and resource use

Opening the Windows executable should bring up an interactive window promptly, even when the management server is unreachable. Show connection progress, report failures clearly and let the user retry. A browser tab, local web development server and local database should be unnecessary for someone connecting to an existing control plane.

Optimize launch and input latency alongside memory, CPU, network and disk costs. Load expensive views on demand, keep log and metric history bounded in the client, and suspend unnecessary refreshes when minimized. Closing the client releases its resources. Deployments and monitoring continue on the server.

The [Windows release benchmark](performance.md) measures the packaged desktop client. Compare builds on the same hardware and workload before setting performance budgets.

**Principles:** self-hosting and user control first; secure-by-default server communication and secret handling; clear deployment state and actionable logs; modular architecture with well-defined interfaces; extensible templates and providers; reliable deployments with health checks and rollback; good documentation and reproducible development.

## 2. Naming
Working name: Nexdock. Also considered: Dockyard, Forge, Shipyard, Launchpad, IronStack, Deployr, Portside. Trademarks, GitHub organisation and repository, package names and domains are not yet verified.

## 3. Feature scope (full vision, not the MVP)

### 3.1 Application deployment
- GitHub integration through OAuth or a GitHub App
- Deploy from connected repositories, automatically on push or webhook events
- Branch-based deployments; multiple applications per server
- Planned runtimes: Node.js, Python, Java, Go, PHP
- Dockerfile and Docker Compose support; buildpacks possibly later
- Configurable build and start commands
- Build and runtime logs
- Cancellation, manual redeploy, history and commit metadata

### 3.2 Server management
- Register and manage multiple VPS instances
- Secure agent installation and enrollment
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
- Per-application access control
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

## 4. Architecture (proposed)
The **Windows desktop client** displays state and sends requests to the **control plane** through its API. The control plane owns persistent state and communicates with the **server agent**. The client has no direct database, Docker socket or agent access.

### 4.1 Control plane
Authentication and authorization; user, team, project, application and server metadata; API; deployment orchestration; queues; secrets and configuration; audit events; live updates. Suggested: Node.js, TypeScript, Fastify, REST first, WebSockets or SSE, PostgreSQL, Redis, a worker process.

### 4.2 Server agent
Secure enrollment; health and metrics; narrowly scoped deployment operations; management of approved containers; status and logs; health checks and cleanup.

Requirements: no publicly exposed Docker socket or arbitrary shell; authenticated, encrypted communication; short-lived or rotatable credentials; least privilege; input validation; audit log; revocation and rotation; defined behaviour when the control plane is unreachable; no unnecessary long-lived Git credentials or secrets on agents.

### 4.3 Build and deployment workers
Take queued jobs, fetch source with scoped credentials, build in isolation, capture logs, transfer artifacts securely, request deployment through the agent, verify health, update state and clean up. Repository contents, Dockerfiles, scripts and dependency hooks are untrusted code. Never run them with control-plane credentials or unrestricted host access.

### 4.4 Infrastructure
Docker Engine; Traefik or Caddy; ACME certificates; PostgreSQL; Redis; persistent volumes; optional object storage for artifacts and backups.

### 4.5 Diagram
```text
   Windows desktop dashboard (.exe)
              | HTTPS / WS
   Control Plane (Fastify / Node.js)
        |                  |
   PostgreSQL            Redis
                           |
                  Build / Deploy Workers
                           | secure agent channel
              +------------+------------+
              |                         |
          VPS Agent A               VPS Agent B
              |                         |
        Docker + Proxy            Docker + Proxy
          + apps                    + apps
```

## 5. Repository structure (starting proposal)
```text
nexdock/
  apps/       desktop, api, docs
  packages/   database, shared, sdk, config, ui
  agent/src/  docker, deployment, networking, monitoring, security
  workers/    build, deployment, monitoring
  templates/  docker/  scripts/  docs/  tests/  .github/
  README.md
```
Adjust to the actual repository. Use a workspace-aware package manager and shared TypeScript configuration.

## 6. Main user journeys
**A. Install** — Set up the control plane and validate its server prerequisites. Configure its URL, trusted origins and first account. Launch the Windows app, connect to the control plane, enroll an agent and verify its health in the desktop dashboard.

**B. Deploy:** create project; connect repository; choose branch and build method; set commands, port and variables; choose server; queue build; build in isolation; agent deploys; health check; switch traffic only when healthy; show result and logs.

**C. Roll back:** open history; pick a successful deployment; confirm it is available and compatible; redeploy; health check; switch traffic; record in audit history.

**D. Add a domain:** enter domain; show DNS record; verify DNS; configure routing; issue certificate; verify HTTPS; show status.

## 7. MVP
1. Windows desktop client and a single self-hosted control plane
2. Account authentication
3. Add one VPS through secure agent enrollment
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
- **0. Decisions:** name, execution model, supported Linux and Docker versions, trust model, Git integration, threat model, decision records
- **1. Foundation:** monorepo, API, Windows desktop executable, performance baseline, database, shared packages, migrations, logging, config validation, tests and CI in milestone 1. Login follows in milestone 2.
- **2. Agent:** enrollment, secure communication, heartbeat, metrics, revocation and rotation
- **3. First deployment:** models, repository integration, isolated builds, queue and worker, agent operations, logs, states and recovery
- **4. Routing and reliability:** proxy, domains, HTTPS, health checks, safe switching, rollback
- **5. Expansion:** more runtimes, previews, notifications, CLI and SDK, templates, graph, metrics, pipelines

## 9. Data model candidates
- **User, Team, Membership:** identity, collaboration boundary, role
- **Project, Application:** grouping; deployment configuration and target
- **Server, AgentCredential:** VPS and agent status; securely stored credential, rotation and revocation
- **RepositoryConnection:** provider and repository metadata
- **Deployment, Build:** immutable attempt and status; inputs, image, logs, result
- **Environment, EnvironmentVariable:** named environment; encrypted or plain values
- **Domain, HealthCheck:** verification, routing, certificate; check config and history
- **ServiceTemplate, NotificationEndpoint:** versioned service; Discord or webhook target
- **AuditEvent:** actor, action, target, time, result

Prefer immutable deployment records, keep secrets out of normal serialization, store UTC, enforce ownership, and define deletion and retention for logs, builds and artifacts.

## 10. Security and operations
- Treat repository code and Dockerfiles as untrusted; isolate builds
- Never expose the Docker socket; no unrestricted agent shell
- Authenticate, authorize and encrypt every agent operation
- Support rotation and immediate revocation
- Encrypt secrets at rest and redact logs
- Rate limit authentication and sensitive APIs
- Validate webhook signatures and prevent replay
- CSRF protection for cookie authentication
- Guard against SSRF, path traversal, command injection and unsafe archive extraction
- Audit privileged actions; least-privilege OS users
- Backup and restore procedures; document ports and exposure
- Safe updates and migrations
- Do not claim zero downtime unless it can be guaranteed

## 11. Windows desktop dashboard
Support keyboard navigation, window resizing, display scaling and minimize/restore. Refresh stale state on resume without duplicating subscriptions. Keep input responsive as logs or metrics arrive.

Navigation: Overview, Projects, Applications, Deployments, Servers, Services, Domains, Monitoring, Activity, Settings.
Application tabs: Overview, Deployments, Logs, Environment, Domains, Metrics, Settings.
Prioritise deployment state, current release, server health, logs and clear failures. Consistent dark and light themes, responsive, accessible, helpful empty states.

## 12. Open decisions
1. Name (Nexdock is the working name)
2. Docker-first, native process manager or hybrid
3. Self-hosted only, or optional managed cloud later
4. VPS agent, SSH or hybrid
5. Incremental full platform or tight MVP first
6. GitHub only, or also GitLab and Bitbucket
7. Dockerfile only, or buildpacks too
8. Traefik, Caddy or other
9. Local accounts or external identity providers
10. Single administrator, or teams and roles from the start
11. Desktop installer, signing, update strategy and performance budgets after measurement
