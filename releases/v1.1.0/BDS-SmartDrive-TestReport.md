# BDS SmartDrive 4WD — Тестов отчет

Генериран: 2026-11-30 21:37 от `scripts/make_test_report.py`

Статуси: **PASS**, **FAIL**, **BLOCKED** (липсва хардуер/компонент), **NOT RUN**, **N/A**.

> Колоната „Физически“ се отнася до реална количка. Тест, преминал само в софтуер/симулация, **НЕ** се отчита като физически PASS. Към момента няма валидиран моторен драйвер и захранване.

## Обобщение по набори

| Набор | Общо | PASS | FAIL | NOT RUN |
|---|---:|---:|---:|---:|
| Firmware (C++ native, Unity) | 89 | 89 | 0 | 0 |
| Simulator (JavaScript, node:test) | 23 | 23 | 0 | 0 |
| Android (Kotlin, JUnit) | 33 | 33 | 0 | 0 |

**Общо автоматични тестове: 145, PASS: 145, FAIL: 0**

## Задължителни сценарии (раздел 21 от заданието)

| # | Сценарий | Софтуер | Физически | Доказателство (автоматичен тест) |
|---:|---|---|---|---|
| 1 | Firmware boot без движение | PASS | NOT RUN | Firmware: `test_T01_boot_without_motion` PASS |
| 2 | BLE connect без движение | PASS | NOT RUN | Firmware: `test_T02_ble_connect_without_motion` PASS<br>Android: `T02_T23_connectDoesNotArmAutomatically` PASS |
| 3 | DRIVE без ARM се отхвърля | PASS | NOT RUN | Firmware: `test_T03_drive_without_arm_rejected` PASS<br>Simulator: `boot is DISARMED, DRIVE without ARM rejected` PASS<br>Android: `T03_noDriveSentWhileNotArmed` PASS |
| 4 | ARM при валидно състояние | PASS | NOT RUN | Firmware: `test_T04_arm_in_valid_state` PASS<br>Firmware: `test_arm_requires_hello` PASS<br>Android: `T04_T09_armAndDriveForward` PASS |
| 5 | Left forward | PASS | BLOCKED | Firmware: `test_T05_left_forward` PASS |
| 6 | Left reverse | PASS | BLOCKED | Firmware: `test_T06_left_reverse` PASS |
| 7 | Right forward | PASS | BLOCKED | Firmware: `test_T07_right_forward` PASS |
| 8 | Right reverse | PASS | BLOCKED | Firmware: `test_T08_right_reverse` PASS |
| 9 | Both forward | PASS | BLOCKED | Firmware: `test_T09_both_forward` PASS<br>Android: `T04_T09_armAndDriveForward` PASS |
| 10 | Both reverse | PASS | BLOCKED | Firmware: `test_T10_both_reverse` PASS |
| 11 | Left rotation | PASS | BLOCKED | Firmware: `test_T11_left_rotation` PASS<br>Simulator: `left rotation turns the car counter-clockwise on screen (heading decreases)` PASS |
| 12 | Right rotation | PASS | BLOCKED | Firmware: `test_T12_right_rotation` PASS |
| 13 | Independent left/right stop | PASS | BLOCKED | Firmware: `test_T13_independent_left_right_stop` PASS<br>Android: `releasingOneSideZeroesOnlyThatSide` PASS<br>Android: `sideStopSuppressesUntilRepressed` PASS |
| 14 | Speed limiting | PASS | BLOCKED | Firmware: `test_T14_speed_limiting` PASS<br>Firmware: `test_max_speed_and_trim` PASS<br>Android: `speedIsClamped` PASS |
| 15 | Acceleration ramp | PASS | BLOCKED | Firmware: `test_T15_acceleration_ramp` PASS<br>Firmware: `test_deceleration_rate` PASS |
| 16 | Direction reversal | PASS | BLOCKED | Firmware: `test_T16_direction_reversal_is_safe` PASS |
| 17 | Invalid command rejection | PASS | NOT RUN | Firmware: `test_T17_invalid_command_rejection_in_core` PASS<br>Firmware: `test_T17_T18_invalid_vectors_rejected` PASS<br>Simulator: `T17/T18 invalid vectors rejected with expected error` PASS<br>Android: `T17_T18_invalidVectorsRejected` PASS |
| 18 | Protocol version mismatch | PASS | NOT RUN | Firmware: `test_T18_protocol_version_mismatch` PASS<br>Firmware: `test_T17_T18_invalid_vectors_rejected` PASS<br>Simulator: `T17/T18 invalid vectors rejected with expected error` PASS<br>Android: `T18_protocolMismatchBlocksArm` PASS |
| 19 | Command watchdog | PASS | BLOCKED | Firmware: `test_T19_command_watchdog_stops_within_timeout_plus_loop` PASS<br>Firmware: `test_T19b_heartbeat_does_not_keep_motion_alive` PASS<br>Simulator: `T19 watchdog stops within 350 ms + loop period` PASS<br>Android: `T19_T36_staleTelemetryStopsDriveAndWatchdogStopsDevice` PASS |
| 20 | BLE disconnect stop | PASS | BLOCKED | Firmware: `test_T20_ble_disconnect_stops_immediately` PASS<br>Simulator: `T20/T23 disconnect stops; reconnect does not resume` PASS<br>Android: `T20_linkLossDisarmsDevice` PASS |
| 21 | Emergency stop | PASS | BLOCKED | Firmware: `test_T21_emergency_stop_bypasses_ramp` PASS<br>Simulator: `T21/T22 emergency stop is immediate and latched` PASS<br>Android: `T21_T22_emergencyStopLatches` PASS |
| 22 | Emergency stop latch | PASS | NOT RUN | Firmware: `test_T22_emergency_stop_latch` PASS<br>Simulator: `T21/T22 emergency stop is immediate and latched` PASS<br>Android: `T21_T22_emergencyStopLatches` PASS |
| 23 | Reconnect без автоматично движение | PASS | NOT RUN | Firmware: `test_T23_reconnect_without_automatic_motion` PASS<br>Simulator: `T20/T23 disconnect stops; reconnect does not resume` PASS<br>Android: `T02_T23_connectDoesNotArmAutomatically` PASS<br>Android: `T20_linkLossDisarmsDevice` PASS |
| 24 | App background stop | PASS | BLOCKED | Firmware: `test_T24_stop_command_requires_neutral` PASS<br>Android: `T24_appBackgroundStopsAndStopsSendingDrive` PASS |
| 25 | Pointer cancellation stop | PASS | NOT RUN | Android: `T25_pointerCancellationZeroesEverything` PASS<br>Android: `T25_pointerCancellationSendsStop` PASS |
| 26 | Multi-touch control | PASS | NOT RUN | Android: `T26_multiTouchCombinations` PASS |
| 27 | Sensor timeout | PASS | BLOCKED | Firmware: `test_T27_sensor_timeout` PASS |
| 28 | Invalid sensor data | PASS | BLOCKED | Firmware: `test_T28_invalid_sensor_data` PASS<br>Firmware: `test_median_filter` PASS |
| 29 | Obstacle protection | PASS | BLOCKED | Firmware: `test_T29_obstacle_protection` PASS<br>Firmware: `test_obstacle_blocks_when_sensor_not_forward` PASS<br>Simulator: `T29 obstacle protection blocks forward near a wall` PASS |
| 30 | Configuration persistence | PASS | NOT RUN | Firmware: `test_T30_configuration_persistence` PASS |
| 31 | Configuration rejection while armed | PASS | NOT RUN | Firmware: `test_T31_configuration_rejected_while_armed` PASS<br>Android: `T31_configRejectedLocallyWhileArmed` PASS |
| 32 | Missing optional sensors | PASS | NOT RUN | Firmware: `test_T32_missing_optional_sensors` PASS<br>Firmware: `test_disabled_current_sensor_reports_disabled` PASS |
| 33 | Safe hardware profile | PASS | NOT RUN | Firmware: `test_T33_safe_hardware_profile_never_touches_gpio` PASS |
| 34 | Protocol encoding/decoding | PASS | N/A | Firmware: `test_crc8_check_value` PASS<br>Firmware: `test_T34_valid_vectors_roundtrip` PASS<br>Firmware: `test_all_messages_fit_min_att_payload` PASS<br>Simulator: `CRC-8 check value` PASS |
| 35 | Sequence number rollover | PASS | N/A | Firmware: `test_stale_drive_sequence_rejected_and_rollover_accepted` PASS<br>Firmware: `test_T35_sequence_vectors` PASS<br>Firmware: `test_imu_tilt_and_rollover_detection` PASS<br>Firmware: `test_rollover_protection_and_arm_refused_when_tilted` PASS |
| 36 | Telemetry stale detection | PASS | NOT RUN | Firmware: `test_T36_telemetry_is_periodic` PASS<br>Android: `T19_T36_staleTelemetryStopsDriveAndWatchdogStopsDevice` PASS |
| 37 | Demo mode separation | PASS | N/A | Simulator: `T37 demo data is flagged as simulated` PASS<br>Android: `T37_demoAndRealDataAreSeparated` PASS |
| 38 | Firmware restart recovery | PASS | NOT RUN | Firmware: `test_T38_firmware_restart_recovery` PASS |
| 39 | Motor driver unavailable | PASS | BLOCKED | Firmware: `test_T39_motor_driver_unavailable` PASS<br>Firmware: `test_driver_unavailable_when_pwm_setup_fails` PASS |
| 40 | Invalid hardware configuration | PASS | NOT RUN | Firmware: `test_T40_invalid_hardware_configuration` PASS |

