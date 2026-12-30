---
name: esp32-ota-server-otaclient
description: Универсальная сквозная OTA-прошивка ESP32 через otasyncer-server + module_otaclient (только ESP32): сборка и подготовка новой версии, запуск/проверка сервера, политика устройства, настройка /otaclient, test/update, наблюдение режима core_state и логов, проверка после ребута. Использовать для обновления ESP32 по сети или живой проверки OTA-клиента.
---

# ESP32: OTA через otasyncer-server + module_otaclient

Только **ESP32** (env ESP32; ESP8266 не охватывается). Параметры: `<ENV>` (например
`esp32-rpico-progclient`), `<DEVICE_IP>`, `<USER>:<PASS>` (если включён HTTP Basic auth;
иначе убрать `-u`), `<SERVER_IP>` (LAN IP ПК с сервером, **не** `127.0.0.1`),
`<MAC>` (MAC устройства из `/devices`).

## 0. Жёсткие правила

- Перед обращением к COM/HTTP/прошивкой — остановиться и спросить пользователя
  включить/подключить чип (если он ещё не подтвердил). Уточнить `<DEVICE_IP>`,
  `<USER>:<PASS>` (если auth включён), доступность `otasyncer-server`.
- Устройство и сервер должны быть в одной сети: с ESP32 недоступен `127.0.0.1`.
- На `otasyncer-server` новый девайс по умолчанию **запрещён к обновлению** — нужно
  явно выставить `allowFwUpdate`/`allowFsUpdate`.
- Прошивку и FS на устройстве не ломать: `uploadfs` через serial не использовать;
  при FS-обновлении помнить про бэкап настроек (сервер умеет snapshot/restore).

## 1. Подготовить новую версию

1. Собрать целевую сборку (последовательно, с `PATH`):
   ```powershell
   $env:PATH = "$env:USERPROFILE\.platformio\penv\Scripts;$env:PATH"
   platformio run -e <ENV>
   ```
   Артефакты: `proj_fwbins/<ENV>-FIRMWARE-<ver>.bin`,
   `proj_fwbins/<ENV>-FILESYS-<ver>.bin`.
2. **Чтобы OTA реально сработала**, версия на сервере должна быть новее установленной на
   устройстве. Сценарий: сначала прошить текущую сборку по serial (skill
   `esp32-serial-flash`), затем пересобрать (`platformio run -e <ENV>` — BUILD/версия
   инкрементятся) и отдать новую сборку серверу. Либо проверить только FS-обновление.
   Осторожно: если у устройства `otaclient.powerOn=true` и на сервере уже лежит более
   новая сборка с разрешённой политикой, обновление начнётся само после подключения Wi-Fi
   (HIL 2026-12-30: устройство само обновилось 0235→0236 через ~20 с после загрузки).

## 2. Сервер

Каталог: `D:\github\avr-fota\otasyncer-server` (единственный репозиторий сервера).

```powershell
cd D:\github\avr-fota\otasyncer-server
python app.py
```

- `config.json`: `host=0.0.0.0`, `port=8080`, `firmware_dirs` включает
  `D:\github\avr-fota\proj_fwbins`; `device_username`/`device_password` — Basic auth
  устройства (для бэкапов/fs-update).
- Проверить манифест (с ПК):
  ```powershell
  Invoke-WebRequest "http://<SERVER_IP>:8080/manifest.json?target=<ENV>&ver=0.0.0.0.0000" -UseBasicParsing
  ```
- Найти устройство: `GET http://<SERVER_IP>:8080/devices` или `/api/devices`
  (при необходимости `POST /api/udp/probe` — UDP broadcast; устройство должно быть онлайн
  и слать телеметрию).
- Выдать политику обновления:
  ```powershell
  Invoke-RestMethod -Method Post -Uri "http://<SERVER_IP>:8080/api/device/<MAC>/update-policy" `
    -ContentType "application/json" `
    -Body '{"allowFwUpdate":true,"allowFsUpdate":false}'
  ```
  Для FS-обновления — `allowFsUpdate:true` (и при необходимости `allowFwUpdate:false`).
  `allowTargetProgUpdate` — отдельная галочка для целевого МК (`module_progclient`).

## 3. Настроить OTA-клиент на устройстве

Проверить текущие настройки:
```powershell
curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/otaclient/info"
```
CVT-ответ: `otaclientaddr|<addr>|input`, `otaclientport|<port>|input`,
`otaclientmanifest|<path>|input`, `otaclienttime|<min>|input`, `otaclienttarget|...`.

