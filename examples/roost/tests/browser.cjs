// Run with Playwright available and a built build/roost directory.
// Intercept local files so tests need no server or network. A test-only
// clock avoids rendering thousands of intermediate frames on CPU-only CI.
const assert = require('node:assert/strict');
const {chromium} = require('playwright');
const {open, glOK, errors} = require('./browser-host.cjs');

async function point(page, id, u = .5) {
  const selector = id === 'steer' ? '[data-steer]' : '[data-action="'+id+'"]';
  const [x,y,hit] = await page.evaluate(({selector, u})=>{
    const rect=document.querySelector(selector).getBoundingClientRect();
    const x=rect.x+u*rect.width, y=rect.y+rect.height*.5;
    return [x,y,!!document.elementFromPoint(x,y)?.closest(selector)];
  }, {selector,u});
  assert.ok(hit, `${id} at ${x},${y} obstructed`);
  return [x,y];
}
async function desktop(browser) {
  const p = await open(browser,{viewport:{width:1088,height:710}}, '?quality=high');
  const press = key => p.keyboard.press(key);
  const click = async id => p.mouse.click(...await point(p,id));
  const frame = () => p.evaluate(()=>window.frame());
  const state = expr => p.evaluate(expr);
  assert.equal(await state('test.s.track'), 0);
  await click('paint-3');
  await press('ArrowRight');
  await press('b');
  await frame();
  assert.equal(await state('test.s.rig'), 1);
  assert.equal(await state('test.audio.ctx.state'), 'running');
  await p.locator('[data-tune="0"]').fill('510');
  assert.equal(await state('test.s.setup[0]'), 510);
  await click('factory');
  assert.equal(await state('test.s.setup[0]'), 440);
  // Project a visible hub from the live model and tap it as a user would.
  const hub = await state(async()=>{
    const {project}=await import('./matrix.mjs');
    const r=test.renderer;
    const pos=project(r.cam.vp,r.hubs.slice(3,6));
    return [(1+pos[0])*innerWidth/2,(1-pos[1])*innerHeight/2];
  });
  await p.mouse.click(...hub);
  assert.equal(await state('test.s.selected'), 1);
  await click('cutaway');
  await click('forces');
  await frame();
  assert.ok(await state('test.s.cutaway && !document.querySelector("#forces").hidden'));
  await click('wheel-1');
  await click('rig-2');
  await state('advance(660)');
  await press('y');
  assert.equal(await state('test.s.tape[0][7]'), 0);
  assert.equal(await state('test.s.landings.length'), 1);
  await click('landing');
  assert.equal(await state('test.s.rate'), .125);
  const peak = await state('test.s.plot().at');
  await click('peak');
  assert.equal(await state('test.s.seek'), peak);
  assert.equal(await state('test.s.playing'), false);
  await click('plot');
  assert.equal(await state('test.s.loadPlot'), false);
  await p.locator('#seek').fill('13');
  await press('ArrowRight');
  assert.equal(await state('test.s.seek'), 13.125);
  await press('Escape');
  assert.equal(await state('test.s.frame[7]'), 660);
  await press('Escape');
  await press('Enter');
  await p.keyboard.down('w');
  await state('advance(216)');
  assert.ok(await state('test.record(test.s.frame)[11] > 4'));
  await press('c');
  await press('x');
  await press('t');
  await frame();
  assert.ok(await state('test.s.telemetry && !test.s.shell && test.s.view===1'));
  await p.keyboard.up('w');
  await press('Escape');
  const stopped=await state('test.s.frame[0]');
  await frame();
  assert.equal(await state('test.s.frame[0]'),stopped);
  await click('resume');
  await p.keyboard.down('w');
  await state('advance(4600)');
  await p.keyboard.up('w');
  assert.equal(await p.locator('.results').count(),1);
  assert.equal(await state('test.record(test.s.frame)[36]'),3);
  assert.equal(await state('test.record(test.s.frame)[42]'),0);
  await click('replay');
  await press('j');
  await click('subject');
  await frame();
  assert.equal(await state('test.s.subject'),1);
  await click('exit-replay');
  await click('home');
  await click('event-2');
  await click('start');
  await p.keyboard.down('w');
  await state('advance(1100)');
  await p.keyboard.up('w');
  assert.ok(await state('test.s.ghost && test.s.best > 0'));
  await p.reload();
  await p.waitForFunction(()=>document.body.dataset.ready,null,{polling:100});
  assert.ok(await state('test.s.event===2 && test.s.track===1 && test.s.paint===3'));
  await state('window.pads=[{connected:true,axes:[0],buttons:Array.from({length:16},(_,i)=>({pressed:i===9,value:0}))}]');
  await frame();
  assert.ok(await state('test.s.mode===2 && test.s.ghost && test.s.input.pad'));
  await state('pads[0].buttons[9].pressed=false; pads[0].buttons[7].value=.4; advance(215)');
  assert.ok(await state('test.record(test.s.frame)[11]>0'));
  await state('window.dispatchEvent(new Event("blur"))');
  assert.ok(await state('test.s.paused'));
  await glOK(p);
  await p.close();
  console.log('Keyboard, workshop picking, substeps, race, replay, audio, saved ghost and gamepad passed');
}

