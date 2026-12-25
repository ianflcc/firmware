#if defined(CARDPUTER_EXT_TFT)

#include "sub_display.h"
#include "core/config.h"
#include "core/utils.h"
#include "hal/bright/bright.h"
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SPI.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <globals.h>

namespace {
constexpr int8_t SUB_TFT_SCLK = 36;
constexpr int8_t SUB_TFT_MOSI = 35;
constexpr int8_t SUB_TFT_MISO = -1;
constexpr int8_t SUB_TFT_CS = 37;
constexpr int8_t SUB_TFT_DC = 34;
constexpr int8_t SUB_TFT_RST = 33;
constexpr int8_t SUB_TFT_BL = 38;

constexpr uint16_t CYBER_CYAN = 0x07FF;
constexpr uint16_t CYBER_MAGENTA = 0xF81F;
constexpr uint16_t CYBER_DARK = 0x0842;
constexpr uint16_t CYBER_GREEN = 0x07E0;
constexpr uint16_t CYBER_YELLOW = 0xFFE0;
constexpr uint16_t CYBER_RED = 0xF800;

SPIClass subSpi(FSPI);
Adafruit_ST7789 subTft(&subSpi, SUB_TFT_CS, SUB_TFT_DC, SUB_TFT_RST);
bool subReady = false;

const HalBrightCurve subBrightCurve = {
    .pwm_min = 45,
    .pwm_max = 255,
    .gamma = 2.2f,
};

void drawSplash() {
    subTft.fillScreen(ST77XX_BLACK);
    // Cyberpunk corner frame
    subTft.drawRect(2, 2, 236, 131, CYBER_CYAN);
    subTft.drawRect(5, 5, 230, 125, CYBER_MAGENTA);

    // Corner accents
    subTft.fillRect(2, 2, 18, 4, CYBER_MAGENTA);
    subTft.fillRect(220, 129, 18, 4, CYBER_MAGENTA);

    subTft.setTextWrap(false);
    subTft.setTextColor(CYBER_CYAN);
    subTft.setTextSize(3);
    subTft.setCursor(66, 32);
    subTft.print("inaflc");

    subTft.drawFastHLine(28, 66, 184, CYBER_MAGENTA);

    subTft.setTextColor(CYBER_MAGENTA);
    subTft.setTextSize(2);
    subTft.setCursor(34, 76);
    subTft.print("TERM512 // ADV");

    subTft.setTextColor(ST77XX_WHITE);
    subTft.setTextSize(1);
    subTft.setCursor(64, 104);
    subTft.print("CYBERPUNK EDITION");
}

void drawStatusDashboard() {
    static bool firstDraw = true;
    static int lastBat = -1;
    static int lastWifiState = -1;
    static String lastIp = "";
    static bool lastSd = false;
    static bool lastBle = false;
    static uint32_t lastHeapKb = 0;
    static uint32_t lastDmaKb = 0;
    static uint32_t lastSec = 999999;

    if (firstDraw) {
        subTft.fillScreen(ST77XX_BLACK);
        subTft.drawRect(0, 0, 240, 135, CYBER_DARK);
        subTft.fillRect(0, 0, 240, 22, CYBER_DARK);
        subTft.drawFastHLine(0, 22, 240, CYBER_CYAN);

        subTft.setTextWrap(false);
        subTft.setTextSize(1);
        subTft.setTextColor(CYBER_CYAN);
        subTft.setCursor(6, 7);
        subTft.print("inaflc");
        subTft.setTextColor(CYBER_MAGENTA);
        subTft.print(" // TERM512");

        // Static labels
        subTft.setTextColor(CYBER_MAGENTA);
        subTft.setCursor(8, 32);
        subTft.print("BAT:");
        subTft.setCursor(8, 56);
        subTft.print("NET:");
        subTft.setCursor(8, 80);
        subTft.print("BLE:");
        subTft.setCursor(8, 104);
        subTft.print("SYS:");

        subTft.drawFastHLine(6, 48, 228, CYBER_DARK);
        subTft.drawFastHLine(6, 72, 228, CYBER_DARK);
        subTft.drawFastHLine(6, 96, 228, CYBER_DARK);
        firstDraw = false;
    }

    // Uptime in header
    uint32_t upSec = millis() / 1000;
    if (upSec != lastSec) {
        lastSec = upSec;
        uint32_t hh = upSec / 3600;
        uint32_t mm = (upSec % 3600) / 60;
        uint32_t ss = upSec % 60;
        char buf[16];
        snprintf(buf, sizeof(buf), "%02lu:%02lu:%02lu", (unsigned long)hh, (unsigned long)mm, (unsigned long)ss);
        subTft.fillRect(178, 5, 58, 12, CYBER_DARK);
        subTft.setTextSize(1);
        subTft.setTextColor(ST77XX_WHITE);
        subTft.setCursor(182, 7);
        subTft.print(buf);
    }

    // Battery
    int bat = getBattery();
    if (bat != lastBat) {
        lastBat = bat;
        uint16_t batCol = bat > 50 ? CYBER_GREEN : (bat > 20 ? CYBER_YELLOW : CYBER_RED);
        subTft.fillRect(40, 30, 194, 14, ST77XX_BLACK);
        subTft.setTextSize(1);
        subTft.setTextColor(batCol);
        subTft.setCursor(40, 32);
        subTft.printf("%3d%%", bat);

        // Battery bar
        subTft.drawRect(78, 31, 148, 10, CYBER_CYAN);
        int fillW = (bat * 144) / 100;
        if (fillW < 0) fillW = 0;
        if (fillW > 144) fillW = 144;
        if (fillW > 0) subTft.fillRect(80, 33, fillW, 6, batCol);
    }

    // Wi-Fi
    int wifiMode = WiFi.getMode();
    bool isStaConn = (WiFi.status() == WL_CONNECTED);
    bool isAp = (wifiMode == WIFI_MODE_AP || wifiMode == WIFI_MODE_APSTA);
    int wifiState = isStaConn ? 2 : (isAp ? 1 : 0);
    String ipStr = isStaConn ? WiFi.localIP().toString() : (isAp ? WiFi.softAPIP().toString() : "");

    if (wifiState != lastWifiState || ipStr != lastIp) {
        lastWifiState = wifiState;
        lastIp = ipStr;
        subTft.fillRect(40, 54, 194, 14, ST77XX_BLACK);
        subTft.setTextSize(1);
        subTft.setCursor(40, 56);
        if (wifiState == 2) {
            subTft.setTextColor(CYBER_GREEN);
            String ssid = WiFi.SSID();
            if (ssid.length() > 12) ssid = ssid.substring(0, 12);
            subTft.printf("%s %s", ssid.c_str(), ipStr.c_str());
        } else if (wifiState == 1) {
            subTft.setTextColor(CYBER_CYAN);
            subTft.printf("AP %s", ipStr.c_str());
        } else {
            subTft.setTextColor(0x7BEF);
            subTft.print("IDLE");
        }
    }

    // BLE
    if (BLEConnected != lastBle || firstDraw) {
        lastBle = BLEConnected;
        subTft.fillRect(40, 78, 194, 14, ST77XX_BLACK);
        subTft.setTextSize(1);
        subTft.setCursor(40, 80);
        subTft.setTextColor(BLEConnected ? CYBER_CYAN : 0x7BEF);
        subTft.print(BLEConnected ? "CONNECTED" : "STANDBY");
    }

    // SD + Heap + Largest contiguous DMA block
    uint32_t heapKb = ESP.getFreeHeap() / 1024;
    uint32_t dmaKb = heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024;
    if (sdcardMounted != lastSd || abs((int)heapKb - (int)lastHeapKb) >= 2 ||
        abs((int)dmaKb - (int)lastDmaKb) >= 2 || lastHeapKb == 0) {
        lastSd = sdcardMounted;
        lastHeapKb = heapKb;
        lastDmaKb = dmaKb;
        subTft.fillRect(40, 102, 194, 14, ST77XX_BLACK);
        subTft.setTextSize(1);
        subTft.setCursor(40, 104);
        subTft.setTextColor(sdcardMounted ? CYBER_GREEN : CYBER_YELLOW);
        subTft.print(sdcardMounted ? "SD:OK" : "SD:--");
        subTft.setTextColor(CYBER_CYAN);
        subTft.printf(" RAM:%luK DMA:%luK", (unsigned long)heapKb, (unsigned long)dmaKb);
    }
}

void subDisplayTask(void *pvParameters) {
    (void)pvParameters;
    vTaskDelay(pdMS_TO_TICKS(2500));
    for (;;) {
        if (subReady && !isScreenOff && !isSleeping) {
            drawStatusDashboard();
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
} // namespace

void subDisplaySetBacklight(uint8_t brightval) {
    if (!subReady) return;
    hal_bright_set(SUB_TFT_BL, brightval, subBrightCurve);
}

void subDisplayInit() {
    if (subReady) return;
    subSpi.begin(SUB_TFT_SCLK, SUB_TFT_MISO, SUB_TFT_MOSI, SUB_TFT_CS);
    subTft.init(135, 240);
    subTft.setRotation(3);
    subTft.invertDisplay(true);

    hal_bright_attach(SUB_TFT_BL);
    hal_bright_set(SUB_TFT_BL, bruceConfig.bright, subBrightCurve);

    subReady = true;
    drawSplash();
    xTaskCreate(subDisplayTask, "SubDisp", 2560, nullptr, 1, nullptr);
}

#endif
