# Архив документации AGENTS.md

> Неактуальная информация: отчёты сессий, «проверено на железе», закрытые дефекты,
> методики проверки. При обычной работе не читать.

## Корневой AGENTS.md — исторические разделы (вырезано 2026-12-17)

## Известные дефекты (требуют исправления)

Незакрытые места, зафиксированные по итогам сессии правок (проверка на
`esp32_electronica7_rgb_macros`, прошивка 0.082.20260912_2233.1530). Считать их
списком задач, а не описанием текущего устройства.

1. **`core_*.save` — «функция сохранения» не реализована для ядер (частично).** По правилу
   «Применение vs сохранение конфига» компонент с resource-bus обязан иметь bus-функцию
   `save`. Сделано для `device_electronica7_rgb` (`e7.save`), `module_veml7700`
   (`veml7700.save`), `device_projection_clock` (`proj_clock.save`), а также в ядре
   `core_ota` (`ota.save`, no-op — сохранять нечего). Компоненты без
   resource-bus (`module_rgb`, `module_lcd-i2c`, `module_ds3231`,
   `device_clock-mech`, `device_mech-ring`) **не имеют** ни `regFunc`, ни функции
   сохранения — их веб-обработчики сохраняют напрямую, из макросов они недоступны.
   Нужно: при добавлении resource-bus любому компоненту сразу реализовывать
   `<namespace>.save` (см. `device_electronica7_rgb::saveNow()` как эталон).
   Масштабирование apply/save на существующие модули — отдельная задача.
2. **`handleSave` сохраняет весь конфиг целиком.** Если макрос изменил значение в
   памяти (без persist), а пользователь затем через веб поменял другое поле и нажал
   Save — макросное значение тоже уйдёт в конфиг. Нужно: сохранять только реально
   изменённые поля (сравнение с загруженным конфигом). Отмечено в коде
   `// TODO: уточнить — сохранять только изменённые поля?`. Сделано для
   `core_wifi` (`/wifi/sysconf`) и `core_ntp`; `core_sys::html_system_Save()` и
   slot-формы `/api/wifi/slot/N` — открыто.
3. **Закрыт:** `core_wifi` guard от цикла `esp_wifi_init` проверен на плате 2026-11-17.
   В `staTick()` при `WIFI_SCAN_FAILED` работает бэкофф (`WIFI_INIT_FAIL_PAUSE_SEC=20`),
   контролируемый `ESP.restart()` на `WIFI_INIT_FAIL_MAX=5`-й неудаче и отсрочка рестарта
   в длительных режимах с абсолютным таймаутом `WIFI_INIT_FAIL_DEFER_MAX_SEC=60`. Методика
   проверки и результаты — ниже, в разделе «Методика проверки `core_wifi` guard».
4. **`module_macros`: refs после сдвига массива `_files`.** `_files` в heap; при
   удалении/переименовании записи сдвигаются копированием (`_files[j] = _files[j+1]`).
   Активный runtime (`chunkRef`/`envRef`/`stateRef`, массив `handlers`) освобождается в
   `unregisterFile()` **до** сдвига, поэтому висячих Lua-refs нет. Проверять при будущих
   доработках массового переименования/удаления.
5. **UI `macros.html` не проверялся в браузере.** Интерактив (перетаскивание
   `.splitter`, независимость чекбоксов `SEL`/`CUR_EDIT`, `indeterminate` чекбокса
   «выделить всё», кнопки start/stop) собран, но вживую не тестировался.
6. **Исправлено:** `desc` заполняется и для остановленных файлов.
   `module_macros` читает `meta{desc=...}` из `.lua` без запуска живого сценария
   (`macroReadScenarioMeta`/`refreshFileMeta`) при старте и после сохранения.
7. **Исправлено:** `config_macros.json` больше не должен получать `created:1`.
   Причина была в том, что файлы, найденные `reconcileList()` до синхронизации NTP,
   получали `now()≈1`; условие «переставить дату» проверяло `created == 0` и не
   срабатывало. Теперь `tickStep()` считает невалидной любую метку меньше
   `MACRO_CREATED_MIN` (2001-09-09) и после NTP проставляет реальную дату.
   Старые `created:1` в конфиге будут исправлены при первом тике после NTP и
   сохранены.

### Методика проверки `core_wifi` guard (`WIFI_SCAN_FAILED` → бэкофф → рестарт)

Цель: убедиться, что при «мёртвом» Wi-Fi-драйвере нет цикла `esp_wifi_init` раз в
секунду, а есть бэкофф `WIFI_INIT_FAIL_PAUSE_SEC` и контролируемый `ESP.restart()`,
который не срабатывает в небезопасных режимах. Проверка требует временного
тестового хука — «естественно» получить `WIFI_SCAN_FAILED` на живой плате нельзя
(потеря точки доступа даёт «0 сетей», а не отказ драйвера).

**Статус: проверено на плате 2026-11-17** (ESCOP32-D0WDQ6, COM4, сборка с
`WIFI_GUARD_TEST` + `DEBUG_CORE_WIFI`). Результаты и подробности — в разделе
«Сессия 2026-11-17: аудит ядра», пункт 1 «Выполнено в коде». Ниже — методика
(сохранена для повторных проверок).

1. **Тестовый хук (только для отладки, в релиз не коммитить).** В `staTick()`
   (`core_wifi_engine.cpp`) сразу после `int st = WiFi.scanComplete();` добавить
   под флагом:
   ```cpp
   #if defined(WIFI_GUARD_TEST)
       st = WIFI_SCAN_FAILED;   // имитация отказа драйвера
   #endif
   ```
   Собрать/прошить с `-D WIFI_GUARD_TEST` (отдельный env или добавить флаг в
   `build_flags`), оставить serial-монитор на 115200.
2. **Ожидаемое поведение без режимной отсрочки.** После старта в режиме `normal`:
   - попытки/ошибки идут не чаще одного раза в ~20 с (`WIFI_INIT_FAIL_PAUSE_SEC`),
     а не раз в секунду;
   - на 5-й подряд неудаче — `[C_WIFI] WiFi init failed 5 times. Restarting.` и
     ребут (виден boot-лог, `Reset reason`);
   - после рестарта хук снова валит скан — проверяем, что это повторяется
     предсказуемо, без `Guru Meditation`/watchdog.
3. **Проверка отсрочки в длительных режимах.** До достижения 5 счётчика перевести
   систему в небезопасный режим:
   `GET /state/set?name=system.mode&value=4` (prog; также `3` = fs_update, `2` = ota).
   Убедиться, что в логе `restart deferred (mode 4)` и рестарта **нет**.
   Вернуть `GET /state/set?name=system.mode&value=1` (normal) — рестарт происходит.
4. **Проверка сброса счётчика.** При успешном скане/подключении счётчик
   сбрасывается: в логе есть `resetWifiFailCounters`, после `GotIP` — `_wifiInitFailCount = 0`.
   Проверить, что после временного успеха счётчик начинается с 1, а не продолжается.
5. **После проверки** удалить блок `WIFI_GUARD_TEST` и пересобрать релизную
   прошивку обоих env. Результат и оставшиеся вопросы (что делать в `test`/`prog`,
   нужен ли fallback в AP) дописать в этот раздел.

### Проверено и исправлено (для контекста)

- Lua OOM при массовом включении макросов: dirty-пересборка по файлам, не более
  `MACRO_PARSE_PER_TICK=2` за тик, лимит авто-повторов `MACRO_PARSE_MAX_RETRY=3`
  (`module_macros_engine.cpp`). Подтверждено на устройстве (heap 124880→72104 без
  `No memory for interpreter`).
- `device_electronica7_rgb::loadFont()` кэширует путь+размер файла — нет спама
  `fopen(...digital7.fnt) failed` при частых apply.
- Разделение apply/save в `device_electronica7_rgb` + bus-функция `e7.save`.
  Подтверждено перезагрузками: `set("e7.effect", ...)` не персистится,
  `call("e7.save")` и веб-`handleSave` персистят.
- Лимит файлов `MACRO_MAX_FILES` = 40; массив `_files` и реестр обработчиков перенесены в heap
  (static `.bss` не влезал в DRAM). Бюджет heap модуля `MACRO_HEAP_BUDGET` = 100 КБ,
  критический порог `MACRO_HEAP_CRIT_PCT` = 95% (кнопка «Валидация макросов» →
  `/macros/heap`). При достижении лимита `reconcileList()` пишет предупреждение в лог.
