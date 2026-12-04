#define LGFX_USE_V1

#if defined(ESP32)
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#endif

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <LovyanGFX.hpp>
#include <lvgl.h>
// #include <TAMC_GT911.h>
#include <Wire.h>

// ==========================================
// 1. ตั้งค่าขาพินหน้าจอ LovyanGFX
// ==========================================
class LGFX : public lgfx::LGFX_Device
{
    lgfx::Panel_RGB _panel_instance;
    lgfx::Bus_RGB _bus_instance;
    lgfx::Light_PWM _light_instance;

public:
    LGFX(void)
    {
        {
            auto cfg = _bus_instance.config();
            cfg.panel = &_panel_instance;
            cfg.pin_d0 = GPIO_NUM_8;
            cfg.pin_d1 = GPIO_NUM_3;
            cfg.pin_d2 = GPIO_NUM_46;
            cfg.pin_d3 = GPIO_NUM_9;
            cfg.pin_d4 = GPIO_NUM_1;
            cfg.pin_d5 = GPIO_NUM_5;
            cfg.pin_d6 = GPIO_NUM_6;
            cfg.pin_d7 = GPIO_NUM_7;
            cfg.pin_d8 = GPIO_NUM_15;
            cfg.pin_d9 = GPIO_NUM_16;
            cfg.pin_d10 = GPIO_NUM_4;
            cfg.pin_d11 = GPIO_NUM_45;
            cfg.pin_d12 = GPIO_NUM_48;
            cfg.pin_d13 = GPIO_NUM_47;
            cfg.pin_d14 = GPIO_NUM_21;
            cfg.pin_d15 = GPIO_NUM_14;

            cfg.pin_henable = GPIO_NUM_40;
            cfg.pin_vsync = GPIO_NUM_41;
            cfg.pin_hsync = GPIO_NUM_39;
            cfg.pin_pclk = GPIO_NUM_42;

            cfg.freq_write = 14000000;
            cfg.hsync_polarity = 0;
            cfg.hsync_front_porch = 8;
            cfg.hsync_pulse_width = 4;
            cfg.hsync_back_porch = 8;
            cfg.vsync_polarity = 0;
            cfg.vsync_front_porch = 8;
            cfg.vsync_pulse_width = 4;
            cfg.vsync_back_porch = 8;
            cfg.pclk_idle_high = 1;

            _bus_instance.config(cfg);
            _panel_instance.setBus(&_bus_instance);
        }
        {
            auto cfg = _panel_instance.config();
            cfg.memory_width = 800;
            cfg.memory_height = 480;
            cfg.panel_width = 800;
            cfg.panel_height = 480;
            cfg.offset_x = 0;
            cfg.offset_y = 0;
            _panel_instance.config(cfg);
        }
        {
            auto cfg = _light_instance.config();
            cfg.pin_bl = GPIO_NUM_2;
            cfg.freq = 1000;
            cfg.pwm_channel = 7;
            _light_instance.config(cfg);
            _panel_instance.setLight(&_light_instance);
        }
        setPanel(&_panel_instance);
    }
};

LGFX lcd;

// ==========================================
// 2. ตั้งค่าทัชสกรีน (TAMC_GT911)
// ==========================================
#define TOUCH_SDA 19
#define TOUCH_SCL 20
#define TOUCH_INT 18
#define TOUCH_RST 38
#define TOUCH_WIDTH 800
#define TOUCH_HEIGHT 480

#define GT_MAX_X 480 // ความละเอียดที่ชิปรายงาน (จากค่า raw สูงสุดที่เห็น)
#define GT_MAX_Y 272
#define GT_FLIP_X 1 // ถ้านิ้วซ้าย-ขวากลับด้าน เปลี่ยนเป็น 1
#define GT_FLIP_Y 1 // ถ้านิ้วบน-ล่างกลับด้าน เปลี่ยนเป็น 1

// TAMC_GT911 ts = TAMC_GT911(TOUCH_SDA, TOUCH_SCL, TOUCH_INT, TOUCH_RST, TOUCH_WIDTH, TOUCH_HEIGHT);
static uint8_t gtAddr = 0; // 0 = ยังไม่เจอชิป

