#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Генератор modules_registry.cpp/.h для EspModular-Core.

Ручной запуск под выбранный env:
    python python/module_registry_gen.py --env esp32_clock-mech

Если аргумент --env не задан, скрипт сам определяет "текущий" env:
  1. Переменная окружения PLATFORMIO_ENV (устанавливается PlatformIO IDE).
  2. .vscode/launch.json -> projectEnvName (env, выбранный в PlatformIO IDE).
  3. Иначе — первый env из списка [env:...] в конфигах.

Скрипт:
  1. Читает platformio.ini и все extra_configs.
  2. Для выбранного env собирает полный src_filter (с учётом интерполяции ${...}).
  3. По +<префикс>name/> определяет включённые модули (module_*, submodule_*, device_*).
  4. Читает секцию [registry] из каждого <имя>.ini (в т.ч. поле deps для порядка).
  5. Упорядочивает компоненты с учётом [registry] deps (зависимость раньше
     зависящего; отсутствующие в env зависимости игнорируются).
  6. Формирует src/modules_registry.cpp и src/modules_registry.h.

ВАЖНО: результат привязан к ОДНОМУ выбранному env (файл без #if defined).
Перед сборкой другого env перезапустите скрипт с новым --env.
"""

import argparse
import configparser
import glob
import json
import os
import re
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

PLATFORMIO_INI = "platformio.ini"
SRC_FOLDER = "src"
REGISTRY_SECTION = "registry"

MODULE_PREFIX = "module_"
SUBMODULE_PREFIX = "submodule_"
DEVICE_PREFIX = "device_"
CORE_PREFIX = "core_"


def log_info(msg: str):
    print(f"[registry_gen] {msg}")


def log_warning(msg: str):
    print(f"[registry_gen] WARNING: {msg}")


def log_error(msg: str):
    print(f"[registry_gen] ERROR: {msg}")


# ============================================================
# Парсинг ini с интерполяцией ${...}
# ============================================================

def load_ini_files(project_dir: Path) -> "configparser.ConfigParser":
    fp = configparser.ConfigParser(interpolation=None, delimiters=("=",))
    fp.optionxform = str
    fp.allow_no_value = True

    main_ini = project_dir / PLATFORMIO_INI
    if not main_ini.exists():
        log_error(f"{PLATFORMIO_INI} not found in {project_dir}")
        sys.exit(1)

    to_read = [main_ini]

    # Извлекаем extra_configs
    probe = configparser.ConfigParser(interpolation=None, delimiters=("=",))
    probe.optionxform = str
    probe.read(main_ini, encoding="utf-8")
    if probe.has_option("platformio", "extra_configs"):
        for line in probe.get("platformio", "extra_configs").splitlines():
            line = line.strip()
            if line and not line.startswith(";"):
                p = Path(line)
                if not p.is_absolute():
                    p = project_dir / p
                # Поддержка glob-масок в extra_configs (напр. src/*/*.ini, src/*/*/*.ini).
                if any(ch in line for ch in "*?["):
                    for match in sorted(glob.glob(str(p))):
                        m = Path(match).resolve()
                        if m.exists() and m not in to_read:
                            to_read.append(m)
                else:
                    p = p.resolve()
                    if p.exists() and p not in to_read:
                        to_read.append(p)

    for f in to_read:
        try:
            fp.read(f, encoding="utf-8")
        except Exception as e:
            log_error(f"Failed to read {f}: {e}")
            sys.exit(1)
    return fp


def resolve_option(cp: "configparser.ConfigParser", section: str, option: str,
                   stack: Optional[List[str]] = None) -> str:
    """Рекурсивно подставляет ${...} (вкл. ${env:xxx.key}). stack — защита от циклов."""
    if stack is None:
        stack = []
    key_marker = f"{section}.{option}"
    if key_marker in stack:
        log_error(f"Circular interpolation: {' -> '.join(stack + [key_marker])}")
        return ""
    stack = stack + [key_marker]

    if not cp.has_section(section) or not cp.has_option(section, option):
        return ""
    raw = cp.get(section, option)
    if raw is None:
        return ""

    def repl(match: "re.Match") -> str:
        ref = match.group(1)
        if "." not in ref:
            return match.group(0)
        name, opt = ref.split(".", 1)
        # ${env:xxx.opt} -> секция [env:xxx]; ${sec.opt} -> секция [sec]
        return resolve_option(cp, name, opt, stack)

    return re.sub(r"\$\{([^}]+)\}", repl, raw)


def resolve_src_filter(cp: "configparser.ConfigParser", env_name: str) -> str:
    section = f"env:{env_name}"
    if cp.has_option(section, "src_filter"):
        return (resolve_option(cp, section, "src_filter") or "").strip()
    if cp.has_option(section, "extends"):
        ext = (resolve_option(cp, section, "extends") or "").strip()
        if ext.startswith("env:"):
            ext = ext[4:]
        if ext and ext != env_name:
            return resolve_src_filter(cp, ext)
    return ""


def get_all_env_names(cp: "configparser.ConfigParser") -> List[str]:
    envs = []
    for sec in cp.sections():
        if sec.startswith("env:") and sec != "env":
            envs.append(sec[len("env:"):])
    return envs


def parse_src_filter(src_filter: str) -> List[Tuple[str, str]]:
    """Возвращает список (имя_компонента, rel_путь_папки_от src).

    Компонент — папка с префиксом module_/submodule_/device_. Путь может быть
    вложенным (например +<module_program/submodule_swd/>): последний сегмент
    токена — имя компонента, предыдущие — контейнерный путь внутри src/.
    """
    components = set()
    for token in re.findall(r"\+<([^>]+)>", src_filter or ""):
        parts = [s for s in token.split("/") if s]
        if not parts:
            continue
        name = parts[-1]
        prefix_ok = (name.startswith(MODULE_PREFIX)
                     or name.startswith(SUBMODULE_PREFIX)
                     or name.startswith(DEVICE_PREFIX))
        if not prefix_ok:
            continue
        rel_dir = "/".join(parts)   # напр. "module_udp" или "module_program/submodule_swd"
        components.add((name, rel_dir))
    return sorted(components)


def parse_deps(raw: str) -> List[str]:
    """Разбирает поле [registry] deps: имена компонентов через запятую/пробел."""
    return [d for d in re.split(r"[,\s]+", raw or "") if d]


def order_included_by_deps(project_dir: Path,
                           included: List[Tuple[str, str]]) -> List[Tuple[str, str]]:
    """Упорядочивает компоненты по [registry] deps для begin()/web/loop.

    Зависимость должна инициализироваться раньше зависящего от неё компонента.
    Отсутствующая в env зависимость игнорируется (мягкая зависимость).
    Среди готовых узлов выбирается первый по алфавиту (детерминированно).
    При цикле — предупреждение и алфавитный fallback для оставшихся узлов.
    """
    if not included:
        return []
    by_name = {name: (name, rel_dir) for name, rel_dir in included}
    names = sorted(by_name.keys())
    deps: Dict[str, List[str]] = {}
    for name in names:
        _, rel_dir = by_name[name]
        reg = read_registry_ini(project_dir, name, rel_dir) or {}
        raw_list = parse_deps(reg.get("deps", ""))
        ordered: List[str] = []
        for dep in raw_list:
            if dep == name or dep in ordered:
                continue
            if dep not in by_name:
                log_info(f"Module {name}: dependency '{dep}' not included — ignored")
                continue
            ordered.append(dep)
        deps[name] = ordered

    remaining = set(names)
    result_names: List[str] = []
    while remaining:
        ready = sorted(n for n in remaining
                       if all(d not in remaining for d in deps[n]))
        if not ready:
            cycle = sorted(remaining)
            log_warning("Dependency cycle among: " + ", ".join(cycle)
                        + " — fallback to alphabetical order")
            result_names.extend(cycle)
            break
        pick = ready[0]
        result_names.append(pick)
        remaining.remove(pick)

    return [by_name[n] for n in result_names]


def read_registry_ini(project_dir: Path, module_name: str,
                      rel_dir: Optional[str] = None) -> Optional[Dict[str, str]]:
    """Читает секцию [registry] из src/<rel_dir>/<module_name>.ini.

    rel_dir — папка компонента от src/ (может быть вложенной, напр.
    "module_program/submodule_swd"); если не задана, используется module_name.
    """
    rel = rel_dir or module_name
    ini = project_dir / SRC_FOLDER / rel / f"{module_name}.ini"
    if not ini.exists():
        return None
    cp = configparser.ConfigParser(interpolation=None, delimiters=("=",))
    cp.optionxform = str
    cp.read(ini, encoding="utf-8")
    if not cp.has_section(REGISTRY_SECTION):
        return None
    d: Dict[str, str] = {}
    for opt in cp.options(REGISTRY_SECTION):
        val = cp.get(REGISTRY_SECTION, opt, raw=True)
        d[opt] = val.strip() if val else ""
    return d


def discover_core_components(project_dir: Path) -> List[str]:
    """Ядровые каталоги core_* с собственным *_version.h (фиксированный набор сборки)."""
    src = project_dir / SRC_FOLDER
    names: List[str] = []
    if not src.exists():
        return names
    for p in sorted(src.glob(f"{CORE_PREFIX}*")):
        if p.is_dir() and (p / f"{p.name}_version.h").exists():
            names.append(p.name)
    return names


def read_version_info(project_dir: Path, rel_dir: str, name: str) -> Optional[Dict[str, str]]:
    """Читает макросы версии компонента из src/<rel_dir>/<name>_version.h."""
    header = project_dir / SRC_FOLDER / rel_dir / f"{name}_version.h"
    if not header.exists():
        return None
    prefix = name.upper().replace("-", "_").replace(".", "_")
    try:
        text = header.read_text(encoding="utf-8")
    except OSError:
        return None

    def macro(suffix: str) -> Optional[str]:
        m = re.search(rf'#define\s+{prefix}_{suffix}\s+"([^"]*)"', text)
        return m.group(1) if m else None

    if macro("VERSION_STR") is None or macro("COMMIT_DATE_STR") is None:
        return None
    return {
        "include": f'"{rel_dir}/{name}_version.h"',
        "version": f"{prefix}_VERSION_STR",
        "date": f"{prefix}_COMMIT_DATE_STR",
        "hash": f"{prefix}_COMMIT_HASH" if macro("COMMIT_HASH") is not None else '"-"',
    }


def kind_of(name: str) -> str:
    if name.startswith(CORE_PREFIX):
        return "core"
    if name.startswith(DEVICE_PREFIX):
        return "device"
    if name.startswith(SUBMODULE_PREFIX):
        return "submodule"
    return "module"


def detect_current_env(project_dir: Path, env_names: List[str]) -> Optional[str]:
    """
    Определяет "текущий" env:
      1. Переменная окружения PLATFORMIO_ENV (PlatformIO IDE).
      2. Последний собранный env в .pio/build/ (по времени модификации) —
         надёжнее, чем launch.json, который не всегда отражает выбор в IDE.
      3. .vscode/launch.json -> projectEnvName.
    Возвращает None, если не удалось определить.
    """
    # 1. Переменная окружения PLATFORMIO_ENV
    from_env = os.environ.get("PLATFORMIO_ENV")
    if from_env:
        if from_env in env_names:
            return from_env
        log_warning(f"PLATFORMIO_ENV '{from_env}' not in env list — ignored")

    # 2. Последний собранный env в .pio/build/ (по mtime каталога)
    build_dir = project_dir / ".pio" / "build"
    if build_dir.exists():
        built = []
        for entry in build_dir.iterdir():
            if entry.is_dir() and entry.name in env_names:
                try:
                    built.append((entry.stat().st_mtime, entry.name))
                except OSError:
                    pass
        if built:
            built.sort(reverse=True)
            return built[0][1]

    # 3. .vscode/launch.json -> projectEnvName
    launch = project_dir / ".vscode" / "launch.json"
    if launch.exists():
        try:
            # Убираем однострочные //-комментарии (launch.json генерируется с ними),
            # затем парсим как JSON.
            lines = []
            for line in launch.read_text(encoding="utf-8").splitlines():
                stripped = line.strip()
                if stripped.startswith("//"):
                    continue
                lines.append(line)
            data = json.loads("\n".join(lines))
            configs = data.get("configurations", [])
            for cfg in configs:
                env_cfg = cfg.get("projectEnvName")
                if env_cfg:
                    if env_cfg in env_names:
                        return env_cfg
                    log_warning(f"launch.json projectEnvName '{env_cfg}' not in env list — ignored")
        except Exception as e:
            log_warning(f"Cannot parse {launch}: {e}")

    return None


# ============================================================
# Генерация файлов
# ============================================================

def h_content() -> str:
    return (
        "#ifndef _MODULES_REGISTRY_h\n"
        "#define _MODULES_REGISTRY_h\n"
        "\n"
        "// Файл генерируется python/module_registry_gen.py под выбранный env.\n"
        "// Не редактировать вручную. При смене env — перезапустить генератор.\n"
        "\n"
        '#include "mod_context.h"\n'
        "\n"
        "void core_begin(ModContext& ctx);\n"
        "void modules_begin(ModContext& ctx);\n"
        "void dev_begin(ModContext& ctx);\n"
        "\n"
        "void core_register_resources();\n"
        "void modules_register_resources();\n"
        "void dev_register_resources();\n"
        "\n"
        "void core_web_Init();\n"
        "void modules_web_Init();\n"
        "void dev_web_Init();\n"
        "\n"
        "void core_loop();\n"
        "void modules_loop();\n"
        "void dev_loop();\n"
        "\n"
        "// Блокирующие сетевые задачи (OTA-клиент/core_ota): вызывается ВНЕ systemLock,\n"
        "// чтобы блокировки сокетов не стопорили веб-задачу AsyncTCP.\n"
        "void core_loop_net();\n"
        "\n"
        "#endif // _MODULES_REGISTRY_h\n"
    )


def cpp_content(env_name: str,
                includes: List[str],
                core_begin: List[str], modules_begin: List[str], dev_begin: List[str],
                core_res: List[str], modules_res: List[str], dev_res: List[str],
                core_web: List[str], modules_web: List[str], dev_web: List[str],
                core_loop: List[str], modules_loop: List[str], dev_loop: List[str],
                core_loop_net: List[str] = None,
                module_entries: List[Dict[str, object]] = None) -> str:
    L: List[str] = []
    L.append('#include "modules_registry.h"')
    L.append('// core_web/FSWebServerLib.h включается первым: предоставляет AsyncWebServerRequest,')
    L.append('// класс AsyncFSWebServer (ESPHTTPServer) и Arduino-типы для всех заголовков модулей.')
    L.append('#include "core_web/FSWebServerLib.h"')
    L.append("")
    L.append("// Файл генерируется python/module_registry_gen.py под выбранный env.")
    L.append(f"// Сгенерировано для env: {env_name}")
    L.append("// Не редактировать вручную. При смене env — перезапустить генератор.")
    L.append("")
    for inc in includes:
        L.append(f"#include {inc}")

    L.append("")
    L.append('#include "components_info.h"')
    version_includes: List[str] = []
    for entry in (module_entries or []):
        inc = entry.get("include")
        if inc and inc not in version_includes:
            version_includes.append(inc)
    for inc in version_includes:
        L.append(f"#include {inc}")
    if includes or version_includes:
        L.append("")

    L.append("// Определение глобального контекста приложения (extern из mod_context.h).")
    L.append("ModContext g_ctx;")
    L.append("")

    def func(name: str, calls: List[str]) -> None:
        L.append(f"void {name}(ModContext& ctx) {{" if "begin" in name else f"void {name}() {{")
        for c in calls:
            L.append(f"    {c}")
        L.append("}")
        L.append("")

    func("core_begin", core_begin)
    func("modules_begin", modules_begin)
    func("dev_begin", dev_begin)
    func("core_register_resources", core_res)
    func("modules_register_resources", modules_res)
    func("dev_register_resources", dev_res)
    func("core_web_Init", core_web)
    func("modules_web_Init", modules_web)
    func("dev_web_Init", dev_web)
    func("core_loop", core_loop)
    func("modules_loop", modules_loop)
    func("dev_loop", dev_loop)
    func("core_loop_net", core_loop_net or [])

    # Метаданные для терминальных команд ver/stat. Значения версий/дат/hash —
    # макросы из *_version.h (разрешаются на этапе компиляции), поэтому таблица
    # не устаревает между запусками 1_registry_pre_build и 3_module_version_gen.
    entries = module_entries or []
    L.append("// ---- Метаданные скомпилированных компонентов (ver/stat) ----")
    L.append("static const CompiledModuleInfo _compiledModules[] = {")
    if entries:
        for e in entries:
            L.append(
                '    {{ "{name}", "{kind}", {version}, {date}, {hash}, "{ns}", '
                '{web}, {loop}, {res}, {ts}, {prio} }},'.format(
                    name=e.get("name", ""),
                    kind=e.get("kind", "module"),
                    version=e.get("version", '"-"'),
                    date=e.get("date", '"-"'),
                    hash=e.get("hash", '"-"'),
                    ns=e.get("ns", ""),
                    web="true" if e.get("web") else "false",
                    loop="true" if e.get("loop") else "false",
                    res="true" if e.get("res") else "false",
                    ts="true" if e.get("time_source") else "false",
                    prio=int(e.get("prio", -1)),
                )
            )
    else:
        L.append('    { "none", "core", "-", "-", "-", "", false, false, false, false, -1 },')
    L.append("};")
    L.append("")
    L.append("const CompiledModuleInfo* modulesCompiledInfo(uint8_t& count) {")
    L.append(f"    count = {len(entries)};")
    L.append("    if (count == 0) { return nullptr; }")
    L.append("    return _compiledModules;")
    L.append("}")
    L.append("")

    return "\n".join(L)


def defines_h_content(env_name: str, defines: List[str]) -> str:
    """Содержимое src/modules_defines.h: флаги-разрешения включённых модулей.

    Имя каждого флага берётся из поля define секции [registry] компонента,
    включённого в src_filter. Подключается из main.h, чтобы ядро и модули
    видели MODULE_*/PROGTYPE_* без ручных -D в build_flags.
    """
    L: List[str] = []
    L.append("#ifndef _MODULES_DEFINES_h")
    L.append("#define _MODULES_DEFINES_h")
    L.append("")
    L.append("// Файл генерируется python/module_registry_gen.py под выбранный env.")
    L.append(f"// Сгенерировано для env: {env_name}")
    L.append("// Не редактировать вручную. При смене env — перезапустить генератор.")
    L.append("")
    L.append("// Флаги-разрешения модулей, включённых в src_filter (из [registry] define).")
    if defines:
        for d in defines:
            L.append(f"#define {d} 1")
    else:
        L.append("// (нет включённых опциональных модулей)")
    L.append("")
    L.append("#endif // _MODULES_DEFINES_h")
    return "\n".join(L)


# ============================================================
# Основная логика
# ============================================================

def main():
    parser = argparse.ArgumentParser(description="Генератор modules_registry для EspModular-Core")
    parser.add_argument("--env", dest="env", type=str, default=None,
                        help="Имя env (например esp32_clock-mech). Если не задан — "
                             "используется текущий выбранный env (PLATFORMIO_ENV / launch.json) "
                             "или первый из списка.")
    args = parser.parse_args()

    project_dir = Path(os.getcwd()).resolve()
    if project_dir.name == "python":
        project_dir = project_dir.parent
    # Поднимаемся до директории с platformio.ini
    while not (project_dir / PLATFORMIO_INI).exists() and project_dir.parent != project_dir:
        project_dir = project_dir.parent
    if not (project_dir / PLATFORMIO_INI).exists():
        log_error(f"Cannot find {PLATFORMIO_INI}")
        sys.exit(1)
    os.chdir(project_dir)

    cp = load_ini_files(project_dir)
    env_names = get_all_env_names(cp)
    if not env_names:
        log_error("No [env:...] sections found")
        sys.exit(1)

    if args.env:
        if args.env not in env_names:
            log_error(f"Env '{args.env}' not found. Available: {', '.join(env_names)}")
            sys.exit(1)
        env_name = args.env
        log_info(f"Env from --env: {env_name}")
    else:
        env_name = detect_current_env(project_dir, env_names)
        if env_name is None:
            env_name = env_names[0]
            log_warning(f"Current env not detected — using first: {env_name}")
        else:
            log_info(f"Current env detected: {env_name}")

    log_info(f"Selected env: {env_name}")

    src_filter = resolve_src_filter(cp, env_name)
    included = parse_src_filter(src_filter)
    included = order_included_by_deps(project_dir, included)
    is_otaclient = any(name == "module_otaclient" for name, _ in included)

    log_info(f"src_filter: {src_filter}")
    log_info(f"included modules: {included}")
    log_info(f"otaclient: {is_otaclient}")

    # ---- Ядра ----
    includes: List[str] = [
        '"core_sys/core_sys.h"',
        '"core_fs/core_fs.h"',
        '"core_wifi/core_wifi.h"',
        '"core_ntp/core_ntp.h"',
        '"core_json/core_json.h"',
        '"core_ota/core_ota.h"',
        '"core_terminal/core_terminal.h"',
        '"core_state/core_state.h"',
        '"core_task/core_task.h"',
    ]
    core_begin = [
        # core_json должен инициализироваться первым: его _fs используется
        # core_sys/core_wifi/core_ntp (загрузка конфигов) и всем остальным begin(ctx).
        "core_json.begin(ctx);",
        # core_sys идёт сразу после core_json: загружает identity/auth и заполняет
        # ctx.hostname / ctx.password до core_wifi и mDNS.
        "core_sys.begin(ctx);",
        "core_fs.begin(ctx);",
        # Шина и задачи инициализируются до регистрации ресурсов.
        "core_state.begin(ctx);",
        "core_task.begin(ctx);",
        # Регистрация ресурсов ядра/модулей/устройств до begin() периферии.
        "core_register_resources();",
        "core_wifi.begin(ctx);",
        "core_ntp.begin(ctx);",
        # Терминал без класса: builtins help/echo и скрытые y/n.
        # Команды модулей регистрируются в их begin() через TerminalRegisterModule().
        "TerminalInit();",
    ]
    core_web = [
        "core_sys.web_Init();",
        "core_fs.web_Init();",
        "core_wifi.web_Init();",
        "core_ntp.web_Init();",
        "core_json.web_Init();",
        "core_state.web_Init();",
    ]
    core_loop: List[str] = [
        # Шина раздаёт события и таймауты до обработки остальных задач.
        "core_state.loop();",
        "core_task.loop();",
        # Отложенные действия core_ntp (применение конфига, failover серверов).
        "core_ntp.loop();",
        # Терминал читает serial и обслуживает таймаут подтверждений.
        "TerminalLoop();",
    ]
    # Блокирующие сетевые задачи выполняются вне systemLock (см. main.cpp loop()).
    core_loop_net: List[str] = []

    if is_otaclient:
        # module_otaclient — OTA-клиент; заголовок подключается через регистрируемые модули.
        core_begin.append("module_otaclient.begin(ctx);")
        core_web.append("module_otaclient.web_Init();")
        core_loop_net.append("module_otaclient.loop();")
    else:
        core_begin.append("core_ota.begin(ctx);")
        core_web.append("core_ota.web_Init();")
        core_loop_net.append("core_ota.loop();")

    # ---- Ресурсы ядровых ----
    def core_registry(core_name: str, default_ns: str, default_res: int):
        reg = read_registry_ini(project_dir, core_name, core_name)
        if reg is None:
            return default_ns, default_res, 0, -1, 0
        ns = reg.get("namespace", default_ns).strip() or default_ns
        # Для ядер res по умолчанию 1, но явный `res = 0` должен выключать
        # регистрацию ресурсов (например, core_ntp: своих ресурсов шины нет).
        res_raw = reg.get("res", "").strip()
        if res_raw == "0":
            res = 0
        elif res_raw == "1":
            res = 1
        else:
            res = default_res
        priv = 1 if reg.get("priv", "").strip() == "1" else 0
        ts = 1 if reg.get("time_source", "").strip() == "1" else 0
        try:
            prio = int(reg.get("prio", "-1").strip() or "-1")
        except ValueError:
            prio = -1
        return ns, res, priv, prio, ts

    core_res: List[str] = []
    core_time_src: List[str] = []
    for cname, dns, dres in [
        ("core_sys", "system", 1),
        ("core_state", "system", 1),
        ("core_wifi", "wifi", 1),
        ("core_ntp", "ntp", 1),
        ("core_ota", "ota", 1),
    ]:
        ns, res, priv, prio, ts = core_registry(cname, dns, dres)
        if ts:
            core_time_src.append(f"{cname}.registerTimeSource();")
        if not res:
            continue
        core_res.append(f'core_state.setNamespace("{ns}");')
        # Ядро всегда привилегированное.
        core_res.append("core_state.setPrivileged(true);")
        core_res.append(f"core_state.setModulePrio({prio});")
        core_res.append(f"{cname}.register_resources();")
    if core_res:
        core_res.append("core_state.clearNamespace();")

    # Запуск подсистемы времени и регистрация core-источников — сразу после
    # core_register_resources(), до begin() периферии.
    ts_insert = core_begin.index("core_register_resources();") + 1
    core_begin[ts_insert:ts_insert] = ["core_sys.startTimeService();"] + core_time_src

    # ---- Модули / субмодули / устройства ----
    modules_begin: List[str] = []
    modules_web: List[str] = []
    modules_loop: List[str] = []
    dev_begin: List[str] = []
    dev_web: List[str] = []
    dev_loop: List[str] = []
    modules_time_src: List[str] = []
    dev_time_src: List[str] = []
    modules_res_entries: List[Tuple[int, int, str, str, int]] = []
    dev_res_entries: List[Tuple[int, int, str, str, int]] = []
    res_seq = 0
    seen_includes = set(includes)
    defines: List[str] = []
    registry_cache: Dict[str, Dict[str, str]] = {}

    for mod, rel_dir in included:
        ini_path = project_dir / SRC_FOLDER / rel_dir / f"{mod}.ini"
        if not ini_path.exists():
            # Могут быть модули без ini (например module_prog) — у них нет [registry], пропускаем.
            log_warning(f"Module {mod}: {ini_path} not found — skipping")
            continue
        reg = read_registry_ini(project_dir, mod, rel_dir)
        if reg is None:
            log_warning(f"Module {mod}: [registry] section not found — skipping")
            continue
        registry_cache[mod] = reg
        obj = reg.get("object", "").strip()
        if not obj:
            log_warning(f"Module {mod}: registry.object empty — skipping")
            continue
        define_flag = reg.get("define", "").strip()
        if define_flag:
            defines.append(define_flag)
        web_flag = reg.get("web", "0").strip() == "1"
        loop_flag = reg.get("loop", "0").strip() == "1"
        res_flag = reg.get("res", "0").strip() == "1"
        ns = reg.get("namespace", "").strip()
        priv = 1 if reg.get("priv", "").strip() == "1" else 0
        try:
            prio = int(reg.get("prio", "50").strip() or "50")
        except ValueError:
            prio = 50

        hdr = f'"{rel_dir}/{mod}.h"'
        if hdr not in seen_includes:
            seen_includes.add(hdr)
            includes.append(hdr)

        is_device = mod.startswith(DEVICE_PREFIX)

        # Источник времени (time_source = 1): регистрация в core_sys.
        if reg.get("time_source", "").strip() == "1":
            if is_device:
                dev_time_src.append(f"{obj}.registerTimeSource();")
            else:
                modules_time_src.append(f"{obj}.registerTimeSource();")

        if res_flag:
            entry = (prio, res_seq, obj, ns, priv)
            res_seq += 1
            if is_device:
                dev_res_entries.append(entry)
            else:
                modules_res_entries.append(entry)

        if mod == "module_otaclient" and is_otaclient:
            # OTA-клиент уже обработан в core-группах — не дублируем в modules.
            continue

        if is_device:
            dev_begin.append(f"{obj}.begin(ctx);")
            if web_flag:
                dev_web.append(f"{obj}.web_Init();")
            if loop_flag:
                dev_loop.append(f"{obj}.loop();")
        else:
            modules_begin.append(f"{obj}.begin(ctx);")
            if web_flag:
                modules_web.append(f"{obj}.web_Init();")
            if loop_flag:
                # progclient выполняет блокирующие HTTP/FS-операции; вызываем его
                # вне systemLock, как OTA-клиент (иначе блокируется веб-задача).
                if mod == "module_progclient":
                    core_loop_net.append(f"{obj}.loop();")
                else:
                    modules_loop.append(f"{obj}.loop();")

    # ---- Метаданные компонентов для ver/stat ----
    def registry_flags(reg: Optional[Dict[str, str]]) -> Dict[str, object]:
        if reg is None:
            return {"ns": "", "web": False, "loop": False, "res": False,
                    "time_source": False, "prio": -1}
        try:
            prio = int(reg.get("prio", "-1").strip() or "-1")
        except ValueError:
            prio = -1
        return {
            "ns": reg.get("namespace", "").strip(),
            "web": reg.get("web", "0").strip() == "1",
            "loop": reg.get("loop", "0").strip() == "1",
            "res": reg.get("res", "0").strip() == "1",
            "time_source": reg.get("time_source", "").strip() == "1",
            "prio": prio,
        }

    module_entries: List[Dict[str, object]] = []
    components: List[Tuple[str, str]] = []
    core_names = discover_core_components(project_dir)
    if is_otaclient and "core_ota" in core_names:
        # В env с module_otaclient базовый core_ota не компилируется.
        core_names.remove("core_ota")
    for cname in core_names:
        components.append((cname, cname))
    components.extend(included)

    for cname, rel_dir in components:
        reg = registry_cache.get(cname)
        if reg is None:
            reg = read_registry_ini(project_dir, cname, rel_dir)
        flags = registry_flags(reg)
        ver = read_version_info(project_dir, rel_dir, cname)
        entry: Dict[str, object] = {
            "name": cname,
            "kind": kind_of(cname),
            "ns": flags["ns"],
            "web": flags["web"],
            "loop": flags["loop"],
            "res": flags["res"],
            "time_source": flags["time_source"],
            "prio": flags["prio"],
        }
        if ver:
            entry.update(ver)
        else:
            entry.update({"version": '"-"', "date": '"-"', "hash": '"-"'})
        module_entries.append(entry)

    kind_order = {"core": 0, "module": 1, "submodule": 2, "device": 3}
    module_entries.sort(key=lambda e: (kind_order.get(str(e.get("kind")), 9),
                                       str(e.get("name"))))

    # Регистрация ресурсов идёт до begin() периферии соответствующей группы.
    modules_begin.insert(0, "modules_register_resources();")
    dev_begin.insert(0, "dev_register_resources();")
    # Регистрация источников времени — сразу после *_register_resources(),
    # до begin() периферии (time.tick ещё не стартовал — см. core_sys).
    if modules_time_src:
        modules_begin[1:1] = modules_time_src
    if dev_time_src:
        dev_begin[1:1] = dev_time_src

    def build_res_calls(entries) -> List[str]:
        # prio: больше = важнее; при равенстве сохраняется исходный порядок (FCFS).
        ordered = sorted(entries, key=lambda e: (-e[0], e[1]))
        calls: List[str] = []
        for prio, seq, obj, ns, priv in ordered:
            if ns:
                calls.append(f'core_state.setNamespace("{ns}");')
            if priv:
                calls.append("core_state.setPrivileged(true);")
            calls.append(f"core_state.setModulePrio({prio});")
            calls.append(f"{obj}.register_resources();")
        if calls:
            calls.append("core_state.clearNamespace();")
        return calls

    modules_res = build_res_calls(modules_res_entries)
    dev_res = build_res_calls(dev_res_entries)

    h_out = project_dir / SRC_FOLDER / "modules_registry.h"
    cpp_out = project_dir / SRC_FOLDER / "modules_registry.cpp"
    defines_out = project_dir / SRC_FOLDER / "modules_defines.h"

    write_file(h_out, h_content())
    write_file(cpp_out, cpp_content(
        env_name,
        includes,
        core_begin, modules_begin, dev_begin,
        core_res, modules_res, dev_res,
        core_web, modules_web, dev_web,
        core_loop, modules_loop, dev_loop,
        core_loop_net,
        module_entries,
    ))
    write_file(defines_out, defines_h_content(env_name, defines))

    log_info("Done. Generated:")
    log_info(f"  {h_out}")
    log_info(f"  {cpp_out}")
    log_info(f"  {defines_out}")
    log_info("ВАЖНО: файлы привязаны к выбранному env. При смене env перезапустите скрипт.")


def write_file(path: Path, content: str):
    path.parent.mkdir(parents=True, exist_ok=True)
    try:
        with open(path, "w", encoding="utf-8") as f:
            f.write(content)
        log_info(f"Written: {path}")
    except Exception as e:
        log_error(f"Failed to write {path}: {e}")
        sys.exit(1)


if __name__ == "__main__":
    main()