- Исправлен `created:1` у файлов, найденных до NTP: проверка `created <
  MACRO_CREATED_MIN` (вместо `== 0`) и простановка реальной даты после NTP.
- Устранён `abort()` при открытии `macros.html`: `handleResources` (позже удалён вместе с
  рантайм-каталогом) и `handleList`
  отдавались через `AsyncResponseStream` (без промежуточной `String` и второй копии
  в `send()`); добавлен guard `doc.overflowed()`. `MACRO_MAX_ENTS` снижен 24 → 8
  (освободило ~45 КБ heap; heap на старте ~183 КБ против ~137 КБ).
- JSON-дамп конфига (`[C_JSON]`) в `core_json_engine.cpp` отключён (флаг
  `JSON_DUMP_LOG`, по умолчанию выключен) — печать всего JSON на 115200 блокировала
  main-loop.
- Убрано автоматическое сохранение `config_macros.json` в `tickStep()` (простановка
  `created` после NTP теперь только в памяти). Сохранение конфига — только по
  действию пользователя (web/терминал) или явной bus-функции `save`.
- `core_web/web/GetMarkup.js` больше не перезаписывает `document.body.innerHTML`:
  фрагмент вставляется на месте тега `<markup>` (`replaceWith`). Раньше полная
  пересборка body после `window.onload` уничтожала все обработчики, навешанные
  скриптами страницы (кнопки таблицы, дерево Resources, сплиттер `macros.html`).
- `module_macros`: размер файла кэшируется в `MacroFile.size` (обновляется при
  старте, создании и записи); `/macros/list` не открывает файлы на каждый запрос
  (0.05 с вместо ~0.9 с).

---

## Сессия 2026-11-17: аудит ядра — сделано и что осталось

Аудит `src/core_*` + `src/common` без правок логики модулей. **Решено оставить
пункты 1–3 ниже на новую сессию** (код не менялся), в этом разделе — план и принятые
решения.

### Сделано (16 файлов, сборки `esp32`, `esp8266`, `esp32-ds3231` — SUCCESS)

- `core_terminal/ErriezSerialTerminal.h/.cpp`: `_rxBufferIndex` → `uint16_t`
  (буфер 320 байт, `byte` переполнялся на 255); `isprint((unsigned char)c)`.
- `core_wifi/core_wifi.cpp` + `core_web/FSWebServerLib.cpp`: `if (!_fs) { _fs->begin(); }`
  → `if (_fs)` (было разыменование `nullptr`; `LittleFS::begin()` идемпотентен на
  обеих платформах).
- `common/common.cpp`: `urldecode()` — `size_t` вместо `byte` (бесконечный цикл на
  строках > 255 символов), проверка `t + 2 >= length` перед hex-парой.
- `core_json/core_json_engine.cpp`: `load_jsonDoc()` — лимит размера (1..65535),
  `malloc(size + 1)`, `'\0'`-терминатор, `deserializeJson(doc, buf, size)` (раньше
  читалось за границей буфера), проверка `malloc`/`readBytes`.
- `core_ota/core_ota.cpp/.h/.cpp(engine)`: `updateFileExecute()` отдаёт `500` с текстом
  ошибки (`Update.errorString()` ESP32 / `getErrorString()` ESP8266) и **не** ребутит при
  ошибке; состояние upload (`_otaUploadStarted/_otaUploadErrorOccurred/
  _otaUploadResponseSent/_otaUploadTotalSize`) перенесено из `static` в поля класса;
  исключён двойной `send()` (ответ из body-хендлера + ответ из POST-хендлера) и ложный
  «успех» при пустом теле; `ArduinoOTA.onEnd` не делает повторный `fs->end()`;
  добавлена bus-функция `ota.save` (no-op) — контракт «`res=1` ⇒ `<ns>.save`».
- `core_state/core_state_engine.cpp`: `asyncComplete()` при переполненной `_doneQueue`
  сдвигает очередь (самый старый результат отбрасывается, текущий доставляется);
  `busCoerce()` для `F32` сохраняет дробную часть.
- `core_wifi/core_wifi.cpp`: `snprintf` вместо `sprintf` (`_strWifiN`, `filename`);
  `handle_slot_upload()` проверяет `malloc`, `total == 0`, `index + len <= total`;
  `send_network_configuration_html()` — `_saveIn = -1`, без `wificonf` слот не
  сохраняется и не применяется.
- `core_fs/core_fs.cpp/.h`: `new (std::nothrow)`; `create` для `secret.json` → `403`;
  подвисший upload (оборванный клиент) сбрасывается по чужому запросу/таймауту 60 с,
  больше не блокирует `/fs/upload` до перезагрузки.
- `core_sys/eertos.cpp`: `TimerService()` читает/модифицирует слот под
  `EERTOS_ENTER_CRITICAL_ISR()`; `SetTaskFromISR()` учитывает переполнение в
  `EertosDropped`.
- `core_sys/core_sys.cpp`: при включённой auth пароль обязателен и валидируется всегда
  (`isAdminPassValid`), а не только при изменении.
- `core_ntp/NTPClientLib.cpp`: `setNtpServerName(char*)` — проверка длины + `strncpy`.

### Статус (обновлено 2026-11-17, вторая половина сессии)

**Выполнено в коде:**

1. **`core_wifi` — отложенный рестарт, таймаут 60 с.** `WIFI_INIT_FAIL_DEFER_MAX_SEC`
   (`core_wifi_types.h`), поле `_restartDeferredSince` (`core_wifi.h`). В `staTick()`
   при `_wifiInitFailCount >= WIFI_INIT_FAIL_MAX` и режиме не `normal/init` рестарт
   откладывается не дольше 60 с, затем `ESP.restart()`. Сброс — при успешном скане и
   в `onWiFiConnectedGotIP`. **Проверено на плате** (ESCOP32-D0WDQ6, COM4, сборка с
   `WIFI_GUARD_TEST` + `DEBUG_CORE_WIFI`): после `sys mode prog` в терминале 5-я
   неудача даёт `restart deferred (mode 4)` без рестарта (6-я и 7-я — тоже), через
   63 с — `restart deferred timeout, restarting` и `Reset reason: Software reset`.
   Штатная ветка: при `normal` 5-я неудача даёт `WiFi init failed 5 times. Restarting.`
   и `Software reset`. Хук в релиз не коммитить.
   Для проверки добавлена отладочная команда терминала `sys mode [<name|index>]`
   (`core_sys_terminal.cpp`): без аргумента — текущий режим и список, с аргументом —
   `core_state.requestMode()`.
2. **`handleSave` — только изменённые поля.**
   - `core_wifi/web/wifi.html`: `saveWifiSysConf()` отправляет только «грязные» поля,
     при их отсутствии — «No changes» без POST.
   - `core_wifi.cpp::handle_wifi_sysconf_post()`: все ключи опциональны; пишется только
     изменившееся; без изменений ответ `{"success":true,"changed":false}`.
   - `core_ntp.cpp::html2ntp_configuration()`: пишет в JSON только отличающиеся поля.
   - `core_sys.cpp::html_system_Save()` и slot-формы `/api/wifi/slot/N` не менялись.
   **Проверено на плате** (ESP32-D0WDQ6, COM4, HTTP): POST `/wifi/sysconf` только с
   `{"aptime":N}` меняет в `config_wifi.json` лишь `aptime`; POST `/ntp.html` с
   изменённым только `ntpserver0` меняет лишь `ntp0`. Сценарий «macros меняет
   `busmode` в памяти, затем веб-сохранение другого поля» через HTTP не
   воспроизводим: смена `wifi.mode` по шине штатно вызывает `wifi.save_mode` и
   персистит `busmode` сама.
3. **Терминал модулей.** `module_macros` (коммит `a762a9d`) и `module_veml7700`
   (коммит `38125b2`) переведены на `TerminalRegisterModule` с новой сигнатурой,
   ручные `term.addCommand` и `macroTerminalRegister`/`luxTerminalRegister` удалены.
   У `lux` подкоманд нет (`kLuxCommands = {nullptr}`), `show` не вводился.
