import { test, expect } from "vitest";
import { ConfigError, databasePassword, health } from "@nexdock/shared";
import { createApi } from "@nexdock/api";

test("requires a bounded password without echoing it", () => {
  expect(() => databasePassword({})).toThrow(ConfigError);
  expect(() =>
    databasePassword({ NEXDOCK_DB_PASSWORD: "x".repeat(257) }),
  ).toThrow(/^INVALID_CONFIG: Set NEXDOCK_DB_PASSWORD \(1–256 characters\)\.$/);
});

test("returns 503 for an unmigrated database", async () => {
  const app = createApi(async () => false);
  try {
    const response = await app.inject(health.ready);
    expect(response.statusCode).toBe(503);
    expect(response.headers["cache-control"]).toBe("no-store");
    expect(response.json()).toEqual(health.offline);
  } finally {
    await app.close();
  }
});

test("liveness survives database failure and readiness recovers", async () => {
  let ready = false;
  const app = createApi(async () => {
    if (!ready) throw new Error("private database detail");
    return true;
  });
  try {
    expect((await app.inject(health.live)).json()).toEqual({ status: "live" });
    const down = await app.inject(health.ready);
    expect(down.statusCode).toBe(503);
    expect(down.body).toBe(JSON.stringify(health.offline));
    ready = true;
    const up = await app.inject(health.ready);
    expect(up.statusCode).toBe(200);
    expect(up.body).toBe(JSON.stringify(health.online));
  } finally {
    await app.close();
  }
});

test("rejects parameters, unknown routes and non-GET requests", async () => {
  const app = createApi(async () => true);
  try {
    for (const url of [
      "/private",
      health.live + "?token=private",
      health.ready + "?a=private",
    ]) {
      const result = await app.inject(url);
      expect(result.statusCode).toBe(url === "/private" ? 404 : 400);
      expect(result.body).not.toContain("private");
    }
    expect(
      (await app.inject({ method: "POST", url: health.ready })).statusCode,
    ).toBe(404);
  } finally {
    await app.close();
  }
});
