# core_sys — ядро системы

> **Ядровый модуль.** Компилируется всегда. Владеет идентичностью устройства,
> `config_sys.json`, защищённым энергонезависимым хранилищем, HTTP-аутентификацией/
> восстановлением, информацией о системе и **подсистемой виртуального времени**.

- **Файлы:** `core_sys.h`, `core_sys_types.h`, `core_sys.cpp` (шаблон), `core_sys_engine.cpp`
  (инфо/FS-версия), `core_sys_time.cpp` (виртуальное время), `common_module.*`,
  `secure_store_types.h`, `secure_store_codec.*`, `secure_store.*`, `eertos.*`
- **Registry:** `object=core_sys`, `namespace=system` (для `system.*`), `res=1`

## Назначение

- Идентичность (имя/серийник в защищённом хранилище), `config_sys.json`.
- HTTP-аутентификация и восстановление (`/recover*`); на ESP32 логин/пароль и
  контрольный вопрос/ответ хранятся в защищённом хранилище, на ESP8266 — в `/secret.json`.
- Информация о системе (причина сброса, chipinfo, about), кэш версии FS.
- Хранилище EERTOS (`eertos.*`) — кооперативный планировщик.

## Защищённое хранилище (secure store)

Энергонезависимая область, которая **не стирается** при обновлении прошивки и при
перезаписи/очистке файловой системы. Источник истины для идентичности, HTTP-auth и
Wi-Fi слота 0.

| Платформа | Область | Формат | Что хранится |
|---|---|---|---|
| ESP32 | data-раздел `sysid` (0x3FE000, 4 КБ) из `partitions_esp32.csv` | `IDS2` | имя, серийник, auth-блок (user/pass/secq/seca), SSID+пароль слота 0 |
| ESP8266 | EEPROM-сектор в конце flash | `IDS1` (legacy) | только имя/серийник |

Формат `IDS2` (рабочий буфер 1 КБ, `SECURE_STORE_SIZE`):

```
[0..3]   magic "IDS2"
[4]      версия записи (2)
[5]      флаги: bit0 — auth включён, bit1 — есть Wi-Fi-пара, bit2 — auth-блок захвачен
[6..7]   длина TLV-области (uint16 LE)
[8..11]  CRC32 (LE; по всей записи, поле CRC пропускается)
[12...]  TLV: ключ (1 Б), длина (1 Б), данные
```

Ключи TLV (`SECURE_KEY_*`, `secure_store_types.h`): `1` name, `2` serial, `3` user,
`4` pass, `5` secq, `6` seca, `7` Wi-Fi SSID, `8` Wi-Fi пароль. Лимиты полей —
`IDENT_MAX_*`/`SECURE_MAX_*`. Запись защищена CRC32; при несовпадении/повреждении
хранилище считается пустым. `IDS1` читается как legacy-запись; первое сохранение
переводит её в `IDS2`.

**Флаг `SECURE_FLAG_AUTH_BLOCK` (bit2).** Отделяет «auth-блок уже захвачен» от
«auth включён»: после `auth reset`/`/recover/reset` поля user/pass пусты, auth выключен,
но блок остаётся в записи. Без флага повторный старт снова считал бы `/secret.json`
(которого уже нет) и терял контрольный вопрос/ответ.

**Приоритет и зеркала.** Хранилище — источник истины; файлы `/config_sys.json` и
`/config_wifi0.json` — зеркала. При расхождении на старте зеркало перезаписывается
(`loadDeviceIdent`, `applySecureWifiConfig`). Серийник-заглушка (`""`/`"000"`) на новом
устройстве заменяется дефолтом платформы и сохраняется в хранилище.

**Миграция.** Если auth-блока в хранилище нет, `loadHTTPAuth()` однократно читает
legacy `/secret.json`, пишет его в хранилище и **удаляет файл**. На ESP32 `/secret.json`
больше не создаётся и не читается постоянно (в бэкапы `otasyncer-server` auth не
попадает). Условие восстановления auth из хранилища — наличие auth-блока
(`authStored`), а не пустые user/pass.