static bool gtRead(uint16_t reg, uint8_t *buf, uint8_t len)
{
    Wire.beginTransmission(gtAddr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    if (Wire.endTransmission(false) != 0)
        return false;
    if (Wire.requestFrom((int)gtAddr, (int)len) != len)
        return false;
    for (uint8_t i = 0; i < len; i++)
        buf[i] = Wire.read();
    return true;
}

static void gtWrite(uint16_t reg, uint8_t v)
{
    Wire.beginTransmission(gtAddr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    Wire.write(v);
    Wire.endTransmission();
}

// หาชิปที่ 0x5D แล้วลอง 0x14 พิมพ์ผลทาง Serial
static void gtInit()
{
    Wire.setClock(400000);
    const uint8_t cand[2] = {0x5D, 0x14};
    uint8_t id[4] = {0};

    for (uint8_t k = 0; k < 2; k++)
    {
        gtAddr = cand[k];
        if (gtRead(0x8140, id, 4))
        {
            Serial.printf("GT911 addr 0x%02X id %c%c%c%c\n", gtAddr, id[0], id[1], id[2], id[3]);
            return;
        }
    }
    gtAddr = 0;
    Serial.println("GT911 not found");
}

// คืน true ถ้านิ้วกดอยู่ (ค่าดิบ x, y); ถ้าชิปยังไม่มีเฟรมใหม่ คงสถานะเดิมไว้
static bool gtGetPoint(int &x, int &y)
{
    static bool touched = false;
    static int lx = 0, ly = 0;

    if (gtAddr != 0)
    {
        uint8_t st;
        if (gtRead(0x814E, &st, 1) && (st & 0x80))
        {
            uint8_t n = st & 0x0F;
            if (n > 0 && n <= 5)
            {
                uint8_t p[4];
                if (gtRead(0x8150, p, 4))
                {
                    lx = p[0] | (p[1] << 8);
                    ly = p[2] | (p[3] << 8);
                    touched = true;
                }
            }
            else
            {
                touched = false;
            }
            gtWrite(0x814E, 0); // บอกชิปว่าอ่านแล้ว
        }
    }

    x = lx;
    y = ly;
    return touched;
}
// ==========================================
// 3. Bluetooth + Modbus ASCII
//   อ่าน rpm : :010320020001D9      (สั่งซ้ำ = สลับเปิด/หยุดส่งทุก 100 ms)
//   อ่านองศา : :010340000010AC      องศา ×10 (300 = 30.0)
//   อ่านพัลส์ : :010350000010 9C
//   เขียน    : :01 10 addrH addrL byteCnt data... LRC   ตอบ :0110 addr 0010 LRC
// ==========================================
static NimBLEAdvertisedDevice *advDevice;
static bool doConnect = false;
static volatile bool connected = false;
static NimBLEClient *pClient = nullptr;

NimBLERemoteCharacteristic *pNotifyChar = nullptr;
NimBLERemoteCharacteristic *pWriteChar = nullptr;

// ---- รายการอุปกรณ์ที่สแกนเจอ (ปุ่ม SCAN BT) ----
#define MAX_DEV 12
#define SCAN_SECONDS 8
static char devName[MAX_DEV][24];
static char devAddr[MAX_DEV][20];
static int devRssi[MAX_DEV];
static NimBLEAdvertisedDevice *devPtr[MAX_DEV];
static volatile int devCount = 0;
static int shownCount = 0; // จำนวนที่แสดงในลิสต์แล้ว
static volatile bool scanning = false;
static char selName[24] = ""; // ชื่ออุปกรณ์ที่เลือกเชื่อมต่อ
volatile int selIdx = -1;

#define BINS 16
#define MB_ID 0x01
#define ADDR_RPM 0x2002
#define ADDR_SENS 0x9000
#define ADDR_PHASE 0x9001
#define ADDR_PULSE 0x9002
#define ADDR_BT_NAME 0x9010
#define ADDR_RPM_BIN 0x3000
#define ADDR_DEG 0x4000
#define ADDR_PLS 0x5000
#define ADDR_VREF_BIN 0x6000
#define BT_NAME_MAX_LEN 16
#define RPM_BIN_MIN 0    // รอบในตารางจูน 0-13000 (ตรงกับ RPM_MAX ใน GD32)
#define RPM_BIN_MAX 13000
#define DEG_MAX_X10 1000 // องศา 0-100
#define PLS_MIN 0        // เวลาหน่วง 0-200 ms
#define PLS_MAX 200
#define VREF_MIN_MV 0    // แรงดันอ้างอิง Vref 0.000-3.300 V (ส่งผ่าน Modbus เป็น mV: 0-3300)
#define VREF_MAX_MV 3300
#define PULSE_MIN_US 0     // ความกว้างพัลส์ขั้นต่ำเซนเซอร์เกียร์ 0-20000 us (0 = ปิดฟิลเตอร์)
#define PULSE_MAX_US 20000
#define OP_TIMEOUT_MS 3000
#define RPM_RETRY_MS 1000 // ไม่มี rpm เข้ามานานเกินนี้ ส่งคำขอใหม่
#define BLE_CHUNK 20      // ส่งทีละ 20 ไบต์ ให้เข้ากับโมดูล BLE-UART ทั่วไป

volatile int currentRPM = 0;
volatile int currentShift = 0; // สถานะเซนเซอร์เกียร์ (0x2003): 0 = ปกติ (แดง), 1 = กดเกียร์ (เขียว)
volatile uint32_t lastRpmMs = 0;
static uint32_t lastRpmReqMs = 0;

// ข้อมูลที่ callback แกะได้ (loop เป็นคนเอาไปใช้เมื่อ flag ขึ้น)
static int rxRpmBin[BINS] = {3000, 3500, 4000, 4500, 5000, 5500, 6000, 6500,
                             7000, 7500, 8000, 8500, 9000, 9500, 10000, 13000};
static int rxDeg[BINS];
static int rxPls[BINS];
static int rxVrefBin[BINS] = {1650, 1650, 1650, 1650, 1650, 1650, 1650, 1650,
                              1650, 1650, 1650, 1650, 1650, 1650, 1650, 1650};
static int rxSens = 1650;
static int rxPulse = 50; // ความกว้างพัลส์ขั้นต่ำเซนเซอร์เกียร์ (0x9002): 0-20000 us
static int rxPhase = 180; // โหมดคอยล์ 2 (0x9001): 0 = 1 สูบ/ปิด PC7, 180/270/285/360 = 2 สูบ retard, 720 = retard คอยล์ 1 + cut คอยล์ 2
static const int PHASE_OPTS[] = {0, 180, 270, 285, 360, 720};
static const int PHASE_OPT_COUNT = (int)(sizeof(PHASE_OPTS) / sizeof(PHASE_OPTS[0]));
static const char *PHASE_OPT_LABELS =
    "1 Cyl (0)\n"
    "2C 180 deg\n"
    "2C 270 deg\n"
    "2C 285 deg\n"
    "2C 360 deg\n"
    "Ret1 / Cut2";
volatile bool evRpmBinRead = false;
volatile bool evDegRead = false;
volatile bool evPlsRead = false;
volatile bool evVrefBinRead = false;
volatile bool evSensRead = false;
volatile bool evPulseRead = false;
volatile bool evPhaseRead = false;
volatile bool evRpmBinAck = false;
volatile bool evDegAck = false;
volatile bool evPlsAck = false;
volatile bool evVrefBinAck = false;
volatile bool evSensAck = false;
volatile bool evPulseAck = false;
volatile bool evPhaseAck = false;
volatile bool evBtNameAck = false;

enum Op
{
    OP_IDLE,
    OP_LOAD_RPM,
    OP_LOAD_DEG,
    OP_LOAD_PLS,
    OP_LOAD_VREF,
    OP_LOAD_PULSE,
    OP_LOAD_PHASE,
    OP_SAVE_RPM,
    OP_SAVE_DEG,
    OP_SAVE_PLS,
    OP_SAVE_VREF,
    OP_SAVE_PULSE,
    OP_SAVE_PHASE,
    OP_SAVE_BT_NAME
};
static Op op = OP_IDLE;
static uint32_t opStartMs = 0;
static int saveRpmBin[BINS];
static int saveDeg[BINS];
static int savePls[BINS];
static int saveVrefBin[BINS];
static int saveSens = 1650;
static int savePulse = 50;
static int savePhase = 180;
static int saveBtNameRegs[BT_NAME_MAX_LEN / 2];
static uint8_t btNameRegQty = 0;
static char pendingBtName[BT_NAME_MAX_LEN + 1] = "";
static bool justRenamedBt = false;

volatile bool uiLoadReq = false;
volatile bool uiSaveReq = false;
volatile bool uiScanReq = false;
volatile bool uiSelectReq = false;
volatile bool uiCloseReq = false;
volatile bool uiBtNameOpenReq = false;
volatile bool uiBtNameApplyReq = false;
volatile bool uiBtNameCancelReq = false;

// ==========================================
// 4. ตัวแปรสำหรับ LVGL
// ==========================================
static const uint16_t screenWidth = 800;
static const uint16_t screenHeight = 480;
static lv_disp_draw_buf_t draw_buf;
static lv_color_t *buf;

lv_obj_t *label_rpm;
lv_obj_t *shift_dot;
lv_obj_t *label_shift;
lv_obj_t *label_status;
lv_obj_t *label_msg;
lv_obj_t *label_active_bin;
lv_obj_t *btn_load;
lv_obj_t *btn_save;
lv_obj_t *btn_scan;
lv_obj_t *btn_bt_name;
lv_obj_t *dev_panel;
lv_obj_t *dev_list;
lv_obj_t *bt_name_panel;
lv_obj_t *ta_bt_name;
lv_obj_t *lbl_bt_name_err;
lv_obj_t *right_panel;
lv_obj_t *row_bg[BINS];
lv_obj_t *lbl_arrow[BINS];
lv_obj_t *ta_rpm[BINS];
lv_obj_t *ta_deg[BINS];
lv_obj_t *ta_pls[BINS];
lv_obj_t *ta_vref[BINS];
lv_obj_t *ta_sens;
lv_obj_t *ta_pulse;
lv_obj_t *dd_phase;
lv_obj_t *kb;

static int activeBin = -1; // แถวตารางจูนที่กำลังใช้งานตามรอบเครื่อง (-1 = ไม่มีรอบ/ไม่ได้เชื่อมต่อ)

#define KB_HEIGHT 200
#define KB_TEXT_HEIGHT 220

// ==========================================
// 5. ฟังก์ชัน Bridge ให้ LVGL คุยกับหน้าจอ
// ==========================================
void my_disp_flush(lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p)
{
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    lcd.pushImage(area->x1, area->y1, w, h, (lgfx::rgb565_t *)&color_p->full);
    lv_disp_flush_ready(disp_drv);
}

void my_touchpad_read(lv_indev_drv_t *indev_drv, lv_indev_data_t *data)
{
    int raw_x, raw_y;

    if (gtGetPoint(raw_x, raw_y))
    {
        data->state = LV_INDEV_STATE_PR;

        // แมปค่าดิบให้อยู่ในสเกล 800x480 ตามที่วัดมา
        int mapped_x = (long)raw_x * 800 / GT_MAX_X;
        int mapped_y = (long)raw_y * 480 / GT_MAX_Y;
        if (GT_FLIP_X)
            mapped_x = 799 - mapped_x;
        if (GT_FLIP_Y)
            mapped_y = 479 - mapped_y;

        // ล็อกค่าไม่ให้ทะลุขอบจอ
        data->point.x = constrain(mapped_x, 0, 800);
        data->point.y = constrain(mapped_y, 0, 480);

        Serial.printf("raw %d,%d -> X: %d, Y: %d\n", raw_x, raw_y, data->point.x, data->point.y);
    }
    else
    {
        data->state = LV_INDEV_STATE_REL;
    }
}

// ==========================================
// 6. Modbus ASCII
// ==========================================
static uint8_t hexv(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return 0xFF;
}

// b = id func ... (ไม่รวม LRC) ฟังก์ชันนี้ต่อ LRC + CRLF ให้เอง
static bool sendFrame(const uint8_t *b, size_t n)
{
    if (!connected || pWriteChar == nullptr)
        return false;

    static const char H[] = "0123456789ABCDEF";
    char out[96];
    size_t k = 0;
    uint8_t sum = 0;

    out[k++] = ':';
    for (size_t i = 0; i < n; i++)
    {
        out[k++] = H[b[i] >> 4];
        out[k++] = H[b[i] & 0x0F];
        sum += b[i];
    }
    uint8_t lrc = (uint8_t)(0 - sum);
    out[k++] = H[lrc >> 4];
    out[k++] = H[lrc & 0x0F];
    out[k++] = '\r';
    out[k++] = '\n';

    bool resp = !pWriteChar->canWriteNoResponse();

    for (size_t off = 0; off < k; off += BLE_CHUNK)
    {
        size_t len = (k - off < BLE_CHUNK) ? (k - off) : BLE_CHUNK;
        if (!pWriteChar->writeValue((const uint8_t *)out + off, len, resp))
            return false;
        if (off + len < k)
            delay(5);
    }
    Serial.printf("TX: %.*s\n", (int)k - 2, out);
    return true;
}

static void sendRpmReq()
{
    // ขอ 2 รีจิสเตอร์ (0x2002 = RPM, 0x2003 = sensorState)
    uint8_t b[6] = {MB_ID, 0x03, ADDR_RPM >> 8, ADDR_RPM & 0xFF, 0x00, 0x02};
    sendFrame(b, 6);
    lastRpmReqMs = millis();
}

static void sendRead(uint16_t addr, uint8_t qty)
{
    uint8_t b[6] = {MB_ID, 0x03, (uint8_t)(addr >> 8), (uint8_t)(addr & 0xFF), 0x00, qty};
    sendFrame(b, 6);
}

static void sendWrite(uint16_t addr, const int *v, uint8_t qty = BINS)
{
    uint8_t b[7 + BINS * 2];
    b[0] = MB_ID;
    b[1] = 0x10;
    b[2] = addr >> 8;
    b[3] = addr & 0xFF;
    b[4] = 0x00;
    b[5] = qty;
    b[6] = qty * 2;
    for (int i = 0; i < qty; i++)
    {
        b[7 + i * 2] = (uint8_t)(v[i] >> 8);
        b[8 + i * 2] = (uint8_t)(v[i] & 0xFF);
    }
    sendFrame(b, 7 + qty * 2);
}

// s = ตัวอักษร hex หลัง ':' ก่อน CRLF
static void handleFrame(const char *s, size_t n)
{
    if (n < 14 || (n & 1))
        return;

    uint8_t b[48];
    size_t nb = n / 2;
    if (nb > sizeof(b))
        return;

    uint8_t sum = 0;
    for (size_t i = 0; i < nb; i++)
    {
        uint8_t h = hexv(s[i * 2]);
        uint8_t l = hexv(s[i * 2 + 1]);
        if (h == 0xFF || l == 0xFF)
            return;
        b[i] = (h << 4) | l;
        sum += b[i];
    }
    if (sum != 0)
        return; // LRC ผิด
    if (b[0] != MB_ID)
        return;

    uint16_t addr = ((uint16_t)b[2] << 8) | b[3];

    if (b[1] == 0x03)
    { // id func addrH addrL byteCnt data... lrc
        uint8_t bc = b[4];
        if (nb != (size_t)(6 + bc))
            return;

        if (addr == ADDR_RPM && (bc == 2 || bc == 4))
        {
            currentRPM = ((int)b[5] << 8) | b[6];
            if (bc == 4)
            {
                currentShift = ((int)b[7] << 8) | b[8];
            }
            lastRpmMs = millis();
        }
        else if (addr == ADDR_SENS && bc == 2)
        {
            rxSens = ((int)b[5] << 8) | b[6];
            evSensRead = true;
        }
        else if (addr == ADDR_PULSE && bc == 2)
        {
            rxPulse = ((int)b[5] << 8) | b[6];
            evPulseRead = true;
        }
        else if (addr == ADDR_PHASE && bc == 2)
        {
            rxPhase = ((int)b[5] << 8) | b[6];
            evPhaseRead = true;
        }
        else if ((addr == ADDR_RPM_BIN || addr == ADDR_DEG || addr == ADDR_PLS || addr == ADDR_VREF_BIN) && bc == BINS * 2)
        {
            int *dst = (addr == ADDR_RPM_BIN) ? rxRpmBin : (addr == ADDR_DEG) ? rxDeg : (addr == ADDR_VREF_BIN) ? rxVrefBin : rxPls;
            for (int i = 0; i < BINS; i++)
            {
                dst[i] = ((int)b[5 + i * 2] << 8) | b[6 + i * 2];
            }
            if (addr == ADDR_RPM_BIN)
                evRpmBinRead = true;
            else if (addr == ADDR_DEG)
                evDegRead = true;
            else if (addr == ADDR_VREF_BIN)
                evVrefBinRead = true;
            else
                evPlsRead = true;
        }
    }
    else if (b[1] == 0x10)
    { // id func addrH addrL qtyH qtyL lrc
        if (nb == 7 && b[4] == 0x00)
        {
            if (addr == ADDR_RPM_BIN && b[5] == BINS)
                evRpmBinAck = true;
            else if (addr == ADDR_DEG && b[5] == BINS)
                evDegAck = true;
            else if (addr == ADDR_PLS && b[5] == BINS)
                evPlsAck = true;
            else if (addr == ADDR_VREF_BIN && b[5] == BINS)
                evVrefBinAck = true;
            else if (addr == ADDR_SENS && b[5] == 1)
                evSensAck = true;
            else if (addr == ADDR_PULSE && b[5] == 1)
                evPulseAck = true;
            else if (addr == ADDR_PHASE && b[5] == 1)
                evPhaseAck = true;
            else if (addr == ADDR_BT_NAME && b[5] > 0 && b[5] == btNameRegQty)
                evBtNameAck = true;
        }
    }
}

// ==========================================
// 7. UI
// ==========================================
static void setStatus(const char *s, uint32_t color)
{
    lv_label_set_text(label_status, s);
    lv_obj_set_style_text_color(label_status, lv_color_hex(color), 0);
}

static void setMsg(const char *s, uint32_t color = 0xFF5555)
{
    lv_label_set_text(label_msg, s);
    lv_obj_set_style_text_color(label_msg, lv_color_hex(color), 0);
}

static void refreshActiveBinSummary(int bin, bool shifting);

static void ta_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *ta = lv_event_get_target(e);

    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_CLICKED)
    {
        if (ta == ta_bt_name)
        {
            lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_UPPER);
            lv_obj_set_size(kb, 800, KB_TEXT_HEIGHT);
            lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
        }
        else
        {
            lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER);
            lv_obj_set_size(kb, 800, KB_HEIGHT);
            lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
        }

        lv_keyboard_set_textarea(kb, ta);
        lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(kb);

        if (ta != ta_sens && ta != ta_pulse && ta != ta_bt_name)
        {
            // ย่นตารางไม่ให้คีย์บอร์ดทับ แล้วเลื่อนช่องที่แก้ให้อยู่ในมุมมอง
            lv_obj_set_height(right_panel, screenHeight - KB_HEIGHT - 10);
            lv_obj_update_layout(right_panel);
            lv_obj_scroll_to_view(ta, LV_ANIM_OFF);
        }
    }
    else if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL)
    {
        lv_keyboard_set_textarea(kb, NULL);
        lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_state(ta, LV_STATE_FOCUSED);
        lv_obj_set_height(right_panel, 470);
        if (ta == ta_bt_name && code == LV_EVENT_READY)
        {
            uiBtNameApplyReq = true;
        }
        else if (ta == ta_sens && code == LV_EVENT_READY)
        {
            const char *ss = lv_textarea_get_text(ta_sens);
            if (ss[0] != 0)
            {
                float vf = atof(ss);
                int mv = (int)(vf * 1000.0f + 0.5f);
                if (vf >= 0.0f && mv >= VREF_MIN_MV && mv <= VREF_MAX_MV)
                {
                    char t[12];
                    snprintf(t, sizeof(t), "%d.%03d", mv / 1000, mv % 1000);
                    lv_textarea_set_text(ta_sens, t);
                    for (int i = 0; i < BINS; i++)
                    {
                        lv_textarea_set_text(ta_vref[i], t);
                    }
                    setMsg("Filled all Vref", 0x00FF66);
                    refreshActiveBinSummary(activeBin, currentShift != 0);
                }
                else
                {
                    setMsg("Vref: 0.000 - 3.300 V");
                }
            }
        }
        else
        {
            refreshActiveBinSummary(activeBin, currentShift != 0);
        }
    }
}

