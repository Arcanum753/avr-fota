# EspModular-Core: архитектура и система сборки

## Обзор

Универсальная прошивка для **ESP8266** и **ESP32** с веб-интерфейсом для программирования AVR (AtMega/AtTiny) и STM32 микроконтроллеров по локальной сети, а также для удалённого управления устройствами. Форк [FSBrowserNG](https://github.com/gmag11/FSBrowserNG) с логикой ISP-программирования из [Standalone-Arduino-AVR-ISP-programmer](https://github.com/adafruit/Standalone-Arduino-AVR-ISP-programmer/) и логикой SWD из [ESP32_nRF52_SWD](https://github.com/atc1441/ESP32_nRF52_SWD) / [blackmagic](https://codeberg.org/blackmagic-debug/blackmagic).

## Правило для ИИ-агента: otasyncer-server

- Главный и **единственный** репозиторий сервера — `D:\github\avr-fota\otasyncer-server`.
- Все изменения сервера (`app.py`, `templates/`, `static/`, `config.json`, `requirements.txt`, `AGENTS.md`) вносить только в него.
- Отдельные клоны `otasyncer-server` вне `EspModular-Core` не использовать, не синхронизировать и считать устаревшими.
- Git-операции выполнять в `D:\github\avr-fota\otasyncer-server` (это отдельный git-репозиторий внутри проекта).

## Соглашения о стиле кода

- **Сохранять существующий стиль кода.** Не менять форматирование, отступы, расположение скобок или пробелы без необходимости.
- **Запрещён `#elif`.** Все условные блоки оформляются только через `#if` / `#endif`. Никаких `#elif`/ `#else`. 
- **Новые комментарии — на русском языке.** Существующие комментарии (на любом языке) сохранять как есть, если они остаются актуальными. Устаревшие комментарии можно удалять или обновлять, заменяя на русский.

## Архитектура

### Модульная структура

Проект разделён на **две категории**:

1. **Ядра (`core_*`)** — присутствуют всегда, обеспечивают базовую функциональность
2. **Модули (`module_*`)** — опциональны, добавляются через `src_filter` в конфиге таргета (define-флаг `MODULE_*` выводится из `src_filter` автоматически)
3. **Устройства (`device_*`)** — опциональны, добавляются через `src_filter` в конфиге таргета. Используются для устройств со стабильным железом.

Субмодули (`submodule_*`) наследуются от `Class_ProgBase` и реализуют конкретных программаторов. Базовая логика программатора находится в `module_prog/`.

### Мульти-репозиторная компоновка

Ядро — единый git-репозиторий (этот файл). Компоненты (`module_*`, `device_*`, контейнер
программатора) — **отдельные git-репозитории**, которые клонируются пользователем в `src/<имя>`
(устройства и модули — по репозиторию на компонент). Исключения:

- `src/module_template/` остаётся в ядре — эталон для создания новых модулей.
- Программатор — один репозиторий-контейнер `module_program`, клонируется в `src/module_program/`
  и содержит вложенные компоненты `module_prog/`, `submodule_isp/`, `submodule_swd/`,
  `submodule_rpico/` (выбор ISP/SWD/RP2040 — через env, как раньше). Тулинг и python-скрипты
  умеют работать с вложенными компонентами (`src/<dir...>/<name>`), генератор registry ищет
  `<name>.ini` по полному пути.

Сборка набора: клонировать нужные репозитории в `src/` → env-файлы компонентов (`.ini`)
перечисляются в `[platformio] extra_configs` **явными путями** (неиспользуемые закомментированы) →
при добавлении компонента его `.ini` вносится в список вручную → выбрать env и собрать.
Репозиторий ядра игнорирует внешние папки через `.gitignore` (`/src/module_*/`, `/src/device_*/`,
`!/src/module_template/`).

**Репозитории (под аккаунтом `Arcanum753`, ветка `main`):**

| Репозиторий | Папка в `src/` | Содержимое |
|-------------|----------------|------------|
| `EspModular-Core` | — (ядро) | этот репозиторий: core_*, common, core_sys, core_web, python/, targets/, `module_template` |
| `module_program` | `src/module_program/` | контейнер программатора: `module_prog/` + `submodule_isp/` + `submodule_swd/` + `submodule_rpico/` |
| `module_udp` | `src/module_udp/` | UDP broadcast |
| `module_editor` | `src/module_editor/` | файловый редактор FS (форк Ace) |
| `module_ds3231` | `src/module_ds3231/` | часы реального времени DS3231 |
| `module_gpio` | `src/module_gpio/` | GPIO через web |
| `module_lcd-i2c` | `src/module_lcd-i2c/` | LCD I2C |
| `module_macros` | `src/module_macros/` | макросы/сценарии |
| `module_otaclient` | `src/module_otaclient/` | OTA-клиент |
| `module_progclient` | `src/module_progclient/` | Синхронизация прошивок целевого МК (ESP32) |
| `module_rgb` | `src/module_rgb/` | RGB-матрица (WS2812) |
| `module_i2c-mapper` | `src/module_i2c-mapper/` | I2C-сканер |
| `module_RDA5807m` | `src/module_RDA5807m/` | FM/RDS-приёмник RDA5807M, источник времени (**freeze**) |
| `module_veml7700` | `src/module_veml7700/` | люксметр VEML7700 (I2C) |
| `module_bmp280` | `src/module_bmp280/` | датчик температуры и давления BMP280 (I2C) |
| `module_ccs811` | `src/module_ccs811/` | датчик качества воздуха CCS811 (I2C) |
| `module_hdc1080` | `src/module_hdc1080/` | датчик температуры и влажности HDC1080 (I2C) |
| `module_uart2tcp` | `src/module_uart2tcp/` | UART2↔TCP/WebSocket мост (веб-терминал `term.min.js`) |
| `module_sd` | `src/module_sd/` | SD-карта по SPI (FAT32, ESP32), **черновик**; публичный API для потребителей |
| `device_clock-mech` | `src/device_clock-mech/` | часы механические |
| `device_mech-ring` | `src/device_mech-ring/` | часы механические с боем |
| `device_electronica7_rgb` | `src/device_electronica7_rgb/` | часы Электроника-7 RGB |
| `device_projection_clock` | `src/device_projection_clock/` | проекционные часы ЧЧ:ММ:СС (60 LED) |

**Локальная разработка:** в рабочей копии ядра все компоненты клонированы в `src/` (у каждого
своя `.git`, ветка `main`). Ядро их игнорирует. Коммиты/пуши выполняются отдельно в каждой папке;
правки «всё сразу» — как обычные изменения файлов в одном окне VS Code. `module_template` — часть
ядра (не клон).

### Ядровые модули (компилируются всегда)

| Модуль | Каталог | Назначение |
|--------|-----------|---------|
| `core_sys` | `src/core_sys/` | Ядро системы: идентичность (имя/серийник) в **защищённом хранилище** (`IDS2`, раздел `sysid` на ESP32; на ESP8266 — EEPROM `IDS1`), `config_sys.json`, HTTP-аутентификация/восстановление (логин/пароль и `secq`/`seca` — тоже в защищённом хранилище на ESP32; на ESP8266 — `secret.json`), Wi-Fi слот 0 (SSID+пароль) на ESP32, информация о системе (причина сброса, chipinfo, about), централизованное чтение версии FS (`_version_fs.json`), **подсистема виртуального времени** (реестр источников, `time.*`, TZ/DST, `config_time.json`), EERTOS |
| `core_fs` | `src/core_fs/` | Файловая система: страница **Filesystem**, HTTP API `/fs/*` (info/list/download/create/mkdir/rename/delete/upload), без редактора; используется `otasyncer-server` для снимков настроек. Не публикуется в resource-bus/макросах |
| `core_wifi` | `src/core_wifi/` | Wi-Fi клиент/AP, управление 4 профилями, сканирование |
| `core_ntp` | `src/core_ntp/` | NTP-клиент с 3 серверами (основной + 2 запасных); **источник времени** для `core_sys` (namespace `ntp`, read-only) |
| `core_ota` | `src/core_ota/` | Самообновление (FOTA) через web, проверка версии FS |
| `core_json` | `src/core_json/` | Утилиты JSON (сохранение/загрузка/разбор) |
| `core_led` | `src/core_led/` | Макросы индикации светодиодом (WiFi, ошибки, успех, ожидание) |
| `core_terminal` | `src/core_terminal/` | Последовательный терминал: ввод/вывод, справка, подтверждения; команды регистрируют модули |
| `core_state` | `src/core_state/` | Ресурсная шина: реестр ресурсов, события, async-вызовы, режимы ядра (`system.mode`), глобальная аренда занятости (`busy`) |
| `core_task` | `src/core_task/` | Именованные задачи поверх EERTOS (`every`/`after`/`cancel`) + диагностика переполнения |

Редактор FS ранее входил в ядро (`core_editor`); теперь это **опциональный** `module_editor`
(отдельный репозиторий, включается флагом `-D MODULE_EDITOR`, инициализируется в
`modules_begin()`/`modules_web_Init()` через registry). В `core_begin()` его больше нет.

### Опциональные модули

Флаги `MODULE_*`/`PROGTYPE_*` ниже **не указываются в `build_flags` вручную**: они
автоматически генерируются в `src/modules_defines.h` из модулей, перечисленных в `src_filter`
(генератор `python/module_registry_gen.py`; см. «Механизм подключения»). В `build_flags`
остаются только отладочные (`-D DEBUG_*`) и специфичные флаги (пины, `USE_LITTLEFS` и т.п.).

| Модуль | Флаг | Назначение |
|--------|------|---------|
| `module_program` (репо) | `-D PROGTYPE_ISP` | AVR-ISP программатор (AtMega/AtTiny): `src/module_program/module_prog` + `.../submodule_isp` |
| `module_program` (репо) | `-D PROGTYPE_SWD` | SWD программатор (STM32 F1/F4): `src/module_program/module_prog` + `.../submodule_swd` |
| `module_program` (репо) | `-D PROGTYPE_RPICO` | SWD программатор RP2040 (Raspberry Pi Pico): `src/module_program/module_prog` + `.../submodule_rpico` |
| `module_gpio` | `-D MODULE_GPIO` | Управление GPIO через web |
| `module_lcd-i2c` | `-D MODULE_LCD_I2C` | Управление LCD I2C дисплеем (LiquidCrystal_I2C, маски date/time, подсветка) |
| `module_ds3231` | `-D MODULE_DS3231` | Часы реального времени DS3231 |
| `module_macros` | `-D MODULE_MACROS` | Макросы/сценарии |
| `module_rgb` | `-D MODULE_RGB` | RGB-матрица (NeoPixelBus/WS2812) |
| `module_udp` | `-D MODULE_UDP` | UDP broadcast для обнаружения устройств |
| `module_otaclient` | `-D MODULE_OTACLIENT` | OTA-клиент (автообновление с удалённого сервера) |
| `module_progclient` | `-D MODULE_PROGCLIENT` | Автосинхронизация прошивок целевого МК с `otasyncer-server` (ESP32) |
| `module_template` | `-D MODULE_TEMPLATE` | Шаблон модуля — основа для создания новых модулей (в ядре) |
| `module_i2c-mapper` | `-D MODULE_I2C_MAPPER` | Сканер шины I2C (веб-интерфейс, Wire0) |
| `module_veml7700` | `-D MODULE_VEML7700` | Люксметр VEML7700 (I2C), ресурсы `veml7700.lux/available` |
| `module_bmp280` | `-D MODULE_BMP280` | Датчик температуры/давления BMP280 (I2C), ресурсы `bmp280.*` |
| `module_ccs811` | `-D MODULE_CCS811` | Датчик качества воздуха CCS811 (I2C), ресурсы `ccs811.*` |
| `module_hdc1080` | `-D MODULE_HDC1080` | Датчик температуры/влажности HDC1080 (I2C), ресурсы `hdc1080.*` |
| `module_RDA5807m` | `-D MODULE_RDA5807M` | FM/RDS-приёмник RDA5807M, источник времени (**freeze**) |
| `module_uart2tcp` | `-D MODULE_UART2TCP` | UART2↔TCP/WebSocket мост с веб-терминалом `term.min.js` (только ESP32) |
| `module_sd` | `-D MODULE_SD` | SD-карта по SPI (FAT32, `/sd/*`, ресурсы `sd.*`, терминал `sd`; только ESP32, **черновик**) |
| `module_editor` | `-D MODULE_EDITOR` | Браузер FS, редактор файлов (html/txt/json/js), загрузка/удаление — форк Ace (опционально) |

### Устройства (device_*) — отдельные репозитории, клонируются в `src/device_*`

| Устройство | Env-примеры | Назначение |
|--------|-------------|------------|
| `device_clock-mech` | `esp32_clock-mech` | Механические часы |
| `device_mech-ring` | `esp32_clock-mech_ring` | Механические часы с боем |
| `device_electronica7_rgb` | `esp32_electronica7_rgb` | Часы «Электроника-7» RGB (матрица) |
| `device_projection_clock` | `esp32_projection_clock` | Проекционные часы ЧЧ:ММ:СС (6×10 адресных LED) |

Устройства описывают «рецепт» сборки: их `.ini` в `src_filter` перечисляют нужные модули
(например `device_mech-ring.ini` подтягивает `module_udp`, `module_ds3231`, `module_otaclient`).
Для сборки устройства должны быть склонированы и само устройство, и все указанные модули.

### module_template — шаблон нового модуля

`src/module_template/` содержит эталонную структуру optional-модуля. При создании нового модуля копировать эту папку и переименовывать.

**Что содержит шаблон (брать за основу):**
- `module_xxx.h` — класс с debug-макросом, `setFs()`, `begin()`, `web_Init()`, структурой конфига (`strXxxConfig`), версионными методами
- `module_xxx.cpp` — глобальный объект, загрузка/сохранение JSON конфига через `core_json`, AJAX-эндпоинты (`/xxx/info`, `/xxx/save`, `/xxx/ver`), ответ `text/plain "OK"`
  - `save_config()` использует `core_json.jsonFileLoadDoc()` + мерж (не перезапись), затем `jsonFileSaveDoc()`.
  - Чтение массивов из JSON — через `is<JsonArray>()` + `as<JsonArray>()` с проверкой границ.
  - Сохранение массивов — через `doc["key"].to<JsonArray>()` + `arr.add()`.
- `web/_menu.html` — ссылки в меню.
- `module_xxx_terminal.cpp` — эталон терминальных команд: `terminalRegister()` из `begin()`, команда верхнего уровня, подкоманды с проверкой аргументов, `helpText` в `PROGMEM`; изменения только apply, на FS пишет явная подкоманда `save` (см. `module_template/AGENTS.md`, раздел «Терминал»).
- `web/xxx.html` — HTML-страница с формой, JS через `fetch` и `ApplyCVT()` из общих файлов `GetJson.js`/`GetMarkup.js` (не дублировать `applyCvtData` на каждой странице), сохранение без перезагрузки страницы.
- `web/config_xxx.json` — дефолтный конфиг
- Интеграция в `src/core_web/FSWebServerLib.cpp` под флагом `MODULE_XXX`
- Таргеты в `targets/targets_example.ini`

**Единый порядок функций в .cpp модуля (обязательно для всех core_/module_/device_/submodule_):**

Шаблонный блок — всегда в начале файла, конкретная логика — после него (либо в
`<module>_engine.cpp`, см. «Слоистая структура модуля» выше).

1. **INCLUDES** — `#include "core_web/FSWebServerLib.h"` первым, затем библиотечные заголовки, `core_*/...`, свой `module_xxx.h`, `common/common.h`, `*_version.h`, `core_sys/eertos.h`.
2. **ГЛОБАЛЬНЫЕ ОБЪЕКТЫ И ПЕРЕМЕННЫЕ** — глобальный объект класса, конструктор, глобальные/static переменные. Здесь же forward-declarations свободных функций, используемых шаблонным блоком.
3. **setFs()**
4. **begin()** и **begin(ModContext&)**
5. **web_Init()** — регистрация HTTP-путей
6. **ВЕБ-ОБРАБОТЧИКИ** — `handleInfo`/`handleSave`/`cmdXxxWeb` и вспомогательные методы веб-полей
7. **КОНФИГ** — `defaultConfig` / `loadConfig` / `saveConfig`
8. **ВЕРСИОННЫЕ МЕТОДЫ** — `getVersionStr` / `getGeneratedTime` / `getCommitDateStr` / `html_ver_get`
9. **КОНКРЕТНАЯ ЛОГИКА МОДУЛЯ** — свободные функции (ISR, колбэки, `xxxTerminalRegister`), геттеры/публичное API, инициализация периферии, задачи/state machines, терминальные команды

Разделы разделяются баннером `// ============================================================` + название на русском. Свободная функция, используемая в шаблонном блоке, должна быть объявлена в `.h` модуля или forward-declared в разделе 2.

Порядок объявлений в `.h` соответствует порядку в `.cpp`: `public:` конструктор → `setFs` → `begin` → `begin(ctx)` → `web_Init` → публичное API; `private:` версионные методы → веб-обработчики → конфиг → логика; `protected:` поля (относительный порядок полей сохранять).

**Что НЕ брать из шаблона (заменить под свою логику):**
- Управление GPIO через `pinMode`/`digitalWrite` — это только пример. В новом модуле будет своя аппаратная логика.
- Отображение времени через `/xxx/time` — только как демонстрация периодического AJAX-опроса. В новом модуле заменить на свою периодическую задачу или удалить.
- Массив `demoArray` в конфиге — только как демонстрация паттерна `is<JsonArray>()`. В реальном модуле заменить на свои поля или удалить.

**Слоистая структура модуля (обязательно для всех core_/module_/device_/submodule_):**

Эталон — `module_macros` (`module_macros.h` + `module_macros.cpp` + `module_macros_engine.h/.cpp`).
Модуль раскладывается на слои, каждый файл имеет своё назначение:

- `<module>_types.h` — define'ы конфигов/лимитов и `struct`/`enum`/`typedef`, не привязанные к классу.
  Минимум include'ов. Include guard: `_<DIR>_TYPES_h` (дефисы → подчёркивания, имя каталога модуля).
- `<module>.h` — класс `CLASS_*` (не дробится: C++ не поддерживает partial class), debug-макрос,
  `extern` на глобальный объект, HTML-шаблоны `Page_*[]`. Включает `_types.h` (и `_led.h`/`_engine.h`).
- `<module>.cpp` — **шаблонный блок**: INCLUDES, определение глобального объекта, `setFs`,
  `begin`/`begin(ctx)`, `web_Init` + веб-обработчики, `register_resources`, конфиг,
  версионные методы, терминальные команды (регистрация). Порядок — как в разделе
  «Единый порядок функций» ниже.
- `<module>_engine.cpp` — **исполнительная логика**: state machine, алгоритмы, ISR-обработчики,
  колбэки внешних API, специфичные хелперы, реализация LED-макросов, `static`-хелперы,
  используемые только engine. Не переносить сюда методы-обёртки веб/терминала/конфига.
- `<module>_led.h` — объявления внешних LED-макросов (например `core_wifi_led.h`,
  `core_ota_led.h`). НЕ создавать для LED-функций, объявленных как статические методы класса.
- `<module>_engine.h` — только если engine предоставляет интерфейс наружу или содержит
  структуры, не влезающие в `_types.h` (например `module_udp_engine.h`).

Правила переноса:
- Логику не менять — только переносить код. Все `DEBUGXXX`-вызовы сохранять.
- Глобальные объекты модуля (`core_wifi`, `module_rgb`, …) остаются в `<module>.cpp`; прочие
  глобальные переменные, используемые только engine, переносятся в engine-файл (`extern` при
  необходимости).
- Функция, используемая и шаблоном, и engine, объявляется в `.h` (метод класса) или в
  `_engine.h` (свободная). `static`-хелпер, нужный обоим файлам, выносится в `common_module`
  или `_engine.h`, но не дублируется.
- Новые условные блоки — только `#if`/`#endif` (без `#elif`/`#else`).
- Файлы `.ini` и генератор registry менять не нужно: `src_filter` включает каталог целиком.

### EERTOS — кооперативный планировщик

`src/core_sys/eertos.h` + `src/core_sys/eertos.cpp` реализуют кооперативный диспетчер задач/таймеров (не RTOS):
- `SetTask(TPTR)` — поставить функцию в очередь на выполнение в главном цикле
- `SetTimerTask(TPTR, uint32_t)` — запланировать функцию через N миллисекунд
- `DelTimerTask(TPTR)` — удалить запланированный таймер
- `TaskManager()` — вызывается из `loop()`, извлекает и выполняет одну задачу за вызов
- `TimerService()` — вызывается из ISR Ticker на 1 мс, уменьшает счётчики таймеров и помещает истёкшие задачи в очередь

Главный цикл (`loop()` в `main.cpp`):
1. Сбрасывает watchdog
2. Вызывает `TaskManager()` — выполняет одну задачу из очереди
3. Снова сбрасывает watchdog
4. Вызывает `loop_user()` (пользовательский хук, по умолчанию пустой)
5. Вызывает `TerminalLoop()`
6. Вызывает `core_loop()`, `modules_loop()`, `dev_loop()` (задача `core_ota.loop()`/`module_otaclient.loop()` вызывается через `core_loop`)

### Порядок инициализации ядра (`setup()`)

1. `InitRTOS()` — инициализация очередей EERTOS
2. `LittleFS.begin()` — монтирование файловой системы
3. `ESPHTTPServer.begin(&LittleFS)` — запускает веб-сервер (`src/core_web/FSWebServerLib.cpp`):
   - Заполняет глобальный `ModContext` (fs, hostname, password)
   - `core_begin(ModContext)` — инициализация ядра (WiFi, NTP, JSON, OTA)
   - `modules_begin(ModContext)` — инициализация опциональных модулей
   - `dev_begin(ModContext)` — инициализация устройств
   - `serverInit()` — регистрация основных HTTP-маршрутов
   - `core_web_Init()`, `modules_web_Init()`, `dev_web_Init()` — регистрация веб-маршрутов
   - `MDNS.begin()` — mDNS
   - Инициализация конкретных модулей регистрируется через `modules_registry` (см. ниже)
4. `TerminalInit()` — последовательный терминал (вызывается через `core_begin`, см. ниже)
5. `ledInit()` — инициализация GPIO светодиода
6. `ledMacroTimerTask()` — запуск таймера LED-макросов
7. `_secondEERtos.attach_ms(1, TimerService)` — запуск тика 1 мс

### Иерархия ключевых классов

```
Class_ProgBase (module_program/module_prog/module_prog.h)
├── Class_SubIsp (module_program/submodule_isp/) — AVR-ISP
├── Class_SubSwd (module_program/submodule_swd/) — STM32 SWD
└── Class_SubRpico (module_program/submodule_rpico/) — RP2040 SWD

CLASS_CORE_OTA (core_ota/core_ota.h)
└── CLASS_MODULE_OTACLIENT (module_otaclient/) — расширенный OTA-клиент
```

Ядро `CLASS_CORE_SYS` (`core_sys/core_sys.h`) не входит в иерархию программатора: владеет
идентичностью/конфигом системы, HTTP-auth и информацией о системе; `AsyncFSWebServer`
оставляет лишь web-инфраструктуру и тонкие форвардеры к `core_sys`.

### Именование классов: паттерн `CLASS_<ПРИНАДЛЕЖНОСТЬ>_<ФУНКЦИЯ>`

Имена классов образуются по паттерну `CLASS_<ПРИНАДЛЕЖНОСТЬ>_<ФУНКЦИЯ>`, где
принадлежность — категория модуля:

- Ядра: `CLASS_CORE_*` (например `CLASS_CORE_WIFI`, `CLASS_CORE_OTA`)
- Модули: `CLASS_MODULE_*` (например `CLASS_MODULE_GPIO`, `CLASS_MODULE_UDPBROADCAST`,
  `CLASS_MODULE_I2C_MAPPER`, `CLASS_MODULE_I2C_LCD`)
- Устройства: `CLASS_DEVICE_*` (например `CLASS_DEVICE_CLOCKMECH`, `CLASS_DEVICE_RINGMECH`)

Составные названия функции пишутся через подчёркивание: `I2C_MAPPER`, `I2C_LCD`.

Исключения (не переименовывать):
- `Class_ProgBase` (module_program/module_prog) — база субмодулей.
- `Class_SubIsp` / `Class_SubSwd` (submodule_*) — особый случай.
- Библиотечные/инфраструктурные классы (`SerialTerminal`, `AsyncWebServer*` и т.п.).

Глобальные объекты модулей НЕ переименовываются — только типы.

### Вспомогательные функции: `common/` и локальные `common_module`

Вспомогательные (чистые, без состояния) функции выносятся из основной логики компонента:

- **Общие для нескольких компонентов** — в `src/common/common.h/.cpp` (глобальное пространство
  имён). В частности, экранирование строк:
  - `String escapeHtml(const String&)` — вставка в HTML + защита разделителей CVT
    (`& < > "`, `|`→`&#124;`, CR/LF→пробел);
  - `String escapeJson(const String&)` — кавычки, `\`, `\b \f \n \r \t`, `\uXXXX` для байтов `< 0x20`.
  Дублирующие `escHtml`/`escapeJsonStr`/`macroJsonEscape` запрещены — использовать только эти две.
- **Локальные для компонента** — в `common_module.h/.cpp` внутри папки компонента, обёрнутые
  в namespace **`ns_<dirname>`** (дефисы → подчёркивания): `ns_core_sys`, `ns_core_web`,
  `ns_core_led`, `ns_module_ds3231`, `ns_module_macros`, `ns_module_rgb`,
  `ns_device_electronica7_rgb`. Префикс `ns_` обязателен: namespace с «голым» именем компонента
  конфликтует с глобальным объектом (`CLASS_MODULE_DS3231 module_ds3231;`). Include из файлов
  компонента — локальный: `#include "common_module.h"`.

Правила переноса (что считается вспомогательной функцией):

- переносятся только **чистые stateless** свободные/статические функции: преобразования
  (BCD/hex), форматирование даты/времени/цвета, парсинг/сборка, математика/цветовые утилиты;
- **НЕ переносятся**: методы классов, обработчики прерываний (`IRAM_ATTR`), обёртки таймеров/задач
  EERTOS, функции регистрации терминальных команд, C-callback-мосты (Lua/`cron`), работа с
  аппаратурой и любые функции, читающие/пишущие глобальные переменные модуля;
- исключения: сторонние форкнутые библиотеки (`NTPClientLib.*`, `ErriezSerialTerminal.*`,
  `ESPAsyncWebServer.h`) и уже выделенные helper-файлы (`module_prog/format_bin.*`,
  `format_hex.*`) не трогаются; `common_module` не создаётся, если подходящих функций нет;
- include guard каждого `common_module.h` уникален: `_<DIR>_COMMON_MODULE_h`.
- хелпер, используемый только engine-файлом компонента, остаётся `static` в
  `<module>_engine.cpp` и в `common_module` не выносится.

Текущие локальные `common_module`:

| Компонент | Namespace | Содержимое |
|-----------|-----------|------------|
| `core_sys` | `ns_core_sys` | `isAdminPassValid`, `identCrcSkip`, `timeSelectActive`, `timeCsvNames`, `timeParseTz`, `timeFormatNowStr`, `timeSelectBackJump` |
| `core_web` | `ns_core_web` | `getContentType` (перенесён из `FSWebServerLib.h`) |
| `core_ntp` | `ns_core_ntp` | `ntpStaleSec`, `ntpElapsedSec`, `ntpServerNameValid`, `ntpNextServerIndex` |
| `core_led` | `ns_core_led` | `ledPatLen`, `ledPatAt` |
| `module_ds3231` | `ns_module_ds3231` | BCD/alarm-хелперы, `_formatAlarmTime/_formatAlarmStamp` (ESP32) |
| `module_macros` | `ns_module_macros` | `macroFileBaseName` |
| `module_rgb` | `ns_module_rgb` | `hexStringToUint32` |
| `device_electronica7_rgb` | `ns_device_electronica7_rgb` | `e7*` (HSV/Lerp/ГПСЧ/эффекты/сэмплер) |
| `device_projection_clock` | `ns_device_projection_clock` | карта цифр/LED, время, HSV/Lerp/цвета |

### Механизм подключения: единый контракт модулей + автогенерация registry

Все ядра/модули/устройства приводятся к единому контракту:
- `begin(ModContext& ctx)` — инициализация периферии + загрузка конфигов. `ModContext`
  (вын `src/mod_context.h`) содержит: `fs` (тип по `#if ESP32`/`#if ESP8266`),
  `hostname`, `password`. Метод устанавливает `_fs = ctx.fs` и вызывает существующий `begin()`.
- `web_Init()` — регистрация веб-путей (единое имя; историческое `webInit` удалено).
- `loop()` — периодическая задача (опционально, включается флагом `loop = 1`).

`src/core_web/FSWebServerLib.cpp` и `src/main.cpp` НЕ содержат ручного вызова `setFs`/`begin`/`webInit`
для каждого модуля. Вместо этого вызываются функции из автогенерируемого
`src/modules_registry.cpp`:
- `core_begin(ctx)`, `modules_begin(ctx)`, `dev_begin(ctx)`
- `core_web_Init()`, `modules_web_Init()`, `dev_web_Init()`
- `core_loop()`, `modules_loop()`, `dev_loop()`

Файл `src/modules_registry.cpp` генерируется сюкриптом `python/module_registry_gen.py`
**под выбранный env** (без `#if defined(...)`):
```bash
python python/module_registry_gen.py --env esp32_clock-mech
```

Определение включённых модулей:
- Ядра (`core_*`) — статический список в генераторе (включаются всегда).
- Модули/субмодули/устройства — извлекаются из `+<префикс>имя/>` в `src_filter` выбранного env.

Для каждого модуля генератор читает секцию `[registry]` из `src/<module>/<module>.ini`:
```ini
[registry]
object = module_ds3231
define = MODULE_DS3231
web = 1        # есть web_Init() — вызывается в *_web_Init
loop = 0       # есть loop() — вызывается в *_loop
```
- `object` — имя глобального extern-объекта (например `module_ds3231`, `progIsp`, `module_otaclient`).
- `define` — имя define-флага (`MODULE_*`/`PROGTYPE_*`), который генератор выдаёт в
  `src/modules_defines.h` как `#define <define> 1`; этот заголовок подключается из `main.h`.
  Поэтому `-D MODULE_*`/`-D PROGTYPE_*` в `build_flags` указывать не нужно.
- `web` — 1 если у модуля есть `web_Init()`.
- `loop` — 1 если у модуля есть `loop()`. Для `device_*` вызывается в `dev_loop()`, для остальных — в `modules_loop()`.
- `deps` — необязательный список имён компонентов через запятую/пробел (`deps = module_sd`);
  задаёт только **порядок** вызова `begin()`/`web_Init()`/`loop()` (зависимость раньше
  зависящего). Генератор сортирует компоненты топологически (алфавитный tie-break).
  Отсутствующая в `src_filter` зависимость игнорируется (мягкая/опциональная зависимость);
  цикл — warning и алфавитный fallback. Состав сборки и `src_filter` `deps` не меняет.

Особые случаи:
- `module_otaclient` (`module_otaclient`) при наличии в `src_filter` включается в **core**-группах
  (begin/web/loop) вместе с базовым OTA, а не в modules-группах.
- `module_udp` (`module_udp`) — штатный `begin(ctx)` из registry (загрузка конфига и
  регистрация терминала); сокет поднимается отдельным `startSocket()` из `core_wifi`
  при подключении к сети (в registry не дублируется).
- `core_sys` — всегда компилируется; в `core_begin` идёт сразу после `core_json`
  (загружает identity/auth и заполняет `ctx.hostname`/`ctx.password` до `core_wifi` и mDNS);
  `web_Init()` регистрирует `/system/*` и `/recover*`.
- `core_terminal` — без класса; `TerminalInit()` вызывается в `core_begin`,
  `TerminalLoop()` — в `core_loop`. Модули регистрируют свои команды в своём `begin()`;
  `TerminalRegisterModule()` сразу вызывает `term.addCommand()` и запоминает дескриптор
  для `help` (ленивых слотов больше нет).
- `core_led` вне контракта — инициализируется вручную в `main.cpp` (`ledInit()`).

**ВАЖНОЕ ОГРАНИЧЕНИЕ:** `src/modules_registry.cpp` и `src/modules_defines.h` сгенерированы под
ОДИН env и не содержат `#if defined(...)`. Файлы НЕ хранятся в git (добавлены в `.gitignore`):
pre-скрипт `1_registry_pre_build.py` перегенерирует их при каждой сборке под выбранный env,
поэтому при смене env/набора модулей достаточно просто собрать заново. Ручной запуск
`python/module_registry_gen.py --env <env>` нужен только вне сборки.

Исходные файлы фильтруются через `src_filter` в `platformio.ini`:
```ini
src_filter = +<*> -<.git/> -<.vscode/> -<module_*/> -<submodule_*/> -<device_*/>
```
Модули добавляются по таргетам (define-флаги `MODULE_*`/`PROGTYPE_*` выводятся из `src_filter`):
```ini
[env:esp32-swd]
extends = env:esp32
src_filter = ${platformio.src_filter} +<module_program/module_prog/> +<module_program/submodule_swd/> +<module_udp/>
build_flags = ${env.build_flags} -D SWDPIN_CLK=21 -D SWDPIN_DATA=19
```
После изменения `src_filter` в env — перезапустить `python/module_registry_gen.py --env <env>`.
`extra_configs` в `platformio.ini` содержит **явный список** `.ini`-файлов компонентов (неиспользуемые
закомментированы); при добавлении/удалении компонента список правится вручную.

### Ресурсная шина и реестр (`core_state`)

**Правило взаимодействия:** ресурсы, события, макросы, внешние команды и наблюдаемость
публикуются через `core_state` (единый реестр/каталог `/state/*` и `/macros/resources.json`).
Если модулю нужен **API другого модуля** (файловая система SD, программатор и т.п.), прямое
подключение его публичного заголовка разрешено и предпочтительно — без обёртки через шину:

- Подключать только **публичный** заголовок `#include "module_<name>/module_<name>.h"`
  (для субмодулей — их публичный `<name>.h`). Приватные файлы (`_engine.h`, `_types.h`,
  `common_module.h`, `.cpp`) чужого компонента включать запрещено.
- Граф зависимостей — **без циклов**; направление «потребитель → сервис».
- **Жёсткая зависимость** — безусловный include; оба компонента перечислены в `src_filter`
  env (потребитель не собирается без сервиса).
- **Мягкая (опциональная) зависимость** — include и вызовы изолированы в адаптере
  потребителя под `#if defined(MODULE_<NAME>)` (define выдаётся генератором в
  `src/modules_defines.h`, доступен через `main.h`). Адаптер при отсутствии модуля
  возвращает признак «недоступно»/`nullptr` (пример: `progSdFs()` для `module_sd`).
- Порядок инициализации: если потребитель обращается к модулю из своего `begin()`,
  сервис должен идти раньше — объявить `[registry] deps = module_<name>` в `.ini`
  потребителя (см. «Механизм подключения»). Для необязательной зависимости в `deps`
  можно указать имя — отсутствие в env игнорируется.
- Потребитель проверяет доступность/состояние сервиса **в момент операции** (например,
  `module_sd.mounted()` и `module_sd.fs()`), не хранит `File` между операциями и сам
  проверяет ограничения записи (`system.mode`, `core_state.isBusy()`) в точке записи.
- Версии/совместимость: в `AGENTS.md` потребителя указывается, с какой версии/контракта
  сервиса он работает; при изменении публичного API сервиса — обновить потребителей.
- `core_state` при этом остаётся обязательным для ресурсов/событий/макросов/Lua и
  внешних команд (см. ниже).

- `core_state` (`CLASS_CORE_STATE`, объект `core_state`) — реестр ресурсов:
  - **pull (состояния):** модуль читает значения по имени в своём `loop()`/задаче;
  - **push (события):** `emit` при изменении, подписка через `on`;
  - системный тик — 1 с через EERTOS; раздача очереди — в `core_state.loop()`.
- `core_task` (`CLASS_CORE_TASK`, объект `core_task`) — именованные периодические/отложенные
  задачи поверх EERTOS: `every(name, fn, period, fire_now)`, `after(name, fn, delay)`,
  `cancel(name)`. Второго планировщика нет; каждый слот использует свою статическую
  trampoline-функцию (EERTOS `SetTimerTask` идемпотентен по указателю).

**Имена ресурсов:** `namespace.field` (один сегмент namespace, lowercase + `_`).
Namespace задаётся в `[registry]` ini компонента (`namespace = otaclient`) — генератор
выставляет его через `core_state.setNamespace()` перед вызовом `register_resources()`.
`regState(name, ...)` авто-префиксует namespace; `regStateAs(full, ...)` — полное имя вручную.

**Контракт модуля:** третий фронтенд наряду с `web_Init` и `TerminalInit` — метод
`register_resources()`. Поля `[registry]`: `object`, `define`, `web`, `loop`, `namespace`,
`res = 1` (есть `register_resources()`), `prio = 0..100` (больше = важнее, дефолт `50`),
`priv = 1` (привилегированный namespace — ядро/macros),
`time_source = 1` (модуль — источник времени: генератор вызывает `<object>.registerTimeSource()`
сразу после `*_register_resources()`, до `begin()` периферии; см. Time Source Provider API в
`src/core_sys/AGENTS.md`). Генератор формирует
`core_register_resources()`, `modules_register_resources()`, `dev_register_resources()`;
регистрация выполняется до `begin()` соответствующей группы, порядок — по `prio` (при равенстве
FCFS). Для ядровых источников `core_begin` дополнительно вызывает
`core_sys.startTimeService()` (после `core_register_resources()`).

**Типы:** `BOOL / I32 / F32 / STR / TIME / ENUM`. F32 в UI/JSON — 3 знака после запятой.
ENUM хранит индекс, строковые имена задаёт `regEnum()`; `core_state` **копирует** имена в
собственный пул фиксированных 24-байтных ячеек (`CORE_STATE_ENUM_STR_LEN=24` — до 23
символов + `'\0'`, пул `CORE_STATE_ENUM_POOL_SLOTS=32`, ~768 Б). Контракт единый для ядра
и модулей: слишком длинное имя/переполнение пула → `regEnum()=false` (rollback, `DEBUGSTATE`),
`count=0`/`values=nullptr` → `enumCount=0` (модуль может не иметь имён: `enumNameByIndex`
возвращает `nullptr`, каталог без `enum`). `.mode` — только sync write-функция:
`regFuncAsync()` для `*.mode` отклоняется, `applyValue()`/`mode()` для async `.mode` →
`ERR_NOT_SUPPORTED`.

**Коды возврата:** `0` — успех, `>0` — коды модуля (`regFuncCode`), `<0` — ошибки ядра
(`-1` NOT_REGISTERED, `-2` NOT_FOUND, `-3` BAD_TYPE, `-4` BAD_ARGC, `-5` BAD_VALUE,
`-6` READONLY, `-7` DISABLED, `-8` BUSY, `-9` NOT_READY, `-10` TIMEOUT, `-11` INTERNAL,
`-12` NOT_SUPPORTED, `-13` DENIED).

**Async:** модуль регистрирует `regFuncAsync` (`async = 1`, таймаут дефолт 10 с); модули
завершают вызов через `core_state.asyncComplete(handle, rc, value)`. `call()` для async и
`call_async()` для sync — `ERR_BAD_TYPE`. До 3 параллельных на владельца
(`setAsyncOwner`/`asyncCancelFor`). Callback получает rc первым аргументом.

**Права:** `regState` фиксирует owner-namespace. Запись в чужой ресурс не запрещается, но при
активном caller-контексте и `DEBUG_STATE` логируется warning. Ядро и `macros` —
привилегированные.

**Режимы модуля:** `off / auto / macro`.
Режим хранится в `config_xxx.json` (`"mode"`), модуль сам читает/пишет. Модуль публикует
`regState("mode", ENUM, ...)` и sync-функцию `mode`; `core_state.mode(ns, v)` читает/пишет
(`v < 0` — чтение). Переключение режима не сбрасывает внутреннюю логику модуля. Без
`module_macros` режим `macro` невозможен — модуль молча работает как `auto`.

Смена режима через шину сохраняется **отдельно от остальных параметров**: после успешной
записи `<ns>.mode` `core_state` вызывает `<ns>.save_mode`, которая пишет только поле режима.
Полное сохранение параметров выполняют страница модуля (`handleSave`) или явная команда
`<ns>.save`. `system.mode` не персистится.

**Режимы ядра (`system.mode`):** `init / normal / ota / fs_update / prog / test`.
Блокировка — через режим, не mutex. Владение: `requestMode(m, prio, owner)` /
`releaseMode(owner)` / `isModeOwner(owner)` / `modeOwner()` / `modeErrorText()`;
приоритеты `test=100, prog=80, ota=70, fs_update=60, manual=50`; **без вытеснения**:
чужой активный long/test → `BUS_ERR_BUSY`, тот же владелец — только тот же режим (depth++),
для смены сначала `releaseMode(owner)`. `releaseMode` возвращает `normal` при depth=0;
чужой release — no-op. `setMode(m)` — принудительный отладочный переход (сбрасывает
владельца). `requestMode(m)`/`requestMode(m, prio)` — обёртки с owner `"manual"` (так же
работают `sys mode` и запись `system.mode` через шину). Первый тик `core_state.loop()`
переводит `init → normal`. Таймауты: ручной `test` — `test_timeout_s` (дефолт 30 мин),
`ota/fs_update/prog` — абсолютный `op_timeout_s` (дефолт 1800 с, `/config_state.json`);
при истечении — принудительный `normal`, операция обязана заметить потерю через
`isModeOwner(owner)` (как потерю busy) и прерваться. Пока идёт long, вход в `test` —
`ERR_BUSY`; пока `test` — автономные `ota`/`fs_update`/`prog` ждут (`ERR_BUSY`).
Модуль узнаёт о смене режима через `getMode()`/`requestMode()` или событие
`system.mode_changed`.

**Автопереходы (карта):** `core_ota` web `/update` (FW → `ota` owner `ota` prio 70,
FS → `fs_update` owner `ota` prio 60) и ArduinoOTA (`ota`, owner `ota`); `module_otaclient`
(FW → `ota`, FS → `fs_update`, owner `otaclient`); `module_program`/`module_progclient`
(прошивка целевого МК → `prog`, owner `prog`, prio 80; общий хелпер
`Class_ProgBase::_releaseProgBusy()` освобождает mode+busy, `isModeOwner("prog")`
проверяется в шагах прошивки и при busyRenew). Порядок: `busyAcquire/Transfer(owner)` →
`requestMode(mode, prio, owner)` (при отказе — освободить busy и вернуть ошибку);
на завершении `releaseMode(owner)` → `busyRelease(owner)`. Обычный `/fs/upload` и ручной
`ntp sync` режим не берут (только конфликтуют с long/test).

**Флаги `system.safe` / `system.idle`** (read-only, регистрирует `core_sys`, публикует
`core_state.loop()` при изменении): `safe = (mode == init || mode == normal)` (false в
`ota/fs_update/prog/test`); `idle = safe && !isBusy()`. `idle` — не режим, а флаг ядра.

**Глобальный флаг занятости (`busy`):** отдельный от `system.mode` механизм, запрещающий
одновременные сетевые/длительные операции. Эксклюзивная аренда с владельцем и TTL:
`busyAcquire(owner, timeoutMs)`, `busyRenew(owner)`, `busyRelease(owner)`,
`busyTransfer(from, to, timeoutMs)`, `isBusy()`, `isBusyOwner(owner)`, `busyOwner()`,
`busyErrorText()` (`"Busy: <owner>"`). Повторный захват тем же владельцем увеличивает
`depth`; `busyRelease` уменьшает его; чужой захват/освобождение ничего не делают.
`busyTransfer` работает только при `depth == 1` и атомарно меняет владельца (например,
`progclient → prog` перед прошивкой). `busyRenew(owner)` продлевает аренду на её `leaseMs`,
сохранённый при захвате/передаче. Просроченная аренда снимается лениво при любом вызове API
и в `core_state.loop()`, с логом `DEBUGSTATE`. Публикуются read-only ресурсы `system.busy`
(`BOOL`) и `system.busy_owner` (`STR`) и событие `system.busy_changed` (строка владельца);
публикация идёт только из `core_state.loop()`. Критическая секция вокруг полей аренды
короткая: внутри никаких `String`, логов, очередей и `systemLock`.

Владельцы: `ring` (60 с), `prog` (60 с), `otaclient` (90 с), `progclient` (90 с),
`ota` (60 с), `upload` (60 с), `udp` (5 с), `wifi` (30 с), `ntp` (15 с). Фоновые модули
(`otaclient`, `progclient`, `udp`) при занятости не начинают работу, но сохраняют заявку и
повторяют попытку (штатный период не сдвигается; для `progclient` — повтор раз в ~1 с).
Ручные операции проверяют `busy` и отвечают `409` `text/plain` `Busy: <owner>` (в терминале —
строкой). Прошивка программатора, OTA-загрузка и входящие загрузки поднимают аренду и
продлевают её по ходу операции; потеря аренды — фатальная ошибка операции, а ошибки
валидации/записи освобождают аренду немедленно.

**Веб:** `core_state.web_Init()` регистрирует `/state/catalog`, `/state/info`, `/state/set`,
`/state/call`. Каталог отдаётся `catalogToJson()` (используется `/state/catalog` и отладкой).
Дерево ресурсов `module_macros` работает со статическим `/macros/resources.json`, который
`python/gen_resources_catalog.py` собирает при сборке ФС; рантайм-эндпоинта
`/macros/resources` нет. Для ENUM-ресурсов каталог дополнительно содержит
`value` (индекс) и `valueName` (каноничное имя из `enumVals`), чтобы UI показывал буквенное
имя. Страница управления модулями (`state.html`) и маршруты `/state/modules`,
`/state/module_mode` перенесены в `module_macros`; шина отдаёт для них данные через
`modulesInfo`/`moduleMode`.

### Применение vs сохранение конфига (правило для модулей и устройств)

**Правило (в дальнейшем — обязательно для всех `core_*`/`module_*`/`device_*`/`submodule_*`):**

- Публичные сеттеры/функции компонента **применяют** изменения в памяти и на экране, но
  **не сохраняют** конфиг на FS. Макрос/шина не должны перезаписывать пользовательский конфиг.
- Сохранение выполняет только пользовательский путь: веб-обработчик (`handleSave`), терминал,
  а также **явная bus-функция `save`**.
- Есть **два способа сохранения**: (1) явный — страница модуля пишет полный JSON через
  `handleSave`; (2) команды шины — `<namespace>.save` (полный JSON параметров) и
  `<namespace>.save_mode` (только поле режима). Способы 1 и `<ns>.save` должны сохранять
  одинаковый набор полей.
- Компонент с resource-bus (`res = 1`) обязан регистрировать функцию сохранения с полным именем
  `<namespace>.save` (`core_state.regFunc("save", "->", "...", <bridge>, nullptr)`), которая
  ставит отложенное сохранение (`_pendingSave = true; SetTask(deferredApplyTask);`).
- Компонент с ресурсом `<namespace>.mode` обязан регистрировать sync-функцию
  `<namespace>.save_mode`, которая сохраняет **только поле режима** (merge в существующий JSON,
  остальные поля не трогает). `core_state` вызывает её автоматически после успешной смены
  `<ns>.mode` через `core_state.mode()` или `applyValue()`; из `system.mode` сохранение не
  выполняется. `save_mode` должна работать при любом режиме, включая `off`.
- Если конфиг-файла ещё нет, `save_mode` может создать его штатным полным сохранением
  (чтобы не потерять дефолты); при существующем файле менять только режим.
- Сигналы `core_state.signal(...)` в сеттерах сохранять — другие модули/страницы должны видеть
  текущее in-memory значение.

**Статус:** правило внедрено в `device_electronica7_rgb` (public-сеттеры без persist +
`saveNow()` + bus-функция `e7.save`). Отдельное сохранение режима реализовано в
`core_wifi` (`wifi.save_mode`) и `device_electronica7_rgb` (`e7.save_mode`). Остальные
компоненты (`module_rgb`, `module_lcd-i2c`, `module_ds3231`, `device_clock-mech`,
`device_mech-ring`) пока не имеют resource-bus и персистить конфиг из макроса не могут.
**Масштабирование разделения `apply`/`save` на все модули — отдельная будущая задача.**

### module_macros: один «барабан» и реальный Lua

`module_macros` держит **один** Lua-интерпретатор (`_lua`) на весь модуль. Файл-сценарий —
произвольный Lua-чанк: при запуске он компилируется один раз, тело исполняется раз в секунду
(тик главного цикла). Ресурсы шины доступны как namespace-таблицы (`time.hour`, `e7.brightness`,
`wifi.connected`), функции — через вызов (`e7.speed(50)`). Отдельных `lua_State` на файл нет —
иначе heap исчерпывался и `AsyncWebServer` падал.

Пример сценария:
```lua
if time.hour >= 22 and veml7700.available and veml7700.lux < 20 then
    e7.brightness = 5
end

every("*/10 * * * * *", function() e7.effect = "rainbow" end)
on("wifi.just_connected", function(ev) e7.speed(40) end)
```
- Запись ENUM — только буквенным именем (`e7.effect = "rainbow"`), число отвергается.
- dual-ресурсы (`e7.speed`, `e7.brightness`, `wifi.mode`) — function-first: `ns.field`
  вызывается (`e7.speed(50)`) или пишется (`e7.brightness = 5`); чтение состояния — `get(...)`.
- `state` — персистентная таблица на файл (фронты); `every`/`after`/`once`/`tick`,
  `on`/`term`/`button` — планировщик/события; `print`/`now`/`clock`/`has`/`info`/`mode`/`meta`.
- Запись значений дедуплицируется в `core_state` (`writeRes`/`applyValue`): равное значение не
  эмитит `state.*` и не вызывает write-функцию; `call()` не дедуплицируется.
- `handleList` защищён от OOM: heap-guard, ответ через `sendStringChunked` (chunked).
  Страница макросов каталог в рантайме не собирает: читает `/macros/resources.json`,
  сгенерированный при сборке ФС; `/state/catalog` остаётся отдельным эндпоинтом.

### Структура веб-страниц

`src/core_web/web/page_head.html` содержит статическое меню и маркер `<!-- MODULES_RIGHT_COLUMN -->`. Скрипт сборки `gen_page_head.py` заменяет этот маркер ссылками, сгенерированными из каталога `web/` каждого модуля:
- Если у модуля есть `web/_menu.html`, его содержимое используется напрямую
- Иначе файлы `.html` сканируются на наличие `<title>` или первого заголовка

Веб-файлы модулей (например `module_program/module_prog/web/prog.html`, `module_program/submodule_isp/web/avrcfg.html`) копируются в каталог сборки FS скриптом `4_fs_builder.py`.

### Единый стиль таблиц

Все таблицы данных и списков в `core_*`, `module_*`, `device_*` и `submodule_*` обязаны
использовать `class="global_table_style"`; стиль определён в
`src/core_web/web/style.css`.

- Таблица оборачивается в `.content` и `overflow-x: auto` (эталон —
  `module_program/module_prog/web/prog.html`).
- Числовые колонки помечаются `class="align-right"`; пустая/статусная строка использует
  `colspan`, равный числу колонок.
- Запрещены локальные стили таблиц в `<style>` страницы, `id`-селекторы таблиц, атрибуты
  `border`/`cellspacing`/`cellpadding` и классы-конкуренты (`scan`, `mdbtab`, `fs-table`).
  Обратной совместимости со старыми классами нет.
- Интерактивные списки: одиночный клик выбирает строку (`.selected-row`), действия
  размещаются под таблицей. Эталоны — `prog.html` и `core_fs/web/filesystem.html`.
- Правило обязательно для всех новых и изменяемых страниц. Оставшиеся legacy-таблицы при
  правке страницы переводятся на `global_table_style`.

### Файлы конфигурации файловой системы (в `core_sys/web/`, `core_web/web/` и каталогах `web/` модулей)

| Файл | Расположение | Назначение |
|------|----------|---------|
| `config_sys.json` | `core_sys/web/` | Имя устройства, серийный номер |
| `config_ntp.json` | `core_ntp/web/` | Адреса NTP-серверов, часовой пояс, переход на летнее время |
| `config_wifi0-3.json` | `core_wifi/web/` | 4 профиля Wi-Fi (SSID, пароль, DHCP/статический IP) |
| `secret.json` | `core_sys/web/` | Логин/пароль HTTP-аутентификации (**только ESP8266**; на ESP32 auth/secq/seca живут в защищённом хранилище `IDS2`, файл не создаётся; скрыт из браузера FS) |
| `page_head.html` | `core_web/web/` | HTML-шаблон главной страницы устройства (с маркером меню) |
| `config_prog.json` | `module_program/module_prog/web/` | Конфиг проекта программатора (чип, имя проекта) |
| `config_udp.json` | `module_udp/web/` | Конфиг UDP-модуля |
| `config_otaclient.json` | `module_otaclient/web/` | Конфиг OTA-клиента |
| `avrisp_cfg.json` | `module_program/submodule_isp/web/` | База чипов AVR (signature, размер flash, размер страницы) |
| `swd_cfg.json` | `module_program/submodule_swd/web/` | База чипов SWD (IDCODE, параметры flash) |
| `rpico_cfg.json` | `module_program/submodule_rpico/web/` | База чипов RP2040 (IDCODE, flash/sector/page) |

### Последовательный терминал

`core_terminal` оборачивает библиотеку [ErriezSerialTerminal](https://github.com/Erriez/ErriezSerialTerminal). Модуль отвечает только за ввод/вывод, справку и подтверждения; **команды регистрируют и обрабатывают сами модули** через `TerminalRegisterModule(...)` в своём `begin()` (обработчик — статический метод в `<module>_terminal.cpp`). Справка: `help` — список модулей и команд, `Editable:` — модули с правкой; `<module> help` — синтаксис; `help <module>` — алиас.

Ядровые команды:
- `help [module]`, `echo` — встроенные команды `core_terminal`;
- `?`, `sys`, `info`, `ver`, `stat`, `name`, `serial`, `auth`, `reset`, `id`, `mode`, `time`, `tz`, `dst`, `sync`, `save` — `core_sys` (`sys help` — справка);
  `sys mode [<name|index>]` — отладочная команда: показать/сменить режим ядра (`init/normal/ota/fs_update/prog/test`);
  `sys time/tz/dst/sync/save` — время, часовой пояс/DST, источники синхронизации и явное сохранение `config_time.json`/`config_sys.json`;
- `fs ls [-r] [path]` — `core_fs` (только чтение);
- `ntp show|period|server|sync` — `core_ntp`;
- `wifi show|slot|set|sys|apply|connect|clients` — `core_wifi`;
- `task list` — `core_task` (активные именованные задачи EERTOS);
- `led <times> <mask>` — `core_led`.

`reset` и `auth off|reset` требуют подтверждения `y/n` (таймаут 30 с). Строки терминала: буфер 320 байт. `udp*`, `1` и старые команды отладки программатора (`flash`/`flash2`/`stm32`/`swdf`/`avr`) удалены; команда `udp` регистрируется в `module_udp` (`begin()` → `TerminalRegisterModule`), подкоманды — `show/status/send/test/set/apply/save/stop`. Программатор (`module_program`) регистрирует read-only `prog` (`show`/`files [<name>]`/`status`/`help`) со скрытыми алиасами `isp`/`swd`/`rpico` (по активному субмодулю). Устройства регистрируют свои команды в `begin()`: `clock` (`device_clock-mech`, алиасы `c-*`), `ring` (`device_mech-ring`, алиасы `r-*`).

### Обработчики форматов (`module_program/module_prog/`)

- `format_bin.h` — API чтения BIN-файлов (open/read/close/isFormat)
- `format_hex.h` — парсер Intel HEX с потоковой валидацией, запись во flash через callback (`hexFileParseStreamWrite`), оценка размера бинарника (`hexFileGetBinarySize`)

## Система сборки

### Платформа — PlatformIO

- Конфиг: `platformio.ini`
- Базовые платформы: `espressif8266`, `espressif32`
- Фреймворк: `arduino`
- Файловая система: LittleFS
- Таблица разделов ESP32: `partitions_esp32.csv` (2 слота OTA + spiffs)

### Предустановленные окружения

| env | Платформа | Плата | Примечания |
|-----|----------|-------|-------|
| `esp8266` | espressif8266 | d1_mini | База для таргетов ESP8266 |
| `esp32` | espressif32 | upesy_wroom | База для таргетов ESP32 |
| `esp32cam` | espressif32 | esp32cam | Расширяет esp32 |
| `TestCore32` | espressif32 | — | «Ядро без внешних компонентов» (`targets/targets_core.ini`), L3/AC-22 |
| `TestCore8266` | espressif8266 | — | «Ядро без внешних компонентов» (`targets/targets_core.ini`), L3/AC-22 |

Конфиги таргетов: `targets/targets_core.ini` — ядровые env (подключён в
`extra_configs` **всегда**), `targets/targets_example.ini` — примеры таргетов с
компонентами (закомментирован), `targets/targets_user.ini` — пользовательские
(опционален, может отсутствовать). `TestCore32`/`TestCore8266` определены всегда,
поэтому L3 (`tests/compile_matrix/run_matrix.py`) и CI работают в чистом клоне ядра.

### Скрипты сборки (`python/`)

Порядок запуска и назначение:

**ВАЖНО:** не запускать сборки разных env параллельно. `src/version.h`,
`src/modules_registry.cpp` и `src/modules_defines.h` общие для проекта и перезаписываются
pre-скриптами под текущий env; параллельная сборка esp32+esp8266 даёт прошивку с чужим
`BUILD_ENV`. Собирать env последовательно.

**Окружение (Windows):** `pio` может отсутствовать в `PATH` при запуске из обычной
оболочки; перед сборкой выставлять
`$env:PATH = "$env:USERPROFILE\.platformio\penv\Scripts;$env:PATH"`.

**Pre-скрипты** (перед компиляцией, порядок = номер файла):
0. `0_esp32_common.py` — для всех ESP32: общие флаги размера (`-fno-exceptions`/unwind) и единая таблица `partitions_esp32.csv`
1. `1_registry_pre_build.py` — запускает `module_registry_gen.py` под текущий env (см. «Механизм подключения: единый контракт модулей + автогенерация registry»)
2. `2_version_builder.py` — генерирует `src/version.h` с `MAJOR.MINOR.DATE.BUILD`, git-информацией, автоинкрементом MINOR при смене коммита, автоинкрементом BUILD при каждой сборке. Защищён от двойного запуска через переменную окружения.
3. `3_module_version_gen.py` — генерирует `*_version.h` для каждого ядра/модуля (определение изменений по git-хешу)
4. `4_fs_builder.py` — готовит каталог сборки FS в `web_debug/web_<env>/`, копирует файлы из `data/` и каталогов `web/` модулей, генерирует `_version_fs.json`, вызывает `gen_page_head.py`, для сборок с `module_macros` вызывает `gen_resources_catalog.py` (каталог `/macros/resources.json`), перенаправляет `PLATFORMIO_FS_DATA_DIR`
5. `5_set_fs_data_dir.py` — устанавливает `PROJECT_DATA_DIR` PlatformIO на подготовленный каталог

**Ручной запуск (перед компиляцией, при смене env/набора модулей):**
- `module_registry_gen.py` — генерирует `src/modules_registry.cpp/.h` под выбранный env (обязательно, см. «Механизм подключения: единый контракт модулей + автогенерация registry»; также автоматически запускается `1_registry_pre_build.py` при каждой сборке)
- `gen_resources_catalog.py` — собирает `/macros/resources.json` из регистраций resource-bus (автоматически запускается шагом 7b в `4_fs_builder.py`; при ручном запуске без `--src-filter` сканирует только `core_*`)

**Пост-скрипты** (после компиляции):
6. `6_copy_fw.py` — копирует `firmware.bin` → `proj_fwbins/{ENV}-FIRMWARE-{VERSION}.bin`
7. `7_copy_fs.py` — копирует `littlefs.bin` → `proj_fwbins/{ENV}-FILESYS-{VERSION}.bin`

### Формат версии

`MAJOR.MINOR.DATE.BUILD` (например, `0.034.20260614_2351.0801`)

- `MAJOR` (1 цифра) — задаётся вручную в `version_counter.txt`
- `MINOR` (3 цифры) — задаётся вручную, автоинкремент при смене git-коммита
- `DATE` — `%Y%m%d_%H%M`
- `BUILD` (4 цифры) — автоинкремент при каждой компиляции

Версии модулей: независимая числовая версия на модуль, инкрементируется при изменении хеша содержимого файлов модуля. Номер и хеш хранятся в `<module>_version.h`; хеш коммита проекта — в `.version_hashes`.

### CI/CD

GitHub Actions в ядре (CI ограничен **ядром**: компонентные репозитории не клонируются):

- `.github/workflows/platformio_ci.yml` — сборка ядровых прошивок `esp32`, `esp8266`,
  `esp32cam` на push/PR и `workflow_dispatch` (кэш PlatformIO, явная установка платформ).
  Env с `module_*`/`device_*` в CI не собираются: их `.ini` в `extra_configs` в чистом
  клоне отсутствуют (PlatformIO их пропускает), а исходников нет.
- `.github/workflows/tests-core.yml` — юнит-тесты ядра: job `core-tests`
  (L1+L2+L3 через `bash tests/scripts/run_core.sh`) на push/PR и job `core-http`
  (L4, self-hosted с платой, `workflow_dispatch`/тег). Платформы `espressif32` и
  `espressif8266` ставятся явно, чтобы L3 реально собирал `TestCore32`/`TestCore8266`
  (без `toolchain-*` в `~/.platformio/packages` сборки помечаются `skip`).

### Юнит-тестирование ядра (`tests/`)

Отдельная система тестирования **только ядра** (`core_*`, `common/`, EERTOS);
модули/устройства вне скоупа. Уровни:

- **L1** — host-тесты чистой логики (`env:native`, Unity); для
  `ParseCVT`/`ApplyCVT` (`core_web/web/GetJson.js`) — Node.js (`node --test`).
- **L2** — host-тесты с моками (LittleFS, `core_json`, `core_state`, EERTOS).
- **L3** — compile matrix ядровых env (общий шаг, `tests/compile_matrix/run_matrix.py`).
  Собираются `TestCore32`/`TestCore8266` («ядро без внешних компонентов», AC-22)
  из `targets/targets_core.ini` (подключён всегда). Полные `esp32`/`esp8266`/`esp32cam`
  собирает `platformio_ci.yml`; в CI платформы ставятся явно, поэтому сборки L3
  выполняются, а не помечаются `skip`.
- **L4** — HTTP API на реальной плате (pytest); без `DEVICE_HOST` — auto-skip.

Запуск:

```bash
bash tests/scripts/run_core.sh              # L1+L2+L3 (L4 skip без DEVICE_HOST)
bash tests/core/core_state/run.sh           # один модуль
bash tests/scripts/run_core.sh --only common
```

Контракт модульного скрипта: `run.sh` определяет `MODULE`/`ROOT`/`OUT` и вызывает
`tests/scripts/run_module.sh`; exit code: `0` — зелено, `1` — фейлы, `2` —
конфигурационная ошибка (нет `pio`, нет `[env:*]`, нечего запускать,
`--with-device` без `DEVICE_HOST`, для threshold-модулей нет данных покрытия).

Моки централизованы в `tests/core/native/mocks/` (библиотека подключается через
`lib_extra_dirs`); реальные заголовки ядра подменяются `override_prelude.h`
(include-guard'ы). Тесты подключают нужные `src/**.cpp` напрямую в свой TU —
это осознанное отступление от `test_build_src` (в PIO 6.x `src_dir` вне проекта
не компилируется, а `src` в include-порядке идёт раньше моков). Один native-env
на модуль. Покрытие (`gcovr`, при наличии) пишется в
`test_reports/core/<module>/coverage.md`; для `common`/`core_ota`/`core_led`
порог ≥80% — жёсткий гейт. Отчёты: `test_reports/core/` (gitignored).

Окружение: скрипты сами добавляют `~/.local/bin` (pipx: `pio`/`gcovr`/`pytest`) и
`~/.platformio/penv/bin` в `PATH`, а интерпретатор Python резолвят как `python3`
(на Ubuntu `python` не существует). L3 собирает ESP только при наличии
Linux-тулчейнов в `~/.platformio/packages/`; без них env помечаются `skip`
(не `fail`) и валидируются в CI, а AC-19 (чистота `modules_registry.cpp`) и
AC-22 (негативная сборка без ядра) проверяются всегда — тулчейны им не нужны.

Подробности — `tests/core/README.md`, `tests/core/INVENTORY.md`,
`tests/core/SYSTEM.md`, `tests/core/REPORT.md`.

### Живые проверки на устройстве (skills)

- `.kilo/skills/live-debug/SKILL.md` — сборка под env, прошивка по COM-порту
  (`firmware`/`uploadfs`), serial-монитор, HTTP-эндпоинты, OTA, чтение DEBUG-логов.
- `.kilo/skills/serial-terminal-test/SKILL.md` — автоматизированный живой тест
  терминальных команд через PowerShell/.NET `SerialPort`: определение env по `ver`,
  прошивка firmware-only, пакетная отправка команд и захват вывода. Обязательно
  `DtrEnable`/`RtsEnable = $true` до `Open()` (иначе CP210x держит ESP32 в сбросе и
  ввода нет), пауза 2–4 с на загрузку, `DiscardInBuffer()`, пауза 1–2.5 с на команду;
  матрица проверки `help`/алиасов/подкоманд/ошибок/read-only и диагностика пустого
  вывода — в skill. Новые терминальные команды проверять этим skill после сборки.
- `.kilo/skills/esp32-serial-flash/SKILL.md` (**только ESP32**) — универсальная сборка и
  прошивка по COM (PowerShell/PlatformIO): остановка и запрос пользователю включить чип,
  `ver` для env, firmware-only upload, fallback esptool 460800 (offsets из
  `partitions_esp32.csv`), обновление отдельных файлов/FS без потери настроек, проверка
  `ver`/`sys`/`/state/info`, диагностика DTR/RTS/порта.
- `.kilo/skills/esp32-ota-server-otaclient/SKILL.md` (**только ESP32**) — сквозная OTA через
  `otasyncer-server` + `module_otaclient`: подготовка новой версии, `/manifest.json`,
  политика `POST /api/device/<mac>/update-policy`, настройка `/otaclient.html`/`/otaclient/info`,
  `/otaclient/test`/`teststatus`/`update`, контроль `system.mode/safe/idle` и логов,
  проверка после ребута и диагностика (IP/политика/firewall/auth).
- `.kilo/skills/esp32-rpico-target-flash/SKILL.md` (**только ESP32**, env
  `esp32-rpico-progclient`) — прошивка целевого RP2040 через `module_program` (`prog`) +
  `submodule_rpico` + `module_progclient`: подключение/питание, `/project.html`,
  `/prog/flash`/`/prog.html`, терминал `prog show/status` (строка `Core mode/safe/idle`),
  серверная карточка `RP2040/<project>` + `allowTargetProgUpdate`, контроль `mode=prog`,
  `423`/`409`/BUSY, блокировки FS, диагностика `/rpico/diag`, восстановление BOOTSEL+USB.

**HIL 2026-12-30 (ядро + module_program/submodule_rpico + module_otaclient/progclient):**
env `esp32-rpico-progclient`, COM4, ESP32 `esp32_Pico` (D004, IP 192.168.1.224, MAC
`08:3A:F2:AB:A5:3C`), RP2040 подключён; прошивка `0.021.20261230_1743.0236`
(firmware-only, FS 0228/конфиги сохранены). Проверено: после загрузки
`mode=normal`, `safe/idle=yes`; `/state/catalog` отдаёт имена ENUM из пула; `sys mode test`
+ `op_timeout_s/test_timeout_s=5` возвращают `normal` по таймауту; `sys mode ota` →
`sys mode prog` → `Mode busy: manual (rc=-8)`; в `ota/prog` запись в FS `409 BUSY`;
`/otaclient/update` (FW 0233→0234 и авто 0235→0236 через `powerOn`) даёт `mode=ota`,
`safe/idle=false` (сразу, без `loop()`), `ERR_BUSY` на смену режима, после ребута новая
FW и `normal/safe/idle=yes`; ручная прошивка RP2040 (`/fs/upload` + `/prog/flash` `pico_hil.bin`)
— `mode=prog`, `safe/idle=false`, повторный `/prog/flash` `423 busy`, итог `prog_status=ok`;
`progclient` autoFlash карточки `RP2040/ololo_rp20` v7 — `downloaded` + `flashed ok=true`,
`lastInstalledVersion=7`, `state=idle`; `prog show/status` печатают
`Core mode: normal (safe: yes, idle: yes)` и не меняют `busy`/`mode`.
Ограничения HIL: web `/update` (core_ota) и ArduinoOTA отдельно не прогонялись (в
`core_ota` проверен только отказ по версии `fileNameCheck`; путь otaclient покрыт);
ISP/SWD-субмодули — только сборка/L2-контракт (на стенде RP2040); host-тесты
`core_fs`/`core_wifi`/`core_ota` в WSL упираются в окружение native-тестов
(нет мока `Updater.h`/`ESPAsyncUDP.h` при локальном `module_udp`), не в правки ядра.

### Файлы версий

Всё ниже — генерируемые файлы, **не хранятся в git** (правила `.gitignore` ядра):

- `version_counter.txt` — MAJOR (строка 1), MINOR (строка 2)
- `build_counter.txt` — номер BUILD
- `.version_hashes` — git-хеши (в т.ч. хеш коммита проекта), отслеживается `2_version_builder.py`
- `src/version.h` — автогенерируемый C-заголовок со всеми макросами версий + git-информацией

Заголовки версий модулей `src/*_version.h` (например, `core_wifi_version.h`) в git **отслеживаются**: в них `3_module_version_gen.py` хранит номер версии и хеш последнего обработанного коммита.

### Файл версии файловой системы

`_version_fs.json` генерируется `4_fs_builder.py` и помещается в корень FS. Содержит:
- Полная версия прошивки + компоненты
- Git-информация (ветка, коммит, флаг dirty, тег)
- Версии и даты по модулям
- Статистика FS (размер, занято, свободно, число файлов, дата сборки)

## Структура каталогов

Документация каждого компонента (`module_*`, `device_*`) — в его `AGENTS.md` внутри папки
компонента (конвенция «всё своё ношу с собой»); корневые документы ядра — `README.md`,
`TRS.md`, `LAYERS.md`, `BUILD.md`, `TESTING.md`, `INVENTORY.md`.

```
EspModular-Core/
├── data/                    # Пустая (заглушка для сборщика FS; веб-файлы в src/core_* /web)
├── python/                  # Скрипты сборки
│   ├── 0_esp32_common.py     # Общие флаги размера и таблица разделов для всех ESP32
│   ├── 1_registry_pre_build.py # Хук регенерации registry (запускает module_registry_gen.py)
│   ├── 2_version_builder.py  # Генерация заголовка версии
│   ├── 3_module_version_gen.py # Генерация версий по модулям
│   ├── 4_fs_builder.py       # Подготовка образа FS
│   ├── 5_set_fs_data_dir.py  # Перенаправление каталога данных FS
│   ├── 6_copy_fw.py          # Копирование бинарника прошивки
│   ├── 7_copy_fs.py          # Копирование бинарника FS
│   ├── module_registry_gen.py # Автогенерация registry под выбранный env (помощник для 1/build_all)
│   ├── gen_page_head.py      # Динамическая генерация заголовка страницы (помощник для 4)
│   ├── gen_resources_catalog.py # Статический каталог ресурсов для module_macros (помощник для 4)
│   └── build_all.py          # Сборка всех env (ручной оркестратор)
├── src/                     # Исходный код
│   ├── common/              # Низкоуровневые утилиты (время + строки + общее)
│   │   ├── common.h/cpp     # hex2bin, urldecode, formatBytes, checkRange, escapeHtml, escapeJson
│   │   ├── TimeLib.h/cpp    # Форк библиотеки времени
│   │   └── StringArray.h    # Утилита связного списка (форк)
│   ├── main.h/cpp            # Точка входа (setup/loop), общие для проекта define
│   ├── debug.h / debug_prefix.cpp # Отладочные макросы логирования + DBG_MOD
│   ├── mod_context.h         # Контекст инициализации модулей (fs, hostname, password)
│   ├── core_sys/             # Ядро системы: защищённое хранилище/аутентификация/конфиг + инфо (CLASS_CORE_SYS)
│   │   ├── core_sys.h/cpp    # CLASS_CORE_SYS: config_sys.json, auth, hostname, FS-version
│   │   ├── common_module.h/cpp # ns_core_sys: isAdminPassValid, identCrcSkip, time-хелперы
│   │   ├── secure_store_types.h # Лимиты/ключи/флаги IDS2, strSecureStore
│   │   ├── secure_store_codec.* # Сборка/разбор IDS2/IDS1, CRC32
│   │   ├── secure_store.*    # Защищённая область: раздел sysid (ESP32) / EEPROM IDS1 (ESP8266)
│   │   ├── eertos.h/cpp      # Кооперативный планировщик задач
│   │   └── web/              # Системные страницы: system.html, recover.html, 404.html,
│   │                         #   config_sys.json, secret.json (только ESP8266)
│   ├── core_fs/             # ФС: страница Filesystem + API /fs/* (без редактора, без macros/ресурсов)
│   │   ├── core_fs.h/cpp    # CLASS_CORE_FS: маршруты, upload/download, версия
│   │   ├── core_fs_engine.* # обход LittleFS, CRUD, info
│   │   └── web/filesystem.html
│   ├── core_web/            # Ядро веб-сервера
│   │   ├── FSWebServerLib.h/cpp # Асинхронный веб-сервер + маршрутизация (AsyncFSWebServer)
│   │   ├── common_module.h/cpp # ns_core_web: getContentType
│   │   └── web/             # Главная страница устройства: index.html, GetJson.js, GetMarkup.js,
│   │                        #   style.css, page_head.html, page_bottom.html, esp.gif, logo.gif, favicon.ico
│   ├── ESPAsyncWebServer.h  # Форк библиотеки (в корне src, чтобы -Isrc перекрывал libdeps)
│   ├── modules_registry.h/cpp # Генерируется под env (не в git, пересоздаётся pre-скриптом сборки)
│   ├── version.h            # Автогенерируемый заголовок версии (не в git)
│   ├── core_wifi/           # Ядро Wi-Fi; слоистая структура:
│   │                        #   core_wifi.h + core_wifi_types.h + core_wifi_led.h
│   │                        #   + core_wifi.cpp (шаблон) + core_wifi_engine.cpp
│   │                        #   (+ web/wifi.html, wifi-slot.js, config_wifi0-3.json)
│   ├── core_ntp/            # Ядро NTP (+ web/ntp.html, config_ntp.json)
│   ├── core_ota/            # Ядро OTA (+ web/update.html, spark-md5.js)
│   ├── core_json/           # Ядро утилит JSON
│   ├── core_led/            # Ядро индикации светодиодом (common_module.h/cpp: ledPatLen, ledPatAt)
│   ├── core_terminal/       # Ядро последовательного терминала
│   ├── module_template/     # Шаблон модуля (эталон для создания новых; остаётся в ядре, не клон)
│   └── module_*/device_*/   # Клоны внешних репозиториев (в dev-копии лежат все компоненты), каждый со
│                           # своей .git; вне учёта ядра (см. .gitignore). Программатор:
│                           # src/module_program/{module_prog,submodule_isp,submodule_swd,submodule_rpico};
│                           # редактор FS: src/module_editor/.
│   └── *version.h           # Заголовки версий модулей (отслеживаются в git)
├── targets/                 # Конфиги таргетов PlatformIO
│   ├── targets_core.ini     # Ядровые env TestCore32/TestCore8266 (подключён всегда)
│   ├── targets_example.ini  # Примеры таргетов с компонентами (не подключён)
│   └── targets_user.ini     # Пользовательские определения таргетов (может отсутствовать)
├── tests/                   # Юнит-тесты ядра (см. раздел «Юнит-тестирование ядра»)
│   ├── core/<module>/       # run.sh + platformio.ini + test/ (+ http_api/) на модуль
│   ├── core/native/mocks/   # Централизованные host-моки Arduino/ESP
│   ├── compile_matrix/      # L3: run_matrix.py, envs.txt, negative_nocore/
│   └── scripts/             # run_core.sh, run_module.sh, gen_report.py, gen_coverage.py
├── test_reports/            # JUnit/логи/coverage юнит-тестов (генерируется, gitignored)
├── web_debug/               # Подготовленный каталог сборки FS (генерируется)
├── proj_fwbins/             # Собранные бинарники прошивки + FS (генерируется)
├── .pio/                    # Артефакты сборки PlatformIO
├── otasyncer-server/        # Главный и единственный репозиторий сервера (отдельный git)
├── partitions_esp32.csv     # Таблица разделов ESP32
├── platformio.ini           # Конфиг проекта PlatformIO
├── library.json             # Метаданные библиотеки
└── AGENTS.md                # Этот файл
```

### Отладочные макросы

У каждого модуля есть отдельный отладочный флаг и макрос:
- `DEBUG_SYS` → `DEBUGSYS(...)` (`[C_SYS]`)
- `DEBUG_OTA` → `DEBUGOTA(...)`
- `DEBUG_NTP` → `DEBUGNTP(...)`
- `DEBUG_JSON` → `DEBUGJSON(...)`
- `DEBUG_EDITOR` → `DEBUGEDITOR(...)` (`[M_EDITOR]`)
- `DEBUG_LED` → `DEBUGLOGLED(...)`
- `DEBUG_CORE_WIFI` → `DEBUG_CORE_WIFI(...)` (`[C_WIFI]`)
- `DEBUG_PROG` → `DEBUGLOGPROG(...)`
- `DEBUG_ISP` → `DEBUGLOGISP(...)`
- `DEBUG_SWD` → `DEBUGLOGSWD(...)`
- `DEBUG_UDP` → `DEBUGUDP(...)`
- `DEBUG_OTACLIENT` → `DEBUGOTACLIENT(...)`
- `DEBUG_I2C_MAPPER` → `DEBUGI2CMAPPER(...)`
- Полный актуальный список (включая `DEBUG_VEML7700`, `DEBUG_RDA5807M`, `DEBUG_PROJ_CLOCK`) — `TRS.md`, Приложение A.
- `RELEASE` определён → все отладочные макросы становятся пустышками

Все модульные макросы печатают префикс модуля `[C_]/[M_]/[D_]` (например `[C_WIFI]`,
`[M_UDP]`, `[D_CLOCKMECH]`) в начале каждой строки вывода через общий помощник
`DBG_MOD` (см. `src/debug.h` и `src/debug_prefix.cpp`). Префикс выводится только
в начале строки, поэтому паттерн `DEBUGXXX(__FUNCTION__); DEBUGXXX("\r\n");` даёт
один префикс на строку. `module_macros` и `core_terminal` префиксы не используют.

### Ключевые define

- `CONNECTION_LED` — GPIO для статусного светодиода (по умолчанию -1 = отключено)
- `AP_ENABLE_BUTTON` — GPIO для кнопки принудительного AP (по умолчанию -1 = отключено)
- `USE_LITTLEFS` — включить файловую систему LittleFS
- `HIDE_SECRET` — скрыть secret.json из браузера FS
- `PROGTYPE_ISP` / `PROGTYPE_SWD` / `PROGTYPE_RPICO` — включить субмодули программатора (выводятся из `submodule_isp`/`submodule_swd`/`submodule_rpico` в `src_filter`)
- `SWDPIN_CLK`, `SWDPIN_DATA` — назначение выводов SWD
- `PIN_MISO`, `PIN_MOSI`, `PIN_SCK`, `PIN_RST` — назначение выводов ISP

## Что осталось сделать

Открытые задачи и замечания (закрытые дефекты, отчёты сессий и методики — в
`archive/archive_AGENTS.md`).

- **Apply/save и resource-bus (`<namespace>.save`):** компоненты без resource-bus
  (`module_rgb`, `module_lcd-i2c`, `module_ds3231`, `device_clock-mech`,
  `device_mech-ring`) не имеют ни `regFunc`, ни функции сохранения — их веб-обработчики
  сохраняют напрямую, из макросов они недоступны. При добавлении resource-bus любому
  компоненту сразу реализовывать `<namespace>.save` (эталон —
  `device_electronica7_rgb::saveNow()`); масштабирование правила apply/save на эти
  компоненты — отдельная задача.
- **UI `macros.html` не проверялся в браузере:** интерактив (перетаскивание `.splitter`,
  независимость чекбоксов `SEL`/`CUR_EDIT`, `indeterminate` чекбокса «выделить всё»,
  кнопки start/stop) собран, но вживую не тестировался.
- **`module_program` — терминальные команды программатора:** OPEN-9 закрыт — read-only
  `prog` (`show`/`files [<name>]`/`status`/`help`) + скрытые алиасы `isp`/`swd`/`rpico`;
  старые `flash`/`flash2`/`stm32`/`swdf`/`avr` удалены. Для будущих HIL полезно завести
  `SWD_RST_PIN` по аналогии с RP2040.
- **`module_macros` — refs при массовом переименовании/удалении:** при удалении
  `unregisterFile()` освобождает активный runtime до сдвига `_files`; при будущих
  доработках массового переименования/удаления проверять отсутствие висячих Lua-refs.
- **Глобальный `busy` и автоматический NTP:** ручные сетевые операции, фоновые
  `otaclient`/`progclient`/`udp broadcast` и автоматический автомат Wi-Fi уже используют
  аренду `busy`; автоматический фоновый NTP пока не проверяет занятость.
- **Перед релизом:** прогнать host-тесты ядра `tests/scripts/run_core.sh` (L1+L2+L3).
