/**
 * Probe UE embedded Pixel Streaming signalling (Viewer port).
 * Usage: node probe_signalling.js [wsUrl]
 * Example: node probe_signalling.js ws://127.0.0.1:80
 */
const url = process.argv[2] || 'ws://127.0.0.1:80';

async function main() {
  let WebSocket;
  try {
    WebSocket = require('ws');
  } catch {
    console.error('Installing ws...');
    require('child_process').execSync('npm install ws --no-save', { stdio: 'inherit', cwd: __dirname });
    WebSocket = require('ws');
  }

  console.log('Connecting', url);
  const ws = new WebSocket(url, []);

  const timer = setTimeout(() => {
    console.error('TIMEOUT 8s — no usable signalling response');
    process.exit(2);
  }, 8000);

  ws.on('open', () => {
    console.log('WS open');
    // UE5 / cirrus player style
    try {
      ws.send(JSON.stringify({ type: 'listStreamers' }));
      console.log('sent listStreamers');
    } catch (e) {
      console.error(e);
    }
  });

  ws.on('message', (data, isBinary) => {
    const text = isBinary ? data.toString('utf8') : data.toString();
    console.log('RECV:', text.slice(0, 500));
    try {
      const msg = JSON.parse(text);
      if (msg.type === 'streamerList' || msg.type === 'config' || msg.ids) {
        clearTimeout(timer);
        console.log('OK protocol seems alive. type=', msg.type, 'ids=', msg.ids || msg.messageStreamerList);
        setTimeout(() => process.exit(0), 500);
      }
    } catch (_) {}
  });

  ws.on('error', (err) => {
    console.error('WS error:', err.message);
    clearTimeout(timer);
    process.exit(1);
  });

  ws.on('close', (code, reason) => {
    console.log('WS close', code, reason.toString());
  });
}

main();
