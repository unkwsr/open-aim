import { AI_PREFIX } from "./constants.js";

/** true for names Coach created. Coach never edits or deletes anything else (README.md rule 7). */
export const isOurs = (name: unknown): boolean => typeof name === "string" && name.startsWith(AI_PREFIX) && name.length > AI_PREFIX.length;
