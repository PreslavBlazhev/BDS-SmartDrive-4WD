# Протокол BDS SmartDrive v1

* `protocol.json` — **единственият** източник: UUID, типове съобщения, полета, кодове на грешки,
  състояния, параметри, тайминг.
* `test-vectors.json` — генерирани тестови вектори (валидни кадри, невалидни кадри с очаквана
  грешка, sequence rollover). Използват се от C++ (firmware/test), Kotlin (android-app/app/src/test)
  и JavaScript (simulator/test).

Генериране: `scripts\_python.bat scripts\gen_protocol.py` · проверка: `... --check`

Подробно описание на кадрите: [docs/13_SYSTEM_ARCHITECTURE_BG.md](../docs/13_SYSTEM_ARCHITECTURE_BG.md).
