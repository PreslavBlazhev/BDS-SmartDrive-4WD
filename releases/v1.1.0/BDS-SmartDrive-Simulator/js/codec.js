// BDS SmartDrive 4WD — кодек на протокола (JavaScript). Използва генерираните protocol-defs.js.
// Работи в браузър (window.BDS_CODEC) и в Node (module.exports).
(function (root) {
  'use strict';
  const P = (typeof module !== 'undefined' && module.exports) ? require('./protocol-defs.js') : root.BDS_PROTOCOL;

  const SIZE = { u8: 1, i8: 1, u16: 2, i16: 2, u32: 4 };
  const BY_TYPE = {};
  for (const [name, m] of Object.entries(P.messages)) BY_TYPE[m.type] = Object.assign({ name }, m);

  function crc8(bytes, len) {
    let crc = 0;
    const n = len === undefined ? bytes.length : len;
    for (let i = 0; i < n; i++) {
      crc ^= bytes[i];
      for (let b = 0; b < 8; b++) crc = (crc & 0x80) ? ((crc << 1) ^ 0x07) & 0xff : (crc << 1) & 0xff;
    }
    return crc;
  }

  function seqIsNewer(last, incoming) {
    const diff = (incoming - last) & 0xffff;
    return diff !== 0 && diff < 0x8000;
  }

  // encode('DRIVE', seq, {left, right, flags}, version?)
  function encode(name, seq, values, version) {
    const m = P.messages[name];
    if (!m) throw new Error('unknown message ' + name);
    const out = new Uint8Array(m.length);
    const dv = new DataView(out.buffer);
    out[0] = version === undefined ? P.protocolVersion : version;
    out[1] = m.type;
    dv.setUint16(2, seq & 0xffff, true);
    let o = 4;
    for (const [fname, ftype] of m.fields) {
      const v = (values && values[fname]) || 0;
      switch (ftype) {
        case 'u8': dv.setUint8(o, v); break;
        case 'i8': dv.setInt8(o, v); break;
        case 'u16': dv.setUint16(o, v, true); break;
        case 'i16': dv.setInt16(o, v, true); break;
        case 'u32': dv.setUint32(o, v >>> 0, true); break;
      }
      o += SIZE[ftype];
    }
    out[o] = crc8(out, o);
    return out;
  }

  // Връща {ok:true, name, type, seq, version, fields} или {ok:false, error, type, seq}.
  function decode(bytes, expectDirection) {
    const E = P.errors;
    if (!bytes || bytes.length < 5 || bytes.length > P.maxFrameSize) return { ok: false, error: E.BAD_LENGTH };
    const dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const version = bytes[0], type = bytes[1], seq = dv.getUint16(2, true);
    if (version !== P.protocolVersion) return { ok: false, error: E.UNSUPPORTED_VERSION, type, seq };
    const m = BY_TYPE[type];
    if (!m || (expectDirection && m.dir !== expectDirection)) {
      if (crc8(bytes, bytes.length - 1) !== bytes[bytes.length - 1]) return { ok: false, error: E.BAD_CRC, type, seq };
      return { ok: false, error: E.UNKNOWN_TYPE, type, seq };
    }
    if (bytes.length !== m.length) return { ok: false, error: E.BAD_LENGTH, type, seq };
    if (crc8(bytes, bytes.length - 1) !== bytes[bytes.length - 1]) return { ok: false, error: E.BAD_CRC, type, seq };
    const fields = {};
    let o = 4;
    for (const [fname, ftype] of m.fields) {
      switch (ftype) {
        case 'u8': fields[fname] = dv.getUint8(o); break;
        case 'i8': fields[fname] = dv.getInt8(o); break;
        case 'u16': fields[fname] = dv.getUint16(o, true); break;
        case 'i16': fields[fname] = dv.getInt16(o, true); break;
        case 'u32': fields[fname] = dv.getUint32(o, true); break;
      }
      o += SIZE[ftype];
    }
    // Проверка на диапазоните за команди (като firmware)
    if (m.dir === 'app->dev') {
      if (m.name === 'DRIVE') {
        if (fields.left < -100 || fields.left > 100 || fields.right < -100 || fields.right > 100) return { ok: false, error: E.OUT_OF_RANGE, type, seq };
        if (fields.flags & ~(1 << P.driveFlagBits.BRAKE_ON_ZERO)) return { ok: false, error: E.OUT_OF_RANGE, type, seq };
      }
      if (m.name === 'SET_SERVO_ANGLE' && fields.angle > 180) return { ok: false, error: E.OUT_OF_RANGE, type, seq };
      if (m.name === 'SENSOR_SCAN' && fields.action > P.scanActions.CENTER) return { ok: false, error: E.OUT_OF_RANGE, type, seq };
      if (m.name === 'ACTUATOR_TEST' && (fields.test < 1 || fields.test > 4 || fields.value < -100 || fields.value > 100)) return { ok: false, error: E.OUT_OF_RANGE, type, seq };
    }
    return { ok: true, name: m.name, type, seq, version, fields };
  }

  const toHex = (b) => Array.from(b, (x) => x.toString(16).padStart(2, '0').toUpperCase()).join('');
  const fromHex = (h) => new Uint8Array((h.match(/../g) || []).map((x) => parseInt(x, 16)));

  const api = { P, crc8, seqIsNewer, encode, decode, toHex, fromHex, BY_TYPE };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.BDS_CODEC = api;
})(typeof window !== 'undefined' ? window : globalThis);
