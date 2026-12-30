---
name: esp32-serial-flash
description: Универсальная процедура сборки и прошивки ESP32 (только ESP32, не ESP8266) по COM-порту через PowerShell/PlatformIO: проверка `ver`, выбор env, сборка, firmware-only upload, fallback через esptool 460800, обновление отдельного файла/FS с сохранением настроек, проверка результата. Использовать, когда нужно залить новую прошивку ESP32 по serial/терминалу.
---

# ESP32: прошивка по COM-порту (serial flash)

Только **ESP32**. Для ESP8266 процедура другая (другие toolchain/offset/uploadfs) и здесь
не описана. Параметры (подставить свои): `<ENV>` — env PlatformIO (например
`esp32-rpico-progclient`), `<PORT>` — COM-порт (например `COM4`).

## 0. Жёсткие правила

- **Перед любым обращением к COM-порту остановись и спроси пользователя включить/подключить
  чип** (если пользователь ещё не сказал, что чип включён/подключён). Дождаться явного
  подтверждения. Не открывать порт и не прошивать абы когда.
- Прошивать **firmware-only** (без `uploadfs`), если менялся только код: это сохраняет
  Wi-Fi-конфиги, `secret.json`/auth, `config_*.json`, `macros/*.lua`, `prog_filelist.json`,
  файлы прошивок целевого МК.
- Сборки разных env **не запускать параллельно** (общие `src/version.h`,
  `modules_registry.cpp`, `modules_defines.h`).
- После сборки версия автоинкрементится (`proj_fwbins/<ENV>-FIRMWARE-<ver>.bin`).

## 1. Окружение PowerShell

```powershell
$env:PATH = "$env:USERPROFILE\.platformio\penv\Scripts;$env:PATH"
platformio device list
```

- `platformio.exe` обязан быть в `PATH` (иначе `4_fs_builder.py` падает с `[WinError 2]`).
- Предупреждение `Could not create symlink ... [WinError 1314]` — безобидное (нет прав
  на симлинки), сборку не ломает.
- Если чип на `<PORT>` не виден — не угадывать порт, спросить пользователя.

## 2. Определить текущий env/версию (не прошивать вслепую)

`ver` печатает `Firmware`, `FS`, `Env`. Обязательно `DtrEnable`/`RtsEnable = $true` **до**
`Open()` (иначе CP210x держит ESP32 в сбросе, ввода нет), пауза 2–4 с на загрузку,
`DiscardInBuffer()`.

```powershell
$port = "COM4"   # <PORT>
$p = New-Object System.IO.Ports.SerialPort $port,115200,None,8,one
$p.DtrEnable = $true
$p.RtsEnable  = $true
$p.Open()
Start-Sleep -Seconds 3
$p.DiscardInBuffer()
$p.Write("ver`r`n")
Start-Sleep -Seconds 2
Write-Output $p.ReadExisting()
$p.Close()
```

`Env:` из ответа — текущий env. Если он не совпадает с ожидаемым `<ENV>` — подтвердить у
пользователя, что прошивается правильный чип/сборка.

## 3. Сборка

```powershell
$env:PATH = "$env:USERPROFILE\.platformio\penv\Scripts;$env:PATH"
platformio run -e <ENV>
```

Артефакты: `proj_fwbins/<ENV>-FIRMWARE-<ver>.bin`, `<ENV>-FILESYS-<ver>.bin`,
`.pio/build/<ENV>/firmware.bin`, `littlefs.bin`. Сборка также перегенерирует
`modules_registry.cpp` под выбранный env.

## 4. Прошивка firmware-only

```powershell
platformio run -e <ENV> -t upload --upload-port <PORT>
```

В логе должно быть `Hash of data verified` и `[SUCCESS]`. Если порт занят другим процессом
(монитор/терминал) — закрыть его. При обрыве на скорости 921600 — fallback в §5.

## 5. Fallback: esptool на 460800

