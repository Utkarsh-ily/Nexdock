import { openDatabase } from "@nexdock/database";
import { health } from "@nexdock/shared";
import { createApi } from "./index.js";

const db = openDatabase();
const app = createApi(db.check, true);
app.addHook("onClose", db.close);
for (const signal of ["SIGINT", "SIGTERM"] as const) {
  process.once(signal, () => void app.close());
}
try {
  await app.listen({ host: "127.0.0.1", port: health.port });
} catch {
  app.log.error({ code: "LISTEN_FAILED" }, "Check the local API port.");
  await app.close();
  process.exitCode = 1;
}
