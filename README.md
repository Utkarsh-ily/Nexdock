# Nexdock

Nexdock is a Windows desktop client and self-hosted control plane for managing applications on your own VPS. The first milestone checks local API and PostgreSQL readiness. Login, connecting servers and deploying applications are [later milestones](docs/roadmap.md).

## Launch the desktop app

Open `dist\Nexdock.exe` on x64 Windows. You can copy the executable by itself. It needs no Node.js, browser or local database to open. The build is unsigned.

To compile from source, install Visual Studio Build Tools with Desktop development with C++ and the Windows 11 SDK. In Windows PowerShell at the repository root, run

```powershell
.\apps\desktop\build.ps1
.\dist\Nexdock.exe
```

The desktop client checks the local API on launch, on restore and on **Refresh** or **F5**. The timestamp shows the last check. Use Tab and Enter to switch themes or retry. The window works offline. Closing it leaves the API running.

## Start the local control plane

Use Node.js 24 LTS (24.11.1 or newer in the 24.x line), pnpm 10.32.1 and Docker Compose with Linux containers. Run these commands in PowerShell from the repository root. Use a separate shell without database credentials for the desktop client.

```powershell
pnpm install --frozen-lockfile --ignore-scripts
$env:NEXDOCK_DB_PASSWORD = [Net.NetworkCredential]::new('', (Read-Host 'Local PostgreSQL password' -AsSecureString)).Password
docker compose up -d --wait
pnpm db:migrate
pnpm dev
```

Choose a unique local password on first boot and enter the same one for the existing volume in later sessions. Supply it in the shell. The API reads process environment variables directly. Keep credentials out of source files and logs.

PostgreSQL 17 listens on `127.0.0.1:54329`. Compose initializes the `nexdock` and `nexdock_test` databases for the local `nexdock` user. The first migration creates the application schema. The test database is separate from application data.

The API binds to `127.0.0.1:4319` only. `GET /health/live` tests the process. `GET /health/ready` returns 200 when the schema is accessible and 503 otherwise. These local probes are unauthenticated. Do not publish or proxy them.

If the desktop shows **Control plane offline**, start the API and retry. For **Database unavailable**, check PostgreSQL, the shell password and migrations. Stop the API with Ctrl+C and keep your data with `docker compose stop`.

## Verify a build

```powershell
pnpm lint
pnpm typecheck
pnpm test
pnpm build
pnpm test:db
pnpm desktop:build
pnpm desktop:test -Expect Ready
```

Use the database shell for `test:db`. Run the desktop commands in a separate Windows session without the password. With the API stopped, use `pnpm desktop:test` to test offline mode. See the [release measurements](docs/performance.md) for the benchmark commands.
