# Хардуерни профили

| Профил (PlatformIO env) | Драйвер | Мотори | Сензори по подразбиране | Статус |
|---|---|---|---|---|
| `esp32_safe` (по подразбиране) | VirtualMotorDriver | никога не се активират | изключени | ✅ компилира се, препоръчан |
| `esp32_simulation` | VirtualMotorDriver + SimWorld | виртуални | **симулирани** (маркирани SIM) | ✅ компилира се |
| `esp32_tb6612` | Tb6612Driver | ⚠ реални | изключени | ПРЕДВАРИТЕЛЕН — изисква валидация |
| `esp32_drv8833` | Drv8833Driver | ⚠ реални | изключени | ПРЕДВАРИТЕЛЕН — изисква валидация |
| `esp32_l298n` | L298nDriver | ⚠ реални | изключени | ПРЕДВАРИТЕЛЕН — изисква валидация |
| `esp32_custom` | CustomDriverPlaceholder | — | — | шаблон, стартира във FAULT |

Тези профили са **варианти за разработка**, а не потвърждение, че драйверът е подходящ за моторите.

## Опционални сензори (build flags)

```
-DBDS_ENABLE_ULTRASONIC=1      ; HC-SR04 на GPIO18/19 (ECHO през делител!)
-DBDS_ENABLE_SERVO=1           ; SG90 на GPIO13 (отделно 5 V)
-DBDS_ENABLE_CURRENT_SENSOR=1  ; ACS712 на GPIO34 (през делител)
-DBDS_BLE_SECURITY=2           ; сдвояване с код + криптиране
-DBDS_BLE_PASSKEY=123456       ; вашият 6-цифрен код
```

Добавете ги в `build_flags` на `[common_esp32]` в `firmware/platformio.ini` САМО след проверено свързване.

## Безопасни състояния по драйвер

| Драйвер | Safe state | Brake | Coast |
|---|---|---|---|
| TB6612FNG | STBY=L, IN1=IN2=L, PWM=0 | IN1=IN2=H, PWM=H | IN1=IN2=L |
| DRV8833 | nSLEEP=L, IN1=IN2=0 | IN1=IN2=H | IN1=IN2=L |
| L298N | EN=L, IN1=IN2=L | IN1=IN2, EN=H | EN=L |
