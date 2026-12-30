import { z } from "zod";
export { default as health } from "./health.json" with { type: "json" };

const env = z.object({ NEXDOCK_DB_PASSWORD: z.string().min(1).max(256) });

export class ConfigError extends Error {
  readonly code = "INVALID_CONFIG";
}

export function databasePassword(source: NodeJS.ProcessEnv) {
  const parsed = env.safeParse(source);
  if (!parsed.success)
    throw new ConfigError(
      "INVALID_CONFIG: Set NEXDOCK_DB_PASSWORD (1–256 characters).",
    );
  return parsed.data.NEXDOCK_DB_PASSWORD;
}
