#include "core_web/FSWebServerLib.h"

#include <Arduino.h>
#include <string.h>

#if defined(ESP32)
#include <WiFi.h>
#endif
#if defined(ESP8266)
#include <ESP8266WiFi.h>
#endif

#include "core_sys/core_sys.h"
#include "core_sys/common_module.h"
#include "core_sys/secure_store.h"
#include "core_state/core_state.h"
#include "components_info.h"
#include "version.h"

#include "core_terminal/core_terminal.h"
#include "core_terminal/common_module.h"

// Форматные строки терминала держим во flash (на ESP8266 .rodata лежит в DRAM).
#define SYS_PRINTF(fmt, ...) Serial.printf_P(PSTR(fmt), ##__VA_ARGS__)

// ============================================================
// Терминальные команды core_sys
// ============================================================

static const char* const kSysCommands[] = {
    "?", "info", "ver", "stat", "name", "serial", "auth", "reset", "mode",
    "time", "tz", "dst", "sync", "save", nullptr
};

static const char kSysHelp[] PROGMEM =
    "sys - system information and settings\r\n"
    "  ? | sys          current system state (CPU/RAM/FS/WiFi)\r\n"
    "  info             device serial and chip information\r\n"
    "  ver              firmware, FS, git and component versions\r\n"
    "  stat             component runtime status\r\n"
    "  name [<name>]    show/set device name (A-Za-z0-9-_, 1..63)\r\n"
    "  serial [<s>]     show/set device serial (A-Za-z0-9-_, 1..63)\r\n"
    "  auth             show web auth (user/password in plain text)\r\n"
    "  auth user <s>    set web auth user\r\n"
    "  auth pass <s>    set web auth password (8..63, A-Za-z0-9)\r\n"
    "  auth on|off      enable/disable web auth\r\n"
    "  auth reset       disable and clear user/password (y/n)\r\n"
    "  reset            reboot (y/n)\r\n"
    "  id               show device name/serial (alias)\r\n"
    "  mode [<name>]    show/set core mode (debug: init/normal/ota/fs_update/prog/test)\r\n"
    "  time             show current time, source, TZ/DST and sync interval\r\n"
    "  tz [<tenths>]    show/set timezone (tenths of hour, 30 = +03:00, -120..130)\r\n"
    "  dst [on|off]     show/set daylight saving time\r\n"
    "  sync             show time sources, prio, enabled, sync interval\r\n"
    "  sync <source>    force poll a time source\r\n"
    "  sync interval <s>          set RTC reverse sync interval (0..86400, 0=off)\r\n"
    "  sync prio <source> <p>     set source priority (0..1000)\r\n"
    "  sync enable <source> on|off  enable/disable source\r\n"
    "  save             save config_time.json and config_sys.json\r\n";

static const char kAuthHelp[] PROGMEM =
    "auth commands:\r\n"
    "  auth                 show auth, user, pass, security question/answer\r\n"
    "  auth user <s>        set user (A-Za-z0-9._-, 1..32)\r\n"
    "  auth pass <s>        set password (A-Za-z0-9, 8..63)\r\n"
    "  auth on              enable auth (requires valid user/pass)\r\n"
    "  auth off             disable auth (user/pass kept, y/n)\r\n"
    "  auth reset           disable and clear user/pass (y/n)\r\n";

static String modeName() {
    const char* n = core_state.enumNameByIndex("system.mode", core_state.getMode());
    return (n != nullptr) ? String(n) : String(core_state.getMode());
}

// Часовой пояс в виде UTC±HH:MM из десятых долей часа (30 = +03:00).
static String formatTzOffset(int32_t tzDec) {
    int totalMin = (int)tzDec * 6;
    char sign = (totalMin < 0) ? '-' : '+';
    int absMin = (totalMin < 0) ? -totalMin : totalMin;
    char buf[16];
    snprintf_P(buf, sizeof(buf), PSTR("UTC%c%d:%02d"), sign, absMin / 60, absMin % 60);
    return String(buf);
}

