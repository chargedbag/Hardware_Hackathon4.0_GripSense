// Headless test of GripSense_Airport_Sim.html (simulated board, speed x8, intro skipped).
const puppeteer = require('puppeteer-core'), path = require('path');
const FILE = require('url').pathToFileURL(path.resolve(process.argv[2] || path.join(__dirname, '../GripSense_Airport_Sim.html'))).href + '?speed=8&nointro';
const OUT = process.env.OUT || require('os').tmpdir();
const sleep = ms => new Promise(r => setTimeout(r, ms));
let pass = 0, fail = 0;
const check = (n, c, x) => { if (c) { pass++; console.log('PASS', n); } else { fail++; console.log('FAIL', n, x || ''); } };
(async () => {
  const browser = await puppeteer.launch({ executablePath: process.env.CHROME || 'C:/Program Files/Google/Chrome/Application/chrome.exe', headless: 'new', args: ['--no-sandbox', '--use-gl=swiftshader', '--enable-unsafe-swiftshader'] });
  const page = await browser.newPage(); await page.setViewport({ width: 1500, height: 900 });
  const errs = []; page.on('pageerror', e => errs.push(e.message)); page.on('console', m => { if (m.type() === 'error') errs.push(m.text()); });
  await page.goto(FILE);
  await page.evaluate(() => localStorage.clear());
  const ev = (f, a) => page.evaluate(f, a);
  const waitFor = async (fn, ms = 20000, arg) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { if (await ev(fn, arg)) return true; await sleep(100); } return false; };
  const click = id => ev(id => document.getElementById(id).click(), id);
  const setCk = (id, v) => ev(([id, v]) => { const e = document.getElementById(id); e.checked = v; e.dispatchEvent(new Event('change')); }, [id, v]);
  const state = () => ev(() => ({ step: GS.App.step, hold: GS.App.hold, ck: GS.App.ck && { sim: GS.App.ck.sim, real: GS.App.ck.real, uid: GS.App.ck.uid, saved: GS.App.ck.saved, tag: GS.App.ck.tag } }));

  check('tag codec round trip', await ev(() => { const r = { pass_id: 'GS-BP-1001', name: 'Asha Raman', fl: 'A', flight: 'AI202', carriage: 'L', size: 'M', ir: { w1: true, w2: false, s1: true, s2: true }, ts: 1797000000 };
    const d = GS.TagCodec.dec(GS.TagCodec.enc(r)); return d.pass_id === r.pass_id && d.name === r.name && d.flight === 'AI202' && d.carriage === 'L' && d.size === 'M' && d.ir.w1 && !d.ir.w2 && d.ts === r.ts; }));
  check('tag codec detects a flipped byte', await ev(() => { const b = GS.TagCodec.enc({ pass_id: 'X', name: 'Y', fl: 'A', flight: 'AI202', carriage: 'L', size: 'M', ir: {}, ts: 1 }); b[0] = (b[0][0] === 'A' ? 'B' : 'A') + b[0].slice(1); return GS.TagCodec.dec(b).err === 'CRC'; }));
  check('board homed', await waitFor(() => GS.Link.tele && GS.Link.tele.state === 'IDLE' && GS.Link.tele.mode === 'sort'));

  async function checkin(passId, { expectHold = null, holdStep = null } = {}) {
    await click('bStart');
    check(`${passId}: pass popup shown with 10 passes`, await ev(() => !document.getElementById('mPass').classList.contains('hidden') && document.getElementById('passSel').options.length === 10));
    await ev(id => { const s = document.getElementById('passSel'); s.value = id; s.dispatchEvent(new Event('change')); }, passId);
    await click('passGo');
    check(`${passId}: place-baggage popup shown`, await ev(() => !document.getElementById('mPlace').classList.contains('hidden')));
    await click('placeGo');
    if (expectHold) {
      check(`${passId}: hold ${expectHold}`, await waitFor(h => GS.App.hold && GS.App.hold.code === h, 30000, expectHold), JSON.stringify(await state()));
      if (holdStep) check(`${passId}: held at ${holdStep}`, await ev(k => GS.App.hold.key === k, holdStep));
      return;
    }
  }
  async function finishSort(side, name) {
    check(`${name}: reached pick and place`, await waitFor(() => GS.App.step === 'SORT', 40000), JSON.stringify(await state()));
    check(`${name}: virtual arm placed ${side}`, await waitFor(s => GS.App.virtualDone && (s === 'L' ? GS.App.bag.position.x < -100 : GS.App.bag.position.x > 100), 30000, side));
    check(`${name}: real arm placed ${side}`, await waitFor(s => GS.App.lastBoardPick && GS.App.lastBoardPick.ok && GS.App.lastBoardPick.carriage === s, 40000, side), JSON.stringify(await ev(() => GS.App.lastBoardPick)));
    await waitFor(() => GS.Link.tele.state === 'IDLE' && GS.Link.tele.turn_deg === 0, 20000);
  }

  // 1 Flight A -> left; virtual bag Medium; real 60 mm Medium
  await checkin('GS-BP-1001');
  check('A: bag waits in the rig before scanning', await waitFor(() => !document.getElementById('countdown').classList.contains('hidden') && document.getElementById('cdText').textContent.includes('real rig') && !GS.App.ck.real, 30000));
  await page.screenshot({ path: OUT + '/shot_rigwait.png' });
  check('A: 10 s wait shown', await waitFor(() => !document.getElementById('countdown').classList.contains('hidden'), 30000));
  await page.screenshot({ path: OUT + '/shot_wait.png' });
  await finishSort('L', 'A');
  let st = await state();
  check('A: measured Medium, virtual bag 60 mm', st.ck.real.size === 'M' && st.ck.sim.width === 60, JSON.stringify(st.ck));
  check('A: check-in saved to cloud', st.ck.saved === 'saved' && await ev(() => GS.MOCK_DB.checkins.some(r => r.pass_id === 'GS-BP-1001' && r.size === 'M' && r.ir.w1 && !r.ir.w2)));
  check('A: tag holds pass, name, size, flight A, IR bits', st.ck.tag.pass_id === 'GS-BP-1001' && st.ck.tag.name === 'Asha Raman' && st.ck.tag.fl === 'A' && st.ck.tag.size === 'M' && st.ck.tag.ir.w1 && !st.ck.tag.ir.w2);
  await page.screenshot({ path: OUT + '/shot_done.png' });

  // 2 Flight B -> right with a real 90 mm box: virtual bag follows the IR reading
  await ev(() => { document.getElementById('mW').value = '90'; });
  await checkin('GS-BP-1004');
  check('B: measured Large, virtual bag reshaped to 90 mm', await waitFor(() => GS.App.ck && GS.App.ck.real && GS.App.ck.real.size === 'L' && GS.App.bag.userData.width === 90, 30000));
  await finishSort('R', 'B');
  await ev(() => { document.getElementById('mW').value = '60'; });

  // 3 Not seated -> hold at measure; fix and retry
  await setCk('mSeat', false);
  await ev(() => { window.__skip = setInterval(() => { const b = document.getElementById('cdSkip'); if (!b.classList.contains('hidden')) b.click(); }, 50); });
  await checkin('GS-BP-1005', { expectHold: 'NOT_SEATED', holdStep: 'MEASURE' });
  await page.screenshot({ path: OUT + '/shot_hold.png' });
  await setCk('mSeat', true);
  await ev(() => { GS.MB().bench.arch = { uid: document.getElementById('mTag').value, width: 60, seated: true }; });
  await click('bRetry');
  await finishSort('L', 'retry after re-seat');

  // 4 No tag -> hold at write
  await ev(() => { document.getElementById('mTag').value = ''; });
  await checkin('GS-BP-1002', { expectHold: 'NO_TAG', holdStep: 'WRITE' });
  await ev(() => { document.getElementById('mTag').value = '04:A1:B2:C3'; GS.MB().bench.arch.uid = '04:A1:B2:C3'; });
  await click('bRetry');
  await finishSort('R', 'retry after adding tag');

  // 5 Tag write fails -> hold, retry after fault clears
  await setCk('fTag', true);
  await checkin('GS-BP-1003', { expectHold: 'WRITE_FAIL', holdStep: 'WRITE' });
  await setCk('fTag', false); await click('bRetry');
  await finishSort('L', 'retry after write failure');

  // 6 Cloud down: check-in queued, sorting continues from cache, queue flushes later
  await setCk('fCloud', true);
  await checkin('GS-BP-1008');
  await finishSort('R', 'cloud down');
  st = await state();
  check('cloud down: check-in queued', st.ck.saved === 'queued' && await ev(() => GS.Cloud.queue.length >= 1));
  await setCk('fCloud', false);
  check('cloud back: queue flushed', await waitFor(() => GS.Cloud.queue.length === 0 && GS.MOCK_DB.checkins.some(r => r.pass_id === 'GS-BP-1008'), 15000));

  // 7 Wrong tag at read: swap the tag on the box during the 10 s wait
  await checkin('GS-BP-1009');
  await waitFor(() => GS.App.step === 'WAIT', 30000);
  await ev(() => { GS.MB().bench.arch.uid = '04:5E:19:7D'; });
  check('swapped tag: hold at read', await waitFor(() => GS.App.hold && GS.App.hold.key === 'READ', 30000), JSON.stringify(await state()));
  check('swapped tag: arm was never armed', await ev(() => GS.Link.tele.assign === null && GS.Link.tele.state === 'IDLE'));
  await ev(() => { GS.MB().bench.arch.uid = '04:A1:B2:C3'; });
  await click('bRetry');
  await finishSort('L', 'retry with the right tag');

  // 8 Real pad miss: real arm aborts on its own, virtual still finishes
  await setCk('fMiss', true);
  await checkin('GS-BP-1010');
  check('pad miss: virtual placed anyway', await waitFor(() => GS.App.virtualDone, 40000));
  check('pad miss: real arm GRIP_MISS', await waitFor(() => GS.App.lastBoardPick && GS.App.lastBoardPick.err === 'GRIP_MISS', 40000));
  await setCk('fMiss', false);
  await ev(() => { GS.MB().bench.jawBox = null; });
  await waitFor(() => GS.Link.tele.state === 'IDLE' && GS.Link.tele.lim.jaw && GS.Link.tele.lim.lift, 20000);

  // 9 Slider demo via the button, both ends, then back
  await click('bGoSlider');
  check('slider: board in slider mode', await waitFor(() => GS.Link.tele.mode === 'slider'));
  for (const mm of [40, 90]) {
    await ev(mm => GS.sendSlider(mm), mm);
    check(`slider ${mm}: finished`, await waitFor(mm => document.getElementById('d2Done').textContent.includes(`${mm} mm`), 20000, mm));
    const t = await ev(() => GS.Link.tele);
    check(`slider ${mm}: lift and turntable still`, t.lift_mm === 60 && t.turn_deg === 0);
    await waitFor(() => !GS.VArm.busy(), 20000);
  }
  await page.screenshot({ path: OUT + '/shot_slider.png' });
  await click('bBack1');
  check('back to check-in: sort mode', await waitFor(() => GS.Link.tele.mode === 'sort'));

  check('no page errors', errs.length === 0, errs.join(' | '));
  console.log(`\n${pass} passed, ${fail} failed`);
  await browser.close(); process.exit(fail ? 1 : 0);
})();
