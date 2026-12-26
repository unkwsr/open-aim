/**
 * Viewer window document. The bundle (packages/viewer dist/viewer.js) is inlined;
 * the CSP forbids any network access from the window.
 */
export const VIEWER_CSP = "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:";

export function viewerHtml(bundleJs: string, title = "Coach · Clip viewer"): string {
  const esc = (s: string) => s.replace(/[&<>"]/g, (c) => `&#${c.charCodeAt(0)};`);
  // A literal "</script" inside the bundle would end the tag early.
  const js = bundleJs.replace(/<\/script/gi, "<\\/script");
  return `<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="${VIEWER_CSP}">
<meta name="color-scheme" content="dark">
<title>${esc(title)}</title>
<style>html,body{margin:0;height:100%;background:#0f1923;overflow:hidden}</style></head>
<body><script>${js}</script></body></html>`;
}
