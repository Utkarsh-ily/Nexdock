import { openDatabase } from "./index.js";

const db = openDatabase();
try {
  await db.migrate();
  console.log("Database is up to date.");
} catch {
  console.error(
    "MIGRATION_FAILED: Check PostgreSQL, credentials and migration files.",
  );
  process.exitCode = 1;
} finally {
  await db.close();
}
