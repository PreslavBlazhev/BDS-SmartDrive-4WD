// BDS SmartDrive 4WD — UI на симулатора: виртуален "телефон" (клиент) + виртуален ESP32 + 2D свят.
(function () {
  'use strict';
  const C = window.BDS_CODEC, P = C.P, V = window.BDS_VIRTUAL;
  const stateName = Object.fromEntries(Object.entries(P.states).map(([k, v]) => [v, k]));
  const errName = Object.fromEntries(Object.entries(P.errors).map(([k, v]) => [v, k]));
  const evName = Object.fromEntries(Object.entries(P.safetyEvents).map(([k, v]) => [v, k]));
  const ssName = Object.fromEntries(Object.entries(P.sensorStatus).map(([k, v]) => [v, k]));
  const $ = (id) => document.getElementById(id);

  // ------------------------------------------------------------- виртуален ESP32
  const storageKey = 'bds-sim-nvs';
  const storage = {
    get: () => { try { return JSON.parse(localStorage.getItem(storageKey)); } catch (e) { return null; } },
    set: (v) => { try { localStorage.setItem(storageKey, JSON.stringify(v)); } catch (e) { /* file:// */ } },
  };
  let now = performance.now();
  const dev = new V.VirtualSmartDrive({ send: onDeviceFrame, storage, now });

  // ------------------------------------------------------------- клиент (като Android приложението)
  const client = {
    connected: false, seq: 1, telem: {}, sensors: {}, diag: {}, info: null, lastTelemetry: 0,
    hold: { L: 0, R: 0 }, dpad: { up: false, down: false, left: false, right: false },
    radar: new Map(), config: {}, imuM: {}, imuA: {}, power: {}, dtcs: new Map(), freezes: new Map(), selDtc: null,
  };
  const nextSeq = () => { const s = client.seq; client.seq = (client.seq + 1) & 0xffff; return s; };

  function sendCmd(channel, name, fields) {
    if (!client.connected) return;
    const bytes = C.encode(name, nextSeq(), fields);
    if (name !== 'DRIVE' && name !== 'HEARTBEAT') log('tx', `→ ${name} ${fields ? JSON.stringify(fields) : ''}`);
    dev.receive(channel, bytes);
  }
  const sys = (name, fields) => sendCmd('SYSTEM', name, fields);

  function connect() {
    client.connected = true; client.seq = 1; client.radar.clear();
    dev.clientConnected();
    sys('HELLO', { clientKind: P.clientKinds.SIMULATOR_UI });
    sys('GET_CONFIGURATION', { param: P.specialValues.PARAM_ALL });
    log('evt', 'BLE връзка (виртуална) установена');
  }
  function disconnect() {
    releaseAll();
    client.connected = false;
    dev.clientDisconnected();
    log('evt', 'BLE връзката е прекъсната');
  }

  function onDeviceFrame(channel, bytes) {
    const d = C.decode(bytes, 'dev->app');
    if (!d.ok) { log('err', `невалиден кадър от устройството: ${errName[d.error]}`); return; }
    const f = d.fields;
    switch (d.name) {
      case 'TELEMETRY_STATE': client.telem = f; client.lastTelemetry = performance.now(); break;
      case 'TELEMETRY_SENSORS': client.sensors = f; break;
      case 'DIAGNOSTICS': client.diag = f; break;
      case 'DEVICE_INFO': client.info = f; log('rx', `← DEVICE_INFO fw ${f.fwMajor}.${f.fwMinor}.${f.fwPatch} proto v${f.protocolVersion}`); break;
      case 'CONFIG_VALUE': client.config[f.param] = f.value; syncSettingsUi(); break;
      case 'RADAR_POINT': client.radar.set(f.angle, f); break;
      case 'IMU_MOTION': client.imuM = f; break;
      case 'IMU_ATTITUDE': client.imuA = f; break;
      case 'TELEMETRY_POWER': client.power = f; break;
      case 'DTC_ENTRY': client.dtcs.set(f.dtc, f); break;
      case 'FREEZE_FRAME': client.freezes.set(f.dtc, f); break;
      case 'ACK': log('rx', `← ACK ${C.BY_TYPE[f.refType] ? C.BY_TYPE[f.refType].name : f.refType} #${f.refSeq}`); break;
      case 'ERROR': log('err', `← ERROR ${errName[f.code]} за ${C.BY_TYPE[f.refType] ? C.BY_TYPE[f.refType].name : f.refType} #${f.refSeq}`); break;
      case 'SAFETY_EVENT': log('evt', `← EVENT ${evName[f.event]} (state ${stateName[f.state]})`); break;
    }
  }

  // ------------------------------------------------------------- вход
  function commands() {
    const sp = +$('speed').value;
    let L = client.hold.L * sp, R = client.hold.R * sp;
    const d = client.dpad;
    if (d.up || d.down || d.left || d.right) {
      if (d.up) { L = sp; R = sp; } else if (d.down) { L = -sp; R = -sp; }
      if (d.left) { if (d.up || d.down) L = 0; else { L = -sp; R = sp; } }
      if (d.right) { if (d.up || d.down) R = 0; else { L = sp; R = -sp; } }
    }
    return { left: Math.round(L), right: Math.round(R) };
  }
  function releaseAll() {
    client.hold.L = client.hold.R = 0;
    Object.keys(client.dpad).forEach((k) => (client.dpad[k] = false));
    document.querySelectorAll('.hold.active').forEach((b) => b.classList.remove('active'));
  }

  // Multi-touch: всеки бутон следи собствения си pointer (pointer capture).
  document.querySelectorAll('.hold').forEach((btn) => {
    const side = btn.dataset.side, dir = +btn.dataset.dir;
    const press = (e) => { e.preventDefault(); btn.setPointerCapture(e.pointerId); btn.classList.add('active'); client.hold[side] = dir; };
    const release = () => { btn.classList.remove('active'); if (client.hold[side] === dir) client.hold[side] = 0; };
    btn.addEventListener('pointerdown', press);
    btn.addEventListener('pointerup', release);
    btn.addEventListener('pointercancel', release);   // отменен pointer -> 0
    btn.addEventListener('lostpointercapture', release);
  });
  const keyMap = { KeyW: ['L', 1], KeyS: ['L', -1], KeyI: ['R', 1], KeyK: ['R', -1] };
  const dpadMap = { ArrowUp: 'up', ArrowDown: 'down', ArrowLeft: 'left', ArrowRight: 'right' };
  window.addEventListener('keydown', (e) => {
    if (e.target.tagName === 'INPUT' && e.target.type !== 'checkbox') return;
    if (e.code === 'Space') { e.preventDefault(); estop(); return; }
    if (e.code === 'KeyR') { dev.world.reset(); return; }
    if (keyMap[e.code]) { const [s, d] = keyMap[e.code]; client.hold[s] = d; }
    if (dpadMap[e.code]) { e.preventDefault(); client.dpad[dpadMap[e.code]] = true; }
  });
  window.addEventListener('keyup', (e) => {
    if (keyMap[e.code]) { const [s, d] = keyMap[e.code]; if (client.hold[s] === d) client.hold[s] = 0; }
    if (dpadMap[e.code]) client.dpad[dpadMap[e.code]] = false;
  });
  // Загуба на фокус / скрит таб -> освобождаване и STOP (като приложението при background).
  const onHide = () => { if (client.hold.L || client.hold.R) log('evt', 'фокусът е изгубен -> STOP'); releaseAll(); if (client.connected) sendCmd('DRIVE', 'STOP'); };
  window.addEventListener('blur', onHide);
  document.addEventListener('visibilitychange', () => { if (document.hidden) onHide(); });

  function estop() { if (client.connected) { sendCmd('DRIVE', 'EMERGENCY_STOP'); releaseAll(); } }

  $('btnConnect').onclick = () => (client.connected ? disconnect() : connect());
  $('btnArm').onclick = () => sys('ARM');
  $('btnDisarm').onclick = () => sys('DISARM');
  $('btnStop').onclick = () => sendCmd('DRIVE', 'STOP');
  $('btnClear').onclick = () => sys('CLEAR_FAULT');
  $('btnEstop').onclick = estop;
  $('btnReboot').onclick = () => { const was = client.connected; if (was) disconnect(); dev.boot(performance.now()); log('evt', 'ESP32 рестартиран (виртуално)'); if (was) setTimeout(connect, 600); };
  $('btnBadFrame').onclick = () => { if (!client.connected) return; const b = C.encode('DRIVE', nextSeq(), { left: 50, right: 50 }); b[b.length - 1] ^= 0xff; log('tx', '→ DRIVE с повреден CRC'); dev.receive('DRIVE', b); };
  $('btnScan').onclick = () => { client.radar.clear(); sys('SENSOR_SCAN', { action: P.scanActions.START }); };
  $('btnScanStop').onclick = () => sys('SENSOR_SCAN', { action: P.scanActions.STOP });
  $('btnCenter').onclick = () => sys('SENSOR_SCAN', { action: P.scanActions.CENTER });
  $('btnClearLog').onclick = () => ($('log').innerHTML = '');
  $('speed').oninput = () => ($('speedVal').textContent = $('speed').value + '%');
  $('maxSpeed').onchange = () => sys('SET_CONFIGURATION', { param: 1, value: +$('maxSpeed').value });
  $('maxSpeed').oninput = () => ($('maxVal').textContent = $('maxSpeed').value + '%');
  $('cObstacle').onchange = () => sys('SET_CONFIGURATION', { param: 8, value: $('cObstacle').checked ? 1 : 0 });
  $('fLink').onchange = () => (dev.faults.linkDown = $('fLink').checked);
  $('fSensor').onchange = () => (dev.faults.sensorFailure = $('fSensor').checked);
  $('fNoise').onchange = () => (dev.faults.noiseSpikes = $('fNoise').checked);
  $('fMotor').onchange = () => (dev.faults.motorFault = $('fMotor').checked);
  $('fImu').onchange = () => (dev.faults.imuFailure = $('fImu').checked);
  $('fOverload').onchange = () => (dev.faults.overload = $('fOverload').checked);
  $('fLowV').onchange = () => { dev.faults.lowVoltage = $('fLowV').checked; if (!dev.faults.lowVoltage) dev.world.batteryV = 6.0; };
  $('fStall').onchange = () => (dev.faults.stalledMotor = +$('fStall').value);
  $('fRoll').oninput = () => { dev.faults.tiltRoll = +$('fRoll').value; $('rollVal').textContent = $('fRoll').value + '°'; };
  $('fPitch').oninput = () => { dev.faults.tiltPitch = +$('fPitch').value; $('pitchVal').textContent = $('fPitch').value + '°'; };
  $('fRollover').onchange = () => (dev.faults.rollover = $('fRollover').checked);
  $('btnImpact').onclick = () => (dev.faults.impact = true);
  $('cImu').onchange = () => sys('SET_CONFIGURATION', { param: 21, value: $('cImu').checked ? 1 : 0 });
  $('cCurrent').onchange = () => sys('SET_CONFIGURATION', { param: 27, value: $('cCurrent').checked ? 1 : 0 });
  $('btnReadDtc').onclick = () => { client.dtcs.clear(); client.freezes.clear(); sys('GET_DTC'); };
  $('btnClearDtc').onclick = () => { sys('CLEAR_DTC'); setTimeout(() => { client.dtcs.clear(); client.freezes.clear(); sys('GET_DTC'); }, 50); };
  $('dtcList').addEventListener('click', (e) => { const li = e.target.closest('li'); if (li) client.selDtc = +li.dataset.id; });
  function syncSettingsUi() {
    if (client.config[1] !== undefined) { $('maxSpeed').value = client.config[1]; $('maxVal').textContent = client.config[1] + '%'; }
    if (client.config[8] !== undefined) $('cObstacle').checked = !!client.config[8];
    if (client.config[21] !== undefined) $('cImu').checked = !!client.config[21];
    if (client.config[27] !== undefined) $('cCurrent').checked = !!client.config[27];
  }

  // Клик в света: добавяне/махане на препятствие
  const cv = $('world'), ctx = cv.getContext('2d');
  const scale = () => cv.width / dev.world.w;
  cv.addEventListener('click', (e) => {
    const r = cv.getBoundingClientRect(), k = cv.width / r.width;
    const x = (e.clientX - r.left) * k / scale(), y = (e.clientY - r.top) * k / scale();
    const w = dev.world, hit = w.obstacles.findIndex((o) => x > o.x && x < o.x + o.w && y > o.y && y < o.y + o.h);
    if (hit >= 0) w.obstacles.splice(hit, 1); else w.obstacles.push({ x: x - 0.12, y: y - 0.12, w: 0.24, h: 0.24 });
  });

  // ------------------------------------------------------------- цикли
  let lastDrive = 0, lastHb = 0;
  // Физиката, фърмуерът и DRIVE цикълът вървят на собствен таймер (10 ms), независимо от рисуването.
  function simStep() {
    const t = performance.now();
    while (now + 10 <= t) { now += 10; dev.tick(now); }
    if (client.connected) {
      const armed = [P.states.ARMED, P.states.DRIVING, P.states.STOPPED].includes(client.telem.state);
      if (armed && !$('fFreeze').checked && t - lastDrive >= P.timing.driveIntervalMs) {
        lastDrive = t; sendCmd('DRIVE', 'DRIVE', Object.assign(commands(), { flags: 0 }));
      }
      if (t - lastHb >= P.timing.heartbeatIntervalMs) { lastHb = t; sendCmd('DRIVE', 'HEARTBEAT'); }
    }
  }
  setInterval(simStep, 10);
  function loop(t) {
    render(t);
    requestAnimationFrame(loop);
  }

  // ------------------------------------------------------------- рисуване
  function render(t) {
    const w = dev.world, k = scale();
    ctx.clearRect(0, 0, cv.width, cv.height);
    ctx.strokeStyle = '#13213a'; ctx.lineWidth = 1;
    for (let gx = 0; gx <= w.w; gx += 0.25) { ctx.beginPath(); ctx.moveTo(gx * k, 0); ctx.lineTo(gx * k, cv.height); ctx.stroke(); }
    for (let gy = 0; gy <= w.h; gy += 0.25) { ctx.beginPath(); ctx.moveTo(0, gy * k); ctx.lineTo(cv.width, gy * k); ctx.stroke(); }
    ctx.fillStyle = '#93a3b8'; ctx.font = '12px Segoe UI'; ctx.fillText('мрежа 25 cm', 8, cv.height - 8);
    ctx.fillStyle = '#64748b'; w.obstacles.forEach((o) => ctx.fillRect(o.x * k, o.y * k, o.w * k, o.h * k));
    ctx.strokeStyle = '#1e40af'; ctx.lineWidth = 3; ctx.beginPath();
    w.trail.forEach(([x, y], i) => (i ? ctx.lineTo(x * k, y * k) : ctx.moveTo(x * k, y * k))); ctx.stroke();

    // ултразвуков лъч (по реалния ъгъл на сервото)
    if (dev.features.ultrasonic) {
      const off = (dev.servo.cur - dev.cfg(13)) * Math.PI / 180, a = w.heading - off;
      const cm = dev.usMedian, len = cm > 0 && dev.usStatus() === P.sensorStatus.OK ? cm / 100 : 4;
      const sx = (w.x + Math.cos(w.heading) * 0.09) * k, sy = (w.y + Math.sin(w.heading) * 0.09) * k;
      ctx.fillStyle = 'rgba(34, 211, 238, .14)'; ctx.beginPath(); ctx.moveTo(sx, sy);
      ctx.arc(sx, sy, len * k, a - 0.13, a + 0.13); ctx.closePath(); ctx.fill();
      ctx.strokeStyle = '#22d3ee'; ctx.lineWidth = 1.5; ctx.beginPath(); ctx.moveTo(sx, sy);
      ctx.lineTo(sx + Math.cos(a) * len * k, sy + Math.sin(a) * len * k); ctx.stroke();
    }

    // количка
    ctx.save(); ctx.translate(w.x * k, w.y * k); ctx.rotate(w.heading);
    const L = 0.18 * k, W = 0.13 * k;
    const wheel = (x, y, pct) => { ctx.fillStyle = pct > 1 ? '#22c55e' : pct < -1 ? '#f59e0b' : '#1f2937'; ctx.fillRect(x - 0.03 * k, y - 0.012 * k, 0.06 * k, 0.024 * k); };
    const lp = dev.applied(0), rp = dev.applied(1);
    // в координатите на канваса y е надолу: лявата страна (спрямо посоката) е -y
    wheel(L * 0.32, -W / 2 - 0.01 * k, lp); wheel(-L * 0.32, -W / 2 - 0.01 * k, lp);
    wheel(L * 0.32, W / 2 + 0.01 * k, rp); wheel(-L * 0.32, W / 2 + 0.01 * k, rp);
    ctx.fillStyle = w.collided ? '#ef4444' : '#2563eb'; ctx.strokeStyle = '#bfdbfe'; ctx.lineWidth = 2;
    ctx.beginPath(); ctx.roundRect(-L / 2, -W / 2, L, W, 6); ctx.fill(); ctx.stroke();
    ctx.fillStyle = '#fff'; ctx.beginPath(); ctx.moveTo(L / 2 - 4, 0); ctx.lineTo(L / 2 - 16, -7); ctx.lineTo(L / 2 - 16, 7); ctx.fill();
    ctx.restore();

    // телеметрия
    const tm = client.telem, sn = client.sensors, dg = client.diag;
    const stale = client.connected && performance.now() - client.lastTelemetry > P.timing.telemetryStaleMs;
    const chip = $('stateChip');
    chip.textContent = client.connected ? (stateName[tm.state] || '—') : 'НЯМА ВРЪЗКА';
    chip.className = 'chip ' + ({ 6: 'bad', 7: 'bad', 4: 'ok', 3: 'ok', 5: 'warn' }[tm.state] || '');
    const sc = $('staleChip');
    sc.textContent = !client.connected ? '—' : stale ? 'ОСТАРЯЛА' : 'АКТУАЛНА';
    sc.className = 'chip ' + (!client.connected ? '' : stale ? 'warn' : 'ok');
    $('linkDot').className = 'dot ' + (client.connected ? (stale ? 'bad' : 'on') : 'off');
    $('linkText').textContent = client.connected ? (stale ? 'Връзка — няма данни' : 'Свързан (виртуално)') : 'Няма връзка';
    $('btnConnect').textContent = client.connected ? 'Прекъсни' : 'Свържи';
    const bar = (id, v) => { const el = $(id); const p = Math.max(-100, Math.min(100, v || 0)); el.style.left = p >= 0 ? '50%' : (50 + p / 2) + '%'; el.style.width = Math.abs(p / 2) + '%'; el.style.background = p >= 0 ? '#22c55e' : '#f59e0b'; };
    bar('barL', tm.leftOut); bar('barR', tm.rightOut);
    const sim = '<span class="sim">SIM</span>';
    const fl = tm.flags || 0, B = P.stateFlagBits;
    const dist = sn.distanceMm === undefined || sn.distanceMm === P.specialValues.DISTANCE_NA ? 'N/A' : (sn.distanceMm / 10).toFixed(1) + ' cm';
    const rows = [
      ['Състояние', (stateName[tm.state] || '—') + (tm.fault ? ' / fault ' + tm.fault : '')],
      ['Команда Л / Д', `${tm.leftCmd ?? '—'} / ${tm.rightCmd ?? '—'} %`],
      ['Изход Л / Д (PWM %)', `${tm.leftOut ?? '—'} / ${tm.rightOut ?? '—'} %`],
      ['MAX_SPEED', (tm.maxSpeed ?? '—') + ' %'],
      ['Разстояние', dist + ' ' + (sn.distanceStatus !== undefined ? `(${ssName[sn.distanceStatus]})` : '') + sim],
      ['Серво', (sn.servoAngle === 255 || sn.servoAngle === undefined ? 'N/A' : sn.servoAngle + '°') + sim],
      ['Ток', (sn.currentMa === undefined || sn.currentMa === P.specialValues.CURRENT_NA ? 'N/A (' + (ssName[sn.currentStatus] || '—') + ')' : sn.currentMa + ' mA') + sim],
      ['Напрежение', (sn.voltageMv === undefined || sn.voltageMv === P.specialValues.VOLTAGE_NA ? 'N/A' : (sn.voltageMv / 1000).toFixed(2) + ' V') + sim],
      ['Защита от препятствия', fl & (1 << B.OBSTACLE_PROTECTION) ? (fl & (1 << B.OBSTACLE_BLOCKING) ? 'БЛОКИРА НАПРЕД' : fl & (1 << B.OBSTACLE_WARNING) ? 'предупреждение' : 'активна') : 'изключена'],
      ['Смяна на посока', fl & (1 << B.DIRECTION_CHANGE) ? 'изчакване' : '—'],
      ['Uptime', (tm.uptimeS ?? '—') + ' s'],
      ['RX ok / отхвърлени', `${dg.rxOk ?? '—'} / ${dg.rxRejected ?? '—'}`],
      ['Watchdog / E-STOP', `${dg.watchdogTrips ?? '—'} / ${dg.estopCount ?? '—'}`],
      ['Последна грешка', errName[dg.lastError] || '—'],
    ];
    $('telemetry').innerHTML = rows.map(([a, b]) => `<dt>${a}</dt><dd>${b}</dd>`).join('');
    renderRadar();
    renderV11();
  }

  const dtcInfo = Object.fromEntries(P.dtcs.map((d) => [d.id, d]));
  const NA16 = P.specialValues.IMU_NA;
  let lastV11 = 0;
  function renderV11() {
    const t = performance.now(); if (t - lastV11 < 150) return; lastV11 = t;
    const a = client.imuA, m = client.imuM, pw = client.power, sim = '<span class="sim">SIM</span>';
    const val = (x, k, u, d = 1) => (x === undefined || x === NA16 ? 'N/A' : (x / k).toFixed(d) + ' ' + u);
    const hw = pw.hwFlags || 0, pf = pw.protectionFlags || 0, HB = P.hwFlagBits, PB = P.protectionFlagBits;
    const dsName = Object.fromEntries(Object.entries(P.driverStatus).map(([k, v]) => [v, k]));
    const rows = [
      ['Accel X / Y / Z', `${val(m.axMg, 1000, 'g', 2)} / ${val(m.ayMg, 1000, 'g', 2)} / ${val(m.azMg, 1000, 'g', 2)}`],
      ['Gyro X / Y / Z', `${val(m.gxDps10, 10, '°/s')} / ${val(m.gyDps10, 10, '°/s')} / ${val(m.gzDps10, 10, '°/s')}`],
      ['Roll / Pitch', `${val(a.roll10, 10, '°')} / ${val(a.pitch10, 10, '°')}`],
      ['Yaw (относителен, дрейфува)', val(a.yaw10, 10, '°')],
      ['Температура MPU6050', val(a.temp10, 10, '°C')],
      ['IMU статус', ssName[a.status] || '—'],
      ['Среден / пиков ток', pw.avgCurrentMa === undefined || pw.avgCurrentMa === P.specialValues.CURRENT_NA ? 'N/A' : `${pw.avgCurrentMa} / ${pw.peakCurrentMa} mA`],
      ['Моторен драйвер', dsName[pw.driverStatus] || '—'],
      ['Мотори заключени', hw & (1 << HB.MOTORS_LOCKED) ? 'ДА (виртуални)' : 'не'],
      ['Защити', ['OBSTACLE_ACTIVE', 'IMU_PROTECTION_ACTIVE', 'CURRENT_PROTECTION_ACTIVE'].filter((k) => pf & (1 << PB[k])).map((k) => k.split('_')[0]).join(', ') || 'няма активни'],
      ['Предупреждения', ['TILT_WARNING', 'OVERCURRENT_WARNING', 'STALL_SUSPECTED', 'LOW_VOLTAGE'].filter((k) => pf & (1 << PB[k])).join(', ') || '—'],
      ['Брой DTC', pw.dtcCount ?? '—'],
    ];
    $('livedata').innerHTML = rows.map(([k, v]) => `<dt>${k}</dt><dd>${v} ${sim}</dd>`).join('');
    // Индикатор за наклон (изкуствен хоризонт)
    const c = $('attitude'), g = c.getContext('2d'), W = c.width, H = c.height;
    const roll = a.roll10 !== undefined && a.roll10 !== NA16 ? a.roll10 / 10 : 0, pitch = a.pitch10 !== undefined && a.pitch10 !== NA16 ? a.pitch10 / 10 : 0;
    g.clearRect(0, 0, W, H); g.save(); g.translate(W / 2, H / 2); g.rotate(-roll * Math.PI / 180);
    g.fillStyle = '#1e3a8a'; g.fillRect(-W, -H * 2 + pitch * 2, W * 2, H * 2); g.fillStyle = '#5b3a1e'; g.fillRect(-W, pitch * 2, W * 2, H * 2);
    g.strokeStyle = '#fff'; g.beginPath(); g.moveTo(-W, pitch * 2); g.lineTo(W, pitch * 2); g.stroke(); g.restore();
    g.strokeStyle = '#f59e0b'; g.lineWidth = 3; g.beginPath(); g.moveTo(W / 2 - 50, H / 2); g.lineTo(W / 2 - 15, H / 2); g.moveTo(W / 2 + 15, H / 2); g.lineTo(W / 2 + 50, H / 2); g.stroke();
    g.fillStyle = '#fff'; g.font = '12px Segoe UI'; g.fillText(`roll ${roll.toFixed(1)}°  pitch ${pitch.toFixed(1)}°  (SIM)`, 8, 16);
    // 4 мотора
    const names = ['M1 преден ляв', 'M2 преден десен', 'M3 заден ляв', 'M4 заден десен'];
    $('motorGrid').innerHTML = [0, 1, 2, 3].map((i) => {
      const pct = Math.round(dev.applied(i % 2)), ma = Math.round(dev.motorsI[i]);
      const st = dev.faults.stalledMotor === i + 1;
      const w = Math.min(100, Math.abs(pct)) / 2, left = pct >= 0 ? 50 : 50 - w;
      return `<div class="motor ${st ? 'stall' : ''}"><b>${names[i]}</b><div class="bar"><div style="left:${left}%;width:${w}%;background:${pct >= 0 ? '#22c55e' : '#f59e0b'}"></div></div>PWM ${pct}% · ${ma} mA ${st ? '<span class="sim">БЛОКИРАЛ</span>' : ''} <span class="sim">SIM</span></div>`;
    }).join('');
    // DTC
    const B = P.dtcStatusBits;
    $('dtcList').innerHTML = [...client.dtcs.values()].sort((x, y) => x.dtc - y.dtc).map((d) => {
      const info = dtcInfo[d.dtc] || { code: '#' + d.dtc, description: '' };
      const act = d.status & (1 << B.ACTIVE);
      return `<li data-id="${d.dtc}" class="${act ? 'active' : ''}"><span class="code">${info.code}</span>${info.description} · ×${d.count} · ${act ? 'АКТИВЕН' : 'запаметен'}</li>`;
    }).join('') || '<li>Няма записани кодове (натиснете „Прочети“).</li>';
    const ff = client.freezes.get(client.selDtc);
    if (ff) {
      const info = dtcInfo[ff.dtc] || { code: ff.dtc };
      $('freeze').textContent = `Freeze Frame ${info.code}\nвреме: ${ff.uptimeS} s · състояние: ${stateName[ff.state]}\nизход Л/Д: ${ff.leftOut}/${ff.rightOut} %\nразстояние: ${ff.distanceCm === 65535 ? 'N/A' : ff.distanceCm + ' cm'}\nток: ${ff.currentMa === P.specialValues.CURRENT_NA ? 'N/A' : ff.currentMa + ' mA'}\nroll/pitch: ${ff.rollDeg === 127 ? 'N/A' : ff.rollDeg + '° / ' + ff.pitchDeg + '°'}\n(СИМУЛИРАНИ ДАННИ)`;
    }
  }

  const rc = $('radar'), rctx = rc.getContext('2d');
  function renderRadar() {
    const cx = rc.width / 2, cy = rc.height - 10, R = rc.height - 20, maxCm = 200;
    rctx.clearRect(0, 0, rc.width, rc.height);
    rctx.strokeStyle = '#1e3a5f'; rctx.fillStyle = '#93a3b8'; rctx.font = '10px Segoe UI';
    [50, 100, 150, 200].forEach((cm) => { rctx.beginPath(); rctx.arc(cx, cy, R * cm / maxCm, Math.PI, 2 * Math.PI); rctx.stroke(); rctx.fillText(cm + ' cm', cx + 3, cy - R * cm / maxCm + 11); });
    const center = dev.cfg(13);
    // ъгъл над центъра = сервото е завъртяно наляво. Напред = нагоре.
    const xy = (angle, r) => { const th = (angle - center) * Math.PI / 180; return [cx - Math.sin(th) * r, cy - Math.cos(th) * r]; };
    rctx.fillStyle = '#22d3ee';
    for (const p of client.radar.values()) {
      if (p.distanceMm === P.specialValues.DISTANCE_NA) continue;
      const [x, y] = xy(p.angle, R * Math.min(p.distanceMm / 10, maxCm) / maxCm);
      rctx.beginPath(); rctx.arc(x, y, 4, 0, 7); rctx.fill();
    }
    if (client.sensors.servoAngle !== undefined && client.sensors.servoAngle !== 255) {
      const [x, y] = xy(client.sensors.servoAngle, R);
      rctx.strokeStyle = '#60a5fa'; rctx.beginPath(); rctx.moveTo(cx, cy); rctx.lineTo(x, y); rctx.stroke();
    }
  }

  function log(cls, text) {
    const li = document.createElement('li');
    li.className = cls;
    li.textContent = `${(performance.now() / 1000).toFixed(2).padStart(8)}  ${text}`;
    const ol = $('log');
    ol.prepend(li);
    while (ol.children.length > 300) ol.lastChild.remove();
  }

  // ?autodemo — автоматична демонстрация (свързване, ARM, напред, завъртане, аварийно спиране).
  if (/[?&]autodemo/.test(location.search)) {
    const at = (ms, fn) => setTimeout(fn, ms);
    at(300, connect);
    at(900, () => sys('ARM'));
    at(1300, () => { client.hold.L = 1; client.hold.R = 1; });
    at(3300, () => { client.hold.L = -1; client.hold.R = 1; });
    at(4300, () => { client.hold.L = 1; client.hold.R = 1; });
    at(5600, estop);
  }

  log('evt', 'Симулаторът е готов. Натиснете „Свържи“, после ARM и задръжте бутоните (W/S/I/K или стрелките).');
  requestAnimationFrame(loop);
})();
