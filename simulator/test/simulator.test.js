// node --test simulator/test  — тестове на JS кодека и виртуалния ESP32 срещу общите вектори.
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const C = require('../js/codec.js');
const { VirtualSmartDrive } = require('../js/virtual-device.js');

const P = C.P;
const vectors = JSON.parse(fs.readFileSync(path.join(__dirname, '..', '..', 'protocol', 'test-vectors.json'), 'utf8'));

test('CRC-8 check value', () => {
  assert.equal(C.crc8(C.fromHex(vectors.crcCheck.input)), vectors.crcCheck.crc);
});

test('T34 valid vectors: encode == hex, decode == fields', () => {
  for (const v of vectors.valid) {
    assert.equal(C.toHex(C.encode(v.message, v.seq, v.fields)), v.hex, v.description);
    const d = C.decode(C.fromHex(v.hex));
    assert.ok(d.ok, v.description);
    assert.equal(d.name, v.message);
    assert.equal(d.seq, v.seq);
    assert.deepEqual(d.fields, v.fields, v.description);
  }
});

test('T17/T18 invalid vectors rejected with expected error', () => {
  for (const v of vectors.invalid) {
    const d = C.decode(C.fromHex(v.hex), 'app->dev');
    assert.equal(d.ok, false, v.description);
    assert.equal(d.error, v.expectedError, v.description);
  }
});

test('T35 sequence rollover vectors', () => {
  for (const v of vectors.sequence) assert.equal(C.seqIsNewer(v.last, v.incoming), v.isNewer);
});

// ---------------------------------------------------------------- виртуално устройство
function rig() {
  const frames = [];
  let t = 1000;
  const dev = new VirtualSmartDrive({ send: (ch, b) => frames.push(C.decode(b)), now: t });
  let seq = 1;
  const r = {
    dev, frames,
    get now() { return t; },
    send(ch, name, f) { dev.receive(ch, C.encode(name, seq++ & 0xffff, f)); },
    advance(ms) { for (let i = 0; i < ms; i += 10) { t += 10; dev.tick(t); } },
    driveFor(l, rr, ms) { for (let i = 0; i < ms; i += 50) { r.send('DRIVE', 'DRIVE', { left: l, right: rr }); r.advance(50); } },
    lastError() { const e = frames.filter((f) => f.name === 'ERROR').pop(); return e ? e.fields.code : -1; },
    connectArm() { dev.clientConnected(); r.send('SYSTEM', 'HELLO', { clientKind: 2 }); r.send('SYSTEM', 'SET_CONFIGURATION', { param: 1, value: 100 }); r.send('SYSTEM', 'ARM'); },
  };
  return r;
}

test('boot is DISARMED, DRIVE without ARM rejected', () => {
  const r = rig();
  assert.equal(r.dev.state, P.states.DISARMED);
  r.dev.clientConnected();
  r.send('SYSTEM', 'HELLO', { clientKind: 2 });
  r.send('DRIVE', 'DRIVE', { left: 100, right: 100 });
  assert.equal(r.lastError(), P.errors.NOT_ARMED);
});

test('left rotation turns the car counter-clockwise on screen (heading decreases)', () => {
  const r = rig();
  r.connectArm();
  const h0 = r.dev.world.heading;
  r.driveFor(-100, 100, 600);
  assert.ok(r.dev.world.heading < h0 - 0.3);
});

test('T19 watchdog stops within 350 ms + loop period', () => {
  const r = rig();
  r.connectArm();
  r.driveFor(100, 100, 1000);
  const last = r.now - 50;
  let stopped = 0;
  for (let i = 0; i < 100 && !stopped; i++) { r.advance(10); if (r.dev.out[0] === 0 && !r.dev.enabled) stopped = r.now; }
  assert.ok(stopped && stopped - last <= 360, `stopped after ${stopped - last} ms`);
  assert.equal(r.dev.state, P.states.CONNECTED);
});

test('T21/T22 emergency stop is immediate and latched', () => {
  const r = rig();
  r.connectArm();
  r.driveFor(100, 100, 1000);
  r.send('DRIVE', 'EMERGENCY_STOP');
  assert.equal(r.dev.out[0], 0);
  assert.equal(r.dev.state, P.states.EMERGENCY_STOP);
  r.send('SYSTEM', 'ARM');
  assert.equal(r.lastError(), P.errors.ESTOP_LATCHED);
  r.send('SYSTEM', 'CLEAR_FAULT');
  assert.equal(r.dev.state, P.states.CONNECTED);
});

