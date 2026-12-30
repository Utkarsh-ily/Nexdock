# MVP roadmap

- [x] 1. Windows desktop prototype, tests and CI. The [first build](https://github.com/Utkarsh-ily/Nexdock/actions/runs/52740077111) included a local API and PostgreSQL. Milestone 2 replaces that architecture.
- [x] 2. Standalone desktop. **Done when** the executable launches without services or a login, saves a theme and protected server profile locally, and checks SSH access only on request. Verify persistence, invalid addresses, connection outcomes and [desktop performance](performance.md).
  - Local Windows tests covered a clean build, offline startup, protected storage, retry after invalid input, keyboard navigation, persistence across restarts and a simulated SSH client. No real VPS was contacted.
- [ ] 3. Direct VPS access. **Done when** a disposable SSH server verifies the complete connection flow, including trust and access failures. Support managing and removing saved profiles.
- [ ] 4. CPU, RAM, disk metrics. **Done when** the dashboard shows them and marks stale data.
- [ ] 5. Git integration and isolated Dockerfile build with logs. **Done when** a sample repo produces an image.
- [ ] 6. Deploy to the server with env vars. **Done when** the app responds and secrets appear in no log.
- [ ] 7. Routing, HTTPS, health check. **Done when** a broken release leaves the old one serving.
- [ ] 8. History and rollback. **Done when** an earlier release can be restored.
- [ ] 9. Install, upgrade, backup, recovery docs. **Done when** the desktop instructions work on a clean Windows machine and the recovery instructions work on a disposable VPS.

For each change affecting the desktop client, compare launch speed, responsiveness and resource use with the baseline under the same conditions. Investigate regressions before marking the milestone complete.
