import { z } from "zod";

export const ClaudeClientStatus = z.enum(["added", "updated", "already", "removed", "not_installed", "failed"]);
export type ClaudeClientStatus = z.infer<typeof ClaudeClientStatus>;

/**
 * Settings "AI coach": which assistants can reach Coach's MCP server. Claude (Desktop, Code) and ChatGPT's
 * desktop app (through the Codex MCP config it shares) are set up in one click; ChatGPT in the browser needs
 * OpenAI's Secure MCP Tunnel, so Coach only shows the command. No tokens: the server is stdio.
 */
export const AiConnectTarget = z.enum(["claude", "chatgpt"]);
export type AiConnectTarget = z.infer<typeof AiConnectTarget>;
export const AiClient = z.enum(["claude-desktop", "claude-code", "codex"]);
export type AiClient = z.infer<typeof AiClient>;
export const AiConnectResult = z.object({
  target: AiConnectTarget,
  ok: z.boolean(),
  message: z.string().max(400),
  clients: z.array(z.object({ client: AiClient, status: ClaudeClientStatus, detail: z.string().max(400).optional() })),
});
export type AiConnectResult = z.infer<typeof AiConnectResult>;
export const AiConnectState = z.object({
  clients: z.array(z.object({ client: AiClient, installed: z.boolean(), connected: z.boolean() })),
  /** The stdio command any MCP client can run (Coach's exe as Node on the bundled server). Paths only. */
  command: z.object({ command: z.string().max(1024), args: z.array(z.string().max(1024)).max(4), env: z.record(z.string(), z.string()) }).nullable(),
  /** Example prompt to paste into the assistant. */
  ask: z.string().max(200),
});
export type AiConnectState = z.infer<typeof AiConnectState>;
