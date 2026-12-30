# EspModular-Core

Универсальная прошивка для **ESP8266** и **ESP32** с веб-интерфейсом, предназначенная для программирования микроконтроллеров по локальной сети, а также для удалённого управления устройствами.

Проект построен по **модульной архитектуре**: есть набор **ядер (core)** — обязательных модулей, которые присутствуют в любой сборке, и **подключаемые модули**, которые добавляются через конфигурацию таргета в `platformio.ini` и ini файлы в папке targets.

---

## Содержание

- [Архитектура проекта](#архитектура-проекта)
  - [Ядра (core)](#ядра-core)
  - [Подключаемые модули](#подключаемые-модули)
- [Статус репозиториев](#статус-репозиториев)
- [Поддерживаемые платформы](#поддерживаемые-платформы)
- [Таргеты (конфигурации сборки)](#таргеты-конфигурации-сборки)
- [Базовый функционал](#базовый-функционал)
- [Назначение прошивки](#назначение-прошивки)
- [Основа прошивки](#основа-прошивки)
- [Требования](#требования)
- [Первое знакомство с проектом](#первое-знакомство-с-проектом)
- [Структура директорий](#структура-директорий)
- [Система версионирования](#система-версионирования)
  - [Формат версии](#формат-версии)
  - [Файлы счётчиков версий](#файлы-счётчиков-версий)
  - [Генерация version.h (2_version_builder.py)](#генерация-versionh-2_version_builderpy)
  - [Генерация модульных версий (3_module_version_gen.py)](#генерация-модульных-версий-3_module_version_genpy)
  - [Именование файлов прошивки и ФС](#именование-файлов-прошивки-и-фс)
  - [Файл _version_fs.json](#файл-_version_fsjson)
- [Python-скрипты сборки](#python-скрипты-сборки)
  - [0_esp32_common.py](#0_esp32_commonpy)
  - [1_registry_pre_build.py](#1_registry_pre_buildpy)
  - [2_version_builder.py](#2_version_builderpy)
  - [3_module_version_gen.py](#3_module_version_genpy)
  - [4_fs_builder.py](#4_fs_builderpy)
  - [gen_page_head.py](#gen_page_headpy)
  - [gen_resources_catalog.py](#gen_resources_catalogpy)
  - [5_set_fs_data_dir.py](#5_set_fs_data_dirpy)
  - [6_copy_fw.py](#6_copy_fwpy)
  - [7_copy_fs.py](#7_copy_fspy)
  - [Порядок выполнения скриптов](#порядок-выполнения-скриптов)
- [Файлы настроек (конфигурации)](#файлы-настроек-конфигурации)
- [Компиляция и отладка](#компиляция-и-отладка)
- [Загрузка прошивки (UART/OTA)](#загрузка-прошивки-uartota)
- [Загрузка образа файловой системы](#загрузка-образа-файловой-системы)
- [Первое включение](#первое-включение)
- [Резервирование точек доступа](#резервирование-точек-доступа)
- [Веб-авторизация](#веб-авторизация)
- [Список веб-страниц](#список-веб-страниц)
- [Подключаемые модули: документация](#подключаемые-модули-документация)
- [Условия пользования](#условия-пользования)

---

#### Используемые сокращения
> **ФС** — Файловая система
>
> **ТД** — Точка доступа
>
> **FOTA** — Firmware Over-The-Air (обновление прошивки по воздуху)
---
## Архитектура проекта

Проект разделён на две категории модулей:

### Ядра (core)

Ядра — это модули, которые **всегда присутствуют** в прошивке независимо от выбранного таргета. Они обеспечивают базовый функционал устройства.

В основе архитектуры проекта используется **EERTOS** — кооперативный диспетчер задач и таймеров (не является операционной системой). EERTOS обеспечивает циклический вызов задач и работу программных таймеров без использования прерываний.

| Модуль | Директория | Назначение |
|--------|-----------|-----------|
| **core_sys** | `src/core_sys/` | Идентичность/конфиг системы, HTTP-auth, информация о системе; **виртуальное время**: агрегатор источников (NTP/DS3231/…), TZ/DST, ресурсы `time.*` |
| **core_wifi** | `src/core_wifi/` | Wi-Fi клиент/точка доступа, управление 4 профилями подключения, сканирование эфира |
| **core_ntp** | `src/core_ntp/` | NTP клиент с поддержкой 3 серверов (основной + 2 резервных), автоматическое переключение |
| **core_ota** | `src/core_ota/` | Самообновление прошивки ESP (FOTA) через веб-интерфейс, проверка версий файловой системы |
| **core_json** | `src/core_json/` | Утилиты для работы с JSON-документами (сохранение/загрузка) |
| **core_led** | `src/core_led/` | LED-индикация, макросы для отображения событий (Wi-Fi, ошибки, успех, ожидание) |
| **core_terminal** | `src/core_terminal/` | Serial-терминал с набором команд для отладки и управления |
| **core_web** | `src/core_web/` | Веб-сервер и общие веб-страницы/скрипты |
| **core_fs** | `src/core_fs/` | Работа с файловой системой: страница Filesystem и HTTP API `/fs/*` |
| **core_state** | `src/core_state/` | Ресурсная шина: реестр ресурсов, события, режимы ядра, аренда занятости |
| **core_task** | `src/core_task/` | Именованные периодические и отложенные задачи поверх EERTOS |

### Подключаемые модули

Подключаемые модули **не входят** в базовую прошивку. Это **опциональные модули**: они добавляются через `src_filter` в конфигурации таргета и активируются соответствующими `build_flags`. Полный реестр компонентов — в `INVENTORY.md`; для сборки нужны склонированные репозитории модулей.

> Документация каждого компонента лежит в `<component>/AGENTS.md` (по аналогии с корневым `AGENTS.md`) — это инструкции, привязанные к компоненту и читаемые агентом в контексте этого компонента. Пользовательские разделы (руководства по работе с программаторами, веб-интерфейсом и т.п.) также находятся там.

| Модуль | Директория | Флаг активации | Назначение | Документация |
|--------|-----------|---------------|-----------|--------------|
| **module_program** (ISP) | `src/module_program/` (module_prog + submodule_isp) | `-D PROGTYPE_ISP` | AVR-ISP программатор (AtMega/AtTiny) | `src/module_program/AGENTS.md` |
| **module_program** (SWD) | `src/module_program/` (module_prog + submodule_swd) | `-D PROGTYPE_SWD` | SWD программатор (STM32) | `src/module_program/AGENTS.md` |
| **module_program** (RP2040) | `src/module_program/` (module_prog + submodule_rpico) | `-D PROGTYPE_RPICO` | SWD программатор RP2040 (Raspberry Pi Pico) | `src/module_program/AGENTS.md` |
| **module_udp** | `src/module_udp/` | `-D MODULE_UDP` | UDP-широковещание, обнаружение устройств в сети | `src/module_udp/AGENTS.md` |
| **module_editor** | `src/module_editor/` | `-D MODULE_EDITOR` | Браузер файловой системы, редактор .html/.txt/.json/.js файлов (форк Ace), загрузка/удаление | `src/module_editor/AGENTS.md` |
| **module_ds3231** | `src/module_ds3231/` | `-D MODULE_DS3231` | Часы реального времени DS3231 | `src/module_ds3231/AGENTS.md` |
| **module_gpio** | `src/module_gpio/` | `-D MODULE_GPIO` | Управление GPIO через веб-интерфейс | `src/module_gpio/AGENTS.md` |
| **module_lcd-i2c** | `src/module_lcd-i2c/` | `-D MODULE_LCD_I2C` | LCD I2C дисплей | `src/module_lcd-i2c/AGENTS.md` |
| **module_macros** | `src/module_macros/` | `-D MODULE_MACROS=1` | Макросы/сценарии (Lua), только ESP32 | `src/module_macros/AGENTS.md` |
| **module_otaclient** | `src/module_otaclient/` | `-D MODULE_OTACLIENT=1` | OTA-клиент (получение обновлений с удалённого сервера) | `src/module_otaclient/AGENTS.md` |
| **module_progclient** | `src/module_progclient/` | `-D MODULE_PROGCLIENT` | Синхронизация прошивок целевого МК с `otasyncer-server` (ESP32) | `src/module_progclient/AGENTS.md` |
| **module_rgb** | `src/module_rgb/` | `-D MODULE_RGB` | RGB-лента/матрица (WS2812) | `src/module_rgb/AGENTS.md` |
| **module_i2c-mapper** | `src/module_i2c-mapper/` | `-D MODULE_I2C_MAPPER` | Сканер шины I2C | `src/module_i2c-mapper/AGENTS.md` |
| **module_bmp280** | `src/module_bmp280/` | `-D MODULE_BMP280` | Датчик температуры и давления BMP280 (I2C) | `src/module_bmp280/AGENTS.md` |
| **module_ccs811** | `src/module_ccs811/` | `-D MODULE_CCS811` | Датчик качества воздуха CCS811 (I2C) | `src/module_ccs811/AGENTS.md` |
| **module_hdc1080** | `src/module_hdc1080/` | `-D MODULE_HDC1080` | Датчик температуры и влажности HDC1080 (I2C) | `src/module_hdc1080/AGENTS.md` |
| **module_veml7700** | `src/module_veml7700/` | `-D MODULE_VEML7700` | Люксметр VEML7700 (I2C) | `src/module_veml7700/AGENTS.md` |
| **module_uart2tcp** | `src/module_uart2tcp/` | `-D MODULE_UART2TCP` | UART2↔TCP/WebSocket мост с веб-терминалом (ESP32) | `src/module_uart2tcp/AGENTS.md` |
| **module_RDA5807m** | `src/module_RDA5807m/` | `-D MODULE_RDA5807M` | FM/RDS-приёмник RDA5807M, источник времени (freeze) | `src/module_RDA5807m/AGENTS.md` |
| **module_template** | `src/module_template/` | `-D MODULE_TEMPLATE` | Шаблон модуля — эталон для новых (входит в ядро) | `src/module_template/AGENTS.md` |

### Устройства (device_*)

Устройства — тоже **опциональные** репозитории-«рецепты сборки»: в `.ini` перечисляют нужные модули. Для сборки необходимо клонировать само устройство и все указанные в его `.ini` модули.

| Устройство | Директория | Флаг активации | Назначение | Документация |
|-----------|-----------|---------------|-----------|--------------|
| **device_clock-mech** | `src/device_clock-mech/` | `-D DEVICE_CLOCKMECH=1` | Механические часы | `src/device_clock-mech/AGENTS.md` |
| **device_mech-ring** | `src/device_mech-ring/` | `-D DEVICE_RINGMECH=1` | Механические часы с боем | `src/device_mech-ring/AGENTS.md` |
| **device_electronica7_rgb** | `src/device_electronica7_rgb/` | `-D DEVICE_E7RGB=1` | Часы «Электроника-7» RGB (матрица) | `src/device_electronica7_rgb/AGENTS.md` |
| **device_projection_clock** | `src/device_projection_clock/` | `-D DEVICE_PROJ_CLOCK=1` | Проекционные часы ЧЧ:ММ:СС (60 LED) | `src/device_projection_clock/AGENTS.md` |

---

## Статус репозиториев

Сводка состояния репозиториев проекта по состоянию на 2026-12-31. Подробности и ограничения — в `README.md` и `AGENTS.md` соответствующего репозитория.

| Компонент | Репозиторий | Состояние |
|-----------|-------------|-----------|
| **EspModular-Core** | [Arcanum753/EspModular-Core](https://github.com/Arcanum753/EspModular-Core) | Ядро проекта; актуальная ветка `dev`, открытая бета |
| **otasyncer-server** | [Arcanum753/otasyncer-server](https://github.com/Arcanum753/otasyncer-server) | Рабочий; открытая бета; поддерживается только Windows 10 |
| **module_program** | [Arcanum753/module_program](https://github.com/Arcanum753/module_program) | Рабочий; RP2040 проверен на HIL, ISP/SWD — сборка/L2-контракт |
| **module_udp** | [Arcanum753/module_udp](https://github.com/Arcanum753/module_udp) | Рабочий |
| **module_editor** | [Arcanum753/module_editor](https://github.com/Arcanum753/module_editor) | Рабочий; без resource-bus |
| **module_ds3231** | [Arcanum753/module_ds3231](https://github.com/Arcanum753/module_ds3231) | Рабочий (источник времени); без resource-bus |
| **module_gpio** | [Arcanum753/module_gpio](https://github.com/Arcanum753/module_gpio) | Экспериментальный (демо/заглушка); без resource-bus |
| **module_lcd-i2c** | [Arcanum753/module_lcd-i2c](https://github.com/Arcanum753/module_lcd-i2c) | Рабочий; без resource-bus |
| **module_macros** | [Arcanum753/module_macros](https://github.com/Arcanum753/module_macros) | Рабочий (ESP32); UI не проверялся в браузере |
| **module_otaclient** | [Arcanum753/module_otaclient](https://github.com/Arcanum753/module_otaclient) | Рабочий; OTA FW/FS проверены на HIL |
| **module_progclient** | [Arcanum753/module_progclient](https://github.com/Arcanum753/module_progclient) | Рабочий (ESP32); прошивка цели проверена на HIL |
| **module_rgb** | [Arcanum753/module_rgb](https://github.com/Arcanum753/module_rgb) | Рабочий; без resource-bus |
| **module_i2c-mapper** | [Arcanum753/module_i2c-mapper](https://github.com/Arcanum753/module_i2c-mapper) | Рабочий |
| **module_RDA5807m** | [Arcanum753/module_RDA5807m](https://github.com/Arcanum753/module_RDA5807m) | Заморожен (FREEZE); на железе не работает |
| **module_veml7700** | [Arcanum753/module_veml7700](https://github.com/Arcanum753/module_veml7700) | Рабочий |
| **module_bmp280** | [Arcanum753/module_bmp280](https://github.com/Arcanum753/module_bmp280) | Рабочий; проверен на HIL (ESP32) |
| **module_ccs811** | [Arcanum753/module_ccs811](https://github.com/Arcanum753/module_ccs811) | Рабочий; проверен на HIL (ESP32) |
| **module_hdc1080** | [Arcanum753/module_hdc1080](https://github.com/Arcanum753/module_hdc1080) | Рабочий; проверен на HIL (ESP32) |
| **module_uart2tcp** | [Arcanum753/module_uart2tcp](https://github.com/Arcanum753/module_uart2tcp) | Рабочий (ESP32); проверен на HIL (4 стенда) |
| **device_clock-mech** | [Arcanum753/device_clock-mech](https://github.com/Arcanum753/device_clock-mech) | Рабочий (ESP32); без resource-bus |
| **device_mech-ring** | [Arcanum753/device_mech-ring](https://github.com/Arcanum753/device_mech-ring) | Рабочий (ESP32); требует `device_clock-mech`; без resource-bus |
| **device_electronica7_rgb** | [Arcanum753/device_electronica7_rgb](https://github.com/Arcanum753/device_electronica7_rgb) | Рабочий (ESP32); resource-bus `e7` |
| **device_projection_clock** | [Arcanum753/device_projection_clock](https://github.com/Arcanum753/device_projection_clock) | Рабочий (ESP32); resource-bus `proj_clock` |
| **module_template** | [EspModular-Core/src/module_template](https://github.com/Arcanum753/EspModular-Core/tree/dev/src/module_template) | Входит в ядро; эталонный шаблон |

---

## Поддерживаемые платформы

- **ESP8266** — Wemos D1 Mini, Wemos D1 Mini Pro
- **ESP32** — uPesy WROOM, ESP32-CAM, ESP32-C3 Super Mini и другие

---

## Таргеты (конфигурации сборки)

Конфигурации сборки (таргеты) описываются в файлах:

- `targets/targets_example.ini` — примеры готовых конфигураций
- `targets/targets_user.ini` — пользовательские конфигурации

### Примеры таргетов

**ESP32 + SWD программатор (STM32):**
```ini
[env:esp32-swd]
extends = env:esp32
src_filter = ${platformio.src_filter} +<module_program/module_prog/> +<module_program/submodule_swd/> +<module_udp/>
build_flags=
    ${env.build_flags}
    ${env:esp32.build_flags}
    -D MODULE_UDP=1
    -D PROGTYPE_SWD=1
    -D SWDPIN_CLK=21
    -D SWDPIN_DATA=19
```

**ESP32 + RP2040 SWD программатор (Raspberry Pi Pico):**
```ini
[env:esp32-rpico]
extends = env:esp32
src_filter = ${platformio.src_filter} +<module_program/module_prog/> +<module_program/submodule_rpico/> +<module_udp/>
build_flags=
    ${env.build_flags}
    ${env:esp32.build_flags}
    -D SWDPIN_CLK=21
    -D SWDPIN_DATA=19
    -D RPICO_RST_PIN=22
    -D RPICO_SWD_DELAY=2
```
`MODULE_*`/`PROGTYPE_*` выводятся в `src/modules_defines.h` автоматически из `src_filter`.

**ESP32 + AVR-ISP программатор:**
```ini
[env:esp32-isp]
extends = env:esp32
src_filter = ${platformio.src_filter} +<module_program/module_prog/> +<module_program/submodule_isp/> +<module_udp/>
build_flags=
    ${env.build_flags}
    ${env:esp32.build_flags}
    -D MODULE_UDP
    -D PROGTYPE_ISP
    -D PIN_MISO=19
    -D PIN_MOSI=23
    -D PIN_SCK=18
    -D PIN_RST=5
```

**ESP8266 + GPIO модуль:**
```ini
[env:esp8266-gpio]
extends = env:esp8266
src_filter = ${platformio.src_filter} +<module_gpio/>
build_flags=
    ${env.build_flags}
    ${env:esp8266.build_flags}
    -D MODULE_GPIO=1
```

---

## Базовый функционал

1. Wi-Fi клиент/точка доступа;
1. Работа с одной из четырёх Wi-Fi точек доступа (далее — ТД) с индивидуальным хранением сетевых настроек каждой ТД (DHCP/статичный IP);
1. Веб-сервер. Веб-страницы;
1. Файловая система (далее ФС);
1. NTP клиент. Возможность переключения на другой NTP сервер в случае невозможности подключения к основному (один основной + два резервных);
1. Самообновление прошивки (FOTA) ESP8266/ESP32 микроконтроллера через веб-интерфейс;
1. Браузер файловой системы и редактор .html, .txt, .json, .js файлов;
1. Защита от неавторизованных пользователей с использованием логина и пароля;
1. **AVR-ISP программатор** (подключаемый модуль) на основе проекта https://github.com/adafruit/Standalone-Arduino-AVR-ISP-programmer/;
1. Загрузка и проверка .hex файлов. Прошивка .hex файлами AVR чипа;
1. Редактирование fuse битов AVR чипа по маске;
1. **SWD программатор** для STM32 (подключаемый модуль) на основе проектов https://github.com/atc1441/ESP32_nRF52_SWD , https://codeberg.org/blackmagic-debug/blackmagic ; 
1. **UDP-широковещание** для обнаружения устройства в сети (подключаемый модуль) через вспомогательное приложение;
1. **OTA-клиент** для автоматического получения обновлений с сервера (подключаемый модуль);
1. **GPIO-модуль** для управления пинами через веб-интерфейс (подключаемый модуль);

---

## Назначение прошивки

Прошивка для микроконтроллеров **ESP8266** и **ESP32** предназначенная для:
- Прошивки микроконтроллеров семейств **AVR** (AtMega/AtTiny) через веб-интерфейс по локальной сети;
- Прошивки микроконтроллеров **STM32** (F1, F4) через интерфейс SWD;
- Удалённого управления GPIO;
- Создания распределённых систем с обнаружением устройств по UDP.

---

## Основа прошивки

За основу взята прошивка https://github.com/gmag11/FSBrowserNG и по сути данный репозиторий является глубоко модифицированным и переделанным форком.

Также использовался https://github.com/adafruit/Standalone-Arduino-AVR-ISP-programmer/ из которого взяты некоторые фрагменты кода по работе протокола ISP программатора.

---

## Требования

Предполагается, что пользователь, скачавший данный репозиторий, умеет работать в редакторе кода **VSCode** и с плагином **PlatformIO**.

Данный проект создавался в **VSCode** (версии 1.89.1) с установленным плагином **PlatformIO** (версии 3.3.3).

Для создания `.hex` файлов для AVR-чипов (только при использовании опционального модуля `module_program` с ISP-программатором) требуется **Atmel Studio** или **Microchip Studio** версий не старше 2023 года. Для сборки ядра это не обязательно.

---

## Первое знакомство с проектом

1. Ознакомиться с данным описанием репозитория;
2. Скачать и установить **VSCode** и плагин **PlatformIO**;
3. Склонировать репозиторий;
4. Выбрать или создать таргет в `targets/targets_user.ini`;
5. Подтянуть репозитории нужных модулей/устройств под выбранный таргет:
   ```bash
   python python/fetch_modules.py --env <env_name> --dry-run
   python python/fetch_modules.py --env <env_name>
   ```
   Затем раскомментировать нужные `.ini` компонентов в `platformio.ini` (`extra_configs`).
   Утилита читает `src_filter` таргета, находит компоненты `module_*`/`device_*` и клонирует
   отсутствующие репозитории в `src/`.
6. Скомпилировать проект;
7. Сформировать образ ФС;
8. Загрузить образ ФС через UART;
9. Прошить ESP8266/ESP32 через UART.

---

## Структура директорий

| Директория | Назначение |
|-----------|-----------|
| **data** | Содержит все веб-страницы и файлы веб-сервера. Из этой директории подготавливается файл-образ ФС |
| **python** | Python-скрипты для сборки: генерация версий, сборка ФС, копирование бинарных файлов |
| **src** | Содержит файлы исходного кода |
| **src/core_\*** | Ядра (core) — обязательные модули |
| **src/module_\*** | Подключаемые модули |
| **targets** | Конфигурации таргетов (`.ini` файлы) |
| **.pio** | Содержит файлы плагина PlatformIO, в том числе `firmware.bin` (путь: `.pio\build\<env_name>\firmware.bin`) |
| **proj_fwbins** | Директория, куда после сборки копируются бинарные файлы прошивки и ФС с версией в имени |
| **web_debug** | Директория для отладки ФС: содержит подготовленные файлы ФС перед сборкой образа |


---

## Система версионирования

В проекте реализована автоматическая система версионирования как для самой прошивки ESP, так и для каждого модуля (ядра и подключаемого) в отдельности. Система основана на Python-скриптах, которые запускаются на этапе сборки PlatformIO.

### Формат версии

Версия прошивки формируется по шаблону:

```
MAJOR.MINOR.DATE.BUILD
```

Где:
- **MAJOR** (1 цифра) — мажорная версия, задаётся вручную в `version_counter.txt`
- **MINOR** (3 цифры) — минорная версия, задаётся вручную в `version_counter.txt`, автоматически увеличивается при изменении git-коммита
- **DATE** (13 символов) — дата и время сборки в формате `ГГГГММДД_ЧЧММ` (например, `20260403_1610`)
- **BUILD** (4 цифры) — номер сборки, автоматически увеличивается при каждой компиляции

Пример полной версии: **`0.015.20260403_1610.0595`**

### Файлы счётчиков версий

| Файл | Назначение | Формат |
|------|-----------|--------|
| **version_counter.txt** | Хранит MAJOR и MINOR версию | Две строки: первая — MAJOR (0-9), вторая — MINOR (0-999) |
| **build_counter.txt** | Хранит номер сборки BUILD | Одна строка: число от 0 до 9999 |

**version_counter.txt** редактируется вручную. При изменении содержимого git-коммита (появлении новых файлов или изменении существующих) скрипт `2_version_builder.py` автоматически увеличивает MINOR на 1.

**build_counter.txt** увеличивается автоматически при каждом запуске сборки. Если файл отсутствует — создаётся со значением 0.

### Генерация version.h (2_version_builder.py)

Скрипт `python/2_version_builder.py` запускается **до** компиляции (pre-script) и генерирует файл `src/version.h`, который содержит макрос `FIRMWARE_VERSION` с полной строкой версии.

**Алгоритм работы:**

1. Читает `version_counter.txt` — получает MAJOR и MINOR
2. Читает `build_counter.txt` — получает BUILD
3. Получает текущую дату/время в формате `ГГГГММДД_ЧЧММ`
4. Получает информацию о git-репозитории:
   - Имя ветки
   - Хеш текущего коммита (первые 7 символов)
   - Флаг "грязного" репозитория (есть несохранённые изменения)
   - Имя тега, если есть
5. Сравнивает хеш текущего коммита с сохранённым в `.last_commit_hash`
6. Если коммит изменился — увеличивает MINOR на 1 и обновляет `version_counter.txt`
7. Увеличивает BUILD на 1 и сохраняет в `build_counter.txt`
8. Генерирует `src/version.h`:

```c
#ifndef VERSION_H
#define VERSION_H

#define FIRMWARE_VERSION "0.015.20260403_1610.0595"
#define FIRMWARE_VERSION_MAJOR 0
#define FIRMWARE_VERSION_MINOR 15
#define FIRMWARE_VERSION_DATE "20260403_1610"
#define FIRMWARE_VERSION_BUILD 595

#define FIRMWARE_GIT_BRANCH "master"
#define FIRMWARE_GIT_COMMIT "a1b2c3d"
#define FIRMWARE_GIT_DIRTY false
#define FIRMWARE_GIT_TAG ""

#endif // VERSION_H
```

**Защита от двойного запуска:** скрипт проверяет, не был ли он уже запущен в текущей сессии (через переменную окружения `VERSION_BUILDER_RUN`). Это предотвращает повторное увеличение BUILD при перезапуске сборки PlatformIO.

### Генерация модульных версий (3_module_version_gen.py)

Скрипт `python/3_module_version_gen.py` запускается **до** компиляции (pre-script) и генерирует файлы `*_version.h` для каждого модуля (как core, так и module).

**Алгоритм работы:**

1. Сканирует директорию `src/` на наличие папок `core_*` и `module_*`
2. Для каждой найденной папки:
   - Вычисляет git-хеш содержимого папки (хеш от конкатенации хешей всех файлов в папке)
   - Сравнивает с сохранённым хешем в файле `.module_hashes`
   - Если хеш изменился — увеличивает версию модуля на 1
   - Получает дату последнего коммита для файлов модуля
3. Сохраняет актуальные версии в файл `.module_versions`
4. Генерирует `*_version.h` для каждого модуля, например `src/core_wifi/core_wifi_version.h`:

```c
#ifndef CORE_WIFI_VERSION_H
#define CORE_WIFI_VERSION_H

#define CORE_WIFI_VERSION "1"
#define CORE_WIFI_VERSION_DATE "20260403"

#endif // CORE_WIFI_VERSION_H
```

**Файлы состояния:**
- `.module_versions` — хранит текущие версии всех модулей (числовые значения)
- `.module_hashes` — хранит git-хеши содержимого каждого модуля для отслеживания изменений

### Именование файлов прошивки и ФС

После успешной сборки бинарные файлы копируются в директорию `proj_fwbins/` с версией в имени:

**Файл прошивки:**
```
{ENV}-FIRMWARE-{VERSION}.bin
```
Пример: `esp32-swd-FIRMWARE-0.015.20260403_1610.0595.bin`

**Файл файловой системы:**
```
{ENV}-FILESYS-{VERSION}.bin
```
Пример: `esp32-swd-FILESYS-0.015.20260403_1610.0595.bin`

Где:
- `{ENV}` — имя окружения (таргета) из `platformio.ini` (например, `esp32-swd`, `esp8266-gpio`)
- `{VERSION}` — полная строка версии из `FIRMWARE_VERSION` макроса

Копирование выполняется скриптами:
- `python/6_copy_fw.py` — копирует `firmware.bin` → `proj_fwbins/{ENV}-FIRMWARE-{VERSION}.bin`
- `python/7_copy_fs.py` — копирует `spiffs.bin` (или `littlefs.bin`) → `proj_fwbins/{ENV}-FILESYS-{VERSION}.bin`

### Файл _version_fs.json

При сборке образа ФС скрипт `python/4_fs_builder.py` генерирует файл `_version_fs.json`, который помещается в корень ФС. Этот файл содержит полную информацию о версии прошивки и используется для проверки совместимости при OTA-обновлениях.

**Структура `_version_fs.json`:**

```json
{
  "fw_version": "0.015.20260403_1610.0595",
  "fw_version_major": 0,
  "fw_version_minor": 15,
  "fw_version_date": "20260403_1610",
  "fw_version_build": 595,
  "fw_git_branch": "master",
  "fw_git_commit": "a1b2c3d",
  "fw_git_dirty": false,
  "fw_git_tag": "",
  "modules": {
    "core_wifi": {"version": "1", "date": "20260403"},
    "core_ntp": {"version": "1", "date": "20260403"},
    "core_ota": {"version": "1", "date": "20260403"},
    "core_json": {"version": "1", "date": "20260403"},
    "core_led": {"version": "1", "date": "20260403"},
    "core_terminal": {"version": "1", "date": "20260403"},
    "module_program/submodule_swd": {"version": "1", "date": "20260403"},
    "module_udp": {"version": "1", "date": "20260403"},
    "module_editor": {"version": "0", "date": "20260403"}
  },
  "fs_size": 1048576,
  "fs_used": 524288,
  "fs_free": 524288,
  "file_count": 42,
  "build_date": "2026-04-03 16:10:00"
}
```

---

## Python-скрипты сборки

Все скрипты находятся в директории `python/` и подключаются к процессу сборки PlatformIO через параметр `extra_scripts` в `platformio.ini`. Скрипты разделены на **pre-scripts** (выполняются до компиляции) и **post-scripts** (выполняются после компиляции). Число в имени файла (`0_`, `1_`, …) — порядок выполнения. Утилиты `module_registry_gen.py`, `gen_page_head.py`, `gen_resources_catalog.py`, `build_all.py` запускаются другими скриптами или вручную, поэтому номера не имеют.

### 0_esp32_common.py

**Назначение:** Единые флаги размера и единая таблица разделов для всех ESP32-сборок.

**Тип:** Pre-script (только для `espressif32`)

**Алгоритм:**

1. Для `PIOPLATFORM=espressif32` добавляет `-fno-exceptions`, `-fno-unwind-tables`,
   `-fno-asynchronous-unwind-tables`.
2. Удаляет framework-флаг `-fexceptions` через `BUILD_UNFLAGS` (иначе framework снова
   включит исключения).
3. Принудительно ставит `board_build.partitions = partitions_esp32.csv`, перекрывая
   env-настройки (включая macro/nonmacro и `esp32-c3-devkitm-1`).

ESP8266 скрипт не затрагивает.

### 1_registry_pre_build.py

**Назначение:** Перегенерация списка модулей `src/modules_registry.cpp/.h` под текущий env.

**Тип:** Pre-script

**Алгоритм:**
1. Определяет имя текущего окружения (env) из PlatformIO
2. Запускает `python/module_registry_gen.py --env <env>` (см. [Inclusion mechanism](#inclusion-mechanism))
3. При ошибке генератора — прерывает сборку

### 2_version_builder.py

**Назначение:** Генерация файла `src/version.h` с версией прошивки и информацией о git-репозитории.

**Тип:** Pre-script

**Подробный алгоритм:**

1. **Чтение счётчиков версий:**
   - Открывает `version_counter.txt`, читает первую строку как MAJOR (0-9), вторую как MINOR (0-999)
   - Открывает `build_counter.txt`, читает число BUILD (0-9999)
   - Если файлы отсутствуют — создаёт их со значениями по умолчанию (MAJOR=0, MINOR=0, BUILD=0)

2. **Получение даты сборки:**
   - Использует `datetime.now().strftime(DATE_FORMAT)`, где `DATE_FORMAT = "%Y%m%d_%H%M"`
   - Результат: строка вида `20260403_1610`

3. **Получение git-информации:**
   - Выполняет `git rev-parse --abbrev-ref HEAD` — имя ветки
   - Выполняет `git rev-parse --short HEAD` — короткий хеш коммита (7 символов)
   - Выполняет `git status --porcelain` — проверка на "грязный" репозиторий
   - Выполняет `git describe --tags --exact-match HEAD` — имя тега (если есть)

4. **Автоувеличение MINOR:**
   - Читает файл `.last_commit_hash`
   - Сравнивает с текущим хешем коммита
   - Если хеши отличаются — увеличивает MINOR на 1 и обновляет `version_counter.txt`
   - Сохраняет текущий хеш в `.last_commit_hash`

5. **Автоувеличение BUILD:**
   - Увеличивает BUILD на 1
   - Сохраняет новое значение в `build_counter.txt`
   - Если BUILD превышает 9999 — сбрасывает на 0

6. **Генерация version.h:**
   - Формирует строку версии: `f"{MAJOR}.{MINOR:03d}.{DATE}.{BUILD:04d}"`
   - Записывает файл `src/version.h` с макросами препроцессора

7. **Защита от двойного запуска:**
   - Устанавливает переменную окружения `VERSION_BUILDER_RUN=true`
   - При повторном запуске проверяет эту переменную и пропускает увеличение счётчиков

**Параметры (константы в начале скрипта):**
- `MAJOR_DIGITS = 1` — количество цифр MAJOR
- `MINOR_DIGITS = 3` — количество цифр MINOR
- `BUILD_DIGITS = 4` — количество цифр BUILD
- `DATE_FORMAT = "%Y%m%d_%H%M"` — формат даты

### 3_module_version_gen.py

**Назначение:** Генерация файлов `*_version.h` для каждого модуля (core_* и module_*).

**Тип:** Pre-script

**Подробный алгоритм:**

1. **Сканирование модулей:**
   - Обходит директорию `src/`
   - Находит все папки, начинающиеся с `core_` или `module_`
   - Для каждой папки проверяет наличие исходных файлов (`.cpp`, `.h`)

2. **Вычисление хеша модуля:**
   - Для каждого файла в папке модуля вычисляет git-хеш: `git hash-object <file>`
   - Конкатенирует все хеши через пробел
   - Вычисляет MD5 от полученной строки — это хеш содержимого модуля

3. **Сравнение с сохранёнными хешами:**
   - Читает файл `.module_hashes` (если существует)
   - Сравнивает текущий хеш с сохранённым
   - Если хеш изменился — увеличивает версию модуля на 1

4. **Получение даты модуля:**
   - Выполняет `git log -1 --format=%cd --date=format:%Y%m%d <папка_модуля>`
   - Получает дату последнего коммита, затрагивающего файлы модуля

5. **Сохранение состояния:**
   - Записывает актуальные версии в `.module_versions`
   - Записывает актуальные хеши в `.module_hashes`

6. **Генерация `*_version.h`:**
   - Для каждого модуля создаёт файл вида `src/<module_name>/<module_name>_version.h`
   - Пример: `src/core_wifi/core_wifi_version.h`

### 4_fs_builder.py

**Назначение:** Подготовка и сборка образа файловой системы (ФС).

**Тип:** Pre-script

**Подробный алгоритм:**

1. **Определение окружения:**
   - Получает имя текущего окружения (env) из PlatformIO
   - Определяет тип ФС (SPIFFS или LittleFS) из конфигурации

2. **Чтение версии:**
   - Пытается прочитать версию из `version_counter.txt` + `build_counter.txt`
   - Если не удалось — читает `FIRMWARE_VERSION` из сгенерированного `src/version.h`
   - Формирует полную строку версии

3. **Подготовка директории ФС:**
   - Создаёт директорию `web_debug/web_<env_name>/` (или `web_debug/` для debug-сборок)
   - Копирует все файлы из `data/` в подготовленную директорию
   - Копирует файлы из `web/` папок подключённых модулей (если есть)

4. **Генерация `_version_fs.json`:**
   - Собирает информацию о версии, git, модулях
   - Подсчитывает статистику по файлам (количество, размеры)
   - Записывает JSON-файл в подготовленную директорию

5. **Каталог ресурсов для `module_macros` (шаг 7b в `4_fs_builder.py`):**
   - Если в сборке есть `module_macros`, вызывает `gen_resources_catalog.py`
   - Парсит регистрации `setNamespace`/`regState`/`regStateAs`/`regEnum`/`regFunc`/`regEvent` компонентов сборки
   - Кладёт результат в образ ФС как `/macros/resources.json` (дерево Resources страницы макросов)

6. **Генерация `page_head.html`:**
   - Вызывает `gen_page_head.py` для генерации динамического заголовка страниц
   - Заменяет маркер `<!-- MODULES_RIGHT_COLUMN -->` на ссылки модулей

7. **Перенаправление PROJECT_DATA_DIR:**
   - Устанавливает переменную окружения `PLATFORMIO_FS_DATA_DIR` на подготовленную директорию
   - Это заставляет PlatformIO собирать образ ФС из нестандартной директории

8. **Запуск сборки ФС:**
   - Вызывает PlatformIO для сборки образа ФС: `pio run --target buildfs --environment <env>`
   - Реализована логика повторных попыток при сбоях (retry)

9. **Создание симлинка web_current:**
   - Создаёт символическую ссылку `web_current`, указывающую на последнюю собранную директорию

### gen_page_head.py

**Назначение:** Динамическая генерация HTML-заголовка страниц (`page_head.html`) на основе подключённых модулей.

**Тип:** Вызывается из `4_fs_builder.py`

**Подробный алгоритм:**

1. **Сканирование модулей на наличие меню:**
   - Для каждого модуля (core_* и module_*) проверяет наличие файла `web/_menu.html`
   - Если файл найден — читает его содержимое как пункт меню

2. **Автоматическая генерация ссылок:**
   - Если `_menu.html` не найден, сканирует `.html` файлы в `web/` папке модуля
   - Извлекает заголовки из HTML-файлов (по тегу `<title>` или первому заголовку)
   - Генерирует ссылки вида: `<a href="page.html">Название страницы</a>`

3. **Сборка итогового HTML:**
   - Читает шаблон `data/page_head.html`
   - Находит маркер `<!-- MODULES_RIGHT_COLUMN -->`
   - Вставляет сгенерированные ссылки модулей вместо маркера
   - Записывает результат в подготовленную директорию ФС

### gen_resources_catalog.py

**Назначение:** Статический каталог ресурсов ресурсной шины (`core_state`) для страницы макросов: `/macros/resources.json`.

**Тип:** Вызывается из `4_fs_builder.py` (шаг 7b, только при наличии `module_macros`); может запускаться вручную.

**Подробный алгоритм:**

1. **Сбор компонентов:** все `src/core_*` + компоненты из `src_filter` выбранного env (+ переданный список `included_modules`).
2. **Парсинг регистраций:** находит в `.cpp` вызовы `setNamespace`, `regState`, `regStateAs`, `regEnum`, `regFunc`, `regEvent`; namespace — из `[registry]` в `<module>.ini` (или имени каталога) с переопределением через `setNamespace(...)`.
3. **Значения ENUM:** ищет массивы строк по имени переменной во всех `.cpp` компонента.
4. **Слияние:** объединяет состояние/функцию/событие с одним `full`-именем в одну запись (`ns`, `name`, `full`, `kind`, `desc`, `rw`, `e`, `f`, `a`, `enum`), сортирует по namespace и имени.
5. **Запись:** `{"features":{"editor":0|1},"resources":[…]}` → `<каталог ФС>/macros/resources.json`.

**Ограничения:** регистрации с вычисляемыми именами не попадают; `regFuncAsync` не парсится (асинхронные функции в каталог не попадают, флаг `a` всегда `false`); при ручном запуске без `--src-filter` сканируются только `core_*`.

### 5_set_fs_data_dir.py

**Назначение:** Перенаправление директории данных для сборки ФС.

**Тип:** Pre-script

**Алгоритм:**
- Читает переменную окружения `PLATFORMIO_FS_DATA_DIR`, установленную `4_fs_builder.py`
- Устанавливает `PROJECT_DATA_DIR` в PlatformIO на значение этой переменной
- Это заставляет PlatformIO использовать подготовленную директорию (с `_version_fs.json` и сгенерированным `page_head.html`) вместо стандартной `data/`

### 6_copy_fw.py

**Назначение:** Копирование бинарного файла прошивки в директорию `proj_fwbins/` с версией в имени.

**Тип:** Post-script

**Алгоритм:**
1. Получает имя окружения (env) из PlatformIO
2. Читает `FIRMWARE_VERSION` из сгенерированного `src/version.h`
3. Формирует имя файла: `{ENV}-FIRMWARE-{VERSION}.bin`
4. Копирует `.pio/build/<env>/firmware.bin` → `proj_fwbins/{ENV}-FIRMWARE-{VERSION}.bin`
5. Если директория `proj_fwbins/` не существует — создаёт её

### 7_copy_fs.py

**Назначение:** Копирование бинарного файла файловой системы в директорию `proj_fwbins/` с версией в имени.

**Тип:** Post-script

**Алгоритм:**
1. Получает имя окружения (env) из PlatformIO
2. Читает `FIRMWARE_VERSION` из сгенерированного `src/version.h`
3. Определяет тип ФС (SPIFFS или LittleFS) из конфигурации
4. Формирует имя файла: `{ENV}-FILESYS-{VERSION}.bin`
5. Копирует `.pio/build/<env>/spiffs.bin` (или `littlefs.bin`) → `proj_fwbins/{ENV}-FILESYS-{VERSION}.bin`
6. Если директория `proj_fwbins/` не существует — создаёт её

### Порядок выполнения скриптов

При сборке проекта PlatformIO выполняет скрипты в следующем порядке:

**Pre-scripts (до компиляции):**

```
0. 0_esp32_common.py       → флаги размера и единая таблица разделов для всех ESP32
1. 1_registry_pre_build.py → генерирует modules_registry.cpp/.h под текущий env
2. 2_version_builder.py    → генерирует src/version.h (MAJOR.MINOR.DATE.BUILD)
3. 3_module_version_gen.py → генерирует *_version.h для каждого модуля
4. 4_fs_builder.py         → подготавливает директорию ФС, генерирует _version_fs.json и page_head.html
5. 5_set_fs_data_dir.py    → перенаправляет PROJECT_DATA_DIR на подготовленную директорию
```

**Компиляция:** PlatformIO компилирует исходный код в `firmware.bin`

**Post-scripts (после компиляции):**

```
6. 6_copy_fw.py → копирует firmware.bin → proj_fwbins/{ENV}-FIRMWARE-{VERSION}.bin
7. 7_copy_fs.py → копирует spiffs.bin → proj_fwbins/{ENV}-FILESYS-{VERSION}.bin
```

**При сборке образа ФС (Build Filesystem Image):**

```
1. 4_fs_builder.py        → подготавливает директорию, генерирует _version_fs.json и page_head.html
2. 5_set_fs_data_dir.py   → перенаправляет PROJECT_DATA_DIR
3. PlatformIO buildfs     → собирает образ ФС из подготовленной директории
```

---

## Файлы настроек (конфигурации)

Дефолтные конфиги ядра лежат в каталогах `src/core_*/web/` и копируются в образ ФС сборщиком (`4_fs_builder.py`). В ФС ESP8266/ESP32 они расположены в корневой директории.

| Файл | Назначение |
|------|-----------|
| **config_sys.json** | Основные настройки устройства (имя устройства, серийный номер, время сканирования Wi-Fi, время жизни AP) |
| **config_ntp.json** | Настройки NTP клиента (адреса серверов, период опроса) |
| **config_time.json** | Виртуальное время `core_sys`: часовой пояс, летнее время, период обратной синхронизации RTC, приоритеты/включение источников |
| **config_wifi0.json** | Настройки для первой точки доступа Wi-Fi |
| **config_wifi1.json** | Настройки для второй точки доступа Wi-Fi |
| **config_wifi2.json** | Настройки для третьей точки доступа Wi-Fi |
| **config_wifi3.json** | Настройки для четвёртой точки доступа Wi-Fi |
| **secret.json** | Логин и пароль для веб-авторизации (только ESP8266). На ESP32 авторизация хранится в защищённом хранилище (`IDS2`) и задаётся через `/system.html`. Пароль также используется для ESP в режиме ТД при включённой авторизации. Не отображается в браузере ФС |

Конфиги **опциональных** модулей и устройств вынесены в `AGENTS.md` соответствующих компонентов (см. `INVENTORY.md`):

| Файл | Владелец | Документация |
|------|----------|--------------|
| **config_udp.json** | module_udp | `src/module_udp/AGENTS.md` |
| **config_otaclient.json** | module_otaclient | `src/module_otaclient/AGENTS.md` |
| **config_prog.json**, **prog_filelist.json** | module_program | `src/module_program/AGENTS.md` |
| **avrisp_cfg.json** | module_program (submodule_isp) | `src/module_program/AGENTS.md` |
| **swd_cfg.json** | module_program (submodule_swd) | `src/module_program/AGENTS.md` |
| **rpico_cfg.json** | module_program (submodule_rpico) | `src/module_program/AGENTS.md` |
| **config_ds3231.json** | module_ds3231 | `src/module_ds3231/AGENTS.md` |
| **config_lcd-i2c.json** | module_lcd-i2c | `src/module_lcd-i2c/AGENTS.md` |
| **config_macros.json** | module_macros | `src/module_macros/AGENTS.md` |
| **config_rgb.json** | module_rgb | `src/module_rgb/AGENTS.md` |
| **config_template.json** | module_template | `src/module_template/AGENTS.md` |
| **config_clock-mech.json** | device_clock-mech | `src/device_clock-mech/AGENTS.md` |
| **config_ring-mech.json** | device_mech-ring | `src/device_mech-ring/AGENTS.md` |
| **config_e7rgb.json** | device_electronica7_rgb | `src/device_electronica7_rgb/AGENTS.md` |

---

## Компиляция и отладка

Для компиляции проекта требуется нажать на кнопку плагина PlatformIO ("инопланетянин" слева) и выбрать опцию **build**, предварительно выбрав нужный таргет (env).

Для отладки доступен **Monitor** и встроенный в VSCode терминал. Настройки монитора прописываются в файле `platformio.ini`.

---

## Загрузка прошивки (UART/OTA)

### UART

Панель плагина PlatformIO:
- **Upload** — прошивка ESP через USB/UART;
- **Upload and Monitor** — прошивка + запуск монитора после окончания.

### OTA

Если ESP работает в режиме **ТОЧКИ ДОСТУПА**, подключитесь к ней и через браузер зайдите на `http://192.168.4.1/update.html`.

Если ESP работает в режиме **КЛИЕНТА** Wi-Fi, веб-страницы доступны по адресам:
- `http://<имя>_<серийник>.local/update.html` (например, `http://esp8266_a001.local/update.html`);
- или по IP-адресу, выданному точкой доступа.

---

## Загрузка образа файловой системы

Панель плагина PlatformIO:
- **Build Filesystem Image** — сборка образа ФС на основе директории `data`;
- **Upload Filesystem Image** — загрузка файла образа ФС по UART.

> [!WARNING]
> **ВНИМАНИЕ! После любой манипуляции с UART микроконтроллера происходит перезапуск!**

---

## Первое включение

Если не были прописаны настройки ТД Wi-Fi в .json файлы, то через минуту после включения ESP сама перейдёт в режим ТД. В списке Wi-Fi сетей появится ТД с именем по умолчанию (например, `ESP8266_A001`) и **без пароля**. Подключившись к этой ТД, можно зайти на главную страницу по адресу `http://192.168.4.1/`.

> [!WARNING]
> По умолчанию устройство поднимает **открытую точку доступа без пароля**, а HTTP-авторизация выключена. Пароль для ТД берётся из HTTP-пароля только при включённой авторизации. Сразу после первого входа включите авторизацию на странице `/system.html` (на ESP32 логин/пароль хранятся в защищённом хранилище; на ESP8266 также можно заранее задать `secret.json`). Не оставляйте устройство с открытой ТД в недоверенной сети.

---

## Резервирование точек доступа

ESP при включении сканирует эфир в течение заданного времени (настраивается в `config_sys.json`). Если в эфире присутствует одна из прописанных ТД, происходит подключение к ней. Можно настроить до четырёх ТД с индивидуальными настройками DHCP/статический IP.

---

## Веб-авторизация

Для предотвращения несанкционированного доступа предусмотрена авторизация по логину и паролю. Пароль запрашивается при первом обращении к любой странице ESP. Этот же пароль служит для доступа к ESP в режиме ТД.

---

## Список веб-страниц

Сверху каждой страницы есть ссылки на другие страницы с функционалом.

1. **Main** (`/index.html`) — единая информация об устройстве (Device, Firmware, Wi-Fi, NTP; таблицы `global_table_style`);
2. **Device configuration** (`/system.html`) — имя устройства, серийный номер, настройки Wi-Fi сканирования и времени жизни AP, а также **Time Sources** — часовой пояс/DST, приоритеты и включение источников времени, текущее время и активный источник (`core_sys`);
3. **NTP Settings** (`/ntp.html`) — настройка NTP серверов и периода опроса;
4. **ESP8266/ESP32 Network Configuration** (`/wifi.html`) — редактирование настроек ТД;
5. **ESP8266/ESP32 Network Information** — отображение информации о текущем сетевом подключении;
6. **ESP8266/ESP32 System Setting** (`/system.html`) — кнопка "Restart", редактирование логина и пароля;
7. **ESP8266/ESP32 FS Browser** (`/edit.html`) — браузер ФС и редактор файлов (предоставляется опциональным модулем `module_editor`);
8. **ESP8266/ESP32 FOTA** (`/update.html`) — самообновление прошивки ESP;
9. **Modules** (`/state.html`) — список модулей (namespace) и переключение режимов off/auto/macro; страница входит в опциональный `module_macros`.
10. **Macros** (`/macros.html`) — Lua-сценарии (файлы, start/stop, справка `macros_help.html`, `cron.html`); предоставляется опциональным `module_macros` (ESP32).
11. **Resources** (`/state/*`) — ресурсная шина ядра `core_state`: `/state/catalog` (каталог ресурсов), `/state/info`, `/state/set`, `/state/call`.

> **При наличии других модулей в сборке список динамически дополняется пунктами меню из `web/_menu.html` модулей (см. `gen_page_head.py` в `BUILD.md`). Полный перечень страниц модуля — в `AGENTS.md` этого модуля.**

### Ресурсная шина и задачи (`core_state`, `core_task`)

`core_state` — реестр ресурсов (`namespace.field`, типы BOOL/I32/F32/STR/TIME/ENUM): модули публикуют состояния (pull), события (push), sync/async-функции и режимы (`off/auto/macro`); межмодульное взаимодействие идёт только через шину (прямые `#include` соседних `module_*` запрещены). Каталог отдаётся по `/state/catalog`, управление — `/state/set`/`/state/call`. `core_task` — именованные периодические/отложенные задачи поверх EERTOS (`every`/`after`/`cancel`), второго планировщика нет. Потребитель шины — `module_macros`: один Lua-интерпретатор, namespace-таблицы ресурсов (`time.hour`, `e7.brightness`), планировщик `every`/`after`/`on`; страницы `macros.html` и `state.html`.

---

## Подключаемые модули: документация

Модульные разделы (руководства по программаторам ISP/SWD, UDP, OTA-клиент, GPIO и др.)
вынесены в `AGENTS.md` соответствующих **опциональных** модулей, чтобы документация жила в том
же репозитории, что и код:

- Программатор AVR-ISP (вкл. руководство пользователя) — `src/module_program/AGENTS.md`;
- Программатор SWD (STM32) (вкл. руководство пользователя) — `src/module_program/AGENTS.md`;
- UDP-модуль — `src/module_udp/AGENTS.md`;
- OTA-клиент — `src/module_otaclient/AGENTS.md`;
- GPIO-модуль — `src/module_gpio/AGENTS.md`.

Общий перечень модулей и устройств со ссылками — в разделах выше и в `INVENTORY.md`.

---

## Лицензия и условия пользования

Проект распространяется под лицензией [MIT](LICENSE) в виде **«как есть» (as-is)**. Копируя, форкая или изменяя любые части проекта (исходный код, скрипты, документацию, схемы), вы соглашаетесь с тем, что автор проекта **не несёт ответственности** за возможный ущерб, выход оборудования из строя или иные последствия использования.

Если проект, его архитектура или код оказались полезны в ваших разработках — пожалуйста, укажите ссылку на репозиторий и имя автора в описании вашего проекта.

Если вы нашли проблему, уточните её формулировку и создайте issue или pull request на GitHub.

- Telegram-блог автора: https://t.me/Skermajenie

**Автор:** Фарсиев Ш. А. (псевдоним — Самуил Германович Арканум, [Arcanum753](https://github.com/Arcanum753))

---
