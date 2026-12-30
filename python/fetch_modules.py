#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Клонирование репозиториев модулей/устройств под выбранный env EspModular-Core.

Пример:
    python python/fetch_modules.py --env esp32-rpico-progclient --dry-run
    python python/fetch_modules.py --env esp32-rpico-progclient

Утилита читает platformio.ini, targets/*.ini и существующие .ini компонентов,
определяет требуемые module_*/device_* по src_filter выбранного env и клонирует
отсутствующие репозитории в src/<имя>.
"""

import argparse
import configparser
import glob
import re
import subprocess
import sys
from pathlib import Path
from typing import Dict, List, Optional, Set, Tuple

PLATFORMIO_INI = "platformio.ini"
SRC_FOLDER = "src"
DEFAULT_OWNER = "Arcanum753"
GITHUB_TEMPLATE = "https://github.com/{owner}/{repo}.git"

# Алиасы: папка компонента в src/ -> имя репозитория (если отличается).
REPO_ALIASES = {
    "module_bmp280": "bmp280",
    "module_ccs811": "CCS811",
    "module_hdc1080": "HDC1080",
}

# Встроенные компоненты ядра — не клонируются.
BUILTIN_COMPONENTS = {"module_template"}

# Запасная таблица для стандартных env из ещё не склонированных компонентов:
# в чистом клоне их .ini отсутствуют, поэтому env неоткуда прочитать.
KNOWN_ENV_COMPONENTS = {
    "esp32-isp-progclient": ["module_program", "module_progclient", "module_uart2tcp",
                             "module_udp", "module_otaclient"],
    "esp32-swd-progclient": ["module_program", "module_progclient", "module_uart2tcp",
                             "module_udp", "module_otaclient"],
    "esp32-rpico-progclient": ["module_program", "module_progclient", "module_uart2tcp",
                               "module_udp", "module_otaclient"],
    "esp32-isp": ["module_program", "module_udp"],
    "esp32-swd": ["module_program", "module_udp"],
    "esp32-rpico": ["module_program", "module_udp"],
    "esp32_clock-mech": ["module_udp", "module_otaclient", "device_clock-mech",
                         "module_ds3231"],
    "esp32_clock-mech_ring": ["module_udp", "module_otaclient", "device_clock-mech",
                              "device_mech-ring", "module_ds3231"],
    "esp32_electronica7_rgb_macros": ["module_udp", "module_otaclient", "module_ds3231",
                                     "module_macros", "device_electronica7_rgb",
                                     "module_veml7700", "module_bmp280", "module_ccs811",
                                     "module_hdc1080"],
    "esp32_electronica7_rgb": ["module_udp", "module_otaclient", "module_ds3231",
                              "device_electronica7_rgb", "module_bmp280", "module_ccs811",
                              "module_hdc1080"],
    "esp32_projection_clock": ["module_udp", "module_otaclient", "device_projection_clock"],
    "esp32-ds3231": ["module_ds3231", "module_udp"],
    "esp8266-ds3231": ["module_ds3231", "module_udp"],
    "esp32-editor": ["module_editor"],
    "esp8266-editor": ["module_editor"],
    "esp32-gpio": ["module_gpio", "module_udp"],
    "esp8266-gpio": ["module_gpio"],
    "esp32-i2c-mapper": ["module_i2c-mapper", "module_udp", "module_bmp280",
                         "module_ccs811", "module_hdc1080", "module_macros"],
    "esp32-lcd-i2c": ["module_lcd-i2c"],
    "esp8266-lcd-i2c": ["module_lcd-i2c"],
    "esp32_macro": ["module_macros", "module_udp", "module_otaclient", "module_ds3231",
                    "module_i2c-mapper"],
    "esp32_nonmacro": ["module_udp", "module_otaclient", "module_i2c-mapper"],
    "esp32-otaclient": ["module_udp", "module_otaclient"],
    "esp8266-otaclient": ["module_udp", "module_otaclient"],
    "esp32-rda5807m": ["module_RDA5807m"],
    "esp8266-rda5807m": ["module_RDA5807m"],
    "esp32-rgb": ["module_rgb", "module_udp", "module_otaclient"],
    "esp8266-rgb": ["module_rgb", "module_udp", "module_otaclient"],
    "esp32-uart2tcp": ["module_uart2tcp", "module_udp", "module_otaclient"],
    "esp32-uart2tcp-isp": ["module_program", "module_uart2tcp", "module_udp",
                           "module_otaclient"],
    "esp32-uart2tcp-swd": ["module_program", "module_uart2tcp", "module_udp",
                           "module_otaclient"],
    "esp32-uart2tcp-rpico": ["module_program", "module_uart2tcp", "module_udp",
                             "module_otaclient"],
    "esp32-uart2tcp-macros": ["module_macros", "module_udp", "module_otaclient",
                              "module_ds3231", "module_i2c-mapper", "module_uart2tcp"],
    "esp32-udp": ["module_udp"],
    "esp8266-udp": ["module_udp"],
    "esp32-veml7700": ["module_veml7700", "module_udp", "module_otaclient"],
    "esp8266-veml7700": ["module_veml7700", "module_udp", "module_otaclient"],
}

ENV_PREFIX = "env:"


def log_info(msg: str):
    print(f"[fetch_modules] {msg}")


def log_error(msg: str):
    print(f"[fetch_modules] ERROR: {msg}", file=sys.stderr)


# ============================================================
# Загрузка ini и определение зависимостей
# ============================================================

def collect_ini_paths(project_dir: Path) -> List[Path]:
    """Собрать platformio.ini, active extra_configs, targets/*.ini и существующие .ini компонентов."""
    paths: List[Path] = []
    main_ini = project_dir / PLATFORMIO_INI
    if not main_ini.exists():
        log_error(f"{PLATFORMIO_INI} не найден в {project_dir}")
        sys.exit(1)
    paths.append(main_ini)

    probe = configparser.ConfigParser(interpolation=None, delimiters=("=",))
    probe.optionxform = str
    probe.read(main_ini, encoding="utf-8")
    if probe.has_option("platformio", "extra_configs"):
        for line in probe.get("platformio", "extra_configs").splitlines():
            line = line.strip()
            if not line or line.startswith(";"):
                continue
            p = Path(line)
            if not p.is_absolute():
                p = project_dir / p
            if any(ch in line for ch in "*?["):
                matches = [Path(m).resolve() for m in sorted(glob.glob(str(p)))]
            else:
                matches = [p.resolve()]
            for m in matches:
                if m.exists() and m not in paths:
                    paths.append(m)

    # Примеры таргетов читаем всегда — env может быть там, даже если файл закомментирован.
    for pattern in ("targets/*.ini", "src/*/*.ini", "src/*/*/*.ini"):
        for raw in sorted(glob.glob(str(project_dir / pattern))):
            m = Path(raw).resolve()
            if m.exists() and m not in paths:
                paths.append(m)
    return paths


