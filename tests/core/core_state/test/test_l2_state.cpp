#include "override_prelude.h"

#include "../../../../src/core_json/core_json.cpp"
#include "../../../../src/core_json/core_json_engine.cpp"
#include "../../../../src/core_state/core_state_engine.cpp"
#include "../../../../src/core_state/common_module.cpp"
#include "../../../../src/core_state/core_state.cpp"

#include <unity.h>

// ============================================================
// Тестовый доступ к protected-полям
// ============================================================
class TestState : public CLASS_CORE_STATE {
public:
    using CLASS_CORE_STATE::_resCount;
    using CLASS_CORE_STATE::_nsCount;
    using CLASS_CORE_STATE::_async;
    using CLASS_CORE_STATE::_res;
};

// ============================================================
// Колбэки-шпионы
// ============================================================
struct Spy {
    int  calls = 0;
    int  lastRc = -999;
    int  lastArgc = 0;
    BusValue lastVal;
};

static int onEvtCb(void* user, int argc, const BusValue* argv, BusValue&) {
    Spy* s = (Spy*)user;
    s->calls++;
    s->lastArgc = argc;
    if (argc > 1) s->lastVal = argv[1];
    return 0;
}

static int echoCb(void* user, int argc, const BusValue* argv, BusValue& result) {
    (void)user; (void)argc; (void)argv;
    result = BusValue::i32(42);
    return 0;
}

static uint32_t g_asyncHandle = 0;
static int asyncStart(void* user, uint32_t handle, int argc, const BusValue* argv) {
    (void)user; (void)argc; (void)argv;
    g_asyncHandle = handle;
    return BUS_OK;
}
static int asyncStartBusy(void*, uint32_t, int, const BusValue*) { return BUS_ERR_BUSY; }

static int asyncDoneCb(void* user, int argc, const BusValue* argv, BusValue&) {
    Spy* s = (Spy*)user;
    s->calls++;
    s->lastArgc = argc;
    if (argc > 0) s->lastRc = argv[0].i;
    return 0;
}

// ============================================================
// Шпионы сохранения режима
// ============================================================
static TestState* g_modeSt = nullptr;
static int g_modeWriteCalls = 0;
static int g_modeSaveCalls = 0;
static int g_paramSaveCalls = 0;

static int modeWriteCb(void* user, int argc, const BusValue* argv, BusValue&) {
    g_modeWriteCalls++;
    const char* ns = (const char*)user;
    if (g_modeSt != nullptr && ns != nullptr && argc > 0) {
        char full[CORE_STATE_NAME_LEN];
        snprintf(full, sizeof(full), "%s.mode", ns);
        g_modeSt->signal(full, BusValue::en(argv[0].i));
    }
    return BUS_OK;
}

static int modeSaveCb(void*, int, const BusValue*, BusValue&) {
    g_modeSaveCalls++;
    return BUS_OK;
}

static int paramSaveCb(void*, int, const BusValue*, BusValue&) {
    g_paramSaveCalls++;
    return BUS_OK;
}

void setUp(void) {
    mockMillisSet(0);
    g_asyncHandle = 0;
    g_modeSt = nullptr;
    g_modeWriteCalls = 0;
    g_modeSaveCalls = 0;
    g_paramSaveCalls = 0;
}
void tearDown(void) {}

// ============================================================
// Регистрация и namespace
// ============================================================
static void test_register_and_namespace(void) {
    TestState st;
    st.setNamespace("sys1");
    TEST_ASSERT_TRUE(st.regState("a", BusValue::BOOL, "d", true));
    TEST_ASSERT_TRUE(st.has("sys1.a"));
    TEST_ASSERT_FALSE(st.has("a"));
}

static void test_reg_state_as_full_name(void) {
    TestState st;
    TEST_ASSERT_TRUE(st.regStateAs("ns.fld", BusValue::I32, "d", true));
    TEST_ASSERT_TRUE(st.has("ns.fld"));
    TEST_ASSERT_EQUAL_INT32(0, st.getInt("ns.fld"));
}

static void test_namespace_no_leak(void) {
    TestState st;
    st.setNamespace("nsA");
    st.regState("x", BusValue::I32, "d", true);
    st.clearNamespace();
    st.setNamespace("nsB");
    st.regState("x", BusValue::I32, "d", true);
    TEST_ASSERT_TRUE(st.has("nsA.x"));
    TEST_ASSERT_TRUE(st.has("nsB.x"));
}

static void test_resource_limit(void) {
    TestState st;
    st.setNamespace("lim");
    int ok = 0;
    for (int i = 0; i < CORE_STATE_MAX_RES + 20; i++) {
        char nm[24];
        snprintf(nm, sizeof(nm), "r%d", i);
        if (st.regState(nm, BusValue::I32, "d", true)) ok++;
    }
    TEST_ASSERT_EQUAL_INT(CORE_STATE_MAX_RES, ok);
}