static void printAuthRebootNote() {
    Serial.println("Saved. Reboot required to apply to AP/OTA.");
}

static void printApClients() {
    BusValue result;
    if (core_state.call("wifi.ap_clients_list", 0, nullptr, result) != 0) { return; }
    if (result.kind != BusValue::STR || result.s.length() == 0) { return; }
    String list = result.s;
    int start = 0;
    while (start < (int)list.length()) {
        int end = list.indexOf("\r\n", start);
        if (end < 0) { end = list.length(); }
        String line = list.substring(start, end);
        if (line.length() > 0) {
            SYS_PRINTF("    %s\r\n", line.c_str());
        }
        start = end + 2;
    }
}

static void printWifiState() {
    bool ap = core_state.getBool("wifi.ap_mode", false);
    bool connected = core_state.getBool("wifi.connected", false);

    if (ap) {
        Serial.println("WiFi:     AP mode");
        SYS_PRINTF("  SSID:   %s\r\n", core_state.getStr("wifi.ap_ssid", "").c_str());
        SYS_PRINTF("  IP:     %s\r\n", core_state.getStr("wifi.ap_ip", "").c_str());
        SYS_PRINTF("  Clients: %d\r\n", (int)core_state.getInt("wifi.ap_clients", 0));
        printApClients();
        return;
    }
    if (connected) {
        Serial.println("WiFi:     STA connected");
        SYS_PRINTF("  SSID:   %s\r\n", core_state.getStr("wifi.slot_name", "").c_str());
        SYS_PRINTF("  IP:     %s\r\n", core_state.getStr("wifi.ip", "").c_str());
        SYS_PRINTF("  RSSI:   %d dBm\r\n", (int)core_state.getInt("wifi.rssi", 0));
        SYS_PRINTF("  DHCP:   %s\r\n", core_state.getBool("wifi.dhcp", true) ? "on" : "off");
        return;
    }
    Serial.println("WiFi:     not connected");
}

void CLASS_CORE_SYS::terminalRegister() {
    TerminalRegisterModule("core_sys", "sys", "system information and settings",
                           &CLASS_CORE_SYS::s_cmdSys, kSysCommands, kSysHelp, true);

    TerminalRegisterAlias("?",      &CLASS_CORE_SYS::s_cmdSys);
    TerminalRegisterAlias("info",   &CLASS_CORE_SYS::s_cmdInfo);
    TerminalRegisterAlias("ver",    &CLASS_CORE_SYS::s_cmdVer);
    TerminalRegisterAlias("stat",   &CLASS_CORE_SYS::s_cmdStat);
    TerminalRegisterAlias("name",   &CLASS_CORE_SYS::s_cmdName);
    TerminalRegisterAlias("serial", &CLASS_CORE_SYS::s_cmdSerial);
    TerminalRegisterAlias("auth",   &CLASS_CORE_SYS::s_cmdAuth);
    TerminalRegisterAlias("reset",  &CLASS_CORE_SYS::s_cmdReset);
    TerminalRegisterAlias("id",     &CLASS_CORE_SYS::s_cmdId);
}

// ============================================================
// ?
// ============================================================