static void btn_load_event_cb(lv_event_t *e) { uiLoadReq = true; }
static void btn_save_event_cb(lv_event_t *e) { uiSaveReq = true; }
static void btn_scan_event_cb(lv_event_t *e) { uiScanReq = true; }
static void btn_close_event_cb(lv_event_t *e) { uiCloseReq = true; }
static void btn_bt_name_open_cb(lv_event_t *e) { uiBtNameOpenReq = true; }
static void btn_bt_name_apply_cb(lv_event_t *e) { uiBtNameApplyReq = true; }
static void btn_bt_name_cancel_cb(lv_event_t *e) { uiBtNameCancelReq = true; }

static void dev_item_cb(lv_event_t *e)
{
    selIdx = (int)(intptr_t)lv_event_get_user_data(e);
    uiSelectReq = true;
}

// เลือกแถวตารางจูนตามรอบเครื่อง (ตรรกะเดียวกับ tuneMinRpm()/tuneFind() ใน GD32 เป๊ะๆ โดยอ้างอิงจาก rxRpmBin[])
static int findActiveBin(int rpm)
{
    int minRpm = rxRpmBin[0];
    for (int i = 1; i < BINS; i++)
    {
        if (rxRpmBin[i] < minRpm)
            minRpm = rxRpmBin[i];
    }
    if (rpm <= 0 || rpm < minRpm)
        return -1;
    for (int i = 0; i + 1 < BINS; i++)
    {
        int mid = (rxRpmBin[i] + rxRpmBin[i + 1]) / 2;
        if (rpm < mid)
            return i;
    }
    return BINS - 1;
}

static void refreshActiveBinSummary(int bin, bool shifting)
{
    if (bin < 0 || bin >= BINS)
    {
        lv_label_set_text(label_active_bin, "USE: -");
        lv_obj_set_style_text_color(label_active_bin, lv_color_hex(0x888888), 0);
        return;
    }

    const char *sd = lv_textarea_get_text(ta_deg[bin]);
    const char *sp = lv_textarea_get_text(ta_pls[bin]);
    const char *sv = lv_textarea_get_text(ta_vref[bin]);

    if (sd[0] && sp[0] && sv[0])
        lv_label_set_text_fmt(label_active_bin, "%d: %s/%s/%sV", rxRpmBin[bin], sd, sp, sv);
    else if (sd[0] && sp[0])
        lv_label_set_text_fmt(label_active_bin, "USE %d: %s / %sms", rxRpmBin[bin], sd, sp);
    else
        lv_label_set_text_fmt(label_active_bin, "USE #%d (%d)", bin + 1, rxRpmBin[bin]);

    lv_obj_set_style_text_color(label_active_bin, lv_color_hex(shifting ? 0xFFDD00 : 0x00FF66), 0);
}

