#ifndef _CORE_SYS_SECURE_STORE_TYPES_h
#define _CORE_SYS_SECURE_STORE_TYPES_h

// ============================================================
// secure_store_types.h — защищённое энергонезависимое хранилище core_sys.
//
// Область хранения:
//   ESP32  — отдельный data-раздел "sysid" (4 КБ) в partitions_esp32.csv;
//   ESP8266 — EEPROM-сектор в конце flash (только имя/серийник, формат IDS1).
//
// Формат IDS2 (ESP32):
//   [0..3]   magic "IDS2"
//   [4]      версия записи (2)
//   [5]      флаги (bit0 — auth включён, bit1 — есть Wi-Fi-пара)
//   [6..7]   длина TLV-области (uint16, little-endian)
//   [8..11]  crc32 (little-endian; считается по всей записи с пропуском поля crc)
//   [12...]  TLV-поля: ключ (1 Б), длина (1 Б), данные
//
// Формат IDS1 (legacy, ESP8266 и старые прошивки ESP32):
//   [0..3]   magic "IDS1"
//   [4..5]   nameLen, [6..7] serialLen, [8..11] crc32, [12...] name + serial
// ============================================================

#include <Arduino.h>
#include <stdint.h>

// Максимальная длина имени устройства и серийного номера (без учёта '\0').
#define IDENT_MAX_NAME              63
#define IDENT_MAX_SERIAL            63

// Лимиты остальных полей защищённой записи.
#define SECURE_MAX_USER             32
#define SECURE_MAX_PASS             63
#define SECURE_MAX_SECQ             64
#define SECURE_MAX_SECA             64
#define SECURE_MAX_SSID             32
#define SECURE_MAX_WPASS            64

// Размер рабочего буфера записи.
#if defined(ESP32)
#define SECURE_STORE_SIZE           1024
#endif
#if defined(ESP8266)
#define SECURE_STORE_SIZE           256
#endif

#define SECURE_STORE_HEADER_LEN     12
#define SECURE_STORE_VERSION        2

// Ключи TLV-полей записи IDS2.
#define SECURE_KEY_NAME             1
#define SECURE_KEY_SERIAL           2
#define SECURE_KEY_AUTH_USER        3
#define SECURE_KEY_AUTH_PASS        4
#define SECURE_KEY_AUTH_SECQ        5
#define SECURE_KEY_AUTH_SECA        6
#define SECURE_KEY_WIFI_SSID        7
#define SECURE_KEY_WIFI_PASS        8

// Флаги заголовка IDS2.
#define SECURE_FLAG_AUTH            0x01
#define SECURE_FLAG_WIFI            0x02
#define SECURE_FLAG_AUTH_BLOCK      0x04    // auth-поля захвачены (даже если auth выключен)

// Содержимое защищённого хранилища.
struct strSecureStore {
    String name;                    // имя устройства
    String serial;                  // серийный номер
    bool   authStored = false;      // auth-блок присутствует в записи
    bool   authEnabled = false;     // HTTP-auth включён
    String authUser;                // логин администратора
    String authPass;                // пароль администратора
    String authSecQ;                // контрольный вопрос восстановления
    String authSecA;                // контрольный ответ восстановления
    String wifiSsid;                // SSID слота 0 (источник истины)
    String wifiPass;                // пароль слота 0
};

#endif // _CORE_SYS_SECURE_STORE_TYPES_h
