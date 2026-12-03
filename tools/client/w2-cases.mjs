import assert from 'node:assert/strict';
import path from 'node:path';
import { writeFile } from 'node:fs/promises';
import { readCombatScene } from './w2-observation.mjs';
import { readWorld, waitWorld, waitVisibleWorld } from './world-observation.mjs';
import { observedPage } from './browser.mjs';
import { decodeObservedFrames, runReconnectCase } from './reconnect-test.mjs';

export function w2Cases({ browser, output, temporary, devBinary, startHost, setHost, capture, guest, ready }) {
  let host;
  const start = async (name, options = {}) => {
    host = await startHost({ nativeBinary: devBinary, database: path.join(temporary, `${name}.sqlite`), ...options });
    setHost(host);
    return host;
  };
  const state = async () => {
    const response = await fetch(host.url + 'world/test/state');
    assert.equal(response.status, 200);
    return response.json();
  };
  const post = async (route) => {
    const response = await fetch(host.url + `world/test/${route}`, { method: 'POST' });
    assert.equal(response.status, 200, route);
    return response.json();
  };
  const sessions = (s) => [...new Map(s.connections.filter(c => c.kind === 'game' && c.session.identified && c.session.currentController).map(c => [c.session.group, c.session])).values()];
  const session = async (group) => sessions(await state()).find(s => s.group === group);
  const until = async (read, predicate, description, timeout = 12000) => {
    const deadline = Date.now() + timeout;
    let value;
    do {
      value = await read();
      if (predicate(value)) return value;
      await new Promise(r => setTimeout(r, 60));
    } while (Date.now() < deadline);
    throw new Error(`${description}: ${JSON.stringify(value?.world ? {tick:value.world.tick,events:value.world.events.slice(-8),sessions:sessions(value)} : value)}`);
  };
  const enter = async (storageState, browserInstance = browser) => {
    const before = sessions(await state()).map(s => s.group);
    const observed = await observedPage(browserInstance, host.url, { storageState });
    const autoConnected = await guest(observed);
    if (autoConnected) {
      // A stored guest token auto-connects before any pointer interaction. The
      // frozen client still needs one trusted canvas gesture to arm its input
      // listeners on that path; click an empty point on the start page.
      await observed.page.mouse.click(100, 100);
      await observed.page.waitForTimeout(150);
    }
    await ready(observed);
    await observed.page.mouse.move(640, 450);
    const native = await until(state, s => sessions(s).some(x => !before.includes(x.group) && x.life && x.playing), 'new authoritative life');
    observed.group = sessions(native).find(s => !before.includes(s.group) && s.life && s.playing).group;
    await waitVisibleWorld(observed.page);
    // The original Tutorial overlay auto-demonstrates a short move before it
    // hands input to the player. Wait for the authoritative body to settle so
    // a case's first deliberate mouse move is not competing with that demo.
    let previous;
    for (let attempt = 0; attempt < 24; ++attempt) {
      const current = await session(observed.group);
      if (current && previous &&
          Math.abs(current.bodyX - previous.bodyX) < 0.5 &&
          Math.abs(current.bodyY - previous.bodyY) < 0.5) break;
      previous = current;
      await observed.page.waitForTimeout(150);
    }
    return observed;
  };
  const save = async (name, value) => writeFile(path.join(output, `${name}-state.json`), JSON.stringify(value, null, 2) + '\n');
  const move = async (o, x, y, ms = 650) => {
    const start = await session(o.group);
    const centered = Math.hypot(x - 640, y - 450) < 1;
    await o.page.mouse.move(x, y, { steps: 4 });
    if (!centered) {
      // Wait until the original client has actually encoded this pointer move
      // into command 65; a fixed sleep alone races the first display frame.
      const deadline = Date.now() + 1200;
      let registered = false;
      while (Date.now() < deadline) {
        await o.page.waitForTimeout(50);
        const current = await session(o.group);
        if (current &&
            (current.aimDistance > 1 ||
             (start && Math.hypot(current.bodyX - start.bodyX, current.bodyY - start.bodyY) > 1))) {
          registered = true;
          break;
        }
      }
      if (!registered) {
        // A stored-token document occasionally drops the first CDP pointer
        // delta. Re-issue the same real mouse move; the server still receives
        // every command through the ordinary command-65 path.
        await o.page.mouse.move(1, 1);
        await o.page.waitForTimeout(30);
        await o.page.mouse.move(x, y, { steps: 4 });
      }
    }
    await o.page.waitForTimeout(ms);
    return session(o.group);
  };
  const stop = async o => move(o, 640, 450, 350);
  const liveScene = async o => {
    const scene = await readCombatScene(o.page);
    assert.ok(scene.now - scene.lastDraw < 500, 'Frozen renderer stopped drawing');
    return scene;
  };
  return {
    async 'W2-flower-mobs'() {
      await start('flower-mobs');
      const observed = await enter();
      const stacks = [];
      observed.page.on('pageerror', error => stacks.push(error.stack));
      try {
        const stages = [];
        let previousHandles = [];
        for (let generation = 0; generation < 2; ++generation) {
          assert.equal((await post(`fixture?name=flower-mobs&group=${observed.group}`)).queued, true);
          const scene = await until(async () => {
            assert.deepEqual(observed.errors, [], stacks.join('\n'));
            return readCombatScene(observed.page);
          }, scene => [63, 66, 70, 83].every(type =>
            scene.entities.some(entity => entity.mob?.type === type && entity.mob.renderer &&
              !previousHandles.includes(entity.handle))),
          'Original flower-like mob renderers');
          for (const type of [63, 66, 70, 83]) {
            const entity = scene.entities.find(entity => entity.mob?.type === type);
            assert.ok(entity.player, `Mob ${type} requires native flower state`);
            assert.equal(entity.healthFlags, 2, `Mob ${type} retains mob health rendering`);
          }
          previousHandles = scene.entities.filter(entity => entity.mob).map(entity => entity.handle);
          await observed.page.waitForTimeout(1200);
          const rendered = await liveScene(observed);
          assert.ok(rendered.lastDraw > scene.lastDraw, 'Original mob scene kept drawing');
          assert.deepEqual(observed.errors, [], stacks.join('\n'));
          stages.push(rendered);
        }
        await capture(observed, 'W2-flower-mobs');
        await save('W2-flower-mobs', { stages, stacks });
      } finally {
        await observed.context.close();
      }
    },
    async 'W3-gallery'() {
      const database = path.join(temporary, 'mob-gallery.sqlite');
      await start('mob-gallery', { database });
      const original = await enter();
      let restored;
      const recent = (o, label) => o.page.evaluate(text =>
        performance.now() - window.__worldProbe.labelLastSeen[text] < 300, label);
      const showRock = async o => {
        const rockDetails = "A rock. It doesn't do much.";
        for (let attempt = 0; attempt < 5; ++attempt) {
          await o.page.mouse.move(165, 27);
          await until(() => recent(o, 'Mob Gallery'), Boolean, 'original Gallery toolbar');
          await o.page.waitForTimeout(200);
          await o.page.mouse.click(165, 27, { delay: 120 });
          await o.page.waitForTimeout(250);
          await o.page.mouse.move(46, 136, { steps: 4 });
          await o.page.waitForTimeout(550);
          if (await recent(o, rockDetails)) {
            assert.equal(await recent(o, '45.5%'), true, 'Common Rock tooltip shows its loot odds');
            assert.equal(await recent(o, '1'), true, 'Common Rock tile displays one defeat');
            return;
          }
        }
        assert.fail('The original Gallery did not open and show the Rock tooltip');
      };
      try {
        const initial = await state();
        const mobs = initial.world.entities.filter(entity => entity.kind === 'mob');
        assert.ok(mobs.length > 3, 'Production Garden populated its spawn areas');
        assert.ok(new Set(mobs.map(entity => entity.type)).size > 3, 'Garden spawned multiple species');
        const before = initial.world.eventCursor;
        await post('fixture?name=target');
        await stop(original);
        await original.page.mouse.down({ button: 'left' });
        await until(state, value => value.world.events.some(event =>
          event.sequence > before && event.type === 'death'), 'original controls defeat fixture Rock');
        await original.page.mouse.up({ button: 'left' });
        await showRock(original);
        await capture(original, 'W3-gallery');

        const storage = await original.context.storageState();
        const oldOrigin = new URL(host.url).origin;
        await original.context.close();
        await host.close();
        await start('mob-gallery-restart', { database });
        storage.origins = storage.origins.map(entry => entry.origin === oldOrigin
          ? { ...entry, origin: new URL(host.url).origin } : entry);
        restored = await enter(storage);
        await showRock(restored);
        await capture(restored, 'W3-gallery-restart');
      } finally {
        await original.context.close();
        await restored?.context.close();
      }
    },
    async 'W2-abandon'() {
      await start('w2-abandon');
      const o = await enter();
      try {
        await post('fixture?name=empty');
        const entered = await session(o.group);
        // Run past f1938's 1231-frame telemetry interval (~21 seconds).
        for (const [x, y] of [[1120, 450], [160, 450], [640, 140], [640, 780],
          [1120, 450], [160, 450]]) {
          await move(o, x, y, 4500);
        }
        await stop(o);
        const moving = await until(() => session(o.group),
          s => s?.scaleTelemetryRequests > 0, 'original periodic renderer telemetry', 30000);
        const scene = await liveScene(o);
        assert.equal(moving.unsupportedTypes, 0, 'Ordinary movement emitted unsupported feedback');
        assert.ok(moving.requestAck > entered.requestAck + 60, 'Periodic telemetry stalled input ACKs');
        assert.ok(!Object.keys(scene.labels).some(label => label.includes('this action is not available yet')));
        const upright = scene.entities.find(e => e.player);
        assert.equal(upright?.angle, 0);
        assert.equal(upright.secondaryHealth, 0);
        const abandon = async () => {
          const before = await session(o.group);
          const hoveredAt = await o.page.evaluate(() => performance.now());
          await o.page.mouse.move(210, 27);
          await until(() => o.page.evaluate(since =>
            window.__worldProbe.labelLastSeen['Abandon game'] >= since, hoveredAt),
          Boolean, 'active Abandon toolbar after title transition');
          await o.page.mouse.click(210, 27);
          const world = await waitWorld(o.page,
            w => w.viewFlags === 4 && !w.followedEntity && !w.transform,
            'Abandon returned to the original Ready page');
          await until(() => o.page.evaluate(() => {
            const seen = window.__worldProbe.labelLastSeen.Ready;
            return seen && performance.now() - seen < 500;
          }), Boolean, 'Ready label after Abandon');
          const left = await session(o.group);
          assert.equal(left.playing, false);
          assert.equal(left.life, 0);
          assert.ok(!(await liveScene(o)).entities.some(e => e.player));
          // The Ready hit target appears during the original title fade. As
          // with initial login, inspect state before retrying an early click.
          for (let attempt = 0; attempt < 5; ++attempt) {
            await o.page.mouse.click(709, 464);
            try {
              await waitWorld(o.page,
                w => w.viewFlags === 0 && w.followedHandle === before.entityHandle + 32768 && w.transform,
                'Ready after Abandon installed a new player', 1200);
              break;
            } catch (error) {
              const current = await session(o.group);
              const view = await readWorld(o.page);
              if (attempt === 4 || current.playing || view.viewFlags !== 4) throw error;
            }
          }
          const next = await until(() => session(o.group),
            s => s?.playing && s.life && s.life !== before.life, 'new life after Abandon');
          const player = (await liveScene(o)).entities.find(e => e.player);
          assert.equal(player?.health, 255);
          assert.equal(player.secondaryHealth, 0);
          assert.equal(player.angle, 0);
          await waitVisibleWorld(o.page);
          await stop(o);
          return { before, world, left, next };
        };
        const first = await abandon();
        const second = await abandon();
        await save('W2-abandon', { entered, moving, first, second, scene, native: await state() });
        await capture(o, 'W2-abandon');
      } catch (error) {
        await save('W2-abandon-failure', { native: await state(), scene: await liveScene(o), world: await readWorld(o.page) });
        await capture(o, 'W2-abandon-failure');
        throw error;
      } finally { await o.context.close(); }
    },
    async 'W2-01'() {
      await start('w2-01');
      const o = await enter();
      try {
        const initialScene = await liveScene(o);
        const initialPlayer = initialScene.entities.find(e => e.player);
        assert.equal(initialPlayer?.health, 255, 'Player must enter with full health');
        assert.equal(initialPlayer.secondaryHealth, 0, 'Player must enter without a shield');
        assert.equal(initialPlayer.angle, 0, 'Player flower must start upright');
        assert.equal(initialScene.entities.filter(e => e.petal?.type === 1 && e.petal.rarity === 0).length,
          5, 'First entry must equip five Common Basic petals');
        assert.ok(!initialScene.entities.some(e => e.petal && e.petal.type !== 1),
          'First entry retained a Rose or Missile placeholder');
        const first = await stop(o);
        const still = await stop(o);
        assert.ok(Math.hypot(still.bodyX - first.bodyX, still.bodyY - first.bodyY) < 2);
        // Poll for the first authoritative movement after each real pointer
        // move instead of sampling at a fixed delay; the frozen client can take
        // several display frames to encode and publish the first command 65.
        const shuttle = async (x, y) => {
          const before = await session(o.group);
          await o.page.mouse.move(x, y, { steps: 4 });
          const deadline = Date.now() + 3000;
          let current = before;
          while (Date.now() < deadline) {
            await o.page.waitForTimeout(80);
            current = await session(o.group);
            if (current &&
                Math.hypot(current.bodyX - before.bodyX, current.bodyY - before.bodyY) > 5) break;
          }
          await o.page.mouse.move(640, 450);
          await o.page.waitForTimeout(300);
          const player = (await liveScene(o)).entities.find(e => e.player);
          assert.equal(player?.angle, 0, 'Movement rotated the player flower');
          assert.equal(player.secondaryHealth, 0, 'Movement granted a shield');
          return current;
        };
        const right = await shuttle(1120, 450), left = await shuttle(160, 450);
        const up = await shuttle(640, 140), down = await shuttle(640, 780);
        const nativeAfter=await state();
        await save('W2-01-after-directions',{still,right,left,up,down,native:nativeAfter});
        assert.ok(right.bodyX > still.bodyX + 5 && left.bodyX < right.bodyX - 5,
          `two-direction movement failed: ${JSON.stringify({still:{x:still.bodyX,y:still.bodyY,aim:still.aimAngle,dist:still.aimDistance},right:{x:right.bodyX,y:right.bodyY,aim:right.aimAngle,dist:right.aimDistance},left:{x:left.bodyX,y:left.bodyY,aim:left.aimAngle,dist:left.aimDistance}})}`);
        assert.ok(up.bodyY < left.bodyY - 5 && down.bodyY > up.bodyY + 5);
        await stop(o);
        await o.page.mouse.down({ button: 'left' });
        const attack = await until(() => session(o.group), s => s?.attack, 'left attack');
        await o.page.mouse.up({ button: 'left' });
        await o.page.mouse.down({ button: 'right' });
        const defend = await until(() => session(o.group), s => s?.defend, 'right defend');
        await o.page.mouse.up({ button: 'right' });
        await stop(o);
        const scene = await liveScene(o);
        assert.ok(scene.entities.some(e => e.petal?.type === 1));
        assert.ok(scene.entities.filter(e => e.petal).every(e => e.petal.type === 1));
        assert.ok(scene.entities.some(e => e.mob?.renderer));
        await save('W2-01', { first, still, right, left, up, down, attack, defend, scene, native: await state() });
        await capture(o, 'W2-01');
      } finally { await o.context.close(); }
    },
    async 'W2-02'() {
      await start('w2-02');
      const a = await enter(), b = await enter();
      try {
        assert.notEqual(await a.page.evaluate(() => localStorage.getItem('cp6_player_id')), await b.page.evaluate(() => localStorage.getItem('cp6_player_id')));
        await post('fixture?name=empty');
        // The two guests spawn 64 units apart on the same east-west line.
        // Move B clear of A's westward path before measuring independence.
        await move(b, 640, 780, 800); await stop(b);
        await stop(a); await stop(b);
        const initial = { a: await session(a.group), b: await session(b.group) };
        const movedA = await move(a, 160, 450);
        const stationaryB = await session(b.group);
        assert.ok(movedA.bodyX < initial.a.bodyX - 5);
        assert.ok(Math.hypot(stationaryB.bodyX - initial.b.bodyX, stationaryB.bodyY - initial.b.bodyY) < 2,
          `B moved while A moved: ${JSON.stringify({initial: initial.b, stationaryB, movedA})}`);
        await stop(a);
        const movedB = await move(b, 640, 140);
        assert.ok(movedB.bodyY < stationaryB.bodyY - 5);
        await stop(b);
        await a.page.mouse.down({ button: 'left' });
        await until(() => session(a.group), s => s.attack, 'A attack');
        assert.equal((await session(b.group)).attack, false);
        await a.page.mouse.up({ button: 'left' });
        const sceneA = await liveScene(a), sceneB = await liveScene(b);
        assert.equal(sceneA.entities.filter(e => e.player).length, 2);
        assert.equal(sceneB.entities.filter(e => e.player).length, 2);
        for (const scene of [sceneA, sceneB]) {
          const players = scene.entities.filter(e => e.player);
          const own = players.find(e => e.handle === 32769);
          assert.ok(players.every(e => e.style?.type === 16), 'Native flower layer');
          assert.equal(scene.entities.filter(e => e.style?.type === 15 && e.petal?.owner === own.handle && !(e.style.flags & 1)).length, 5,
            'Only the local orbiting petals are promoted above the other flower');
        }
        for (const [o, label] of [[a,'A'],[b,'B']]) await capture(o, `W2-02-${label}`);
        await save('W2-02', { initial, movedA, stationaryB, movedB, sceneA, sceneB, native: await state() });
      } finally { await a.context.close(); await b.context.close(); }
    },
    async 'W2-03'() {
      await start('w2-03');
      const o = await enter();
      try {
        const beforeWall = (await state()).world.eventCursor;
        await post('fixture?name=wall');
        const contact = await until(state, s => s.world.events.some(e =>
          e.sequence > beforeWall && e.type === 'knockback'), 'body contact knockback');
        const trajectory = [];
        for (const [x,y] of [[640,80],[80,80],[1200,80],[640,800]]) {
          trajectory.push(await move(o,x,y,700));
          const native = await state();
          for (const entity of native.world.entities.filter(e => e.kind === 'player')) {
            assert.ok(Number.isFinite(entity.x) && Number.isFinite(entity.y));
            assert.equal(entity.blocked, false, 'Player entered solid Garden geometry');
          }
        }
        const beforeOrbit = (await state()).world.eventCursor;
        await post('fixture?name=orbit');
        await stop(o);
        await o.page.mouse.down({ button:'left' });
        const petalContact = await until(state, s => s.world.events.some(e =>
          e.sequence > beforeOrbit && e.type === 'health-change' && e.cause === 'petal-contact'),
        'petal narrow-phase contact');
        await o.page.mouse.up({ button:'left' });
        await capture(o,'W2-03');
        await save('W2-03',{contact, trajectory, petalContact, scene:await liveScene(o)});
      } finally { await o.context.close(); }
    },
    async 'W2-04'() {
      await start('w2-04');
      const o = await enter();
      let navigations = 0;
      o.page.on('framenavigated', f => { if(f === o.page.mainFrame()) ++navigations; });
      try {
        await post('fixture?name=target');
        await stop(o);
        const before = await session(o.group);
        await o.page.mouse.down({button:'left'});
        const killed = await until(state, s => s.world.events.some(e => e.type === 'death' && e.life !== before.life), 'normal combat kill');
        await o.page.mouse.up({button:'left'});
        await capture(o,'W2-04-kill');
        await post('fixture?name=death');
        const dead = await until(() => session(o.group), s => s?.playerPhase === 2, 'normal body contact death');
        await move(o,1120,450,350);
        const afterDead = await session(o.group);
        assert.equal(dead.bodyX,afterDead.bodyX);
        await post('fixture?name=empty');
        const deathScreen = (source) => until(() => liveScene(o), s =>
          s.entities.some(e => e.player && e.health === 0) && !s.entities.some(e => e.mob) &&
          s.now - s.labels['You were destroyed by:'] < 500 && s.now - s.labels.Continue < 500 &&
          Object.entries(s.labels).some(([label, seen]) => source.test(label) && s.now - seen < 500),
        `death screen names ${source}`);
        const rockDeath = await deathScreen(/\bRock\b/);
        await capture(o,'W2-04-dead');
        await o.page.mouse.move(640,450);
        await o.page.waitForTimeout(3100);
        const returnedHome = async (button) => {
          await waitWorld(o.page, w => w.viewFlags === 4 && !w.followedEntity && !w.transform,
            `${button} returned to the original Ready page`);
          await until(() => liveScene(o), s => s.now - s.labels.Ready < 500,
            `Ready label after ${button}`);
          const left = await session(o.group);
          assert.equal(left.playing, false);
          assert.equal(left.life, 0);
          return left;
        };
        // The frozen Continue hit target is at (640,525) in the 1280x900 canvas.
        await o.page.mouse.click(640,525,{delay:80});
        const left = await returnedHome('Continue');
        await capture(o,'W2-04-home');
        await ready(o, before.entityHandle + 32768);
        const reentered = await session(o.group);
        assert.ok(reentered.life && reentered.life !== before.life, 'Ready did not create a fresh life');
        await waitVisibleWorld(o.page);
        await post('kill');
        const unknownDeath = await deathScreen(/^A mysterious entity$/i);
        // The first kill adds the Gallery button and moves Abandon one slot right.
        await o.page.mouse.move(394,27);
        await until(() => liveScene(o), s => s.now - s.labels['Abandon game'] < 500,
          'Abandon toolbar while dead after unlocking the Gallery');
        await o.page.mouse.click(394,27,{delay:80});
        const abandoned = await returnedHome('Abandon');
        assert.equal(navigations,0,'Leaving a run reloaded the document');
        const decoded = await decodeObservedFrames(o.page);
        await save('W2-04',{before,killed,dead,afterDead,rockDeath,left,reentered,unknownDeath,abandoned,navigations,decoded,native:await state()});
      } finally { await o.context.close(); }
    },
    async 'W2-05'() {
      const database=path.join(temporary,'w2-05.sqlite');
      await start('w2-05',{database});
      const a=await enter(), b=await enter(), c=await enter();
      let restored;
      try {
        await post('fixture?name=drop');
        await stop(a); await stop(b); await stop(c);
        await until(()=>readCombatScene(a.page),s=>s.entities.some(e=>e.drop?.renderer),'visible original drop');
        await capture(a,'W2-05-drop');
        // Three isolated original clients all approach the same public drop.
        // Some background headless documents drop their first pointer events;
        // give each client several real attempts and stop once one durable
        // transaction commits. The simultaneous-contention ordering itself is
        // asserted by the native two-player race test.
        for (const o of [a,b,c]) {
          await o.page.bringToFront();
          for (let attempt=0; attempt<5 && (await state()).world.committedPickups===0; ++attempt) {
            await move(o,1120,450,700);
            await stop(o);
          }
          if ((await state()).world.committedPickups===1) break;
        }
        const committed=await until(state,s=>s.world.committedPickups===1,'single race transaction');
        const count=s=>s.inventory[11];
        const [sceneA,sceneB,sceneC]=await until(
          ()=>Promise.all([a,b,c].map(o=>readCombatScene(o.page))),
          scenes=>scenes.reduce((sum,s)=>sum+count(s),0)===1&&
            scenes.every(s=>!s.entities.some(e=>e.drop)),
          'committed inventory and completed pickup animation');
        assert.equal(count(sceneA)+count(sceneB)+count(sceneC),1);
        assert.equal(sceneA.entities.filter(e=>e.drop).length,0);
        await move(a,160,450,350);await move(a,1120,450,350);await stop(a);
        assert.equal((await state()).world.committedPickups,1);
        const winner=count(sceneA)?a:count(sceneB)?b:c;
        const storage=await winner.context.storageState();
        const beforeDisconnect=(await session(winner.group)).confirmedTick;
        await post('disconnect');
        await until(()=>session(winner.group),s=>s?.confirmedTick>beforeDisconnect+2,'pickup connection recovery',20000);
        await until(()=>readCombatScene(winner.page),s=>s.inventory[11]===1&&s.now-s.lastDraw<500,'reconnected inventory');
        for(const [o,label] of [[a,'A'],[b,'B'],[c,'C']])await capture(o,`W2-05-${label}`);
        await save('W2-05',{committed,sceneA,sceneB,sceneC,native:await state()});
        const oldOrigin=new URL(host.url).origin;
        await a.context.close();await b.context.close();await c.context.close();
        await host.close();
        await start('w2-05-restart',{database});
        storage.origins=storage.origins.map(origin=>({...origin,origin:origin.origin===oldOrigin?new URL(host.url).origin:origin.origin}));
        restored=await enter(storage);
        await until(()=>readCombatScene(restored.page),s=>s.inventory[11]===1,'restart durable inventory');
        assert.equal((await state()).world.committedPickups,1);
        await capture(restored,'W2-05-restart');
      } finally { for(const o of [a,b,c,restored])if(o)await o.context.close(); }
    },
    async 'W2-06'() {
      await start('w2-06');
      const reconnect=await runReconnectCase({browser,host,output:path.join(output,'W2-06-physical')});
      const physical=reconnect.after;
      const live=sessions(physical).filter(s=>s.playing&&s.life);
      assert.ok(live.length>=1,'reconnected original session is not live');
      assert.equal(physical.world.entities.filter(e=>e.kind==='player'&&e.life===live[0].life).length,1,
        'reconnected identity owns more than one authoritative body');
      assert.equal(new Set(live.map(s=>s.group)).size,1,
        'reconnected identity spans more than one logical controller group');
      // A separate fresh world proves duplicate local identity: a second
      // original document with the persisted token must reattach the same live
      // body while the older logical group loses controller authority.
      await host.close();
      await start('w2-06-identity');
      const a=await enter();
      let b;
      try {
        await post('fixture?name=empty');
        await stop(a);
        const before=await session(a.group);
        const storage=await a.context.storageState();
        b=await enter(storage);
        const fresh=await session(b.group);
        assert.notEqual(fresh.group,before.group,'duplicate identity reused the old logical group');
        assert.equal(fresh.life,before.life,'duplicate identity changed the retained LifeId');
        assert.deepEqual({slot:fresh.bodySlot,generation:fresh.bodyGeneration},
          {slot:before.bodySlot,generation:before.bodyGeneration},
          'duplicate identity replaced the authoritative body');
        const native=await state();
        assert.equal(native.world.entities.filter(e=>e.kind==='player'&&e.life===before.life).length,1,
          'duplicate identity produced two live bodies');
        assert.ok(!sessions(native).some(s=>s.group===before.group),
          'old document retained controller state');
        assert.ok(sessions(native).some(s=>s.group===fresh.group&&s.currentController),
          'replacement document did not own controller state');
        await capture(b,'W2-06-replaced');
        await save('W2-06',{reconnect,physical,before,fresh,native,scene:await liveScene(b)});
      } finally {
        await a.context.close();
        if(b)await b.context.close();
      }
    },
    async 'W2-07'() {
      await start('w2-07', { transport: {} });
      const o = await enter();
      let navigations=0;
      o.page.on('framenavigated', f=>{if(f===o.page.mainFrame())++navigations;});
      try {
        await post('fixture?name=empty');
        const before=await stop(o);
        host.transport.set({latencyMs:60,jitterMs:35,bytesPerSecond:24000,fragmentBytes:512,maxQueuedBytes:262144});
        const delayed=await move(o,1120,450,1300);
        assert.ok(delayed.bodyX>before.bodyX+5,'Delayed input stopped authoritative movement');
        await stop(o);
        host.transport.reset('forced-loss');
        const recovered=await until(()=>session(o.group),s=>s?.confirmedTick>delayed.confirmedTick&&s.tick>delayed.tick+3,'TCP loss recovery',20000);
        assert.equal(recovered.life,before.life);
        host.transport.set({latencyMs:200,bytesPerSecond:1000,fragmentBytes:128,maxQueuedBytes:1024});
        await o.page.waitForTimeout(1300);
        host.transport.set({latencyMs:0,jitterMs:0,bytesPerSecond:0,fragmentBytes:65536,maxQueuedBytes:262144});
        const slow=host.transport.snapshot();
        assert.ok(slow.serverToClient.peakQueuedBytes<=262144);
        await until(()=>session(o.group),s=>s?.confirmedTick>recovered.confirmedTick,'slow transport recovery',20000);
        const beforeFlood=(await state()).transport.queueOverflows;
        await post('saturate');
        const bounded=await until(state,s=>s.transport.queueOverflows>beforeFlood,'native output queue bound');
        assert.ok(bounded.transport.maximumQueuedFrames<=128);
        assert.ok(bounded.transport.maximumQueuedBytes<=4*1024*1024);
        await until(()=>session(o.group),s=>s?.confirmedTick>recovered.confirmedTick,'recovery after saturation',20000);
        await waitVisibleWorld(o.page);
        const decoded=await decodeObservedFrames(o.page);
        const ticks=decoded.filter(f=>f.direction==='server-to-client'&&f.opcode===1).map(f=>{
          const b=Buffer.from(f.logicalHex,'hex');let cursor=1;
          const read=()=>{let value=0,shift=0;while(true){const x=b[cursor++];value+=(x&127)*2**shift;if(!(x&128))return value;shift+=7;}};
          read();return read();
        });
        for(let i=1;i<ticks.length;++i)assert.ok(ticks[i]>=ticks[i-1],'network recovery rolled back projection tick');
        assert.equal(navigations,0);
        await capture(o,'W2-07');
        await save('W2-07',{before,delayed,recovered,slow,transport:host.transport.snapshot(),bounded,ticks,navigations,native:await state()});
      } finally {await o.context.close();}
    },
    async 'W2-08'() {
      await start('w2-08');
      const o=await enter();
      try {
        const scenarios=[];
        for(const manual of [false,true]) {
          await post(`clock?mode=${manual?'manual':'realtime'}`);
          await post('fixture?name=target');
          if(manual)await post('clock?mode=step&steps=2');
          await stop(o);
          const begin=(await state()).world.eventCursor;
          await o.page.mouse.down({button:'left'});
          if(manual) {
            await o.page.waitForTimeout(250);
            await post('clock?mode=step&steps=60');
          }
          const result=await until(state,s=>s.world.events.some(e=>e.sequence>begin&&e.type==='death'),'clock scenario combat');
          await o.page.mouse.up({button:'left'});
          const death=result.world.events.find(e=>e.sequence>begin&&e.type==='death');
          assert.ok(death.attackerLife&&death.attackerSlot);
          scenarios.push({manual,death,entities:result.world.entities,scene:await liveScene(o)});
          await capture(o,`W2-08-${manual?'manual':'realtime'}`);
        }
        for(const scenario of scenarios)assert.ok(/petal|projectile/.test(scenario.death.cause),'clock scenario bypassed normal combat');
        await save('W2-08',{scenarios,native:await state()});
      } finally {await o.context.close();}
      await host.close();
      await start('w2-08-production',{nativeBinary:path.join(path.dirname(devBinary),'world_host')});
      const p=await observedPage(browser,host.url);
      try {
        await guest(p);await ready(p);await p.page.mouse.move(640,450);
        await waitVisibleWorld(p.page);
        const before=await readWorld(p.page);
        await p.page.mouse.move(1120,450);await p.page.waitForTimeout(700);
        const after=await readWorld(p.page);
        assert.ok(after.x>before.x+5&&after.latestTick>before.latestTick);
        for(const route of ['state','fixture','clock?mode=manual','kill','respawn','disconnect']) {
          const response=await fetch(host.url+`world/test/${route}`,{method:route==='state'?'GET':'POST'});
          assert.equal(response.status,404,`production exposed ${route}`);
        }
        await capture(p,'W2-08-production');
        await save('W2-08-production',{before,after,nativeLog:host.nativeLog});
      } finally {await p.context.close();}
    },
  };
}
