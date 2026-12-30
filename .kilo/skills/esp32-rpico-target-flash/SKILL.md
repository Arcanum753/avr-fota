---
name: esp32-rpico-target-flash
description: Универсальная прошивка целевого МК (RP2040/Raspberry Pi Pico) через ESP32 с module_program (prog) + submodule_rpico + module_progclient (env esp32-rpico-progclient): ручная прошивка через /prog.html + /prog/flash, чтение prog-терминала, авто-синхронизация progclient через otasyncer-server, контроль core_state (mode prog/safe/idle, BUSY, 423). Только ESP32.
---

# ESP32: прошивка целевого RP2040 через module_program / submodule_rpico

Только **ESP32** (env вида `esp32-rpico-progclient` / `esp32-rpico`). Параметры:
`<ENV>` (например `esp32-rpico-progclient`), `<PORT>`, `<DEVICE_IP>`,
`<USER>:<PASS>`, `<SERVER_IP>`, `<MAC>`, `<PROJECT>` (имя проекта до 10 символов
`[A-Za-z0-9_-]`), `<FILE>` (например `pico_100ms.bin`).

## 0. Жёсткие правила и подключение

- Перед обращением к COM/HTTP/прошивке — остановиться и спросить пользователя
  включить/подключить ESP32 и Pico (если ещё не подтверждено).
- Подключение RP2040 к ESP32: `SWCLK=GPIO21`, `SWDIO=GPIO19`, `GND`, `3V3`, опционально
  `RUN=GPIO22`. **Не подключать USB Pico одновременно с питанием 3.3 В от ESP32.**
- Не отключать питание и не рвать связь во время прошивки: прерывание оставит flash Pico
  частично стёртой; восстановление — BOOTSEL + USB с ПК.
- Если целевой МК не подключён — зафиксировать HIL `prog` как отложенный (терминал/режимы
  всё равно проверяются).

## 1. Прошивка ESP32 под env

```powershell
$env:PATH = "$env:USERPROFILE\.platformio\penv\Scripts;$env:PATH"
platformio run -e <ENV>
platformio run -e <ENV> -t upload --upload-port <PORT>
```
(подробно — skill `esp32-serial-flash`). После ребута проверить `ver`, `sys`.

## 2. Проект (однократно)

Через UI `/project.html` или API:
```powershell
curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/project/chips"
curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/project/save?progchip=RP2040&progproj=<PROJECT>"
curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/project/info"
```
Ожидается `progchip|RP2040|select`, `progproj|<PROJECT>|input`; чип должен быть в
`/rpico_cfg.json` (дефолт RP2040 создаётся при старте).

## 3. Ручная прошивка `.bin`

RP2040 прошивается только `.bin`/`.binary` (HEX не поддерживается). Тестовые прошивки:
`hex_bin/pico_100ms.bin`, `pico_500ms.bin`, `pico_1s.bin`, `pico_2s.bin`.

Вариант A (UI): `/prog.html` → Choose File → Upload → выделить файл → **Program**.

Вариант B (API, без UI):
```powershell
# 1) залить файл в FS устройства (raw body, Content-Type octet-stream)
curl.exe -s -u <USER>:<PASS> -X POST --data-binary "@hex_bin\<FILE>" `
  -H "Content-Type: application/octet-stream" `
  "http://<DEVICE_IP>/fs/upload?path=/%3C<FILE>>"
```
(если путь уже есть — удалить `GET /prog/delete?path=/<FILE>` или перезаписать).
Файл сразу появляется в `GET /prog/fileslist` (поля `filename`, `prog_status`,
`is_last_success`, `prog_time`). Проверено на HIL 2026-12-30:
`POST /fs/upload?path=/pico_hil.bin` → `200 OK`, затем `GET /prog/flash?path=/pico_hil.bin`
→ `200 ok`, `prog_status=ok`, `is_last_success=true`.
```powershell
# 2) запустить прошивку существующего файла (асинхронно, EERTOS)
curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/prog/flash?path=/%3C<FILE>>"
```
Успешный старт — HTTP `200`, текст `ok`. Повторный `/prog/flash` во время прошивки —
`423 busy` (текст `busy`); чужая занятость busy — `409 Busy: <owner>`, конфликт режима —
`409 Mode busy: <owner>`. На HIL во время прошивки: `system.mode=prog (4)`,
`safe=false`, `idle=false`, `/fs/create` → `409 BUSY`; после — `normal`, `safe/idle=true`.

## 4. Терминал `prog` (read-only, только чтение)

Через serial (см. `serial-terminal-test`) или `help`/`prog show`/`prog files`/
`prog files <name>`/`prog status`. В выводе `prog show` и `prog status` есть строка:
`Core mode:  <mode> (safe: yes/no, idle: yes/no)`.
Эти команды не берут `busy`, не опрашивают чип, не пишут на FS.

