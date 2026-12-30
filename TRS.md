# Technical Requirement Specification (TRS)

**Проект:** EspModular-Core (AVR-FOTA) — универсальная веб-прошивка для ESP8266/ESP32 с программатором AVR/STM32 и удалённым управлением устройствами
**Версия документа:** 1.0
**Статус:** черновик (составлен по состоянию репозитория на 2026-09-16)

---

## 1. Введение

### 1.1. Назначение документа

Документ описывает технические требования к программно-аппаратному комплексу **EspModular-Core (AVR-FOTA)**. Он фиксирует состав и границы системы; функциональные требования по каждому ядру (`core_*`), модулю (`module_*`, `submodule_*`) и устройству (`device_*`); нефункциональные требования; ограничения платформы и среды сборки; интерфейсы; требования к данным; критерии приёмки.

Документ предназначен разработчикам, тестировщикам и инженерам, собирающим прошивку под конкретное устройство.

### 1.2. Область применения (Scope)

Система представляет собой прошивку для микроконтроллеров **ESP8266** (базовая плата `d1_mini`) и **ESP32** (`upesy_wroom`, а также `esp32cam`, `esp32-c3-devkitm-1`), которая:

1. поднимает HTTP-сервер с файловой системой LittleFS и веб-интерфейсом;
2. программирует AVR (AtMega/AtTiny) по ISP или STM32 по SWD из браузера;
3. обновляет саму себя по сети (FOTA) — вручную и автоматически с удалённого сервера;
4. реализует набор опциональных модулей (UDP-обнаружение, редактор FS, RTC, LCD, RGB, макросценарии и т.д.);
5. реализует набор «устройств» — законченных рецептов сборки под конкретное железо (часы и т.п.).

**Границы:** система не является ОС и не поддерживает многозадачность реального времени; планировщик кооперативный (EERTOS). Облачные сервисы не обслуживаются, кроме опционального HTTP-клиента OTA.

### 1.3. Термины и сокращения

| Термин | Значение |
|--------|----------|
| **Ядро (`core_*`)** | Компонент, компилируемый в сборку всегда; базовая функциональность |
| **Модуль (`module_*`)** | Опциональный git-репозиторий, подключаемый через `src_filter`/`build_flags` |
| **Субмодуль (`submodule_*`)** | Компонент внутри контейнера `module_program` (ISP/SWD), наследует `Class_ProgBase` |
| **Устройство (`device_*`)** | Опциональный репозиторий-«рецепт сборки»; в `.ini` перечисляет нужные модули |
| **Registry** | Автогенерируемый `src/modules_registry.cpp/.h`, собирающий вызовы `*_begin`, `*_web_Init`, `*_loop`, `*_register_resources` под выбранный env |
| **EERTOS** | Кооперативный диспетчер задач/таймеров (`SetTask`, `SetTimerTask`, `TaskManager`, `TimerService`) |
| **Ресурсная шина** | `core_state` — реестр ресурсов (состояния/события/функции) с именами `namespace.field` |
| **ISP** | In-System Programming — внутрисхемное программирование AVR (STK500-совместимое) |
| **SWD** | Serial Wire Debug — интерфейс ARM (STM32) |
| **FOTA** | Firmware Over-The-Air — обновление прошивки/ФС по сети |
| **FS** | Файловая система устройства (LittleFS) |
| **NVRAM** | Энергонезависимая память идентичности устройства (имя/серийник) |
| **env** | Окружение PlatformIO (платформа, плата, флаги, фильтры исходников) |
| **CVT** | Формат ответа веб-API «ключ\|тип\|значение» (`ApplyCVT()`/`ParseCVT()`) |
| **app0/app1** | Два OTA-слота в таблице разделов ESP32 |

---

## 2. Обзор системы

### 2.1. Общая архитектура

Система построена по модульному принципу и разделена на три категории:

1. **Ядра (`core_*`)** — присутствуют в любой сборке.
2. **Модули (`module_*`, `submodule_*`)** — опциональны.
3. **Устройства (`device_*`)** — опциональны, законченный рецепт сборки.

Субмодули программатора наследуются от `Class_ProgBase`; базовая логика — в `module_prog/`.

**Критическое требование совместимости:** ни один `module_*`, `submodule_*` или `device_*` не является самостоятельным изделием и **не работоспособен без ядра**. Все они используют как минимум `core_web` (веб-сервер, `ESPHTTPServer`, `ModContext`), `core_sys` (идентичность, авторизация, версия ФС) и `core_json` (конфиги), а также — по необходимости — `core_led`, `core_terminal`, `core_state`, `core_task`, `core_ntp`, `core_ota`, `core_wifi`. Сборка модуля без ядра технически невозможна: базовый `src_filter` исключает `module_*/submodule_*/device_*`, а registry генерируется только вместе с ядровыми группами.

### 2.2. Мульти-репозиторная компоновка

Ядро — единый git-репозиторий. Компоненты (`module_*`, `device_*`, контейнер программатора) — отдельные репозитории под аккаунтом `Arcanum753` (ветка `main`), клонируемые в `src/<имя>`:

| Репозиторий | Папка в `src/` | Содержимое |
|-------------|----------------|------------|
| `EspModular-Core` | — (ядро) | `core_*`, `common`, `python/`, `targets/`, `module_template` |
| `module_program` | `src/module_program/` | контейнер: `module_prog/` + `submodule_isp/` + `submodule_swd/` + `submodule_rpico/` |
| `module_udp` | `src/module_udp/` | UDP broadcast |
| `module_editor` | `src/module_editor/` | редактор FS (форк Ace) |
| `module_ds3231` | `src/module_ds3231/` | часы реального времени DS3231 |
| `module_gpio` | `src/module_gpio/` | GPIO через web |
| `module_lcd-i2c` | `src/module_lcd-i2c/` | LCD I2C |
| `module_macros` | `src/module_macros/` | макросы/сценарии (Lua) |
| `module_otaclient` | `src/module_otaclient/` | OTA-клиент |
| `module_rgb` | `src/module_rgb/` | RGB-лента/матрица (WS2812) |
| `module_i2c-mapper` | `src/module_i2c-mapper/` | сканер I2C |
| `device_clock-mech` | `src/device_clock-mech/` | часы механические |
| `device_mech-ring` | `src/device_mech-ring/` | часы механические с боем |
| `device_electronica7_rgb` | `src/device_electronica7_rgb/` | часы «Электроника-7» RGB |

Ядро игнорирует внешние папки через `.gitignore` (`/src/module_*/`, `/src/device_*/`, `!/src/module_template/`). `module_template` остаётся в ядре как эталон.

### 2.3. Порядок инициализации (`setup()`)

1. `Serial.begin(115200)`
2. `InitRTOS()` — инициализация очередей EERTOS
3. `LittleFS.begin()` — монтирование ФС
4. `ESPHTTPServer.begin(&LittleFS)` — запуск веб-сервера, заполнение `ModContext`, затем:
   - `core_begin(ctx)` — ядро, терминал, базовый или клиентский OTA;
   - `modules_begin(ctx)` — опциональные модули;
   - `dev_begin(ctx)` — устройства;
   - `serverInit()` — основные HTTP-маршруты;
   - `core_web_Init()` / `modules_web_Init()` / `dev_web_Init()` — маршруты компонентов;
   - `MDNS.begin()`
5. `ledInit()` — инициализация светодиода
6. `_secondEERtos.attach_ms(1, TimerService)` — тик планировщика 1 мс

### 2.4. Главный цикл (`loop()`)

1. Сброс watchdog
2. `TaskManager()` — выполнение одной задачи из очереди EERTOS
3. Сброс watchdog
4. `core_loop()` — `core_state.loop()`, `core_task.loop()`, `TerminalLoop()`, (`module_otaclient.loop()`)
5. `modules_loop()` — `loop()` модулей при `loop = 1`
6. `dev_loop()` — `loop()` устройств при `loop = 1`

### 2.5. Ресурсная шина и режимы (обзор)

- Любое межмодульное взаимодействие — **только через `core_state`**; прямые `#include` соседних `module_*` запрещены.
- Имена ресурсов: `namespace.field`; namespace задаётся в `[registry]`.
- Режимы ядра (`system.mode`): `init / normal / ota / fs_update / prog / test`; флаг `system.safe` параллелен любому режиму; длительные операции имеют абсолютный таймаут (`op_timeout_s`), ручной `test` — таймаут `test_timeout_s`.
- Режимы модулей: `off / auto / macro`; хранятся в `config_xxx.json` (`"mode"`); без `module_macros` режим `macro` невозможен.
- Правило «применение vs сохранение»: публичные сеттеры применяют изменения в памяти, но **не** сохраняют конфиг; сохранение выполняет только пользовательский путь (веб, терминал) либо явная bus-функция `<namespace>.save`.

### 2.6. Карта компонентов и связей

```
                     ┌──────────────────────────────────────┐
                     │        core_web (ESPHTTPServer)      │
                     │  LittleFS · маршрутизация · mDNS     │
                     └───────────────┬──────────────────────┘
                                     │ modules_registry.cpp (генерируется)
        ┌────────────────────────────┼────────────────────────────────┐
        │                            │                                │
 core_sys  core_json  core_state  core_task  core_wifi  core_ntp  core_ota  core_led  core_terminal  core_fs
        │
        │  ресурсная шина (namespace.field, события, call/async)
        │
 module_udp  module_editor  module_ds3231  module_gpio  module_lcd-i2c
 module_macros  module_otaclient  module_rgb  module_i2c-mapper  module_template
        │
 device_clock-mech  device_mech-ring  device_electronica7_rgb
        │
 module_program ── module_prog (Class_ProgBase)
                  ├── submodule_isp (Class_SubIsp)  → PROGTYPE_ISP
                  ├── submodule_swd (Class_SubSwd)  → PROGTYPE_SWD
                  └── submodule_rpico (Class_SubRpico) → PROGTYPE_RPICO
```

Документация **опциональных** компонентов (каждый — отдельный репозиторий, подключается
через `src_filter`/`build_flags`): `module_program` → `src/module_program/AGENTS.md`;
`module_udp` → `src/module_udp/AGENTS.md`; `module_editor` → `src/module_editor/AGENTS.md`;
`module_ds3231` → `src/module_ds3231/AGENTS.md`; `module_gpio` → `src/module_gpio/AGENTS.md`;
`module_lcd-i2c` → `src/module_lcd-i2c/AGENTS.md`; `module_macros` →
`src/module_macros/AGENTS.md`; `module_otaclient` → `src/module_otaclient/AGENTS.md`;
`module_rgb` → `src/module_rgb/AGENTS.md`; `module_i2c-mapper` →
`src/module_i2c-mapper/AGENTS.md`; `module_veml7700` → `src/module_veml7700/AGENTS.md`;
`module_RDA5807m` → `src/module_RDA5807m/AGENTS.md`; `module_template` → `src/module_template/AGENTS.md`;
`device_clock-mech` → `src/device_clock-mech/AGENTS.md`; `device_mech-ring` →
`src/device_mech-ring/AGENTS.md`; `device_electronica7_rgb` →
`src/device_electronica7_rgb/AGENTS.md`; `device_projection_clock` →
`src/device_projection_clock/AGENTS.md`. Полный реестр — `INVENTORY.md`.

---

## 3. Функциональные требования