void CLASS_CORE_SYS::s_cmdSys() {
    char* arg = term.getNext();
    if (arg != nullptr && strcmp(arg, "help") == 0) {
        TerminalPrintText(kSysHelp);
        return;
    }

    // sys mode [<name|index>] — отладочная команда: показать/сменить режим ядра
    if (arg != nullptr && strcmp(arg, "mode") == 0) {
        char* value = term.getNext();
        if (value == nullptr) {
            SYS_PRINTF("Core mode: %s (%d)\r\n", modeName().c_str(), core_state.getMode());
            Serial.print("Modes:");
            for (uint8_t i = 0; i < CORE_MODE_COUNT; i++) {
                const char* n = core_state.enumNameByIndex("system.mode", i);
                SYS_PRINTF(" %s=%u", (n != nullptr) ? n : "?", (unsigned)i);
            }
            Serial.println();
            return;
        }
        int m = core_state.enumIndexByName("system.mode", value);
        if (m < 0) {
            long v = 0;
            if (ns_core_terminal::parseIntStrict(String(value), v, 0, CORE_MODE_COUNT - 1)) {
                m = (int)v;
            }
        }
        if (m < 0 || m >= CORE_MODE_COUNT) {
            Serial.println("Usage: sys mode [init|normal|ota|fs_update|prog|test|<0..5>]");
            return;
        }
        int rc = core_state.requestMode(m, 50, "manual");
        if (rc == 0) {
            SYS_PRINTF("Core mode set: %s (%d)\r\n", modeName().c_str(), core_state.getMode());
        } else {
            SYS_PRINTF("Core mode set failed: %s (rc=%d)\r\n",
                       core_state.modeErrorText().c_str(), rc);
        }
        return;
    }

    // sys time — текущее время, источник, TZ/DST и интервал синхронизации
    if (arg != nullptr && strcmp(arg, "time") == 0) {
        char tbuf[24];
        ns_core_sys::timeFormatNowStr(core_sys.timeNow(), tbuf, sizeof(tbuf));
        const char* src = core_sys.timeSourceName();
        SYS_PRINTF("Time:       %s\r\n", tbuf);
        SYS_PRINTF("Source:     %s (%s)\r\n",
                      (src != nullptr && src[0] != '\0') ? src : "internal",
                      core_sys.timeValid() ? "valid"
                                           : (core_sys.timeFallback() ? "fallback" : "invalid"));
        SYS_PRINTF("TZ:         %d (%s)\r\n", (int)core_sys._timeTzDec,
                      formatTzOffset(core_sys._timeTzDec).c_str());
        SYS_PRINTF("DST:        %s\r\n", core_sys._timeDst ? "on" : "off");
        SYS_PRINTF("Sync int:   %lu s\r\n", (unsigned long)core_sys._timeSyncIntervalS);
        return;
    }

    // sys tz [<tenths>] — показать/сменить часовой пояс
    if (arg != nullptr && strcmp(arg, "tz") == 0) {
        char* value = term.getNext();
        if (value == nullptr) {
            SYS_PRINTF("TZ: %d (%s)\r\n", (int)core_sys._timeTzDec,
                          formatTzOffset(core_sys._timeTzDec).c_str());
            return;
        }
        int32_t tz = 0;
        if (!ns_core_sys::timeParseTz(String(value), tz)) {
            Serial.println("TZ: tenths of hour, -120..130 (30 = +03:00).");
            return;
        }
        bool changed = (tz != core_sys._timeTzDec);
        if (changed) {
            core_sys._timeTzDec = tz;
            core_state.signal("time.tz", BusValue::i32(tz));
            core_state.emit("time.tz_changed");
            BusValue result;
            CLASS_CORE_SYS::cmdTimeSave(&core_sys, 0, nullptr, result);
        }
        SYS_PRINTF("TZ set: %d%s\r\n", (int)tz, changed ? " (save scheduled)" : " (unchanged)");
        return;
    }

    // sys dst [on|off] — показать/сменить летнее время
    if (arg != nullptr && strcmp(arg, "dst") == 0) {
        char* value = term.getNext();
        if (value == nullptr) {
            SYS_PRINTF("DST: %s\r\n", core_sys._timeDst ? "on" : "off");
            return;
        }
        bool dst = false;
        if (!ns_core_terminal::parseOnOff(String(value), dst)) {
            Serial.println("Usage: sys dst [on|off]");
            return;
        }
        bool changed = (dst != core_sys._timeDst);
        if (changed) {
            core_sys._timeDst = dst;
            core_state.signal("time.dst", BusValue::bo(dst));
            core_state.emit("time.tz_changed");
            BusValue result;
            CLASS_CORE_SYS::cmdTimeSave(&core_sys, 0, nullptr, result);
        }
        SYS_PRINTF("DST set: %s%s\r\n", dst ? "on" : "off", changed ? " (save scheduled)" : " (unchanged)");
        return;
    }

    // sys sync [<source>|interval <s>|prio <source> <p>|enable <source> on|off]
    if (arg != nullptr && strcmp(arg, "sync") == 0) {
        char* sub = term.getNext();
        if (sub == nullptr) {
            SYS_PRINTF("Sync interval: %lu s\r\n", (unsigned long)core_sys._timeSyncIntervalS);
            Serial.println("Sources:");
            for (uint8_t i = 0; i < core_sys._timeSrcCount; i++) {
                const strTimeSource& s = core_sys._timeSrc[i];
                const char* why = "";
                if (s.status != nullptr) {
                    const char* w = s.status();
                    if (w != nullptr) { why = w; }
                }
                if (why[0] == '\0' && s.lastReason != nullptr) { why = s.lastReason; }
                SYS_PRINTF("  %-12s prio=%-4d %-3s %-7s", s.name, (int)s.prio,
                              s.enabled ? "on" : "off", s.validLast ? "valid" : "invalid");
                if (why[0] != '\0') { SYS_PRINTF(" (%s)", why); }
                Serial.println();
            }
            return;
        }
        if (strcmp(sub, "interval") == 0) {
            char* val = term.getNext();
            long si = 0;
            if (val == nullptr || !ns_core_terminal::parseIntStrict(String(val), si, 0, 86400)) {
                Serial.println("Usage: sys sync interval <0..86400>");
                return;
            }
            if (core_sys._timeSyncIntervalS != (uint32_t)si) {
                core_sys._timeSyncIntervalS = (uint32_t)si;
                BusValue result;
                CLASS_CORE_SYS::cmdTimeSave(&core_sys, 0, nullptr, result);
                SYS_PRINTF("Sync interval set: %ld s (save scheduled)\r\n", si);
            } else {
                SYS_PRINTF("Sync interval set: %ld s (unchanged)\r\n", si);
            }
            return;
        }
        if (strcmp(sub, "prio") == 0) {
            char* name = term.getNext();
            char* val = term.getNext();
            int idx = core_sys.findTimeSource(name);
            long prio = 0;
            if (name == nullptr || val == nullptr || idx < 0 ||
                !ns_core_terminal::parseIntStrict(String(val), prio, 0, 1000)) {
                Serial.println("Usage: sys sync prio <source> <0..1000>");
                return;
            }
            if (core_sys._timeSrc[idx].prio != (int32_t)prio) {
                core_sys._timeSrc[idx].prio = (int32_t)prio;
                BusValue result;
                CLASS_CORE_SYS::cmdTimeSave(&core_sys, 0, nullptr, result);
                SYS_PRINTF("Source %s prio set: %ld (save scheduled)\r\n", name, prio);
            } else {
                SYS_PRINTF("Source %s prio: %ld (unchanged)\r\n", name, prio);
            }
            return;
        }
        if (strcmp(sub, "enable") == 0) {
            char* name = term.getNext();
            char* val = term.getNext();
            int idx = core_sys.findTimeSource(name);
            bool en = false;
            if (name == nullptr || val == nullptr || idx < 0 ||
                !ns_core_terminal::parseOnOff(String(val), en)) {
                Serial.println("Usage: sys sync enable <source> on|off");
                return;
            }
            if (core_sys._timeSrc[idx].enabled != en) {
                core_sys._timeSrc[idx].enabled = en;
                BusValue result;
                CLASS_CORE_SYS::cmdTimeSave(&core_sys, 0, nullptr, result);
                SYS_PRINTF("Source %s: %s (save scheduled)\r\n", name, en ? "on" : "off");
            } else {
                SYS_PRINTF("Source %s: %s (unchanged)\r\n", name, en ? "on" : "off");
            }
            return;
        }
        // Иначе sub — имя источника: форсированный опрос.
        if (core_sys.findTimeSource(sub) < 0) {
            SYS_PRINTF("Unknown time source '%s'. Type 'sys sync' for list.\r\n", sub);
            return;
        }
        BusValue argVal = BusValue::str(String(sub));
        BusValue result;
        int rc = CLASS_CORE_SYS::cmdTimeSyncFrom(&core_sys, 1, &argVal, result);
        if (rc == 0) {
            char tbuf[24];
            ns_core_sys::timeFormatNowStr(core_sys.timeNow(), tbuf, sizeof(tbuf));
            SYS_PRINTF("Synced from %s: %s\r\n", sub, tbuf);
        } else {
            SYS_PRINTF("Sync from %s failed: rc=%d\r\n", sub, rc);
        }
        return;
    }

    // sys save — явное сохранение конфигов времени и системы
    if (arg != nullptr && strcmp(arg, "save") == 0) {
        bool timeOk = core_sys.save_config_Time();
        bool sysOk  = core_sys.save_configSys();
        core_sys._timePendingSave = false;
        core_sys._sysPendingSave = false;
        SYS_PRINTF("Config saved: time=%s, sys=%s\r\n",
                      timeOk ? "ok" : "failed", sysOk ? "ok" : "failed");
        return;
    }

    SYS_PRINTF("Build:    %s\r\n", BUILD_ENV);
    SYS_PRINTF("Device:   %s\r\n", core_sys.getDeviceName().c_str());
    SYS_PRINTF("Serial:   %s\r\n", core_sys.getDeviceSerial().c_str());
    SYS_PRINTF("Store:    %s\r\n", core_sys.secureStoreStatus().c_str());
    SYS_PRINTF("Uptime:   %s\r\n",
                  ns_core_terminal::formatUptime(millis() / 1000UL).c_str());

#if defined(ESP32)
    SYS_PRINTF("CPU:      %u MHz, %u core(s)\r\n",
                  (unsigned)ESP.getCpuFreqMHz(), (unsigned)ESP.getChipCores());
    SYS_PRINTF("RAM:      free %lu, min %lu\r\n",
                  (unsigned long)ESP.getFreeHeap(),
                  (unsigned long)ESP.getMinFreeHeap());
#endif
#if defined(ESP8266)
    SYS_PRINTF("CPU:      %u MHz, 1 core\r\n", (unsigned)ESP.getCpuFreqMHz());
    SYS_PRINTF("RAM:      free %lu, max block %lu, frag %u%%\r\n",
                  (unsigned long)ESP.getFreeHeap(),
                  (unsigned long)ESP.getMaxFreeBlockSize(),
                  (unsigned)ESP.getHeapFragmentation());
#endif

    if (core_sys._fs == nullptr) {
        Serial.println("FS:       not mounted");
    } else {
#if defined(ESP32)
        uint32_t total = (uint32_t)core_sys._fs->totalBytes();
        uint32_t used  = (uint32_t)core_sys._fs->usedBytes();
#endif
#if defined(ESP8266)
        FSInfo info;
        uint32_t total = 0;
        uint32_t used  = 0;
        if (core_sys._fs->info(info)) {
            total = (uint32_t)info.totalBytes;
            used  = (uint32_t)info.usedBytes;
        }
#endif
        SYS_PRINTF("FS:       %lu used / %lu total, %lu free\r\n",
                      (unsigned long)used, (unsigned long)total,
                      (unsigned long)(total - used));
    }

    SYS_PRINTF("Mode:     %s, safe: %s\r\n",
                  modeName().c_str(),
                  core_state.getBool("system.safe", false) ? "yes" : "no");

    char tbuf[24];
    ns_core_sys::timeFormatNowStr(core_sys.timeNow(), tbuf, sizeof(tbuf));
    const char* src = core_sys.timeSourceName();
    SYS_PRINTF("Time:     %s (%s, %s)\r\n", tbuf,
                  (src != nullptr && src[0] != '\0') ? src : "internal",
                  core_sys.timeValid() ? "valid"
                                       : (core_sys.timeFallback() ? "fallback" : "invalid"));

    printWifiState();
}

