# 13. Системна архитектура

Диаграми: `hardware/diagrams/01_architecture.svg`, `05_ble_communication.svg`, `11_state_machine.svg`.

## Хранилище (monorepo)

```
protocol/            protocol.json — ЕДИНСТВЕН източник на протокола; test-vectors.json (генериран)
scripts/             gen_protocol.py (C++/Kotlin/JS + вектори), gen_diagrams.py, build помощници
firmware/
  include/           HardwareConfig.h — централен pin map и профили
  lib/smartdrive_core/src/   ядро без Arduino зависимости (тества се на компютъра)
  src/               ESP32 слой: main.cpp, BleManager (NimBLE), Esp32Platform (HAL, NVS, HC-SR04 ISR)
  test/              Unity тестове (native)
android-app/         Kotlin + Jetpack Compose
simulator/           браузърен симулатор + Node тестове
hardware/            диаграми, конфигурации, инвентар
docs/                документация (BG)
releases/            APK, firmware .bin, отчети
```

## Firmware модули

| Модул от заданието | Реализация |
|---|---|
| Application Controller | `SmartDriveCore` |
| BLE Manager | `src/BleManager.*` (NimBLE-Arduino 1.4.3) |
| Protocol Parser | `Protocol.*` (`decodeCommand`, `FrameWriter`, `crc8`, `seqIsNewer`) |
| Motor Controller | `MotorController.*` |
| Motor Driver Interface | `IMotorDriver` + `VirtualMotorDriver`, `Tb6612Driver`, `Drv8833Driver`, `L298nDriver`, `GroupedMotorDriver`, `CustomDriverPlaceholder` |
| Hardware Configuration | `include/HardwareConfig.h`, `HardwareValidation.*` |
| Safety Controller | `SmartDriveCore::emergencyStop/enterFault/disarm/obstacleGate` |
| Command Watchdog | `CommandWatchdog` (`StateMachine.h`) |
| System State Manager | `StateMachine` + `isValidTransition()` |
| Ultrasonic Sensor Manager | `UltrasonicManager` (филтър) + `esp::UltrasonicDriver` (ISR) |
| Servo Controller | `ServoController` (граници, импулси, радарно сканиране) |
| Current Sensor Manager | `CurrentSensorManager` |
| Telemetry Manager | `SmartDriveCore::sendState/sendSensors/sendDiagnostics/sendRadarPoint` |
| Calibration Manager | калибрация на нулата на ACS712 (`ACTION_CALIBRATE_CURRENT_ZERO`), параметри за серво/trim/инверсия |
| Diagnostics Manager | `Diagnostics` броячи + сериен лог + `DIAGNOSTICS` кадър |
| Persistent Settings Manager | `SettingsManager` + `NvsSettingsStore` (CRC-8, валидация, defaults) |

### Нишки и време

* NimBLE callback-ите **само** слагат кадри в FreeRTOS опашка (32 елемента). E-STOP и
  прекъсването се слагат **в началото** на опашката.
* Всичко останало е в `loop()` (~1 kHz, `vTaskDelay(1)`), без блокиращи `delay()`.
  Единственото изчакване е 10 µs импулс за HC-SR04. Ехото се мери с прекъсване.
* Контролен цикъл ≤ 10 ms → watchdog спира за ≤ 360 ms.

### Motor pipeline

```
DRIVE(left,right) → obstacleGate → × MAX_SPEED → TRIM → рампа (ACCEL/DECEL)
  → пауза при смяна на посоката → MIN_EFFECTIVE → INVERT → IMotorDriver.drive()
```
E-STOP заобикаля всичко и вика `IMotorDriver::safeState()`. Безопасното състояние е
специфично за драйвера (TB6612: STBY=L, всички L; DRV8833: nSLEEP=L, PWM 0/0; L298N: EN=L).

### LEDC таймери

| Канал | Таймер | Използване |
|---|---|---|
| 0, 1 | 0 | мотори (TB6612/L298N: PWM ляво/дясно; DRV8833: ляв IN1/IN2) |
| 2, 3 | 1 | DRV8833: десен IN1/IN2 |
| 6 | 3 | SG90, 50 Hz |

`validateHardware()` отказва конфигурация, при която сервото споделя таймер с моторите.

## Протокол v1

Пълна спецификация: `protocol/protocol.json`.

**Кадър:** `[version u8][type u8][seq u16 little-endian][payload][CRC-8/SMBUS]`
(полином 0x07, init 0x00, контролна стойност за "123456789" = 0xF4). Всички цели числа са
**little-endian**. Максимум **20 байта** — минималният ATT payload; не разчитаме на голям MTU
(приложението иска MTU 185, но не зависи от него).