**Лог `no permits for creation` на ESP32.** На каждом старте в serial-лог попадает одна
безвредная строка `open(): /littlefs/secret.json does not exist, no permits for creation`.
Её даёт `removeHTTPAuthFile()` → `_fs->exists(SECRET_FILE)` (в `LittleFS` `exists()`
реализован через `open(path, "r", false)`, который логирует отсутствие файла); файл при
этом не создаётся. Проверять наличие через `exists()` до `open()` смысла нет — лог
выдаёт сам `exists()`.

**Wi-Fi слота 0.** Пара SSID+пароль хранится как одно целое: `getSecureWifi()`/
`setSecureWifi()`. `applySecureWifiConfig()` вызывается в `core_wifi::begin()` после
загрузки слотов, переносит пару в RAM/слот 0 и лечит зеркало; если хранилище пусто, а в
`/config_wifi0.json` есть реальный SSID — однократно переносит пару в хранилище.
Дефолтная заглушка (`WIFI_DEFAULT_SSID` = `YOUR_DEFAULT_WIFI_SSID`) не пишется.
`save_configWifi(0)` (веб) и терминал `wifi set 0 ssid|pass` (через `setSecureWifi()`)
пишут пару в хранилище только при её изменении.

**Сохранение.** `saveSecureStore()` выполняет read-modify-write всей записи под
`SysLockGuard` (auth/identity/Wi-Fi приходят и из задачи `AsyncTCP`). Атомарной
журнализации нет: пишется один блок размером с запись.

**Шифрование не применяется** (по требованию): отдельный раздел защищает от стирания
FS и обновления прошивки, но не от физического чтения flash.

**Диагностика.** Терминал `sys` — строка `Store: IDS2, auth=on, wifi=yes`;
`/system/devconf` — поле `store`; на ESP8266 `secureStoreStatus()` возвращает
`"IDS1 (identity only)"`. Стирание — `secureStoreErase()` (в UI/терминале не выведено).

## Виртуальное время системы

`core_sys` — **единственный владелец** времени и часового пояса. Потребители получают время
только через `core_sys.timeNow()` или ресурсы шины `time.*`. Прямые `now()`, `NTP.getTime()`,
`module_ds3231.getTime()` в потребителях запрещены.

Функциональные требования:

- **FR-SYS-TIME-1.** Реестр источников времени (до `CORE_SYS_TIME_MAX_SOURCES`), гибкий состав
  по сборке.
- **FR-SYS-TIME-2.** Выбор активного источника: `enabled` + валидный `get()`, максимальный `prio`,
  FCFS при равенстве.
- **FR-SYS-TIME-3.** Публикация ресурсов `time.*` в `core_state` (владелец namespace `time`).
- **FR-SYS-TIME-4.** Часовой пояс/DST — в `config_time.json`; применяются к NTP-источнику через
  `time.tz_changed`.
- **FR-SYS-TIME-5.** TZ/DST перенесены из `config_ntp.json` (однократная миграция legacy).
- **FR-SYS-TIME-6.** Обратная синхронизация подчинённых RTC (`syncIntervalS`).
- **FR-SYS-TIME-7.** Время показывается всегда: при включении внутренние часы стартуют с
  `00:00` (`CORE_SYS_TIME_FALLBACK_BASE`, 2000-01-01 00:00:00) и продолжают идти от последнего
  валидного (+1/сек) даже при отсутствии источников; `time.valid=false`, `time.fallback=true`.
  Ресурс `time.fallback` (BOOL) — признак работы внутренних часов без активного источника.
- **FR-SYS-TIME-8.** Backward-jump: источник с временем в прошлом не выбирается (кроме явного
  `time.set` / `time.sync_from` / первого валидного после старта).
- **FR-SYS-TIME-9.** Форсированный опрос `time.sync_from` / `/time/sync`.
- **FR-SYS-TIME-10.** `time.save` / `/time/save` — явная персистенция конфига (правило apply/save).
- **FR-SYS-TIME-11.** Секция «Time Sources» на веб-странице `system.html` и маршруты `/time/*` под `checkAuth`.
- **FR-SYS-TIME-12.** Runtime-детект дубликата имени источника (`addTimeSource` → `false`,
  `DEBUGSYS("duplicate time source '%s'")`).

## Time Source Provider API

Любой модуль-источник предоставляет 3 статических колбэка и регистрируется через
`core_sys.addTimeSource()`.