4. **`#elif` в ядре** заменён на `#if` с отрицанием предыдущих условий (41 директива,
   ~20 файлов, включая `core_web`, `core_json.h`, `core_fs_engine.h`, `core_ntp.h`,
   `NtpClientLib.h`, `eertos.cpp`). `grep "^\s*#\s*elif"` по `src/core_*`, `src/common`
   — пусто.
5. **Сборка FS на Windows.** `python/4_fs_builder.py`: `get_pio_command()` — сначала
   `shutil.which("pio")`, иначе `sys.executable -m platformio`. Причина `WinError 2`:
   `pio.exe` лежит в `%USERPROFILE%\.platformio\penv\Scripts`, который не в `PATH`.
   Предупреждение `WinError 1314` (symlink) безвредно.
6. **Сборки** `esp32`, `esp8266`, `esp32-ds3231`, `esp32_electronica7_rgb_macros`,
   `esp32-veml7700` — SUCCESS.

**Инцидент сессии:** скрипт замены `#elif` повредил 12 файлов ядра (включая
незакоммиченные правки аудита `core_ota.*`, `eertos.cpp`, `NTPClientLib.cpp`).
Восстановлено реплеем `edit`/`read` из `%APPDATA%`-истории агента (`kilo.db`) и сверено
с `HEAD`. Для будущих массовых правок: сначала `git stash`/коммит, затем скрипт с
проверкой баланса `#if`/`#endif` и выводом в `.new`-файл.

**Пуш модулей — закрыто:** все компонентные репозитории и `otasyncer-server`
синхронизированы с `origin/main` (проверено `git status` 2026-11-19).

**Плата после сессии:** прошита чистым ядром `esp32` (без `WIFI_GUARD_TEST`) с
отладочными флагами; подключается к Wi-Fi (`192.168.88.123`), NTP синхронизируется,
перезагрузок нет. Конфиги возвращены к исходным (`aptime=10`, `busmode=0`,
`ntp0=pool.ntp.org`).

### Не исправлено (низкий приоритет, зафиксировано)

- `core_state::regEnum()` хранит сырые `const char*` из `enumVals` — контракт
  «строки должны жить вечно»; сейчас все вызовы статические, но хрупко.
- `applyValue()` для ресурса `*.mode` с **async** write-функцией не вызывает
  `save_mode` (сейчас все `.mode` sync).
- **Окружение:** `pio` не в `PATH` при запуске из обычной оболочки; перед сборкой
  выставлять `$env:PATH = "$env:USERPROFILE\.platformio\penv\Scripts;$env:PATH"`.

---

## Сессия 2026-12-14: защищённое хранилище (`sysid`/`IDS2`)

Логин/пароль администратора, `secq`/`seca`, имя/серийник и **Wi-Fi слот 0 (SSID+пароль)**
перенесены на ESP32 в защищённую энергонезависимую область — data-раздел `sysid`
(`partitions_esp32.csv`), формат `IDS2` (magic + версия + флаги + CRC32 + TLV).
Область не стирается при OTA-обновлении прошивки и при перезаписи файловой системы.
ESP8266 без изменений: EEPROM `IDS1` хранит только имя/серийник, auth — `/secret.json`.
Формат, флаги и правила миграции — `src/core_sys/AGENTS.md`, раздел «Защищённое хранилище».

### Сделано в коде

- `src/core_sys/secure_store_types.h`, `secure_store_codec.*`, `secure_store.*` (заменили
  `ident_store.*`): TLV `IDS2`, CRC32, чтение legacy `IDS1`, read-modify-write под
  `SysLockGuard`. Флаг `SECURE_FLAG_AUTH_BLOCK` отличает «auth-блок захвачен» от
  «auth включён» (нужен после `auth reset`/`/recover/reset` и для миграции `secret.json`).
- `core_sys`: `loadSecureStore`/`saveSecureStore`; `loadHTTPAuth`/`saveHTTPAuth` (ESP32 —
  хранилище с однократной миграцией `/secret.json` и удалением файла; ESP8266 — файл);
  `loadDeviceIdent` (хранилище — источник истины, самолечение `config_sys.json`);
  `getSecureWifi`/`setSecureWifi`/`secureStoreHasWifi`/`secureStoreStatus`.
- `core_wifi`: `applySecureWifiConfig()` в `begin()` (store → слот 0, лечение зеркала,
  однократный seed из `/config_wifi0.json`); `save_configWifi(0)` пишет пару в store
  только при изменении; дефолтные заглушки вынесены в `WIFI_DEFAULT_SSID`/`WIFI_DEFAULT_PASS`.
- UI: `system.html` — строка «Secure store», `wifi.html` — пометка о зеркалировании
  слота 0; `/system/devconf` и терминал `sys` показывают `Store:`.
- `python/module_registry_gen.py` не менялся: новые файлы входят в `src_filter` каталога.

### Найдено и исправлено попутно

- **`/recover/status` перехватывался `/recover`.** `AsyncCallbackWebHandler::canHandle()`
  считает URI префиксом и для подпутей (`url().startsWith(_uri + "/")`), поэтому
  `/recover` (файловый обработчик) отдавал HTML вместо CVT на `/recover/status`.
  Подмаршруты `/recover/status` и `/recover/reset` теперь регистрируются до `/recover`.

### Проверено на стенде (ESP32 + STM32F411, COM4)

Сборка `esp32-swd-progclient` (`0.005.20261214_2332`), FS перезаписан `-t uploadfs`
(образ с пустым `config_wifi0.json`, т.е. имитация обновления/стирания FS), затем
прошивка обновлена повторно:

- после каждого обновления FS/прошивки `sys`: `Store: IDS2, auth=on, wifi=yes`;
- Wi-Fi слот 0 (`Pokr8-3`) поднялся без восстановления файлов, `/api/wifi/slot/0`
  отдаёт ту же пару; `/config_wifi0.json` вылечен из store;
- `/config_sys.json` вылечен (`esp32_F411`/`D003`), `/secret.json` в FS отсутствует;
- HTTP-auth работает: без креденшелов `401`, с `admin` — `200`; `/recover/status`
  отдаёт `recover_q|PetName`;
- SWD-цель определяется: IDCODE `0x2ba01477` (STM32F411), `/project/chips` — `STM32F411`;
- проект сохранён (`/project/save?progproj=TestF411&progchip=STM32F411` → 200),
  `/project/chipinfo?name=STM32F411` отдаёт JSON чипа (без `name` — `500 No chip name provided`);
- UART-мост (`module_uart2tcp`): TCP `192.168.88.117:3333` непрерывно отдаёт
  `uptime: MM:SS` с F411 (проверено `tools/tcp_test.ps1`); отправка `HELLO<CR><LF>`
  (7 Б) увеличивает `u2t_tx` ровно на 7 — оба направления работают;
- в логе старта на ESP32 остаётся одна строка `... /littlefs/secret.json does not exist,
  no permits for creation` — это `LittleFSImpl::exists()` в `removeHTTPAuthFile()`
  (см. `src/core_sys/AGENTS.md`); файл не создаётся.

**Наблюдение (исправлено 2026-12-16):** `GET /prog/chipstatus` в SWD-субмодуле ранее
всегда отвечал `status|checking|div` (поле `status` вместо `chipstatus`, результат
`onChipCheckComplete` не отдавался). Теперь отдаёт `chipstatus` и результат проверки
(см. «Сессия 2026-12-16: F103 — chipstatus и Erase timeout» ниже).

**Не проверено в этой сессии:** автоматическая прошивка F411 через `module_progclient`
(цикл `downloaded`/`flashed`). Причины: у `module_progclient` не задан `serverAddress`
(`enabled` выкл.), `otasyncer-server` не запущен и карточки `STM32F411/TestF411` нет;
готового бинарника `dirtos_stm32f411_v2` нет (нет `.bin/.hex/.elf`, нет arm-toolchain),
а единственный готовый `.bin` — старый `dirtos_stm32f411` v1 (`12960` Б) без UART-вывода:
его прошивка затёрла бы стендовую v2-прошивку и сломала демо `uptime:` без возможности
восстановления. SWD-линк, определение IDCODE и `/project/chipinfo` проверены.

### Тесты и сборки

