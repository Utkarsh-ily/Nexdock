# MVP roadmap
- [x] 1. Skeleton: monorepo, API, Windows desktop dashboard, database, CI. **Done when** a fresh clone installs, tests and starts, the release `.exe` opens in its own window without a dev server, shows API readiness or an offline state, and has a recorded [performance baseline](performance.md).
  - Verified locally from a clean clone plus the pending files with PostgreSQL 17.12. Compose configuration validated. Container startup and hosted CI remain unverified.
- [ ] 2. Login. **Done when** unauthenticated requests are rejected in tests.
- [ ] 3. Agent enrollment and heartbeat. **Done when** a disposable VM shows online, and revoking it disconnects it.
- [ ] 4. CPU, RAM, disk metrics. **Done when** the dashboard shows them and marks stale data.
- [ ] 5. Git app and isolated Dockerfile build with logs. **Done when** a sample repo produces an image.
- [ ] 6. Deploy to the server with env vars. **Done when** the app responds and secrets appear in no log.
- [ ] 7. Routing, HTTPS, health check. **Done when** a broken release leaves the old one serving.
- [ ] 8. History and rollback. **Done when** an earlier release can be restored.
- [ ] 9. Install, upgrade, backup, recovery docs. **Done when** the server instructions work on a clean VM and the desktop instructions work on a clean Windows machine.

For each change affecting the desktop client, compare launch speed, responsiveness and resource use with the baseline under the same conditions. Investigate regressions before marking the milestone complete.