Нумерация: `FR-<КОМПОНЕНТ>-<N>`. Для каждого компонента указаны назначение, требования, зависимости и интерфейсы. Для всех компонентов разделов 3.2 и 3.3 действует обязательное требование: **компонент работоспособен только в составе сборки, содержащей ядро** (см. 2.1).

---

### 3.1. Ядровые компоненты (`core_*`)

#### 3.1.1. `core_web` — ядро веб-сервера

**Каталог:** `src/core_web/` · **Класс:** `AsyncFSWebServer : public AsyncWebServer` · **Объект:** `ESPHTTPServer` · **.ini:** отсутствует (инфраструктура, вне registry).

**Назначение:** асинхронный веб-сервер, маршрутизация, раздача статики из LittleFS, делегирование авторизации `core_sys`, mDNS, сборка модулей, перезагрузка.

**Функциональные требования:**
- FR-CORE-WEB-1: Сервер слушает порт 80 и обслуживает HTTP-запросы асинхронно (форк `ESPAsyncWebServer`; заголовок `src/ESPAsyncWebServer.h` имеет приоритет над `libdeps`).
- FR-CORE-WEB-2: `begin(fs)` заполняет глобальный `ModContext` (`fs`, `hostname`, `password`) и выполняет полную инициализацию системы по порядку 2.3.
- FR-CORE-WEB-3: Статические файлы отдаются из LittleFS (`handleFileRead`), для `/` подставляется `index.html`.
- FR-CORE-WEB-4: `onNotFound` отдаёт статику, при отсутствии файла — `/404.html`.
- FR-CORE-WEB-5: `GET /secret.json` возвращает 403 при определённом `HIDE_SECRET`; `GET /config_sys.json` — 403 при `HIDE_CONFIG`.
- FR-CORE-WEB-6: `GET /all` отдаёт JSON с информацией о heap/аналоговых входах.
- FR-CORE-WEB-7: `AsyncEventSource /events` — SSE-канал для серверных событий.
- FR-CORE-WEB-8: `restart_esp()` корректно завершает ФС и перезагружает устройство.
- FR-CORE-WEB-9: `getResetReason()`, `serialShowAbout()`, `getFsVersionStr()` делегируют в `core_sys`.
- FR-CORE-WEB-10: `checkAuth()` применяется ко всем защищённым маршрутам модулей.
- FR-CORE-WEB-11: Таблицы данных и списков на веб-страницах компонентов используют единый класс `global_table_style` из `style.css`; новые и изменяемые страницы обязаны ему соответствовать, существующие legacy-таблицы переводятся при правке страницы. Локальные стили таблиц, `id`-селекторы и конкурирующие классы для новых таблиц запрещены.

**Веб-файлы:** `index.html`, `page_head.html` (статическое меню + маркер `<!-- MODULES_RIGHT_COLUMN -->`), `page_bottom.html`, `GetJson.js` (`GetJson`, `GetText`, `ApplyJson`, `ParseCVT`, `ApplyCVT`), `GetMarkup.js`, `style.css`, `esp.gif`, `logo.gif`, `favicon.ico`.

**Зависимости:** `ESPAsyncWebServer-esphome`, `AsyncTCP-esphome` (ESP32) / `ESPAsyncTCP` (ESP8266), `ESPmDNS`, `Ticker`, LittleFS, `common/TimeLib.h`, `ns_core_web::getContentType`.

**Ограничения:** маркер `MODULES_RIGHT_COLUMN` заполняется скриптом `gen_page_head.py` из `web/_menu.html` модулей; ручная правка `page_head.html` не сохраняется.

---

#### 3.1.2. `core_sys` — идентичность, аутентификация, информация

**Каталог:** `src/core_sys/` · **Класс:** `CLASS_CORE_SYS` · **Объект:** `core_sys`
**`[registry]`:** `object=core_sys`, `define=CORE_SYS`, `namespace=system`, `web=1`, `loop=0`, `res=1`, `prio=85`.

**Назначение:** идентичность устройства (имя/серийник в защищённом хранилище), `config_sys.json`, HTTP-аутентификация и восстановление доступа (защищённое хранилище на ESP32, `secret.json` на ESP8266), Wi-Fi слот 0 (SSID+пароль) на ESP32, информация о системе (причина сброса, chipinfo, about), централизованное чтение версии ФС (`_version_fs.json`), источник hostname для mDNS.

**Функциональные требования:**
- FR-CORE-SYS-1: Хранить имя и серийный номер в защищённой энергонезависимой области (`secure_store`, формат `IDS2` на ESP32 / `IDS1` на ESP8266) с CRC-контролем, лимит поля 63 байта. Область не стирается при обновлении прошивки/FS; `config_sys.json` — зеркало.
- FR-CORE-SYS-2: Загружать/сохранять `config_sys.json` (`deviceName`, `deviceSerial`), самолечение зеркала по данным хранилища.
- FR-CORE-SYS-3: Загружать/сохранять данные авторизации (`auth`, `user`, `pass`, `secq`, `seca`) в защищённом хранилище (ESP32, с однократной миграцией и удалением `/secret.json`) или в `secret.json` (ESP8266), включая HTTP Basic-аутентификацию (`checkAuth`, `httpAuthEnabled`).
- FR-CORE-SYS-4: Поддерживать восстановление доступа без авторизации: `GET /recover`, `GET /recover/status`, `POST /recover/reset` (проверка секретного ответа). Подмаршруты регистрируются до `/recover` (prefix-matching библиотеки).
- FR-CORE-SYS-4a: Хранить SSID+пароль Wi-Fi слота 0 в защищённом хранилище (ESP32) как одно целое; хранилище — источник истины, `/config_wifi0.json` — зеркало.
- FR-CORE-SYS-5: Предоставлять информацию о системе: причина сброса, chipinfo, about (`serialShowAbout`), значения (`/system/infovalues`).
- FR-CORE-SYS-6: Централизованно читать и кэшировать `/_version_fs.json` (`getFsVersionStr`, `getFsVersion`, `invalidateFsVersionCache`).
- FR-CORE-SYS-7: Заполнять `ctx.hostname`/`ctx.password` до инициализации `core_wifi` и mDNS.
- FR-CORE-SYS-8: Публиковать ресурсы `system.safe` (BOOL), `system.idle` (BOOL), `system.hostname` (STR) — только чтение. Семантика: `safe = (system.mode == init || normal)` (false в `ota/fs_update/prog/test`); `idle = safe && !isBusy()`; значения обновляет `core_state.loop()` при изменении.
- FR-CORE-SYS-9: Владеть **подсистемой виртуального времени**: реестр источников (до 6, `strTimeSource`), выбор активного по `prio`/валидности (backward-jump), ресурсы `time.*`, TZ/DST в `/config_time.json`, обратная синхронизация подчинённых RTC, аварийный timestamp (FR-SYS-TIME-1..12).
- FR-CORE-SYS-10: Предоставлять потребителям `core_sys.timeNow()` / `timeValid()` / `timeSourceName()` / `timeZoneHours()` / `timeZoneMinutes()` / `daylight()` и **Time Source Provider API** (`addTimeSource`). Полный контракт — `src/core_sys/AGENTS.md`.
- FR-CORE-SYS-11: Терминал `sys time|tz|dst|sync|save` (просмотр/смена TZ и DST, источники/приоритеты/интервал, явное сохранение); bus-функция `system.save` сохраняет только `config_sys.json`, `html_system_Save()` — только изменившиеся поля. Главная страница `index.html` — единая информационная (Device/Firmware/Wi-Fi/NTP, `global_table_style`).

**Веб-маршруты:** `POST /system/restart`; `/system/wwwauth`; `/system/infovalues`; `/system/version`; `/system.html`; `/system/savewwwauth`; `GET /system/devconf`; `GET /time/info`; `GET /time/sources`; `POST /time/save`; `POST /time/set`; `POST /time/sync`; `GET /time/ver`; публичные без авторизации: `GET /recover`, `GET /recover/status`, `POST /recover/reset`.
**Веб-файлы:** `system.html`, `recover.html`, `404.html`, `config_sys.json`, `secret.json`.
**Конфиги:** `/config_sys.json`, `/secret.json`; `/config_time.json` (владелец core_sys: `timeZone`, `daylight`, `syncIntervalS`, `sources.<name>.{prio,enabled}`); чтение `/_version_fs.json`; однократная миграция TZ/DST из legacy `/config_ntp.json`.
**Зависимости:** `core_json`, `core_state`, `core_task`, `common/TimeLib.h`, LittleFS, `esp_task_wdt`/`esp_ota_*` (ESP32), `ns_core_sys`.

---

#### 3.1.3. `core_wifi` — Wi-Fi клиент/AP

**Каталог:** `src/core_wifi/` · **Класс:** `CLASS_CORE_WIFI` · **Объект:** `core_wifi`
**`[registry]`:** `object=core_wifi`, `define=CORE_WIFI`, `namespace=wifi`, `web=1`, `loop=0`, `res=1`, `prio=80`.

**Назначение:** конечный автомат Wi-Fi STA/AP, 4 профиля SSID + системный конфиг, сканирование сетей, captive-portal DNS, счётчики неудач по SSID, индикация Wi-Fi, управление целью Wi-Fi через ресурсную шину (режимы `auto`/`macro`).