- L1/L2 `tests/core/core_sys` — 33 PASS (включая `test_secure_codec_*`, `test_secure_store_*`).
- L3: `TestCore32`, `TestCore8266` — SUCCESS; `esp32-swd-progclient` — SUCCESS + upload.
- L4 (`test_sys_api.py`) ожиданий по `secret.json` не содержит; `/recover/status` покрыт.

### Сессия 2026-12-15: HIL смены Wi-Fi/auth и переживание `uploadfs`

- **Исправлен баг `core_wifi_terminal.cpp`:** `wifi set 0 ...` писал только
  `/config_wifi0.json` в обход `save_configWifi(0)` и не обновлял store. Теперь после
  `slotSave()` для слота 0 на ESP32 вызывается `core_sys.setSecureWifi()` (пустой/дефолтный
  SSID в store не пишется, как и в `save_configWifi(0)`).
- **HIL** (ESP32, COM4, `esp32-swd-progclient` `0.006.20261215_0007.0082`; содержимое
  `sysid` дампилось `esptool read_flash 0x3FE000 0x400` и разбиралось как TLV `IDS2`):
  - терминал `wifi set 0 pass TermPass999` → в `sysid` `wpass=TermPass999`; после перезагрузки
    зеркало `/config_wifi0.json` вылечено из store (старая пара перезаписана);
  - веб `GET /system/savewwwauth` (`admin/Admin12345` → `admin2/NewAdmin123`) → перезагрузка,
    новые креды `200`, старые `401`; в store `user=admin2, pass=NewAdmin123`;
  - веб `POST /api/wifi/slot/0` → в store `wpass=WebPass777`; после `-t uploadfs` (в образе
    FS `config_wifi0.json` = `83pokr83`) store сохранил `admin2/NewAdmin123` и `WebPass777`,
    после загрузки зеркало вылечено в `WebPass777`, OTA-пароль `NewAdmin123`;
  - восстановление через терминал (`wifi set 0 pass 83pokr83`, `wifi connect 0`,
    `auth user admin`, `auth pass Admin12345`) вернуло исходный `IDS2` (identity, auth,
    `secq/seca`, Wi-Fi `Pokr8-3/83pokr83`) и HTTP-доступ `admin/Admin12345` (новые — `401`).

### Сессия 2026-12-15: HIL `module_progclient` + `otasyncer-server` (4 карточки, 4 цели)

- Стенд: `otasyncer-server` на `192.168.88.154:8080`, 4 ESP32 (`esp32-isp-progclient`
  ATmega328P/`TestOlolo`, `esp32-swd-progclient` STM32F103C8/`F103Test` и
  STM32F411/`F411Test`, `esp32-rpico-progclient` RP2040/`PicoTest`); `pytest tests` — 14 PASS.
- Пройдено: манифест/политика `allowTargetProgUpdate`, скачивание+MD5 (`downloaded`),
  auto_ingest (стабильность/MD5-дедупликация), `checkOnBoot`, периодическая проверка (20 с),
  autoFlash, `keepVersions=1/2`, чистка FS и `prog_filelist.json`; прошивка всех 4 целей
  (`prog_status=ok`): ATmega328P `.bin/.hex` v3–v5, RP2040 `.bin` v1–v2 (~6 с),
  STM32F103C8 `.bin` v2, STM32F411 `.bin` v2 (48.2 с, 0.43 КБ/с).
- SWD (`src/module_program/submodule_swd/swd.cpp`): добавлен `swd_recover_line()` (line reset
  + `DP_ABORT=0x1e`) в ветки ошибок `swd_transfer()`/`swd_transfer16()`: ранее после сбоя
  `DP_RDBUFF` все AP-транзакции шли как `0 0 0` → `Flash write error at 0x08000000`.
- Найденные дефекты (не исправлялись, внесены в `C:\Users\Sam\Desktop\avr-fota - что осталось.md`):
  1) `module_progclient::markInstalled` передаёт в `reportEvent("flashed", ...)` ссылку на
     `pendingFlashFile`, которая обнуляется до отправки → сервер получает пустой `filename`
     и отвечает 400 (успешные `flashed`-события теряются во всех сборках);
  2) retry-спам `flashed ok=false`/состояния error при `autoFlashRetryMax=0` и
     `autoFlashRetry=false` (дедупликация включает `prog_date`/`prog_time`);
  3) HEX-ветка `flashStep()` в `submodule_swd` не сбрасывает task watchdog (F103 `.hex`
     104 КБ — минуты и `Task watchdog` reset);
  4) `_target_ingest_candidate` при равных `mtime` выбирает `.hex` вместо `.bin` (ломает
     RP2040, которому нужен только `.bin`).
- Документация обновлена: `src/module_program/AGENTS.md`, `src/module_progclient/AGENTS.md`
  (env-состав из трёх сборок), `otasyncer-server/AGENTS.md`, этот файл и Desktop-файл плана.

### Сессия 2026-12-15 (вечер): починка SWD F103 и HIL-доделка

- **SWD `submodule_swd/swd.cpp`:** `DP_RDBUFF` после posted AP-записи на STM32F1 штатно
  отвечает одним `ack=2 (WAIT)` и проходит на ретрае. Ошибкой был `swd_recover_line()`
  (line reset) на WAIT (цель уходила в `ack=7`) и debug-принт на каждый WAIT (625 КБ лога
  на 71%, замедление ~5×). WAIT вынесен в отдельную ветку (`swd_write(0,32); return false`
  без line reset), `swd_recover_line()` с `DP_ABORT=0x1e` остался для FAULT/parity.
- **`prog_swd.cpp` unhalt:** `stm32Fx_unhalt()` писал `SWD_UNHALT` в `DEMCR` вместо `DHCSR`
  → `C_HALT` не снимался, ядро после `SYSRESETREQ` оставалось в halt. Исправлено; после
  reset `DHCSR=0x03010000` (`S_HALT=0`).
- **HEX-прошивка:** `flashStep()` переведён на кооперативный постраничный парсер Intel HEX
  (`stm32_hex_flush_chunk()`, шаг EERTOS на страницу) — main loop/HTTP не блокируются,
  WDT не срабатывает. `stm32f1_unlock_erase_flash()` возвращает `bool` и при таймауте 2 с
  даёт ошибку `Erase timeout`.
- **HIL F103 (`0.008.20261215_2324.0137`):** `/prog/flash` `.bin` — 39 с, `.hex` — 40 с
  (0.93 КБ/с), оба `prog_status=ok`; смена пары + `/progclient/check` и периодический
  autoFlash (check через 58 с, цикл 100.7 с) — `downloaded` + `flashed ok=true` с
  корректным `filename` дошли, `prog_date` обновился, `lastInstalledVersion=3`.
  Дефекты 1–3 закрыты; дефект 4 (`_target_ingest_candidate`, `.bin` при равном mtime) —
  `otasyncer-server` `ca2aa3c`, pytest 15 PASS. Сервер запущен на 8080.
- **Коммиты:** `module_program` — `3658408`, `4cf6100`; `module_progclient` — docs/HIL.
- **F411 (2026-12-15, вечер):** стенд на COM4 получил DHCP `192.168.88.114`, прошивка ESP32
  `0.009.20261215_2334.0141`; `/prog/flash` `STM32F411-F411Test-2.bin` — 34 с, 0.59 КБ/с,
  `prog_status=ok`, `post-reset DHCSR=0x03010000` (`S_HALT=0`); периодический autoFlash
  (check через 60 с, цикл 99 с) — `downloaded` + `flashed ok=true` с корректным `filename`,
  `prog_time=34684` мс, пара `STM32F411/F411Test`, `state=idle`.
- **ATmega328P (2026-12-15, вечер):** стенд на COM4, DHCP `192.168.88.113`, прошивка ESP32
  `0.010.20261215_2339.0143`; `/prog/flash` `Atmega328P-TestOlolo-5.bin` — 3.5 с,
  `prog_status=ok`; периодический autoFlash дважды подряд — check через 52/43 с, цикл
  58.5/49.3 с, `downloaded` + `flashed ok=true` с корректным `filename`, `prog_time=3597/3562` мс,
  `state=idle`, `lastInstalledVersion=5`, пара `ATmega328P/TestOlolo`.
