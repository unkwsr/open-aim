// Static server for tools/reaver-fx-preview.html: / -> the preview, /studio/* -> app/studio, the rest -> app/site.
// usage: node tools/preview-reaver-fx.cjs [port] [overlay dir, served before app/site]
const http = require('node:http'), fs = require('node:fs'), path = require('node:path');
const root = path.resolve(__dirname, '..'), port = +(process.argv[2] || 8765), overlay = process.argv[3] && path.resolve(process.argv[3]);
const types = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.json': 'application/json', '.png': 'image/png', '.bin': 'application/octet-stream' };
http.createServer((req, res) => {
  const url = decodeURIComponent(new URL(req.url, 'http://x').pathname);
  const over = overlay && path.join(overlay, url);
  const file = url === '/' ? path.join(root, 'tools/reaver-fx-preview.html')
    : over?.startsWith(overlay) && fs.existsSync(over) && fs.statSync(over).isFile() ? over
    : url.startsWith('/studio/') ? path.join(root, 'app', url) : path.join(root, 'app/site', url);
  if (!(file.startsWith(root) || overlay && file.startsWith(overlay)) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) { res.writeHead(404); return res.end(); }
  res.writeHead(200, { 'content-type': types[path.extname(file)] ?? 'application/octet-stream', 'cache-control': 'no-store' });
  fs.createReadStream(file).pipe(res);
}).listen(port, '127.0.0.1', () => console.log('http://localhost:' + port));
