import { test, expect } from "vitest";
import { openDatabase } from "@nexdock/database";
import { createApi } from "@nexdock/api";
import { health } from "@nexdock/shared";

test("migrates the test database repeatedly and serves readiness", async () => {
  const db = openDatabase("nexdock_test");
  const app = createApi(db.check);
  try {
    await db.migrate();
    await db.migrate();
    expect((await app.inject(health.ready)).statusCode).toBe(200);
  } finally {
    await app.close();
    await db.close();
  }
});