- **STM32F411 HEX (2026-12-15, вечер, продолжение):** `STM32F411-F411Test-1.hex`
  (56 459 Б) загружен в FS стенда через `POST /fs/upload` и прошит `/prog/flash` —
  100 %, 35.9 с, 0.57 КБ/с, `prog_status=ok`, `prog_time=35891` мс,
  `post-reset DHCSR=0x03010000`; бинарный эквивалент совпадает с v2 `.bin` (20 040 Б,
  MD5 `e479736b69a1e5f13b9dc690ef9e7597`). В FS остаются оба файла, `state=idle`.
- **ATmega328P HEX (2026-12-15, вечер, продолжение):** `Atmega328P-TestOlolo-4.hex`
  (18 255 Б) загружен в FS стенда через `POST /fs/upload` и прошит `/prog/flash` —
  100 %, 4.3 с, `prog_status=ok`, `prog_time=4059` мс; бинарный эквивалент совпадает с
  v5 `.bin` (6482 Б, MD5 `9a7c4c470920e52e40d976ed75b2af70`). Стенд возвращён на
  `Atmega328P-TestOlolo-5.bin` (`prog_status=ok`, 3516 мс, `is_last_success=true`).
- **Отложенный дефект ISP (задокументирован):** редкая транзиентная
  `Chip offline - unable to read signature` на ATmega328P (один промежуточный цикл
  autoFlash; повторные ручные/авто-циклы и HEX-проверка прошли). Локализация отложена
  на следующую сессию; наблюдение и план разбора — Desktop `avr-fota - что осталось.md`.
- **Осталось:** host-тесты ядра `tests/scripts/run_core.sh` перед релизом (все 4 стенда
  прошли HIL; офлайн-целей нет), локализация редкой `Chip offline` на ATmega — следующая сессия.


### Сессия 2026-12-16: F103 — chipstatus и Erase timeout

- **SWD `GET /prog/chipstatus` (исправлено):** `submodule_swd/submodule_swd.cpp` —
  ответы в поле `chipstatus` (`busy`/`checking`), после `onChipCheckComplete` в пределах
  `CHIP_STATUS_TIMEOUT` отдаётся кэш: `chipstatus|connected|div` + `chipid|0x...|div`
  либо `chipstatus|disconnected|div` + `chipid|0|div`; при устаревании кэша проверка
  запускается заново. HIL F103 (`192.168.88.116`): первый запрос —
  `chipstatus|checking|div`, далее `chipstatus|connected|div`, `chipid|0x1ba01477|div`.
- **`Erase timeout` STM32F1 (воспроизведено искусственно):** временный хук
  `SWD_ERASE_TIMEOUT_TEST` в `stm32f1_flash_busy()` (возвращает `true`, удалён после
  теста). `/prog/flash` `/STM32F103C8-F103Test-3.bin`: `200 ok`, затем
  `progStatus|error`, `progTime|3239|div`, `progError|Erase timeout|div`; filelist —
  `prog_status=error`, `prog_error_stage=FLASH_WRITE`, `prog_error_percent=0`; цель
  отпущена (`halt/unhalt/rst` в `FLASH_DONE`).
- **Возврат в штатный режим:** хук удалён, чистая прошивка
  `0.011.20261216_0012.0145` (env `esp32-swd-progclient`); `/prog/flash` v3 `.bin` —
  100 %, 39.7 с, 0.96 КБ/с, `prog_status=ok`, `post-reset DHCSR=0x03010000`,
  `state=idle`, `lastInstalledVersion=3`.
- **RP2040 регресс (COM4, `192.168.88.115`, прошивка `0.011.20261216_0016.0146`,
  env `esp32-rpico-progclient`):** `/prog/flash` `RP2040-PicoTest-6.bin` — 100 %,
  7.1 с, `prog_time=6306` мс, 2.31 КБ/с, `prog_status=ok`; `done: ok, 13764 bytes,
  5961 ms` (verify/reset), `state=idle`, `lastInstalledVersion=6`,
  `/progclient/check` — up-to-date, ошибок нет.


### Сессия 2026-12-17: module_uart2tcp — гонки, сброс буферов, term.min.js

- **Конкурентность (`module_uart2tcp_engine.cpp`):** доступ к ring-буферам, счётчикам и
  `_lastActivityMs` из `loop()` (Core 1) и `wsEvent()` (`async_tcp`, Core 0) закрыт
  `SysLockGuard`; `_uart.read/write`, `_tcp.read`, `send(MSG_DONTWAIT)`, `_ws.client/binary`
  вынесены вне лока; WS-коммит `_rxTail` — только при совпадении `_session/_wsClientId`.
- **Сеанс:** при старте TCP/WS сбрасываются оба ring-буфера, `_rxBytes/_txBytes` и FIFO UART
  (TCP — в `tcpAccept()`, WS — через `_flushUartReq` в начале `loop()`); добавлен
  `core_wifi.notifyApClientActivity()` в `tcpAccept()`. Закрытие сеанса обнуляет счётчики;
  `WS_EVT_DISCONNECT` сбрасывает `_lastPublishMs = 0`. При отсутствии сеанса UART
  дренируется без записи в ring; переполнение `_rxRing`/`_txRing` учитывается в `_dropped`.
- **Прочее:** `handleSave()`/`saveNow()` не дублируют `SetTask`; idle-таймаут — 64-битное
  произведение; удалено неиспользуемое поле `U2tWsGate::_deny`; в
  `module_uart2tcp.ini` возвращён env `esp32-uart2tcp-macros` (наследует `env:esp32_macro`);
  include guard'ы/`DEBUGUART2TCP` переведены на `#if`/`#endif` без `#elif`/`#else`/`#ifdef`.
- **Веб-терминал:** удалены `xterm.min.js`, `xterm.min.css`, `addon-fit.min.js` (~495 КБ);
  добавлен `web/term.min.js` (4 306 Б) — `window.Terminal` + `window.FitAddon` с поддержкой
  `\r`-перезаписи с ANSI-цветами, SGR, `\x1b[2J`, `\x1b[K`, ввода/вставки и `scrollback`.
  Суммарный объём `src/module_uart2tcp/web/` уменьшился с 516 871 Б до 26 346 Б.
- **Документация:** создан `src/module_uart2tcp/README.md`, обновлены `AGENTS.md` модуля,
  `HIL_TESTING.md` и этот файл.
- **Сборки (последовательно):** `esp32-uart2tcp`, `esp32-uart2tcp-isp`,
  `esp32-uart2tcp-swd`, `esp32-uart2tcp-rpico`, `esp32-uart2tcp-macros` — SUCCESS.


### Сессия 2026-12-17: имена проектов `-`/`_`, карточки target-firmwares

- **`module_progclient/web/project.html`:** имя проекта 1–10 символов `[A-Za-z0-9_-]`
  (добавлены дефис и подчёркивание); пробелы/спецсимволы удаляются при вводе и сохранении;
  лимиты длины не менялись (`PROJECT_NAME_MAX_LEN=16` в прошивке, `TARGET_PROJECT_MAX_LEN=16`
  и имя файла ≤30 на сервере). Прошивка не пересобиралась.
- **`otasyncer-server`:** project-валидация допускает `[A-Za-z0-9_-]` (chip — по-прежнему
  `[A-Za-z0-9_]`); тесты дополнены (23 PASS); сохранение auto-ingest сбрасывает статус/снимок
  и немедленно будит daemon-поток; переименование проекта сразу обновляет project на
  онлайн-программаторах (`GET /project/save`, затем `/progclient/check` при enabled) и
  возвращает `device_updates`; UI сохраняет статус операций после перерисовки карточек.
- **Живая проверка:** новый `project.html` залит через `/fs/upload` на все 4 программатора
  (`192.168.88.116`, `.114`, `.115`, `.117`); переименование карточки RP2040
  (`ololo_rp20` → `ololo-rp20` → обратно) сразу применилось на `192.168.88.115`;
  auto-ingest save применился мгновенно (статус обновлён сразу, файл подхвачен после
  штатной проверки стабильности).
- **Документация:** обновлены `src/module_progclient/AGENTS.md`,
  `otasyncer-server/AGENTS.md` и этот файл.


### Сессия 2026-12-17: STM32F411 через progclient — deadlock systemLock/AsyncTCP