test('T20/T23 disconnect stops; reconnect does not resume', () => {
  const r = rig();
  r.connectArm();
  r.driveFor(100, 100, 800);
  r.dev.clientDisconnected();
  assert.equal(r.dev.out[0], 0);
  r.dev.clientConnected();
  r.send('SYSTEM', 'HELLO', { clientKind: 2 });
  r.advance(300);
  assert.equal(r.dev.state, P.states.CONNECTED);
  assert.equal(r.dev.out[0], 0);
});

test('simulated link loss -> watchdog', () => {
  const r = rig();
  r.connectArm();
  r.driveFor(100, 100, 500);
  r.dev.faults.linkDown = true;
  r.driveFor(100, 100, 600);  // кадрите не пристигат
  assert.equal(r.dev.out[0], 0);
  assert.ok(r.dev.diag.watchdogTrips >= 1);
});

test('T29 obstacle protection blocks forward near a wall', () => {
  const r = rig();
  r.dev.clientConnected();
  r.send('SYSTEM', 'HELLO', { clientKind: 2 });
  r.send('SYSTEM', 'SET_CONFIGURATION', { param: 8, value: 1 });
  r.send('SYSTEM', 'ARM');
  r.driveFor(100, 100, 8000);  // кара към препятствието
  const d = r.dev.world.rangeCm(0);
  assert.ok(d > 0 && d < 30, `stopped at ${d} cm`);
  assert.ok(r.dev.obstacleBlocking);
});

test('T37 demo data is flagged as simulated', () => {
  const r = rig();
  r.dev.clientConnected();
  r.send('SYSTEM', 'HELLO', { clientKind: 2 });
  const info = r.frames.find((f) => f.name === 'DEVICE_INFO');
  assert.equal(info.fields.hwProfile, P.hardwareProfiles.SIMULATION);
  assert.ok(info.fields.capabilities & (1 << P.capabilityBits.SIMULATED_DATA));
  const st = r.frames.filter((f) => f.name === 'TELEMETRY_STATE').pop();
  assert.ok(st.fields.flags & (1 << P.stateFlagBits.SIMULATED));
});

test('simulated motor fault -> FAULT, motors off', () => {
  const r = rig();
  r.connectArm();
  r.driveFor(80, 80, 500);
  r.dev.faults.motorFault = true;
  r.advance(20);
  assert.equal(r.dev.state, P.states.FAULT);
  assert.equal(r.dev.out[0], 0);
});

test('radar scan produces points while stopped', () => {
  const r = rig();
  r.dev.clientConnected();
  r.send('SYSTEM', 'HELLO', { clientKind: 2 });
  r.send('SYSTEM', 'SENSOR_SCAN', { action: 1 });
  r.advance(12000);
  assert.ok(r.frames.filter((f) => f.name === 'RADAR_POINT').length >= 8);
  assert.equal(r.dev.servo.scanning, false);
});

// ---------------------------------------------------------------- v1.1 сценарии
const DTC = Object.fromEntries(P.dtcs.map((d) => [d.code, d.id]));

test('v1.1 tilt beyond threshold -> latched emergency stop + DTC C0301 with freeze frame', () => {
  const r = rig();
  r.connectArm();
  r.driveFor(60, 60, 600);
  r.dev.faults.tiltPitch = 45;
  r.driveFor(60, 60, 1500);
  assert.equal(r.dev.state, P.states.EMERGENCY_STOP);
  assert.ok(r.dev.dtc[DTC.C0301]);
  assert.ok(r.dev.dtc[DTC.C0301].freeze);
  assert.equal(r.dev.out[0], 0);
});

test('v1.1 rollover -> emergency stop; ARM refused while overturned', () => {
  const r = rig();
  r.connectArm();
  r.driveFor(40, 40, 300);
  r.dev.faults.rollover = true;
  r.driveFor(40, 40, 1500);
  assert.equal(r.dev.state, P.states.EMERGENCY_STOP);
  r.send('SYSTEM', 'CLEAR_FAULT');
  r.send('SYSTEM', 'ARM');
  assert.equal(r.lastError(), P.errors.INVALID_STATE);
});

