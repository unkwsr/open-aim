/** T7 MCP server. Owner: packages/mcp. */
export { createVaimServer, runTool, SERVER_NAME, INSTRUCTIONS, type VaimServerOptions } from "./server.js";
export { callLocalApi, type RpcResult } from "./client.js";
export { CoachOfflineError, queueWrite, readOffline } from "./offline.js";
