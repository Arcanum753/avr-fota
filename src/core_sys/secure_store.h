#ifndef _CORE_SYS_SECURE_STORE_h
#define _CORE_SYS_SECURE_STORE_h

// ============================================================
// secure_store.h — защищённое энергонезависимое хранилище.
// Область не стирается при обновлении прошивки и файловой системы:
//   ESP32  — раздел "sysid" (формат IDS2: идентичность + auth + Wi-Fi);
//   ESP8266 — EEPROM-сектор (формат IDS1: только имя/серийник).
// Реализация: secure_store.cpp.
// ============================================================

#include "secure_store_types.h"

// Загрузить запись (IDS2, при отсутствии — legacy IDS1).
// Возвращает false, если хранилище пусто, повреждено или недоступно.
// version (если передан) — 2 для IDS2, 1 для IDS1, 0 при неудаче.
bool secureStoreLoad(strSecureStore& rec, uint8_t* version = nullptr);

// Сохранить запись. false — ошибка записи или превышение длин полей.
bool secureStoreSave(const strSecureStore& rec);

// Полное стирание хранилища.
bool secureStoreErase(void);

// true — раздел/сектор доступен (диагностика).
bool secureStoreAvailable(void);

#endif // _CORE_SYS_SECURE_STORE_h