static void test_namespace_limit(void) {
    TestState st;
    int ok = 0;
    for (int i = 0; i < CORE_STATE_MAX_NS + 5; i++) {
        char nm[24];
        snprintf(nm, sizeof(nm), "ns%d", i);
        st.setNamespace(nm);
        if (st.regState("x", BusValue::I32, "d", true)) ok++;
        st.clearNamespace();
    }
    // Движок ограничивает ЧИСЛО namespace (16). Сверх лимита setNamespace
    // оставляет _currentNs = -1, и regState регистрирует ресурс без префикса
    // (наблюдаемое поведение; вынесено в REPORT как кандидат на правку прод-кода).
    TEST_ASSERT_EQUAL_INT(CORE_STATE_MAX_NS, st._nsCount);
    TEST_ASSERT_TRUE(ok >= CORE_STATE_MAX_NS);
}

// ============================================================
// Типы и enum
// ============================================================
static void test_enum_validation(void) {
    TestState st;
    static const char* vals[] = { "off", "auto", "macro" };
    st.setNamespace("m");
    TEST_ASSERT_TRUE(st.regEnum("mode", 3, vals, "mode"));
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.setInt("m.mode", 2));
    TEST_ASSERT_EQUAL_INT32(2, st.getInt("m.mode"));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_VALUE, st.setInt("m.mode", 3));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_VALUE, st.setInt("m.mode", -1));
}

static void test_type_coercion(void) {
    TestState st;
    st.setNamespace("c");
    st.regState("b", BusValue::BOOL, "d", true);
    st.regState("s", BusValue::STR, "d", true);
    st.setInt("c.b", 5);
    TEST_ASSERT_TRUE(st.getBool("c.b"));
    st.setInt("c.s", 123);
    TEST_ASSERT_EQUAL_STRING("123", st.getStr("c.s").c_str());
}

// ============================================================
// Коды возврата
// ============================================================
static void test_error_codes(void) {
    TestState st;
    st.setNamespace("e");
    BusValue out;

    TEST_ASSERT_EQUAL_INT(BUS_ERR_NOT_FOUND, st.setInt("e.nope", 1));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_NOT_FOUND, st.call("e.nope", 0, nullptr, out));

    st.regState("ro", BusValue::I32, "d", false);
    TEST_ASSERT_EQUAL_INT(BUS_ERR_READONLY, st.setInt("e.ro", 1));

    st.regEvent("evt", "d");
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_TYPE, st.setInt("e.evt", 1));

    st.regFunc("fn", "->", "d", echoCb, nullptr);
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.call("e.fn", 0, nullptr, out));
    TEST_ASSERT_EQUAL_INT32(42, out.i);

    st.regFuncAsync("afn", "->", "d", asyncStart, nullptr, 10000);
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_TYPE, st.call("e.afn", 0, nullptr, out));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_TYPE, st.call_async("e.fn", nullptr, nullptr, 0, nullptr));

    BusValue big[CORE_STATE_MAX_ARGS + 1];
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_ARGC, st.call("e.fn", CORE_STATE_MAX_ARGS + 1, big, out));
}

// ============================================================
// События
// ============================================================
static void test_events_dispatch(void) {
    TestState st;
    Spy spy;
    uint32_t h = st.on("myevt", onEvtCb, &spy);
    TEST_ASSERT_TRUE(h != 0);
    st.emit("myevt", BusValue::bo(true));
    st.loop();
    TEST_ASSERT_EQUAL_INT(1, spy.calls);
    TEST_ASSERT_EQUAL_INT(2, spy.lastArgc);
    TEST_ASSERT_TRUE(spy.lastVal.b);
}

static void test_event_off(void) {
    TestState st;
    Spy spy;
    uint32_t h = st.on("myevt", onEvtCb, &spy);
    st.off(h);
    st.emit("myevt");
    st.loop();
    TEST_ASSERT_EQUAL_INT(0, spy.calls);
}

static void test_event_queue_overflow(void) {
    TestState st;
    Spy spy;
    st.on("q", onEvtCb, &spy);
    for (int i = 0; i < CORE_STATE_EV_QUEUE + 10; i++) { st.emit("q"); }
    st.loop();
    // Больше ёмкости очереди обработать нельзя — дроп без падения.
    TEST_ASSERT_EQUAL_INT(CORE_STATE_EV_QUEUE, spy.calls);
}

static void test_signal_ignores_readonly(void) {
    TestState st;
    st.setNamespace("sg");
    st.regState("ro", BusValue::I32, "d", false);
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.signal("sg.ro", BusValue::i32(7)));
    TEST_ASSERT_EQUAL_INT32(7, st.getInt("sg.ro"));
}

// ============================================================
// Async
// ============================================================
static void test_async_complete(void) {
    TestState st;
    Spy spy;
    st.setNamespace("a");
    st.regFuncAsync("go", "->", "d", asyncStart, nullptr, 10000);
    int rc = st.call_async("a.go", asyncDoneCb, &spy, 0, nullptr);
    TEST_ASSERT_EQUAL_INT(BUS_OK, rc);
    TEST_ASSERT_TRUE(g_asyncHandle != 0);
    st.asyncComplete(g_asyncHandle, BUS_OK, BusValue::i32(5));
    st.loop();
    TEST_ASSERT_EQUAL_INT(1, spy.calls);
    TEST_ASSERT_EQUAL_INT(BUS_OK, spy.lastRc);
}

