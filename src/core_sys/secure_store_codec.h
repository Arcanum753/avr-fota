#ifndef _CORE_SYS_SECURE_STORE_CODEC_h
#define _CORE_SYS_SECURE_STORE_CODEC_h

// ============================================================
// secure_store_codec.h — чистое кодирование/декодирование записи
// защищённого хранилища (без обращения к flash/EEPROM).
// Реализация: secure_store_codec.cpp.
// ============================================================

#include "secure_store_types.h"

// Закодировать запись IDS2 в buf (не более cap байт).
// Возвращает длину записи; 0 — не влезло или поле превышает лимит.
size_t secureStoreEncode(const strSecureStore& rec, uint8_t* buf, size_t cap);

// Декодировать запись IDS2. false — нет magic/версии, битый CRC или структура.
bool secureStoreDecode(uint8_t* buf, size_t len, strSecureStore& rec);

// Закодировать legacy-запись IDS1 (только имя/серийник).
size_t secureStoreEncodeLegacy(const strSecureStore& rec, uint8_t* buf, size_t cap);

// Декодировать legacy-запись IDS1. false — не IDS1 или битая.
bool secureStoreDecodeLegacy(uint8_t* buf, size_t len, strSecureStore& rec);

#endif // _CORE_SYS_SECURE_STORE_CODEC_h