## 5. Наблюдение core_state во время прошивки

```powershell
curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/state/info?name=system.mode"
curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/state/info?name=system.safe"
curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/state/info?name=system.idle"
```
Во время прошивки: `system.mode=prog`, `safe=false`, `idle=false`; запись в FS
(`/fs/create`, `/fs/upload`) блокируется; `sys mode ...` (terminal) → BUSY/отказ.
После завершения: `prog status` → `Last: <FILE> ok ...`, `system.mode=normal`,
`safe=true`, `idle=true`, busy свободен; Pico перезапущен и выполняет прошивку
(для `pico_*.bin` — мигает LED GPIO25).

## 6. Авто-прошивка через module_progclient + otasyncer-server

1. На сервере (`otasyncer-server`) создать/использовать карточку `RP2040/<PROJECT>`:
   страница `/target-firmwares` или `POST /api/target-firmwares/upload` (multipart:
   `chip=RP2040`, `project=<PROJECT>`, `file=@<FILE>`); hosted-имя будет
   `RP2040-<PROJECT>-<version>.bin`.
2. Разрешить устройству целевую прошивку:
   ```powershell
   Invoke-RestMethod -Method Post -Uri "http://<SERVER_IP>:8080/api/device/<MAC>/update-policy" `
     -ContentType "application/json" -Body '{"allowTargetProgUpdate":true}'
   ```
3. На устройстве включить progclient (UI `/project.html` секция Firmware Hosting или
   `POST /progclient/save` с `enabled=1&serverAddress=<SERVER_IP>&serverPort=8080&
   checkIntervalSec=60&checkOnBoot=1&autoFlash=1&autoFlashRetry=1&autoFlashRetryMax=0&
   keepVersions=1`), проверить `GET /progclient/info`.
4. Запустить проверку: `GET/POST /progclient/check`; наблюдать `GET /progclient/status`
   (state, версия, downloadPercent, error) и serial `[M_PROGCLIENT]`/`[M_PROG]`.
   Ожидаемая цепочка: `downloaded` → `busyTransfer progclient→prog` → `mode=prog` →
   прошивка → `flashed` → `mode=normal`. Проверено на HIL 2026-12-30 (карточка
   `RP2040/ololo_rp20` v7): сразу после `POST /progclient/save` с `enabled=1`/
   `checkOnBoot=1`/`autoFlash=1` началась проверка (`state=checking` → `flashing`),
   `mode=prog`/`safe=false`/`idle=false`, через ~1.4 с `mode=normal` и
   `lastInstalledVersion=7`, `state=idle`; в логе карточки появились `downloaded` и
   `flashed ok=true`. `flashed`-отчёт уходит с задержкой (очередь `_reports`), поэтому
   в логе он может появиться через несколько секунд после `lastInstalledVersion`.
5. Проверить сервер: `GET /api/target-firmwares` (`latest_devices`) и
   `GET /target-firmwares/log/RP2040/<PROJECT>` — события `downloaded`/`flashed` (`ok=true`).
6. Если одновременно занято (идёт `ota`/`prog` владельцем `prog`): повтор заявки
   сохраняется (`progclient` повторяет), `state` не должен залипать в `flashing`.

## 7. Таймаут/потеря режима (осторожно)

- Безопасно: уменьшить `op_timeout_s` в `/config_state.json` (например 5 с) через
  `POST /fs/upload?path=/config_state.json` или UI, перезагрузить, проверить ручной
  `sys mode prog` → через ~6 с `normal`, затем вернуть `1800`.
- **Реальное прерывание прошивки Pico по таймауту — только с явного разрешения
  пользователя** (частично стёртая flash; восстановление BOOTSEL+USB). По умолчанию
  потерю режима в шагах проверять через L2/код, не ломая реальный Pico.

## 8. Диагностика

- `/prog/flash?path=...` → `423` без текста или `409`: локальная занятость vs чужая
  аренда/режим (`prog status`/терминал).
- `RP2040 not detected (SWD offline)`: проверить пины/питание/GND, `GET /rpico/diag?levels=1`,
  `GET /rpico/diag?rst=50`, `GET /rpico/diag?probe=1` (под auth).
- `Unexpected chip DPIDR` / `Chip not found`: проект/чип в `/project/info` не совпадает
  с подключённым.
- Pico не отвечает после сорванной прошивки: BOOTSEL + USB, залить UF2/восстановить.
- `progclient` не видит обновление: `allowTargetProgUpdate` не выдан, `enabled=0`,
  `serverAddress` не LAN IP, неверный `chip/project` в `/project/info`, карточка на паузе.
