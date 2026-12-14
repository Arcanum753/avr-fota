// secure_store_codec.cpp
//
// Кодирование/декодирование записи защищённого хранилища.
// Чистые функции без доступа к flash: их можно тестировать на host (L1).

#include "secure_store_codec.h"
#include "common_module.h"

#include <string.h>

// ============================================================
// Низкоуровневые помощники
// ============================================================

static void putU16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

static uint16_t getU16(const uint8_t* p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static void putU32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t getU32(const uint8_t* p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

// Скопировать строку из TLV-поля (без '\0').
static void copyField(String& dst, const uint8_t* src, uint8_t len) {
    dst.reserve(len);
    for (uint8_t i = 0; i < len; i++) { dst += (char)src[i]; }
}

// Добавить TLV-поле. false — поле длиннее лимита или не влезает в буфер.
static bool tlvAdd(uint8_t* buf, size_t cap, size_t& pos,
                   uint8_t key, const String& val, size_t maxLen) {
    size_t n = val.length();
    if (n > maxLen) { return false; }
    if (pos + 2 + n > cap) { return false; }
    buf[pos++] = key;
    buf[pos++] = (uint8_t)n;
    if (n > 0) {
        memcpy(&buf[pos], val.c_str(), n);
        pos += n;
    }
    return true;
}

// ============================================================
// IDS2: запись с TLV-полями
// ============================================================

size_t secureStoreEncode(const strSecureStore& rec, uint8_t* buf, size_t cap) {
    if (buf == nullptr || cap < SECURE_STORE_HEADER_LEN) { return 0; }

    memset(buf, 0, SECURE_STORE_HEADER_LEN);
    buf[0] = 'I';
    buf[1] = 'D';
    buf[2] = 'S';
    buf[3] = '2';
    buf[4] = SECURE_STORE_VERSION;

    uint8_t flags = 0;
    if (rec.authEnabled) { flags |= SECURE_FLAG_AUTH; }
    if (rec.authStored)  { flags |= SECURE_FLAG_AUTH_BLOCK; }
    if (rec.wifiSsid.length() > 0) { flags |= SECURE_FLAG_WIFI; }
    buf[5] = flags;

    size_t pos = SECURE_STORE_HEADER_LEN;
    if (!tlvAdd(buf, cap, pos, SECURE_KEY_NAME,      rec.name,      IDENT_MAX_NAME))    { return 0; }
    if (!tlvAdd(buf, cap, pos, SECURE_KEY_SERIAL,    rec.serial,    IDENT_MAX_SERIAL))  { return 0; }
    if (!tlvAdd(buf, cap, pos, SECURE_KEY_AUTH_USER, rec.authUser,  SECURE_MAX_USER))  { return 0; }
    if (!tlvAdd(buf, cap, pos, SECURE_KEY_AUTH_PASS, rec.authPass,  SECURE_MAX_PASS))  { return 0; }
    if (!tlvAdd(buf, cap, pos, SECURE_KEY_AUTH_SECQ, rec.authSecQ,  SECURE_MAX_SECQ))  { return 0; }
    if (!tlvAdd(buf, cap, pos, SECURE_KEY_AUTH_SECA, rec.authSecA,  SECURE_MAX_SECA))  { return 0; }
    if (!tlvAdd(buf, cap, pos, SECURE_KEY_WIFI_SSID, rec.wifiSsid,  SECURE_MAX_SSID))  { return 0; }
    if (!tlvAdd(buf, cap, pos, SECURE_KEY_WIFI_PASS, rec.wifiPass,  SECURE_MAX_WPASS)) { return 0; }

    putU16(&buf[6], (uint16_t)(pos - SECURE_STORE_HEADER_LEN));

    uint32_t crc = ns_core_sys::identCrcSkip(buf, pos, 8, 4);
    putU32(&buf[8], crc);
    return pos;
}

bool secureStoreDecode(uint8_t* buf, size_t len, strSecureStore& rec) {
    rec = strSecureStore();
    if (buf == nullptr || len < SECURE_STORE_HEADER_LEN) { return false; }
    if (buf[0] != 'I' || buf[1] != 'D' || buf[2] != 'S' || buf[3] != '2') { return false; }
    if (buf[4] != SECURE_STORE_VERSION) { return false; }

    uint16_t payloadLen = getU16(&buf[6]);
    if ((size_t)payloadLen > len - SECURE_STORE_HEADER_LEN) { return false; }

    size_t total = SECURE_STORE_HEADER_LEN + payloadLen;
    uint32_t crcSaved = getU32(&buf[8]);
    if (ns_core_sys::identCrcSkip(buf, total, 8, 4) != crcSaved) { return false; }

    rec.authEnabled = (buf[5] & SECURE_FLAG_AUTH) != 0;
    rec.authStored  = (buf[5] & SECURE_FLAG_AUTH_BLOCK) != 0;

    size_t pos = SECURE_STORE_HEADER_LEN;
    while (pos + 2 <= total) {
        uint8_t key = buf[pos];
        uint8_t n   = buf[pos + 1];
        pos += 2;
        if (pos + n > total) { return false; }

        const uint8_t* data = &buf[pos];
        switch (key) {
            case SECURE_KEY_NAME:
                if (n > IDENT_MAX_NAME) { return false; }
                copyField(rec.name, data, n);
                break;
            case SECURE_KEY_SERIAL:
                if (n > IDENT_MAX_SERIAL) { return false; }
                copyField(rec.serial, data, n);
                break;
            case SECURE_KEY_AUTH_USER:
                if (n > SECURE_MAX_USER) { return false; }
                copyField(rec.authUser, data, n);
                break;
            case SECURE_KEY_AUTH_PASS:
                if (n > SECURE_MAX_PASS) { return false; }
                copyField(rec.authPass, data, n);
                break;
            case SECURE_KEY_AUTH_SECQ:
                if (n > SECURE_MAX_SECQ) { return false; }
                copyField(rec.authSecQ, data, n);
                break;
            case SECURE_KEY_AUTH_SECA:
                if (n > SECURE_MAX_SECA) { return false; }
                copyField(rec.authSecA, data, n);
                break;
            case SECURE_KEY_WIFI_SSID:
                if (n > SECURE_MAX_SSID) { return false; }
                copyField(rec.wifiSsid, data, n);
                break;
            case SECURE_KEY_WIFI_PASS:
                if (n > SECURE_MAX_WPASS) { return false; }
                copyField(rec.wifiPass, data, n);
                break;
            default:
                // Неизвестный ключ пропускаем: запись расширяема.
                break;
        }
        pos += n;
    }
    if (pos != total) { return false; }

    // Флаг Wi-Fi без SSID не имеет смысла — считаем пару отсутствующей.
    if ((buf[5] & SECURE_FLAG_WIFI) == 0) { rec.wifiSsid = ""; rec.wifiPass = ""; }
    return true;
}

// ============================================================
// IDS1: legacy-запись (имя + серийник)
// ============================================================

size_t secureStoreEncodeLegacy(const strSecureStore& rec, uint8_t* buf, size_t cap) {
    if (buf == nullptr || cap < SECURE_STORE_HEADER_LEN) { return 0; }
    uint16_t nameLen   = rec.name.length();
    uint16_t serialLen = rec.serial.length();
    if (nameLen > IDENT_MAX_NAME || serialLen > IDENT_MAX_SERIAL) { return 0; }

    size_t total = SECURE_STORE_HEADER_LEN + nameLen + serialLen;
    if (total > cap) { return 0; }

    memset(buf, 0, SECURE_STORE_HEADER_LEN);
    buf[0] = 'I';
    buf[1] = 'D';
    buf[2] = 'S';
    buf[3] = '1';
    putU16(&buf[4], nameLen);
    putU16(&buf[6], serialLen);

    if (nameLen > 0)   { memcpy(&buf[SECURE_STORE_HEADER_LEN], rec.name.c_str(), nameLen); }
    if (serialLen > 0) { memcpy(&buf[SECURE_STORE_HEADER_LEN + nameLen], rec.serial.c_str(), serialLen); }

    uint32_t crc = ns_core_sys::identCrcSkip(buf, total, 8, 4);
    putU32(&buf[8], crc);
    return total;
}

bool secureStoreDecodeLegacy(uint8_t* buf, size_t len, strSecureStore& rec) {
    rec = strSecureStore();
    if (buf == nullptr || len < SECURE_STORE_HEADER_LEN) { return false; }
    if (buf[0] != 'I' || buf[1] != 'D' || buf[2] != 'S' || buf[3] != '1') { return false; }

    uint16_t nameLen   = getU16(&buf[4]);
    uint16_t serialLen = getU16(&buf[6]);
    if (nameLen > IDENT_MAX_NAME || serialLen > IDENT_MAX_SERIAL) { return false; }

    size_t total = SECURE_STORE_HEADER_LEN + nameLen + serialLen;
    if (total > len) { return false; }

    uint32_t crcSaved = getU32(&buf[8]);
    if (ns_core_sys::identCrcSkip(buf, total, 8, 4) != crcSaved) { return false; }

    copyField(rec.name,   &buf[SECURE_STORE_HEADER_LEN], (uint8_t)nameLen);
    copyField(rec.serial, &buf[SECURE_STORE_HEADER_LEN + nameLen], (uint8_t)serialLen);
    return true;
}