static void setRowHighlight(int i, bool active, bool shifting)
{
    if (i < 0 || i >= BINS)
        return;

    if (active)
    {
        uint32_t bg = shifting ? 0x2B6B1E : 0x123B22;
        uint32_t border = shifting ? 0xFFDD00 : 0x00FF66;
        uint32_t cellBg = shifting ? 0xFFF8CC : 0xE6FFEE;

        lv_obj_set_style_bg_color(row_bg[i], lv_color_hex(bg), 0);
        lv_obj_set_style_bg_opa(row_bg[i], LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(row_bg[i], 2, 0);
        lv_obj_set_style_border_color(row_bg[i], lv_color_hex(border), 0);

        lv_obj_clear_flag(lbl_arrow[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_text_color(lbl_arrow[i], lv_color_hex(0xFFDD00), 0);

        lv_obj_set_style_bg_color(ta_rpm[i], lv_color_hex(cellBg), 0);
        lv_obj_set_style_border_color(ta_rpm[i], lv_color_hex(border), 0);
        lv_obj_set_style_border_width(ta_rpm[i], 2, 0);

        lv_obj_set_style_bg_color(ta_deg[i], lv_color_hex(cellBg), 0);
        lv_obj_set_style_border_color(ta_deg[i], lv_color_hex(border), 0);
        lv_obj_set_style_border_width(ta_deg[i], 2, 0);

        lv_obj_set_style_bg_color(ta_pls[i], lv_color_hex(cellBg), 0);
        lv_obj_set_style_border_color(ta_pls[i], lv_color_hex(border), 0);
        lv_obj_set_style_border_width(ta_pls[i], 2, 0);

        lv_obj_set_style_bg_color(ta_vref[i], lv_color_hex(cellBg), 0);
        lv_obj_set_style_border_color(ta_vref[i], lv_color_hex(border), 0);
        lv_obj_set_style_border_width(ta_vref[i], 2, 0);
    }
    else
    {
        lv_obj_set_style_bg_opa(row_bg[i], LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(row_bg[i], 0, 0);

        lv_obj_add_flag(lbl_arrow[i], LV_OBJ_FLAG_HIDDEN);

        lv_obj_set_style_bg_color(ta_rpm[i], lv_color_white(), 0);
        lv_obj_set_style_border_color(ta_rpm[i], lv_color_hex(0x666666), 0);
        lv_obj_set_style_border_width(ta_rpm[i], 1, 0);

        lv_obj_set_style_bg_color(ta_deg[i], lv_color_white(), 0);
        lv_obj_set_style_border_color(ta_deg[i], lv_color_hex(0x666666), 0);
        lv_obj_set_style_border_width(ta_deg[i], 1, 0);

        lv_obj_set_style_bg_color(ta_pls[i], lv_color_white(), 0);
        lv_obj_set_style_border_color(ta_pls[i], lv_color_hex(0x666666), 0);
        lv_obj_set_style_border_width(ta_pls[i], 1, 0);

        lv_obj_set_style_bg_color(ta_vref[i], lv_color_white(), 0);
        lv_obj_set_style_border_color(ta_vref[i], lv_color_hex(0x666666), 0);
        lv_obj_set_style_border_width(ta_vref[i], 1, 0);
    }
}

static void updateActiveBinUI(int newBin, bool shifting)
{
    if (activeBin != newBin)
    {
        if (activeBin >= 0 && activeBin < BINS)
            setRowHighlight(activeBin, false, false);
        activeBin = newBin;
    }
    if (activeBin >= 0 && activeBin < BINS)
        setRowHighlight(activeBin, true, shifting);
    refreshActiveBinSummary(activeBin, shifting);
}

static void fillRpmBinUI()
{
    char t[16];
    for (int i = 0; i < BINS; i++)
    {
        snprintf(t, sizeof(t), "%d", rxRpmBin[i]);
        lv_textarea_set_text(ta_rpm[i], t);
    }
    refreshActiveBinSummary(activeBin, currentShift != 0);
}

static void fillDegUI()
{
    char t[16];
    for (int i = 0; i < BINS; i++)
    {
        snprintf(t, sizeof(t), "%d.%d", rxDeg[i] / 10, rxDeg[i] % 10);
        lv_textarea_set_text(ta_deg[i], t);
    }
    refreshActiveBinSummary(activeBin, currentShift != 0);
}

static void fillPlsUI()
{
    char t[16];
    for (int i = 0; i < BINS; i++)
    {
        snprintf(t, sizeof(t), "%d", rxPls[i]);
        lv_textarea_set_text(ta_pls[i], t);
    }
    refreshActiveBinSummary(activeBin, currentShift != 0);
}

static void fillSensUI()
{
    char t[12];
    int v = rxSens;
    if (v < VREF_MIN_MV)
        v = VREF_MIN_MV;
    if (v > VREF_MAX_MV)
        v = VREF_MAX_MV;
    snprintf(t, sizeof(t), "%d.%03d", v / 1000, v % 1000);
    lv_textarea_set_text(ta_sens, t);
}

static void fillVrefBinUI()
{
    char t[12];
    for (int i = 0; i < BINS; i++)
    {
        int v = rxVrefBin[i];
        if (v < VREF_MIN_MV)
            v = VREF_MIN_MV;
        if (v > VREF_MAX_MV)
            v = VREF_MAX_MV;
        snprintf(t, sizeof(t), "%d.%03d", v / 1000, v % 1000);
        lv_textarea_set_text(ta_vref[i], t);
    }
    rxSens = rxVrefBin[0];
    fillSensUI();
    refreshActiveBinSummary(activeBin, currentShift != 0);
}

static void fillPulseUI()
{
    char t[12];
    int v = rxPulse;
    if (v < PULSE_MIN_US)
        v = PULSE_MIN_US;
    if (v > PULSE_MAX_US)
        v = PULSE_MAX_US;
    snprintf(t, sizeof(t), "%d", v);
    lv_textarea_set_text(ta_pulse, t);
}

static void fillPhaseUI()
{
    int idx = 0;
    for (int i = 0; i < PHASE_OPT_COUNT; i++)
    {
        if (PHASE_OPTS[i] == rxPhase)
        {
            idx = i;
            break;
        }
    }
    lv_dropdown_set_selected(dd_phase, (uint16_t)idx);
}

// อ่านค่าจากช่องกรอก ตรวจช่วง; คืน false พร้อมข้อความ ถ้ามีช่องผิด
static bool collectSave()
{
    char m[48];

    const char *spulse = lv_textarea_get_text(ta_pulse);
    if (spulse[0] == 0)
    {
        setMsg("Pulse (us) is empty");
        return false;
    }
    int pulseUs = atoi(spulse);
    if (pulseUs < PULSE_MIN_US || pulseUs > PULSE_MAX_US)
    {
        setMsg("Pulse: 0 - 20000 us");
        return false;
    }
    savePulse = pulseUs;

    uint16_t pIdx = lv_dropdown_get_selected(dd_phase);
    savePhase = (pIdx < PHASE_OPT_COUNT) ? PHASE_OPTS[pIdx] : 0;

    for (int i = 0; i < BINS; i++)
    {
        const char *sr = lv_textarea_get_text(ta_rpm[i]);
        const char *sd = lv_textarea_get_text(ta_deg[i]);
        const char *sp = lv_textarea_get_text(ta_pls[i]);
        const char *sv = lv_textarea_get_text(ta_vref[i]);

        if (sr[0] == 0 || sd[0] == 0 || sp[0] == 0 || sv[0] == 0)
        {
            snprintf(m, sizeof(m), "Row %d is empty", i + 1);
            setMsg(m);
            return false;
        }

        int r = atoi(sr);
        int d = (int)(atof(sd) * 10.0f + 0.5f);
        int p = atoi(sp);
        float vf = atof(sv);
        int vm = (int)(vf * 1000.0f + 0.5f);

        if (r < RPM_BIN_MIN || r > RPM_BIN_MAX)
        {
            snprintf(m, sizeof(m), "Row %d: RPM %d-%d", i + 1, RPM_BIN_MIN, RPM_BIN_MAX);
            setMsg(m);
            return false;
        }
        if (i > 0 && r < saveRpmBin[i - 1])
        {
            snprintf(m, sizeof(m), "Row %d: RPM < Row %d", i + 1, i);
            setMsg(m);
            return false;
        }
        if (d < 0 || d > DEG_MAX_X10)
        {
            snprintf(m, sizeof(m), "Row %d: degree 0-100", i + 1);
            setMsg(m);
            return false;
        }
        if (p < PLS_MIN || p > PLS_MAX)
        {
            snprintf(m, sizeof(m), "Row %d: time %d-%d ms", i + 1, PLS_MIN, PLS_MAX);
            setMsg(m);
            return false;
        }
        if (vf < 0.0f || vm < VREF_MIN_MV || vm > VREF_MAX_MV)
        {
            snprintf(m, sizeof(m), "Row %d: Vref 0-3.300", i + 1);
            setMsg(m);
            return false;
        }

        saveRpmBin[i] = r;
        saveDeg[i] = d;
        savePls[i] = p;
        saveVrefBin[i] = vm;
    }
    saveSens = saveVrefBin[0];
    return true;
}

void build_ui()
{
    lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x222222), 0);

    // --- แผงซ้าย: rpm / สถานะ / ปุ่ม ---
    lv_obj_t *left_panel = lv_obj_create(lv_scr_act());
    lv_obj_set_size(left_panel, 205, 470);
    lv_obj_align(left_panel, LV_ALIGN_TOP_LEFT, 5, 5);
    lv_obj_set_style_pad_all(left_panel, 6, 0);
    lv_obj_set_style_bg_color(left_panel, lv_color_hex(0x111111), 0);
    lv_obj_clear_flag(left_panel, LV_OBJ_FLAG_SCROLLABLE);

    label_rpm = lv_label_create(left_panel);
    lv_obj_set_style_text_color(label_rpm, lv_color_hex(0xFFDD00), 0);
    lv_obj_set_style_text_font(label_rpm, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_align(label_rpm, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(label_rpm, "RPM\n0");
    lv_obj_align(label_rpm, LV_ALIGN_TOP_MID, 0, -4);

    // --- ไฟสถานะการกดเกียร์ (SHIFT) ล่าง RPM: แดง = ยังไม่กด, เขียว = กดเกียร์ ---
    shift_dot = lv_obj_create(left_panel);
    lv_obj_remove_style_all(shift_dot);
    lv_obj_set_size(shift_dot, 20, 20);
    lv_obj_set_style_radius(shift_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(shift_dot, lv_color_hex(0xDD2222), 0);
    lv_obj_set_style_bg_opa(shift_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(shift_dot, 2, 0);
    lv_obj_set_style_border_color(shift_dot, lv_color_hex(0x666666), 0);
    lv_obj_align(shift_dot, LV_ALIGN_TOP_LEFT, 40, 92);

    label_shift = lv_label_create(left_panel);
    lv_label_set_text(label_shift, "SHIFT: OFF");
    lv_obj_set_style_text_color(label_shift, lv_color_hex(0xFF6666), 0);
    lv_obj_align(label_shift, LV_ALIGN_TOP_LEFT, 68, 94);

    label_status = lv_label_create(left_panel);
    lv_obj_set_style_text_font(label_status, &lv_font_montserrat_28, 0);
    lv_label_set_long_mode(label_status, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(label_status, 188);
    lv_obj_set_style_text_align(label_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(label_status, LV_ALIGN_TOP_MID, 0, 114);
    setStatus("Not connected", 0xFFAA00);

    label_msg = lv_label_create(left_panel);
    lv_label_set_long_mode(label_msg, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(label_msg, 188);
    lv_obj_set_style_text_align(label_msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(label_msg, LV_ALIGN_TOP_MID, 0, 146);
    setMsg("Press SCAN BT", 0xAAAAAA);

    // --- ช่องกรอก Vref รวดเดียวทุกแถว (กด OK บนคีย์บอร์ดจะเติม Vref ทั้ง 16 ช่อง) ---
    lv_obj_t *lbl_sens = lv_label_create(left_panel);
    lv_label_set_text(lbl_sens, "All Vref");
    lv_obj_set_style_text_color(lbl_sens, lv_color_white(), 0);
    lv_obj_align(lbl_sens, LV_ALIGN_TOP_LEFT, 4, 175);

    ta_sens = lv_textarea_create(left_panel);
    lv_obj_set_size(ta_sens, 88, 34);
    lv_obj_align(ta_sens, LV_ALIGN_TOP_RIGHT, -2, 166);
    lv_textarea_set_one_line(ta_sens, true);
    lv_textarea_set_accepted_chars(ta_sens, "0123456789.");
    lv_textarea_set_max_length(ta_sens, 5);
    lv_textarea_set_placeholder_text(ta_sens, "0.000");
    lv_textarea_set_text(ta_sens, "1.650");
    lv_obj_set_style_text_color(ta_sens, lv_color_black(), 0);
    lv_obj_set_style_pad_hor(ta_sens, 4, 0);
    lv_obj_set_style_text_align(ta_sens, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_event_cb(ta_sens, ta_event_cb, LV_EVENT_ALL, NULL);

    // --- ช่องปรับความกว้างพัลส์ขั้นต่ำเซนเซอร์เกียร์ Pulse (us) (0x9002: 0-20000 us) ---
    lv_obj_t *lbl_pulse = lv_label_create(left_panel);
    lv_label_set_text(lbl_pulse, "Pulse(us)");
    lv_obj_set_style_text_color(lbl_pulse, lv_color_white(), 0);
    lv_obj_align(lbl_pulse, LV_ALIGN_TOP_LEFT, 4, 213);

    ta_pulse = lv_textarea_create(left_panel);
    lv_obj_set_size(ta_pulse, 88, 34);
    lv_obj_align(ta_pulse, LV_ALIGN_TOP_RIGHT, -2, 204);
    lv_textarea_set_one_line(ta_pulse, true);
    lv_textarea_set_accepted_chars(ta_pulse, "0123456789");
    lv_textarea_set_max_length(ta_pulse, 5);
    lv_textarea_set_placeholder_text(ta_pulse, "0-20000");
    lv_textarea_set_text(ta_pulse, "50");
    lv_obj_set_style_text_color(ta_pulse, lv_color_black(), 0);
    lv_obj_set_style_pad_hor(ta_pulse, 4, 0);
    lv_obj_set_style_text_align(ta_pulse, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_event_cb(ta_pulse, ta_event_cb, LV_EVENT_ALL, NULL);

    // --- ตัวเลือกโหมดคอยล์ 2 / องศาข้อเหวี่ยง (0x9001: 0 = 1 สูบ, 180/270/285/360 = 2 สูบ, 720 = Ret1/Cut2) ---
    lv_obj_t *lbl_phase = lv_label_create(left_panel);
    lv_label_set_text(lbl_phase, "Coil2");
    lv_obj_set_style_text_color(lbl_phase, lv_color_white(), 0);
    lv_obj_align(lbl_phase, LV_ALIGN_TOP_LEFT, 4, 251);

    dd_phase = lv_dropdown_create(left_panel);
    lv_dropdown_set_options_static(dd_phase, PHASE_OPT_LABELS);
    lv_dropdown_set_selected(dd_phase, 1);
    lv_obj_set_size(dd_phase, 124, 34);
    lv_obj_align(dd_phase, LV_ALIGN_TOP_RIGHT, -2, 242);

    // --- แสดงแถวตารางจูนที่กำลังใช้งานอยู่ตามรอบเครื่อง ---
    label_active_bin = lv_label_create(left_panel);
    lv_obj_set_width(label_active_bin, 190);
    lv_label_set_long_mode(label_active_bin, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(label_active_bin, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(label_active_bin, lv_color_hex(0x888888), 0);
    lv_label_set_text(label_active_bin, "USE: -");
    lv_obj_align(label_active_bin, LV_ALIGN_TOP_MID, 0, 282);

    btn_scan = lv_btn_create(left_panel);
    lv_obj_set_size(btn_scan, 88, 46);
    lv_obj_align(btn_scan, LV_ALIGN_BOTTOM_LEFT, 2, -102);
    lv_obj_add_event_cb(btn_scan, btn_scan_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_scan = lv_label_create(btn_scan);
    lv_label_set_text(lbl_scan, "SCAN BT");
    lv_obj_center(lbl_scan);

    btn_bt_name = lv_btn_create(left_panel);
    lv_obj_set_size(btn_bt_name, 88, 46);
    lv_obj_set_style_bg_color(btn_bt_name, lv_color_hex(0x1E6FA8), 0);
    lv_obj_align(btn_bt_name, LV_ALIGN_BOTTOM_RIGHT, -2, -102);
    lv_obj_add_event_cb(btn_bt_name, btn_bt_name_open_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_bt_name_btn = lv_label_create(btn_bt_name);
    lv_label_set_text(lbl_bt_name_btn, "BT NAME");
    lv_obj_center(lbl_bt_name_btn);

    btn_load = lv_btn_create(left_panel);
    lv_obj_set_size(btn_load, 182, 46);
    lv_obj_align(btn_load, LV_ALIGN_BOTTOM_MID, 0, -51);
    lv_obj_add_event_cb(btn_load, btn_load_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_load = lv_label_create(btn_load);
    lv_label_set_text(lbl_load, "LOAD TUNE");
    lv_obj_center(lbl_load);

    btn_save = lv_btn_create(left_panel);
    lv_obj_set_size(btn_save, 182, 46);
    lv_obj_set_style_bg_color(btn_save, lv_color_hex(0xCC0000), 0);
    lv_obj_align(btn_save, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_event_cb(btn_save, btn_save_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_save = lv_label_create(btn_save);
    lv_label_set_text(lbl_save, "SAVE TUNE");
    lv_obj_center(lbl_save);

    // --- แผงขวา: ตารางจูน 16 แถว (RPM / Deg / ms / Vref) แบ่ง 2 คอลัมน์ (8 + 8) ---
    right_panel = lv_obj_create(lv_scr_act());
    lv_obj_set_size(right_panel, 580, 470);
    lv_obj_align(right_panel, LV_ALIGN_TOP_RIGHT, -5, 5);
    lv_obj_set_style_pad_all(right_panel, 4, 0);
    lv_obj_set_style_bg_color(right_panel, lv_color_hex(0x111111), 0);
    lv_obj_set_style_text_color(right_panel, lv_color_white(), 0);
    lv_obj_set_scroll_dir(right_panel, LV_DIR_VER);

    for (int g = 0; g < 2; g++)
    {
        int x0 = g * 285;

        lv_obj_t *h1 = lv_label_create(right_panel);
        lv_label_set_text(h1, "RPM");
        lv_obj_align(h1, LV_ALIGN_TOP_LEFT, x0 + 32, 4);
        lv_obj_t *h2 = lv_label_create(right_panel);
        lv_label_set_text(h2, "Deg");
        lv_obj_align(h2, LV_ALIGN_TOP_LEFT, x0 + 100, 4);
        lv_obj_t *h3 = lv_label_create(right_panel);
        lv_label_set_text(h3, "ms");
        lv_obj_align(h3, LV_ALIGN_TOP_LEFT, x0 + 165, 4);
        lv_obj_t *h4 = lv_label_create(right_panel);
        lv_label_set_text(h4, "Vref");
        lv_obj_align(h4, LV_ALIGN_TOP_LEFT, x0 + 224, 4);
    }

    for (int i = 0; i < BINS; i++)
    {
        int x0 = (i / 8) * 285;
        int y = 28 + (i % 8) * 52;
        char t[16];

        // แถบพื้นหลังไฮไลต์แถวที่กำลังใช้งาน (อยู่ชั้นล่างสุด ไม่บังการกดช่องกรอก)
        row_bg[i] = lv_obj_create(right_panel);
        lv_obj_remove_style_all(row_bg[i]);
        lv_obj_set_size(row_bg[i], 280, 48);
        lv_obj_align(row_bg[i], LV_ALIGN_TOP_LEFT, x0, y - 2);
        lv_obj_set_style_radius(row_bg[i], 6, 0);
        lv_obj_set_style_bg_opa(row_bg[i], LV_OPA_TRANSP, 0);
        lv_obj_clear_flag(row_bg[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row_bg[i], LV_OBJ_FLAG_SCROLLABLE);

        // ลูกศรชี้แถวที่กำลังใช้งานอยู่
        lbl_arrow[i] = lv_label_create(right_panel);
        lv_label_set_text(lbl_arrow[i], LV_SYMBOL_PLAY);
        lv_obj_set_style_text_color(lbl_arrow[i], lv_color_hex(0xFFDD00), 0);
        lv_obj_align(lbl_arrow[i], LV_ALIGN_TOP_LEFT, x0 + 2, y + 14);
        lv_obj_add_flag(lbl_arrow[i], LV_OBJ_FLAG_HIDDEN);

        ta_rpm[i] = lv_textarea_create(right_panel);
        lv_obj_set_size(ta_rpm[i], 66, 44);
        lv_obj_align(ta_rpm[i], LV_ALIGN_TOP_LEFT, x0 + 15, y);
        lv_textarea_set_one_line(ta_rpm[i], true);
        lv_textarea_set_accepted_chars(ta_rpm[i], "0123456789");
        lv_textarea_set_max_length(ta_rpm[i], 5);
        lv_textarea_set_placeholder_text(ta_rpm[i], "RPM");
        snprintf(t, sizeof(t), "%d", rxRpmBin[i]);
        lv_textarea_set_text(ta_rpm[i], t);
        lv_obj_set_style_text_color(ta_rpm[i], lv_color_black(), 0);
        lv_obj_set_style_pad_hor(ta_rpm[i], 3, 0);
        lv_obj_set_style_text_align(ta_rpm[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_add_event_cb(ta_rpm[i], ta_event_cb, LV_EVENT_ALL, NULL);

        ta_deg[i] = lv_textarea_create(right_panel);
        lv_obj_set_size(ta_deg[i], 62, 44);
        lv_obj_align(ta_deg[i], LV_ALIGN_TOP_LEFT, x0 + 84, y);
        lv_textarea_set_one_line(ta_deg[i], true);
        lv_textarea_set_accepted_chars(ta_deg[i], "0123456789.");
        lv_textarea_set_max_length(ta_deg[i], 5);
        lv_textarea_set_placeholder_text(ta_deg[i], "-");
        lv_obj_set_style_text_color(ta_deg[i], lv_color_black(), 0);
        lv_obj_set_style_pad_hor(ta_deg[i], 3, 0);
        lv_obj_set_style_text_align(ta_deg[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_add_event_cb(ta_deg[i], ta_event_cb, LV_EVENT_ALL, NULL);

        ta_pls[i] = lv_textarea_create(right_panel);
        lv_obj_set_size(ta_pls[i], 52, 44);
        lv_obj_align(ta_pls[i], LV_ALIGN_TOP_LEFT, x0 + 149, y);
        lv_textarea_set_one_line(ta_pls[i], true);
        lv_textarea_set_accepted_chars(ta_pls[i], "0123456789");
        lv_textarea_set_max_length(ta_pls[i], 3);
        lv_textarea_set_placeholder_text(ta_pls[i], "-");
        lv_obj_set_style_text_color(ta_pls[i], lv_color_black(), 0);
        lv_obj_set_style_pad_hor(ta_pls[i], 3, 0);
        lv_obj_set_style_text_align(ta_pls[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_add_event_cb(ta_pls[i], ta_event_cb, LV_EVENT_ALL, NULL);

        ta_vref[i] = lv_textarea_create(right_panel);
        lv_obj_set_size(ta_vref[i], 72, 44);
        lv_obj_align(ta_vref[i], LV_ALIGN_TOP_LEFT, x0 + 204, y);
        lv_textarea_set_one_line(ta_vref[i], true);
        lv_textarea_set_accepted_chars(ta_vref[i], "0123456789.");
        lv_textarea_set_max_length(ta_vref[i], 5);
        lv_textarea_set_placeholder_text(ta_vref[i], "0.000");
        snprintf(t, sizeof(t), "%d.%03d", rxVrefBin[i] / 1000, rxVrefBin[i] % 1000);
        lv_textarea_set_text(ta_vref[i], t);
        lv_obj_set_style_text_color(ta_vref[i], lv_color_black(), 0);
        lv_obj_set_style_pad_hor(ta_vref[i], 3, 0);
        lv_obj_set_style_text_align(ta_vref[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_add_event_cb(ta_vref[i], ta_event_cb, LV_EVENT_ALL, NULL);
    }

    kb = lv_keyboard_create(lv_scr_act());
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER);
    lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(kb, 800, KB_HEIGHT);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);

    // --- หน้าต่างเลือกอุปกรณ์ BT (ซ่อนไว้จนกดปุ่ม SCAN BT) ---
    dev_panel = lv_obj_create(lv_scr_act());
    lv_obj_set_size(dev_panel, 460, 360);
    lv_obj_align(dev_panel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_pad_all(dev_panel, 8, 0);
    lv_obj_set_style_bg_color(dev_panel, lv_color_hex(0x333333), 0);
    lv_obj_clear_flag(dev_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *dev_title = lv_label_create(dev_panel);
    lv_label_set_text(dev_title, "Select Bluetooth device");
    lv_obj_set_style_text_color(dev_title, lv_color_white(), 0);
    lv_obj_align(dev_title, LV_ALIGN_TOP_MID, 0, 0);

    dev_list = lv_list_create(dev_panel);
    lv_obj_set_size(dev_list, 440, 250);
    lv_obj_align(dev_list, LV_ALIGN_TOP_MID, 0, 28);

    lv_obj_t *btn_close = lv_btn_create(dev_panel);
    lv_obj_set_size(btn_close, 140, 44);
    lv_obj_align(btn_close, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_event_cb(btn_close, btn_close_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_close = lv_label_create(btn_close);
    lv_label_set_text(lbl_close, "CLOSE");
    lv_obj_center(lbl_close);

    lv_obj_add_flag(dev_panel, LV_OBJ_FLAG_HIDDEN);

    // --- หน้าต่างเปลี่ยนชื่อ Bluetooth (อยู่ครึ่งบนไม่โดนคีย์บอร์ดบัง) ---
    bt_name_panel = lv_obj_create(lv_scr_act());
    lv_obj_set_size(bt_name_panel, 460, 225);
    lv_obj_align(bt_name_panel, LV_ALIGN_TOP_MID, 0, 18);
    lv_obj_set_style_pad_all(bt_name_panel, 12, 0);
    lv_obj_set_style_bg_color(bt_name_panel, lv_color_hex(0x2A2A2A), 0);
    lv_obj_set_style_border_color(bt_name_panel, lv_color_hex(0x1E6FA8), 0);
    lv_obj_set_style_border_width(bt_name_panel, 2, 0);
    lv_obj_clear_flag(bt_name_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *bt_title = lv_label_create(bt_name_panel);
    lv_label_set_text(bt_title, "Rename Bluetooth");
    lv_obj_set_style_text_color(bt_title, lv_color_white(), 0);
    lv_obj_align(bt_title, LV_ALIGN_TOP_MID, 0, 0);

    lbl_bt_name_err = lv_label_create(bt_name_panel);
    lv_label_set_text(lbl_bt_name_err, "Max 16 chars (A-Z, 0-9, -, _)");
    lv_obj_set_style_text_color(lbl_bt_name_err, lv_color_hex(0xBBBBBB), 0);
    lv_obj_align(lbl_bt_name_err, LV_ALIGN_TOP_MID, 0, 28);

    ta_bt_name = lv_textarea_create(bt_name_panel);
    lv_obj_set_size(ta_bt_name, 420, 48);
    lv_obj_align(ta_bt_name, LV_ALIGN_TOP_MID, 0, 62);
    lv_textarea_set_one_line(ta_bt_name, true);
    lv_textarea_set_max_length(ta_bt_name, BT_NAME_MAX_LEN);
    lv_textarea_set_placeholder_text(ta_bt_name, "New BT name");
    lv_obj_set_style_text_color(ta_bt_name, lv_color_black(), 0);
    lv_obj_add_event_cb(ta_bt_name, ta_event_cb, LV_EVENT_ALL, NULL);

    lv_obj_t *btn_bt_cancel = lv_btn_create(bt_name_panel);
    lv_obj_set_size(btn_bt_cancel, 160, 46);
    lv_obj_set_style_bg_color(btn_bt_cancel, lv_color_hex(0x555555), 0);
    lv_obj_align(btn_bt_cancel, LV_ALIGN_BOTTOM_LEFT, 10, 0);
    lv_obj_add_event_cb(btn_bt_cancel, btn_bt_name_cancel_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_bt_cancel = lv_label_create(btn_bt_cancel);
    lv_label_set_text(lbl_bt_cancel, "CANCEL");
    lv_obj_center(lbl_bt_cancel);

    lv_obj_t *btn_bt_apply = lv_btn_create(bt_name_panel);
    lv_obj_set_size(btn_bt_apply, 180, 46);
    lv_obj_set_style_bg_color(btn_bt_apply, lv_color_hex(0x16803C), 0);
    lv_obj_align(btn_bt_apply, LV_ALIGN_BOTTOM_RIGHT, -10, 0);
    lv_obj_add_event_cb(btn_bt_apply, btn_bt_name_apply_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_bt_apply = lv_label_create(btn_bt_apply);
    lv_label_set_text(lbl_bt_apply, "SET NAME");
    lv_obj_center(lbl_bt_apply);

    lv_obj_add_flag(bt_name_panel, LV_OBJ_FLAG_HIDDEN);
}

// ==========================================
// 8. Bluetooth Callbacks
// ==========================================
void notifyCallback(NimBLERemoteCharacteristic *pRemoteCharacteristic, uint8_t *pData, size_t length, bool isNotify)
{
    Serial.printf("RX %u: %.*s\n", (unsigned)length, (int)length, (const char *)pData);
    static char fb[100];
    static size_t fl = 0;
    static bool in = false;

    for (size_t i = 0; i < length; i++)
    {
        char c = (char)pData[i];

        if (c == ':')
        {
            in = true;
            fl = 0;
        }
        else if (!in || c == '\r')
        {
            continue;
        }
        else if (c == '\n')
        {
            handleFrame(fb, fl);
            in = false;
            fl = 0;
        }
        else if (fl < sizeof(fb))
        {
            fb[fl++] = c;
        }
        else
        {
            in = false;
        }
    }
}

class ClientCallbacks : public NimBLEClientCallbacks
{
    void onConnect(NimBLEClient *pClient)
    {
        Serial.println("เชื่อมต่อบลูทูธสำเร็จ!");
    }
    void onDisconnect(NimBLEClient *pClient)
    {
        connected = false;
        Serial.println("บลูทูธหลุด!");
    }
};

static ClientCallbacks cliCb;

// เก็บอุปกรณ์ที่มีชื่อเข้าลิสต์ (ไม่ซ้ำที่อยู่) loop เป็นคนเอาไปแสดงบนจอ
class ScanCallbacks : public NimBLEAdvertisedDeviceCallbacks
{
    void onResult(NimBLEAdvertisedDevice *advertisedDevice)
    {
        std::string name = advertisedDevice->getName();
        if (name.empty())
            return;

        std::string addr = advertisedDevice->getAddress().toString();
        int n = devCount;

        for (int i = 0; i < n; i++)
        {
            if (strcmp(devAddr[i], addr.c_str()) == 0)
                return;
        }
        if (n >= MAX_DEV)
            return;

        strncpy(devName[n], name.c_str(), sizeof(devName[n]) - 1);
        devName[n][sizeof(devName[n]) - 1] = 0;
        strncpy(devAddr[n], addr.c_str(), sizeof(devAddr[n]) - 1);
        devAddr[n][sizeof(devAddr[n]) - 1] = 0;
        devRssi[n] = advertisedDevice->getRSSI();
        devPtr[n] = advertisedDevice;
        devCount = n + 1;
    }
};

static void scanEnded(NimBLEScanResults results)
{
    scanning = false;
}

bool connectToServer()
{
    // ล้าง client ของอุปกรณ์ก่อนหน้า (กันเต็มโควตา client เวลาสลับบอร์ดหลายตัว)
    if (pClient != nullptr)
    {
        if (pClient->isConnected())
            pClient->disconnect();
        NimBLEDevice::deleteClient(pClient);
        pClient = nullptr;
    }

    pClient = NimBLEDevice::createClient();
    pClient->setClientCallbacks(&cliCb, false);

    if (!pClient->connect(advDevice))
    {
        return false;
    }

    pNotifyChar = nullptr;
    pWriteChar = nullptr;

    std::vector<NimBLERemoteService *> *pServices = pClient->getServices(true);
    for (auto pService : *pServices)
    {
        if (pService->getUUID().bitSize() == 16 && (pService->getUUID() == NimBLEUUID((uint16_t)0x1800) || pService->getUUID() == NimBLEUUID((uint16_t)0x1801)))
        {
            continue;
        }

        std::vector<NimBLERemoteCharacteristic *> *pChars = pService->getCharacteristics(true);
        for (auto pChar : *pChars)
        {
            if (pChar->canNotify())
                pNotifyChar = pChar;
            if (pChar->canWrite() || pChar->canWriteNoResponse())
                pWriteChar = pChar;
        }
    }

    if (pNotifyChar != nullptr)
    {
        pNotifyChar->subscribe(true, notifyCallback, true);
        NimBLERemoteDescriptor *pCCCD = pNotifyChar->getDescriptor(NimBLEUUID((uint16_t)0x2902));
        if (pCCCD)
        {
            uint8_t v[2] = {0x01, 0x00};
            pCCCD->writeValue(v, 2, true);
        }
        Serial.printf("notify=%s write=%s\n",
                      pNotifyChar->getUUID().toString().c_str(),
                      pWriteChar ? pWriteChar->getUUID().toString().c_str() : "NULL");
        connected = true;
        return true;
    }
    else
    {
        pClient->disconnect();
        return false;
    }
}

// ปุ่ม SCAN BT: ตัดการเชื่อมต่อเดิม ล้างลิสต์ เปิดหน้าต่างเลือก แล้วเริ่มสแกน
static void startScan()
{
    NimBLEScan *pScan = NimBLEDevice::getScan();

    if (pScan->isScanning())
        pScan->stop();

    if (pClient != nullptr && pClient->isConnected())
        pClient->disconnect();

    connected = false;
    justRenamedBt = false;
    op = OP_IDLE;
    lv_obj_add_flag(bt_name_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);

    devCount = 0;
    shownCount = 0;
    lv_obj_clean(dev_list);
    lv_obj_clear_flag(dev_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(dev_panel);

    scanning = true;
    setStatus("Scanning...", 0xFFAA00);
    setMsg("");

    pScan->start(SCAN_SECONDS, scanEnded, false); // ไม่บล็อก
}

static void selectDevice(int i)
{
    if (i < 0 || i >= devCount)
        return;

    NimBLEDevice::getScan()->stop();
    scanning = false;

    advDevice = devPtr[i];
    strncpy(selName, devName[i], sizeof(selName) - 1);
    selName[sizeof(selName) - 1] = 0;

    lv_obj_add_flag(dev_panel, LV_OBJ_FLAG_HIDDEN);
    doConnect = true;
}

static void closeDevPanel()
{
    if (scanning)
    {
        NimBLEDevice::getScan()->stop();
        scanning = false;
    }

    lv_obj_add_flag(dev_panel, LV_OBJ_FLAG_HIDDEN);

    if (!connected)
    {
        setStatus("Not connected", 0xFFAA00);
        setMsg("Press SCAN BT", 0xAAAAAA);
    }
}

#define HC(tag) Serial.printf("%s heap_ok=%d free=%u psram=%u\n", tag, (int)heap_caps_check_integrity_all(true), (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getPsramSize())

void setup()
{
    Serial.begin(115200);
    HC("start");

    // ---- หน้าจอ ----
    lcd.init();
    lcd.setRotation(2);
    lcd.setBrightness(128);
    HC("after lcd");

    // ---- ทัชสกรีน ----
    pinMode(TOUCH_RST, OUTPUT);
    pinMode(TOUCH_INT, OUTPUT);
    digitalWrite(TOUCH_INT, LOW);
    digitalWrite(TOUCH_RST, LOW);
    delay(20);
    digitalWrite(TOUCH_RST, HIGH);
    delay(20);
    digitalWrite(TOUCH_INT, LOW);
    delay(50);
    pinMode(TOUCH_INT, INPUT);
    HC("touch pins");
    Wire.begin(TOUCH_SDA, TOUCH_SCL);
    HC("wire");
    gtInit();
    HC("ts.begin");
    HC("after touch");

    // ---- LVGL ----
    lv_init();
    buf = (lv_color_t *)heap_caps_malloc(screenWidth * screenHeight / 10 * sizeof(lv_color_t), MALLOC_CAP_DMA);
    lv_disp_draw_buf_init(&draw_buf, buf, NULL, screenWidth * screenHeight / 10);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = screenWidth;
    disp_drv.ver_res = screenHeight;
    disp_drv.flush_cb = my_disp_flush;
    disp_drv.draw_buf = &draw_buf;
    lv_disp_drv_register(&disp_drv);

    static lv_indev_drv_t indev_drv;
    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = my_touchpad_read;
    lv_indev_drv_register(&indev_drv);
    HC("after lvgl");

    build_ui();
    HC("after ui");

    // ---- Bluetooth (ไม่สแกนเอง รอกดปุ่ม SCAN BT) ----
    NimBLEDevice::init("");
    HC("after ble init");
    NimBLEDevice::setMTU(247);
    NimBLEScan *pScan = NimBLEDevice::getScan();
    pScan->setAdvertisedDeviceCallbacks(new ScanCallbacks());
    pScan->setActiveScan(true);
    Serial.println("setup done");
}

void loop()
{
    static bool once = false;
    if (!once)
    {
        once = true;
        Serial.println("loop running");
    }
    uint32_t now = millis();

    // ---- ปุ่ม SCAN BT / เลือกอุปกรณ์ / ปิดรายการ ----
    if (uiScanReq)
    {
        uiScanReq = false;
        startScan();
    }
    if (uiCloseReq)
    {
        uiCloseReq = false;
        closeDevPanel();
    }
    if (uiSelectReq)
    {
        uiSelectReq = false;
        selectDevice(selIdx);
    }

    // ---- เติมรายการอุปกรณ์ที่สแกนเจอลงลิสต์ ----
    int dc = devCount;
    while (shownCount < dc)
    {
        char t[56];
        snprintf(t, sizeof(t), "%s  (%d dBm)", devName[shownCount], devRssi[shownCount]);
        lv_obj_t *item = lv_list_add_btn(dev_list, NULL, t);
        lv_obj_add_event_cb(item, dev_item_cb, LV_EVENT_CLICKED, (void *)(intptr_t)shownCount);
        shownCount++;
    }

    // ---- สแกนจบเอง (ครบเวลา) ----
    static bool lastScanning = false;
    bool sc = scanning;
    if (lastScanning && !sc && !connected && !doConnect && !lv_obj_has_flag(dev_panel, LV_OBJ_FLAG_HIDDEN))
    {
        if (devCount > 0)
            setStatus("Select device", 0x00BFFF);
        else
            setStatus("No device", 0xFF5555);
    }
    lastScanning = sc;

    if (doConnect)
    {
        setStatus("Connecting...", 0x00BFFF);
        setMsg("");
        lv_timer_handler(); // วาดข้อความก่อนเข้าฟังก์ชันเชื่อมต่อที่ใช้เวลา

        if (connectToServer())
        {
            Serial.println("พร้อมใช้งาน!");
            lastRpmMs = now;
            sendRpmReq(); // เริ่มให้ GD32 ส่ง rpm ทุก 100 ms
        }
        else
        {
            Serial.println("ไม่สามารถเชื่อมต่อได้");
            setStatus("Connect failed", 0xFF5555);
            setMsg("Press SCAN BT", 0xAAAAAA);
        }
        doConnect = false;
    }

    // ---- สถานะการเชื่อมต่อเปลี่ยน ----
    static bool lastConn = false;
    if (connected != lastConn)
    {
        lastConn = connected;
        if (connected)
        {
            justRenamedBt = false;
            setStatus("Connected", 0x00FF00);
            setMsg(selName, 0xFFFFFF);
        }
        else
        {
            op = OP_IDLE;
            currentRPM = 0;
            currentShift = 0;
            lv_obj_add_flag(bt_name_panel, LV_OBJ_FLAG_HIDDEN);
            if (justRenamedBt)
            {
                setStatus("BT Renamed!", 0x00FF00);
                setMsg("Wait 2s, press SCAN BT", 0xFFDD00);
            }
            else if (!scanning && !doConnect)
            {
                setStatus("Not connected", 0xFFAA00);
                setMsg("Press SCAN BT", 0xAAAAAA);
            }
            else
            {
                setMsg("");
            }
        }
    }

    // ---- ถ้า rpm เงียบนานเกิน ส่งคำขอใหม่ (คำขอสลับเปิด/หยุดสตรีม) ----
    if (connected && op == OP_IDLE && (now - lastRpmMs) > RPM_RETRY_MS && (now - lastRpmReqMs) > RPM_RETRY_MS)
    {
        sendRpmReq();
    }

    // ---- แสดง rpm, สถานะการกดเกียร์ (SHIFT) และแถวตารางจูนที่ใช้งานอยู่ ----
    static int lastShownRPM = -1;
    int rpmNow = currentRPM;
    if (rpmNow != lastShownRPM)
    {
        lv_label_set_text_fmt(label_rpm, "RPM\n%d", rpmNow);
        lastShownRPM = rpmNow;
    }

    static int lastShownShift = -1;
    int shiftNow = currentShift ? 1 : 0;
    if (shiftNow != lastShownShift)
    {
        lv_obj_set_style_bg_color(shift_dot, lv_color_hex(shiftNow ? 0x00FF00 : 0xDD2222), 0);
        lv_label_set_text(label_shift, shiftNow ? "SHIFT: ON" : "SHIFT: OFF");
        lv_obj_set_style_text_color(label_shift, lv_color_hex(shiftNow ? 0x00FF00 : 0xFF6666), 0);
        lastShownShift = shiftNow;
    }

    static int lastHighlightBin = -2;
    static int lastHighlightShift = -1;
    int binNow = connected ? findActiveBin(rpmNow) : -1;
    if (binNow != lastHighlightBin || shiftNow != lastHighlightShift)
    {
        updateActiveBinUI(binNow, shiftNow != 0);
        lastHighlightBin = binNow;
        lastHighlightShift = shiftNow;
    }

    // ---- ปุ่ม LOAD / SAVE ----
    if (uiLoadReq)
    {
        uiLoadReq = false;
        if (!connected)
            setMsg("Not connected");
        else if (op != OP_IDLE)
            setMsg("Busy");
        else
        {
            setMsg("");
            setStatus("Loading...", 0x00BFFF);
            op = OP_LOAD_RPM;
            opStartMs = now;
            sendRead(ADDR_RPM_BIN, BINS);
        }
    }

    if (uiSaveReq)
    {
        uiSaveReq = false;
        if (!connected)
            setMsg("Not connected");
        else if (op != OP_IDLE)
            setMsg("Busy");
        else if (collectSave())
        {
            setMsg("");
            setStatus("Saving...", 0x00BFFF);
            op = OP_SAVE_RPM;
            opStartMs = now;
            sendWrite(ADDR_RPM_BIN, saveRpmBin);
        }
    }

    // ---- ผลตอบกลับจาก GD32 ----
    if (evRpmBinRead)
    {
        evRpmBinRead = false;
        if (op == OP_LOAD_RPM)
        {
            fillRpmBinUI();
            op = OP_LOAD_DEG;
            opStartMs = now;
            sendRead(ADDR_DEG, BINS);
        }
    }
    if (evDegRead)
    {
        evDegRead = false;
        if (op == OP_LOAD_DEG)
        {
            fillDegUI();
            op = OP_LOAD_PLS;
            opStartMs = now;
            sendRead(ADDR_PLS, BINS);
        }
    }
    if (evPlsRead)
    {
        evPlsRead = false;
        if (op == OP_LOAD_PLS)
        {
            fillPlsUI();
            op = OP_LOAD_VREF;
            opStartMs = now;
            sendRead(ADDR_VREF_BIN, BINS);
        }
    }
    if (evVrefBinRead)
    {
        evVrefBinRead = false;
        if (op == OP_LOAD_VREF)
        {
            fillVrefBinUI();
            op = OP_LOAD_PULSE;
            opStartMs = now;
            sendRead(ADDR_PULSE, 1);
        }
    }
    if (evSensRead)
    {
        evSensRead = false;
    }
    if (evPulseRead)
    {
        evPulseRead = false;
        if (op == OP_LOAD_PULSE)
        {
            fillPulseUI();
            op = OP_LOAD_PHASE;
            opStartMs = now;
            sendRead(ADDR_PHASE, 1);
        }
    }
    if (evPhaseRead)
    {
        evPhaseRead = false;
        if (op == OP_LOAD_PHASE)
        {
            fillPhaseUI();
            op = OP_IDLE;
            setStatus("Loaded", 0x00FF00);
        }
    }
    if (evRpmBinAck)
    {
        evRpmBinAck = false;
        if (op == OP_SAVE_RPM)
        {
            memcpy(rxRpmBin, saveRpmBin, sizeof(rxRpmBin));
            refreshActiveBinSummary(activeBin, shiftNow != 0);
            op = OP_SAVE_DEG;
            opStartMs = now;
            sendWrite(ADDR_DEG, saveDeg);
        }
    }
    if (evDegAck)
    {
        evDegAck = false;
        if (op == OP_SAVE_DEG)
        {
            op = OP_SAVE_PLS;
            opStartMs = now;
            sendWrite(ADDR_PLS, savePls, BINS);
        }
    }
    if (evPlsAck)
    {
        evPlsAck = false;
        if (op == OP_SAVE_PLS)
        {
            op = OP_SAVE_VREF;
            opStartMs = now;
            sendWrite(ADDR_VREF_BIN, saveVrefBin, BINS);
        }
    }
    if (evVrefBinAck)
    {
        evVrefBinAck = false;
        if (op == OP_SAVE_VREF)
        {
            memcpy(rxVrefBin, saveVrefBin, sizeof(rxVrefBin));
            fillVrefBinUI();
            op = OP_SAVE_PULSE;
            opStartMs = now;
            sendWrite(ADDR_PULSE, &savePulse, 1);
        }
    }
    if (evSensAck)
    {
        evSensAck = false;
    }
    if (evPulseAck)
    {
        evPulseAck = false;
        if (op == OP_SAVE_PULSE)
        {
            rxPulse = savePulse;
            fillPulseUI();
            op = OP_SAVE_PHASE;
            opStartMs = now;
            sendWrite(ADDR_PHASE, &savePhase, 1);
        }
    }
    if (evPhaseAck)
    {
        evPhaseAck = false;
        if (op == OP_SAVE_PHASE)
        {
            rxPhase = savePhase;
            op = OP_IDLE;
            setStatus("Saved", 0x00FF00);
        }
    }

    // ---- หน้าต่างเปลี่ยนชื่อ BT ----
    if (uiBtNameOpenReq)
    {
        uiBtNameOpenReq = false;
        if (!connected)
            setMsg("Not connected");
        else if (op != OP_IDLE)
            setMsg("Busy");
        else
        {
            char initName[BT_NAME_MAX_LEN + 1];
            strncpy(initName, selName, BT_NAME_MAX_LEN);
            initName[BT_NAME_MAX_LEN] = 0;
            lv_textarea_set_text(ta_bt_name, initName);
            lv_label_set_text(lbl_bt_name_err, "Max 16 chars (A-Z, 0-9, -, _)");
            lv_obj_set_style_text_color(lbl_bt_name_err, lv_color_hex(0xBBBBBB), 0);

            lv_obj_clear_flag(bt_name_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(bt_name_panel);

            lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_UPPER);
            lv_obj_set_size(kb, 800, KB_TEXT_HEIGHT);
            lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
            lv_keyboard_set_textarea(kb, ta_bt_name);
            lv_obj_clear_flag(kb, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(kb);
            lv_obj_add_state(ta_bt_name, LV_STATE_FOCUSED);
        }
    }

    if (uiBtNameCancelReq)
    {
        uiBtNameCancelReq = false;
        lv_keyboard_set_textarea(kb, NULL);
        lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_state(ta_bt_name, LV_STATE_FOCUSED);
        lv_obj_add_flag(bt_name_panel, LV_OBJ_FLAG_HIDDEN);
    }

    if (uiBtNameApplyReq)
    {
        uiBtNameApplyReq = false;
        if (!connected)
        {
            lv_obj_add_flag(bt_name_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
            setMsg("Not connected");
        }
        else if (op != OP_IDLE)
        {
            setMsg("Busy");
        }
        else
        {
            const char *raw = lv_textarea_get_text(ta_bt_name);
            size_t nlen = strlen(raw);
            bool valid = (nlen >= 1 && nlen <= BT_NAME_MAX_LEN);
            for (size_t i = 0; valid && i < nlen; i++)
            {
                unsigned char ch = (unsigned char)raw[i];
                if (ch < 0x20 || ch > 0x7E || ch == '=' || ch == ',')
                    valid = false;
            }

            if (!valid)
            {
                lv_label_set_text(lbl_bt_name_err, "Invalid! Use 1-16 ASCII chars (no = or ,)");
                lv_obj_set_style_text_color(lbl_bt_name_err, lv_color_hex(0xFF5555), 0);
            }
            else
            {
                strncpy(pendingBtName, raw, BT_NAME_MAX_LEN);
                pendingBtName[BT_NAME_MAX_LEN] = 0;
                btNameRegQty = (uint8_t)((nlen + 1) / 2);
                for (uint8_t i = 0; i < btNameRegQty; i++)
                {
                    uint8_t hi = (uint8_t)pendingBtName[i * 2];
                    uint8_t lo = (i * 2 + 1 < nlen) ? (uint8_t)pendingBtName[i * 2 + 1] : 0;
                    saveBtNameRegs[i] = ((int)hi << 8) | lo;
                }

                lv_keyboard_set_textarea(kb, NULL);
                lv_obj_add_flag(kb, LV_OBJ_FLAG_HIDDEN);
                lv_obj_clear_state(ta_bt_name, LV_STATE_FOCUSED);
                lv_obj_add_flag(bt_name_panel, LV_OBJ_FLAG_HIDDEN);

                setStatus("Renaming...", 0x00BFFF);
                setMsg(pendingBtName, 0xFFDD00);
                op = OP_SAVE_BT_NAME;
                opStartMs = now;
                sendWrite(ADDR_BT_NAME, saveBtNameRegs, btNameRegQty);
            }
        }
    }

    if (evBtNameAck)
    {
        evBtNameAck = false;
        if (op == OP_SAVE_BT_NAME)
        {
            strncpy(selName, pendingBtName, sizeof(selName) - 1);
            selName[sizeof(selName) - 1] = 0;
            op = OP_IDLE;
            justRenamedBt = true;

            // ตัดการเชื่อมต่อ BLE เพื่อให้ AC6328A กลับเข้าโหมด AT รับคำสั่ง AT+NAME + AT+RESET จาก GD32
            if (pClient != nullptr && pClient->isConnected())
                pClient->disconnect();
            connected = false;
            setStatus("BT Renamed!", 0x00FF00);
            setMsg("Wait 2s, press SCAN BT", 0xFFDD00);
        }
    }

    // ---- ไม่มีตอบกลับ ----
    if (op != OP_IDLE && (now - opStartMs) > OP_TIMEOUT_MS)
    {
        op = OP_IDLE;
        setStatus("Timeout", 0xFF5555);
    }

    lv_timer_handler();
    delay(5);
}