static void test_async_timeout(void) {
    TestState st;
    Spy spy;
    st.setNamespace("a");
    st.regFuncAsync("go", "->", "d", asyncStart, nullptr, 10000);
    st.call_async("a.go", asyncDoneCb, &spy, 0, nullptr);
    mockMillisAdvance(10001);
    st.loop();
    TEST_ASSERT_EQUAL_INT(1, spy.calls);
    TEST_ASSERT_EQUAL_INT(BUS_ERR_TIMEOUT, spy.lastRc);
}

static void test_async_per_owner_limit(void) {
    TestState st;
    st.setNamespace("a");
    st.regFuncAsync("go", "->", "d", asyncStart, nullptr, 100000);
    int token = 0;
    st.setAsyncOwner(&token);
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.call_async("a.go", nullptr, nullptr, 0, nullptr));
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.call_async("a.go", nullptr, nullptr, 0, nullptr));
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.call_async("a.go", nullptr, nullptr, 0, nullptr));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY, st.call_async("a.go", nullptr, nullptr, 0, nullptr));
    st.asyncCancelFor(&token);
    st.setAsyncOwner(nullptr);
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.call_async("a.go", nullptr, nullptr, 0, nullptr));
}

static void test_async_start_failure_releases_slot(void) {
    TestState st;
    st.setNamespace("a");
    st.regFuncAsync("busy", "->", "d", asyncStartBusy, nullptr, 10000);
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY, st.call_async("a.busy", nullptr, nullptr, 0, nullptr));
    // Слот не должен остаться занятым: следующий вызов снова доходит до функции.
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY, st.call_async("a.busy", nullptr, nullptr, 0, nullptr));
}

// ============================================================
// Режимы
// ============================================================
static void test_modes_basic(void) {
    TestState st;
    st.setMode(CORE_MODE_NORMAL);
    TEST_ASSERT_EQUAL_INT(CORE_MODE_NORMAL, st.getMode());
    st.setMode(CORE_MODE_TEST);
    TEST_ASSERT_EQUAL_INT(CORE_MODE_TEST, st.getMode());
}

static void test_mode_busy_conflicts(void) {
    TestState st;
    st.setMode(CORE_MODE_TEST);
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY, st.requestMode(CORE_MODE_OTA));
    st.setMode(CORE_MODE_OTA);
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY, st.requestMode(CORE_MODE_TEST));
}

static void test_mode_prio(void) {
    TestState st;
    st.setMode(CORE_MODE_NORMAL);
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.requestMode(CORE_MODE_OTA, 60, "ota"));
    // Без вытеснения: даже больший prio другого владельца → BUSY.
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY, st.requestMode(CORE_MODE_FS_UPDATE, 80, "fs"));
    TEST_ASSERT_EQUAL_INT(CORE_MODE_OTA, st.getMode());
    TEST_ASSERT_EQUAL_STRING("ota", st.modeOwner().c_str());
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.releaseMode("ota"));
    TEST_ASSERT_EQUAL_INT(CORE_MODE_NORMAL, st.getMode());
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.requestMode(CORE_MODE_FS_UPDATE, 80, "fs"));
    TEST_ASSERT_EQUAL_INT(CORE_MODE_FS_UPDATE, st.getMode());
}

static void test_mode_owner_depth_and_release(void) {
    TestState st;
    st.setMode(CORE_MODE_NORMAL);
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.requestMode(CORE_MODE_OTA, 70, "ota"));
    TEST_ASSERT_TRUE(st.isModeOwner("ota"));
    TEST_ASSERT_FALSE(st.isModeOwner("prog"));
    // Повторный запрос тем же владельцем того же режима — depth++.
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.requestMode(CORE_MODE_OTA, 70, "ota"));
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.releaseMode("ota"));
    TEST_ASSERT_EQUAL_INT(CORE_MODE_OTA, st.getMode());
    TEST_ASSERT_TRUE(st.isModeOwner("ota"));
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.releaseMode("ota"));
    TEST_ASSERT_EQUAL_INT(CORE_MODE_NORMAL, st.getMode());
    TEST_ASSERT_FALSE(st.isModeOwner("ota"));
    TEST_ASSERT_EQUAL_STRING("", st.modeOwner().c_str());

    // Чужой release — no-op; пустой/некорректный — ошибка аргумента.
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.releaseMode("prog"));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_VALUE, st.releaseMode(nullptr));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_VALUE, st.releaseMode(""));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_VALUE, st.requestMode(CORE_MODE_OTA, 70, nullptr));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_VALUE, st.requestMode(CORE_MODE_OTA, 70, ""));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_VALUE, st.requestMode(CORE_MODE_INIT, 10, "x"));

    // Тот же владелец не может сменить режим без release; другой long — BUSY.
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.requestMode(CORE_MODE_OTA, 70, "ota"));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY, st.requestMode(CORE_MODE_FS_UPDATE, 60, "ota"));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY, st.requestMode(CORE_MODE_PROG, 80, "prog"));
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.releaseMode("ota"));
    // Принудительный setMode сбрасывает владельца.
    st.setMode(CORE_MODE_PROG);
    TEST_ASSERT_EQUAL_STRING("", st.modeOwner().c_str());
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY, st.requestMode(CORE_MODE_OTA, 70, "ota"));
}

