#include "core_web/FSWebServerLib.h"

#include <Arduino.h>
#include <string.h>

#include "core_task/core_task.h"
#include "core_terminal/core_terminal.h"

// ============================================================
// Терминальные команды core_task
// ============================================================

static const char* const kTaskCommands[] = { "list", nullptr };

static const char kTaskHelp[] PROGMEM =
    "task - EERTOS named tasks\r\n"
    "  task list        active slots: index, type, period/delay, name\r\n"
    "  task help        this help\r\n";

void CLASS_CORE_TASK::terminalRegister() {
    TerminalRegisterModule("core_task", "task", "EERTOS named tasks",
                           &CLASS_CORE_TASK::s_cmdTask, kTaskCommands, kTaskHelp, false);
}

void CLASS_CORE_TASK::s_cmdTask() {
    char* sub = term.getNext();
    if (sub == nullptr || strcmp(sub, "help") == 0) {
        TerminalPrintText(kTaskHelp);
        return;
    }

    if (strcmp(sub, "list") == 0) {
        uint8_t used = 0;
        for (uint8_t i = 0; i < CORE_TASK_SLOTS; i++) {
            if (core_task._slots[i].used) { used++; }
        }
        Serial.printf_P(PSTR("Task slots: %u/%u used\r\n"), (unsigned)used, (unsigned)CORE_TASK_SLOTS);
        Serial.println(F("IDX TYPE  PERIOD_MS NAME"));
        for (uint8_t i = 0; i < CORE_TASK_SLOTS; i++) {
            const Slot& s = core_task._slots[i];
            if (!s.used) { continue; }
            Serial.printf_P(PSTR("%3u %-5s %9lu %s\r\n"),
                            (unsigned)i,
                            s.periodic ? "every" : "after",
                            (unsigned long)s.period,
                            s.name);
        }
        uint32_t dropped = EertosDroppedCount() - core_task._lastDropped;
        Serial.printf_P(PSTR("Dropped: %lu\r\n"), (unsigned long)dropped);
        return;
    }

    Serial.printf_P(PSTR("Unknown task subcommand '%s'. Type 'task help'.\r\n"), sub);
}