## Допълнителни тестове според установените рискове

| Риск | Софтуер | Тестове |
|---|---|---|
| HEARTBEAT не поддържа движение | PASS | `test_T19b_heartbeat_does_not_keep_motion_alive` |
| Link timeout без кадри | PASS | `test_link_timeout_without_any_frames` |
| E-STOP работи по всеки канал | PASS | `test_wrong_channel_rejected_but_estop_always_works` |
| Остаряла (stale) DRIVE команда | PASS | `test_stale_drive_sequence_rejected_and_rollover_accepted` |
| HELLO при ARM -> DISARM | PASS | `test_hello_while_armed_disarms` |
| Радарно сканиране само при спряна количка | PASS | `test_radar_scan_only_when_stopped` |
| Сензорът не гледа напред -> блокиране | PASS | `test_obstacle_blocks_when_sensor_not_forward` |
| Драйвер-специфични безопасни състояния | PASS | `test_tb6612_boot_is_safe_and_directions`, `test_drv8833_pwm_on_inputs`, `test_l298n_enable_low_is_safe_state` |
| 4-канален вариант (GroupedMotorDriver) | PASS | `test_grouped_four_channel_driver` |
| Валидация на настройки (диапазон/комбинации) | PASS | `test_config_range_and_combination_validation` |
| Симулирана авария на драйвера | PASS | `test_simulated_motor_fault`, `simulated motor fault -> FAULT, motors off` |
| ACS712 математика и калибрация | PASS | `test_current_sensor_math_and_calibration` |
| SG90 граници и импулси | PASS | `test_servo_limits_and_pulse` |
| Конфликтни бутони на една страна | PASS | `conflictingButtonsOnOneSideAreSafeZero` |
| D-pad | PASS | `dpad` |