async function touch(browser) {
  const p = await open(browser,{viewport:{width:390,height:844},hasTouch:true,isMobile:true},'?quality=low');
  const tap = async id => p.touchscreen.tap(...await point(p,id));
  const cdp=await p.context().newCDPSession(p);
  const touch = (type, ...points) => cdp.send('Input.dispatchTouchEvent',{
    type:'touch'+type, touchPoints:points.map(([x,y],id)=>({x,y,id})),
  });
  await tap('shop');
  await tap('rig-3');
  const gas=await point(p,'hold-go');
  await touch('Start',gas);
  await p.evaluate(()=>advance(140));
  await touch('End');
  assert.ok(await p.evaluate(()=>test.s.frame[12]>8));
  await p.setViewportSize({width:844,height:390});
  await p.evaluate(()=>frame());
  const brake=await point(p,'hold-stop');
  await point(p,'hold-left');
  await point(p,'hold-right');
  await touch('Start',brake);
  await p.evaluate(()=>advance(240));
  await touch('End');
  assert.ok(await p.evaluate(()=>Math.abs(test.s.frame[12])<.1));
  await tap('home');
  await p.setViewportSize({width:390,height:844});
  await tap('event-5');
  await tap('start');
  const right=await point(p,'steer',.9);
  const throttle=await point(p,'hold-go');
  await touch('Start',throttle,right);
  await p.evaluate(()=>advance(38));
  assert.ok(await p.evaluate(()=>test.s.input.steer<-.8 && test.record(test.s.frame)[11]>1));
  // A HUD change must not orphan the active steering and pedal pointers.
  await p.keyboard.press('t');
  await touch('Move',throttle,await point(p,'steer',.1));
  await p.evaluate(()=>advance(10));
  assert.ok(await p.evaluate(()=>test.s.input.steer>.8 && test.s.input.touchKeys.size===2));
  assert.equal(await p.locator('[data-action="hold-go"].pressed').count(),1);
  await touch('End');
  assert.equal(await p.evaluate(()=>test.s.input.touchKeys.size),0);
  await tap('camera');
  await tap('telemetry');
  await tap('pause');
  await tap('resume');
  await touch('Start',[125,340],[240,340]);
  await touch('Move',[91,340],[284,340]);
  await touch('End');
  await p.evaluate(()=>frame());
  assert.ok(await p.evaluate(()=>test.s.zoom<1 && !test.s.paused));
  await glOK(p);
  await p.close();
  console.log('Touch pedals, simultaneous steering, camera, pinch and pause passed');
}

async function landing(browser) {
  const p=await open(browser,{viewport:{width:1280,height:800}},'?mode=landing&track=0');
  const impact=await p.evaluate(()=>{
    const {s,record}=test;
    const car=record(s.frame);
    return {frozen:s.replay&&!s.playing,visible:s.telemetry&&s.forces&&!s.shell,
      when:s.seek, first:s.landings[0], peak:s.plot().peak,
      load:Math.max(...[54,78,102,126].map(i=>car[i]))};
  });
  assert.ok(impact.frozen && impact.visible && impact.when>=impact.first);
  assert.equal(impact.peak,impact.load);
  await p.keyboard.press('j');
  assert.ok(await p.evaluate(()=>test.s.playing && test.s.rate===.125 && test.s.seek<test.s.landings[0]));
  await p.keyboard.press('Escape');
  await p.evaluate(()=>frame());
  assert.ok(await p.evaluate(()=>!test.s.replay && test.s.mode===3));
  await glOK(p);
  await p.close();
  console.log('Direct landing replay and return to driving passed');
}

async function run(){
  const browser=await chromium.launch({executablePath:process.env.CHROMIUM || undefined,
    args:['--enable-unsafe-swiftshader','--disable-dev-shm-usage']});
  try {
    await desktop(browser);
    await touch(browser);
    await landing(browser);
    const p = await open(browser,{viewport:{width:960,height:620}},'offline');
    await p.keyboard.press('b');
    await p.waitForSelector('.workshop');
    await glOK(p);
    console.log('Offline HTML passed');
  } finally {await browser.close();}
}
run().catch(e=>{console.error(e,errors);process.exitCode=1;});