- **Симптом:** при прошивке STM32F411 через `module_progclient` (сервер `otasyncer-server`)
  с открытой страницей `/project.html` ESP32 падал по `Task watchdog` (`async_tcp`) на 5–50 %
  прошивки; после перезагрузки авто-повтор получал `ack=4/7` и
  `Flash write error at address 0x08000000` до сброса/перезагрузки STM32. Ручная прошивка
  через `/prog.html` в те же моменты проходила; после сброса цели «чудом» проходила и
  клиентская прошивка.
- **Причина:** `loop()` держит `systemLock` на время `TaskManager()`; `flashStep()` под
  этим локом выполнял блок записи 1024 Б (~1.5 с) и mass erase (~3 с). Задача `async_tcp`
  с HTTP-запросом (`/progclient/status`) блокировалась на `systemLock`, очередь событий
  AsyncTCP (32) переполнялась, lwIP tcpip-поток вставал в `xQueueSend(..., portMAX_DELAY)`;
  последующий `request->send()` → `tcpip_api_call()` бесконечно ждал tcpip-поток →
  deadlock и WDT-сброс посреди прошивки.
- **Исправлено:** в `src/module_program/submodule_swd` шаг записи ограничен 64 Б
  (`SWD_FLASH_CHUNK_MAX`), mass erase разбит на `FLASH_ERASE_START`/`FLASH_ERASE_WAIT`
  (`stm32f4_mass_erase_start/finish`, `stm32f1_erase_start`), добавлен `stm32Fx_rst()` перед
  стартом (восстановление цели после прерывания), ожидание power-up ACK DP в
  `stm32Fx_abort_all()`, `stm32Fx_halt()` — 3 попытки, проверка ACK в `swd_recover_line()`.
  В `src/module_progclient` убран повторный спам `lastError` в error-состоянии
  (`setErrorOnce` только при новой ошибке).
- **HIL (COM4, `192.168.88.114`, env `esp32-swd-progclient`):** два цикла подряд через
  сервер (v8/v9, `.bin` 20 372 Б) при активном опросе `/progclient/status`: 100 % за ~36.5 с,
  `prog_status=ok`, `state=idle`, `flashed ok=true`, без `task_wdt`. Сборки
  `esp32-swd-progclient` и `esp32-swd` — SUCCESS. Сервер `otasyncer-server` запущен на `:8080`.
- **Документация:** обновлены `src/module_program/AGENTS.md`,
  `src/module_progclient/AGENTS.md` и этот файл.



## src/module_progclient/AGENTS.md — исправленные дефекты и HIL-отчёты

## Исправленные дефекты (HIL 2026-12-15, вторая сессия)

- **Успешный `flashed`-отчёт не доходил на сервер** — исправлено. `markInstalled()` теперь
  копирует имя в локальную `String name` до очистки `_config.pendingFlashFile` и использует
  `name` для `lastInstalledFile`, `reportEvent("flashed", ...)` и отладки. HIL: RP2040
  `RP2040-PicoTest-6.bin` — сервер получает `flashed ok=true` с корректным `filename`
  (`POST /api/target-firmwares/report` → 200).
- **Retry-спам при ошибке прошивки** — исправлено:
  - ключ дедупликации отчётов не содержит `prog_date`/`prog_time` и текста ошибки:
    `<pendingFlashFile>|error` (ветка `prog_status=error` и ветка «flash start failed»);
  - добавлен `setErrorOnce()` — повторная установка того же `state=error`/текста не пишет
    в шину/serial; для `prog_status=error` он вызывается только при новой ошибке
    (`key != _lastFlashReportKey`), иначе на каждом тике poll статуса текст ошибки
    перезаписывался и `state=error` спамился в лог (наблюдение 2026-12-17);
  - между попытками прошивки после ошибки выдерживается пауза
    `max(checkIntervalSec, PROGCLIENT_MIN_FLASH_RETRY_MS)` (`_nextFlashAttemptMs`), чтобы
    цель не долбилась в цикле каждые 2–3 с.
  HIL (F103, chip mismatch `STM32F411`/`RtTest2` при `autoFlashRetryMax=0`): за 25 с ровно
  один `flashed ok=false`; при `autoFlashRetry=false` новых отчётов нет,
  `lastError="auto-flash retry disabled"` (без повторов).
- **Повторное скачивание уже прошитого файла не прошивало его** — исправлено в
  `module_program` (`filelist_AddEntry()` сбрасывает `prog_status`/`prog_date`/`prog_time`/
  `prog_error*`/`prog_speed` при повторной регистрации файла). HIL (RP2040): после смены
  пары chip/project v6 скачан заново и прошит реально — `prog_date` 21:54:07 → 22:14:56,
  `prog_time=6205` мс, `prog_speed=2.32` КБ/с, `prog_status=ok`.
- **HEX + Task watchdog (F103):** исправлено в `module_program` (`submodule_swd`):
  HEX-ветка `flashStep()` переведена на кооперативный постраничный парсер
  (`stm32_hex_flush_chunk()`), main loop/HTTP не блокируются, `esp_task_wdt_reset()`
  на страницу. HIL F103 `STM32F103C8-F103Test-1.hex` (104 392 Б / 37 084 Б бинарь):
  100%, 40 с, 0.93 КБ/с, `prog_status=ok`, HTTP-прогресс отвечает.

HIL 2026-12-15 (вечер, F103 после починки SWD): смена пары `STM32F103C8/F103Test` →
`F103Tmp` → возврат, затем `/progclient/check` — файл `STM32F103C8-F103Test-3.bin`
скачан заново (событие `downloaded`), прошит за 39.8 с (`prog_status=ok`,
`prog_time=39777`), на сервер дошёл `flashed ok=true` с корректным `filename`
(дефект 1), `prog_date` обновился (повторное скачивание/перепрошивка), `state=idle`,
`lastInstalledVersion=3`. Промежуточная проверка скрипта «пары»: после возврата пары
старый `state=error` (`manifest HTTP -1`) сам не сбрасывается до очередного
`checkIntervalSec`/`/progclient/check` — для немедленной проверки вызывать
`/progclient/check`.
Проверка периодического цикла **без** ручного `/progclient/check` (F103, `checkIntervalSec=60`):
после смены пары и возврата очередная проверка сработала через 58 с, далее
`downloading` → `flashing` → `idle` за 100.7 с; `downloaded` и `flashed ok=true` дошли,
`prog_date` обновился (`prog_time=39623` мс), `lastInstalledVersion=lastDownloadedVersion=3`.

HIL 2026-12-15 (вечер, ATmega328P, ESP32 `0.010.20261215_2339.0143`, DHCP
`192.168.88.113`): `/prog/flash` `Atmega328P-TestOlolo-5.bin` — 100%, 3.5 с,
`prog_status=ok`; периодический autoFlash (без ручного check, `checkIntervalSec=60`)
дважды подряд: check через 52/43 с, download → flash → `idle` за 58.5/49.3 с,
`downloaded` и `flashed ok=true` с `filename=Atmega328P-TestOlolo-5.bin` дошли
(`report flashed ... HTTP 200`), `lastInstalledVersion=5`, `prog_time=3597/3562` мс.
Один промежуточный цикл дал транзиентную `Chip offline - unable to read signature`
(повторный запуск прошёл; retry-политика `autoFlashRetryMax=1` отработала как ожидается);
дефект не локализован и отложен на следующую сессию (наблюдение/план — Desktop-файл).
HEX на ATmega328P (2026-12-15, продолжение): `Atmega328P-TestOlolo-4.hex` загружен в FS
через `POST /fs/upload` и прошит ручным `/prog/flash` — 100%, 4.3 с, `prog_status=ok`,
`prog_time=4059` мс; бинарный эквивалент совпадает с v5 `.bin` по MD5; стенд возвращён
на `Atmega328P-TestOlolo-5.bin` (`prog_status=ok`, 3516 мс, `is_last_success=true`).
HEX на STM32F411 (2026-12-15, продолжение): `STM32F411-F411Test-1.hex` (56 459 Б)
загружен в FS через `POST /fs/upload` и прошит ручным `/prog/flash` — 100%, 35.9 с,
0.57 КБ/с, `prog_status=ok`, `prog_time=35891` мс, `post-reset DHCSR=0x03010000`;
бинарный эквивалент совпадает с v2 `.bin` по MD5 (`e479736b...`, 20 040 Б), стенд
в `state=idle`, `lastInstalledVersion=2`.