test('v1.1 IMU failure while armed -> disarm + C0300', () => {
  const r = rig();
  r.connectArm();
  r.driveFor(50, 50, 300);
  r.dev.faults.imuFailure = true;
  r.driveFor(50, 50, 100);
  assert.equal(r.dev.state, P.states.CONNECTED);
  assert.ok(r.dev.dtc[DTC.C0300].active);
});

test('v1.1 overload with current protection -> FAULT OVERCURRENT + P0A02', () => {
  const r = rig();
  r.dev.clientConnected();
  r.send('SYSTEM', 'HELLO', { clientKind: 2 });
  r.send('SYSTEM', 'SET_CONFIGURATION', { param: 1, value: 100 });
  r.send('SYSTEM', 'SET_CONFIGURATION', { param: 27, value: 1 });
  r.send('SYSTEM', 'ARM');
  r.dev.faults.overload = true;
  r.driveFor(100, 100, 2000);
  assert.equal(r.dev.state, P.states.FAULT);
  assert.equal(r.dev.fault, P.faults.OVERCURRENT);
  assert.ok(r.dev.dtc[DTC.P0A02]);
});

test('v1.1 stalled motor -> high current on that motor + P0A04 (warning only)', () => {
  const r = rig();
  r.connectArm();
  r.dev.faults.stalledMotor = 3;  // M3 заден ляв
  r.driveFor(100, 100, 2500);
  assert.ok(r.dev.motorsI[2] > 1000);
  assert.ok(r.dev.dtc[DTC.P0A04]);
  assert.equal(r.dev.state, P.states.DRIVING);
});

test('v1.1 low voltage -> P0A05 + LOW_VOLTAGE flag', () => {
  const r = rig();
  r.connectArm();
  r.dev.faults.lowVoltage = true;
  r.driveFor(30, 30, 600);
  assert.ok(r.dev.dtc[DTC.P0A05]);
  const pw = r.frames.filter((f) => f.name === 'TELEMETRY_POWER').pop();
  assert.ok(pw.fields.protectionFlags & (1 << P.protectionFlagBits.LOW_VOLTAGE));
});

test('v1.1 GET_DTC returns entries + freeze frames; CLEAR_DTC needs DISARMED', () => {
  const r = rig();
  r.connectArm();
  r.driveFor(50, 50, 500);
  r.send('DRIVE', 'EMERGENCY_STOP');
  r.frames.length = 0;
  r.send('SYSTEM', 'GET_DTC');
  assert.ok(r.frames.some((f) => f.name === 'DTC_ENTRY' && f.fields.dtc === DTC.B0400));
  assert.ok(r.frames.some((f) => f.name === 'FREEZE_FRAME' && f.fields.dtc === DTC.B0400 && f.fields.leftOut > 10));
  r.send('SYSTEM', 'CLEAR_FAULT');
  r.send('SYSTEM', 'ARM');
  r.send('SYSTEM', 'CLEAR_DTC');
  assert.equal(r.lastError(), P.errors.REQUIRES_DISARMED);
  r.send('SYSTEM', 'DISARM');
  r.send('SYSTEM', 'CLEAR_DTC');
  assert.equal(Object.keys(r.dev.dtc).length, 0);
});

test('v1.1 actuator tests are hardware-locked in the simulator', () => {
  const r = rig();
  r.connectArm();
  r.send('SYSTEM', 'ACTUATOR_TEST', { test: 3, value: 30 });
  assert.equal(r.lastError(), P.errors.HARDWARE_LOCKED);
});

test('v1.1 IMU/power telemetry present and flagged simulated', () => {
  const r = rig();
  r.dev.clientConnected();
  r.send('SYSTEM', 'HELLO', { clientKind: 2 });
  r.advance(600);
  const at = r.frames.filter((f) => f.name === 'IMU_ATTITUDE').pop();
  const mo = r.frames.filter((f) => f.name === 'IMU_MOTION').pop();
  const pw = r.frames.filter((f) => f.name === 'TELEMETRY_POWER').pop();
  assert.equal(at.fields.status, P.sensorStatus.OK);
  assert.ok(Math.abs(mo.fields.azMg - 1000) < 30);
  assert.ok(pw.fields.hwFlags & (1 << P.hwFlagBits.SIMULATED));
  assert.ok(pw.fields.hwFlags & (1 << P.hwFlagBits.MOTORS_LOCKED));
});