| Тип | Име | Посока | Байтове | Полета |
|---:|---|---|---:|---|
| 0x01 | HELLO | app→dev | 6 | clientKind u8 |
| 0x02 | ARM | app→dev | 5 | — |
| 0x03 | DISARM | app→dev | 5 | — |
| 0x04 | STOP | app→dev | 5 | — |
| 0x05 | EMERGENCY_STOP | app→dev | 5 | — |
| 0x06 | HEARTBEAT | app→dev | 5 | — |
| 0x07 | GET_STATUS | app→dev | 5 | — |
| 0x08 | GET_CONFIGURATION | app→dev | 6 | param u8 (255 = всички) |
| 0x09 | SET_CONFIGURATION | app→dev | 8 | param u8, value i16 (240 = калибрация ток, 241 = фабрични) |
| 0x0A | CLEAR_FAULT | app→dev | 5 | — |
| 0x0B | SET_SERVO_ANGLE | app→dev | 6 | angle u8 |
| 0x0C | SENSOR_SCAN | app→dev | 6 | action u8 (0 стоп, 1 старт, 2 център) |
| 0x10 | DRIVE | app→dev | 8 | left i8, right i8 (−100…100), flags u8 (bit0 = спиране със „спирачка“) |
| 0x80 | TELEMETRY_STATE | dev→app | 17 | state, fault, leftCmd, rightCmd, leftOut, rightOut, maxSpeed, flags, uptimeS u32 |
| 0x81 | TELEMETRY_SENSORS | dev→app | 18 | distanceMm u16, distStatus, servoAngle, currentMa i16, curStatus, voltageMv u16, peakMa i16, distAgeMs u16 |
| 0x82 | RADAR_POINT | dev→app | 9 | angle, distanceMm u16, status |
| 0x83 | DIAGNOSTICS | dev→app | 16 | rxOk, rxRejected, watchdogTrips, estopCount (u16), linkTimeouts, lastError, lastFault |
| 0x84 | DEVICE_INFO | dev→app | 15 | protocolVersion, fw major/minor/patch, hwProfile, capabilities, deviceId u32 |
| 0x85 | CONFIG_VALUE | dev→app | 9 | param, value i16, flags |
| 0x90 | ACK | dev→app | 9 | refType, refSeq u16, code |
| 0x91 | ERROR | dev→app | 9 | refType, refSeq u16, code |
| 0x92 | SAFETY_EVENT | dev→app | 8 | event, state, fault |

Специални стойности: разстояние/напрежение N/A = 0xFFFF, ток N/A = 0x7FFF, серво N/A = 255.

### Отхвърляни кадри

Невалидна дължина (`BAD_LENGTH`), неподдържана версия (`UNSUPPORTED_VERSION`), грешен CRC,
непознат тип или кадър в обратна посока (`UNKNOWN_TYPE`), стойности извън диапазона
(`OUT_OF_RANGE`), запазени битове ≠ 0, грешен канал (`WRONG_CHANNEL`), невалиден преход
(`INVALID_STATE`, `NOT_ARMED`, `ESTOP_LATCHED`, `NEUTRAL_REQUIRED`), остаряла команда
(`STALE_SEQUENCE`).

### Sequence number

`seq` е u16 и се увеличава с всеки кадър. За DRIVE ESP32 приема само „по-нов“ номер по RFC 1982:
`0 < (incoming − last) mod 65536 < 32768`. Така 65535 → 0 е валиден преход (rollover), а
закъснял стар кадър се отхвърля. Следенето се нулира при HELLO, ARM и нова връзка.

### Връзка — жизнен цикъл

1. Сканиране по UUID на услугата (рекламира се в advertising) или по име (в scan response).
2. `connectGatt` (TRANSPORT_LE) → `requestMtu(185)` → `discoverServices` → абонамент за 4
   известия (последователно — GATT опашка) → таймаут 12 s.
3. `HELLO` → `DEVICE_INFO` (проверка на версията) + `ACK`; `GET_CONFIGURATION(255)`.
4. Потребителят натиска ARM. DRIVE на 50 ms, HEARTBEAT на 500 ms.
5. Прекъсване → ESP32 изключва моторите; приложението освобождава бутоните.

### Pairing / bonding

`BDS_BLE_SECURITY=0` (по подразбиране): без сдвояване — най-надеждно за първо пускане;
защита чрез единична връзка и изричен ARM.
`BDS_BLE_SECURITY=2`: bonding + MITM + LE Secure Connections, статичен 6-цифрен код,
характеристиките изискват криптиране. Android показва системния диалог за код автоматично.

## Android архитектура

```
UI (Compose screens) ── AppViewModel ── SmartDriveController ── SmartDriveTransport
                                         │                        ├─ BleTransport (GATT опашка, DRIVE coalescing)
                                         └─ DriveInputModel        └─ DemoTransport → VirtualDevice
```

* `SmartDriveController` — единственото място, което знае протокола: HELLO, ARM, цикъл 50 ms,
  остаряла телеметрия (> 1 s → спира DRIVE), броячи, лог.
* `DriveInputModel` — чиста логика за multi-touch (тества се без Android).
* `HoldButton` — всеки бутон следи собствения си pointer; `finally` блок гарантира release при
  отмяна на жеста, премахване на бутона или завъртане на екрана.
* Жизнен цикъл: `onStop` → STOP + DISARM; `onWindowFocusChanged(false)` → STOP;
  напускане на екрана „Управление“ → STOP; `isChangingConfigurations` → само STOP.
* DEMO данните винаги са маркирани (жълта лента + флаг SIMULATED от устройството).

## Симулатор

`simulator/js/virtual-device.js` е порт на ядрото на JavaScript, `codec.js` — на протокола.
UI-то в браузъра играе ролята на телефона и праща **истински бинарни кадри** към виртуалния ESP32.