static void test_mode_test_owner_rules(void) {
    TestState st;
    st.setMode(CORE_MODE_NORMAL);
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.requestMode(CORE_MODE_TEST, 100, "manual"));
    TEST_ASSERT_TRUE(st.isModeOwner("manual"));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY, st.requestMode(CORE_MODE_OTA, 70, "ota"));
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.releaseMode("manual"));
    TEST_ASSERT_EQUAL_INT(CORE_MODE_NORMAL, st.getMode());

    TEST_ASSERT_EQUAL_INT(BUS_OK, st.requestMode(CORE_MODE_OTA, 70, "ota"));
    // manual не может прервать/снять чужой long-режим.
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY, st.requestMode(CORE_MODE_NORMAL, 50, "manual"));
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.requestMode(CORE_MODE_NORMAL, 0, "ota"));
    TEST_ASSERT_EQUAL_INT(CORE_MODE_NORMAL, st.getMode());
}

static void test_mode_timeout_owner(void) {
    TestState st;
    st.setMode(CORE_MODE_NORMAL);
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.requestMode(CORE_MODE_OTA, 70, "ota"));
    mockMillisAdvance(1800001);
    st.loop();
    TEST_ASSERT_EQUAL_INT(CORE_MODE_NORMAL, st.getMode());
    TEST_ASSERT_FALSE(st.isModeOwner("ota"));
    TEST_ASSERT_EQUAL_STRING("", st.modeOwner().c_str());
}

static void test_mode_init_to_normal_and_flags(void) {
    TestState st;
    st.register_resources();
    st.regStateAs("system.safe", BusValue::BOOL, "safe", false);
    st.regStateAs("system.idle", BusValue::BOOL, "idle", false);
    TEST_ASSERT_EQUAL_INT(CORE_MODE_INIT, st.getMode());
    TEST_ASSERT_FALSE(st.getBool("system.safe"));
    TEST_ASSERT_FALSE(st.getBool("system.idle"));

    st.loop();  // первый тик: init -> normal, safe/idle -> true
    TEST_ASSERT_EQUAL_INT(CORE_MODE_NORMAL, st.getMode());
    TEST_ASSERT_EQUAL_INT(CORE_MODE_NORMAL, st.getInt("system.mode", -1));
    TEST_ASSERT_TRUE(st.getBool("system.safe"));
    TEST_ASSERT_TRUE(st.getBool("system.idle"));

    // Длительная операция: safe=no, idle=no (сразу при смене режима, даже до loop()).
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.requestMode(CORE_MODE_OTA, 70, "ota"));
    TEST_ASSERT_FALSE(st.getBool("system.safe"));
    TEST_ASSERT_FALSE(st.getBool("system.idle"));
    st.loop();
    TEST_ASSERT_FALSE(st.getBool("system.safe"));
    TEST_ASSERT_FALSE(st.getBool("system.idle"));

    TEST_ASSERT_EQUAL_INT(BUS_OK, st.releaseMode("ota"));
    TEST_ASSERT_TRUE(st.getBool("system.safe"));
    TEST_ASSERT_TRUE(st.getBool("system.idle"));
    st.loop();
    TEST_ASSERT_TRUE(st.getBool("system.safe"));
    TEST_ASSERT_TRUE(st.getBool("system.idle"));

    // Обычный режим + busy: safe=yes, idle=no.
    TEST_ASSERT_TRUE(st.busyAcquire("ring", 1000));
    st.loop();
    TEST_ASSERT_TRUE(st.getBool("system.safe"));
    TEST_ASSERT_FALSE(st.getBool("system.idle"));
    TEST_ASSERT_TRUE(st.busyRelease("ring"));
    st.loop();
    TEST_ASSERT_TRUE(st.getBool("system.idle"));
}

static void test_mode_timeout(void) {
    TestState st;
    st.setMode(CORE_MODE_TEST);
    mockMillisAdvance(1800001);
    st.loop();
    TEST_ASSERT_EQUAL_INT(CORE_MODE_NORMAL, st.getMode());
}

static void setupModeNamespace(TestState& st, const char* ns, bool withSaveMode) {
    static const char* vals[] = { "off", "auto", "macro" };
    st.setNamespace(ns);
    st.regEnum("mode", 3, vals, "mode");
    st.regFunc("mode", "i->", "mode", modeWriteCb, (void*)ns);
    st.regFunc("save", "->", "save", paramSaveCb, nullptr);
    if (withSaveMode) {
        st.regFunc("save_mode", "->", "save mode", modeSaveCb, nullptr);
    }
    st.clearNamespace();
}