**Функциональные требования:**
- FR-CORE-WIFI-1: Поддерживать 4 профиля подключения (`config_wifi0..3.json`) с DHCP или статическим IP.
- FR-CORE-WIFI-2: Системный конфиг `config_wifi.json`: период сканирования (`scantime`, мин), удержание AP (`aptime`, мин), режим модуля (`busmode`, 0=auto/1=macro) и число пустых сканов до фолбэка в AP (`scan_retries`, 5..50).
- FR-CORE-WIFI-3: Сканировать сети (`scanWifi`), отдавать результаты по `/scan` и `/wifi/scan`.
- FR-CORE-WIFI-4: Поднимать точку доступа, обслуживать captive portal (`/generate_204`, `/hotspot-detect.html`, `/ncsi.txt`) и DNS-сервер (`startDNSCaptive`).
- FR-CORE-WIFI-5: Принудительно включать AP по кнопке `AP_ENABLE_BUTTON` с таймаутом `AP_ENABLE_TIMEOUT=60`.
- FR-CORE-WIFI-6: Вести счётчики неудач по SSID (`MAX_WIFI_FAIL_COUNT=3`, `WIFI_RESCAN_PAUSE_SEC=20`, `WIFI_CONNECT_BUDGET_SEC=20`, `WIFI_SCAN_STUCK_SEC=60`).
- FR-CORE-WIFI-7: Обрабатывать отказ драйвера: бэкофф `WIFI_INIT_FAIL_PAUSE_SEC=20` и контролируемый `ESP.restart()` после `WIFI_INIT_FAIL_MAX=5` (с отсрочкой в небезопасных режимах).
- FR-CORE-WIFI-8: При подключении вызывать `module_udp.startSocket()` (если модуль включён) и инициировать синхронизацию NTP.
- FR-CORE-WIFI-9: Публиковать состояния `wifi.connected` (BOOL), `wifi.rssi` (I32), `wifi.ip` (STR), `wifi.slot_name` (STR), `wifi.ap_mode` (BOOL), `wifi.ap_clients` (I32), `wifi.ap_busy` (BOOL) и события `wifi.just_connected`, `wifi.just_disconnected`, `wifi.ap_client_joined`, `wifi.ap_client_left`, `wifi.target_reached`, `wifi.sta_pending`, `wifi.sta_applied`.
- FR-CORE-WIFI-10: Режимы `wifi.mode` (ENUM `auto`/`macro`): в `auto` работает штатный автомат без изменений; в `macro` автомат подчиняется цели `wifi.target` (ENUM `auto`/`ap`/`sta`). Гейт `wifiBusAllowed()`: все функции записи (кроме `wifi.mode` и `wifi.save`) при `mode != macro` возвращают `BUS_ERR_DENIED`; записи `set()` в runtime-состояния в `auto` принимаются, но игнорируются автоматом.
- FR-CORE-WIFI-11: Force-команды `wifi.force_ap`, `wifi.force_ap_kick`, `wifi.force_connect`, `wifi.force_connect_kick`, `wifi.force_scan(n)`, `wifi.force_disconnect` — разовые действия, минуя приоритеты. При активном клиенте AP `force_ap`/`force_connect` — `BUS_ERR_BUSY`; SSID не найден — `BUS_ERR_NOT_FOUND`, слот не заполнен — `BUS_ERR_NOT_READY`. `setTarget(STA)` при клиентах AP откладывается до освобождения (события `sta_pending`/`sta_applied`).
- FR-CORE-WIFI-12: Скан-серия для `target=sta`: порог пустых сканов — `scan_retries` (или лимит `force_scan`); если в серии был `GotIP` — держать STA (рескан с паузой `WIFI_RESCAN_PAUSE_SEC`), иначе после порога — фолбэк в AP. Счётчик клиентов AP (`_apClientCount`) — через `ARDUINO_EVENT_WIFI_AP_STA*` (ESP32) / `onSoftAPModeStation*` (ESP8266).
- FR-CORE-WIFI-13: Ручные сетевые операции (`/wifi/scan`, `/wifi/sysconf`, `/api/wifi/slot/N`, `send_network_configuration_html`, `forceConnect`, `forceScan`, `forceAp`, `forceApKick`, `forceDisconnect`, терминальные `wifi apply/connect`) проверяют `busy` и при занятости отказывают `409 Busy: <owner>`/`BUS_ERR_BUSY`/строкой. Скан держит аренду `wifi` (30 с, продление в `loop()`). Автоматический автомат Wi-Fi при активном `busy` откладывает скан/подключение/смену AP/STA, сохраняя `_applyWifiPending`, `_enterApPending` и цель из шины; после освобождения заявки выполняются.
- FR-CORE-WIFI-14: `POST /api/wifi/slot/N` сохраняет и применяет только реально изменившиеся поля (в JSON-файле обновляются только изменённые ключи); при отсутствии изменений возвращает `{"success":true,"changed":false}` без записи и переподключения. Кэш SSID, счётчик неудач и защищённое хранилище ESP32 синхронизируются только при смене SSID/пароля.

**Ресурсы шины (namespace `wifi`):**
- состояния: `wifi.mode` (ENUM `auto/macro`, rw, dual-функция), `wifi.target` (ENUM `auto/ap/sta`, rw, runtime), `wifi.slot` (STR, rw, runtime), `wifi.ap_hold_min` (I32, rw, runtime, 0 = бесконечно), `wifi.scan_retries` (I32, rw, 5..50, персист), `wifi.connected`/`rssi`/`ip`/`slot_name`/`ap_mode`/`ap_clients`/`ap_busy` (ro);
- события: `wifi.just_connected`, `wifi.just_disconnected`, `wifi.ap_client_joined`, `wifi.ap_client_left`, `wifi.target_reached`, `wifi.sta_pending`, `wifi.sta_applied`;
- функции: `wifi.mode` (смена режима), `wifi.set_slot(s)`, `wifi.force_ap`, `wifi.force_ap_kick`, `wifi.force_connect`, `wifi.force_connect_kick`, `wifi.force_scan(n)`, `wifi.force_disconnect`, `wifi.save` (персист `/config_wifi.json`).

**Веб-маршруты:** `/wifi.html`; `/wifi/info`; `GET|POST /api/wifi/slot/0..3`; `GET /scan`; `GET /wifi/scan`; `GET /generate_204`; `GET /hotspot-detect.html`; `GET /ncsi.txt`; `/wifi/ver`; `GET|POST /wifi/sysconf`.
**Веб-файлы:** `wifi.html` (селект «Режим модуля» + баннер `.bus-warn`), `wifi-slot.js`, `config_wifi0.json` … `config_wifi3.json`, примеры макросов `macros/wifi_*.lua`.
**Конфиги:** `/config_wifi0..3.json` (`ssid`, `pass`, `dhcp`, `ip[4]`, `netmask[4]`, `gateway[4]`, `dns[4]`), `/config_wifi.json` (`scantime`, `aptime`, `busmode`, `scan_retries`).
**Зависимости:** Arduino `WiFi`, `DNSServer`, LittleFS, `core_json`, `core_sys`, `core_led`, `core_state`, EERTOS.

---

#### 3.1.4. `core_ntp` — клиент NTP

**Каталог:** `src/core_ntp/` · **Класс:** `CLASS_CORE_NTP` · **Объект:** `core_ntp`
**`[registry]`:** `object=core_ntp`, `define=CORE_NTP`, `namespace=ntp`, `web=1`, `loop=0`, `res=1`, `prio=70`, `time_source=1`.

**Назначение:** синхронизация времени по NTP с 3 серверами (основной + 2 запасных), периодическая синхронизация; **источник времени для `core_sys`** (read-only). Не владеет `time.*` и TZ/DST.

**Функциональные требования:**
- FR-CORE-NTP-1: Хранить 3 сервера (`ntp0`, `ntp1`, `ntp2`) и переключаться на запасной (`ntpSwitchReserv`).
- FR-CORE-NTP-2: Синхронизироваться с периодичностью `NTPperiod` (мин); TZ/DST берутся из `core_sys` (`core_sys.timeZoneHours/Minutes()`, `daylight()`) и переустанавливаются по событию `time.tz_changed`.
- FR-CORE-NTP-3: Запускать синхронизацию по подключению Wi-Fi (`ntpOnConnected`), останавливать при потере соединения.
- FR-CORE-NTP-4: Регистрировать источник времени `ntp` (prio 100) через `core_sys.addTimeSource(...)`; валидность — `SyncStatus() && (now-lastSync) ≤ 1800 c && t ≥ 2020-01-01`; `NTP.getTime()` для чтения не используется (асинхронный). Эталон — `src/core_ntp/AGENTS.md`.
- FR-CORE-NTP-5: Ручной `ntp sync` (`forceSync()`) берёт аренду `ntp` (15 с), освобождает её по терминальным событиям синка/ошибкам/отключению NTP/таймауту; при занятости `ntp sync` печатает `busyErrorText()`. Автоматический фоновый NTP `busy` пока не проверяет.

**Веб-маршруты:** `GET /ntp/info`; `GET /ntp/conf`; `POST /ntp.html` (сохранение); `/ntp/ver`.
**Веб-файлы:** `ntp.html`, `config_ntp.json`.
**Конфиги:** `/config_ntp.json` (`ntp0`, `ntp1`, `ntp2`, `NTPperiod`); `timeZone`/`daylight` **удалены** (перенесены в `/config_time.json`).
**Зависимости:** форк `NtpClientLib`, `common/TimeLib.h`, `WiFiClient`, `core_sys`, `core_state`, `core_json`.

---

#### 3.1.5. `core_ota` — самообновление (FOTA) через web

**Каталог:** `src/core_ota/` · **Класс:** `CLASS_CORE_OTA` · **Объект:** `core_ota`
**`[registry]`:** `object=core_ota`, `define=CORE_OTA`, `namespace=ota`, `web=1`, `loop=1`, `res=1`, `prio=75`.
**Особенность:** при определённом `MODULE_OTACLIENT` методы `begin`/`web_Init`/`loop` базового OTA не вызываются — их заменяет `module_otaclient`; ресурсы базового OTA регистрируются.

**Назначение:** самообновление по сети (FOTA) прошивки и файловой системы, проверка имени/версии файла, MD5-верификация в браузере, прогресс загрузки; обработка `ArduinoOTA`.

**Функциональные требования:**
- FR-CORE-OTA-1: Принимать файл через `POST /update` с MD5-верификацией (`/update/setmd5`, `spark-md5.js`).
- FR-CORE-OTA-2: Проверять имя файла (`isValidFilename`, `fileNameCheck`) по шаблонам `firmware.bin`/`littlefs.bin` с разделителями `-FIRMWARE-`/`-FILESYS-`.
- FR-CORE-OTA-3: Сравнивать версию загружаемого файла с текущей (`compareWithCurrentFsVersion`, `compareVersionDiffs`), предупреждать о даунгрейде.
- FR-CORE-OTA-4: Корректно завершать/перемонтировать ФС перед записью (`fsEnd`/`fsRemount`, `_ota_fsEndCalled`).
- FR-CORE-OTA-5: Отдавать прогресс (`/update/progress`) и состояние.
- FR-CORE-OTA-6: Обрабатывать `ArduinoOTA.handle()` в `loop()`.
- FR-CORE-OTA-7: Публиковать ресурсы `ota.state` (ENUM `idle/upload/verify/done/error`) и `ota.server_reachable` (BOOL).
- FR-CORE-OTA-8: Предоставлять расширяемые точки `registerCommonRoutes()`/`registerCustomRoutes()` и виртуальные версионные методы для наследника `module_otaclient`.
- FR-CORE-OTA-9: Веб-загрузка OTA поднимает аренду `ota` (60 с, продление на чанках; потеря — abort/`409`; ошибки валидации/записи освобождают аренду сразу) и при чужой занятости отвечает `409 Busy: <owner>`. ArduinoOTA при чужой занятости не вызывает `handle()`; `onStart`/`onProgress` берут/продлевают аренду, при отказе — `Update.abort()`/`Update.end()`, `onEnd`/`onError` освобождают.
- FR-CORE-OTA-10: После получения busy веб-загрузка берёт режим ядра: FW → `ota` (owner `ota`, prio 70), FS → `fs_update` (owner `ota`, prio 60); при отказе режима — `409` + освобождение busy. ArduinoOTA берёт `ota` (owner `ota`, prio 70) в `onStart`; при отказе/потере `isModeOwner("ota")` — abort и освобождение busy+режима; `releaseMode("ota")` на всех завершениях/ошибках.

**Веб-маршруты:** `/update/setmd5`; `/update/firmwarefilecheck`; `/update/progress`; `GET /update`; `POST /update`; `/update/ver`.
**Веб-файлы:** `update.html`, `spark-md5.js`.
**Конфиги:** отсутствуют.
**Зависимости:** `Update.h`, `ArduinoOTA.h`, LittleFS, `core_sys`, `core_state`, `core_led`, `version.h` (`BUILD_ENV`).

---

#### 3.1.6. `core_json` — утилиты JSON

**Каталог:** `src/core_json/` · **Класс:** `CLASS_CORE_JSON` · **Объект:** `core_json` · **.ini:** отсутствует (статически в списке ядер).

**Назначение:** обёртка над ArduinoJson: чтение/запись ключей, вложенных значений и массивов, загрузка/сохранение документов, сериализация Wi-Fi слотов. Инициализируется первым, чтобы `_fs` был доступен остальным.

