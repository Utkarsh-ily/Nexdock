import Fastify, { LogController } from "fastify";
import { health } from "@nexdock/shared";

export function createApi(check: () => Promise<boolean>, logger = false) {
  const app = Fastify({
    logger,
    logController: new LogController({ disableRequestLogging: true }),
    exposeHeadRoutes: false,
    bodyLimit: 1024,
    requestTimeout: 5000,
  });

  // Log only fixed route names. Raw URLs and parser errors may contain secrets.
  app.addHook("onResponse", async (request, reply) => {
    request.log.info(
      { route: request.routeOptions.url, status: reply.statusCode },
      "response",
    );
  });
  app.setErrorHandler((_error, _request, reply) =>
    reply.code(400).send({
      code: "INVALID_REQUEST",
      message: "Send a GET request with no parameters.",
    }),
  );
  app.setNotFoundHandler((_request, reply) =>
    reply
      .code(404)
      .send({ code: "NOT_FOUND", message: "Check the health endpoint path." }),
  );

  const schema = { querystring: { type: "object", maxProperties: 0 } };
  app.get(health.live, { schema }, async () => ({ status: "live" }));
  app.get(health.ready, { schema }, async (_request, reply) => {
    reply.header("Cache-Control", "no-store");
    if (await check().catch(() => false)) return health.online;
    return reply.code(503).send(health.offline);
  });
  return app;
}