static void test_module_mode_saves_only_mode(void) {
    TestState st;
    g_modeSt = &st;
    setupModeNamespace(st, "dev", true);

    TEST_ASSERT_EQUAL_INT(BUS_OK, st.moduleMode("dev", 2));
    TEST_ASSERT_EQUAL_INT(1, g_modeWriteCalls);
    TEST_ASSERT_EQUAL_INT(1, g_modeSaveCalls);
    TEST_ASSERT_EQUAL_INT(0, g_paramSaveCalls);
    TEST_ASSERT_EQUAL_INT(2, st.getInt("dev.mode"));

    // Повторная установка того же режима не должна трогать flash.
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.mode("dev", 2));
    TEST_ASSERT_EQUAL_INT(1, g_modeWriteCalls);
    TEST_ASSERT_EQUAL_INT(1, g_modeSaveCalls);

    TEST_ASSERT_EQUAL_INT(BUS_ERR_BAD_VALUE, st.mode("dev", 3));
    TEST_ASSERT_EQUAL_INT(1, g_modeWriteCalls);
    TEST_ASSERT_EQUAL_INT(1, g_modeSaveCalls);
}

static void test_apply_value_mode_saves_only_mode(void) {
    TestState st;
    g_modeSt = &st;
    setupModeNamespace(st, "dev", true);

    TEST_ASSERT_EQUAL_INT(BUS_OK, st.applyValue("dev.mode", BusValue::en(1)));
    TEST_ASSERT_EQUAL_INT(1, g_modeSaveCalls);
    TEST_ASSERT_EQUAL_INT(0, g_paramSaveCalls);

    TEST_ASSERT_EQUAL_INT(BUS_OK, st.applyValue("dev.mode", BusValue::en(1)));
    TEST_ASSERT_EQUAL_INT(1, g_modeSaveCalls);
}

static void test_module_mode_without_save_mode(void) {
    TestState st;
    g_modeSt = &st;
    setupModeNamespace(st, "dev", false);

    TEST_ASSERT_EQUAL_INT(BUS_OK, st.mode("dev", 1));
    TEST_ASSERT_EQUAL_INT(1, g_modeWriteCalls);
    TEST_ASSERT_EQUAL_INT(0, g_modeSaveCalls);
    TEST_ASSERT_EQUAL_INT(1, st.getInt("dev.mode"));
}

static void test_system_mode_not_persisted(void) {
    TestState st;
    g_modeSt = &st;
    setupModeNamespace(st, "system", true);

    TEST_ASSERT_EQUAL_INT(BUS_OK, st.mode("system", 1));
    TEST_ASSERT_EQUAL_INT(1, g_modeWriteCalls);
    TEST_ASSERT_EQUAL_INT(0, g_modeSaveCalls);
}

static void test_system_mode_resource_sync(void) {
    TestState st;
    st.register_resources();
    TEST_ASSERT_EQUAL_INT(CORE_MODE_INIT, st.getInt("system.mode", -1));
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.setMode(CORE_MODE_NORMAL));
    TEST_ASSERT_EQUAL_INT(CORE_MODE_NORMAL, st.getInt("system.mode", -1));
    TEST_ASSERT_EQUAL_STRING("normal",
        st.enumNameByIndex("system.mode", st.getInt("system.mode", -1)));
}

static void test_enum_pool_copy_and_limits(void) {
    TestState st;
    static char v1[3][CORE_STATE_ENUM_STR_LEN] = { "one", "two", "three" };
    const char* ptrs[3] = { v1[0], v1[1], v1[2] };
    st.setNamespace("p");
    TEST_ASSERT_TRUE(st.regEnum("e", 3, ptrs, "e"));
    // Имена скопированы в пул core_state: изменение источника не влияет.
    strncpy(v1[0], "XXX", CORE_STATE_ENUM_STR_LEN);
    TEST_ASSERT_EQUAL_STRING("one", st.enumNameByIndex("p.e", 0));
    TEST_ASSERT_EQUAL_INT(1, st.enumIndexByName("p.e", "two"));
    BusResInfo info;
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.info("p.e", info));
    TEST_ASSERT_EQUAL_STRING("three", info.enumVals[2]);

    // Пустой/слишком длинный список: отказ, enumCount=0.
    TEST_ASSERT_TRUE(st.regEnum("empty", 0, nullptr, "empty"));
    TEST_ASSERT_EQUAL_INT(-1, st.enumIndexByName("p.empty", "x"));
    TEST_ASSERT_TRUE(st.enumNameByIndex("p.empty", 0) == nullptr);

    static char longName[CORE_STATE_ENUM_STR_LEN + 1];
    memset(longName, 'a', CORE_STATE_ENUM_STR_LEN);
    longName[CORE_STATE_ENUM_STR_LEN] = 0;
    const char* bad[1] = { longName };
    TEST_ASSERT_FALSE(st.regEnum("bad", 1, bad, "bad"));
    TEST_ASSERT_TRUE(st.enumNameByIndex("p.bad", 0) == nullptr);

    static char maxName[CORE_STATE_ENUM_STR_LEN];
    memset(maxName, 'b', CORE_STATE_ENUM_STR_LEN - 1);
    maxName[CORE_STATE_ENUM_STR_LEN - 1] = 0;
    const char* ok1[1] = { maxName };
    TEST_ASSERT_TRUE(st.regEnum("max", 1, ok1, "max"));
    TEST_ASSERT_EQUAL_STRING(maxName, st.enumNameByIndex("p.max", 0));

    // Точное заполнение пула 32 слотами и отказ на 33-м (отдельный экземпляр).
    TestState st2;
    static const char* names[8] = { "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7" };
    st2.setNamespace("p");
    char nm[8];
    for (int r = 0; r < 4; r++) {
        snprintf(nm, sizeof(nm), "f%d", r);
        TEST_ASSERT_TRUE(st2.regEnum(nm, 8, names, "fill"));
    }
    TEST_ASSERT_FALSE(st2.regEnum("over", 1, names, "over"));
    // Повторная регистрация существующего освобождает его слоты.
    TEST_ASSERT_TRUE(st2.regEnum("f0", 2, names, "refill"));
    TEST_ASSERT_EQUAL_INT(1, st2.enumIndexByName("p.f0", "v1"));
    TEST_ASSERT_TRUE(st2.regEnum("f0", 0, nullptr, "cleared"));
    TEST_ASSERT_TRUE(st2.enumNameByIndex("p.f0", 0) == nullptr);
}