// ============================================================
// info
// ============================================================

void CLASS_CORE_SYS::s_cmdInfo() {
    SYS_PRINTF("Device name:   %s\r\n", core_sys.getDeviceName().c_str());
    SYS_PRINTF("Device serial: %s\r\n", core_sys.getDeviceSerial().c_str());

#if defined(ESP32)
    SYS_PRINTF("Chip:          %s rev %u\r\n",
                  ESP.getChipModel(), (unsigned)ESP.getChipRevision());
    uint64_t chipId = ESP.getEfuseMac();
    SYS_PRINTF("Chip id:       %08lX%08lX\r\n",
                  (unsigned long)(chipId >> 32),
                  (unsigned long)(chipId & 0xFFFFFFFFULL));
    SYS_PRINTF("Cores:         %u\r\n", (unsigned)ESP.getChipCores());
    SYS_PRINTF("Flash:         %lu bytes\r\n", (unsigned long)ESP.getFlashChipSize());
#endif
#if defined(ESP8266)
    SYS_PRINTF("Chip id:       %08X\r\n", (unsigned)ESP.getChipId());
    SYS_PRINTF("Core:          %s\r\n", ESP.getCoreVersion().c_str());
    SYS_PRINTF("Cores:         1\r\n");
    SYS_PRINTF("Flash:         %lu bytes\r\n", (unsigned long)ESP.getFlashChipRealSize());
#endif

    SYS_PRINTF("CPU:           %u MHz\r\n", (unsigned)ESP.getCpuFreqMHz());
    SYS_PRINTF("SDK:           %s\r\n", ESP.getSdkVersion());
    SYS_PRINTF("MAC:           %s\r\n", WiFi.macAddress().c_str());
    SYS_PRINTF("Reset reason:  %s\r\n", core_sys.getResetReason().c_str());
}

