#include "config.h"
#include "driver_st7305.h"
#include "protocol.h"
#include "ui.h"
#include "icons.h"
#include <lvgl.h>
#include <esp_heap_caps.h>
#include <esp_adc/adc_oneshot.h>
#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_cali_scheme.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEService.h>
#include <BLECharacteristic.h>
#include <BLE2902.h>
#include <BLESecurity.h>

DriverST7305 screen;
AppState app_state;
UIElements ui;
static char serial_buf[256];
static uint16_t serial_pos = 0;

// ---- 电池 ADC ----
static adc_oneshot_unit_handle_t adc1_handle = nullptr;
static adc_cali_handle_t adc1_cali_handle = nullptr;

static void bat_adc_init() {
    // 校准
    adc_cali_curve_fitting_config_t cali_config = {};
    cali_config.unit_id = BAT_ADC_UNIT;
    cali_config.atten = ADC_ATTEN_DB_12;
    cali_config.bitwidth = ADC_BITWIDTH_12;
    adc_cali_create_scheme_curve_fitting(&cali_config, &adc1_cali_handle);

    // ADC 单元
    adc_oneshot_unit_init_cfg_t init_config = {};
    init_config.unit_id = BAT_ADC_UNIT;
    adc_oneshot_new_unit(&init_config, &adc1_handle);

    // 通道配置
    adc_oneshot_chan_cfg_t chan_config = {};
    chan_config.bitwidth = ADC_BITWIDTH_12;
    chan_config.atten = ADC_ATTEN_DB_12;
    adc_oneshot_config_channel(adc1_handle, BAT_ADC_CHANNEL, &chan_config);

    Serial.println("[BAT] ADC initialized");
}

static uint8_t bat_read_level() {
    int raw = 0;
    esp_err_t err = adc_oneshot_read(adc1_handle, BAT_ADC_CHANNEL, &raw);
    if (err != ESP_OK) return 0;

    int voltage_mv = 0;
    adc_cali_raw_to_voltage(adc1_cali_handle, raw, &voltage_mv);

    // 实际电池电压 = ADC电压 × 分压比
    float vbat = voltage_mv * 0.001f * BAT_DIVIDER;

    // 映射到百分比 (3.0V=0%, 4.12V=100%)
    if (vbat <= BAT_VOLTAGE_MIN) return 0;
    if (vbat >= BAT_VOLTAGE_MAX) return 100;
    return (uint8_t)((vbat - BAT_VOLTAGE_MIN) / (BAT_VOLTAGE_MAX - BAT_VOLTAGE_MIN) * 100.0f);
}

// ---- BLE NUS ----
static BLEServer *bleServer = nullptr;
static BLEService *nusService = nullptr;
static BLECharacteristic *txChar = nullptr;
static BLECharacteristic *rxChar = nullptr;
static volatile bool bleConnected = false;
static volatile bool needRestartAdv = false;
static uint32_t bleLastDataTime = 0;       // 上次收到数据的时间
static const uint32_t BLE_HEARTBEAT_TIMEOUT = 30000;  // 30秒无心跳则重连

#define NUS_SERVICE_UUID  "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_TX_UUID       "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_RX_UUID       "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"

// Ring buffer for BLE received data
static uint8_t ble_ring[512];
static volatile uint16_t ble_ring_head = 0;
static volatile uint16_t ble_ring_tail = 0;

static void ble_ring_put(const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        uint16_t next = (ble_ring_head + 1) % sizeof(ble_ring);
        if (next != ble_ring_tail) {
            ble_ring[ble_ring_head] = data[i];
            ble_ring_head = next;
        }
    }
}