static void test_async_mode_rejected(void) {
    TestState st;
    static const char* vals[] = { "off", "auto", "macro" };
    st.setNamespace("am");
    TEST_ASSERT_TRUE(st.regEnum("mode", 3, vals, "mode"));
    // .mode только sync: async write-функция отклоняется на регистрации.
    TEST_ASSERT_FALSE(st.regFuncAsync("mode", "i->", "mode", asyncStart, nullptr, 10000));
    // Защитная проверка applyValue для принудительно проставленной async-функции.
    int idx = -1;
    for (uint16_t i = 0; i < st._resCount; i++) {
        if (strcmp(st._res[i].name, "am.mode") == 0) { idx = (int)i; break; }
    }
    TEST_ASSERT_TRUE(idx >= 0);
    st._res[idx].isFunc = true;
    st._res[idx].async = true;
    st._res[idx].field[0] = 'm'; st._res[idx].field[1] = 'o';
    st._res[idx].field[2] = 'd'; st._res[idx].field[3] = 'e'; st._res[idx].field[4] = 0;
    TEST_ASSERT_EQUAL_INT(BUS_ERR_NOT_SUPPORTED,
        st.applyValue("am.mode", BusValue::en(1)));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_NOT_SUPPORTED, st.mode("am", 2));
    st.clearNamespace();
}

static void test_system_mode_apply_routes_request(void) {
    TestState st;
    st.register_resources();
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.applyValue("system.mode", BusValue::en(CORE_MODE_OTA)));
    TEST_ASSERT_EQUAL_INT(CORE_MODE_OTA, st.getMode());
    TEST_ASSERT_EQUAL_INT(CORE_MODE_OTA, st.getInt("system.mode", -1));

    // Приоритетный арбитраж действует и при записи через шину.
    TEST_ASSERT_EQUAL_INT(BUS_ERR_BUSY,
        st.applyValue("system.mode", BusValue::en(CORE_MODE_TEST)));
    TEST_ASSERT_EQUAL_INT(CORE_MODE_OTA, st.getMode());
    TEST_ASSERT_EQUAL_INT(CORE_MODE_OTA, st.getInt("system.mode", -1));

    TEST_ASSERT_EQUAL_INT(BUS_OK, st.applyValue("system.mode", BusValue::en(CORE_MODE_NORMAL)));
    TEST_ASSERT_EQUAL_INT(CORE_MODE_NORMAL, st.getMode());
}

// ============================================================
// Глобальный busy (аренда с продлением)
// ============================================================
static void test_busy_acquire_release(void) {
    TestState st;
    TEST_ASSERT_FALSE(st.isBusy());
    TEST_ASSERT_TRUE(st.busyAcquire("ring", 1000));
    TEST_ASSERT_TRUE(st.isBusy());
    TEST_ASSERT_TRUE(st.isBusyOwner("ring"));
    TEST_ASSERT_EQUAL_STRING("ring", st.busyOwner().c_str());
    TEST_ASSERT_TRUE(st.busyRelease("ring"));
    TEST_ASSERT_FALSE(st.isBusy());
    TEST_ASSERT_EQUAL_STRING("", st.busyOwner().c_str());

    // Некорректные аргументы.
    TEST_ASSERT_FALSE(st.busyAcquire(nullptr, 1000));
    TEST_ASSERT_FALSE(st.busyAcquire("", 1000));
    TEST_ASSERT_FALSE(st.busyAcquire("ring", 0));
    TEST_ASSERT_FALSE(st.busyAcquire("toolongowner12345", 1000));
}