// ============================================================
// ver
// ============================================================

void CLASS_CORE_SYS::s_cmdVer() {
    SYS_PRINTF("Firmware: %s\r\n", FIRMWARE_VERSION);
    SYS_PRINTF("FS:       %s\r\n", core_sys.getFsVersionStr().c_str());
    SYS_PRINTF("Env:      %s\r\n", BUILD_ENV);
    SYS_PRINTF("Git:      %s %s (%s)\r\n", GIT_BRANCH, GIT_COMMIT,
                  GIT_DIRTY ? "dirty" : "clean");

    uint8_t count = 0;
    const CompiledModuleInfo* list = modulesCompiledInfo(count);
    if (list == nullptr || count == 0) {
        Serial.println("Components: no metadata available.");
        return;
    }

    Serial.println("\r\nComponents:");
    Serial.println("NAME                   KIND      VERSION DATE             HASH");
    for (uint8_t i = 0; i < count; i++) {
        const CompiledModuleInfo& m = list[i];
        String hash = (m.commitHash != nullptr) ? String(m.commitHash) : String("-");
        if (hash.length() > 7) { hash = hash.substring(0, 7); }
        SYS_PRINTF("%-22s %-9s %-7s %-16s %s\r\n",
                      (m.name != nullptr) ? m.name : "?",
                      (m.kind != nullptr) ? m.kind : "?",
                      (m.version != nullptr) ? m.version : "-",
                      (m.commitDate != nullptr) ? m.commitDate : "-",
                      hash.c_str());
    }
}