**Функциональные требования:**
- FR-CORE-JSON-1: Чтение из файла: `jsonFileReadStr/Int/Uint/Bool`, `jsonParseStr/Int/Bool`, `jsonParseNestedStr/Int/Int64/Bool`, `jsonGetArraySize/Str/Int`.
- FR-CORE-JSON-2: Запись: `jsonFileWriteStr/Int/Bool`; сборка: `jsonBuildObj`, `jsonBuildObjInt`.
- FR-CORE-JSON-3: Документы: `jsonFileLoadDoc`, `jsonFileSaveDoc`, `save_jsonDoc`, `load_jsonDoc` (merge-сохранение конфигов модулями).
- FR-CORE-JSON-4: Wi-Fi слоты: `jsonBuildSlotConfig`, `jsonParseSlotConfig`, `jsonFileLoadSlot`, `jsonFileSaveSlot`.
- FR-CORE-JSON-5: Дамп JSON в лог должен быть отключаемым (`JSON_DUMP_LOG`, по умолчанию выключен).

**Веб-маршруты:** `/json/ver`.
**Конфиги:** не владеет.
**Зависимости:** ArduinoJson 7, LittleFS, ESPAsyncWebServer.

---

#### 3.1.7. `core_led` — индикация светодиодом

**Каталог:** `src/core_led/` · **Класс:** отсутствует (свободные функции) · **.ini:** отсутствует; инициализируется вручную из `main.cpp` (`ledInit()`).

**Назначение:** неблокирующий приоритетный блинкер светодиода (на EERTOS) с базовым состоянием; строковые макросы паттернов, хранение паттернов в PROGMEM.

**Функциональные требования:**
- FR-CORE-LED-1: `ledInit()` инициализирует GPIO `CONNECTION_LED` (при `-1` — отключено); для ESP32/ESP8266 уровень может инвертироваться.
- FR-CORE-LED-2: Приоритеты слотов `LED_PRIO_DEV/DEMO/OTA/WIFI/MANUAL` (0..4), минимальное время слота `SLOT_MIN_TIME=100`.
- FR-CORE-LED-3: API: `ledSetState(prio, pattern, times)`, `ledClearState(prio)`, `ledSetSteady(on)`, `espLedOn/Off`, `ledMacroTimerTask`, `ledMacroBlinker`, `ledMacroRst`, `LedMacroSet(str, times)`.
- FR-CORE-LED-4: Ограничение длины паттерна `LEDSTRINGLIMIT=128`.

**Веб-маршруты:** нет. **Терминал:** команда `led` (обработчик `BlinkCmd`).
**Зависимости:** Arduino GPIO, `ns_core_led`, EERTOS.

---

#### 3.1.8. `core_terminal` — последовательный терминал

**Каталог:** `src/core_terminal/` · **Класс:** отсутствует (`SerialTerminal term`) · **.ini:** отсутствует; `TerminalInit()`/`TerminalLoop()` в `core_begin`/`core_loop`.

**Назначение:** последовательный терминал (форк ErriezSerialTerminal): ввод/вывод, справка, подтверждения. Команды регистрируют и обрабатывают сами модули (статический обработчик в `<module>_terminal.cpp`), `core_terminal` не содержит команд модулей.

**Функциональные требования:**
- FR-CORE-TERM-1: `TerminalInit()` регистрирует только встроенные `help`/`echo` и скрытые `y`/`n`; `TerminalLoop()` обслуживает ввод и таймаут подтверждений.
- FR-CORE-TERM-2: `TerminalRegisterModule(component, name, desc, handler, commands, helpText, editable)` сразу вызывает `term.addCommand()` и запоминает дескриптор; `TerminalRegisterAlias()` — скрытый алиас.
- FR-CORE-TERM-3: `help` печатает модули и имена команд, `Editable:`/`Read-only:`, встроенные команды; `<module> help` и `help <module>` — справка модуля.
- FR-CORE-TERM-4: `TerminalConfirm()` — подтверждение `y/n` с таймаутом 30 с; любая другая команда отменяет ожидание.
- FR-CORE-TERM-5: Буфер строки 320 байт; дескрипторы модулей в heap (лимит `TERMINAL_MAX_MODULES=24`).

**Зависимости:** форк `ErriezSerialTerminal`, `core_sys`/`core_fs`/`core_ntp`/`core_wifi`/`core_led` регистрируют свои команды в `begin()`.

---

#### 3.1.9. `core_state` — ресурсная шина

**Каталог:** `src/core_state/` · **Класс:** `CLASS_CORE_STATE` · **Объект:** `core_state`
**`[registry]`:** `object=core_state`, `define=CORE_STATE`, `namespace=system`, `web=1`, `loop=1`, `res=1`, `prio=100`.

**Назначение:** реестр ресурсов — pull-чтение состояний, push-события, подписки, синхронные/асинхронные вызовы функций, режимы ядра с таймаутами и приоритетами, глобальная аренда занятости (`busy`), каталог для UI.

**Функциональные требования:**
- FR-CORE-STATE-1: Регистрация: `regState`/`regStateAs` (BOOL/I32/F32/STR/TIME/ENUM), `regEnum`, `regEvent`, `regFunc`, `regFuncAsync`, `regFuncCode`. `regEnum()` копирует имена в собственный пул core_state (фикс. ячейка 24 Б: до 23 символов + `'\0'`, пул 32 ячейки); при слишком длинном имени/переполнении — `false` + rollback (`DEBUGSTATE`), `count=0`/`values=nullptr` → `enumCount=0` (ресурс без имён допустим); повторная регистрация освобождает слоты. `regFuncAsync()` для `*.mode` отклоняется; `applyValue()`/`mode()` для async `.mode` → `ERR_NOT_SUPPORTED`.
- FR-CORE-STATE-2: Контекст: `setNamespace`/`clearNamespace`, `setPrivileged`, `setModulePrio`; генератор выставляет namespace/priv/prio перед `register_resources()`.
- FR-CORE-STATE-3: Чтение: `getBool/getInt/getF32/getStr/getTime/has/info/mode`; запись: `setBool/setInt/setF32/setStr/setTime`.
- FR-CORE-STATE-4: События: `on`/`off`/`emit`/`signal`, очередь `EV_QUEUE=16`.
- FR-CORE-STATE-5: Вызовы: sync `call`; async `call_async`/`cancel_async`/`asyncComplete`/`setAsyncOwner`/`asyncCancelFor`; таймаут async по умолчанию 10 с; до 3 параллельных вызовов на владельца; `call()` для async и `call_async()` для sync дают `ERR_BAD_TYPE`.
- FR-CORE-STATE-6: Режимы ядра `system.mode` (ENUM `init/normal/ota/fs_update/prog/test`), событие `system.mode_changed`, API `getMode/setMode/requestMode(m)/requestMode(m, prio)/requestMode(m, prio, owner)/releaseMode(owner)/isModeOwner(owner)/modeOwner()/modeErrorText()`. Владение: `owner` обязателен, длительность ограничена; приоритеты `test=100, prog=80, ota=70, fs_update=60, manual=50`; **без вытеснения** — чужой активный long/test → `BUS_ERR_BUSY`, тот же owner — только тот же режим (`depth++`), для смены — `releaseMode(owner)`; чужой release — no-op; `requestMode(NORMAL)` снимает режим только у своего/пустого владельца; `setMode()` — принудительный отладочный переход (сбрасывает владельца), синхронизирует ENUM-ресурс `system.mode`. Первый тик `loop()` переводит `init → normal`. Таймауты: `test` — `test_timeout_s`, `ota/fs_update/prog` — `op_timeout_s`; истечение — принудительный `normal`. Запись `system.mode` через шину/`applyValue` маршрутизируется в `requestMode(..., "manual")`. Автопереходы: `core_ota` (web FW/FS, ArduinoOTA), `module_otaclient` (FW/FS), `module_program`/`module_progclient` (`prog`) — порядок `busyAcquire/Transfer` → `requestMode`, потеря режима проверяется через `isModeOwner`; обычный `/fs/upload` и ручной `ntp sync` режим не берут.
- FR-CORE-STATE-7: Коды возврата: `0` — успех, `>0` — коды модуля, `<0` — ошибки ядра (`NOT_REGISTERED -1` … `DENIED -13`).
- FR-CORE-STATE-8: Права: запись в чужой namespace логируется warning при `DEBUG_STATE`; привилегированные namespace защищены от внешней записи.
- FR-CORE-STATE-9: Каталог ресурсов для UI (`catalogToJson`); данные страницы управления модулями (`modulesInfo`, `moduleMode`).
- FR-CORE-STATE-10: Ограничения: `CORE_STATE_MAX_RES=64`, `MAX_NS=16`, `MAX_SUBS=16`, `MAX_ASYNC=6`, `MAX_CODES=8`, `MAX_ENUM=8`, `MAX_ARGS=4`; длины имён 24/32/56; `CORE_STATE_ENUM_STR_LEN=24`, `CORE_STATE_ENUM_POOL_SLOTS=32`, `CORE_STATE_MODE_OWNER_LEN=16`.
- FR-CORE-STATE-11: Системный тик 1 с; раздача очереди событий — в `loop()`.
- FR-CORE-STATE-13: Флаги `system.safe`/`system.idle` выводятся из `system.mode`/`busy` и публикуются из `loop()` только при изменении: `safe = (mode == init || normal)`, `idle = safe && !isBusy()`.
- FR-CORE-STATE-12: Глобальная эксклюзивная аренда занятости `busy` (отдельно от `system.mode`): `busyAcquire(owner, leaseMs)`, `busyRenew(owner)`, `busyRelease(owner)`, `busyTransfer(from, to, leaseMs)`, `isBusy()`, `isBusyOwner(owner)`, `busyOwner()`, `busyErrorText()`. Повторный захват тем же владельцем увеличивает `depth`; `busyTransfer` — только при `depth == 1`; `busyRenew` продлевает на сохранённый `leaseMs`; просрочка снимается лениво и в `loop()` с логом `DEBUGSTATE`. Публикуются read-only `system.busy`, `system.busy_owner` и событие `system.busy_changed` (только из `loop()`). Критическая секция короткая, без `String`/логов/очередей/`systemLock`.

**Веб-маршруты:** `GET /state/catalog`, `/state/info`, `/state/set`, `/state/call`.
**Веб-файлы:** `config_state.json`.
**Конфиги:** `/config_state.json` (`test_timeout_s`, `op_timeout_s`, по умолчанию 1800 с).
**Примечание:** страница управления модулями (`state.html`) и маршруты `/state/modules`, `/state/module_mode` перенесены в `module_macros`; данные для них шина отдаёт через `modulesInfo`/`moduleMode`.
**Зависимости:** ArduinoJson 7, ESPAsyncWebServer, LittleFS, `ns_core_state`.

---

#### 3.1.10. `core_task` — именованные задачи поверх EERTOS

**Каталог:** `src/core_task/` · **Класс:** `CLASS_CORE_TASK` · **Объект:** `core_task`
**`[registry]`:** `object=core_task`, `define=CORE_TASK`, `namespace=task`, `web=0`, `loop=1`, `res=0`, `prio=90`.

**Назначение:** именованные периодические/отложенные задачи поверх EERTOS. Второго планировщика нет; каждый слот использует свою статическую trampoline-функцию (EERTOS `SetTimerTask` идемпотентен по указателю).