// Stream wrapper for BLE
class BLEStream : public Stream {
public:
    int available() override {
        return (ble_ring_head - ble_ring_tail + sizeof(ble_ring)) % sizeof(ble_ring);
    }
    int read() override {
        if (ble_ring_head == ble_ring_tail) return -1;
        uint8_t b = ble_ring[ble_ring_tail];
        ble_ring_tail = (ble_ring_tail + 1) % sizeof(ble_ring);
        return b;
    }
    int peek() override {
        if (ble_ring_head == ble_ring_tail) return -1;
        return ble_ring[ble_ring_tail];
    }
    size_t write(uint8_t c) override {
        if (!bleConnected || !txChar) return 0;
        txChar->setValue(&c, 1);
        txChar->notify();
        return 1;
    }
    size_t write(const uint8_t *buf, size_t size) override {
        if (!bleConnected || !txChar) return 0;
        // BLE characteristic write limit ~512 bytes, send in chunks
        size_t sent = 0;
        while (sent < size) {
            size_t chunk = (size - sent < 20) ? (size - sent) : (size_t)20;
            txChar->setValue(buf + sent, chunk);
            txChar->notify();
            sent += chunk;
            delay(5);
        }
        return sent;
    }
};

static BLEStream bleStream;

class ServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer *server) override {
        bleConnected = true;
        bleLastDataTime = millis();
        Serial.println("[BLE] Client connected");
    }
    void onDisconnect(BLEServer *server) override {
        bleConnected = false;
        needRestartAdv = true;
        Serial.println("[BLE] Client disconnected, will restart advertising");
    }
} serverCallbacks;

class RxCallbacks : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic *pChar) override {
        String val = pChar->getValue();
        if (val.length() > 0) {
            ble_ring_put((const uint8_t *)val.c_str(), val.length());
            bleLastDataTime = millis();  // 收到任何数据都刷新心跳计时
        }
    }
} rxCallbacks;

// ---- BLE 安全回调 (Just Works, 无需 PIN) ----
class SecurityCallbacks : public BLESecurityCallbacks {
    bool onConfirmPIN(uint32_t pin) override {
        return true;          // Just Works: 自动确认
    }
    uint32_t onPassKeyRequest() override {
        return 0;
    }
} secCallbacks;

static BLESecurity bleSecurity;

static void ble_init() {
    BLEDevice::init(BT_DEVICE_NAME);

    // 注册安全回调 (必须在 init 之后、createServer 之前)
    BLEDevice::setSecurityCallbacks(&secCallbacks);

    // 安全设置: Just Works, 不绑定, 不加密 (BLE NUS 无需加密)
    bleSecurity.setCapability(ESP_IO_CAP_NONE);
    bleSecurity.setAuthenticationMode(ESP_LE_AUTH_NO_BOND);

    BLEDevice::setMTU(247);   // BLE 4.2 安全上限, 512 在部分适配器上不兼容

    bleServer = BLEDevice::createServer();
    bleServer->setCallbacks(&serverCallbacks);

    nusService = bleServer->createService(String(NUS_SERVICE_UUID), 32);

    txChar = nusService->createCharacteristic(
        NUS_TX_UUID,
        BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ
    );
    txChar->addDescriptor(new BLE2902());

    rxChar = nusService->createCharacteristic(
        NUS_RX_UUID,
        BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
    );
    rxChar->setCallbacks(&rxCallbacks);

    nusService->start();

    BLEAdvertising *adv = BLEDevice::getAdvertising();
    adv->addServiceUUID(NUS_SERVICE_UUID);
    adv->setScanResponse(true);
    // 广播间隔: 快速发现 (单位 0.625ms, BLE 规范最小 0x0020=20ms)
    adv->setMinInterval(0x20);   // 20ms
    adv->setMaxInterval(0x40);   // 40ms
    // 连接参数偏好
    adv->setMinPreferred(0x0C);   // 连接间隔最小 15ms
    adv->setMaxPreferred(0x18);   // 连接间隔最大 30ms
    // 显式 start(0): duration=0 表示无限广播 (NimBLE 下 0 映射为 BLE_HS_FOREVER)
    adv->start(0);
    Serial.println("[BLE] NUS advertising started (indefinite)");
}