## v1.1 — нови изисквания

| Изискване | Софтуер | Физически | Тестове |
|---|---|---|---|
| MPU6050 | PASS | BLOCKED | `test_imu_level_and_angles`, `test_imu_impact_and_harsh_events`, `test_imu_telemetry_frames` |
| IMU calibration | PASS | NOT RUN | `test_imu_calibration_and_motion_rejection`, `test_imu_calibration_command` |
| Tilt protection | PASS | BLOCKED | `test_tilt_protection_emergency_stop`, `test_tilt_protection_can_be_disabled`, `v1.1 tilt beyond threshold -> latched emergency stop + DTC C0301 with freeze frame`, `demoTiltStopAndImuLossProtections` |
| Rollover protection | PASS | BLOCKED | `test_imu_tilt_and_rollover_detection`, `test_rollover_protection_and_arm_refused_when_tilted`, `v1.1 rollover -> emergency stop; ARM refused while overturned` |
| Sensor disconnect | PASS | NOT RUN | `test_imu_disconnect_and_health`, `test_imu_lost_while_armed_disarms`, `v1.1 IMU failure while armed -> disarm + C0300`, `demoTiltStopAndImuLossProtections` |
| L293D hardware profile | PASS | BLOCKED | `test_l293d_profile_logic` |
| Motor hardware lock | PASS | NOT RUN | `test_hardware_lock_blocks_physical_outputs_and_arm`, `v1.1 actuator tests are hardware-locked in the simulator`, `actuatorTestsRejectedAsHardwareLocked` |
| Current protection | PASS | BLOCKED | `test_current_protection_faults_on_sustained_overcurrent`, `test_current_warning_without_protection_does_not_stop`, `test_current_protection_requires_sensor`, `v1.1 overload with current protection -> FAULT OVERCURRENT + P0A02` |
| ADC conversion | PASS | NOT RUN | `test_current_sensor_math_and_calibration`, `test_adc_conversion_all_variants` |
| Sensor telemetry | PASS | NOT RUN | `test_T32_missing_optional_sensors`, `test_imu_telemetry_frames`, `v1.1 IMU/power telemetry present and flagged simulated`, `liveDataFromRealFramesWithNaHandling` |
| BLE protocol compatibility | PASS | NOT RUN | `test_T18_protocol_version_mismatch`, `test_T34_valid_vectors_roundtrip`, `test_T17_T18_invalid_vectors_rejected`, `test_all_messages_fit_min_att_payload` |
| Android Live Data | PASS | NOT RUN | `dataQualityClassification`, `liveDataFromRealFramesWithNaHandling` |
| Diagnostic Trouble Codes | PASS | NOT RUN | `test_dtc_freeze_frame_get_and_clear`, `test_watchdog_and_disconnect_record_dtcs`, `v1.1 tilt beyond threshold -> latched emergency stop + DTC C0301 with freeze frame`, `v1.1 GET_DTC returns entries + freeze frames; CLEAR_DTC needs DISARMED` |
| Freeze Frame | PASS | NOT RUN | `test_dtc_freeze_frame_get_and_clear`, `v1.1 tilt beyond threshold -> latched emergency stop + DTC C0301 with freeze frame`, `v1.1 GET_DTC returns entries + freeze frames; CLEAR_DTC needs DISARMED`, `dtcAndFreezeFrameParsing` |
| Simulator scenarios | PASS | NOT RUN | `v1.1 tilt beyond threshold -> latched emergency stop + DTC C0301 with freeze frame`, `v1.1 rollover -> emergency stop; ARM refused while overturned`, `v1.1 IMU failure while armed -> disarm + C0300`, `v1.1 overload with current protection -> FAULT OVERCURRENT + P0A02` |
| Safe firmware startup | PASS | NOT RUN | `test_T01_boot_without_motion`, `test_T33_safe_hardware_profile_never_touches_gpio`, `test_safe_firmware_startup_defaults` |

