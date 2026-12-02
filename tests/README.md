# Тестове

Автоматичните тестове живеят до кода, който тестват:

| Набор | Място | Как се пуска | Брой |
|---|---|---|---:|
| Firmware ядро (C++, Unity, на компютъра) | `firmware/test/` | `cd firmware && pio test -e native` | 63 |
| Симулатор / JS протокол | `simulator/test/` | `node --test simulator/test/simulator.test.js` | 14 |
| Android (JVM) | `android-app/app/src/test/` | `cd android-app && gradlew testDebugUnitTest` | 24 |

Всички наведнъж: `BUILD_ALL.bat --tests-only` или `START_PROJECT.bat` → 7.
Отчет: `releases/BDS-SmartDrive-TestReport.md` (съпоставка със сценариите T01–T40 от заданието).

## Принципи

* Протоколът се тества срещу **едни и същи** вектори в трите езика (`protocol/test-vectors.json`).
* Времето е виртуално (инжектиран часовник) → тестовете за watchdog/рампа са детерминирани.
* Хардуерът е абстрахиран (`IHal`, `IMotorDriver`) → драйверите се тестват с фалшив HAL.
* Софтуерен PASS ≠ физически PASS. Физическите тестове са в `docs/14_HARDWARE_VALIDATION_BG.md`.