static void test_busy_foreign_and_nested(void) {
    TestState st;
    TEST_ASSERT_TRUE(st.busyAcquire("ring", 1000));
    // Чужой захват/освобождение/продление не влияют на аренду.
    TEST_ASSERT_FALSE(st.busyAcquire("prog", 1000));
    TEST_ASSERT_FALSE(st.busyRelease("prog"));
    TEST_ASSERT_FALSE(st.busyRenew("prog"));
    TEST_ASSERT_TRUE(st.isBusyOwner("ring"));

    // Вложенный захват тем же владельцем.
    TEST_ASSERT_TRUE(st.busyAcquire("ring", 1000));
    TEST_ASSERT_TRUE(st.busyRelease("ring"));
    TEST_ASSERT_TRUE(st.isBusyOwner("ring"));
    TEST_ASSERT_TRUE(st.busyRelease("ring"));
    TEST_ASSERT_FALSE(st.isBusy());
    // Лишний release.
    TEST_ASSERT_FALSE(st.busyRelease("ring"));
}

static void test_busy_transfer(void) {
    TestState st;
    TEST_ASSERT_FALSE(st.busyTransfer("progclient", "prog", 1000));
    TEST_ASSERT_TRUE(st.busyAcquire("progclient", 1000));
    // При depth > 1 передача запрещена.
    TEST_ASSERT_TRUE(st.busyAcquire("progclient", 1000));
    TEST_ASSERT_FALSE(st.busyTransfer("progclient", "prog", 1000));
    TEST_ASSERT_TRUE(st.busyRelease("progclient"));
    // Не тот владелец.
    TEST_ASSERT_FALSE(st.busyTransfer("ring", "prog", 1000));
    // Успешная передача без освобождения.
    TEST_ASSERT_TRUE(st.busyTransfer("progclient", "prog", 1000));
    TEST_ASSERT_TRUE(st.isBusy());
    TEST_ASSERT_TRUE(st.isBusyOwner("prog"));
    TEST_ASSERT_FALSE(st.busyRelease("progclient"));
    TEST_ASSERT_TRUE(st.busyRelease("prog"));
    TEST_ASSERT_FALSE(st.isBusy());
}

static void test_busy_renew_and_expire(void) {
    TestState st;
    TEST_ASSERT_TRUE(st.busyAcquire("otaclient", 1000));
    mockMillisAdvance(800);
    TEST_ASSERT_TRUE(st.busyRenew("otaclient"));
    mockMillisAdvance(800);
    // Без продления аренда истекла бы на 1000 мс.
    TEST_ASSERT_TRUE(st.isBusyOwner("otaclient"));
    mockMillisAdvance(201);
    // Просрочка снимается лениво в API.
    TEST_ASSERT_FALSE(st.isBusy());
    TEST_ASSERT_FALSE(st.busyRenew("otaclient"));
    TEST_ASSERT_TRUE(st.busyAcquire("ring", 1000));
}

static void test_busy_millis_wrap(void) {
    TestState st;
    mockMillisSet(0xFFFFFF00u);
    TEST_ASSERT_TRUE(st.busyAcquire("ring", 500));
    mockMillisAdvance(400);
    TEST_ASSERT_TRUE(st.isBusyOwner("ring"));
    mockMillisAdvance(200);
    TEST_ASSERT_FALSE(st.isBusy());
}

static void test_busy_resources_and_event(void) {
    TestState st;
    st.register_resources();
    // Начальные значения read-only ресурсов.
    TEST_ASSERT_TRUE(st.has("system.busy"));
    TEST_ASSERT_TRUE(st.has("system.busy_owner"));
    TEST_ASSERT_FALSE(st.getBool("system.busy", true));
    TEST_ASSERT_EQUAL_STRING("", st.getStr("system.busy_owner", "x").c_str());
    TEST_ASSERT_EQUAL_INT(BUS_ERR_READONLY, st.setBool("system.busy", true));
    TEST_ASSERT_EQUAL_INT(BUS_ERR_READONLY, st.setStr("system.busy_owner", "q"));

    Spy spy;
    st.on("system.busy_changed", onEvtCb, &spy);

    // API не публикует ресурсы/события — только loop().
    TEST_ASSERT_TRUE(st.busyAcquire("ring", 1000));
    TEST_ASSERT_FALSE(st.getBool("system.busy"));
    TEST_ASSERT_EQUAL_INT(0, spy.calls);
    st.loop();
    TEST_ASSERT_TRUE(st.getBool("system.busy"));
    TEST_ASSERT_EQUAL_STRING("ring", st.getStr("system.busy_owner").c_str());
    TEST_ASSERT_EQUAL_INT(1, spy.calls);
    TEST_ASSERT_EQUAL_STRING("ring", spy.lastVal.s.c_str());

    // Повторный loop() без изменения аренды не дублирует событие.
    st.loop();
    TEST_ASSERT_EQUAL_INT(1, spy.calls);

    // Освобождение публикуется на следующем loop().
    TEST_ASSERT_TRUE(st.busyRelease("ring"));
    TEST_ASSERT_TRUE(st.getBool("system.busy"));
    st.loop();
    TEST_ASSERT_FALSE(st.getBool("system.busy"));
    TEST_ASSERT_EQUAL_STRING("", st.getStr("system.busy_owner").c_str());
    TEST_ASSERT_EQUAL_INT(2, spy.calls);
    TEST_ASSERT_EQUAL_STRING("", spy.lastVal.s.c_str());

    // Захват и освобождение между итерациями loop() не дают события.
    TEST_ASSERT_TRUE(st.busyAcquire("udp", 1000));
    TEST_ASSERT_TRUE(st.busyRelease("udp"));
    st.loop();
    TEST_ASSERT_EQUAL_INT(2, spy.calls);
    TEST_ASSERT_FALSE(st.getBool("system.busy"));
}