// ---- LVGL flush: RGB565 -> 1-bit ----
static void lvgl_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    uint16_t *buf = (uint16_t *)color_p;
    for (int y = area->y1; y <= area->y2; y++) {
        for (int x = area->x1; x <= area->x2; x++) {
            uint8_t color = (*buf < 0x7fff) ? 1 : 0;
            screen.setPixel(x, y, color);
            buf++;
        }
    }
    lv_disp_flush_ready(drv);
}

// Read bytes from a Stream and parse JSON lines
static void read_stream(Stream &stream) {
    while (stream.available()) {
        char c = stream.read();
        if (c == '\n' || c == '\r') {
            if (serial_pos > 0) {
                serial_buf[serial_pos] = '\0';
                protocol_parse_line(serial_buf, &app_state);
                serial_pos = 0;
            }
        } else if (serial_pos < sizeof(serial_buf) - 1) {
            serial_buf[serial_pos++] = c;
        }
    }
}

void setup() {
    // USB Serial for debug output
    Serial.begin(115200);
    unsigned long start = millis();
    while (!Serial && (millis() - start < 3000)) { delay(10); }
    Serial.println("CC Mate starting...");

    // Battery ADC
    bat_adc_init();

    // BLE NUS
    ble_init();

    screen.begin();
    protocol_init(&app_state);

    lv_init();

    size_t buf_size = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(lv_color_t);
    lv_color_t *buf1 = (lv_color_t *)heap_caps_malloc(buf_size, MALLOC_CAP_SPIRAM);
    lv_color_t *buf2 = (lv_color_t *)heap_caps_malloc(buf_size, MALLOC_CAP_SPIRAM);
    assert(buf1 && buf2);

    static lv_disp_draw_buf_t draw_buf;
    lv_disp_draw_buf_init(&draw_buf, buf1, buf2, DISPLAY_WIDTH * DISPLAY_HEIGHT);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = DISPLAY_WIDTH;
    disp_drv.ver_res = DISPLAY_HEIGHT;
    disp_drv.flush_cb = lvgl_flush_cb;
    disp_drv.draw_buf = &draw_buf;
    disp_drv.full_refresh = 1;
    lv_disp_drv_register(&disp_drv);

    ui_init(&ui);
    ui_update(&ui, &app_state);

    Serial.println("CC Mate ready.");
}

void loop() {
    // Read from USB and BLE
    read_stream(Serial);
    read_stream(bleStream);

    // ---- BLE: restart advertising after disconnect ----
    if (needRestartAdv) {
        needRestartAdv = false;
        delay(100);  // 等待 BLE 协议栈就绪
        BLEAdvertising *adv = BLEDevice::getAdvertising();
        adv->start(0);  // 无限广播
        Serial.println("[BLE] Advertising restarted (indefinite)");
    }

    // ---- BLE: heartbeat timeout detection ----
    if (bleConnected && (millis() - bleLastDataTime > BLE_HEARTBEAT_TIMEOUT)) {
        Serial.println("[BLE] Heartbeat timeout, disconnecting...");
        if (bleServer) {
            bleServer->disconnect(bleServer->getConnId());
        }
        // onDisconnect 回调会设 needRestartAdv=true, 下一个 loop 自动重开广播
    }

    // ---- Sync BLE connected state to UI ----
    app_state.ble_connected = bleConnected;
    if (!bleConnected) {
        app_state.ble_peer_name[0] = '\0';  // 断开时清空对端名称
    }

    // ---- 电池电量: 每 10 秒读取一次 ----
    static uint32_t last_bat_read = 0;
    if (millis() - last_bat_read > 10000) {
        app_state.battery_pct = bat_read_level();
        last_bat_read = millis();
    }

    // Update UI
    static uint32_t last_update = 0;
    if (millis() - last_update > 100) {
        ui_update(&ui, &app_state);
        last_update = millis();
    }

    lv_timer_handler();

    // Draw icon to framebuffer, then display
    icon_update(&screen, app_state.state);
    screen.display();

    delay(5);
}
