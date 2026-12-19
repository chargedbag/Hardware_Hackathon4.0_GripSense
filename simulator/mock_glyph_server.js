// mock_glyph_server.js: pretends to be the GLYPH C5 over a real WebSocket, so the
// airport simulator's LIVE mode can be tested without hardware. All data it sends is SIMULATED.
// It runs the same MockBoard code that is inside GripSense_Sim.html.
//
//   npm install ws
//   node mock_glyph_server.js [path/to/GripSense_Sim.html] [port]
// Then in the simulator: Board link = Live, Settings URL = ws://localhost:8181/
// Type commands here to act as the table:
//   arch <uid> <widthMm> [unseated]   put the box (with that tag UID) in the arch; uid - = no tag
//   archout                           take it out of the arch
//   jaw <widthMm>                     put the box under the jaws
//   jawout                            take it away
//   fault miss|mag|tag|none           left pad misses / left pad sensor lost / tag write fails / clear
const fs = require('fs'), path = require('path'), readline = require('readline');
const { WebSocketServer } = require('ws');
const htmlPath = process.argv[2] || path.join(__dirname, 'GripSense_Airport_Sim.html');
const port = +(process.argv[3] || 8181);
const html = fs.readFileSync(htmlPath, 'utf8');
const a = html.indexOf('const CFG = {'), b = html.indexOf('//#MOCKBOARD-END');
if (a < 0 || b < 0) throw new Error('MockBoard code not found in ' + htmlPath);
const location = { search: '' };
const { CFG, MockBoard } = new Function('location', html.slice(a, b) + '\nreturn { CFG, MockBoard };')(location);

let client = null;
const board = new MockBoard(CFG, m => { if (client && client.readyState === 1) client.send(JSON.stringify(m)); });
let last = Date.now();
setInterval(() => { const n = Date.now(); let dt = Math.min(0.1, (n - last) / 1000); last = n; while (dt > 1e-6) { const h = Math.min(0.01, dt); board.tick(h); dt -= h; } }, 20);

const wss = new WebSocketServer({ port });
wss.on('connection', ws => {
  if (client) client.close();          // the real board serves one laptop at a time
  client = ws; console.log('laptop connected');
  ws.on('message', d => { let m; try { m = JSON.parse(d); } catch (e) { return; } board.receive(m); });
  ws.on('close', () => { if (client === ws) client = null; console.log('laptop disconnected'); });
});
console.log(`Mock GLYPH (SIMULATED) on ws://localhost:${port}/`);

readline.createInterface({ input: process.stdin }).on('line', line => {
  const [cmd, x, y, z] = line.trim().split(/\s+/);
  if (cmd === 'arch') { board.bench.arch = { uid: x === '-' ? '' : x, width: +y || 60, seated: z !== 'unseated' }; }
  else if (cmd === 'archout') board.bench.arch = null;
  else if (cmd === 'jaw') { board.bench.arch = null; board.bench.jawBox = { width: +x || 60 }; }
  else if (cmd === 'jawout') board.bench.jawBox = null;
  else if (cmd === 'fault') { board.faults.padMissL = x === 'miss'; board.faults.magLostL = x === 'mag'; board.faults.tagWriteFail = x === 'tag'; }
  else if (cmd) console.log('unknown command');
  console.log(`state ${board.state}, mode ${board.mode}, assign ${board.assign ? board.assign.uid : '-'}`);
});
