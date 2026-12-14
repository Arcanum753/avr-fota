// secure_store.cpp
//
// Защищённое энергонезависимое хранилище core_sys.
//   ESP32  — data-раздел "sysid" (8 КБ зарезервировано, используется 1 КБ);
//   ESP8266 — EEPROM-сектор (256 Б, формат IDS1).
//
// Низкоуровневый доступ изолирован здесь: кодек записи — secure_store_codec.cpp.

#include <Arduino.h>
#include <string.h>

#include "secure_store.h"
#include "secure_store_codec.h"

#if defined(ESP32)
#include <esp_partition.h>
#endif
#if defined(ESP8266)
#include <EEPROM.h>
#endif

// ============================================================
// Параметры хранилища
// ============================================================

#define SECURE_PARTITION_LABEL  "sysid"

// Буфер для операций чтения/записи.
static uint8_t s_storeBuf[SECURE_STORE_SIZE];

// ============================================================
// Низкоуровневый доступ к сектору хранения
// ============================================================

static bool secureStoreReadRaw(uint8_t *buf, size_t size) {
#if defined(ESP32)
    const esp_partition_t *part = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_UNDEFINED, SECURE_PARTITION_LABEL);
    if (part == NULL) { return false; }
    if (size > part->size) { return false; }
    if (esp_partition_read(part, 0, buf, size) != ESP_OK) { return false; }
    return true;
#endif
#if defined(ESP8266)
    EEPROM.begin(SECURE_STORE_SIZE);
    // getConstDataPtr не выставляет флаг dirty (в отличие от getDataPtr),
    // иначе последующий end()/commit() стирал бы сектор при каждом чтении.
    memcpy(buf, EEPROM.getConstDataPtr(), size);
    EEPROM.end();
    return true;
#endif
}

static bool secureStoreWriteRaw(const uint8_t *buf, size_t size) {
#if defined(ESP32)
    const esp_partition_t *part = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_UNDEFINED, SECURE_PARTITION_LABEL);
    if (part == NULL) { return false; }
    if (size > part->size) { return false; }
    // Стираем только первый сектор раздела: запись всегда укладывается в него.
    if (esp_partition_erase_range(part, 0, 0x1000) != ESP_OK) { return false; }
    if (esp_partition_write(part, 0, buf, size) != ESP_OK) { return false; }
    return true;
#endif
#if defined(ESP8266)
    EEPROM.begin(SECURE_STORE_SIZE);
    memcpy(EEPROM.getDataPtr(), buf, size);
    bool ok = EEPROM.commit();
    EEPROM.end();
    return ok;
#endif
}

// ============================================================
// Публичное API
// ============================================================

bool secureStoreLoad(strSecureStore &rec, uint8_t *version) {
    if (version != nullptr) { *version = 0; }
    if (!secureStoreReadRaw(s_storeBuf, sizeof(s_storeBuf))) { return false; }

    if (secureStoreDecode(s_storeBuf, sizeof(s_storeBuf), rec)) {
        if (version != nullptr) { *version = 2; }
        return true;
    }
    if (secureStoreDecodeLegacy(s_storeBuf, sizeof(s_storeBuf), rec)) {
        if (version != nullptr) { *version = 1; }
        return true;
    }
    return false;
}

bool secureStoreSave(const strSecureStore &rec) {
    size_t total = 0;
#if defined(ESP32)
    total = secureStoreEncode(rec, s_storeBuf, sizeof(s_storeBuf));
#endif
#if defined(ESP8266)
    // На ESP8266 защищённая область хранит только идентичность (IDS1):
    // auth и Wi-Fi остаются в /secret.json и /config_wifi0.json.
    total = secureStoreEncodeLegacy(rec, s_storeBuf, sizeof(s_storeBuf));
#endif
    if (total == 0) { return false; }
    return secureStoreWriteRaw(s_storeBuf, total);
}

bool secureStoreErase(void) {
    memset(s_storeBuf, 0xFF, sizeof(s_storeBuf));
    return secureStoreWriteRaw(s_storeBuf, sizeof(s_storeBuf));
}

bool secureStoreAvailable(void) {
#if defined(ESP32)
    const esp_partition_t *part = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_UNDEFINED, SECURE_PARTITION_LABEL);
    return part != NULL;
#endif
#if defined(ESP8266)
    return true;
#endif
}