def load_config(project_dir: Path) -> configparser.ConfigParser:
    """Прочитать все найденные ini-файлы в один ConfigParser."""
    cp = configparser.ConfigParser(interpolation=None, delimiters=("=",))
    cp.optionxform = str
    cp.allow_no_value = True
    for f in collect_ini_paths(project_dir):
        try:
            cp.read(f, encoding="utf-8")
        except Exception as e:
            log_error(f"Не удалось прочитать {f}: {e}")
            sys.exit(1)
    return cp


def get_env_names(cp: configparser.ConfigParser) -> List[str]:
    envs = []
    for sec in cp.sections():
        if sec.startswith(ENV_PREFIX):
            envs.append(sec[len(ENV_PREFIX):])
    return sorted(envs)


def resolve_option(cp: configparser.ConfigParser, section: str, option: str,
                   stack: Optional[List[str]] = None) -> str:
    """Рекурсивно раскрыть ${...} (включая ${env:xxx.key})."""
    if stack is None:
        stack = []
    marker = f"{section}.{option}"
    if marker in stack:
        log_error(f"Циклическая интерполяция: {' -> '.join(stack + [marker])}")
        return ""
    stack = stack + [marker]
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
        return resolve_option(cp, name, opt, stack)

    return re.sub(r"\$\{([^}]+)\}", repl, raw)


