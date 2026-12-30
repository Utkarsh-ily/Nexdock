import { fileURLToPath } from "node:url";
import { sql } from "drizzle-orm";
import { drizzle } from "drizzle-orm/node-postgres";
import { migrate } from "drizzle-orm/node-postgres/migrator";
import pg from "pg";
import { databasePassword } from "@nexdock/shared";

export function openDatabase(database: "nexdock" | "nexdock_test" = "nexdock") {
  const pool = new pg.Pool({
    host: "127.0.0.1",
    port: 54329,
    user: "nexdock",
    database,
    password: databasePassword(process.env),
    connectionTimeoutMillis: 1500,
    statement_timeout: 2000,
    query_timeout: 2500,
    max: 4,
  });
  pool.on("error", () =>
    console.error(JSON.stringify({ code: "DB_CONNECTION_LOST" })),
  );
  const db = drizzle(pool);
  return {
    async check() {
      const result = await db.execute(
        sql`select 1 where to_regnamespace('nexdock') is not null`,
      );
      return result.rowCount === 1;
    },
    migrate: () =>
      migrate(db, {
        migrationsFolder: fileURLToPath(
          new URL("../migrations/", import.meta.url),
        ),
      }),
    close: () => pool.end(),
  };
}