## Физически тестове (docs/14_HARDWARE_VALIDATION_BG.md)

| Тест | Статус | Причина |
|---|---|---|
| Измерване на моторите (A1–A5) | NOT RUN | изисква мултиметър и потребителя |
| Захранване (B1–B9) | BLOCKED | наличните батерии не са подходящи; DC адаптерът е непотвърден |
| Драйвер (C1–C8) | BLOCKED | няма H-bridge драйвер |
| Свързване (D1–D8) | NOT RUN | |
| Функционални (E1–E11) | BLOCKED | няма драйвер |
| ESP32 по USB (COM5): esptool chip_id/read_mac/flash_id | PASS | ESP32-D0WD-V3 rev 3.1, 4 MB, 30.11.2026 |
| Качване на esp32_safe v1.1.0 + boot DISARMED, BLE реклама | PASS | сериен монитор, hash verified, 30.11.2026 |
| BLE с реален телефон: свързване, ARM, управление (виртуални мотори), E-STOP latch, reconnect без ARM | PASS (потребител) | ръчен тест на потребителя, 30.11.2026; без физическо движение |
| L293D вариант A (M1, M2) | BLOCKED | захранване, прекъсвач, предпазител, резистори, мултиметър |
| MPU6050 на реална количка | BLOCKED | незапоени пинове |
| HC-SR04 на реална количка | BLOCKED | няма резистори за делителя на ECHO |
| ACS712 | BLOCKED | неизвестен вариант, няма моторна верига |
| Инсталиране + стартиране на APK (емулатор Android 15) | PASS | Splash и „Свързване“ рендерирани; ръчна проверка |
| Интерактивни UI проверки (Управление/Демо) на емулатор | BLOCKED | емулаторът замръзва (срив на виртуалния му Bluetooth) |

## Всички автоматични тестове

### Firmware (C++ native, Unity)