// ============================================================
// stat
// ============================================================

void CLASS_CORE_SYS::s_cmdStat() {
    SYS_PRINTF("Core mode: %s, safe: %s\r\n",
                  modeName().c_str(),
                  core_state.getBool("system.safe", false) ? "yes" : "no");

    uint8_t count = 0;
    const CompiledModuleInfo* list = modulesCompiledInfo(count);
    if (list == nullptr || count == 0) {
        Serial.println("No component metadata available.");
        return;
    }

    Serial.println("NAME                   KIND      MODE     PRIO  FLAGS");
    for (uint8_t i = 0; i < count; i++) {
        const CompiledModuleInfo& m = list[i];

        String mode = "-";
        // system.mode — режим ядра (показан в заголовке), а не режим модуля.
        if (m.ns != nullptr && m.ns[0] != '\0' && strcmp(m.ns, "system") != 0) {
            String full = String(m.ns) + ".mode";
            if (core_state.has(full.c_str())) {
                int v = core_state.getInt(full.c_str(), -1);
                const char* n = core_state.enumNameByIndex(full.c_str(), v);
                mode = (n != nullptr) ? String(n) : String(v);
            }
        }

        String flags;
        if (m.res)        { flags += "res "; }
        if (m.web)        { flags += "web "; }
        if (m.loop)       { flags += "loop "; }
        if (m.timeSource) { flags += "time "; }
        if (TerminalHasModule(m.name)) { flags += "term "; }
        flags.trim();
        if (flags.length() == 0) { flags = "-"; }

        SYS_PRINTF("%-22s %-9s %-8s %4d  %s\r\n",
                      (m.name != nullptr) ? m.name : "?",
                      (m.kind != nullptr) ? m.kind : "?",
                      mode.c_str(), (int)m.prio, flags.c_str());
    }
}

