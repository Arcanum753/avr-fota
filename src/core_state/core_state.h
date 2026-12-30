#ifndef _CORE_STATE_H
#define _CORE_STATE_H

#include "main.h"

#include <Arduino.h>
#include <ArduinoJson.h>

#include "mod_context.h"

#include "core_web/FSWebServerLib.h"

#if defined(DEBUG_STATE)
#define DEBUGSTATE(...) DBG_MOD("[C_STATE] ", __VA_ARGS__)
#endif
#if !defined(DEBUG_STATE)
#define DEBUGSTATE(...)
#endif

#if defined(ESP32)
#include <LittleFS.h>
#endif
#if defined(ESP8266)
#include <LittleFS.h>
#endif

#include "core_state_types.h"
#include "core_state_engine.h"

// ============================================================
// Ядро ресурсной шины: реестр ресурсов, pull-чтение, push-события,
// async-вызовы и режимы системы.
// ============================================================
class CLASS_CORE_STATE {
public:
    void begin(ModContext& ctx);
    void register_resources();
    void web_Init();
    void loop();

    // --- Регистрация ресурсов ---
    bool regState  (const char* name, BusValue::Kind kind, const char* desc, bool writable);
    bool regStateAs(const char* full_name, BusValue::Kind kind, const char* desc, bool writable);
    bool regEnum   (const char* name, int count, const char* const* values, const char* desc);
    bool regEvent  (const char* name, const char* desc);
    bool regFunc   (const char* name, const char* sig, const char* desc, BusCb fn, void* user);
    bool regFuncAsync(const char* name, const char* sig, const char* desc, BusAsyncCb fn,
                      void* user, uint32_t timeout_ms = 10000);
    bool regFuncCode(const char* func_name, int code, const char* meaning);

    // --- Контекст регистрации/вызова ---
    void setNamespace(const char* ns);
    void clearNamespace();
    void setPrivileged(bool on);
    void setModulePrio(int prio);

    // --- Чтение значений (pull) ---
    bool   getBool (const char* name, bool def = false);
    int32_t getInt (const char* name, int32_t def = 0);
    float  getF32  (const char* name, float def = 0.0f);
    String getStr  (const char* name, const String& def = "");
    int64_t getTime(const char* name, int64_t def = 0);
    bool   has     (const char* name);
    // Существует ли namespace (включая привилегированные ядровые). Для прокси
    // сценариев macros: превращение ns.field в таблицу ресурса.
    bool   hasNamespace(const char* ns);
    int    info    (const char* name, BusResInfo& out);
    int    mode    (const char* module_namespace, int new_mode);

    // --- Запись значений (push: эмитит "state.<full_name>") ---
    int setBool (const char* name, bool value);
    int setInt  (const char* name, int32_t value);
    int setF32  (const char* name, float value);
    int setStr  (const char* name, const String& value);
    int setTime (const char* name, int64_t value);

    // Единая запись «значения ресурса»: для dual state+func вызывает write-функцию,
    // для чистого состояния пишет значение. Оба пути дедуплицированы (если значение
    // не изменилось — ничего не делает). Не дедуплицирует вызовы call().
    int applyValue(const char* name, const BusValue& v);

    // --- События ---
    uint32_t on  (const char* evt, BusCb cb, void* user);
    void     off (uint32_t handle);
    void     emit(const char* evt, const BusValue& v = BusValue());
    int      signal(const char* sig, const BusValue& v);

    // --- Вызовы функций ---
    int  call      (const char* name, int argc, BusValue args[], BusValue& result);
    int  call_async(const char* name, BusCb cb, void* user, int argc, BusValue args[]);
    void cancel_async(int handle);
    void asyncComplete(uint32_t handle, int rc, const BusValue& result = BusValue());
    void setAsyncOwner(void* ownerToken);
    void asyncCancelFor(void* ownerToken);

    // --- Глобальный флаг занятости (аренда с продлением) ---
    // Аренда эксклюзивная; повторный захват тем же владельцем увеличивает depth.
    bool   busyAcquire(const char* owner, uint32_t leaseMs);
    bool   busyRenew(const char* owner);
    bool   busyRelease(const char* owner);
    bool   busyTransfer(const char* from, const char* to, uint32_t leaseMs);
    bool   isBusy();
    bool   isBusyOwner(const char* owner);
    String busyOwner();
    String busyErrorText();

