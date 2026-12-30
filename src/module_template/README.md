# module_template

Эталонный шаблон нового опционального модуля для [EspModular-Core](https://github.com/Arcanum753/EspModular-Core) (входит в ядро, не отдельный репозиторий).
/ Reference template for creating a new optional EspModular-Core module (part of the core repository, not a separate repo).

## Features

- Demonstrates the mandatory module structure: `<module>.h`, `<module>.cpp`, `<module>_types.h`, `<module>_engine.cpp`, `<module>_terminal.cpp`, `web/`, and `.ini` with `[registry]`.
- Implements the layered code layout and the standard function order (includes, globals, `setFs`, `begin`, `web_Init`, handlers, config, versions, logic).
- Demo logic: two GPIO output states, configurable blink interval, demo text and array, AJAX page using shared `GetJson.js`/`GetMarkup.js`.
- Demonstrates apply/save separation: `templ` changes are RAM-only; only `templ save` or web Save writes `/config_template.json`.
- Shows the terminal command contract (`templ` with subcommands and arguments) and version/registry integration.
- Platforms: ESP8266 and ESP32.
- Environment examples: `esp32-template`, `esp8266-template`.

## Resources (`core_state`)

Does not publish `core_state` resources.

## Configuration

`/config_template.json`:

| Field | Description |
|---|---|
| `gpio1State`, `gpio2State` | Demo GPIO output states |
| `blinkInterval` | Blink period, ms (`0` = off) |
| `demoSampleText` | Demo text value |
| `demoArray` | Demo array of strings |

## Web & Terminal

Web pages: `template.html`, `template2.html` (`web/_menu.html`) — `template.html` uses shared AJAX helpers; `template2.html` is a minimal reference page.

HTTP endpoints:

- `POST /template/save` — apply and save configuration;
- `POST /template/save_demo` — demo save endpoint;
- `GET /template/info` — CVT status/config;
- `GET /template/time` — periodic time polling demo;
- `GET /template/ver` — module version.

Terminal command `templ` (`templ help`):

| Subcommand | Description |
|---|---|
| `templ show` | GPIO1/GPIO2, blink interval, text, config saved/modified flag |
| `templ gpio <1\|2> on\|off\|toggle` | Set demo GPIO output |
| `templ blink <0..60000>` | Blink period, ms (`0` = off) |
| `templ text [<text>]` | Set/show demo text (`""` clears) |
| `templ save` | Save `/config_template.json` |
| `templ help` | Help |

## Installation

`module_template` is built into the core repository and is not cloned separately. To create a new module:

1. Copy `src/module_template` to `src/module_<name>` and rename files/classes/identifiers; for an external module, make it a separate repository cloned into `src/module_<name>`.
2. Add `+<module_<name>/>` to the target env `src_filter`.
3. Add `src/module_<name>/module_<name>.ini` to `extra_configs` in `platformio.ini`.
4. Build the env; the module is registered via `[registry]`.

```bash
pio run -e esp32-template
pio run -e esp8266-template
```

See [`AGENTS.md`](AGENTS.md) for the complete template checklist and conventions.