def resolve_src_filter(cp: configparser.ConfigParser, env_name: str) -> str:
    """Получить src_filter env с учётом extends."""
    section = f"{ENV_PREFIX}{env_name}"
    if cp.has_option(section, "src_filter"):
        return (resolve_option(cp, section, "src_filter") or "").strip()
    if cp.has_option(section, "extends"):
        ext = (resolve_option(cp, section, "extends") or "").strip()
        if ext.startswith(ENV_PREFIX):
            ext = ext[len(ENV_PREFIX):]
        if ext and ext != env_name:
            return resolve_src_filter(cp, ext)
    return ""


def parse_components(src_filter: str) -> Set[Tuple[str, str]]:
    """Вернуть набор (папка_компонента, rel_путь_от_src) из +<...> в src_filter."""
    components: Set[Tuple[str, str]] = set()
    for token in re.findall(r"\+<([^>]+)>", src_filter or ""):
        parts = [s for s in token.split("/") if s]
        if not parts:
            continue
        top = parts[0]
        if not (top.startswith("module_") or top.startswith("device_")
                or top.startswith("submodule_")):
            continue
        if top in BUILTIN_COMPONENTS:
            continue
        components.add((top, "/".join(parts)))
    return components


def dependencies_from_existing_component(project_dir: Path, component: str) -> Set[Tuple[str, str]]:
    """Прочитать .ini существующего компонента и вернуть зависимости из его env-секций."""
    comp_dir = project_dir / SRC_FOLDER / component
    if not comp_dir.is_dir():
        return set()
    cp = configparser.ConfigParser(interpolation=None, delimiters=("=",))
    cp.optionxform = str
    cp.allow_no_value = True
    read_any = False
    for ini in sorted(comp_dir.rglob("*.ini")):
        try:
            cp.read(ini, encoding="utf-8")
            read_any = True
        except Exception as e:
            log_error(f"Не удалось прочитать {ini}: {e}")
    if not read_any:
        return set()
    found: Set[Tuple[str, str]] = set()
    for sec in cp.sections():
        if not sec.startswith(ENV_PREFIX):
            continue
        sf = resolve_src_filter(cp, sec[len(ENV_PREFIX):])
        found |= parse_components(sf)
    return found


def expand_dependencies(project_dir: Path, components: Set[Tuple[str, str]]) -> Set[Tuple[str, str]]:
    """Дотянуть зависимости из существующих .ini компонентов (например, device-рецептов)."""
    result = set(components)
    queue = [top for top, _ in components]
    visited: Set[str] = set()
    while queue:
        comp = queue.pop(0)
        if comp in visited:
            continue
        visited.add(comp)
        deps = dependencies_from_existing_component(project_dir, comp)
        new_deps = deps - result
        if new_deps:
            result |= new_deps
            queue.extend(top for top, _ in new_deps if top not in visited)
    return result


def collect_components(project_dir: Path, env_name: str,
                       extra_repos: List[str]) -> Set[Tuple[str, str]]:
    """Собрать компоненты для env и дотянуть зависимости из .ini существующих компонентов."""
    cp = load_config(project_dir)
    env_section = f"{ENV_PREFIX}{env_name}"
    if cp.has_section(env_section):
        src_filter = resolve_src_filter(cp, env_name)
        if not src_filter:
            log_info(f"WARNING: у env '{env_name}' пустой src_filter — модули не требуются")
        components = parse_components(src_filter)
    elif env_name in KNOWN_ENV_COMPONENTS:
        log_info(f"env '{env_name}' определён по встроенной таблице (компонент ещё не склонирован)")
        components = {(name, name) for name in KNOWN_ENV_COMPONENTS[env_name]
                      if name not in BUILTIN_COMPONENTS}
    else:
        log_error(
            f"env '{env_name}' не найден. Доступные env: {', '.join(get_env_names(cp))}. "
            "Для env из ещё не склонированного компонента используйте --repo <имя>."
        )
        sys.exit(1)
    for raw in extra_repos:
        name = raw.strip()
        if not name:
            continue
        # Обратный алиас: repo -> папка компонента.
        folder = next((k for k, v in REPO_ALIASES.items() if v == name), name)
        if folder in BUILTIN_COMPONENTS:
            continue
        components.add((folder, folder))

    return expand_dependencies(project_dir, components)