```cpp
typedef bool        (*TimeGetFn)(time_t& out);   // true — время достоверно
typedef bool        (*TimeSetFn)(time_t in);     // nullptr — read-only
typedef const char* (*TimeStatusFn)();           // "" — ok, иначе причина

core_sys.addTimeSource("ntp", 100, ntpGetTime, nullptr, ntpStatus);
```

- Имя источника = имя модуля без префикса (`core_ntp` → `"ntp"`, `module_ds3231` → `"ds3231"`).
- **Порядок `status()` → `get()`**: `status()` вызывается первым, каждый такт, для всех
  `enabled`-источников. Если результат непустой — источник считается невалидным, `get()` **не**
  вызывается. `get()` вызывается только если `status()` пуст или `nullptr`.
- Контракт `status()`: **дешёвый** health-check (I2C-read ≤ 2 транзакции, без сети),
  идемпотентный, без побочных эффектов; возвращает статический литерал.
- `get(out)` не блокирует, без побочных эффектов (кроме допустимого чтения статуса);
  `get()` вызывается не чаще раза в секунду, **кроме** форсированного опроса.
- `set(in)` опционален; вызывается только при `time.set` / `time.sync_from` и обратной
  синхронизации.
- Регистрация происходит до первого тика `time.tick`.

**Форсированный опрос.** `time.sync_from` (bus) и `/time/sync` (web) вызывают `timeTick()`
немедленно, но **не сбрасывают период** автоматического тика: следующий плановый `time.tick`
придёт через остаток интервала 1000 мс от последнего планового срабатывания (EERTOS
`SetTimerTask` идемпотентен по указателю, `time.tick` уже стоит в очереди).

**Backward-jump.** Если время кандидата меньше системного более
чем на `CORE_SYS_TIME_BACKJUMP_MAX_S` (2) и системное время было валидно последние
`CORE_SYS_TIME_BACKJUMP_GRACE_S` (600) — кандидат отклоняется, `status()` показывает
`"time in past (use time.sync_from)"`. Проверка применяется в т.ч. к **текущему активному**
источнику: плохой обратный ре-синк (NTP/DS3231) не уводит часы назад. Откат разрешён через
`time.set` / `time.sync_from` или при первом валидном источнике после старта. Переходы активного
источника (`first`/`switch`/`lost`) и причины невалидности логируются через `DEBUGSYS`.

**Fallback.** При отсутствии валидных источников: `setTime(t)` в `timeTick` **не** вызывается,
если `timeStatus() == timeSet` (не конфликтуем с sync-provider NTPClientLib) — TimeLib тикает
сам. `setTime(t)` вызывается только при: (i) первом успехе после старта (`_timeLastValid == 0`),
(ii) смене активного (`_timeActiveIdx != <индекс активного>`, включая возврат из fallback
`255 → idx`).

**RTC-обратная синхронизация** — `set(now())` для источников с `set()` и `prio` ниже активного;
дефолт `syncIntervalS = 3600` (0 — выключено).

**Эталонные реализации:**
- read-only — `src/core_ntp/` (`../core_ntp/AGENTS.md`);
- с записью — `src/module_ds3231/` (`../module_ds3231/AGENTS.md`).

### Как добавить новый источник (чеклист)

1. Модуль собран в env (`src_filter` включает его папку).
2. В `<module>.cpp` — статические колбэки `<name>GetTime` / `<name>SetTime` (или пропустить) /
   `<name>Status` (или пропустить).
3. В `<module>.h` — `void registerTimeSource();`.
4. `<name>` = имя модуля без префикса; дефолтный `prio`: NTP 100, DS3231 50, GPS 200, HTTP 30.
5. В `<module>.ini` → `[registry]` → `time_source = 1`.
6. Критерий валидности `get()`: NTP `SyncStatus() && (now-lastSync)<STALE`; DS3231
   `isConnected() && !OSF && t>=2020-01-01`; GPS `fix && satellites>=N`; HTTP успешный ответ.
7. При поддержке записи — `set()`; иначе `nullptr`.
8. `registerTimeSource()` реализуется через `core_sys.addTimeSource(...)`.
9. Обновить `<module>/AGENTS.md`.

