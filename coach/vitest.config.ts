import { defineConfig } from "vitest/config";

export default defineConfig({
  test: {
    include: ["{packages,apps}/*/{src,test}/**/*.test.ts"],
    environment: "node",
    passWithNoTests: false,
    pool: "threads",
  },
});