// ============================================================
// name / serial / id
// ============================================================

static void printIdentity(CLASS_CORE_SYS& self) {
    SYS_PRINTF("Device name:   %s\r\n", self.getDeviceName().c_str());
    SYS_PRINTF("Device serial: %s\r\n", self.getDeviceSerial().c_str());
}

void CLASS_CORE_SYS::s_cmdName() {
    String value = TerminalGetArgLine();
    if (value.length() == 0) {
        SYS_PRINTF("Device name: %s\r\n", core_sys.getDeviceName().c_str());
        return;
    }
    if (!ns_core_sys::terminalValidateIdent(value)) {
        Serial.println("Name: 1..63 chars, A-Za-z0-9-_ only.");
        return;
    }
    core_sys.setDeviceName(value);
    bool nvs = core_sys.saveSysIdentStore();
    bool fs  = core_sys.save_configSys();
    SYS_PRINTF("Device name saved%s%s.\r\n",
                  nvs ? "" : " (NVRAM failed)", fs ? "" : " (FS failed)");
    Serial.println("Reboot required to apply hostname/mDNS/AP SSID.");
}

void CLASS_CORE_SYS::s_cmdSerial() {
    String value = TerminalGetArgLine();
    if (value.length() == 0) {
        SYS_PRINTF("Device serial: %s\r\n", core_sys.getDeviceSerial().c_str());
        return;
    }
    if (!ns_core_sys::terminalValidateIdent(value)) {
        Serial.println("Serial: 1..63 chars, A-Za-z0-9-_ only.");
        return;
    }
    core_sys.setDeviceSerial(value);
    bool nvs = core_sys.saveSysIdentStore();
    bool fs  = core_sys.save_configSys();
    SYS_PRINTF("Device serial saved%s%s.\r\n",
                  nvs ? "" : " (NVRAM failed)", fs ? "" : " (FS failed)");
    Serial.println("Reboot required to apply hostname/mDNS/AP SSID.");
}

void CLASS_CORE_SYS::s_cmdId() {
    printIdentity(core_sys);
}

// ============================================================
// auth
// ============================================================