    // --- Режимы ---
    // setMode() — низкоуровневый/отладочный принудительный переход (сбрасывает владельца).
    // requestMode(m, prio, owner) — захват режима с владельцем (без вытеснения чужого);
    // releaseMode(owner) — освобождение режима владельца (возврат в normal при depth=0).
    int setMode(int m);
    int getMode();
    int requestMode(int m);
    int requestMode(int m, uint8_t prio);
    int requestMode(int m, uint8_t prio, const char* owner);
    int releaseMode(const char* owner);
    bool isModeOwner(const char* owner);
    String modeOwner();
    String modeErrorText();

    // --- Каталог для UI ---
    void catalogToJson(JsonDocument& doc);

    // Данные страницы управления модулями (UI в module_macros).
    // Заполняет до max записей не-привилегированных namespace; возвращает число записей.
    uint8_t modulesInfo(BusModuleInfo* out, uint8_t max);
    // Смена режима модуля off/auto/macro с валидацией; код BUS_*.
    int moduleMode(const char* module_namespace, int m);

    // Приведение значения к целевому типу ресурса (чистый stateless-хелпер).
    BusValue valueToKind(const BusValue& v, BusValue::Kind k);

    // Индекс ENUM-значения по имени без учёта регистра; -1 — не найдено.
    // canonical (если не nullptr) получает каноничное имя из enumVals.
    int enumIndexByName(const char* res, const char* name, const char** canonical = nullptr);
    // Каноничное имя по индексу; nullptr — ресурс не ENUM или индекс вне диапазона.
    const char* enumNameByIndex(const char* res, int index);

private:
    // Веб-обработчики
    void handleCatalog(AsyncWebServerRequest *request);
    void handleInfo(AsyncWebServerRequest *request);
    void handleSet(AsyncWebServerRequest *request);
    void handleCall(AsyncWebServerRequest *request);

    // Конфиг
    void defaultConfigState();
    bool loadConfigState();
    bool saveConfigState();

    // Внутренняя логика
    int findRes(const char* name);
    int findFunc(const char* name);
    int findNs(const char* ns, bool create);
    void makeFullName(char* out, const char* name);
    int writeRes(int idx, const BusValue& v, bool checkAccess);
    // Сохраняет только режим модуля через <ns>.save_mode (bus-контракт).
    int persistModuleMode(const char* module_namespace);
    void queueEvent(const char* evt, const BusValue& v);
    void dispatchEvents();
    void processAsyncTimeouts();
    void processModeTimeouts();
    bool busyExpireLocked(uint32_t nowMs);
    void processBusy();

    // Пул строк ENUM: владение памятью в core_state (фикс. длина 24 Б).
    void   enumPoolRelease(int idx);
    const char* enumValAt(int idx, uint8_t i) const;
    int    applyMode(int m, uint8_t prio, const char* owner, uint8_t depth);
    static bool modeIsLong(int m);
    void   publishSystemFlags();

protected:
#if defined(ESP32)
    fs::LittleFSFS*             _fs = nullptr;
#endif
#if defined(ESP8266)
    FS*                         _fs = nullptr;
#endif

    struct BusRes {
        char            name[CORE_STATE_NAME_LEN]  = { 0 };
        char            ns[CORE_STATE_NS_LEN]      = { 0 };
        char            field[CORE_STATE_FIELD_LEN] = { 0 };
        BusValue::Kind  kind      = BusValue::NONE;
        const char*     desc      = nullptr;
        bool            writable  = false;
        bool            isEvent   = false;
        bool            isFunc    = false;
        bool            async     = false;
        BusCb           fn        = nullptr;
        BusAsyncCb      afn       = nullptr;
        void*           user      = nullptr;
        uint32_t        timeoutMs = 0;
        uint8_t         ownerId   = 0;
        uint8_t         enumSlots[CORE_STATE_MAX_ENUM] = { 0 };
        uint8_t         enumCount = 0;
        struct { int code; const char* meaning; } codes[CORE_STATE_MAX_CODES];
        uint8_t         codeCount = 0;
        BusValue        value;
    };

