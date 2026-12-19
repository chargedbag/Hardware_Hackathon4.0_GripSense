const puppeteer = require('puppeteer-core'), { spawn } = require('child_process'), path = require('path');
const sleep = ms => new Promise(r => setTimeout(r, ms));
let pass = 0, fail = 0; const check = (n, c, x) => { if (c) { pass++; console.log('PASS', n); } else { fail++; console.log('FAIL', n, x || ''); } };
const SIM = path.resolve(__dirname, '..'), HTML = path.join(SIM, 'GripSense_Airport_Sim_LiveMirror.html');
const start = () => { const s = spawn('node', [path.join(SIM, 'mock_glyph_server.js'), HTML, '8181']); s.stdout.on('data', () => {}); return s; };
(async () => {
  let srv = start(); await sleep(800);
  const browser = await puppeteer.launch({ executablePath: process.env.CHROME || 'C:/Program Files/Google/Chrome/Application/chrome.exe', headless: 'new', args: ['--no-sandbox', '--use-gl=swiftshader', '--enable-unsafe-swiftshader'] });
  const page = await browser.newPage(); await page.setViewport({ width: 1500, height: 900 });
  const errs = []; page.on('pageerror', e => errs.push(e.message));
  await page.goto(require('url').pathToFileURL(HTML).href + '?speed=4&nointro');
  const ev = (f, a) => page.evaluate(f, a);
  const waitFor = async (fn, ms = 30000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { if (await ev(fn)) return true; await sleep(100); } return false; };
  await ev(() => { localStorage.clear(); document.getElementById('cfgWs').value = 'ws://localhost:8181/'; document.getElementById('selMode').value = 'live'; document.getElementById('bSaveCfg').click(); });
  check('LIVE', await waitFor(() => document.getElementById('banner').textContent.includes('LIVE BOARD · LIVE')));
  check('mirror on by default', await ev(() => GS.App.followBoard && document.getElementById('bFollow').checked));
  check('board idle, sort', await waitFor(() => GS.Link.tele && GS.Link.tele.state === 'IDLE' && GS.Link.tele.mode === 'sort'));
  // mode resync: force slider, mirror should put it back to sort
  await ev(() => GS.Link.cmd({ t: 'mode', mode: 'slider' }));
  check('mode resynced to sort while IDLE', await waitFor(() => GS.Link.tele.mode === 'slider', 3000) && await waitFor(() => GS.Link.tele.mode === 'sort', 6000));
  await ev(() => { document.getElementById('bStart').click(); const s = document.getElementById('passSel'); s.value = 'GS-BP-1002'; document.getElementById('passGo').click(); });
  srv.stdin.write('arch 04:A1:B2:C3 60\n');
  await ev(() => document.getElementById('placeGo').click());
  check('reached SORT with an ARMED mirror job', await waitFor(() => GS.App.step === 'SORT' && GS.App.mirrorJob && GS.App.mirrorJob.phase === 'ARMED', 40000), JSON.stringify(await ev(() => GS.App.hold)));
  check('virtual twin NOT running', await ev(() => !GS.VArm.busy()));
  check('bag is a ghost before the box reaches the jaws', await ev(() => GS.App.bag.userData.body.material.opacity < 0.5));
  await sleep(1500);
  check('arm still at home while waiting (nothing moved)', await ev(() => GS.Link.tele.state === 'IDLE'));
  srv.stdin.write('jaw 60\n');
  check('PICK_START -> PICKING, bag solid', await waitFor(() => GS.App.mirrorJob.phase !== 'ARMED', 10000) && await ev(() => GS.App.bag.userData.body.material.opacity === 1));
  check('bag attached to the head while carrying', await waitFor(() => GS.App.mirrorJob.phase === 'CARRYING', 20000));
  // pose tracking error while moving
  let maxErr = 0;
  for (let i = 0; i < 25; i++) { const e = await ev(() => { const t = GS.Link.tele, d = GS.Mirror.disp; return d ? Math.max(Math.abs(d.lift - t.lift_mm), Math.abs(d.turn - t.turn_deg) / 3, Math.abs(d.jaw - t.jaw_mm)) : 99; }); maxErr = Math.max(maxErr, e); await sleep(120); }
  check(`3D pose tracks hb (max err ${maxErr.toFixed(1)} mm or deg/3)`, maxErr < 15);
  await waitFor(() => GS.Link.tele.state === 'TURN', 15000);
  await page.screenshot({ path: require('os').tmpdir() + '/shot_mirror_turn.png' });
  check('PLACED: real done ok, bag on right carriage', await waitFor(() => GS.App.lastBoardPick && GS.App.lastBoardPick.ok, 60000) && await ev(() => GS.App.mirrorJob.phase === 'DONE' && GS.App.bagPlaced && GS.App.bag.parent && GS.App.bag.parent.type === 'Scene' && GS.App.bag.position.x > 0));
  await waitFor(() => GS.Link.tele.state === 'IDLE', 10000);
  await page.screenshot({ path: require('os').tmpdir() + '/shot_mirror_placed.png' });
  // STOP via Escape, then Home button
  await ev(() => GS.Link.cmd({ t: 'stop' }));
  check('stop -> STOPPED', await waitFor(() => GS.Link.tele.state === 'STOPPED', 3000));
  await page.keyboard.press('Escape');
  await ev(() => document.getElementById('bHome').click());
  check('Home button -> HOMING -> IDLE sort', await waitFor(() => GS.Link.tele.state === 'IDLE' && GS.Link.tele.mode === 'sort', 15000));
  // stale freeze
  const d0 = await ev(() => ({ ...GS.Mirror.disp }));
  srv.kill(); await sleep(2500);
  const d1 = await ev(() => ({ ...GS.Mirror.disp }));
  check('stale: 3D arm frozen', Math.abs(d0.lift - d1.lift) < 0.5 && Math.abs(d0.turn - d1.turn) < 0.5);
  check('banner DISCONNECTED', await waitFor(() => document.getElementById('banner').textContent.includes('DISCONNECTED'), 5000));
  srv = start();
  check('reconnects', await waitFor(() => document.getElementById('banner').textContent.includes('LIVE BOARD · LIVE'), 15000));
  check('no page errors', !errs.length, errs.join('|'));
  console.log(`\n${pass} passed, ${fail} failed`); srv.kill(); await browser.close(); process.exit(fail ? 1 : 0);
})();