void CLASS_CORE_SYS::s_cmdAuth() {
    char* sub = term.getNext();
    if (sub == nullptr) {
        SYS_PRINTF("auth:  %s\r\n", core_sys._httpAuth.auth ? "on" : "off");
        SYS_PRINTF("user:  %s\r\n", core_sys._httpAuth.wwwUsername.c_str());
        SYS_PRINTF("pass:  %s\r\n", core_sys._httpAuth.wwwPassword.c_str());
        SYS_PRINTF("secq:  %s\r\n", core_sys._httpAuth.wwwQuestion.c_str());
        SYS_PRINTF("seca:  %s\r\n", core_sys._httpAuth.wwwAnswer.c_str());
        return;
    }

    if (strcmp(sub, "help") == 0) {
        TerminalPrintText(kAuthHelp);
        return;
    }

    if (strcmp(sub, "user") == 0) {
        String value = TerminalGetArgLine();
        if (!ns_core_sys::terminalValidateAuthUser(value)) {
            Serial.println("User: 1..32 chars, A-Za-z0-9._- only.");
            return;
        }
        core_sys._httpAuth.wwwUsername = value;
        bool ok = core_sys.saveHTTPAuth();
        SYS_PRINTF("Web auth user saved%s.\r\n", ok ? "" : " (save failed)");
        if (core_sys._httpAuth.auth) { printAuthRebootNote(); }
        return;
    }

    if (strcmp(sub, "pass") == 0) {
        String value = TerminalGetArgLine();
        if (!ns_core_sys::isAdminPassValid(value)) {
            Serial.println("Password: 8..63 chars, A-Za-z0-9 only.");
            return;
        }
        core_sys._httpAuth.wwwPassword = value;
        bool ok = core_sys.saveHTTPAuth();
        SYS_PRINTF("Web auth password saved%s.\r\n", ok ? "" : " (save failed)");
        if (core_sys._httpAuth.auth) { printAuthRebootNote(); }
        return;
    }

    if (strcmp(sub, "on") == 0) {
        if (core_sys._httpAuth.wwwUsername.length() == 0) {
            Serial.println("Set a user first: auth user <name>.");
            return;
        }
        if (!ns_core_sys::isAdminPassValid(core_sys._httpAuth.wwwPassword)) {
            Serial.println("Set a valid password first: auth pass <8..63, A-Za-z0-9>.");
            return;
        }
        core_sys._httpAuth.auth = true;
        bool ok = core_sys.saveHTTPAuth();
        SYS_PRINTF("Web auth enabled%s.\r\n", ok ? "" : " (save failed)");
        printAuthRebootNote();
        return;
    }

    if (strcmp(sub, "off") == 0) {
        TerminalConfirm("Disable web auth (user/password kept)?", &CLASS_CORE_SYS::s_authOffYes);
        return;
    }

    if (strcmp(sub, "reset") == 0) {
        TerminalConfirm("Disable web auth and clear user/password?", &CLASS_CORE_SYS::s_authResetYes);
        return;
    }

    SYS_PRINTF("Unknown auth subcommand '%s'. Type 'auth help'.\r\n", sub);
}

void CLASS_CORE_SYS::s_authOffYes() {
    core_sys._httpAuth.auth = false;
    bool ok = core_sys.saveHTTPAuth();
    SYS_PRINTF("Web auth disabled%s.\r\n", ok ? "" : " (save failed)");
    printAuthRebootNote();
}

void CLASS_CORE_SYS::s_authResetYes() {
    core_sys._httpAuth.auth = false;
    core_sys._httpAuth.wwwUsername = "";
    core_sys._httpAuth.wwwPassword = "";
    bool ok = core_sys.saveHTTPAuth();
    SYS_PRINTF("Web auth reset (user/password cleared)%s.\r\n", ok ? "" : " (save failed)");
    printAuthRebootNote();
}

// ============================================================
// reset
// ============================================================

void CLASS_CORE_SYS::s_cmdReset() {
    TerminalConfirm("Reboot device?", &CLASS_CORE_SYS::s_doReset);
}

void CLASS_CORE_SYS::s_doReset() {
    Serial.println("Rebooting...");
    delay(500);
#if defined(ESP32)
    ESP.restart();
#endif
#if defined(ESP8266)
    ESP.reset();
#endif
}