Если `platformio upload` не проходит, прошить компоненты напрямую из `.pio/build/<ENV>/`
(разметка `partitions_esp32.csv`: app0 `0x10000`, spiffs `0x2F0000`):

```powershell
$env:PATH = "$env:USERPROFILE\.platformio\penv\Scripts;$env:PATH"
python -m esptool --chip esp32 --port <PORT> --baud 460800 write_flash -z `
  0x1000  .pio/build/<ENV>/bootloader.bin `
  0x8000  .pio/build/<ENV>/partitions.bin `
  0xe000  .pio/build/<ENV>/boot_app0.bin `
  0x10000 .pio/build/<ENV>/firmware.bin
```

Только если это действительно нужно (пользователь согласовал) — залить и FS-образ
`0x2F0000 .pio/build/<ENV>/littlefs.bin` (перезапишет пользовательские файлы; см. §6).
Проверить в логе `Hash of data verified`.

## 6. Обновление отдельных файлов/FS без потери настроек

- Один файл (HTML/JSON/бинарник): `POST http://<DEVICE_IP>/fs/upload?path=/<путь>` с
  `Content-Type: application/octet-stream` и сырым телом (требует Basic auth, если включён;
  в PowerShell `curl.exe -u user:pass --data-binary @file`). Каталог: сначала
  `POST /fs/mkdir?path=/<dir>` (`409` = уже есть).
- Полный образ FS: `platformio run -e <ENV> -t uploadfs --upload-port <PORT>` **только
  осознанно**: сначала сохранить `config_wifi*.json`, `secret.json` (ESP8266),
  `config_*.json`, `prog_filelist.json`, `rpico_cfg.json`, `macros/*.lua`, целевые
  `pico_*.bin` через `GET /fs/download?path=/...` (или бэкап на `otasyncer-server`), затем
  после `uploadfs` восстановить через `/fs/upload`. Если слот Wi-Fi 0 в образе не тот —
  чип уйдёт в AP; Wi-Fi восстанавливается терминалом `wifi set 0 ssid/pass`, `wifi apply`.

## 7. Проверка после прошивки

1. Подождать 2–4 с загрузки, открыть порт с `DtrEnable/RtsEnable = true`, `DiscardInBuffer()`.
2. `ver` — новая версия и ожидаемый `Env`.
3. `sys` / `sys stat` — `Core mode: normal` и `safe: yes`, `idle: yes` (после нового ядра
   с первым тиком `core_state.loop()`), ошибок нет.
4. При необходимости HTTP: `GET http://<DEVICE_IP>/state/info?name=system.mode` (и
   `system.safe`, `system.idle`) — CVT `value|<...>|input`.

## 8. Диагностика

- Порт открылся, но `ver` ничего не выводит / нет эха → не заданы `DtrEnable`/`RtsEnable`
  до `Open()`, или чип в сбросе; переоткрыть порт, дать 3–4 с.
- На CP210x открытие/закрытие COM может дёрнуть DTR/RTS и перезагрузить ESP32 (в логе
  `rst:0x10 (RTCWDT_RTC_RESET)`, `Uptime: 00:00:02`). После serial-сессии перед HTTP-запросами
  подождать ~20–25 с, пока `WiFi: STA connected` и устройство получит IP; при `BootWait` > ~15 с
  в одном сеансе команда может прийти до готовности терминала — надёжнее подождать и
  отправить `sys` повторно/читать вывод циклом.
- Если после serial-сессии HTTP не доступен — это тот же автоперезапуск: подождать
  подключения Wi-Fi (или проверить IP в `sys`), а не менять настройки сети.
- `platformio upload` падает на connect → проверить кабель/порт, другой COM, скорость
  460800 (fallback §5), кнопку BOOT при необходимости.
- `[WinError 2] pio` при сборке → не выставлен `PATH` (§1).
- `Could not create symlink` — предупреждение, не ошибка.
- После `uploadfs` пропал Wi-Fi → AP-режим/`wifi set` (§6).
