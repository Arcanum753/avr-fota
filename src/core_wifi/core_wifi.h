
#ifndef _MODWIFI_h
#define _MODWIFI_h


#include "main.h"

#include "mod_context.h"

#ifdef DEBUG_CORE_WIFI
#define DEBUG_CORE_WIFI(...) DBG_MOD("[C_WIFI] ", __VA_ARGS__)
#else
#define DEBUG_CORE_WIFI(...)
#endif


const char Page_ConfigRefresh[] = R"=====(
<meta http-equiv="refresh" content="10; URL=/index.html">
Please Wait....Configuring Wifi.
)=====";


#include "core_wifi_types.h"
#include "core_wifi_led.h"


// Форвард-декларация типа значения ресурсной шины (полное определение — в
// core_state/core_state_types.h). Нужна только для сигнатур trampoline'ов BusCb.
struct BusValue;


class  CLASS_CORE_WIFI    {
    public:
    #if ESP32
    fs::LittleFSFS*               _fs;
    #endif
    #if !ESP32 && defined(ESP8266)
    FS*                         _fs;                        // esp8266/esp32 flash file system
    #endif
    #if defined(ESP32)  
    void begin(fs::LittleFSFS* fs);
    #endif
    #if !defined(ESP32) && defined(ESP8266)
    void begin(FS* fs) ;                        // esp8266/esp32 flash file system
    #endif

    void begin(ModContext& ctx);

    #if defined(ESP32)
    // WiFiEventId_t eventID;
    WiFiEventId_t onStationModeConnectedHandler
    , onStationModeDisconnectedHandler
    , onStationModeGotIPHandler;
    #endif
    #if !defined(ESP32) && defined(ESP8266)
    WiFiEventHandler onStationModeConnectedHandler, onStationModeDisconnectedHandler, onStationModeGotIPHandler ;
    #endif
    
    strWifiConfig       _wifiConfig;    //  WiFi configuration
    strApConfig         _apConfig;      // Static AP config settings
    char                _strWifi0[40];
    char                _strWifi1[40];
    char                _strWifi2[40];
    char                _strWifi3[40];
    long                wifiDisconnectedSince = 0;
    enWifiStatus        wifiStatus = FS_STAT_CONNECTING;
    enWifiScan WifiScan = WF_STAT_SCANING;
    uint16_t connectionTimout;
    bool _secondFlag;
    uint8_t             _wifiFailCount[4] = {0, 0, 0, 0}; // Счётчики неудачных попыток для каждого SSID
    uint16_t            _wifiScanTime;  // бюджет попытки подключения в STA, минуты (scanTime = _wifiScanTime*60)
    uint16_t            _wifiAPLifeTime; // «жизнь» AP: сколько минут AP ждёт/обслуживает клиента без активности, затем скан; 0 = AP не включать
    volatile uint16_t   _apUptime = 0;      // секунды AP без активности (таймер «жизни» AP)
    volatile bool       _apClientActivity = false;
    void notifyApClientActivity() { if (wifiStatus == FS_STAT_APMODE) { _apClientActivity = true; } }
    void notifyRestart() { wifiStatus = FS_STAT_RESET; }
    
    static void s_secondTick();
    void register_resources();
    void web_Init();
    void terminalRegister();
    String getMacAddress();
    String apClientsText();   // MAC/IP клиентов AP (best-effort)
    int scanWifi();
    bool load_configWifi(int _in);
    bool save_configWifi(int _in);
    void defaultConfigWifi(int _in);
    void defaultConfigWifiValues();        // только RAM (без записи файла)
    void applySecureWifiConfig();          // слот 0 ← защищённое хранилище (ESP32)
    bool load_configWifiSys();
    bool save_configWifiSys();
    bool saveModeConfig();                 // сохранить только busmode
    void defaultConfigWifiSys();
    void startDNSCaptive();
    void configureWifiAP();
    void configureWifi();
    
