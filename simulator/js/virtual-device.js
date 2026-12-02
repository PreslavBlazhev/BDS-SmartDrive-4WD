// BDS SmartDrive 4WD — виртуален ESP32 (JavaScript порт на логиката от firmware/lib/smartdrive_core).
// Говори САМО чрез бинарните кадри на протокола. Всички данни са СИМУЛИРАНИ.
(function (root) {
  'use strict';
  const C = (typeof module !== 'undefined' && module.exports) ? require('./codec.js') : root.BDS_CODEC;
  const P = C.P;
  const S = P.states, E = P.errors, EV = P.safetyEvents, F = P.faults, SS = P.sensorStatus;
  const bit = (n) => 1 << n;

  const DRIVE_CH_ACCEPTS = ['DRIVE', 'STOP', 'EMERGENCY_STOP', 'HEARTBEAT'];

  class World {
    constructor() { this.reset(); }
    reset() {
      this.w = 4.0; this.h = 2.6;                     // m
      this.x = 0.8; this.y = 1.3; this.heading = 0;    // rad, 0 = +X
      this.batteryV = 6.0;
      this.trail = [];
      this.obstacles = [
        { x: 2.6, y: 0.9, w: 0.35, h: 0.8 },
        { x: 1.4, y: 0.2, w: 0.3, h: 0.3 },
        { x: 3.2, y: 2.0, w: 0.4, h: 0.3 },
      ];
    }
    blocked(px, py) {
      if (px < 0.07 || px > this.w - 0.07 || py < 0.07 || py > this.h - 0.07) return true;
      return this.obstacles.some((o) => px > o.x && px < o.x + o.w && py > o.y && py < o.y + o.h);
    }
    step(lp, rp, dt) {
      const vmax = 0.6, track = 0.13;
      const vl = lp / 100 * vmax, vr = rp / 100 * vmax;
      const v = (vl + vr) / 2, w = (vr - vl) / track * 0.5;  // 0.5 = приплъзване при skid steering (груба оценка)
      this.heading -= w * dt;  // canvas: ос y е надолу -> обратен знак (ляв завой = обратно на часовника на екрана)
      const nx = this.x + v * Math.cos(this.heading) * dt, ny = this.y + v * Math.sin(this.heading) * dt;
      this.collided = this.blocked(nx, ny);
      if (!this.collided) { this.x = nx; this.y = ny; }
      const load = (Math.abs(lp) + Math.abs(rp)) / 200;
      this.batteryV = Math.max(4.4, this.batteryV - (0.0004 + load * 0.004) * dt);
      if (this.trail.length === 0 || Math.hypot(this.trail[this.trail.length - 1][0] - this.x, this.trail[this.trail.length - 1][1] - this.y) > 0.03) {
        this.trail.push([this.x, this.y]);
        if (this.trail.length > 600) this.trail.shift();
      }
    }
    rangeCm(offsetRad) {
      const a = this.heading - offsetRad, dx = Math.cos(a), dy = Math.sin(a);
      const sx = this.x + dx * 0.09, sy = this.y + dy * 0.09;
      for (let d = 0.02; d < 4.0; d += 0.005) if (this.blocked(sx + dx * d, sy + dy * d)) return d * 100;
      return -1;
    }
  }

  class VirtualSmartDrive {
    constructor(opts) {
      opts = opts || {};
      this.features = Object.assign({ ultrasonic: true, servo: true, current: true, voltage: true, imu: true, ultrasonicOnServo: true, actuatorTestsUnlocked: false }, opts.features || {});
      this.send = opts.send || (() => {});
      this.world = new World();
      this.storage = opts.storage || null;  // симулирана NVS (обект с get/set)
      this.faults = { linkDown: false, sensorFailure: false, motorFault: false, noiseSpikes: false,
        imuFailure: false, tiltRoll: 0, tiltPitch: 0, rollover: false, impact: false,
        overload: false, stalledMotor: 0, lowVoltage: false };
      this.boot(opts.now || 0);
    }

    // ---------------------------------------------------------- lifecycle
    boot(now) {
      this.now = now;
      this.bootMs = now;
      this.state = S.BOOTING;
      this.fault = F.NONE;
      this.connected = false; this.handshake = false;
      this.haveDriveSeq = false; this.lastDriveSeq = 0;
      this.lastRx = now; this.linkTimedOut = false;
      this.cmdL = 0; this.cmdR = 0; this.brake = false;
      this.target = [0, 0]; this.out = [0, 0]; this.lastSign = [0, 0]; this.zeroSince = [0, 0]; this.dirWait = [false, false];
      this.enabled = false;
      this.wdActive = false; this.wdLast = 0;
      this.txSeq = 0;
      this.diag = { rxOk: 0, rxRejected: 0, watchdogTrips: 0, estopCount: 0, linkTimeouts: 0, lastError: 0, lastFault: 0 };
      this.usWin = []; this.usLastValid = -1e9; this.usTimeouts = 0; this.usMedian = -1; this.usLastSample = now;
      this.servo = { cur: 90, target: 90, scanning: false, dir: 1, passes: 0, settling: false, settleStart: 0, taken: false };
      this.currentMa = 0; this.peakMa = 0;
      this.obstacleBlocking = false; this.obstacleWarning = false;
      this.t = { state: 0, sensors: 0, diag: 0, us: 0 };
      this.lastDriveErr = 0;
      this.dtc = {};
      this.imu = { roll: 0, pitch: 0, yaw: 0, ax: 0, ay: 0, az: 1, gx: 0, gy: 0, gz: 0, temp: 25, status: SS.OK,
        tiltWarn: false, tiltStop: false, rollover: false, impactSeen: false, harshA: false, harshB: false, lost: false, prevV: 0, axLp: 0, hA: 0, hB: 0 };
      this.motorsI = [0, 0, 0, 0];
      this.prot = { overWarn: false, overSince: 0, stall: false, stallSince: 0, lowV: false };
      this.t.imu = 0; this.t.power = 0;
      this.loadSettings();
      // Симулираният ACS712 е предварително конфигуриран (20A, нула 1667 mV) — данните са маркирани SIM.
      if (!this.storage || !this.storage.get()) { this.settings[16] = 2; this.settings[18] = 1667; }
      this.servo.cur = this.servo.target = this.cfg(13);
      this.setState(S.DISARMED);
      this.event(EV.BOOT);
    }

    loadSettings() {
      this.settings = {};
      for (const p of P.configParams) this.settings[p.id] = p.default;
      if (this.storage) {
        const saved = this.storage.get();
        if (saved && this.validateAll(saved)) Object.assign(this.settings, saved);
      }
    }
    saveSettings() { if (this.storage) this.storage.set(Object.assign({}, this.settings)); }
    cfg(id) { return this.settings[id]; }
    validateAll(s) {
      for (const p of P.configParams) if (typeof s[p.id] !== 'number' || s[p.id] < p.min || s[p.id] > p.max) return false;
      return this.crossValid(s);
    }
    crossValid(s) { return s[10] > s[9] && s[11] < s[13] && s[13] < s[12] && s[14] < s[15] && s[22] < s[23] && s[23] < s[24] && s[28] < s[29]; }

    isArmed() { return this.state === S.ARMED || this.state === S.DRIVING || this.state === S.STOPPED; }
    setState(s) { this.state = s; }

    // ---------------------------------------------------------- output
    emit(channel, name, fields) {
      const bytes = C.encode(name, this.txSeq++ & 0xffff, fields);
      if (this.connected && !this.faults.linkDown) this.send(channel, bytes);
    }
    event(ev) { this.emit('EVENTS', 'SAFETY_EVENT', { event: ev, state: this.state, fault: this.fault }); }
    ack(cmd) { this.emit('EVENTS', 'ACK', { refType: cmd.type, refSeq: cmd.seq, code: 0 }); }
    reject(cmd, code) {
      this.diag.rxRejected++; this.diag.lastError = code;
      if (cmd.type === P.messages.DRIVE.type) {
        if (this.now - this.lastDriveErr < 250) return;
        this.lastDriveErr = this.now;
      }
      this.emit('EVENTS', 'ERROR', { refType: cmd.type || 0, refSeq: cmd.seq || 0, code });
    }

    // ---------------------------------------------------------- DTC
    uptimeS() { return Math.floor((this.now - this.bootMs) / 1000); }
    raiseDtc(id, active = true) {
      let e = this.dtc[id];
      const isNew = !e;
      if (!e) {
        e = this.dtc[id] = { count: 0, firstS: this.uptimeS(), lastS: 0, active: false,
          freeze: { uptimeS: this.uptimeS(), state: this.state, leftOut: Math.round(this.out[0]), rightOut: Math.round(this.out[1]),
            distanceCm: this.usStatus() === SS.OK ? Math.round(this.usMedian) : 0xffff, currentMa: Math.round(this.totalMa()),
            rollDeg: Math.round(Math.max(-126, Math.min(126, this.imu.roll))), pitchDeg: Math.round(Math.max(-126, Math.min(126, this.imu.pitch))) } };
      }
      e.count = Math.min(255, e.count + 1); e.lastS = this.uptimeS(); e.active = active;
      if (isNew) this.event(EV.DTC_SET);
      this.sendDtc(id);
    }
    setDtcActive(id, a) { if (this.dtc[id]) this.dtc[id].active = a; }
    sendDtc(id) {
      const e = this.dtc[id]; if (!e) return;
      const B = P.dtcStatusBits;
      this.emit('EVENTS', 'DTC_ENTRY', { dtc: id, status: (e.active ? 1 << B.ACTIVE : 0) | (1 << B.LATCHED) | (1 << B.HAS_FREEZE_FRAME), count: e.count, firstS: e.firstS, lastS: e.lastS });
      this.emit('EVENTS', 'FREEZE_FRAME', Object.assign({ dtc: id }, e.freeze));
    }

    // ---------------------------------------------------------- BLE events
    clientConnected() {
      this.connected = true; this.handshake = false; this.haveDriveSeq = false;
      this.lastRx = this.now; this.linkTimedOut = false;
      if (this.state === S.DISARMED) this.setState(S.CONNECTED);
      this.event(EV.CLIENT_CONNECTED);
    }
    clientDisconnected() {
      this.connected = false; this.handshake = false; this.haveDriveSeq = false;
      if (this.servo.scanning) this.stopScan();
      if (this.isArmed()) { this.raiseDtc(1, false); this.disarm(S.DISARMED, EV.DISCONNECT_STOP); }
      else if (this.state === S.CONNECTED) this.setState(S.DISARMED);
    }

    // channel: 'DRIVE' | 'SYSTEM'
    receive(channel, bytes) {
      if (this.faults.linkDown) return;  // симулирана загуба на връзката: кадрите не пристигат
      const d = C.decode(bytes, 'app->dev');
      if (!d.ok) {
        this.diag.rxRejected++; this.diag.lastError = d.error;
        this.emit('EVENTS', 'ERROR', { refType: d.type || 0, refSeq: d.seq || 0, code: d.error });
        return;
      }
      this.lastRx = this.now; this.linkTimedOut = false;
      const okCh = channel === 'DRIVE' ? DRIVE_CH_ACCEPTS.includes(d.name) : (channel === 'SYSTEM' && d.name !== 'DRIVE');
      if (!okCh && d.name !== 'EMERGENCY_STOP') return this.reject(d, E.WRONG_CHANNEL);
      this.diag.rxOk++;
      this.handle(d);
    }

    handle(c) {
      const f = c.fields;
      switch (c.name) {
        case 'EMERGENCY_STOP': this.emergencyStop(); return this.ack(c);
        case 'HEARTBEAT': return;
        case 'HELLO':
          this.handshake = true; this.haveDriveSeq = false;
          if (this.isArmed()) this.disarm(S.CONNECTED, EV.DISARMED);
          this.emit('DEVICE_INFO', 'DEVICE_INFO', { protocolVersion: P.protocolVersion, fwMajor: 1, fwMinor: 0, fwPatch: 0, hwProfile: P.hardwareProfiles.SIMULATION, capabilities: this.capabilities(), deviceId: 0x51A0D3B5 });
          this.ack(c); this.sendState(); this.sendSensors();
          return;
        case 'GET_STATUS': this.sendState(); this.sendSensors(); this.sendDiag(); return this.ack(c);
        case 'STOP':
          if (this.isArmed()) { this.cmdL = this.cmdR = 0; this.setState(S.STOPPED); this.event(EV.STOP_REQUESTED); }
          return this.ack(c);
        case 'DISARM':
          if (this.isArmed()) this.disarm(S.CONNECTED, EV.DISARMED);
          return this.ack(c);
      }
      if (!this.handshake) return this.reject(c, E.NO_HELLO);
      switch (c.name) {
        case 'ARM':
          if (this.state === S.EMERGENCY_STOP) return this.reject(c, E.ESTOP_LATCHED);
          if (this.state === S.FAULT) return this.reject(c, E.FAULT_ACTIVE);
          if (this.isArmed()) return this.ack(c);
          if (this.state !== S.CONNECTED) return this.reject(c, E.INVALID_STATE);
          if (this.cfg(21) && this.features.imu && this.imu.status === SS.OK && (this.imu.tiltStop || this.imu.rollover)) return this.reject(c, E.INVALID_STATE);
          this.cmdL = this.cmdR = 0; this.haveDriveSeq = false; this.enabled = true;
          this.wdActive = true; this.wdLast = this.now;
          this.setState(S.ARMED); this.event(EV.ARMED);
          return this.ack(c);
        case 'CLEAR_FAULT':
          if (this.state !== S.EMERGENCY_STOP && this.state !== S.FAULT) return this.reject(c, E.INVALID_STATE);
          if (this.state === S.FAULT && this.faults.motorFault) return this.reject(c, E.FAULT_ACTIVE);
          this.fault = F.NONE;
          this.setState(this.connected ? S.CONNECTED : S.DISARMED); this.event(EV.FAULT_CLEARED);
          return this.ack(c);
        case 'GET_CONFIGURATION':
          if (f.param === P.specialValues.PARAM_ALL) P.configParams.forEach((p) => this.sendConfig(p.id));
          else if (this.settings[f.param] !== undefined) this.sendConfig(f.param);
          else return this.reject(c, E.UNKNOWN_PARAM);
          return this.ack(c);
        case 'SET_CONFIGURATION': return this.setConfig(c);
        case 'SET_SERVO_ANGLE':
          if (!this.features.servo) return this.reject(c, E.UNAVAILABLE);
          if (this.state === S.EMERGENCY_STOP) return this.reject(c, E.ESTOP_LATCHED);
          if (this.state === S.DRIVING) return this.reject(c, E.INVALID_STATE);
          if (this.servo.scanning) return this.reject(c, E.SCAN_ACTIVE);
          if (f.angle < this.cfg(11) || f.angle > this.cfg(12)) return this.reject(c, E.OUT_OF_RANGE);
          this.servo.target = f.angle;
          return this.ack(c);
        case 'SENSOR_SCAN':
          if (!this.features.servo || !this.features.ultrasonic) return this.reject(c, E.UNAVAILABLE);
          if (f.action === P.scanActions.START) {
            if (this.state === S.EMERGENCY_STOP) return this.reject(c, E.ESTOP_LATCHED);
            if (this.state === S.FAULT) return this.reject(c, E.FAULT_ACTIVE);
            if (this.state === S.DRIVING || !this.idle() || this.cmdL || this.cmdR) return this.reject(c, E.INVALID_STATE);
            Object.assign(this.servo, { scanning: true, dir: 1, passes: 0, target: this.cfg(11), settling: false, taken: false });
            this.event(EV.SCAN_STARTED);
          } else this.stopScan();
          return this.ack(c);
        case 'DRIVE': return this.drive(c);
        case 'GET_DTC': Object.keys(this.dtc).forEach((id) => this.sendDtc(+id)); return this.ack(c);
        case 'CLEAR_DTC':
          if (this.isArmed()) return this.reject(c, E.REQUIRES_DISARMED);
          this.dtc = {}; this.event(EV.DTC_CLEARED); return this.ack(c);
        case 'ACTUATOR_TEST':
          // Виртуалният драйвер няма физически изходи -> тестовете на изпълнителните механизми са заключени.
          return this.reject(c, E.HARDWARE_LOCKED);
        default: return this.reject(c, E.UNKNOWN_TYPE);
      }
    }

    drive(c) {
      const f = c.fields;
      if (this.state === S.EMERGENCY_STOP) return this.reject(c, E.ESTOP_LATCHED);
      if (this.state === S.FAULT) return this.reject(c, E.FAULT_ACTIVE);
      if (!this.isArmed()) return this.reject(c, E.NOT_ARMED);
      if (this.haveDriveSeq && !C.seqIsNewer(this.lastDriveSeq, c.seq)) return this.reject(c, E.STALE_SEQUENCE);
      this.haveDriveSeq = true; this.lastDriveSeq = c.seq;
      this.wdLast = this.now;
      if (this.state === S.STOPPED) {
        if (f.left === 0 && f.right === 0) { this.setState(S.ARMED); this.cmdL = this.cmdR = 0; return; }
        return this.reject(c, E.NEUTRAL_REQUIRED);
      }
      if (this.servo.scanning && (f.left || f.right)) this.stopScan();
      this.cmdL = f.left; this.cmdR = f.right; this.brake = !!(f.flags & 1);
    }

    setConfig(c) {
      const { param, value } = c.fields;
      if (this.isArmed()) return this.reject(c, E.REQUIRES_DISARMED);
      if (param === P.specialValues.ACTION_CALIBRATE_CURRENT_ZERO) {
        if (!this.features.current) return this.reject(c, E.UNAVAILABLE);
        this.settings[18] = Math.round(2500 / 1.5); this.saveSettings();
        this.sendConfig(18); this.event(EV.CONFIG_CHANGED); return this.ack(c);
      }
      if (param === P.specialValues.ACTION_CALIBRATE_IMU) {
        if (!this.features.imu) return this.reject(c, E.UNAVAILABLE);
        this.settings[39] = 1; this.imu.yaw = 0; this.saveSettings(); this.sendConfig(39); this.event(EV.CONFIG_CHANGED); return this.ack(c);
      }
      if (param === P.specialValues.ACTION_FACTORY_RESET) {
        for (const p of P.configParams) this.settings[p.id] = p.default;
        this.saveSettings(); this.event(EV.CONFIG_DEFAULTS_LOADED);
        P.configParams.forEach((p) => this.sendConfig(p.id)); return this.ack(c);
      }
      const spec = P.configParams.find((p) => p.id === param);
      if (!spec) return this.reject(c, E.UNKNOWN_PARAM);
      if (param === 8 && value && !this.features.ultrasonic) return this.reject(c, E.UNAVAILABLE);
      if (param === 27 && value && !this.features.current) return this.reject(c, E.UNAVAILABLE);
      if (value < spec.min || value > spec.max) return this.reject(c, E.OUT_OF_RANGE);
      const cand = Object.assign({}, this.settings, { [param]: value });
      if (!this.crossValid(cand)) return this.reject(c, E.INVALID_COMBINATION);
      this.settings = cand; this.saveSettings();
      this.sendConfig(param); this.event(EV.CONFIG_CHANGED); this.ack(c);
    }
    sendConfig(id) { this.emit('CONFIGURATION', 'CONFIG_VALUE', { param: id, value: this.settings[id], flags: 1 }); }

    // ---------------------------------------------------------- safety
    emergencyStop(reason = 18, ev = EV.EMERGENCY_STOP) {
      if (this.state !== S.EMERGENCY_STOP) this.raiseDtc(reason, true);
      this._estopEv = ev;
      this.cutMotors(true); this.wdActive = false; this.cmdL = this.cmdR = 0;
      if (this.servo.scanning) this.stopScan();
      if (this.state !== S.EMERGENCY_STOP) this.diag.estopCount++;
      if (this.state !== S.FAULT && this.state !== S.BOOTING) this.setState(S.EMERGENCY_STOP);
      this.event(ev);
    }
    enterFault(code) {
      this.cutMotors(true); this.wdActive = false; this.cmdL = this.cmdR = 0;
      this.fault = code; this.diag.lastFault = code; this.setState(S.FAULT); this.event(EV.FAULT);
    }
    disarm(to, ev) { this.cutMotors(false); this.wdActive = false; this.cmdL = this.cmdR = 0; this.setState(to); this.event(ev); }
    cutMotors() { this.target = [0, 0]; this.out = [0, 0]; this.enabled = false; this.dirWait = [false, false]; }
    idle() { return !this.out[0] && !this.out[1] && !this.target[0] && !this.target[1]; }
    stopScan() { this.servo.scanning = false; this.servo.target = this.cfg(13); this.event(EV.SCAN_FINISHED); }

    usStatus() {
      if (!this.features.ultrasonic) return SS.NOT_INSTALLED;
      if (this.usTimeouts >= 5) return SS.TIMEOUT;
      if (this.usMedian < 0) return SS.WAITING;
      if (this.now - this.usLastValid > 300) return SS.STALE;
      return SS.OK;
    }
    forward() { return !this.features.servo || !this.features.ultrasonicOnServo || (Math.abs(Math.round(this.servo.cur) - this.cfg(13)) <= 10 && Math.round(this.servo.cur) === this.servo.target); }

    obstacleGate(l, r) {
      const g = { left: l, right: r, blocking: false, warning: false };
      if (!(this.cfg(8) && this.features.ultrasonic)) return g;
      if (l + r <= 0) return g;
      const fresh = this.usStatus() === SS.OK && this.forward();
      if (!fresh || this.usMedian < this.cfg(9)) {
        g.left = Math.min(g.left, 0); g.right = Math.min(g.right, 0); g.blocking = true;
      } else if (this.usMedian < this.cfg(10)) {
        g.left = Math.min(g.left, this.cfg(30)); g.right = Math.min(g.right, this.cfg(30)); g.warning = true;
      }
      return g;
    }

    // ---------------------------------------------------------- simulation step
    tick(now) {
      const dt = Math.min(0.1, Math.max(0, (now - this.now) / 1000));
      this.now = now;

      // симулирана авария на драйвера
      if (this.faults.motorFault && this.state !== S.FAULT) { this.raiseDtc(5); this.enterFault(F.MOTOR_DRIVER_FAULT); }

      if (this.connected && !this.linkTimedOut && now - this.lastRx > P.timing.linkTimeoutMs) {
        this.linkTimedOut = true; this.diag.linkTimeouts++; this.raiseDtc(3, false);
        if (this.isArmed()) this.disarm(S.CONNECTED, EV.LINK_TIMEOUT); else this.event(EV.LINK_TIMEOUT);
      }
      if (this.isArmed() && this.wdActive && now - this.wdLast > this.cfg(19)) {
        this.diag.watchdogTrips++; this.raiseDtc(2, false);
        this.disarm(S.CONNECTED, EV.WATCHDOG_TIMEOUT);
      }

      // ултразвук (на всеки 60 ms)
      if (this.features.ultrasonic && now - this.t.us >= 60) {
        this.t.us = now;
        let cm = this.faults.sensorFailure ? -1 : this.world.rangeCm((this.servo.cur - this.cfg(13)) * Math.PI / 180);
        if (this.faults.noiseSpikes && Math.random() < 0.2) cm = Math.random() < 0.5 ? 2.5 : 390;
        this.usSample(cm);
      }

      if (this.isArmed()) {
        if (this.state === S.STOPPED) { this.setTargets(0, 0); this.obstacleBlocking = this.obstacleWarning = false; }
        else {
          const g = this.obstacleGate(this.cmdL, this.cmdR);
          if (g.blocking !== this.obstacleBlocking) { this.event(g.blocking ? EV.OBSTACLE_BLOCK : EV.OBSTACLE_CLEAR); if (g.blocking) this.raiseDtc(11); else this.setDtcActive(11, false); }
          this.obstacleBlocking = g.blocking; this.obstacleWarning = g.warning;
          this.setTargets(g.left, g.right);
        }
      } else { this.obstacleBlocking = this.obstacleWarning = false; }

      this.servoStep(now, dt);
      this.motorStep(now, dt);
      // 4 мотора: M1 преден ляв, M2 преден десен, M3 заден ляв, M4 заден десен
      const sides = [this.applied(0), this.applied(1)];
      const stalled = this.faults.stalledMotor;  // 0 = няма, 1..4
      const vScale = this.faults.lowVoltage ? 0.7 : 1;
      const sideEff = [0, 1].map((sd) => sides[sd] * vScale * ((stalled && ((stalled - 1) % 2) === sd) ? 0.55 : 1));
      this.world.step(sideEff[0], sideEff[1], dt);
      for (let m = 0; m < 4; m++) {
        const pct = Math.abs(sides[m % 2]);
        let ma = pct > 0.5 ? 60 + pct * 3.5 : 0;
        if (this.faults.overload) ma *= 2.2;
        if (stalled === m + 1 && pct > 0.5) ma = 1100 + pct * 2;
        if (this.world.collided && pct > 0.5) ma *= 2;
        this.motorsI[m] = ma;
      }
      this.currentMa = 120 + this.motorsI.reduce((a, b) => a + b, 0);
      this.currentAvg = this.currentAvg === undefined ? this.currentMa : this.currentAvg + 0.05 * (this.currentMa - this.currentAvg);
      this.peakMa = Math.max(this.peakMa, this.currentMa);
      if (this.faults.lowVoltage) this.world.batteryV = Math.min(this.world.batteryV, 4.3);
      this.imuStep(dt);
      this.protectionStep();

      if (this.state === S.ARMED && !this.idle()) this.setState(S.DRIVING);
      else if (this.state === S.DRIVING && this.idle()) this.setState(S.ARMED);

      if (this.connected) {
        if (this.features.imu && now - this.t.imu >= P.timing.imuTelemetryIntervalMs) this.sendImu();
        if (now - this.t.power >= P.timing.powerTelemetryIntervalMs) this.sendPower();
        if (now - this.t.state >= P.timing.telemetryIntervalMs) this.sendState();
        if (now - this.t.sensors >= P.timing.sensorTelemetryIntervalMs) this.sendSensors();
        if (now - this.t.diag >= P.timing.diagnosticsIntervalMs) { this.t.diag = now; this.sendDiag(); }
      }
    }

    usSample(cm) {
      this.usLastSample = this.now;
      if (cm < 0) { this.usTimeouts++; return; }
      this.usTimeouts = 0;
      if (cm < 2 || cm > 400) return;
      this.usWin.push(cm); if (this.usWin.length > 5) this.usWin.shift();
      const s = [...this.usWin].sort((a, b) => a - b);
      this.usMedian = s.length % 2 ? s[(s.length - 1) / 2] : (s[s.length / 2 - 1] + s[s.length / 2]) / 2;
      this.usLastValid = this.now;
    }
    usReset() { this.usWin = []; this.usMedian = -1; this.usTimeouts = 0; }

    servoStep(now, dt) {
      const sv = this.servo, prevTarget = sv.target;
      const step = 180 * dt;
      if (sv.cur < sv.target) sv.cur = Math.min(sv.target, sv.cur + step);
      else if (sv.cur > sv.target) sv.cur = Math.max(sv.target, sv.cur - step);
      if (sv.scanning) {
        if (Math.round(sv.cur) !== sv.target) sv.settling = false;
        else if (!sv.settling) { sv.settling = true; sv.taken = false; sv.settleStart = now; }
        else {
          const fresh = this.usStatus() === SS.OK && this.usLastValid >= sv.settleStart + 125;
          if (!sv.taken && now - sv.settleStart >= 250 && fresh) {
            sv.taken = true;
            this.emit('TELEMETRY', 'RADAR_POINT', { angle: Math.round(sv.cur), distanceMm: Math.round(this.usMedian * 10), status: SS.OK });
          } else if (sv.taken || now - sv.settleStart >= 750) {
            let next = sv.target + sv.dir * 15;
            if (next > this.cfg(12) || next < this.cfg(11)) {
              sv.passes++;
              if (sv.passes >= 2) { this.stopScan(); next = sv.target; }
              else { sv.dir = -sv.dir; next = sv.target + sv.dir * 15; }
            }
            if (sv.scanning) sv.target = Math.max(this.cfg(11), Math.min(this.cfg(12), next));
            sv.settling = false;
          }
        }
      }
      if (sv.target !== prevTarget) this.usReset();
    }

    setTargets(l, r) {
      const max = this.cfg(1), trim = this.cfg(4);
      const conv = (cmd, side) => {
        let v = Math.max(-100, Math.min(100, cmd)) * max / 100;
        if (trim > 0 && side === 1) v *= (100 - trim) / 100;
        if (trim < 0 && side === 0) v *= (100 + trim) / 100;
        return v;
      };
      this.target = [conv(l, 0), conv(r, 1)];
    }

    motorStep(now, dt) {
      if (!this.enabled) { this.out = [0, 0]; return; }
      const acc = this.cfg(2), dec = this.cfg(3), delay = this.cfg(20);
      for (let i = 0; i < 2; i++) {
        let o = this.out[i]; const t = this.target[i];
        const ts = Math.sign(t), os = Math.sign(o);
        if (os && ts && ts !== os) {
          o = Math.abs(o) <= dec * dt ? 0 : o - os * dec * dt;
          if (o === 0) { this.lastSign[i] = os; this.zeroSince[i] = now; }
          this.dirWait[i] = true;
        } else if (!os) {
          if (!ts) this.dirWait[i] = false;
          else if (this.lastSign[i] && ts !== this.lastSign[i] && now - this.zeroSince[i] < delay) this.dirWait[i] = true;
          else { this.dirWait[i] = false; o = Math.abs(t) <= acc * dt ? t : ts * acc * dt; }
        } else {
          this.dirWait[i] = false;
          const up = Math.abs(t) > Math.abs(o), st = (up ? acc : dec) * dt, diff = t - o;
          o = Math.abs(diff) <= st ? t : o + Math.sign(diff) * st;
          if (o === 0) { this.lastSign[i] = os; this.zeroSince[i] = now; }
        }
        this.out[i] = o;
      }
    }
    // Физически изход: мин. ефективна скорост + инверсия. В симулатора светът винаги се движи "правилно".
    applied(i) {
      const o = this.out[i], m = this.cfg(7);
      if (Math.abs(o) < 0.5) return 0;
      return Math.sign(o) * (m + Math.abs(o) * (100 - m) / 100);
    }

    totalMa() { return this.currentMa || 0; }
    curOk() { return this.features.current && this.cfg(16) !== 0 && this.cfg(18) !== 0; }

    imuStep(dt) {
      const im = this.imu, f = this.faults;
      if (!this.features.imu) { im.status = SS.NOT_INSTALLED; return; }
      im.status = f.imuFailure ? SS.SENSOR_FAULT : SS.OK;
      const tr = f.rollover ? 175 : f.tiltRoll, tp = f.rollover ? 0 : f.tiltPitch;
      const k = Math.min(1, dt * 4);  // плавно към зададения наклон (симулиран)
      im.roll += (tr - im.roll) * k; im.pitch += (tp - im.pitch) * k;
      // Реалната скорост следва командата с инерция ~0.15 s (иначе спирането би изглеждало като удар).
      const vCmd = (this.applied(0) + this.applied(1)) / 200 * 0.6;
      const v = im.prevV + (vCmd - im.prevV) * Math.min(1, dt / 0.15);
      const acc = dt > 0 ? (v - im.prevV) / dt / 9.81 : 0; im.prevV = v;
      im.ax = acc - Math.sin(im.pitch * Math.PI / 180); im.ay = Math.sin(im.roll * Math.PI / 180); im.az = Math.cos(im.roll * Math.PI / 180) * Math.cos(im.pitch * Math.PI / 180);
      if (f.impact || (this.world.collided && Math.abs(v) > 0.12)) { im.ax -= 3.2; f.impact = false; }
      const w = (this.applied(1) - this.applied(0)) / 100 * 0.6 / 0.13 * 0.5 * 57.3;
      im.gz = w; im.gx = (tr - im.roll) * 4; im.gy = (tp - im.pitch) * 4;
      im.yaw += -w * dt; if (im.yaw > 180) im.yaw -= 360; if (im.yaw < -180) im.yaw += 360;
      im.temp = 27.5 + Math.abs(this.currentMa) / 2000;
      const tilt = Math.max(Math.abs(im.roll), Math.abs(im.pitch));
      im.tiltWarn = tilt >= this.cfg(22); im.tiltStop = tilt >= this.cfg(23); im.rollover = tilt >= this.cfg(24) || im.az < -0.3;
      const mag = Math.hypot(im.ax, im.ay, im.az);
      const impactNow = mag * 1000 >= this.cfg(25);
      im.axLp += 0.3 * (acc - im.axLp);
      im.hA = im.axLp * 1000 > this.cfg(26) ? im.hA + 1 : 0; im.hB = im.axLp * 1000 < -this.cfg(26) ? im.hB + 1 : 0;
      im.impactNow = impactNow && !im.impactSeen; im.impactSeen = impactNow;
      im.harshANow = im.hA === 3; im.harshBNow = im.hB === 3;
    }

    protectionStep() {
      const im = this.imu, prot = !!this.cfg(21);
      if (this.features.imu) {
        const lost = im.status !== SS.OK;
        if (lost && !im.lost) { im.lost = true; this.raiseDtc(12); if (prot && this.isArmed()) this.disarm(S.CONNECTED, EV.IMU_LOST); else this.event(EV.IMU_LOST); }
        else if (!lost && im.lost) { im.lost = false; this.setDtcActive(12, false); }
        if (!lost) {
          if (im.tiltWarn && !im._tw) this.event(EV.TILT_WARNING); im._tw = im.tiltWarn;
          if (im.rollover && !im._ro) { this.raiseDtc(14); if (prot && this.isArmed()) this.emergencyStop(14, EV.ROLLOVER); else this.event(EV.ROLLOVER); }
          else if (!im.rollover && im._ro) this.setDtcActive(14, false);
          im._ro = im.rollover;
          const ts = im.tiltStop && !im.rollover;
          if (ts && !im._ts) { this.raiseDtc(13); if (prot && this.isArmed()) this.emergencyStop(13, EV.TILT_STOP); else this.event(EV.TILT_STOP); }
          else if (!ts && im._ts) this.setDtcActive(13, false);
          im._ts = ts;
          if (im.impactNow) { this.raiseDtc(15, false); if (prot && this.isArmed() && !this.idle()) this.emergencyStop(15, EV.IMPACT); else this.event(EV.IMPACT); }
          if (im.harshBNow) { this.raiseDtc(16, false); this.event(EV.HARSH_BRAKE); }
          if (im.harshANow) { this.raiseDtc(17, false); this.event(EV.HARSH_ACCEL); }
        }
      }
      if (this.curOk()) {
        const ma = Math.abs(this.currentMa), pr = this.prot;
        const warn = ma >= this.cfg(28);
        if (warn && !pr.overWarn) { this.raiseDtc(7); this.event(EV.OVERCURRENT_WARNING); } else if (!warn && pr.overWarn) this.setDtcActive(7, false);
        pr.overWarn = warn;
        if (this.cfg(27) && ma >= this.cfg(29)) {
          if (!pr.overSince) pr.overSince = this.now || 1;
          else if (this.now - pr.overSince >= 200 && this.state !== S.FAULT) { this.raiseDtc(6); this.event(EV.OVERCURRENT_STOP); this.enterFault(F.OVERCURRENT); pr.overSince = 0; }
        } else pr.overSince = 0;
        const driving = Math.abs(this.out[0]) > 30 || Math.abs(this.out[1]) > 30;
        if (warn && driving) { if (!pr.stallSince) pr.stallSince = this.now || 1; else if (!pr.stall && this.now - pr.stallSince >= 1000) { pr.stall = true; this.raiseDtc(8); } }
        else { pr.stallSince = 0; if (pr.stall) this.setDtcActive(8, false); pr.stall = false; }
      }
      const lowV = this.features.voltage && this.world.batteryV < 4.6;
      if (lowV && !this.prot.lowV) this.raiseDtc(9); else if (!lowV && this.prot.lowV) this.setDtcActive(9, false);
      this.prot.lowV = lowV;
      if (this.features.ultrasonic) { const f = this.usStatus() === SS.TIMEOUT; if (f && !this._usF) this.raiseDtc(10); else if (!f && this._usF) this.setDtcActive(10, false); this._usF = f; }
    }

    hwFlags() {
      const B = P.hwFlagBits; let f = (1 << B.MOTORS_LOCKED) | (1 << B.SIMULATED);
      if (this.features.imu) f |= 1 << B.IMU_INSTALLED;
      if (this.features.ultrasonicOnServo) f |= 1 << B.US_ON_SERVO;
      if (this.cfg(39)) f |= 1 << B.IMU_CALIBRATED;
      if (this.curOk()) f |= 1 << B.CURRENT_CALIBRATED;
      return f;
    }
    protectionFlags() {
      const B = P.protectionFlagBits; let f = 0;
      if (this.cfg(8) && this.features.ultrasonic) f |= 1 << B.OBSTACLE_ACTIVE;
      if (this.cfg(21) && this.features.imu && this.imu.status === SS.OK) f |= 1 << B.IMU_PROTECTION_ACTIVE;
      if (this.cfg(27) && this.curOk()) f |= 1 << B.CURRENT_PROTECTION_ACTIVE;
      if (this.imu.tiltWarn && this.imu.status === SS.OK) f |= 1 << B.TILT_WARNING;
      if (this.prot.overWarn) f |= 1 << B.OVERCURRENT_WARNING;
      if (this.prot.stall) f |= 1 << B.STALL_SUSPECTED;
      if (this.prot.lowV) f |= 1 << B.LOW_VOLTAGE;
      return f;
    }
    sendImu() {
      this.t.imu = this.now;
      const im = this.imu, ok = im.status === SS.OK, NA = P.specialValues.IMU_NA;
      const v = (x) => ok ? Math.max(-32000, Math.min(32000, Math.round(x))) : NA;
      this.emit('TELEMETRY', 'IMU_MOTION', { axMg: v(im.ax * 1000), ayMg: v(im.ay * 1000), azMg: v(im.az * 1000), gxDps10: v(im.gx * 10), gyDps10: v(im.gy * 10), gzDps10: v(im.gz * 10), status: im.status });
      const B = P.imuFlagBits;
      let fl = 1 << B.YAW_RELATIVE;
      if (im.tiltWarn) fl |= 1 << B.TILT_WARNING; if (im.tiltStop) fl |= 1 << B.TILT_STOP; if (im.rollover) fl |= 1 << B.ROLLOVER;
      if (im.impactSeen) fl |= 1 << B.IMPACT; if (im.hA >= 3) fl |= 1 << B.HARSH_ACCEL; if (im.hB >= 3) fl |= 1 << B.HARSH_BRAKE; if (this.cfg(39)) fl |= 1 << B.CALIBRATED;
      this.emit('TELEMETRY', 'IMU_ATTITUDE', { roll10: v(im.roll * 10), pitch10: v(im.pitch * 10), yaw10: v(im.yaw * 10), temp10: v(im.temp * 10), status: im.status, flags: ok ? fl : 0 });
    }
    sendPower() {
      this.t.power = this.now;
      const ok = this.curOk(), NA = P.specialValues.CURRENT_NA;
      this.emit('TELEMETRY', 'TELEMETRY_POWER', {
        avgCurrentMa: ok ? Math.round(this.currentAvg || 0) : NA, peakCurrentMa: ok ? Math.round(this.peakMa) : NA,
        currentStatus: !this.features.current ? SS.NOT_INSTALLED : (ok ? SS.OK : SS.NOT_CALIBRATED),
        voltageMv: this.features.voltage ? Math.round(this.world.batteryV * 1000) : P.specialValues.VOLTAGE_NA,
        hwFlags: this.hwFlags(), driverStatus: P.driverStatus.VIRTUAL, dtcCount: Object.keys(this.dtc).length, protectionFlags: this.protectionFlags(),
      });
    }

    capabilities() {
      let c = bit(P.capabilityBits.SIMULATED_DATA) | bit(P.capabilityBits.BRAKE_MODE);
      if (this.features.ultrasonic) c |= bit(P.capabilityBits.ULTRASONIC);
      if (this.features.servo) c |= bit(P.capabilityBits.SERVO);
      if (this.features.current) c |= bit(P.capabilityBits.CURRENT_SENSOR);
      if (this.features.voltage) c |= bit(P.capabilityBits.VOLTAGE_SENSOR);
      if (this.features.imu) c |= bit(P.capabilityBits.IMU);
      return c;
    }
    stateFlags() {
      const B = P.stateFlagBits; let f = bit(B.SIMULATED);
      if (this.handshake) f |= bit(B.HANDSHAKE_OK);
      if (this.cfg(8) && this.features.ultrasonic) f |= bit(B.OBSTACLE_PROTECTION);
      if (this.obstacleBlocking) f |= bit(B.OBSTACLE_BLOCKING);
      if (this.obstacleWarning) f |= bit(B.OBSTACLE_WARNING);
      if (this.servo.scanning) f |= bit(B.SCAN_ACTIVE);
      if (this.dirWait[0] || this.dirWait[1]) f |= bit(B.DIRECTION_CHANGE);
      return f;
    }
    sendState() {
      this.t.state = this.now;
      const r = (v) => Math.max(-100, Math.min(100, Math.round(v)));
      this.emit('TELEMETRY', 'TELEMETRY_STATE', {
        state: this.state, fault: this.fault, leftCmd: this.cmdL, rightCmd: this.cmdR,
        leftOut: r(this.out[0]), rightOut: r(this.out[1]), maxSpeed: this.cfg(1), flags: this.stateFlags(),
        uptimeS: Math.floor((this.now - this.bootMs) / 1000),
      });
    }
    sendSensors() {
      this.t.sensors = this.now;
      let st = this.usStatus(), dist = P.specialValues.DISTANCE_NA;
      if (st === SS.OK && this.usMedian > 0) { dist = Math.round(this.usMedian * 10); if (!this.forward()) st = SS.NOT_FORWARD; }
      const age = this.usLastValid > 0 ? Math.min(65535, this.now - this.usLastValid) : 65535;
      const curOk = this.curOk();
      this.emit('TELEMETRY', 'TELEMETRY_SENSORS', {
        distanceMm: dist, distanceStatus: st,
        servoAngle: this.features.servo ? Math.round(this.servo.cur) : 255,
        currentMa: curOk ? Math.round(this.currentMa) : P.specialValues.CURRENT_NA,
        currentStatus: !this.features.current ? SS.NOT_INSTALLED : (curOk ? SS.OK : SS.NOT_CALIBRATED),
        voltageMv: this.features.voltage ? Math.round(this.world.batteryV * 1000) : P.specialValues.VOLTAGE_NA,
        peakCurrentMa: curOk ? Math.round(this.peakMa) : P.specialValues.CURRENT_NA,
        distanceAgeMs: age,
      });
    }
    sendDiag() {
      const d = this.diag, c = (v) => Math.min(65535, v);
      this.emit('TELEMETRY', 'DIAGNOSTICS', { rxOk: c(d.rxOk), rxRejected: c(d.rxRejected), watchdogTrips: c(d.watchdogTrips), estopCount: c(d.estopCount), linkTimeouts: Math.min(255, d.linkTimeouts), lastError: d.lastError, lastFault: d.lastFault });
    }
  }

  const api = { VirtualSmartDrive, World };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.BDS_VIRTUAL = api;
})(typeof window !== 'undefined' ? window : globalThis);