- PASS — `test_T01_boot_without_motion`
- PASS — `test_T02_ble_connect_without_motion`
- PASS — `test_T03_drive_without_arm_rejected`
- PASS — `test_T04_arm_in_valid_state`
- PASS — `test_arm_requires_hello`
- PASS — `test_T05_left_forward`
- PASS — `test_T06_left_reverse`
- PASS — `test_T07_right_forward`
- PASS — `test_T08_right_reverse`
- PASS — `test_T09_both_forward`
- PASS — `test_T10_both_reverse`
- PASS — `test_T11_left_rotation`
- PASS — `test_T12_right_rotation`
- PASS — `test_T13_independent_left_right_stop`
- PASS — `test_T14_speed_limiting`
- PASS — `test_T15_acceleration_ramp`
- PASS — `test_T16_direction_reversal_is_safe`
- PASS — `test_T17_invalid_command_rejection_in_core`
- PASS — `test_T18_protocol_version_mismatch`
- PASS — `test_wrong_channel_rejected_but_estop_always_works`
- PASS — `test_T19_command_watchdog_stops_within_timeout_plus_loop`
- PASS — `test_T19b_heartbeat_does_not_keep_motion_alive`
- PASS — `test_link_timeout_without_any_frames`
- PASS — `test_T20_ble_disconnect_stops_immediately`
- PASS — `test_T21_emergency_stop_bypasses_ramp`
- PASS — `test_T22_emergency_stop_latch`
- PASS — `test_T23_reconnect_without_automatic_motion`
- PASS — `test_T24_stop_command_requires_neutral`
- PASS — `test_hello_while_armed_disarms`
- PASS — `test_stale_drive_sequence_rejected_and_rollover_accepted`
- PASS — `test_T27_sensor_timeout`
- PASS — `test_T28_invalid_sensor_data`
- PASS — `test_T29_obstacle_protection`
- PASS — `test_obstacle_blocks_when_sensor_not_forward`
- PASS — `test_T30_configuration_persistence`
- PASS — `test_T31_configuration_rejected_while_armed`
- PASS — `test_config_range_and_combination_validation`
- PASS — `test_T32_missing_optional_sensors`
- PASS — `test_T33_safe_hardware_profile_never_touches_gpio`
- PASS — `test_T36_telemetry_is_periodic`
- PASS — `test_T38_firmware_restart_recovery`
- PASS — `test_T39_motor_driver_unavailable`
- PASS — `test_T40_invalid_hardware_configuration`
- PASS — `test_simulated_motor_fault`
- PASS — `test_radar_scan_only_when_stopped`
- PASS — `test_tb6612_boot_is_safe_and_directions`
- PASS — `test_drv8833_pwm_on_inputs`
- PASS — `test_l298n_enable_low_is_safe_state`
- PASS — `test_driver_unavailable_when_pwm_setup_fails`
- PASS — `test_max_speed_and_trim`
- PASS — `test_min_effective_speed`
- PASS — `test_inversion_applied_to_driver_only`
- PASS — `test_deceleration_rate`
- PASS — `test_current_sensor_math_and_calibration`
- PASS — `test_disabled_current_sensor_reports_disabled`
- PASS — `test_servo_limits_and_pulse`
- PASS — `test_grouped_four_channel_driver`
- PASS — `test_median_filter`
- PASS — `test_crc8_check_value`
- PASS — `test_T34_valid_vectors_roundtrip`
- PASS — `test_T17_T18_invalid_vectors_rejected`
- PASS — `test_T35_sequence_vectors`
- PASS — `test_all_messages_fit_min_att_payload`
- PASS — `test_imu_level_and_angles`
- PASS — `test_imu_complementary_filter_converges_and_yaw_is_relative`
- PASS — `test_imu_tilt_and_rollover_detection`
- PASS — `test_imu_impact_and_harsh_events`
- PASS — `test_imu_calibration_and_motion_rejection`
- PASS — `test_imu_disconnect_and_health`
- PASS — `test_tilt_protection_emergency_stop`
- PASS — `test_rollover_protection_and_arm_refused_when_tilted`
- PASS — `test_tilt_protection_can_be_disabled`
- PASS — `test_impact_while_moving_stops`
- PASS — `test_imu_lost_while_armed_disarms`
- PASS — `test_imu_telemetry_frames`
- PASS — `test_imu_calibration_command`
- PASS — `test_l293d_profile_logic`
- PASS — `test_hardware_lock_blocks_physical_outputs_and_arm`
- PASS — `test_current_protection_faults_on_sustained_overcurrent`
- PASS — `test_current_warning_without_protection_does_not_stop`
- PASS — `test_current_protection_requires_sensor`
- PASS — `test_adc_conversion_all_variants`
- PASS — `test_dtc_freeze_frame_get_and_clear`
- PASS — `test_watchdog_and_disconnect_record_dtcs`
- PASS — `test_actuator_tests_locked_by_default`
- PASS — `test_safe_firmware_startup_defaults`
- PASS — `test_fixed_ultrasonic_is_forward_even_with_servo`
- PASS — `test_obstacle_warning_speed_is_configurable`
- PASS — `test_settings_cross_validation_v11`