Генератор `python/module_registry_gen.py` сам вставляет `<module>.registerTimeSource();` в
`core_begin`/`modules_begin`/`dev_begin` сразу после `*_register_resources()`, до `begin()`
периферии.

## Bus-контракт (namespace `time`)

| Имя | Тип | RW | Смысл |
|---|---|---|---|
| `time.now` | TIME | ro | системное время (epoch) или fallback |
| `time.now_str` | STR | ro | `"YYYY-MM-DD HH:MM:SS"` |
| `time.hour` / `minute` / `second` | I32 | ro | компоненты (обновляются в `timeTick`) |
| `time.valid` | BOOL | ro | есть валидный источник |
| `time.fallback` | BOOL | ro | идут внутренние часы (активного источника нет) |
| `time.source` | STR | ro | имя активного (`""` если нет) |
| `time.source_count` | I32 | ro | число источников |
| `time.sources` | STR | ro | CSV имён |
| `time.tz` | I32 | rw | часовой пояс, десятые доли часа (`30` = +03:00) |
| `time.dst` | BOOL | rw | летнее время |

События: `time.synced`, `time.lost`, `time.source_changed`, `time.tz_changed`,
`time.source_invalid` (STR `"<name>:<reason>"`). `source_changed` эмитится только при переходе
активного с одного имени на другое (в т.ч. первый выбор); при потере активного — не эмитится.
`time.sources`/`time.source_count` обновляются только в `addTimeSource` (через `timeEmitSources`).

Функции: `time.set` (TIME→), `time.sync_from` (STR→), `time.save` (→).

## Конфиг `/config_time.json`

```json
{ "timeZone": 30, "daylight": false, "syncIntervalS": 3600,
  "sources": { "ntp": { "prio": 100, "enabled": true } } }
```

- Дефолт `timeZone=30` (UTC+3), редактируемый через `/time/save`. Файл по умолчанию поставляется
  с образом FS (`web/config_time.json`).

- Файл создаётся только явным `time.save` / `/time/save` (правило apply/save). Если файла нет:
  legacy `timeZone`/`daylight` из `/config_ntp.json` (однократная миграция), иначе дефолты в
  памяти (`timeZone=0`, `daylight=false`, `syncIntervalS=3600`).
- `time.tz`/`time.dst` — rw: запись через шину применяется на ближайшем `timeTick`
  (реконсиляция шины и `_timeTzDec`/`_timeDst`). Дефолт в RAM при отсутствии файла —
  `timeZone=0` (`_timeTzDec` в `core_sys.h`), при поставке с образом FS — `30` из
  `web/config_time.json`.

## Веб-интерфейс

`index.html` — единая информационная страница (устройство, прошивка, Wi-Fi, NTP;
`global_table_style`); `system.html` — настройки и секция «Time Sources» (отдельной
страницы `time.html` больше нет).

| Метод | URL | Назначение |
|---|---|---|
| GET | `/time/info` | CVT: `time_now`, `time_now_str`, `time_valid`, `time_fallback`, `time_source`, `time_sources`, `time_tz`, `time_dst`, `time_sync_interval` |
| GET | `/time/sources` | JSON-массив источников (`AsyncResponseStream`) |
| POST | `/time/save` | `tz`, `dst`, `syncIntervalS`, `<name>_prio`, `<name>_enabled` |
| POST | `/time/set` | `value=<epoch>` |
| POST | `/time/sync` | `source=<name>` |
| GET | `/time/ver` | версия |

Все под `checkAuth`.

### Маршруты `/recover*`

`/recover`, `/recover/status`, `/recover/reset` — **публичные** (без `checkAuth`; пароль
забыт). `AsyncCallbackWebHandler::canHandle()` считает URI `_uri` префиксом и для
подпутей (`request->url().startsWith(_uri + "/")`), поэтому подмаршруты
(`/recover/status`, `/recover/reset`) должны регистрироваться **до** `"/recover"`:
иначе GET `/recover/status` перехватывается файловым обработчиком `/recover` и отдаёт
страницу вместо CVT-ответа.

## Слоистая структура

