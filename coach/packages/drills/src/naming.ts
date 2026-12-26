// Every drill or playlist Coach writes into openVaim starts with AI_PREFIX (README.md rule 7).
// Coach only ever edits or removes items whose name carries it.
import { AI_PREFIX } from "@vaim-coach/contracts";

export { AI_PREFIX };

/** openVaim's lobby keeps 60 characters of a drill name and 40 of a playlist name. */
export const MAX_DRILL_NAME = 60;
export const MAX_PLAYLIST_NAME = 40;
export const MAX_DESCRIPTION = 300;

export const isOurs = (name: string): boolean => name.startsWith(AI_PREFIX);

/** Prefix a title once and trim it to `max` characters (prefix included). */
export function aiName(title: string, max: number = MAX_DRILL_NAME): string {
  const bare = title.trim().replace(new RegExp(`^${AI_PREFIX}`), "").replace(/\s+/g, " ");
  if (!bare) throw new Error("A drill name can't be empty.");
  return (AI_PREFIX + bare).slice(0, max).trimEnd();
}

/** lowercase-with-dashes.json, the file name rule of build-scenarios.mjs. */
export function fileNameFor(name: string): string {
  const slug = name
    .normalize("NFKD")
    .replace(/[\u0300-\u036f]/g, "")
    .toLowerCase()
    .replace(/[^a-z0-9]+/g, "-")
    .replace(/^-+|-+$/g, "");
  return `${slug || "drill"}.json`;
}