    void wifiSsidSetPSWDwrong(String _str) ;
    void resetWifiFailCounters(); // Сброс всех счётчиков неудачных попыток
    void send_network_configuration_values_html(AsyncWebServerRequest *request, int _index);
    void send_info_values_html(AsyncWebServerRequest *request);
    void send_network_configuration_html(AsyncWebServerRequest *request);
    void send_scanwifi(AsyncWebServerRequest *request) ;
    void send_scanwifi_trigger(AsyncWebServerRequest *request);
    String buildNetworksJson() ;
    #if ESP32
    void onWiFiConnected        ();
	void onWiFiDisconnected     (WiFiEventInfo_t info);
	void onWiFiConnectedGotIP   ();
    #endif
    #if !ESP32 && defined(ESP8266)
    void onWiFiConnected        (WiFiEventStationModeConnected      data);
	void onWiFiDisconnected     (WiFiEventStationModeDisconnected   data);
	void onWiFiConnectedGotIP   (WiFiEventStationModeGotIP          data);
    #endif

    // --- Управление через ресурсную шину (режимы auto/macro) ---
    bool wifiBusAllowed();                 // true, если _busMode == WIFI_MODE_MACRO
    void setWifiMode(uint8_t m);           // единственная точка смены режима (без persist; сохраняет wifi.save_mode)
    void setTarget(uint8_t t);             // целевое состояние (без persist)
    void setSlot(const String& s);         // целевой слот/SSID (без persist)
    void setApHoldMin(uint32_t m);         // минуты удержания AP (без persist)
    void setScanRetries(uint8_t n);        // сканов подряд без результата (без persist)
    void saveNow();                        // отложенное сохранение /config_wifi.json
    static void s_deferredSave();          // trampoline EERTOS отложенного сохранения
    // Trampoline'ы BusCb (реализация в core_wifi.cpp, секция register_resources)
    static int s_cbMode(void* user, int argc, const BusValue* argv, BusValue& result);
    static int s_cbSave(void* user, int argc, const BusValue* argv, BusValue& result);
    static int s_cbSaveMode(void* user, int argc, const BusValue* argv, BusValue& result);
    static int s_cbSetSlot(void* user, int argc, const BusValue* argv, BusValue& result);
    static int s_cbForceAp(void* user, int argc, const BusValue* argv, BusValue& result);
    static int s_cbForceApKick(void* user, int argc, const BusValue* argv, BusValue& result);
    static int s_cbForceConnect(void* user, int argc, const BusValue* argv, BusValue& result);
    static int s_cbForceConnectKick(void* user, int argc, const BusValue* argv, BusValue& result);
    static int s_cbForceScan(void* user, int argc, const BusValue* argv, BusValue& result);
    static int s_cbForceDisconnect(void* user, int argc, const BusValue* argv, BusValue& result);
    static int s_cbApClientsList(void* user, int argc, const BusValue* argv, BusValue& result);
private:
    static void s_terminalCmd();
    String getVersionStr();
    String getGeneratedTime();
    String getCommitDateStr();
    void  html_ver_get(AsyncWebServerRequest *request);
    void send_slot_json(AsyncWebServerRequest *request, int slot);
    void save_slot_json(AsyncWebServerRequest *request, int slot);
    void handle_slot_post(AsyncWebServerRequest *request, int slot);
    bool save_configWifiSlot(int _in, bool chSsid, bool chPassword, bool chDhcp,
                             bool chIp, bool chNetmask, bool chGateway, bool chDns);
    void syncSlotAuthState(int _in);
    void handle_slot_upload(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total);
    void send_wifi_sysconf_json(AsyncWebServerRequest *request);
    void handle_wifi_sysconf_post(AsyncWebServerRequest *request);
    // --- Ресурсная шина: логика macro/force (реализация в core_wifi_engine.cpp) ---
    int  forceAp();
    int  forceApKick();
    int  forceConnect();
    int  forceConnectKick();
    int  forceScan(int n);
    int  forceDisconnect();
    void applyMacroTarget();    // применяет _target/_slot/_apHoldMin в тике (macro)
    void applyStaSwitch();      // реальный переход в STA (старт серии)
    int  resolveTargetSlot();   // _slot → индекс слота (или -1)
    void kickApClients();       // выгнать клиентов AP (platform-specific)
    void deferredSave();        // выполняет save_configWifiSys() при _pendingSave
    void onApStationConnected();
    void onApStationDisconnected();
    // --- Ежесекундный автомат состояния Wi-Fi (исполняется в контексте loop) ---
    void secondTick();          // шаг автомата (раз в секунду)
    void apTick();              // шаг в состоянии AP (ожидание/обслуживание клиента)
    void staTick();             // шаг в состоянии STA (скан/попытка подключения)
    bool startScan();           // запустить асинхронный скан (false — драйвер не принял скан)
    void onScanFailed();        // скан/драйвер не поднялся: бэкофф и контролируемый рестарт
    void enterApWait();         // вход в AP-ожидание (или STA-реконнект при _wifiAPLifeTime==0)
    void leaveApToScan();       // выход из AP и запуск скана сети
    void rescanSoon();          // разрешить пересканирование в ближайший тик
    void applyWifiConfigNow();  // применить сохранённый слот: сразу пересканировать сеть
    bool anySlotFree();         // есть ли слот с _wifiFailCount < MAX_WIFI_FAIL_COUNT
protected: 
    int32_t scanTime = 1;       // бюджет попытки подключения в STA (сек), 0/отрицательное -> внутренний дефолт
    uint32_t _stateSeconds = 0;     // счётчик секунд автомата (независимо от состояния)
    bool     _enterApPending = false; // запрос входа в AP из WiFi-события (обрабатывается в loop)
    bool     _applyWifiPending = false; // запрос применения сохранённого конфига Wi-Fi (обрабатывается в loop)
    bool     _scanBusyHeld = false;     // держим busy ("wifi") на время ручного сканирования
    bool     _ignoreDisconnect = false; // подавление событий от собственных WiFi.disconnect()
    uint8_t  _suppressDisc = 0;  // кол-во секунд, в течение которых события отключения игнорируются
    uint32_t _nextStaScanAt = 0; // тик, с которого можно снова запускать скан (пауза при отсутствии сети)
    uint8_t  _wifiInitFailCount = 0; // подряд идущие ошибки init/scan (для контролируемого рестарта)
    uint32_t _restartDeferredSince = 0; // тик _stateSeconds, с которого рестарт отложен (0 = не отложен)
    bool     _scanActive = false;    // асинхронный скан запущен (WiFi.scanNetworks) и результат ещё не обработан
    uint32_t _scanStartedAt = 0;     // тик _stateSeconds запуска текущего скана (защита от ложного таймаута библиотеки)
    uint32_t _apScanPhaseUntil = 0;  // тик _stateSeconds, до которого после выхода из AP держимся в STA-скане (0 = фаза неактивна)
    // --- Ресурсная шина: режим/цель и runtime-поля ---
    uint8_t  _busMode = WIFI_MODE_AUTO;        // режим модуля (wifi.mode)
    uint8_t  _target = WIFI_TARGET_AUTO;       // целевое состояние (wifi.target)
    String   _slot = "";                       // целевой слот/SSID (wifi.slot)
    uint32_t _apHoldMin = 0;                   // время удержания AP (wifi.ap_hold_min)
    uint8_t  _scanRetries = 10;                // сканов подряд без результата (wifi.scan_retries)
    volatile uint8_t _apClientCount = 0;       // клиентов AP (wifi.ap_clients)
    uint8_t  _scanEmptyCount = 0;              // подряд пустых сканов в текущей серии
    uint8_t  _scanSeriesLimit = 0;             // 0 = порог _scanRetries (Q18); иначе — лимит серии force_scan
    bool     _seriesHadIp = false;             // был ли GotIP в текущей серии
    bool     _pendingSave = false;             // отложенное сохранение конфига
    bool     _pendingStaSwitch = false;        // ждём освобождения AP (G3)
    uint32_t _pendingStaSince = 0;             // тик начала ожидания
    uint8_t  _targetBeforeForceScan = WIFI_TARGET_AUTO; // восстановление target после force_scan (C1)
    // --- Терминал: последний изменённый/активный слот и приоритет подключения ---
    int8_t   _lastTouchedSlot = -1;            // последний wifi set/connect
    int8_t   _activeSlot      = -1;            // слот, к которому идёт/было подключение
    bool     _activeDhcp      = true;          // DHCP активного слота
    int8_t   _forcedSlot      = -1;            // приоритетный слот для ближайшего скана
#if defined(ESP32)
    WiFiEventId_t _onApStationConnectedHandler, _onApStationDisconnectedHandler;
#endif
#if defined(ESP8266)
    WiFiEventHandler _onApStationConnectedHandler, _onApStationDisconnectedHandler;
#endif
};


extern CLASS_CORE_WIFI core_wifi; 



#endif // _MODWIFI_h