# ============================================================
# Клонирование
# ============================================================

def repo_name_for(component: str) -> str:
    return REPO_ALIASES.get(component, component)


def repo_url_for(component: str, owner: str) -> str:
    return GITHUB_TEMPLATE.format(owner=owner, repo=repo_name_for(component))


def main():
    parser = argparse.ArgumentParser(
        description="Клонировать отсутствующие репозитории модулей/устройств под выбранный env."
    )
    parser.add_argument("--env", help="Имя env из platformio.ini / targets/*.ini")
    parser.add_argument("--repo", action="append", default=[],
                        help="Дополнительный компонент/репозиторий (можно несколько раз)")
    parser.add_argument("--dry-run", action="store_true",
                        help="Показать план без выполнения git clone")
    parser.add_argument("--branch", default="main",
                        help="Ветка для клонирования (по умолчанию main)")
    parser.add_argument("--owner", default=DEFAULT_OWNER,
                        help=f"Владелец репозиториев на GitHub (по умолчанию {DEFAULT_OWNER})")
    parser.add_argument("--root", default=".",
                        help="Корень проекта EspModular-Core (по умолчанию текущая папка)")
    args = parser.parse_args()

    if not args.env and not args.repo:
        parser.error("укажите --env или --repo")

    project_dir = Path(args.root).resolve()
    env_name = args.env or ""
    src_dir = project_dir / SRC_FOLDER
    src_dir.mkdir(parents=True, exist_ok=True)

    def collect_round() -> Set[Tuple[str, str]]:
        if env_name:
            return collect_components(project_dir, env_name, args.repo)
        components: Set[Tuple[str, str]] = set()
        for raw in args.repo:
            name = raw.strip()
            if not name:
                continue
            folder = next((k for k, v in REPO_ALIASES.items() if v == name), name)
            if folder not in BUILTIN_COMPONENTS:
                components.add((folder, folder))
        return expand_dependencies(project_dir, components)

    cloned_any = False
    reported_existing: Set[str] = set()
    while True:
        components = collect_round()
        if not components:
            if not cloned_any:
                log_info("Нет компонентов для клонирования (только ядро).")
            else:
                log_info("Все зависимости учтены.")
            return

        missing: List[Tuple[str, str, str]] = []
        for folder, rel_dir in sorted(components):
            dest = src_dir / folder
            if dest.exists():
                if folder not in reported_existing:
                    log_info(f"Уже существует: src/{folder} — пропуск")
                    reported_existing.add(folder)
                continue
            missing.append((folder, rel_dir, repo_url_for(folder, args.owner)))

        if not missing:
            log_info("Все необходимые репозитории уже на месте.")
            return

        for folder, rel_dir, url in missing:
            dest = src_dir / folder
            if args.dry_run:
                log_info(f"[dry-run] git clone --branch {args.branch} {url} {dest}")
                continue
            log_info(f"Клонирование {folder} ({rel_dir}) из {url}")
            cmd = ["git", "clone", "--branch", args.branch, url, str(dest)]
            try:
                subprocess.run(cmd, check=True)
                cloned_any = True
            except FileNotFoundError:
                log_error("git не найден в PATH")
                sys.exit(1)
            except subprocess.CalledProcessError as e:
                log_error(f"git clone завершился с ошибкой ({e.returncode}): {' '.join(cmd)}")
                sys.exit(1)

        if args.dry_run:
            return


if __name__ == "__main__":
    main()