Сохранить (POST `/otaclient.html` с form-полями; `otaclientpoweron` — наличие галочки;
`targetEnv` меняется отдельно через `POST /otaclient/target?otaclienttarget=`):
```powershell
curl.exe -s -u <USER>:<PASS> -X POST "http://<DEVICE_IP>/otaclient.html" `
  --data "otaclienttime=5&otaclientpoweron=1&otaclientaddr=<SERVER_IP>&otaclientport=8080&otaclientmanifest=/manifest.json"
```
Проверить снова `/otaclient/info`: `serverAddress` = LAN IP ПК.

## 4. Проверка и запуск обновления

1. Проверка (асинхронно):
   ```powershell
   curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/otaclient/test"
   Start-Sleep -Seconds 3
   curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/otaclient/teststatus"
   ```
   `code`: `2` server unavailable, `3` no updates, `4` update available (`name`, `url`,
   `size`, `md5`), `5` updating.
2. Запуск (кнопка «Update Now»):
   ```powershell
   curl.exe -s -u <USER>:<PASS> -X POST "http://<DEVICE_IP>/otaclient/update"
   ```
   Если нет доступного обновления — `400 No update available`; при занятости — `409 Busy: ...`.
   Для смены сборки целого env на другой: `POST /otaclient/target?otaclienttarget=<ENV2>`,
   затем `/otaclient/test` + `/otaclient/update` (полный цикл FW+FS целевого env).

## 5. Наблюдение во время обновления

- Serial (см. `esp32-serial-flash` / `serial-terminal-test`): `[M_OTACLIENT]`, `[C_OTA]`.
- HTTP-состояние ядра (ожидаем во время загрузки):
  ```powershell
  curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/state/info?name=system.mode"
  curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/state/info?name=system.safe"
  curl.exe -s -u <USER>:<PASS> "http://<DEVICE_IP>/state/info?name=system.idle"
  ```
  Ожидается `ota` (FW) или `fs_update` (FS), `safe=false`, `idle=false`;
  `ota.state` — `upload`/`verify`/`done`/`error`.
- Пока идёт обновление: повторный `sys mode ...`/`/prog/flash` конкурирующая операция →
  `409`/`BUSY`; запись в FS (`/fs/create`, `/fs/upload`) отклоняется (режим long).
  Проверено на HIL (2026-12-30): во время FW-OTA `system.mode=ota`, `system.safe=false`,
  `system.idle=false`; `/fs/create` → `409 BUSY`; `/state/set?name=system.mode&value=4`
  → `ERR_BUSY`; после завершения `/otaclient/update` устройство перезагружается,
  `versionapp` обновляется, `versionfs`/конфиги сохраняются (firmware-only), после ребута
  `mode=normal`, `safe=true`, `idle=true`.
- Важно: `system.safe/idle` публикуются и при смене режима (до `loop()`), поэтому видны
  сразу после старта обновления, даже если загрузка блокирует главный цикл.

## 6. Проверка результата

- После ребута: `ver` по serial или `GET /system/version` — новая версия FW/FS.
- `GET /otaclient/teststatus` — `code=3` (нет обновлений), в логе `[M_OTACLIENT]` нет
  ошибок; `system.mode=normal`, `safe=true`, `idle=true` (после `loop()`).
- Для `fs-update` сервера (`POST /api/devices/fs-update`): статус
  `GET /api/devices/fs-update/status`; снимок настроек — `GET /api/backups`.
- Проверить, что конфиги (`config_*.json`, Wi-Fi, `prog_filelist.json`, файлы на FS) на
  месте; при сбое — бэкап `POST /api/backups/<id>/restore`.

## 7. Диагностика

- `manifest` пустой (`files: []`): устройство не найдено по IP/MAC → проверить `/devices`
  и что IP совпадает; либо политика `allowFwUpdate/allowFsUpdate` не выдана.
- `code=2 Server unavailable`: неверный `serverAddress` (должен быть LAN IP ПК),
  firewall Windows, устройство не в той же сети, сервер не запущен. Проверить с ПК
  `http://<SERVER_IP>:8080/manifest.json?target=<ENV>`.
- `400 Bad Request`/`auth`: неверные `<USER>:<PASS>`; `curl.exe -u` (не путать с
  `Invoke-WebRequest`); проверить `/otaclient/ver` или `/system/version`.
- Обновление не видится: на устройстве версия не старше серверной; пересобрать с новым
  BUILD/версией; проверить `manifest.json?target=<ENV>&ver=<текущая>`.
- Обрыв/ошибка verify: посмотреть serial `[M_OTACLIENT]`/`[C_OTA]`, статус `ota.state`,
  повторить (клиент сам ретраит; `OTACLIENT_MAX_RETRIES=3`).
- FS-обновление сбрасывает пользовательские файлы? Проверить бэкап/restore; не
  использовать `uploadfs` по serial как замену OTA.
