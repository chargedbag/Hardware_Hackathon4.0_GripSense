const puppeteer = require('puppeteer-core'); const sleep = ms => new Promise(r => setTimeout(r, ms));
let pass = 0, fail = 0; const check = (n, c, x) => { if (c) { pass++; console.log('PASS', n); } else { fail++; console.log('FAIL', n, x || ''); } };
(async () => {
  const browser = await puppeteer.launch({ executablePath: process.env.CHROME || 'C:/Program Files/Google/Chrome/Application/chrome.exe', headless: 'new', args: ['--no-sandbox', '--use-gl=swiftshader', '--enable-unsafe-swiftshader'] });
  for (const mirror of [false, true]) {
    const page = await browser.newPage(); await page.setViewport({ width: 1500, height: 900 });
    const errs = []; page.on('pageerror', e => errs.push(e.message));
    await page.goto(require('url').pathToFileURL(require('path').resolve(__dirname, '../GripSense_Airport_Sim_LiveMirror.html')).href + '?speed=6&nointro');
    const ev = (f, a) => page.evaluate(f, a);
    const waitFor = async (fn, ms = 40000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { if (await ev(fn)) return true; await sleep(100); } return false; };
    await ev(m => { localStorage.clear(); const c = document.getElementById('bFollow'); if (c.checked !== m) c.click(); }, mirror);
    await waitFor(() => GS.Link.tele && GS.Link.tele.state === 'IDLE');
    await ev(() => { document.getElementById('bStart').click(); document.getElementById('passSel').value = 'GS-BP-1001'; document.getElementById('passGo').click(); document.getElementById('placeGo').click(); });
    const tag = mirror ? 'mirror+simulated' : 'twin';
    check(`${tag}: reached SORT`, await waitFor(() => GS.App.step === 'SORT'), JSON.stringify(await ev(() => GS.App.hold)));
    await sleep(400); check(`${tag}: twin runs only when mirror off`, await ev(m => m ? (!GS.VArm.busy() && !!GS.App.mirrorJob) : (GS.VArm.busy() || GS.App.virtualDone) && !GS.App.mirrorJob, mirror));
    check(`${tag}: real (mock) placed left`, await waitFor(() => GS.App.lastBoardPick && GS.App.lastBoardPick.ok && GS.App.lastBoardPick.carriage === 'L', 60000));
    check(`${tag}: 3D bag on left carriage`, await waitFor(() => GS.App.bagPlaced && GS.App.bag.position.x < 0 && GS.App.bag.parent.type === 'Scene', 20000));
    check(`${tag}: no page errors`, !errs.length, errs.join('|'));
    await page.close();
  }
  console.log(`\n${pass} passed, ${fail} failed`); await browser.close(); process.exit(fail ? 1 : 0);
})();