### Simulator (JavaScript, node:test)

- PASS — `CRC-8 check value`
- PASS — `T34 valid vectors: encode == hex, decode == fields`
- PASS — `T17/T18 invalid vectors rejected with expected error`
- PASS — `T35 sequence rollover vectors`
- PASS — `boot is DISARMED, DRIVE without ARM rejected`
- PASS — `left rotation turns the car counter-clockwise on screen (heading decreases)`
- PASS — `T19 watchdog stops within 350 ms + loop period`
- PASS — `T21/T22 emergency stop is immediate and latched`
- PASS — `T20/T23 disconnect stops; reconnect does not resume`
- PASS — `simulated link loss -> watchdog`
- PASS — `T29 obstacle protection blocks forward near a wall`
- PASS — `T37 demo data is flagged as simulated`
- PASS — `simulated motor fault -> FAULT, motors off`
- PASS — `radar scan produces points while stopped`
- PASS — `v1.1 tilt beyond threshold -> latched emergency stop + DTC C0301 with freeze frame`
- PASS — `v1.1 rollover -> emergency stop; ARM refused while overturned`
- PASS — `v1.1 IMU failure while armed -> disarm + C0300`
- PASS — `v1.1 overload with current protection -> FAULT OVERCURRENT + P0A02`
- PASS — `v1.1 stalled motor -> high current on that motor + P0A04 (warning only)`
- PASS — `v1.1 low voltage -> P0A05 + LOW_VOLTAGE flag`
- PASS — `v1.1 GET_DTC returns entries + freeze frames; CLEAR_DTC needs DISARMED`
- PASS — `v1.1 actuator tests are hardware-locked in the simulator`
- PASS — `v1.1 IMU/power telemetry present and flagged simulated`

### Android (Kotlin, JUnit)

- PASS — `speedIsClamped`
- PASS — `conflictingButtonsOnOneSideAreSafeZero`
- PASS — `releasingOneSideZeroesOnlyThatSide`
- PASS — `T26_multiTouchCombinations`
- PASS — `sideStopSuppressesUntilRepressed`
- PASS — `dpad`
- PASS — `T25_pointerCancellationZeroesEverything`
- PASS — `T37_demoAndRealDataAreSeparated`
- PASS — `T25_pointerCancellationSendsStop`
- PASS — `T03_noDriveSentWhileNotArmed`
- PASS — `T18_protocolMismatchBlocksArm`
- PASS — `T02_T23_connectDoesNotArmAutomatically`
- PASS — `T24_appBackgroundStopsAndStopsSendingDrive`
- PASS — `T04_T09_armAndDriveForward`
- PASS — `T19_T36_staleTelemetryStopsDriveAndWatchdogStopsDevice`
- PASS — `T20_linkLossDisarmsDevice`
- PASS — `T21_T22_emergencyStopLatches`
- PASS — `T31_configRejectedLocallyWhileArmed`
- PASS — `newConfigParamsAreKnownAndValidatedLocally`
- PASS — `demoProducesImuPowerAndDtcAfterEstop`
- PASS — `dataQualityClassification`
- PASS — `liveDataFromRealFramesWithNaHandling`
- PASS — `actuatorTestsRejectedAsHardwareLocked`
- PASS — `dtcAndFreezeFrameParsing`
- PASS — `clearDtcRefusedLocallyWhileArmed`
- PASS — `getDtcIsRequestedOnConnect`
- PASS — `demoTiltStopAndImuLossProtections`
- PASS — `crcCheckValue`
- PASS — `criticalCommandsFitMinimumAttPayload`
- PASS — `T17_T18_invalidVectorsRejected`
- PASS — `T35_sequenceRollover`
- PASS — `T34_validVectorsEncodeAndDecode`
- PASS — `driveRoutesToDriveCharacteristic`