**Функциональные требования:**
- FR-CORE-TASK-1: `every(name, fn, period_ms, fire_now=false)` — периодическая задача.
- FR-CORE-TASK-2: `after(name, fn, delay_ms)` — отложенная задача.
- FR-CORE-TASK-3: `cancel(name)`, `cancelAll()`.
- FR-CORE-TASK-4: Диагностика переполнения слотов в `loop()`; лимиты `CORE_TASK_SLOTS=12`, `CORE_TASK_NAME_LEN=24`.
- FR-CORE-TASK-5: Терминальная команда `task list` — активные слоты (индекс, тип `every`/`after`, период/задержка, имя) и счётчик dropped.

**Веб-маршруты:** нет. **Конфиги:** нет.
**Зависимости:** EERTOS (`core_sys/eertos.h`).

---

#### 3.1.11. EERTOS — кооперативный планировщик

**Каталог:** `src/core_sys/` (`eertos.h/.cpp`)

- FR-EERTOS-1: `SetTask(TPTR)` / `SetTaskEx(TPTR)` — постановка функции в очередь главного цикла.
- FR-EERTOS-2: `SetTimerTask(TPTR, uint32_t)` / `SetTimerTaskEx` — планирование через N мс; `DelTimerTask(TPTR)` — удаление.
- FR-EERTOS-3: `SetTaskFromISR(TPTR)` — безопасная постановка из прерывания.
- FR-EERTOS-4: `TaskManager()` — выполнение одной задачи за вызов; `TimerService()` — вызов из ISR Ticker 1 мс.
- FR-EERTOS-5: Диагностика `EertosDroppedCount`; `TaskQueueSize=30`, `MainTimerQueueSize=30`.

---

#### 3.1.12. `common/` и общие утилиты

**Каталог:** `src/common/`, `src/debug.h`, `src/debug_prefix.cpp`