HIL 2026-12-15: полный цикл (манифест → download → MD5 → flash → локальные статусы/FS)
пройден на ATmega328P, STM32F103C8, RP2040 и STM32F411; на RP2040 проверены periodic-check
(20 с), auto_ingest и `keepVersions=1`; на ATmega328P — `checkOnBoot`, `keepVersions=2→1`,
`auto_ingest` hex/bin. Детали и будущие исправления — Desktop `avr-fota - что осталось.md`.

HIL 2026-12-17 (STM32F411, `192.168.88.114`, env `esp32-swd-progclient`): deadlock при
прошивке через `progclient` при открытой странице (опрос `/progclient/status`) — причина в
`module_program` (`flashStep` под `systemLock` переполнял очередь AsyncTCP), исправлено там
(см. `../module_program/AGENTS.md`, HIL 2026-12-17). После фикса два autoFlash-цикла подряд
(v8/v9, `.bin` 20 372 Б): `downloaded` → `flashing` → `idle`, `prog_status=ok`, ~36.5 с,
`flashed ok=true`, `installed`, без `task_wdt`.

## src/module_uart2tcp/AGENTS.md — проверено на железе

## Проверено на железе (2026-11-26)

Стенд `esp32-uart2tcp` (ESP32-WROOM, мост в сети, `http://192.168.88.116`) + Raspberry Pi Pico
(`rp2040_dirtos`, UART0 GP0/GP1, 115200 8N1):

- WS-терминал: `uptime: MM:SS` идёт непрерывно; введённые символы появляются на SSD1306 цели
  (эхо UART, page 2) — оба направления работают.
- TCP: поток `uptime` читается PuTTY (`Connection type = Raw`); строки, отправленные в TCP,
  доходят до UART (`TX bytes` растёт ровно на длину отправленного) и видны на дисплее цели.
- Ввод в PuTTY в режиме **Telnet** не отправляется (копится до Enter) — для проверки
  использовать Raw или `tools/tcp_test.ps1`. Строка эха на цели очищается по `\r`/`\n`.

Методика остальных стендов (F103, F411, ATmega328P) и диагностика — `HIL_TESTING.md`.

## src/module_program/AGENTS.md — HIL-отчёты и закрытые дефекты

### HIL-логи submodule_swd / submodule_isp

HIL 2026-12-15 (вторая сессия, исправлено): **повторная инициализация SWD-пина ломала обмен.**
`swd_gpio_init()` переводит `SWDPIN_DATA` в `INPUT_PULLUP`, но не сбрасывал `turn_state`.
Второй `swd_init()` (в `flashStep` → `stm32Fx_begin`) видел `turn_state=1` («линия уже
выход»), `swd_write()` не вызывал `swd_turn(1)` — данные не выдавались на линию, IDCODE
читался «мусорным» (`0x079905ae`, `0x647b2fe4`), а все AP-записи шли как `0 0 0`.
Исправлено: `turn_state = 0;` в начале `swd_gpio_init()`. Дополнительно `swd_init()`
инициализирует `idcode = 0` и возвращает 0 при неудачном чтении (раньше возвращалось
неинициализированное значение стека, из-за чего `flashByPath` уходил в ветку
`Chip '<name>' not found in swd_cfg.json (IDCODE=0x...)` вместо `Chip offline`).
Лог после фикса: `swd_init` → `idcode: 1ba01477` (дважды), `1 DP Write ...` вместо `0 ...`.

HIL 2026-12-15: STM32F411 (`STM32F411-F411Test-2.bin`, 20 040 Б) прошит через `/prog/flash`
с `prog_status=ok`, `lastInstalledVersion=2`, 48 179 мс, 0.43 КБ/с; STM32F103C8 `.bin`
(37 084 Б) прошит (`prog_status=ok`), `.hex` 104 КБ прошивался минуты с `Task watchdog`
reset (см. известные проблемы).

HIL 2026-12-15 (вечер, F103): **исправлен `stm32Fx_unhalt()` — писал `SWD_UNHALT` в
`DEMCR` (0xe000edfc) вместо `DHCSR` (0xe000edf0).** Из-за этого `C_HALT` не снимался и
после `SYSRESETREQ` ядро оставалось в halt («выполнение кода зависает»). После исправления
`DHCSR` после reset читается как `0x03010000` (`S_HALT=0`). Также убран debug-принт на
каждый WAIT (он заливал serial и замедлял прошивку в ~5 раз: 625 КБ лога на 71%).
Проверено: `/prog/flash` F103 `.bin` v3 — 100%, `prog_status=ok`, ~39 с, 0.94–0.96 КБ/с;
после смены пары chip/project и возврата — повторное скачивание + autoFlash `ok`,
успешный `flashed ok=true` с `filename=STM32F103C8-F103Test-3.bin` дошёл на сервер,
`prog_date` обновился, `prog_time=39777` мс. `swd_init` оба раза читает `0x1ba01477`.
Дополнительно (F103, вечер): **HEX-ветка `flashStep()` переведена на кооперативный
потоковый парсер** (постранично в FLASH_WRITE, `stm32_hex_flush_chunk()`, промежуточные
чанки через `stm32fX_write_bank`, `esp_task_wdt_reset()` на страницу) — раньше
`hexFileParseStreamWrite()` выполнялась целиком в одном шаге EERTOS, main loop/HTTP
блокировались, `async_tcp` ловил `Task watchdog`. HIL: `STM32F103C8-F103Test-1.hex`
(104 392 Б текст / 37 084 Б бинарь) — 100%, 40 с, 0.93 КБ/с, `prog_status=ok`, HTTP/прогресс
отвечают. `stm32f1_unlock_erase_flash()` теперь возвращает `bool` и при таймауте 2 с
даёт ошибку `Erase timeout` (FLASH_INIT/FLASH_WRITE, `ERR_ERASE` в legacy-пути).
Периодический autoFlash (без ручного `/progclient/check`): после смены пары и возврата
check сработал через 58 с, download → flash → `idle` за 100.7 с, `flashed ok=true`
и `downloaded` дошли, `prog_date` обновился (`prog_time=39623` мс).
HIL F411 (устройство на COM4, DHCP `192.168.88.114`, прошивка ESP32 `0.009.20261215_2334.0141`):
`/prog/flash` `STM32F411-F411Test-2.bin` — 34 с, 0.59 КБ/с, `prog_status=ok`,
после reset в лог выводится `post-reset DHCSR=0x03010000` (`S_HALT=0`, unhalt корректен);
периодический autoFlash — check через 60 с, download → flash → `idle` за 99 с,
`downloaded` и `flashed ok=true` с `filename=STM32F411-F411Test-2.bin` дошли,
`prog_date` обновился (`prog_time=34684` мс).
HIL F411 HEX (2026-12-15, продолжение): `STM32F411-F411Test-1.hex` (56 459 Б) загружен
в FS через `POST /fs/upload` и прошит `/prog/flash` — 100 %, 35.9 с, 0.57 КБ/с,
`prog_status=ok`, `prog_time=35891` мс, `post-reset DHCSR=0x03010000`; бинарный
эквивалент совпадает с v2 `.bin` (20 040 Б, MD5 `e479736b69a1e5f13b9dc690ef9e7597`).
HIL F103 (2026-12-16): `GET /prog/chipstatus` исправлен — поле `chipstatus` и результат
`onChipCheckComplete`: `checking` на время EERTOS-проверки, затем (в пределах
`CHIP_STATUS_TIMEOUT`) `connected`/`disconnected` + `chipid|0x...|0`; `busy` при
прошивке. Проверено на F103: `chipstatus|connected|div`, `chipid|0x1ba01477|div`.
Искусственный `Erase timeout`: временный хук `SWD_ERASE_TIMEOUT_TEST` в
`stm32f1_flash_busy()` (удалён после теста, в релиз не входит); `/prog/flash` —
`200 ok`, затем `progStatus|error`, `progError|Erase timeout`, `stage=FLASH_WRITE`,
`percent=0`, `prog_time=3239` мс; цель отпущена. После удаления хука чистая прошивка
`0.011.20261216_0012.0145`: штатная прошивка v3 `.bin` — 39.7 с, 0.96 КБ/с,
`prog_status=ok`, `DHCSR=0x03010000`.
HIL 2026-12-17 (STM32F411 через `module_progclient`, env `esp32-swd-progclient`, COM4,
`192.168.88.114`, прошивка ESP32 `0.013.20261217_2340.0174`): **устранён deadlock
systemLock/AsyncTCP при прошивке**. Симптом: `task_wdt` (`async_tcp`) на 5–50 % прошивки →
сброс ESP32 → цель в ошибочном состоянии SWD (`ack=4/7`, `Flash write error at address
0x08000000`) до сброса/перезагрузки STM32; ручной `/prog/flash` и клиентская прошивка
после сброса цели проходили. Причина: `flashStep()` выполнялся под `systemLock`
(блок записи 1024 Б ≈ 1.5 с и mass erase ≈ 3 с), веб-запрос (`/progclient/status` от
открытой страницы) в `async_tcp` ждал `systemLock`, очередь событий AsyncTCP (32)
переполнялась, lwIP tcpip-поток вставал в `xQueueSend(..., portMAX_DELAY)`, а затем
`request->send()` → `tcpip_api_call()` бесконечно ждал tcpip-поток. Исправлено:
`SWD_FLASH_CHUNK_MAX=64` (шаг ~0.1 с), кооперативное ожидание BSY (`FLASH_ERASE_START`/
`FLASH_ERASE_WAIT`, `stm32f4_mass_erase_start/finish`, `stm32f1_erase_start`), `stm32Fx_rst()`
перед началом операций (лечит цель после прерывания), ожидание power-up ACK DP в
`stm32Fx_abort_all()`, `stm32Fx_halt()` — 3 попытки с выходом по успеху, проверка ACK в
`swd_recover_line()` перед отправкой данных `DP_ABORT`. HIL: два цикла подряд через сервер
(v8/v9, тот же `.bin` 20 372 Б) при активном опросе `/progclient/status`: 100 % за ~36.5 с,
`prog_status=ok`, `state=idle`, `installed`, без `task_wdt`. Сборки: `esp32-swd-progclient`,
`esp32-swd` — SUCCESS.