- `core_sys_types.h` — define'ы/типы (в т.ч. `strTimeSource`, `TimeGetFn/TimeSetFn/TimeStatusFn`).
- `core_sys.h` — класс `CLASS_CORE_SYS`.
- `core_sys.cpp` — шаблон: `begin`, `register_resources` (делегирует `registerTimeResources`),
  `web_Init`.
- `core_sys_engine.cpp` — информация о системе, FS-версия.
- `core_sys_time.cpp` — реестр источников, `timeTick`, конфиг, bus-функции, web-обработчики.
- `secure_store_types.h` — лимиты, ключи/флаги `IDS2`, `strSecureStore`.
- `secure_store_codec.*` — сборка/разбор `IDS2`/`IDS1`, CRC32 (чистые функции).
- `secure_store.*` — чтение/запись/стирание flash-раздела (ESP32) или EEPROM (ESP8266).
- `common_module.*` — `ns_core_sys`: `isAdminPassValid`, `identCrcSkip`, `timeSelectActive`,
  `timeCsvNames`, `timeParseTz`, `timeFormatNowStr`, `timeSelectBackJump`.

## Тестирование

- L1/L2 — `tests/core/core_sys/test/test_l2_core_sys.cpp` (единый TU), прелюдия
  `override_prelude_core_sys.h`, реальные `core_state`/`core_task`/`core_json`/`common/Time.cpp`.
- L1 хранилища — `test_secure_codec_*` (roundtrip `IDS2`, CRC/битые записи, чтение `IDS1`)
  и `test_secure_store_*` (load/save/erase, приоритет хранилища над зеркалом, Wi-Fi-пара).
- L4 — `tests/core/core_sys/http_api/test_time_api.py`; `/recover` и `/recover/status` — `test_sys_api.py`.
- Гейт покрытия: `core_sys_time.cpp` и `core_sys/common_module.cpp` ≥80% (пофайлово).
- L1 терминала: `ns_core_sys::terminalValidateIdent`, `terminalValidateAuthUser`,
  `ns_core_terminal` helpers (в том же `test_l2_core_sys.cpp`).

## Терминал

- `core_sys_terminal.cpp`: `terminalRegister()` регистрирует `sys` и скрытые алиасы
  `?`, `info`, `ver`, `stat`, `name`, `serial`, `auth`, `reset`, `id`.
- `?`/`sys` — CPU/RAM/FS/режим/время/Wi-Fi (STA или AP + клиенты MAC/IP через
  `wifi.ap_clients_list`); `info` — серийник/chip; `ver` — FW/FS/git + таблица
  `modulesCompiledInfo()`; `stat` — kind/mode/prio/флаги компонентов.
- `name`/`serial`: 1..63, `A-Za-z0-9-_`; `auth user`: 1..32, `A-Za-z0-9._-`;
  `auth pass`: 8..63, `A-Za-z0-9`. `auth` показывает user/pass/secq/seca открыто.
- `reset`, `auth off`, `auth reset` — через `TerminalConfirm()` (`y/n`, 30 с).
- `sys mode [<name|index>]` — отладочная команда: без аргумента показывает текущий
  режим ядра и список значений, с аргументом вызывает
  `core_state.requestMode(m, 50, "manual")` (`init/normal/ota/fs_update/prog/test`).
  При занятости режима печатает причину (`core_state.modeErrorText()`); для смены своего
  manual-режима нужен `sys mode normal` (без вытеснения чужого long-режима).
- `sys time` — время, источник, TZ/DST и интервал синхронизации; `sys tz [<tenths>]` —
  показать/задать пояс (десятые доли часа, `-120..130`), `sys dst [on|off]` — показать/задать
  летнее время (изменения применяются и откладывают `time.save`); `sys sync` — источники
  (`prio`/`enabled`/интервал), `sys sync <source>` — форсированный опрос,
  `sys sync interval <s>`, `sys sync prio <source> <p>`, `sys sync enable <source> on|off`;
  `sys save` — сохранить `config_time.json` и `config_sys.json`.
- `system.save` (resource-bus) — отложенное сохранение `config_sys.json` (только он; время
  сохраняется через `time.save`); `html_system_Save()` сохраняет только реально изменившиеся
  `name`/`serial`.
- `components_info.h/.cpp` + weak-заглушка; сильная таблица генерируется в
  `modules_registry.cpp` (`python/module_registry_gen.py`).