- FR-COMMON-1: `escapeHtml(const String&)` — экранирование для HTML + защита разделителей CVT (`& < > "`, `|`→`&#124;`, CR/LF→пробел).
- FR-COMMON-2: `escapeJson(const String&)` — экранирование JSON (кавычки, `\`, управляющие символы, `\uXXXX`).
- FR-COMMON-3: `hex2bin`, `urldecode`, `formatBytes`, `checkRange`, `h2int`; форк `TimeLib`, `StringArray`.
- FR-COMMON-4: Единый `DBG_MOD` печатает префикс модуля (`[C_]/[M_]/[D_]`) только в начале строки; при `RELEASE` все отладочные макросы — пустышки.
- FR-COMMON-5: Дублирующие локальные реализации `escHtml`/`escapeJsonStr`/`macroJsonEscape` запрещены.
- FR-COMMON-6: Локальные stateless-хелперы компонента — в `<компонент>/common_module.*` в namespace `ns_<dirname>`.

---

#### 3.1.13. `core_fs` — файловая система

**Каталог:** `src/core_fs/` · **Класс:** `CLASS_CORE_FS` · **Объект:** `core_fs`
**`[registry]`:** `object=core_fs`, `define=CORE_FS`, `web=1`, `loop=0`, `res=0`.

**Назначение:** ядерный always-on модуль: страница **Filesystem** и HTTP API `/fs/*` для
просмотра LittleFS и файловых операций без редактора содержимого; источник данных для
версионных снимков `otasyncer-server`.

**Функциональные требования:**
- FR-CORE-FS-1: `GET /fs/info` — JSON `{api,total,used,free,usedPct,blockSize,maxUpload,fsVersion,buildEnv,fsType}` (`api=1`).
- FR-CORE-FS-2: `GET /fs/list` (рекурсивный список), `GET /fs/download`, `POST /fs/create|mkdir|rename|delete|upload`, `GET /fs/ver`.
- FR-CORE-FS-3: лимиты: имя сегмента ≤ 32, upload ≤ 1 MiB и не больше свободного места минус 4 KiB, одновременно один upload.
- FR-CORE-FS-4: запись запрещена в режимах `ota`, `fs_update`, `prog` (`core_state.getMode()`); чтение — всегда.
- FR-CORE-FS-5: `/secret.json` виден в списке, но `delete`/`rename` для него запрещены; `download`/`upload` разрешены для восстановления.
- FR-CORE-FS-6: модуль не публикует ресурсы в `core_state` (`res=0`) и недоступен из макросов/Lua.
- FR-CORE-FS-7: `/fs/upload` берёт общую аренду `upload` (60 с, продление на чанках, освобождение при завершении/ошибке/устаревании); при чужой занятости — `409 Busy: <owner>`, для локальных ошибок `409` остаётся `"BUSY"`.

**Веб-маршруты:** `/fs/info`, `/fs/list`, `/fs/download`, `/fs/create`, `/fs/mkdir`, `/fs/rename`, `/fs/delete`, `/fs/upload`, `/fs/ver`.
**Веб-файлы:** `web/filesystem.html` (пункт меню добавляется `gen_page_head.py`).
**Зависимости:** LittleFS, `core_web`, `core_sys`, `core_state`, `core_json`, `ns_core_fs`.

---

### 3.2. Опциональные модули (`module_*`, `submodule_*`)

> Общее требование для всех подразделов 3.2: модуль **не работоспособен без ядра**, подключается через `src_filter` + `build_flags`, а его `[registry]`-секция генерирует вызовы в `modules_registry.cpp`. Полные требования (`FR-*`), интерфейсы, конфиги и руководства пользователя вынесены в `AGENTS.md` соответствующего модуля (документация живёт в том же репозитории, что и код).

| Модуль | AGENTS.md | Требования |
|--------|--------|-----------|
| `module_program` — контейнер (`module_prog`, `Class_ProgBase`) | `src/module_program/AGENTS.md` | FR-MODPROG-1…6, FR-FMT-1…4, OPEN-9 |
| `submodule_isp` (в `module_program`) | `src/module_program/AGENTS.md` | FR-ISP-1…9, AC-7 |
| `submodule_swd` (в `module_program`) | `src/module_program/AGENTS.md` | FR-SWD-1…8, AC-8 |
| `submodule_rpico` (в `module_program`) | `src/module_program/AGENTS.md` | FR-RPICO-1…10, AC-9 |
| `module_udp` | `src/module_udp/AGENTS.md` | FR-UDP-1…5, AC-14 |
| `module_editor` | `src/module_editor/AGENTS.md` | FR-EDITOR-1…4, AC-9, OPEN-7 |
| `module_ds3231` | `src/module_ds3231/AGENTS.md` | FR-DS3231-1…5 |
| `module_veml7700` | `src/module_veml7700/AGENTS.md` | FR-VEML-1…6, AC-VEML |
| `module_RDA5807m` (freeze) | `src/module_RDA5807m/AGENTS.md` | FR-RDA-1…7, AC-RDA-1…4 |
| `module_gpio` (заглушка) | `src/module_gpio/AGENTS.md` | FR-GPIO-1…2, AC-15, OPEN-7 |
| `module_lcd-i2c` | `src/module_lcd-i2c/AGENTS.md` | FR-LCD-1…4 |
| `module_macros` | `src/module_macros/AGENTS.md` | FR-MACROS-1…14, AC-11, OPEN-4/5 |
| `module_otaclient` | `src/module_otaclient/AGENTS.md` | FR-OTACLIENT-1…6 |
| `module_rgb` | `src/module_rgb/AGENTS.md` | FR-RGB-1…5, OPEN-7 |
| `module_i2c-mapper` | `src/module_i2c-mapper/AGENTS.md` | FR-I2CMAP-1…4 |
| `module_template` | `src/module_template/AGENTS.md` | FR-TEMPLATE-1…4, AC-15 |

---

### 3.3. Устройства (`device_*`)

> Общее требование для всех подразделов 3.3: устройство **не работоспособно без ядра**; для сборки необходимо клонировать само устройство и все указанные в его `.ini` модули. Полные требования (`FR-*`), интерфейсы, конфиги и зависимости — в `AGENTS.md` соответствующего устройства.

| Устройство | AGENTS.md | Требования |
|-----------|--------|-----------|
| `device_clock-mech` | `src/device_clock-mech/AGENTS.md` | FR-CLOCKMECH-1…8, AC-13 |
| `device_mech-ring` | `src/device_mech-ring/AGENTS.md` | FR-RINGMECH-1…7 |
| `device_electronica7_rgb` | `src/device_electronica7_rgb/AGENTS.md` | FR-E7RGB-1…9, AC-12 |
| `device_projection_clock` | `src/device_projection_clock/AGENTS.md` | FR-PCLK-1…9, AC-PCLK-1…8 |

---

### 3.4. Реестр компонентов (сводно)

| Компонент | Тип | Класс | Объект | Namespace | web | loop | res | prio | Документация |
|-----------|-----|-------|--------|-----------|-----|------|-----|------|--------------|
| core_json | ядро | `CLASS_CORE_JSON` | `core_json` | — | 1 | 0 | 0 | — | TRS §3.1.6 |
| core_sys | ядро | `CLASS_CORE_SYS` | `core_sys` | `system`, `time` | 1 | 0 | 1 | 85 | TRS §3.1.2 |
| core_state | ядро | `CLASS_CORE_STATE` | `core_state` | `system` | 1 | 1 | 1 | 100 | TRS §3.1.9 |
| core_task | ядро | `CLASS_CORE_TASK` | `core_task` | `task` | 0 | 1 | 0 | 90 | TRS §3.1.10 |
| core_wifi | ядро | `CLASS_CORE_WIFI` | `core_wifi` | `wifi` | 1 | 0 | 1 | 80 | TRS §3.1.3 |
| core_ntp | ядро | `CLASS_CORE_NTP` | `core_ntp` | `ntp` | 1 | 0 | 1 | 70 | TRS §3.1.4 |
| core_ota | ядро | `CLASS_CORE_OTA` | `core_ota` | `ota` | 1 | 1 | 1 | 75 | TRS §3.1.5 |
| core_led | ядро | — | — | — | 0 | 0 | 0 | — | TRS §3.1.7 |
| core_terminal | ядро | — | `term` | — | 0 | 0 | 0 | — | TRS §3.1.8 |
| core_web | ядро | `AsyncFSWebServer` | `ESPHTTPServer` | — | — | — | — | — | TRS §3.1.1 |
| core_fs | ядро | `CLASS_CORE_FS` | `core_fs` | — | 1 | 0 | 0 | — | TRS §3.1.13 |
| module_prog | модуль | `Class_ProgBase` | — | — | 0 | 0 | 0 | — | `src/module_program/AGENTS.md` |
| submodule_isp | субмодуль | `Class_SubIsp` | `progIsp` | — | 1 | 0 | 0 | — | `src/module_program/AGENTS.md` |
| submodule_swd | субмодуль | `Class_SubSwd` | `progSwd` | — | 1 | 0 | 0 | — | `src/module_program/AGENTS.md` |
| submodule_rpico | субмодуль | `Class_SubRpico` | `progRpico` | — | 1 | 0 | 0 | — | `src/module_program/AGENTS.md` |
| module_udp | модуль | `CLASS_MODULE_UDPBROADCAST` | `module_udp` | — | 1 | 0 | 0 | — | `src/module_udp/AGENTS.md` |
| module_editor | модуль | `CLASS_MODULE_EDITOR` | `module_editor` | — | 1 | 0 | 0 | — | `src/module_editor/AGENTS.md` |
| module_ds3231 | модуль | `CLASS_MODULE_DS3231` | `module_ds3231` | — | 1 | 0 | 0 | — | `src/module_ds3231/AGENTS.md` |
| module_veml7700 | модуль | `CLASS_MODULE_VEML7700` | `module_veml7700` | `veml7700` | 1 | 0 | 1 | — | `src/module_veml7700/AGENTS.md` |
| module_RDA5807m | модуль | `CLASS_MODULE_RDA5807M` | `module_rda5807m` | `rda5807m` | 1 | 1 | 1 | — | `src/module_RDA5807m/AGENTS.md` |
| module_gpio | модуль | `CLASS_MODULE_GPIO` | `module_gpio` | — | 1 | 0 | 0 | — | `src/module_gpio/AGENTS.md` |
| module_lcd-i2c | модуль | `CLASS_MODULE_I2C_LCD` | `module_lcd_i2c` | — | 1 | 0 | 0 | — | `src/module_lcd-i2c/AGENTS.md` |
| module_macros | модуль | `CLASS_MODULE_MACROS` | `module_macros` | `macros` | 1 | 0 | 1 | 60 | `src/module_macros/AGENTS.md` |
| module_otaclient | модуль | `CLASS_MODULE_OTACLIENT` | `module_otaclient` | (`ota`) | 1 | 1 | 1 | — | `src/module_otaclient/AGENTS.md` |
| module_rgb | модуль | `CLASS_MODULE_RGB` | `module_rgb` | — | 1 | 0 | 0 | — | `src/module_rgb/AGENTS.md` |
| module_i2c-mapper | модуль | `CLASS_MODULE_I2C_MAPPER` | `module_i2c_mapper` | — | 1 | 0 | 0 | — | `src/module_i2c-mapper/AGENTS.md` |
| module_template | модуль | `CLASS_MODULE_TEMPLATE` | `module_template` | — | 1 | 0 | 0 | — | `src/module_template/AGENTS.md` |
| device_clock-mech | устройство | `CLASS_DEVICE_CLOCKMECH` | `device_clock_mech` | — | 1 | 0 | 0 | — | `src/device_clock-mech/AGENTS.md` |
| device_mech-ring | устройство | `CLASS_DEVICE_RINGMECH` | `device_mech_ring` | — | 1 | 0 | 0 | — | `src/device_mech-ring/AGENTS.md` |
| device_electronica7_rgb | устройство | `CLASS_DEVICE_E7RGB` | `device_electronica7_rgb` | `e7` | 1 | 0 | 1 | 70 | `src/device_electronica7_rgb/AGENTS.md` |
| device_projection_clock | устройство | `CLASS_DEVICE_PROJ_CLOCK` | `proj_clock` | `proj_clock` | 1 | 0 | 1 | 70 | `src/device_projection_clock/AGENTS.md` |

---

## 4. Нефункциональные требования

### 4.1. Производительность

- NFR-PERF-1: Статические запросы веб-интерфейса обслуживаются асинхронно, без блокировки главного цикла.
- NFR-PERF-2: Периодические задачи (анимация, опрос датчиков, макросы) не должны блокировать `loop()`; разбор Lua-сценариев ограничен 2 за тик.
- NFR-PERF-3: Дамп больших JSON в порт отключён по умолчанию (`JSON_DUMP_LOG`).
- NFR-PERF-4: Тяжёлые операции в веб-обработчиках выполняются кооперативно через EERTOS, а не синхронно.

### 4.2. Надёжность

- NFR-REL-1: Сброс watchdog до и после `TaskManager()`.
- NFR-REL-2: Обновление прошивки/ФС не должно оставлять устройство неработоспособным при прерывании (два OTA-слота, корректное монтирование ФС).
- NFR-REL-3: При отказе Wi-Fi драйвера — бэкофф и контролируемый рестарт, а не цикл инициализации раз в секунду.
- NFR-REL-4: Длительные операции (OTA, FS-обновление, программирование, ручной тест) выполняются в режимах ядра с таймаутами; конфликты разрешаются по `prio` (при равенстве — FCFS).
- NFR-REL-5: Конфиги сохраняются merge-способом (в существующий документ), где это применимо.

### 4.3. Безопасность

- NFR-SEC-1: HTTP-аутентификация (Basic) через `secret.json`; рабочие маршруты модулей защищены `checkAuth()`.
- NFR-SEC-2: `secret.json` скрыт из браузера ФС при `HIDE_SECRET` (403); `config_sys.json` — при `HIDE_CONFIG`.
- NFR-SEC-3: Пароль администратора проверяется `isAdminPassValid`; имя/серийник хранятся с CRC-контролем.
- NFR-SEC-4: Восстановление доступа — только через публичные `/recover*` с секретным ответом.
- NFR-SEC-5: Строки, вставляемые в HTML/JSON, экранируются только `escapeHtml`/`escapeJson`.

### 4.4. Ресурсы и масштабируемость

- NFR-RES-1: Большие массивы (файлы/правила макросов) выносятся в heap, а не в `.bss`.
- NFR-RES-2: Бюджет heap макросов `MACRO_HEAP_BUDGET=100 КБ`, критический порог 95%.
- NFR-RES-3: Ограничения шины: ≤64 ресурсов, 16 namespace, 16 подписок, 6 async-вызовов; ≤12 задач `core_task`.
- NFR-RES-4: Набор компонентов ограничен свободным местом в flash/FS (таблицы разделов).

### 4.5. Сопровождаемость

- NFR-MAINT-1: Единый контракт компонента: `begin(ModContext&)`, `web_Init()`, `loop()` (опц.), `register_resources()` (опц.); прямой вызов модулей из `main.cpp`/`FSWebServerLib.cpp` запрещён — только через registry.
- NFR-MAINT-2: Слоистая структура: `<module>_types.h`, `<module>.h`, `<module>.cpp`, `<module>_engine.cpp`, `<module>_led.h`, `<module>_engine.h`.
- NFR-MAINT-3: Единый порядок функций в `.cpp`.
- NFR-MAINT-4: Stateless-хелперы — в `common/` или `<компонент>/common_module.*` (namespace `ns_<dirname>`); дублирование запрещено.
- NFR-MAINT-5: Стиль кода сохраняется; новые комментарии — на русском; `#elif`/`#else` в условных блоках запрещены.

---

## 5. Ограничения проектирования

### 5.1. Аппаратные и платформенные

- CON-1: Платформы — `espressif8266` (D1 mini; 4 МБ flash, 2 МБ FS, ldscript `eagle.flash.4m2m.ld`) и `espressif32` (WROOM/CAM/C3); framework — Arduino.
- CON-2: ФС — **LittleFS**. ESP32 (все env, включая macros): единая `partitions_esp32.csv` (app0/app1 0x170000, spiffs 0x10E000, sysid/nvs_key); путь форсируется `python/0_esp32_common.py`. `partitions_esp32_macro.csv` удалён.
- CON-3: Два OTA-слота — обязательное условие FOTA.
- CON-4: `module_macros` — только ESP32.
- CON-5: Платформенные различия — в `#if ESP32`/`#if ESP8266`; новые блоки — только `#if`/`#endif`.

### 5.2. Сборочные

- CON-6: `src/modules_registry.cpp/.h` — генерируемые, не в git; пересоздаются pre-скриптом `1_registry_pre_build.py` под текущий env.
- CON-7: Порядок скриптов: `0_esp32_common` → `1_registry_pre_build` → `2_version_builder` → `3_module_version_gen` → `4_fs_builder` → `5_set_fs_data_dir` (pre); `6_copy_fw` → `7_copy_fs` (post).
- CON-8: Компоненты — отдельные репозитории; для сборки устройства должны быть склонированы оно само и все модули из его `.ini`.
- CON-9: env-конфиги компонентов перечисляются в `extra_configs` явными путями (неиспользуемые закомментированы; glob-маски удалены); при смене `src_filter`/`build_flags` нужна перегенерация registry.
- CON-10: Инструменты — PlatformIO (VSCode); монитор 115200, скорость загрузки 921600.
- CON-11: Выбор ISP/SWD — через `src_filter` (подключается один `submodule_*`), а не через `#if PROGTYPE_*`.

### 5.3. Организационные

- CON-12: Внешние зависимости ограничены `lib_deps`: ArduinoJson 7, ESPAsyncWebServer-esphome, AsyncTCP-esphome (ESP32) / ESPAsyncTCP + ESPAsyncUDP (ESP8266), NeoPixelBus, LiquidCrystal_I2C.
- CON-13: Форк `ESPAsyncWebServer.h` в `src/` перекрывает версию из `libdeps` (include path `-Isrc`).
- CON-14: Лицензия — «as-is» (см. README).

---

## 6. Интерфейсы

### 6.1. Пользовательский интерфейс (Web UI)

- UI-1: Единый каркас: `page_head.html` (статическое меню Main/NTP/System/WiFi/OTA/Resources + правый столбец из `web/_menu.html` модулей) и `page_bottom.html`.
- UI-2: Общие JS: `GetJson.js` (`GetJson`, `GetText`, `ApplyJson`, `ParseCVT`, `ApplyCVT`) и `GetMarkup.js`; дублирование `applyCvtData` запрещено.
- UI-3: `GetMarkup.js` вставляет фрагмент на месте тега `<markup>` (`replaceWith`), **не** перезаписывая `document.body.innerHTML`.
- UI-4: Сохранение настроек — AJAX `fetch` без перезагрузки; ответ `text/plain "OK"`.
- UI-5: Периодический опрос времени/состояния — только там, где нужен (пример — `module_template`, `state.html`).
- UI-6: Страница управления модулями `state.html` (список namespace и режимы off/auto/macro) и `macros.html` (менеджер сценариев) — обе в `module_macros`.
- UI-7: `update.html` (MD5-верификация `spark-md5.js`, прогресс) и `otaclient.html`.
- UI-8: Программатор: `project.html` (проект/чип), `prog.html` (загрузка/удаление/программирование), `avrcfg.html` (фьюзы AVR).

### 6.2. Программный интерфейс (HTTP API)

- API-1: Текстовые ответы — `text/plain "OK"` либо CVT-строки (`ключ|тип|значение`).
- API-2: JSON-ответы: `/state/catalog`, `/state/info`, `/state/modules` (в сборке с `module_macros`), `/fs/info`, `/fs/list`, `/i2cmapper/scan`, `/otaclient/teststatus`, `/editor/list`, `/macros/list`, `/all`, `/_version_fs.json`.
- API-3: Все рабочие маршруты компонентов защищены `checkAuth`; публичны только вход/восстановление и captive-portal-эндпоинты.
- API-4: Ресурсная шина: `GET /state/set?name=<ns.field>&value=<v>`, `GET /state/call?name=<ns.func>&args=...`, `GET /state/info?name=...`. Типы: BOOL/I32/F32 (3 знака)/STR/TIME/ENUM.
- API-5: Async-функции: `call` возвращает код запуска, результат — через callback/событие; таймаут по умолчанию 10 с.
- API-6: Софт-интерфейс компонента: `begin(ModContext&)`, `web_Init()`, `loop()`, `register_resources()`; `ModContext = { fs, hostname, password }`.
- API-7: Планировщик: `SetTask`, `SetTimerTask`, `DelTimerTask`; `every`/`after`/`cancel` (`core_task`).
- API-8: Терминальные команды (см. 6.3) — публичный отладочный интерфейс.

### 6.3. Последовательный терминал (115200)

| Команда | Назначение | Доступность |
|---------|-----------|-------------|
| `help [module]` | список модулей/команд или справка модуля | всегда |
| `sys` (алиасы `?`, `info`, `ver`, `stat`, `name`, `serial`, `auth`, `reset`, `id`) | состояние системы, серийник/имя, auth, перезагрузка (y/n) | всегда |
| `sys mode [<name|index>]` | режим ядра: init/normal/ota/fs_update/prog/test | всегда |
| `sys time/tz/dst/sync/save` | время, TZ/DST, источники синхронизации, сохранение | всегда |
| `echo` | эхо-тест | всегда |
| `fs ls [-r] [path]` | список файлов | всегда |
| `ntp show/period/server/sync` | NTP | всегда |
| `wifi show/slot/set/sys/apply/connect/clients` | Wi-Fi | всегда |
| `task list` | активные задачи EERTOS | всегда |
| `led <times> <mask>` | тест светодиода | всегда |
| `udp show/status/send/test/set/apply/save/stop` | UDP broadcast/телеметрия | только `module_udp` |
| `ds3231 show/time/set/temp/alarm1/alarm2/alarms/sqw/sqr/autocor/save` (+ алиасы `ds-*`) | DS3231 | только `module_ds3231` |
| `macro list/reload/run/stop/prio/msg/btn` | макросы/сценарии | только `module_macros` |
| `i2c show/scan/ping` (алиас `i2c-scan`) | сканер шины I2C | только `module_i2c-mapper` |
| `lux` | люксметр VEML7700 | только `module_veml7700` |
| `templ` | эталон шаблона модуля | только `module_template` |
| `clock show/step/dir/en/sled/sens/n/cnt/mode/pol/set/save/xx00/12xx/1200` (+ алиасы `c-*`) | механические часы | только `device_clock-mech` |
| `ring show/en/sens/home/cnt/mode/trn/time/save` (+ алиасы `r-*`) | часы с боем | только `device_mech-ring` |

Команды модулей регистрируют сами модули через `TerminalRegisterModule()` в своём `begin()`;
в `core_terminal` команд модулей нет. Разрушительные операции — через `TerminalConfirm()`.
Отладочные команды программатора (`flash`/`flash2`/`stm32`/`swdf`/`avr`) в текущем коде
отсутствуют; планируются `isp`/`swd`.

### 6.4. Аппаратные интерфейсы

Аппаратные интерфейсы **опциональных** компонентов описаны в `AGENTS.md` этих компонентов; ниже — сводная таблица со ссылками. Ядровые строки (светодиод, кнопка AP) остаются здесь.

| Интерфейс | Назначение | Выводы по умолчанию | Компонент | Документация |
|-----------|-----------|---------------------|-----------|--------------|
| AVR ISP | MISO/MOSI/SCK/RST | 19 / 23 / 18 / 5 | `submodule_isp` | `src/module_program/AGENTS.md` |
| STM32 SWD | CLK/DATA | 21 / 19 | `submodule_swd` | `src/module_program/AGENTS.md` |
| RP2040 SWD | CLK/DATA | 21 / 19 | `submodule_rpico` | `src/module_program/AGENTS.md` |
| I2C (DS3231) | SDA/SCL | ESP32 21/22, ESP8266 4/5 | `module_ds3231` | `src/module_ds3231/AGENTS.md` |
| I2C (LCD) | SDA/SCL | ESP32 21/22, ESP8266 4/5 | `module_lcd-i2c` | `src/module_lcd-i2c/AGENTS.md` |
| I2C (сканер) | SDA/SCL | ESP32 21/22, ESP8266 4/5 | `module_i2c-mapper` | `src/module_i2c-mapper/AGENTS.md` |
| I2C (VEML7700) | SDA/SCL | ESP32 21/22, ESP8266 4/5 | `module_veml7700` | `src/module_veml7700/AGENTS.md` |
| I2C (RDA5807M) | SDA/SCL | ESP32 21/22, ESP8266 4/5 | `module_RDA5807m` | `src/module_RDA5807m/AGENTS.md` |
| WS2812 (лента) | DATA | из `config_rgb.json` | `module_rgb` | `src/module_rgb/AGENTS.md` |
| WS2812 (матрица) | DATA | 16 | `device_electronica7_rgb` | `src/device_electronica7_rgb/AGENTS.md` |
| WS2812 (проекционные часы) | DATA | 16 | `device_projection_clock` | `src/device_projection_clock/AGENTS.md` |
| DS3231 SQW/INT# | прерывание | 13 | `module_ds3231` (канонично), `device_clock-mech`, `device_mech-ring` | `src/module_ds3231/AGENTS.md` |
| Шаговый драйвер | STEP/DIR/EN | 12 / 33 / 14 | `device_clock-mech` | `src/device_clock-mech/AGENTS.md` |
| Датчики часов | SENS_MIN/SENS_HOUR | 26 / 25 | `device_clock-mech` | `src/device_clock-mech/AGENTS.md` |
| Подсветка датчиков | SENS_LED | 27 | `device_clock-mech`, `device_mech-ring` | `src/device_clock-mech/AGENTS.md` |
| Бой часов | STEP/EN/SENS | 17 / 16 / 32 | `device_mech-ring` | `src/device_mech-ring/AGENTS.md` |
| Статусный светодиод | CONNECTION_LED | 2 (ESP8266/ESP32), 4 (cam), `-1` = выкл | `core_led` | TRS §3.1.7 |
| Кнопка AP | AP_ENABLE_BUTTON | `-1` = выкл | `core_wifi` | TRS §3.1.3 |
| GPIO-демо (шаблон) | GPIO1/GPIO2 | ESP32 32/33, ESP8266 16/14 | `module_template` | `src/module_template/AGENTS.md` |

---

## 7. Требования к данным

### 7.1. Файлы конфигурации на FS

Ядровые конфиги:

| Файл | Владелец | Основные поля |
|------|----------|---------------|
| `config_sys.json` | core_sys | `deviceName`, `deviceSerial` |
| `secret.json` | core_sys | `auth`, `user`, `pass`, `secq`, `seca` |
| `_version_fs.json` | 4_fs_builder (генерация) | версия FW, список модулей, статистика ФС, git-инфо, build_info |
| `config_wifi0..3.json` | core_wifi | `ssid`, `pass`, `dhcp`, `ip[4]`, `netmask[4]`, `gateway[4]`, `dns[4]` |
| `config_wifi.json` | core_wifi | `scantime`, `aptime`, `busmode`, `scan_retries` |
| `config_ntp.json` | core_ntp | `ntp0`, `ntp1`, `ntp2`, `NTPperiod` |
| `config_time.json` | core_sys | `timeZone`, `daylight`, `syncIntervalS`, `sources.<name>.{prio,enabled}` |
| `config_state.json` | core_state | `test_timeout_s`, `op_timeout_s` |

Конфиги **опциональных** модулей и устройств (полное описание полей — в `AGENTS.md` владельца):

| Файл | Владелец | Документация |
|------|----------|--------------|
| `config_prog.json`, `prog_filelist.json` | module_prog | `src/module_program/AGENTS.md` |
| `avrisp_cfg.json` | submodule_isp | `src/module_program/AGENTS.md` |
| `swd_cfg.json` | submodule_swd | `src/module_program/AGENTS.md` |
| `rpico_cfg.json` | submodule_rpico | `src/module_program/AGENTS.md` |
| `config_udp.json` | module_udp | `src/module_udp/AGENTS.md` |
| `config_ds3231.json` | module_ds3231 | `src/module_ds3231/AGENTS.md` |
| `config_veml7700.json` | module_veml7700 | `src/module_veml7700/AGENTS.md` |
| `config_rda5807m.json` | module_RDA5807m | `src/module_RDA5807m/AGENTS.md` |
| `config_lcd-i2c.json` | module_lcd-i2c | `src/module_lcd-i2c/AGENTS.md` |
| `config_macros.json` | module_macros | `src/module_macros/AGENTS.md` |
| `config_otaclient.json` | module_otaclient | `src/module_otaclient/AGENTS.md` |
| `config_rgb.json` | module_rgb | `src/module_rgb/AGENTS.md` |
| `config_template.json` | module_template | `src/module_template/AGENTS.md` |
| `config_clock-mech.json` | device_clock-mech | `src/device_clock-mech/AGENTS.md` |
| `config_ring-mech.json` | device_mech-ring | `src/device_mech-ring/AGENTS.md` |
| `config_e7rgb.json` | device_electronica7_rgb | `src/device_electronica7_rgb/AGENTS.md` |
| `config_proj_clock.json` | device_projection_clock | `src/device_projection_clock/AGENTS.md` |

### 7.2. Данные пользователя на FS

- Файлы прошивок в корне FS (`firmware.bin`, `littlefs.bin`, пользовательские `.bin`/`.hex`) и `prog_filelist.json`.
- Сценарии макросов `/macros/*.lua`; шрифты `/e7fonts/*.fnt`.
- Статические веб-файлы, собранные `4_fs_builder.py` в `web_debug/web_<env>/`.

### 7.3. Форматы прошивок

- **Intel HEX** — построчный разбор с CRC, контролем адресов/переполнения; в AVR-пути загружается целиком, в SWD-пути — потоковая запись страницами.
- **BIN** — потоковое чтение постранично (`.bin`/`.binary`).
- Имена OTA-файлов: `<ENV>-FIRMWARE-<VERSION>.bin`, `<ENV>-FILESYS-<VERSION>.bin` (шаблоны `firmware.bin`/`littlefs.bin`, разделители `-FIRMWARE-`/`-FILESYS-`).

### 7.4. Версионирование

- Формат: `MAJOR.MINOR.DATE.BUILD`, например `0.082.20260912_2233.1530`.
- Счётчики: `version_counter.txt` (MAJOR/MINOR), `build_counter.txt` (BUILD); MINOR инкрементируется при смене git-commit проекта, BUILD — при каждой сборке.
- Генерируемые (не в git): `version.h`, `.version_hashes`, `version_counter.txt`, `build_counter.txt`, `modules_registry.*`; заголовки `*_version.h` отслеживаются в git.
- Версии компонентов независимы; инкрементируются при изменении хеша содержимого (последний коммит, затрагивающий папку).

### 7.5. Хранение и доступ

- Все конфиги — в LittleFS в корне; доступ только через `core_json`.
- `secret.json` вне доступа браузера ФС при `HIDE_SECRET`; в репозиторий не коммитится.
- Сохранение конфигов — только по явному действию (web/терминал/bus `save`), не из периодических задач.

---

## 8. Критерии приёмки

### 8.1. Функциональные (сквозные сценарии)

- AC-1: Устройство поднимает AP при отсутствии сохранённой сети; captive portal открывается; после ввода данных подключается к сети.
- AC-2: Веб-интерфейс открывается по hostname/mDNS и IP; меню содержит пункты всех включённых модулей; страницы отображаются без ошибок в консоли браузера.
- AC-3: Авторизация обязательна для рабочих маршрутов; при `HIDE_SECRET` `/secret.json` возвращает 403.
- AC-4: NTP-синхронизация выполняется после подключения; ресурсы `time.now/valid/source` корректны (владелец — `core_sys`).
- AC-5: Веб-обновление: файл с корректным именем принимается, MD5 подтверждается, устройство перезагружается с новой версией; при несоответствии версии — предупреждение; запись `littlefs.bin` монтирует новую ФС.
- AC-6: `module_otaclient` при доступном сервере обнаруживает новую версию, скачивает и прошивает; при недоступном — сообщает об ошибке без блокировки.
- AC-10: `/state/catalog` содержит ресурсы всех включённых компонентов; `/state/set` и `/state/call` работают; ошибки соответствуют кодам `-1..-13`.

**AC-TIME (подсистема виртуального времени `core_sys`):**

- AC-TIME-1: `/state/catalog` содержит все `time.*`, владелец — namespace `time`.
- AC-TIME-2: только NTP: `time.sources == "ntp"`; после синка `time.valid == true`, `time.hour/minute/second` корректны.
- AC-TIME-3: только DS3231: `time.sources == "ds3231"`; батарейка жива — `time.valid == true`.
- AC-TIME-4: NTP синкнут → активен `ntp`; NTP устарел (sync старше `NTP_STALE_S`) → `ds3231`, `time.source_changed`; возврат NTP → `ntp`.
- AC-TIME-5: DS3231 с OSF=1: `status() == "osf (battery low?)"`, невалиден.
- AC-TIME-6: смена TZ/DST через `/time/save`: `time.tz`/`time.dst` меняются, `time.tz_changed`, NTP переустанавливает; `/config_time.json` персистится; `config_ntp.json` не хранит TZ.
- AC-TIME-7: `/time/sources` возвращает все зарегистрированные источники (включая disabled).
- AC-TIME-8: `time.set` пишет в TimeLib и в DS3231, не пишет в NTP.
- AC-TIME-9: `time.sync_from("ds3231")` форсирует опрос, обновляет `time.now`/`time.source`.
- AC-TIME-10: при отсутствии валидных источников `time.valid == false`, но `time.now`/`time.hour` идут (+1/сек от последнего валидного).
- AC-TIME-11: `TestCore32`, `TestCore8266`, `esp32_clock-mech` собираются; сгенерированный `core_begin` содержит `core_sys.startTimeService()` и `core_ntp.registerTimeSource()`, `modules_begin` — `module_ds3231.registerTimeSource()`.
- AC-TIME-12: потребители не включают `module_ds3231.h`/`core_ntp.h` и не имеют `_config.timeSource`.
- AC-TIME-13: backward-jump — устаревший DS3231 не становится активным; `status == "time in past (use time.sync_from)"`; откат разрешён через `/time/sync` или `time.set`.
- AC-TIME-14: `/time/sync?source=<name>` вызывает `get()` вне расписания; следующий tick — по обычному интервалу.
- AC-TIME-15: `source_invalid` эмитится ровно один раз на переходе `validLast` true→false.

> Критерии приёмки **опциональных** компонентов вынесены в `AGENTS.md` этих компонентов: AC-7/AC-8 — `src/module_program/AGENTS.md`; AC-9 — `src/module_editor/AGENTS.md`; AC-11 — `src/module_macros/AGENTS.md`; AC-12 — `src/device_electronica7_rgb/AGENTS.md`; AC-13 — `src/device_clock-mech/AGENTS.md`; AC-14 — `src/module_udp/AGENTS.md`; AC-15 — `src/module_template/AGENTS.md`; AC-VEML — `src/module_veml7700/AGENTS.md`; AC-RDA — `src/module_RDA5807m/AGENTS.md`; AC-PCLK — `src/device_projection_clock/AGENTS.md`.

### 8.2. Нефункциональные

- AC-16: Прошивка для каждого целевого env собирается без блокирующих ошибок (`pio run -e <env>`).
- AC-17: Артефакты появляются в `proj_fwbins/<ENV>-FIRMWARE-<VERSION>.bin` и `<ENV>-FILESYS-<VERSION>.bin`.
- AC-18: `_version_fs.json` в корне ФС содержит версию, список компонентов и статистику.
- AC-19: `modules_registry.cpp` содержит вызовы только для компонентов выбранного env (без `#if`) и перегенерируется при смене env.
- AC-20: Устройство не уходит в циклический ресет; при неисправном Wi-Fi — предсказуемое поведение без watchdog-сбоев.
- AC-21: Heap-бюджет макросов соблюдается (`/macros/heap`); открытие `macros.html` не вызывает `abort()`.
- AC-22: Ни один `module_*`/`device_*` не компилируется без ядра; сборка ядра без внешних компонентов (`TestCore32`/`TestCore8266`) работает.

### 8.3. Открытые требования (не реализовано; учесть при приёмке)

- OPEN-1: bus-функция `<namespace>.save` реализована у `device_electronica7_rgb` (`e7.save`), `module_veml7700` (`veml7700.save`), `device_projection_clock` (`proj_clock.save`) и ядра `core_ota` (`ota.save`, no-op); у остальных ядер/модулей `save` отсутствует. Масштабировать правило apply/save на все компоненты с resource-bus.
- OPEN-3: **закрыт** — guard от цикла `esp_wifi_init` (`WIFI_SCAN_FAILED` → бэкофф → рестарт) проверен на плате 2026-11-17: бэкофф 20 с, рестарт на 5-й неудаче, отсрочка в длительных режимах ограничена 60 с. Подробности — `AGENTS.md`, «Сессия 2026-11-17: аудит ядра».
- OPEN-8: `targets/targets_user.ini` закомментирован в `extra_configs` и опционален (может отсутствовать — PlatformIO это допускает); `src/module_rgb/esp32_macrotest.ini` упомянут в `extra_configs`, но файла нет — открыто.
- OPEN-11: **закрыт** (2026-11-27) — env `TestCore32`/`TestCore8266` перенесены в `targets/targets_core.ini`, который подключён в `extra_configs` всегда; L3 (`tests/compile_matrix/run_matrix.py`, AC-22) и соответствующие job'ы CI работают в чистом клоне ядра.
- OPEN-12: **закрыт** (2026-11-27) — CI ограничен ядром: `platformio_ci.yml` собирает `esp32`/`esp8266`/`esp32cam` (без env с `module_*`/`device_*`), `tests-core.yml` ставит платформы ESP и гоняет L1+L2+L3, включая сборку `TestCore32`/`TestCore8266`. Env с внешними компонентами в CI намеренно не собираются: их репозитории в клоне ядра отсутствуют.

> Открытые требования **опциональных** компонентов вынесены в `AGENTS.md`: OPEN-4/OPEN-5 — `src/module_macros/AGENTS.md`; OPEN-7 — `src/module_rgb/AGENTS.md` (ссылки из `module_gpio`, `module_editor`); OPEN-9 — `src/module_program/AGENTS.md`. OPEN-10 **закрыт**: корневой `README.md` дополнен разделами `core_state`/`core_task`/`module_macros`.

---

## Приложение A. Определения `define` и флагов сборки

| Флаг | Значение | Документация |
|------|----------|--------------|
| `USE_LITTLEFS` | Включить LittleFS (задаётся в env ESP8266/ESP32) | ядро |
| `HIDE_SECRET` | Скрыть `secret.json` из браузера ФС (403) | TRS §3.1.2 |
| `HIDE_CONFIG` | Скрыть `config_sys.json` из браузера ФС (403) | TRS §3.1.1 |
| `RELEASE` | Превратить все отладочные макросы в пустышки | TRS §4.5 (NFR-MAINT-5) |
| `CONNECTION_LED` | GPIO статусного светодиода: в env — 2 (ESP8266/ESP32), 4 (esp32cam); fallback в `main.h` — `-1` (выключено) | TRS §3.1.7 |
| `AP_ENABLE_BUTTON` | GPIO кнопки принудительного AP (`-1` — выключено) | TRS §3.1.3 |
| `PROGTYPE_ISP` | Сборка с AVR ISP (определяется env/`src_filter`) | `src/module_program/AGENTS.md` |
| `PROGTYPE_SWD` | Сборка с STM32 SWD | `src/module_program/AGENTS.md` |
| `PROGTYPE_RPICO` | Сборка с RP2040 SWD (Raspberry Pi Pico) | `src/module_program/AGENTS.md` |
| `PIN_MISO` / `PIN_MOSI` / `PIN_SCK` / `PIN_RST` | Выводы ISP | `src/module_program/AGENTS.md` |
| `SWDPIN_CLK` / `SWDPIN_DATA` | Выводы SWD | `src/module_program/AGENTS.md` |
| `MODULE_UDP` | Модуль UDP broadcast | `src/module_udp/AGENTS.md` |
| `MODULE_EDITOR` | Модуль редактора ФС | `src/module_editor/AGENTS.md` |
| `MODULE_GPIO` | Модуль GPIO | `src/module_gpio/AGENTS.md` |
| `MODULE_LCD_I2C` | Модуль LCD I2C | `src/module_lcd-i2c/AGENTS.md` |
| `MODULE_DS3231` | Модуль DS3231 | `src/module_ds3231/AGENTS.md` |
| `MODULE_VEML7700` | Модуль люксметра VEML7700 | `src/module_veml7700/AGENTS.md` |
| `MODULE_RDA5807M` | Модуль FM/RDS-приёмника RDA5807M (freeze) | `src/module_RDA5807m/AGENTS.md` |
| `MODULE_MACROS` | Модуль макросов (ESP32) | `src/module_macros/AGENTS.md` |
| `MODULE_OTACLIENT` | OTA-клиент (внедряется в core-группы) | `src/module_otaclient/AGENTS.md` |
| `MODULE_RGB` | Модуль RGB | `src/module_rgb/AGENTS.md` |
| `MODULE_I2C_MAPPER` | Модуль сканера I2C | `src/module_i2c-mapper/AGENTS.md` |
| `MODULE_TEMPLATE` | Шаблон модуля | `src/module_template/AGENTS.md` |
| `DEVICE_CLOCKMECH` / `DEVICE_RINGMECH` / `DEVICE_E7RGB` | Устройства | `src/device_clock-mech/AGENTS.md`, `src/device_mech-ring/AGENTS.md`, `src/device_electronica7_rgb/AGENTS.md` |
| `DEVICE_PROJ_CLOCK` | Проекционные часы ЧЧ:ММ:СС | `src/device_projection_clock/AGENTS.md` |
| `DS3231_SQW_PIN` | Пин SQW/INT# DS3231 (по умолчанию 13) | `src/module_ds3231/AGENTS.md` |
| `E7_USE_RMT` | Использовать RMT-метод NeoPixelBus в `device_electronica7_rgb` | `src/device_electronica7_rgb/AGENTS.md` |
| `PROJ_CLOCK_USE_RMT` | Использовать RMT-метод NeoPixelBus в `device_projection_clock` | `src/device_projection_clock/AGENTS.md` |
| `JSON_DUMP_LOG` | Включить дамп JSON в лог (по умолчанию выключен) | TRS §3.1.6 |
| `DEBUG_*` | Отладочные макросы по компонентам (`DEBUGSYS`, `DEBUG_CORE_WIFI`, `DEBUGNTP`, `DEBUGOTA`, `DEBUGJSON`, `DEBUGLOGLED`, `DEBUGSTATE`, `DEBUGTASK`, `DEBUG_PROG`, `DEBUG_ISP`, `DEBUG_SWD`, `DEBUG_UDP`, `DEBUGEDITOR`, `DEBUGDS3231`, `DEBUGLCD`, `DEBUGMACROS`, `DEBUGOTACLIENT`, `DEBUG_RGB`, `DEBUGI2CMAPPER`, `DEBUGTEMPLATE`, `DEBUG_GPIO`, `DEBUG_CLOCKMECH`, `DEBUG_RINGMECH`, `DEBUG_E7RGB`, `DEBUG_VEML7700`, `DEBUG_RDA5807M`, `DEBUG_PROJ_CLOCK`) | ядро/`AGENTS.md` модулей |

---

**Конец документа TRS.md.**