static void test_busy_expire_via_loop(void) {
    TestState st;
    st.register_resources();
    Spy spy;
    st.on("system.busy_changed", onEvtCb, &spy);
    TEST_ASSERT_TRUE(st.busyAcquire("prog", 500));
    st.loop();
    TEST_ASSERT_EQUAL_INT(1, spy.calls);

    mockMillisAdvance(501);
    st.loop();
    TEST_ASSERT_FALSE(st.getBool("system.busy"));
    TEST_ASSERT_EQUAL_STRING("", st.getStr("system.busy_owner").c_str());
    TEST_ASSERT_EQUAL_INT(2, spy.calls);
}

// ============================================================
// Каталог
// ============================================================
static void test_catalog(void) {
    TestState st;
    st.setNamespace("cat");
    st.regState("v", BusValue::I32, "value", true);
    static const char* modes[] = { "off", "auto", "macro" };
    st.regEnum("mode", 3, modes, "mode");
    st.regFunc("f", "->", "func", echoCb, nullptr);
    st.regEvent("e", "evt");
    TEST_ASSERT_EQUAL_INT(BUS_OK, st.setInt("cat.mode", 1));

    JsonDocument doc;
    st.catalogToJson(doc);
    JsonArray arr = doc["resources"].as<JsonArray>();
    TEST_ASSERT_EQUAL_INT(4, (int)arr.size());
    TEST_ASSERT_TRUE(doc["features"].is<JsonObject>());

    JsonVariant mode;
    for (JsonVariant o : arr) {
        if (o["full"] == "cat.mode") { mode = o; break; }
    }
    TEST_ASSERT_FALSE(mode.isNull());
    TEST_ASSERT_EQUAL_INT(1, (int)mode["value"]);
    TEST_ASSERT_EQUAL_STRING("auto", mode["valueName"].as<const char*>());
}

static void test_value_to_kind(void) {
    TestState st;
    BusValue b = st.valueToKind(BusValue::i32(1), BusValue::BOOL);
    TEST_ASSERT_EQUAL_INT(BusValue::BOOL, b.kind);
    TEST_ASSERT_TRUE(b.b);
}

int main(int, char**) {
    UNITY_BEGIN();

    RUN_TEST(test_register_and_namespace);
    RUN_TEST(test_reg_state_as_full_name);
    RUN_TEST(test_namespace_no_leak);
    RUN_TEST(test_resource_limit);
    RUN_TEST(test_namespace_limit);

    RUN_TEST(test_enum_validation);
    RUN_TEST(test_type_coercion);

    RUN_TEST(test_error_codes);

    RUN_TEST(test_events_dispatch);
    RUN_TEST(test_event_off);
    RUN_TEST(test_event_queue_overflow);
    RUN_TEST(test_signal_ignores_readonly);

    RUN_TEST(test_async_complete);
    RUN_TEST(test_async_timeout);
    RUN_TEST(test_async_per_owner_limit);
    RUN_TEST(test_async_start_failure_releases_slot);

    RUN_TEST(test_enum_pool_copy_and_limits);
    RUN_TEST(test_async_mode_rejected);

    RUN_TEST(test_modes_basic);
    RUN_TEST(test_mode_busy_conflicts);
    RUN_TEST(test_mode_prio);
    RUN_TEST(test_mode_owner_depth_and_release);
    RUN_TEST(test_mode_test_owner_rules);
    RUN_TEST(test_mode_timeout);
    RUN_TEST(test_mode_timeout_owner);
    RUN_TEST(test_mode_init_to_normal_and_flags);
    RUN_TEST(test_module_mode_saves_only_mode);
    RUN_TEST(test_apply_value_mode_saves_only_mode);
    RUN_TEST(test_module_mode_without_save_mode);
    RUN_TEST(test_system_mode_not_persisted);
    RUN_TEST(test_system_mode_resource_sync);
    RUN_TEST(test_system_mode_apply_routes_request);

    RUN_TEST(test_busy_acquire_release);
    RUN_TEST(test_busy_foreign_and_nested);
    RUN_TEST(test_busy_transfer);
    RUN_TEST(test_busy_renew_and_expire);
    RUN_TEST(test_busy_millis_wrap);
    RUN_TEST(test_busy_resources_and_event);
    RUN_TEST(test_busy_expire_via_loop);

    RUN_TEST(test_catalog);
    RUN_TEST(test_value_to_kind);

    return UNITY_END();
}