### Закрытые пункты «Ограничения и известные проблемы»

- **SWD (стенд F103, 2026-12-15): «AP недоступен» — ложная тревога, исправлено.**
  `DP_RDBUFF` после posted AP-записи штатно получает один WAIT и проходит на ретрае; ошибкой
  была реакция `swd_recover_line()` (line reset) на WAIT в `123e0e3` и debug-принт на
  каждый WAIT. После выделения WAIT в отдельную ветку и исправления `stm32Fx_unhalt()`
  F103 прошивается и запускается (см. HIL выше). HEX-WDT и таймаут масс-стирания также
  исправлены. Для будущих HIL полезно завести `SWD_RST_PIN` по аналогии с RP2040.
- **SWD/progclient (2026-12-17): deadlock web/AsyncTCP при прошивке под `systemLock` — исправлено**
  (см. HIL 2026-12-17 выше): шаг записи ограничен 64 Б, mass erase кооперативный, цель
  сбрасывается перед началом операций.

### HIL-логи тестирования

- HIL 2026-12-15 (программаторы в `module_progclient`): STM32F411 `.bin` v2 — `ok`
  (48.2 с, 0.43 КБ/с; повторно 34 с, 0.59 КБ/с, `DHCSR=0x03010000`), `.hex` v1 — `ok`
  (35.9 с, 0.57 КБ/с, `prog_time=35891` мс, `DHCSR=0x03010000`); STM32F103C8 `.bin`
  v2/v3 — `ok`, `.hex` исправлен (кооперативный парсер: 40 с, 0.93 КБ/с, без WDT);
  ATmega328P `.bin/.hex` v3–v5 — `ok` (v5 `.bin`: 3.5 с, периодический autoFlash 58.5/49.3 с;
  v4 `.hex` 18 255 Б: ручной `/prog/flash` 4.3 с, `prog_time=4059` мс, бинарный эквивалент
  совпадает с v5 `.bin` по MD5);
  RP2040 `.bin` v1–v2 — `ok` (~6 с); регресс 2026-12-16 (свежая прошивка
  `0.011.20261216_0016.0146`): `RP2040-PicoTest-6.bin` — 100 %, 7.1 с, 2.31 КБ/с,
  `prog_status=ok`, verify/reset `done: ok`, `state=idle`, `lastInstalledVersion=6`.
- HIL 2026-12-17 (STM32F411, `192.168.88.114`, `esp32-swd-progclient`): после фикса
  deadlock два autoFlash-цикла подряд (v8/v9) при активном `/progclient/status` — 100 % за
  ~36.5 с, `prog_status=ok`, `state=idle`, без `task_wdt`.
- RP2040 (HIL): Pico, прошивка `pico_100ms.bin`/`pico_500ms.bin`/`pico_1s.bin`/`pico_2s.bin`
  из `hex_bin/`, проверка мигания LED GPIO25 и статуса `ok` в списке файлов.
  **Пройдено 2026-11-20:** все 4 прошивки прошиты и подтверждены пользователем
  (0.1/0.5/1/2 с), verify и reset работают; скорость 2.36 КБ/с при `RPICO_SWD_DELAY=2`.
- Фронт после полного `uploadfs` (2026-11-20, `esp32-rpico`): 13 страниц, 8 ассетов и
  13 API-эндпоинтов — все `200`; меню с второй колонкой (Programmer / Project config / UDP);
  end-to-end `/prog/flash` для `pico_500ms.bin` — 100 %, status `ok`, 2.34 КБ/с;
  Pico мигает ~0.5 с. Конфиги, макросы и прошивки после backup+restore сохранены.

## src/module_bmp280/AGENTS.md — проверено на железе

## Проверено (2026-11-19, ESP32)

- env `esp32-i2c-mapper`, прошивка `0.117.20261119_1754.2104`.
- Датчик: адрес `0x76`, `CHIP_ID 0x58`; показания `27.09 °C`, `972.2 hPa`.
- `/bmp280.html` — 200; `/bmp280/info|read|ver` — CVT; ресурсы есть в `/state/catalog`
  и `/macros/resources.json`.
- Терминал: `bmp`, `bmp show`, `bmp help`; `bmp foo` → unknown, `bmp show extra` → usage.
- Обнаружен и исправлен дефект: целочисленная компенсация Bosch возвращает давление
  в Q24.8, поэтому в гПа переводится делением на 25600.

## src/module_ccs811/AGENTS.md — проверено на железе

## Проверено (2026-11-19, ESP32)

- env `esp32-i2c-mapper`, прошивка `0.117.20261119_1754.2104`.
- Датчик: адрес `0x5A`, `HW_ID 0x81`; после прогрева `400–420 ppm` eCO2,
  `0–3 ppb` TVOC.
- Компенсация t/RH подтверждена в логе:
  `[M_CCS811] env compensation 29.4 C / 72.8 % -> ok`.
- `/ccs811.html` — 200; `/ccs811/info|read|ver` — CVT; ресурсы есть в `/state/catalog`
  и `/macros/resources.json`.
- Терминал: `ccs`, `ccs show`, `ccs help`; обработка неизвестных подкоманд проверена.
- Обнаружен и исправлен дефект: drive mode пишется как `0x10` (биты 6:4 `MEAS_MODE`),
  а не `0x01`.

## src/module_hdc1080/AGENTS.md — проверено на железе

## Проверено (2026-11-19, ESP32)

- env `esp32-i2c-mapper`, прошивка `0.117.20261119_1754.2104`.
- Датчик: адрес `0x40`, manufacturer `0x5449`, device id `0x1050` (совместимый клон);
  показания `29.1 °C`, `73.0 %RH`.
- Раздельные чтения T/RH: последовательный режим клона отдавал влажность как `0xFFFF`.
- `/hdc1080.html` — 200; `/hdc1080/info|read|ver` — CVT; ресурсы есть в `/state/catalog`
  и `/macros/resources.json`.
- Терминал: `hdc`, `hdc show`, `hdc help`; обработка неизвестных подкоманд проверена.
- Модуль подтверждён как источник компенсации для `module_ccs811`.