    struct BusSub {
        bool     used = false;
        char     evt[CORE_STATE_NAME_LEN] = { 0 };
        BusCb    cb   = nullptr;
        void*    user = nullptr;
        uint32_t handle = 0;
    };

    struct BusAsync {
        bool         used    = false;
        uint32_t     handle  = 0;
        BusAsyncCb   fn      = nullptr;
        void*        user    = nullptr;
        BusCb        cb      = nullptr;
        void*        cbUser  = nullptr;
        uint32_t     startMs = 0;
        uint32_t     timeoutMs = 0;
        void*        owner   = nullptr;
        int          argc    = 0;
        BusValue     args[CORE_STATE_MAX_ARGS];
    };

    struct BusEv {
        char     evt[CORE_STATE_NAME_LEN] = { 0 };
        BusValue v;
    };

    struct BusDone {
        bool     used = false;
        uint32_t handle = 0;
        int      rc = 0;
        BusValue result;
        BusCb    cb = nullptr;
        void*    cbUser = nullptr;
    };

    struct BusNs {
        char     name[CORE_STATE_NS_NAME_LEN] = { 0 };
        uint8_t  id = 0;
        bool     privileged = false;
        int16_t  prio = -1;
    };

    BusRes      _res[CORE_STATE_MAX_RES];
    uint16_t    _resCount = 0;

    BusSub      _subs[CORE_STATE_MAX_SUBS];
    uint32_t    _subNextHandle = 1;

    BusAsync    _async[CORE_STATE_MAX_ASYNC];
    uint32_t    _asyncNextHandle = 1;
    void*       _asyncOwner = nullptr;

    BusEv       _evQueue[CORE_STATE_EV_QUEUE];
    uint8_t     _evHead = 0;
    uint8_t     _evTail = 0;
    uint8_t     _evCount = 0;

    BusDone     _doneQueue[CORE_STATE_MAX_ASYNC];
    uint8_t     _doneCount = 0;

    BusNs       _ns[CORE_STATE_MAX_NS];
    uint8_t     _nsCount = 0;
    int8_t      _currentNs = -1;      // namespace регистрации/вызова, -1 = нет
    bool        _privileged = false;

    // Режимы
    uint8_t     _mode = CORE_MODE_INIT;
    bool        _safe = false;        // последнее опубликованное system.safe
    bool        _idle = false;        // последнее опубликованное system.idle
    uint32_t    _modeSinceMs = 0;
    uint32_t    _opTimeoutMs = 0;     // абсолютный таймаут длительной операции
    bool        _opHasTimeout = false;
    uint8_t     _opPrio = 50;
    uint8_t     _modePrio = 50;
    char        _modeOwner[CORE_STATE_MODE_OWNER_LEN] = { 0 };
    uint8_t     _modeDepth = 0;
    bool        _bootNormalDone = false;

    // Пул строк ENUM (фикс. 24 байта на строку).
    char        _enumPool[CORE_STATE_ENUM_POOL_SLOTS][CORE_STATE_ENUM_STR_LEN];
    uint32_t    _enumSlotUsed = 0;

    // Глобальный busy: короткая критическая секция, без String/логов внутри.
    struct BusyLease {
        bool     active = false;
        char     owner[CORE_STATE_BUSY_OWNER_LEN] = { 0 };
        uint8_t  depth = 0;
        uint32_t leaseMs = 0;
        uint32_t deadlineMs = 0;
    };
#if defined(ESP32)
    portMUX_TYPE _busyMux = portMUX_INITIALIZER_UNLOCKED;
#endif
    BusyLease    _busy;
    uint32_t     _busyGen = 0;
    uint32_t     _busyPublishedGen = 0;
    bool         _busyPublishedActive = false;
    char         _busyPublishedOwner[CORE_STATE_BUSY_OWNER_LEN] = { 0 };
    bool         _busyExpireLogPending = false;
    char         _busyExpiredOwner[CORE_STATE_BUSY_OWNER_LEN] = { 0 };

    // Конфиг
    uint32_t    _testTimeoutMs = 1800000UL;   // 30 мин
    uint32_t    _opMaxTimeoutMs = 1800000UL;  // 30 мин
};

extern CLASS_CORE_STATE core_state;

#endif // _CORE_STATE_H
