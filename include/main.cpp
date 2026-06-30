#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WiFiManager.h>
#include <time.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <stdlib.h>

// 仅引入微雪底层硬件驱动
#include "DEV_Config.h"
#include "EPD.h"

#define EPD_WIDTH    800
#define EPD_HEIGHT   480

GFXcanvas1* canvas_bw = nullptr;
GFXcanvas1* canvas_red = nullptr;
U8G2_FOR_ADAFRUIT_GFX u8g2;
Preferences prefs;
WebServer server(80);

// 全局UI主题: 0=左黑右白, 1=全局暗黑, 2=全局纯白, 3=左白右黑
int ui_theme = 0; 

String current_memo = "未连接 TickTick\n请在网页后台配置 API Token";
String sky_tasks[4] = {"未配置光遇 API", "请在网页后台设置", "", ""}; 
String timetable[7][4]; 
String class_times[4] = {"08:30-10:10", "10:30-12:10", "14:30-16:10", "16:30-18:10"}; 

String sky_api_url = "https://api.t1qq.com/api/sky/gyrw";
String sky_api_key = ""; 
String weather_api_url = "http://api.seniverse.com/v3/weather/daily.json";
String weather_api_key = ""; 
String weather_location = "ip"; 

// TickTick (滴答清单) 配置变量
String tt_token = "";
String tt_project_id = "";
int tt_region = 0; // 0=TickTick国际版, 1=滴答清单国内版
bool tt_show_done = true;
int tt_done_max = 10;
String tt_proj_ids[16];
String tt_proj_names[16];
int tt_proj_count = 0;

int current_weather_code = 0; 
String current_weather_text = "未知";
String current_temp = "--";
String rain_warning = "未配置天气API";
bool will_rain_today = false;

bool show_sky_now = false; 
int current_active_class_index = -1; 
bool needs_refresh = false;
bool needs_partial_refresh = false;
bool needs_todo_partial = false;

int cur_month = 1, cur_day = 1, cur_weekday = 1;
int cur_hour = 12, cur_min = 0;
unsigned long last_sync = 0; 
unsigned long last_sec_tick = 0; 

// ==========================================
// ★ 专属 32x32 中文字库
// ==========================================
const uint8_t font32x32[4][128] PROGMEM = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x20,0xE0,0xC0,0x40,0x40,0x20,0x20,0x20,0x20,0x30,0xF0,0xF0,0xE0,0x60,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
     0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0xFF,0x10,0x10,0x10,0x10,0x18,0x10,0x00,0x00,0xFF,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
     0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xE0,0x7C,0x1F,0x04,0x04,0x06,0x06,0x06,0x02,0x02,0x00,0x00,0xFF,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
     0x00,0x00,0x00,0x00,0x20,0x10,0x18,0x0E,0x07,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x04,0x08,0x38,0x7E,0x3F,0x0F,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x80,0x80,0x00,0x00,0x00,0x80,0x80,0x80,0x80,0x80,0x40,0xC0,0xC0,0xC0,0x80,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
     0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x1F,0xFF,0x81,0x81,0x80,0x80,0xC0,0xC0,0x80,0x00,0x00,0x07,0xFF,0x1F,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
     0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xF8,0xFF,0x80,0x80,0x80,0x80,0x80,0x80,0xC0,0x80,0x00,0xC0,0xFF,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
     0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x0F,0x0F,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x60,0xE0,0xC0,0x00,0x00,0x00,0x00,0x80,0x80,0x80,0xC0,0xC0,0xC0,0xC0,0xC0,0x40,0x40,0x60,0x60,0x60,0x60,0x00,0x00,0x00,0x00,0x00,
     0x00,0x00,0x00,0x40,0x40,0x40,0xE0,0xE0,0x61,0x00,0x00,0x00,0x00,0x00,0x80,0xC0,0x70,0x1C,0xFE,0x07,0x01,0x00,0x40,0x80,0x80,0x80,0x00,0x00,0x00,0x00,0x00,0x00,
     0x00,0x00,0x00,0x80,0x80,0x80,0x8F,0xFB,0x80,0x80,0x08,0x04,0x06,0x03,0x01,0x00,0x00,0xF8,0xFF,0x00,0x00,0x00,0x00,0x00,0x01,0x03,0x07,0x06,0x00,0x00,0x00,0x00,
     0x00,0x00,0x01,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x01,0x03,0x02,0x02,0x06,0x06,0x0F,0x0C,0x0C,0x1C,0x1C,0x1C,0x1C,0x1C,0x0C,0x0C,0x0C,0x04,0x04,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xC4,0xFC,0x38,0x08,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0xC0,0xC0,0x80,0x80,0x00,0x00,0x00,
     0x00,0x00,0x00,0x00,0x02,0x02,0x02,0x02,0x02,0x02,0xC3,0xE1,0xF9,0xFF,0x47,0x21,0x21,0x21,0x21,0x31,0xF1,0xE0,0x60,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
     0x00,0x00,0x00,0x40,0x20,0x10,0x18,0x0C,0x06,0x03,0x01,0x00,0xFF,0x47,0x44,0x46,0x42,0x62,0x22,0x00,0x0F,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
     0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x1F,0x07,0x00,0x00,0x00,0x00,0x00,0x08,0x30,0x78,0x3F,0x0F,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}
};

// ==========================================
// ★ 专属 24x24 中文字库
// ==========================================
const uint8_t font24x24[20][72] PROGMEM = {
    {0x00,0x00,0x00,0x00,0xC0,0x40,0x40,0x20,0x20,0xE0,0x40,0x00,0x00,0xC0,0x40,0x20,0x20,0x20,0x20,0x10,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x20,0xE0,0x07,0x04,0xFE,0x22,0x23,0x00,0x00,0x00,0xFF,0x84,0x44,0x44,0x44,0x66,0x7E,0x04,0x00,0x00,0x00,0x00,0x08,0x08,0x08,0x0F,0x04,0x04,0x07,0x02,0x02,0x02,0x00,0x08,0x1F,0x08,0x08,0x08,0x08,0x0C,0x04,0x04,0x04,0x04,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x20,0x20,0x20,0x20,0x20,0xA4,0xAC,0xEC,0x60,0x10,0x10,0xD0,0x90,0x10,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x40,0xC0,0x80,0x48,0x4F,0x48,0x48,0xCA,0x79,0x55,0xC7,0x44,0x2C,0x27,0x21,0xE0,0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x1F,0x00,0x00,0x00,0x00,0x06,0x07,0x02,0x02,0x02,0x03,0x12,0x20,0x70,0x3F,0x03,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x80,0xE0,0x78,0x1C,0x14,0x60,0xC0,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x40,0x20,0x10,0x18,0x8C,0x86,0x81,0x80,0x44,0x4C,0x4C,0xC0,0xC0,0x81,0x03,0x0E,0x1C,0x18,0x18,0x10,0x10,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x70,0x1C,0x07,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x20,0xC0,0x40,0x40,0x40,0x20,0x20,0x20,0x30,0xF0,0xE0,0x60,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x10,0x08,0x08,0x08,0x08,0x08,0x00,0xFF,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x04,0x04,0x02,0x02,0x02,0x02,0x04,0x1F,0x0F,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x80,0x60,0x38,0x10,0x80,0x80,0x00,0x00,0x00,0x00,0x38,0xF8,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x04,0xC6,0x65,0x3C,0x2C,0x23,0x01,0x80,0x02,0x22,0x22,0x22,0x22,0x3F,0x91,0x91,0x91,0x01,0x01,0x00,0x00,0x00,0x00,0x04,0x0C,0x04,0x06,0x02,0x02,0x01,0x01,0x00,0x00,0x03,0x1F,0x09,0x09,0x09,0x08,0x08,0x0F,0x01,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x40,0x40,0x60,0xFC,0xFC,0x20,0x20,0x30,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x02,0x1E,0x22,0x92,0xF2,0xFF,0xFF,0x51,0x91,0x09,0x0F,0x03,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x10,0x08,0x08,0x04,0x02,0x01,0x01,0x00,0x7F,0x3F,0x00,0x00,0x01,0x03,0x06,0x0E,0x0C,0x0C,0x08,0x08,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x10,0x30,0x60,0x00,0x00,0x20,0x20,0x20,0x20,0x20,0xE0,0x50,0x10,0x10,0x10,0x10,0x10,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x24,0xFC,0x04,0x00,0x40,0x20,0x10,0x0C,0x06,0xFF,0x00,0x00,0x00,0x08,0x18,0x30,0x20,0x00,0x00,0x00,0x00,0x04,0x04,0x06,0x02,0x03,0x02,0x04,0x04,0x04,0x04,0x08,0x08,0x1F,0x18,0x18,0x38,0x30,0x30,0x10,0x10,0x10,0x08,0x00},
    {0x00,0x00,0x00,0x00,0x80,0x80,0x40,0x40,0x40,0x40,0xC0,0x7C,0x4C,0x40,0x40,0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x80,0x40,0x20,0x18,0x0C,0xFF,0x25,0x24,0x24,0x24,0x02,0xFE,0xFC,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x38,0x0F,0x01,0x01,0x01,0x11,0x20,0x7F,0x3F,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x80,0x80,0x00,0x00,0xF8,0x78,0x00,0x80,0xC0,0x60,0x60,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x10,0x10,0x10,0x11,0x93,0xF8,0x28,0x0F,0x38,0xF9,0x08,0x0C,0x04,0x04,0x04,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x20,0x20,0x10,0x08,0x04,0x03,0x01,0x00,0x00,0x00,0x07,0x18,0x30,0x20,0x20,0x20,0x20,0x30,0x30,0x3E,0x10,0x00},
    {0x00,0x00,0x00,0x10,0x30,0x60,0x60,0x00,0x00,0x30,0xF0,0x10,0x10,0xF0,0x48,0x48,0x88,0xF8,0x18,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x04,0x7C,0x8C,0x00,0x00,0x10,0xF0,0x93,0x92,0x92,0x7F,0x4A,0x69,0x4B,0x08,0xF8,0x18,0x00,0x00,0x00,0x00,0x00,0x04,0x04,0x04,0x04,0x03,0x04,0x04,0x04,0x05,0x08,0x08,0x18,0x18,0x10,0x30,0x32,0x36,0x33,0x30,0x10,0x10,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x80,0xE0,0x38,0x10,0x00,0x00,0x00,0x80,0x80,0xC0,0x60,0x30,0x30,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x20,0x10,0x0C,0x06,0x07,0xFC,0x20,0x20,0x60,0x21,0x21,0x20,0x20,0xFF,0x11,0x10,0x10,0x10,0x10,0x18,0x10,0x10,0x00,0x00,0x00,0x00,0x00,0x00,0x3E,0x1F,0x00,0x00,0x18,0x08,0x08,0x08,0x08,0x0F,0x08,0x08,0x0C,0x0C,0x0C,0x08,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x80,0xC0,0xB0,0xBC,0x2C,0x20,0xE0,0x70,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x40,0x40,0x22,0x21,0x90,0x98,0x4C,0xF4,0x73,0x43,0x46,0x6C,0xCC,0x58,0x38,0x30,0x30,0x20,0x20,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x40,0x20,0x10,0x08,0x07,0x01,0x20,0x20,0x70,0x3F,0x07,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x10,0x30,0x30,0x20,0x00,0x20,0xE0,0x20,0xA0,0xA0,0xF0,0x90,0x10,0x08,0xF8,0x70,0x10,0x00,0x00,0x00,0x00,0x00,0x0C,0x04,0x04,0xFE,0x06,0x00,0x20,0x20,0x21,0xA7,0xE4,0x24,0xFF,0x52,0x92,0x13,0x19,0x18,0x10,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0E,0x07,0x02,0x09,0x09,0x04,0x03,0x01,0x00,0x30,0x7F,0x00,0x00,0x01,0x07,0x06,0x06,0x04,0x04,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x40,0x40,0xE0,0xB0,0x18,0x10,0x00,0x00,0xE0,0x20,0x20,0x10,0x10,0xF0,0x30,0x00,0x00,0x00,0x00,0x00,0x04,0x0C,0x84,0x44,0x34,0x1A,0xFF,0x12,0x21,0x61,0x00,0x80,0x90,0x91,0xF1,0xF9,0x89,0x89,0x08,0x00,0x00,0x00,0x00,0x00,0x02,0x01,0x00,0x00,0x00,0x00,0x3F,0x00,0x08,0x08,0x08,0x08,0x08,0x08,0x0F,0x0F,0x08,0x04,0x04,0x04,0x04,0x04,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x20,0x20,0x20,0xE0,0xE0,0x30,0x30,0x10,0x10,0x10,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x08,0x08,0x08,0xC8,0xFF,0x2F,0x44,0x84,0x04,0x06,0x06,0x06,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x10,0x10,0x08,0x0C,0x04,0x03,0x01,0x00,0x00,0x00,0x01,0x03,0x06,0x0C,0x18,0x18,0x10,0x10,0x10,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x80,0x40,0x60,0x30,0x3C,0x20,0x20,0xB0,0x90,0x90,0x10,0x10,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x10,0x10,0x10,0x08,0x09,0x09,0x09,0x04,0xF4,0x1C,0x04,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x0E,0x18,0x30,0x30,0x20,0x60,0x78,0x70,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x20,0x20,0x20,0x20,0x20,0x10,0xF0,0x70,0x30,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x0E,0x08,0x08,0x08,0x04,0x04,0x07,0x05,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x06,0x08,0x08,0x18,0x18,0x18,0x10,0x18,0x18,0x18,0x18,0x08,0x08,0x0C,0x0E,0x07,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0xC0,0x30,0x10,0xC0,0xC0,0x00,0x00,0x40,0x20,0x20,0xA0,0xF0,0x30,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x06,0x67,0x74,0x2C,0x26,0x01,0x00,0x10,0x50,0x48,0x44,0xC3,0xC3,0x62,0x24,0x2C,0x0C,0x18,0x10,0x00,0x00,0x00,0x00,0x04,0x04,0x04,0x06,0x02,0x02,0x01,0x10,0x18,0x08,0x08,0x08,0x0F,0x0B,0x08,0x08,0x08,0x0C,0x0C,0x08,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x30,0x70,0x60,0x00,0x00,0x00,0x00,0x00,0x00,0x80,0x9C,0xF8,0x80,0x80,0xC0,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x08,0x7C,0x8C,0x00,0x00,0x01,0x01,0x09,0x19,0x01,0x01,0xC0,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x04,0x04,0x02,0x02,0x03,0x04,0x04,0x04,0x08,0x08,0x08,0x18,0x13,0x13,0x31,0x30,0x30,0x30,0x10,0x10,0x10,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFC,0xFC,0x80,0x80,0x80,0x80,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x40,0x40,0x40,0x40,0x40,0x41,0x21,0x21,0x21,0xFF,0x3F,0x21,0x20,0x20,0x20,0x30,0x30,0x30,0x30,0x30,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x30,0x30,0x1C,0x16,0x11,0x10,0x10,0x08,0x0A,0x0C,0x1C,0x38,0x30,0x00,0x00,0x00,0x00,0x00}
};

// ==========================================
// ★ 核心渲染引擎
// ==========================================
void drawRedAccent(int x, int y, int w, int h) {
    canvas_bw->fillRect(x, y, w, h, 1);  
    canvas_red->fillRect(x, y, w, h, 0); 
}

void drawThemeText(int x, int y, String txt, bool is_dark, const uint8_t *font) {
    u8g2.begin(*canvas_bw);
    u8g2.setFontMode(1); 
    u8g2.setForegroundColor(is_dark ? 1 : 0);
    u8g2.setBackgroundColor(is_dark ? 0 : 1); 
    u8g2.setFont(font);
    u8g2.setCursor(x, y); 
    u8g2.print(txt.c_str());
}

void drawRedText(int x, int y, String txt, const uint8_t *font, bool is_bg_dark) {
    u8g2.begin(*canvas_bw);
    u8g2.setFontMode(1); 
    u8g2.setForegroundColor(1); 
    u8g2.setBackgroundColor(is_bg_dark ? 0 : 1); 
    u8g2.setFont(font);
    u8g2.setCursor(x, y); 
    u8g2.print(txt.c_str());

    u8g2.begin(*canvas_red);
    u8g2.setFontMode(1); 
    u8g2.setForegroundColor(0); 
    u8g2.setBackgroundColor(1); 
    u8g2.setFont(font);
    u8g2.setCursor(x, y); 
    u8g2.print(txt.c_str());
}

void drawThemeChar24x24(int x, int y, int charIndex, bool is_dark) {
    if (charIndex < 0 || charIndex > 19) return;
    const uint8_t* bitmap = font24x24[charIndex];
    int color = is_dark ? 1 : 0;
    for (int page = 0; page < 3; page++) {
        for (int col = 0; col < 24; col++) {
            uint8_t data = pgm_read_byte(&bitmap[page * 24 + col]);
            for (int bit = 0; bit < 8; bit++) {
                if (data & (1 << bit)) canvas_bw->drawPixel(x + col, y + page * 8 + bit, color);
            }
        }
    }
}

void drawThemeString24(int x, int y, const int* indices, int len, bool is_dark) {
    for(int i = 0; i < len; i++) drawThemeChar24x24(x + i * 26, y, indices[i], is_dark);
}

void drawThemeChar32x32(int x, int y, int charIndex, bool is_dark) {
    if (charIndex < 0 || charIndex > 3) return;
    const uint8_t* bitmap = font32x32[charIndex];
    int color = is_dark ? 1 : 0;
    for (int page = 0; page < 4; page++) {
        for (int col = 0; col < 32; col++) {
            uint8_t data = pgm_read_byte(&bitmap[page * 32 + col]);
            for (int bit = 0; bit < 8; bit++) {
                if (data & (1 << bit)) canvas_bw->drawPixel(x + col, y + page * 8 + bit, color);
            }
        }
    }
}

void drawRedChar32x32(int x, int y, int charIndex) {
    if (charIndex < 0 || charIndex > 3) return;
    const uint8_t* bitmap = font32x32[charIndex];
    for (int page = 0; page < 4; page++) {
        for (int col = 0; col < 32; col++) {
            uint8_t data = pgm_read_byte(&bitmap[page * 32 + col]);
            for (int bit = 0; bit < 8; bit++) {
                if (data & (1 << bit)) {
                    canvas_bw->drawPixel(x + col, y + page * 8 + bit, 1);
                    canvas_red->drawPixel(x + col, y + page * 8 + bit, 0);
                }
            }
        }
    }
}

void drawThemeWeatherIcon(int x, int y, int code, bool is_dark) {
    int fg = is_dark ? 1 : 0;
    int bg = is_dark ? 0 : 1;
    if (code == 0) { 
        canvas_bw->fillCircle(x+20, y+20, 15, fg); canvas_bw->fillCircle(x+20, y+20, 11, bg); 
        for(int i=0; i<8; i++){ float rad = i * 45 * 3.14 / 180; canvas_bw->drawLine(x+20+cos(rad)*18, y+20+sin(rad)*18, x+20+cos(rad)*25, y+20+sin(rad)*25, fg); }
    } else if (code == 1) { 
        canvas_bw->fillCircle(x+15, y+24, 10, fg); canvas_bw->fillCircle(x+25, y+16, 14, fg); canvas_bw->fillCircle(x+35, y+24, 10, fg);
        canvas_bw->fillRect(x+15, y+20, 20, 14, fg); canvas_bw->fillCircle(x+15, y+24, 8, bg); canvas_bw->fillCircle(x+25, y+16, 12, bg); canvas_bw->fillCircle(x+35, y+24, 8, bg);
        canvas_bw->fillRect(x+15, y+20, 20, 12, bg);
    } else if (code == 2 || code == 3) { 
        canvas_bw->fillCircle(x+15, y+20, 10, fg); canvas_bw->fillCircle(x+25, y+12, 14, fg); canvas_bw->fillCircle(x+35, y+20, 10, fg); canvas_bw->fillRect(x+15, y+16, 20, 14, fg);
        if (code == 2) { canvas_bw->drawLine(x+15, y+32, x+9, y+42, fg); canvas_bw->drawLine(x+25, y+32, x+19, y+42, fg); canvas_bw->drawLine(x+35, y+32, x+29, y+42, fg); } 
        else { canvas_bw->drawLine(x+15, y+34, x+23, y+42, fg); canvas_bw->drawLine(x+23, y+34, x+15, y+42, fg); canvas_bw->drawLine(x+27, y+34, x+35, y+42, fg); canvas_bw->drawLine(x+35, y+34, x+27, y+42, fg); }
    }
}

String truncateUTF8(String str, int maxChars) {
    int byteCount = 0, charCount = 0;
    while (byteCount < str.length() && charCount < maxChars) {
        uint8_t c = str[byteCount];
        if ((c & 0x80) == 0) byteCount += 1;
        else if ((c & 0xE0) == 0xC0) byteCount += 2;
        else if ((c & 0xF0) == 0xE0) byteCount += 3;
        else if ((c & 0xF8) == 0xF0) byteCount += 4;
        else byteCount += 1;
        charCount++;
    }
    if (byteCount < str.length()) return str.substring(0, byteCount) + "...";
    return str;
}

// ==========================================
// 4. 数据解析与网络层
// ==========================================
void loadData() {
    prefs.begin("table", true);
    for(int d=0; d<7; d++) {
        for(int c=0; c<4; c++) timetable[d][c] = prefs.getString(("d" + String(d+1) + "c" + String(c+1)).c_str(), "空");
    }
    for(int c=0; c<4; c++) class_times[c] = prefs.getString(("t" + String(c+1)).c_str(), class_times[c]);
    
    tt_token = prefs.getString("tt_token", "");
    tt_project_id = prefs.getString("tt_pid", "");
    tt_region = prefs.getInt("tt_region", 0);
    tt_show_done = prefs.getInt("tt_done", 1) != 0;
    tt_done_max = prefs.getInt("tt_dmax", 10);
    
    sky_api_url = prefs.getString("sky_url", sky_api_url);
    sky_api_key = prefs.getString("sky_key", sky_api_key);
    weather_api_url = prefs.getString("wx_url", weather_api_url);
    weather_api_key = prefs.getString("wx_key", weather_api_key);
    weather_location = prefs.getString("wx_loc", weather_location);
    ui_theme = prefs.getInt("ui_theme", 0);
    prefs.end();
}

void saveData() {
    prefs.begin("table", false);
    for(int d=0; d<7; d++) {
        for(int c=0; c<4; c++) prefs.putString(("d" + String(d+1) + "c" + String(c+1)).c_str(), timetable[d][c]);
    }
    for(int c=0; c<4; c++) prefs.putString(("t" + String(c+1)).c_str(), class_times[c]);
    
    prefs.putString("tt_token", tt_token);
    prefs.putString("tt_pid", tt_project_id);
    prefs.putInt("tt_region", tt_region);
    prefs.putInt("tt_done", tt_show_done ? 1 : 0);
    prefs.putInt("tt_dmax", tt_done_max);
    
    prefs.putString("sky_url", sky_api_url);
    prefs.putString("sky_key", sky_api_key);
    prefs.putString("wx_url", weather_api_url);
    prefs.putString("wx_key", weather_api_key);
    prefs.putString("wx_loc", weather_location);
    prefs.putInt("ui_theme", ui_theme);
    prefs.end();
}

void fetchSkyTasks() {
    if (WiFi.status() != WL_CONNECTED) { sky_tasks[0] = "WiFi未连接"; return; }
    if (sky_api_key == "") { sky_tasks[0] = "未配置 API Key"; return; }
    WiFiClientSecure client; client.setInsecure(); HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS); http.setTimeout(8000); 
    http.begin(client, sky_api_url + "?key=" + sky_api_key);
    http.addHeader("User-Agent", "Mozilla/5.0");
    if (http.GET() == HTTP_CODE_OK) {
        DynamicJsonDocument doc(4096); 
        if (!deserializeJson(doc, http.getString())) {
            if (doc["code"].as<int>() == 200) {
                JsonArray rw = doc["rw"];
                for (int i=0; i<4; i++) sky_tasks[i] = (i < rw.size()) ? String(i+1) + ". " + rw[i]["text"].as<String>() : "";
            } else { sky_tasks[0] = "API 拒绝请求"; }
        }
    } else { sky_tasks[0] = "网络请求失败"; }
    http.end();
}

void fetchWeather() {
    if (WiFi.status() != WL_CONNECTED || weather_api_key == "") { current_temp = "--°C"; return; }
    WiFiClient client; HTTPClient http;
    http.begin(client, weather_api_url + "?key=" + weather_api_key + "&location=" + weather_location + "&language=zh-Hans&unit=c&start=0&days=1");
    if (http.GET() == HTTP_CODE_OK) {
        DynamicJsonDocument doc(4096); deserializeJson(doc, http.getString());
        int code = doc["results"][0]["daily"][0]["code_day"].as<int>();
        current_weather_text = doc["results"][0]["daily"][0]["text_day"].as<String>();
        String low = doc["results"][0]["daily"][0]["low"].as<String>();
        String high = doc["results"][0]["daily"][0]["high"].as<String>();
        current_temp = low + "-" + high + "°C";

        if (code <= 3) current_weather_code = 0; 
        else if (code >= 4 && code <= 9) current_weather_code = 1; 
        else if (code >= 10 && code <= 20) current_weather_code = 2; 
        else if (code >= 21 && code <= 25) current_weather_code = 3; 
        else current_weather_code = 1; 

        if (current_weather_text.indexOf("雨") >= 0) { will_rain_today = true; rain_warning = "今日有雨"; } 
        else if (current_weather_text.indexOf("雪") >= 0) { will_rain_today = true; rain_warning = "今日有雪"; } 
        else { will_rain_today = false; rain_warning = "今日无雨"; }
    }
    http.end();
}

// ==========================================
// ★ TickTick (滴答清单) API — 一步到位
// ==========================================
void fetchTickTickTasks() {
    if (WiFi.status() != WL_CONNECTED || tt_token == "") {
        if (tt_token == "") current_memo = "未配置 TickTick Token\n请在后台填入 API Token";
        return;
    }

    String base_url = (tt_region == 1) ? "https://api.dida365.com" : "https://api.ticktick.com";

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(10000);

    // Step 1: 获取所有清单
    http.begin(client, base_url + "/open/v1/project");
    http.addHeader("Authorization", "Bearer " + tt_token);
    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        current_memo = "清单拉取失败: HTTP " + String(code);
        http.end();
        return;
    }
    DynamicJsonDocument proj_doc(4096);
    deserializeJson(proj_doc, http.getString());
    JsonArray projects = proj_doc.as<JsonArray>();
    http.end();

    if (projects.size() == 0) {
        current_memo = "未找到任何清单";
        return;
    }

    // 存清单列表给 Web 后台用
    tt_proj_count = 0;
    for (JsonObject proj : projects) {
        if (tt_proj_count < 16) {
            tt_proj_ids[tt_proj_count] = proj["id"].as<String>();
            tt_proj_names[tt_proj_count] = proj["name"].as<String>();
            tt_proj_count++;
        }
    }

    // Step 2: 如果用户指定了 PID，只拉那个清单
    // 否则遍历所有清单合并任务
    String new_memo = "";
    int count_active = 1;
    int count_done = 1;

    if (tt_project_id != "") {
        // 指定了单一清单
        http.begin(client, base_url + "/open/v1/project/" + tt_project_id + "/data");
        http.addHeader("Authorization", "Bearer " + tt_token);
        code = http.GET();
        if (code == HTTP_CODE_OK) {
            DynamicJsonDocument doc(8192);
            deserializeJson(doc, http.getString());
            JsonArray tasks = doc["tasks"];
            for (JsonObject task : tasks) {
                int status = task["status"].as<int>();
                String title = task["title"].as<String>();
                if (status == 0) {
                    new_memo += String(count_active++) + ". " + title + "\n";
                } else if (tt_show_done && count_done <= tt_done_max) {
                    new_memo += "~" + String(count_done++) + ". " + title + "\n";
                }
            }
        }
        http.end();
    } else {
        // 遍历所有清单，合并全部任务
        for (JsonObject proj : projects) {
            String pid = proj["id"].as<String>();
            String pname = proj["name"].as<String>();
            http.begin(client, base_url + "/open/v1/project/" + pid + "/data");
            http.addHeader("Authorization", "Bearer " + tt_token);
            code = http.GET();
            if (code == HTTP_CODE_OK) {
                DynamicJsonDocument doc(8192);
                deserializeJson(doc, http.getString());
                JsonArray tasks = doc["tasks"];
                bool has_tasks = false;
                for (JsonObject task : tasks) {
                    int status = task["status"].as<int>();
                    String title = task["title"].as<String>();
                    if (status == 0) {
                        if (!has_tasks) { new_memo += "[" + pname + "]\n"; has_tasks = true; }
                        new_memo += String(count_active++) + ". " + title + "\n";
                    } else if (tt_show_done && count_done <= tt_done_max) {
                        if (!has_tasks) { new_memo += "[" + pname + "]\n"; has_tasks = true; }
                        new_memo += "~" + String(count_done++) + ". " + title + "\n";
                    }
                }
            }
            http.end();
        }
    }

    if (new_memo == "") new_memo = "太棒了，没有待办事项！";
    current_memo = new_memo;
    Serial.println("[TT] done: " + String(count_active - 1) + " active, " + String(count_done - 1) + " done");
}

void parseTimeStr(String tStr, int &s_val, int &e_val) {
    s_val = 0; e_val = 0;
    int dash = tStr.indexOf('-');
    if(dash > 0) {
        int sCol = tStr.indexOf(':'); int eCol = tStr.indexOf(':', dash);
        if(sCol > 0) s_val = tStr.substring(0,sCol).toInt()*100 + tStr.substring(sCol+1, dash).toInt();
        if(eCol > 0) e_val = tStr.substring(dash+1, eCol).toInt()*100 + tStr.substring(eCol+1).toInt();
    }
}

bool checkShouldShowSky() {
    int cur_val = cur_hour * 100 + cur_min;
    int end_time = 0; 
    for(int i=3; i>=0; i--) {
        if(timetable[cur_weekday-1][i] != "空" && timetable[cur_weekday-1][i] != "") {
            int s_val, e_val; parseTimeStr(class_times[i], s_val, e_val);
            end_time = e_val; break;
        }
    }
    return (end_time == 0 || cur_val > end_time);
}

int checkCurrentClassIndex() {
    int cur_val = cur_hour * 100 + cur_min;
    for(int i=0; i<4; i++) {
        int s_val, e_val; parseTimeStr(class_times[i], s_val, e_val);
        if(cur_val >= s_val && cur_val <= e_val && timetable[cur_weekday-1][i] != "空" && timetable[cur_weekday-1][i] != "") return i;
    }
    return -1;
}

// ==========================================
// 5. UI 绘制逻辑
// ==========================================
void drawMainUI() {
    canvas_bw->fillScreen(1);  
    canvas_red->fillScreen(1); 
    
    bool left_dark = (ui_theme == 0 || ui_theme == 1);
    bool right_dark = (ui_theme == 1 || ui_theme == 3);
    
    int ox = 2, oy = 2, w = 330, h = 152;
    canvas_bw->fillRect(ox, oy, w, h, left_dark ? 0 : 1); 
    
    int str_dist[] = {0, 1, 2, 3, 4, 5};
    drawThemeString24(ox + 20, oy + 20, str_dist, 6, left_dark);
    drawRedAccent(ox + 90, oy + 55, 3, 50); 
    
    drawThemeChar32x32(ox + 105, oy + 60, 2, left_dark); 
    drawThemeChar32x32(ox + 140, oy + 60, 3, left_dark); 
    
    int hours_left = 24 - cur_hour;
    float time_pct = ((cur_hour * 60.0) + cur_min) / 1440.0 * 100.0;
    
    u8g2.begin(*canvas_bw); u8g2.setFontMode(1); u8g2.setFont(u8g2_font_logisoso42_tn);
    int w_hours_num = u8g2.getUTF8Width(String(hours_left).c_str());
    drawRedText(ox + 180, oy + 92, String(hours_left), u8g2_font_logisoso42_tn, left_dark);
    drawThemeText(ox + 185 + w_hours_num, oy + 75, "小时", left_dark, u8g2_font_wqy16_t_gb2312);
    
    int str_jinri[] = {2, 3, 16, 17, 18, 19};
    drawThemeString24(ox + 90, oy + 115, str_jinri, 6, left_dark);
    drawThemeText(ox + 250, oy + 135, String(time_pct, 1) + "%", left_dark, u8g2_font_wqy16_t_gb2312);

    oy = 156; h = 152;
    canvas_bw->fillRect(ox, oy, w, h, left_dark ? 0 : 1); 
    
    if (!show_sky_now) {
        int str_kecheng[] = {2, 3, 12, 13};
        drawThemeString24(ox + 110, oy + 10, str_kecheng, 4, left_dark);
    } else {
        int str_gy[] = {8, 9, 10, 11};
        drawThemeString24(ox + 110, oy + 20, str_gy, 4, left_dark);
    }
    drawRedAccent(ox + 50, oy + 50, 230, 2); 
    
    int today_idx = cur_weekday - 1;
    for(int i=0; i<4; i++) {
        String txt = (!show_sky_now) ? (String(i+1) + ". " + timetable[today_idx][i]) : sky_tasks[i];
        txt = truncateUTF8(txt, 15); 
        drawThemeText(ox + 30, oy + 70 + i*25, txt, left_dark, u8g2_font_wqy16_t_gb2312); 
    }

    oy = 310; h = 168;
    canvas_bw->fillRect(ox, oy, w, h, left_dark ? 0 : 1); 
    drawRedAccent(ox + 35, oy + 25, 4, 24); 
    
    int str_tq[] = {2, 3, 14, 15};
    drawThemeString24(ox + 50, oy + 25, str_tq, 4, left_dark);
    drawThemeWeatherIcon(ox + 40, oy + 70, current_weather_code, left_dark); 
    
    if(will_rain_today) drawRedText(ox + 35, oy + 135, current_weather_text, u8g2_font_wqy16_t_gb2312, left_dark); 
    else drawThemeText(ox + 35, oy + 135, current_weather_text, left_dark, u8g2_font_wqy16_t_gb2312);

    canvas_bw->drawRect(ox + 145, oy + 60, 160, 45, left_dark ? 1 : 0); 
    canvas_bw->drawRect(ox + 145, oy + 115, 160, 45, left_dark ? 1 : 0); 
    
    drawThemeText(ox + 155, oy + 80, "湿度", left_dark, u8g2_font_wqy16_t_gb2312);
    drawThemeText(ox + 220, oy + 80, "78%", left_dark, u8g2_font_wqy16_t_gb2312);
    drawThemeText(ox + 155, oy + 135, "温度", left_dark, u8g2_font_wqy16_t_gb2312);
    
    int temp_val = current_temp.substring(0, current_temp.indexOf("-")).toInt();
    String t_str = (current_temp == "--°C") ? "--" : String(temp_val);
    drawThemeText(ox + 205, oy + 140, t_str, left_dark, u8g2_font_logisoso32_tn);
    drawThemeText(ox + 270, oy + 135, "°C", left_dark, u8g2_font_wqy16_t_gb2312);

    ox = 334; w = 464;
    oy = 2; h = 152;
    canvas_bw->fillRect(ox, oy, w, h, right_dark ? 0 : 1); 
    drawRedAccent(ox + 20, oy + 15, 4, 120); 
    
    u8g2.begin(*canvas_bw); u8g2.setFontMode(1); u8g2.setFont(u8g2_font_logisoso42_tn);
    int w_mon = u8g2.getUTF8Width(String(cur_month).c_str());
    drawThemeText(ox + 40, oy + 60, String(cur_month), right_dark, u8g2_font_logisoso42_tn);
    drawThemeChar32x32(ox + 40 + w_mon + 5, oy + 28, 0, right_dark); 

    u8g2.begin(*canvas_bw); u8g2.setFontMode(1); u8g2.setFont(u8g2_font_logisoso42_tn);
    int w_day = u8g2.getUTF8Width(String(cur_day).c_str());
    drawRedText(ox + 40, oy + 125, String(cur_day), u8g2_font_logisoso42_tn, right_dark);
    drawRedChar32x32(ox + 40 + w_day + 5, oy + 93, 1); 

    String hourStr = (cur_hour < 10 ? "0" : "") + String(cur_hour);
    String minStr = (cur_min < 10 ? "0" : "") + String(cur_min);
    drawRedText(ox + 150, oy + 125, hourStr, u8g2_font_logisoso78_tn, right_dark);
    drawThemeText(ox + 310, oy + 125, minStr, right_dark, u8g2_font_logisoso78_tn);

    canvas_bw->fillRect(ox + 275, oy + 50, 14, 14, right_dark ? 1 : 0);
    canvas_bw->fillRect(ox + 275, oy + 95, 14, 14, right_dark ? 1 : 0);

    oy = 156; h = 322;
    canvas_bw->fillRect(ox, oy, w, h, right_dark ? 0 : 1); 
    
    String clean_memo = current_memo;
    clean_memo.replace("\r", ""); 
    
    int py = oy + 35; 
    int start = 0;
    while(start < clean_memo.length() && py < 470) { 
        int n = clean_memo.indexOf('\n', start);
        String l = (n == -1) ? clean_memo.substring(start) : clean_memo.substring(start, n);
        
        bool is_done = l.startsWith("~");
        if (is_done) l = l.substring(1);
        
        drawRedAccent(ox + 25, py - 14, 4, 16); 
        drawThemeText(ox + 45, py, l, right_dark, u8g2_font_wqy16_t_gb2312);
        
        if (is_done) {
            u8g2.begin(*canvas_bw);
            u8g2.setFontMode(1);
            u8g2.setForegroundColor(right_dark ? 1 : 0);
            u8g2.setBackgroundColor(right_dark ? 0 : 1);
            u8g2.setFont(u8g2_font_wqy16_t_gb2312);
            int tw = u8g2.getUTF8Width(l.c_str());
            canvas_bw->drawLine(ox + 45, py - 8, ox + 45 + tw, py - 8, right_dark ? 1 : 0);
        }
        
        py += 35; 
        if(n == -1) break; start = n + 1;
    }

    if (ui_theme == 1 || ui_theme == 2) {
        int line_color = (ui_theme == 2) ? 0 : 1; 
        canvas_bw->fillRect(332, 20, 2, 440, line_color); 
        canvas_bw->fillRect(20, 154, 760, 2, line_color); 
        canvas_bw->fillRect(20, 308, 294, 2, line_color); 
    }
}

void performDisplayUpdate() {
    canvas_bw = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    canvas_red = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    
    if (!canvas_bw || !canvas_bw->getBuffer() || !canvas_red || !canvas_red->getBuffer()) {
        if (canvas_bw) delete canvas_bw; if (canvas_red) delete canvas_red;
        return; 
    }

    drawMainUI();

    EPD_7IN5B_V2_Init_old();
    delay(10); 
    EPD_7IN5B_V2_Display_old((UBYTE*)canvas_bw->getBuffer(), (UBYTE*)canvas_red->getBuffer());
    delay(200);
    EPD_7IN5B_V2_Sleep_old();

    delete canvas_bw; canvas_bw = nullptr;
    delete canvas_red; canvas_red = nullptr;
}

void updateMinutePartial() {
    int box_x = 640; int box_y = 40;  
    int box_w = 128; int box_h = 96;

    bool right_dark = (ui_theme == 1 || ui_theme == 3);
    GFXcanvas1* canvas_part = new GFXcanvas1(box_w, box_h);
    if (!canvas_part) return;

    int bg_color = right_dark ? 1 : 0; 
    int fg_color = right_dark ? 0 : 1; 

    canvas_part->fillScreen(bg_color);
    String minStr = (cur_min < 10 ? "0" : "") + String(cur_min);
    
    u8g2.begin(*canvas_part);
    u8g2.setFontMode(1); 
    u8g2.setForegroundColor(fg_color);
    u8g2.setBackgroundColor(bg_color); 
    u8g2.setFont(u8g2_font_logisoso78_tn);
    u8g2.setCursor(4, 87);
    u8g2.print(minStr.c_str());

    EPD_7IN5_V2_Init_Partial_old();
    EPD_7IN5_V2_Display_Partial_old((UBYTE*)canvas_part->getBuffer(), box_x, box_y, box_x + box_w, box_y + box_h);
    EPD_7IN5_V2_Sleep_old();

    delete canvas_part;
}

void updateTodoPartial() {
    int box_x = 328, box_y = 152, box_w = 472, box_h = 328;
    bool right_dark = (ui_theme == 1 || ui_theme == 3);
    GFXcanvas1* canvas = new GFXcanvas1(box_w, box_h);
    if (!canvas) return;
    int bg = right_dark ? 1 : 0;
    int fg = right_dark ? 0 : 1;
    canvas->fillScreen(bg);
    
    // 分隔线（局刷位含义：0=白, 1=黑，与全刷相反）
    if (ui_theme == 1 || ui_theme == 2) {
        int lc = (ui_theme == 2) ? 1 : 0;
        canvas->fillRect(4, 0, 2, box_h, lc);
        canvas->fillRect(0, 2, box_w, 2, lc);
    }
    
    u8g2.begin(*canvas);
    u8g2.setFontMode(1);
    u8g2.setForegroundColor(fg);
    u8g2.setBackgroundColor(bg);
    u8g2.setFont(u8g2_font_wqy24_t_chinese3);
    String clean_memo = current_memo;
    clean_memo.replace("\r", "");
    int py = 39;
    int start = 0;
    while (start < clean_memo.length() && py < box_h - 10) {
        int n = clean_memo.indexOf('\n', start);
        String l = (n == -1) ? clean_memo.substring(start) : clean_memo.substring(start, n);
        bool is_done = l.startsWith("~");
        if (is_done) l = l.substring(1);
        canvas->fillRect(31, py - 14, 4, 16, 0);
        u8g2.setCursor(49, py);
        u8g2.print(l.c_str());
        u8g2.setCursor(51, py);
        u8g2.print(l.c_str());
        if (is_done) {
            int tw = u8g2.getUTF8Width(l.c_str());
            canvas->drawLine(51, py - 12, 51 + tw, py - 12, fg);
            canvas->drawLine(51, py - 11, 51 + tw, py - 11, fg);
        }
        py += 35;
        if (n == -1) break;
        start = n + 1;
    }
    EPD_7IN5_V2_Init_Partial_old();
    EPD_7IN5_V2_Display_Partial_old((UBYTE*)canvas->getBuffer(), box_x, box_y, box_x + box_w, box_y + box_h);
    EPD_7IN5_V2_Sleep_old();
    delete canvas;
}

void handleRoot() {
    String h = "<html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width, initial-scale=1'>"
               "<style>body{font-family:sans-serif;background:#eee;padding:10px} .box{background:#fff;padding:15px;border-radius:8px;margin-bottom:15px;box-shadow:0 2px 5px rgba(0,0,0,0.1);}"
               "h3{color:#333;margin-top:0;} table{width:100%;border-collapse:collapse;margin-top:10px;text-align:center;} "
               "th,td{border:1px solid #ccc;padding:2px;background:#fff} input,select{width:100%;border:none;outline:none;text-align:center;padding:5px;box-sizing:border-box;} "
               ".api-input{text-align:left;border:1px solid #ccc;border-radius:4px;margin-bottom:5px;} "
               ".btn{background:#e74c3c;color:#fff;padding:15px;border:none;width:100%;border-radius:5px;font-weight:bold;font-size:16px;}</style></head><body>"
               "<form action='/save' method='POST'>"
               
               "<div class='box'><h3>🎨 全局UI主题</h3>"
               "<select class='api-input' name='ui_theme'>"
               "<option value='0' " + String(ui_theme==0?"selected":"") + ">左黑右白 (标准)</option>"
               "<option value='1' " + String(ui_theme==1?"selected":"") + ">全局暗黑</option>"
               "<option value='2' " + String(ui_theme==2?"selected":"") + ">全局纯白</option>"
               "<option value='3' " + String(ui_theme==3?"selected":"") + ">左白右黑</option></select></div>"
               
               "<div class='box'><h3>⚙️ API 设置</h3>"
               "<input type='text' class='api-input' name='wx_url' placeholder='天气URL' value='" + weather_api_url + "'>"
               "<input type='text' class='api-input' name='wx_key' placeholder='天气私钥' value='" + weather_api_key + "'>"
               "<input type='text' class='api-input' name='wx_loc' placeholder='天气城市' value='" + weather_location + "'><br><br>"
               "<input type='text' class='api-input' name='sky_url' placeholder='光遇URL' value='" + sky_api_url + "'>"
               "<input type='text' class='api-input' name='sky_key' placeholder='光遇Key' value='" + sky_api_key + "'></div>"
               
                "<div class='box'><h3>📋 TickTick (滴答清单)</h3>"
                "<input type='text' class='api-input' name='tt_token' placeholder='API Token' value='" + tt_token + "'>"
                "<select class='api-input' name='tt_region'>"
                "<option value='0' " + String(tt_region==0?"selected":"") + ">TickTick 国际版</option>"
                "<option value='1' " + String(tt_region==1?"selected":"") + ">滴答清单国内版</option></select>"
                "<select class='api-input' name='tt_pid'>"
                "<option value=''>所有清单（合并显示）</option>";
    for (int i = 0; i < tt_proj_count; i++) {
        h += "<option value='" + tt_proj_ids[i] + "' " + String(tt_project_id == tt_proj_ids[i] ? "selected" : "") + ">" + tt_proj_names[i] + "</option>";
    }
    h += "</select>"
                "<label style='display:flex;align-items:center;gap:8px;margin-top:8px;'>"
                "<input type='checkbox' name='tt_done' value='1' " + String(tt_show_done?"checked":"") + "> 显示已完成（横线划掉）</label>"
                "<input type='text' class='api-input' name='tt_dmax' placeholder='最多显示几条已完成 (默认10)' value='" + String(tt_done_max) + "'></div>"

               "<div class='box'><h3>📅 课表</h3>"
               "<div style='display:flex;gap:5px;margin-top:5px;'><input name='t1' style='border:1px solid #ccc' value='" + class_times[0] + "'><input name='t2' style='border:1px solid #ccc' value='" + class_times[1] + "'><input name='t3' style='border:1px solid #ccc' value='" + class_times[2] + "'><input name='t4' style='border:1px solid #ccc' value='" + class_times[3] + "'></div>"
               "<table><tr><th>周</th><th>一</th><th>二</th><th>三</th><th>四</th></tr>";
    for(int d=0; d<7; d++) {
        h += "<tr><td>" + String(d+1) + "</td>";
        for(int c=0; c<4; c++) h += "<td><input name='d" + String(d+1) + "c" + String(c+1) + "' value='" + timetable[d][c] + "'></td>";
        h += "</tr>";
    }
    h += "</table></div>"
         "<input type='submit' class='btn' value='同步并永久保存'></form></body></html>";
    server.send(200, "text/html", h);
}

void handleSave() {
    if(server.hasArg("ui_theme")) ui_theme = server.arg("ui_theme").toInt();
    if(server.hasArg("wx_url")) weather_api_url = server.arg("wx_url");
    if(server.hasArg("wx_key")) weather_api_key = server.arg("wx_key");
    if(server.hasArg("wx_loc")) weather_location = server.arg("wx_loc");
    if(server.hasArg("sky_url")) sky_api_url = server.arg("sky_url");
    if(server.hasArg("sky_key")) sky_api_key = server.arg("sky_key");
    
    if(server.hasArg("tt_token")) tt_token = server.arg("tt_token");
    if(server.hasArg("tt_region")) tt_region = server.arg("tt_region").toInt();
    if(server.hasArg("tt_pid")) tt_project_id = server.arg("tt_pid");
    tt_show_done = server.hasArg("tt_done");
    if(server.hasArg("tt_dmax")) tt_done_max = server.arg("tt_dmax").toInt();

    for(int c=0; c<4; c++) if(server.hasArg("t"+String(c+1))) class_times[c] = server.arg("t"+String(c+1));
    for(int d=0; d<7; d++) for(int c=0; c<4; c++) if(server.hasArg("d"+String(d+1)+"c"+String(c+1))) timetable[d][c] = server.arg("d"+String(d+1)+"c"+String(c+1));
    
    saveData();
    server.send(200, "text/html", "<html><head><meta charset='utf-8'></head><body><h2 style='text-align:center;margin-top:50px;'>数据已写入！正在自动换取 Token 并刷新...</h2><script>setTimeout(()=>location.href='/', 3000);</script></body></html>");
    needs_refresh = true;
}

void configModeCallback (WiFiManager *myWiFiManager) {
    canvas_bw = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    canvas_red = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    if(canvas_bw && canvas_red) {
        canvas_bw->fillScreen(1); canvas_red->fillScreen(1);
        canvas_bw->fillRect(200, 140, 400, 200, 0); 
        u8g2.begin(*canvas_bw); 
        u8g2.setFontMode(1); 
        u8g2.setForegroundColor(1); u8g2.setBackgroundColor(0);
        u8g2.setFont(u8g2_font_wqy16_t_gb2312); 
        u8g2.setCursor(240, 200); u8g2.print("【配网模式】等待连接");
        drawRedAccent(240, 240, 320, 2); 
        u8g2.setFont(u8g2_font_logisoso32_tn);
        u8g2.setCursor(240, 300); u8g2.print(myWiFiManager->getConfigPortalSSID().c_str());
        EPD_7IN5B_V2_Init_old(); EPD_7IN5B_V2_Display_old((UBYTE*)canvas_bw->getBuffer(), (UBYTE*)canvas_red->getBuffer()); EPD_7IN5B_V2_Sleep_old();
    }
    if(canvas_bw) delete canvas_bw; if(canvas_red) delete canvas_red;
}

void syncTime() {
    struct tm ti;
    if (getLocalTime(&ti)) { cur_month = ti.tm_mon + 1; cur_day = ti.tm_mday; cur_weekday = (ti.tm_wday == 0) ? 7 : ti.tm_wday; cur_hour = ti.tm_hour; cur_min = ti.tm_min; }
}

void setup() {
    Serial.begin(115200); delay(1000);
    DEV_Module_Init();
    loadData(); 
    WiFiManager wm; wm.setAPCallback(configModeCallback);
    if(!wm.autoConnect("E-Paper-AP")) { delay(3000); ESP.restart(); }
    WiFi.mode(WIFI_STA);
    configTime(8 * 3600, 0, "ntp.aliyun.com");
    syncTime(); 
    
    fetchWeather(); 
    fetchSkyTasks();
    fetchTickTickTasks(); 
    
    show_sky_now = checkShouldShowSky(); current_active_class_index = checkCurrentClassIndex();
    server.on("/", handleRoot); server.on("/save", HTTP_POST, handleSave); server.begin();
    performDisplayUpdate(); last_sync = millis();
}

void loop() {
    server.handleClient();

    if (millis() - last_sec_tick > 1000) {
        last_sec_tick = millis();
        struct tm ti;
        if (getLocalTime(&ti)) {
            static int last_min = -1;
            if (ti.tm_min != last_min) {
                last_min = ti.tm_min;
                cur_month = ti.tm_mon + 1; cur_day = ti.tm_mday; cur_weekday = (ti.tm_wday == 0) ? 7 : ti.tm_wday; cur_hour = ti.tm_hour; cur_min = ti.tm_min;
                bool new_sky_mode = checkShouldShowSky(); int new_class_idx = checkCurrentClassIndex();
                
                if (new_sky_mode != show_sky_now || new_class_idx != current_active_class_index || cur_min == 0) {
                    show_sky_now = new_sky_mode; current_active_class_index = new_class_idx; needs_refresh = true; 
                } else {
                    needs_partial_refresh = true; 
                }
            }
        }
    }
    
    static unsigned long last_tt_poll = 0;
    if (tt_token != "" && millis() - last_tt_poll > 60000 && !needs_refresh) {
        last_tt_poll = millis();
        String memo_before = current_memo;
        fetchTickTickTasks();
        if (current_memo != memo_before) {
            needs_todo_partial = true;
        }
    }
    
    if (needs_refresh) { 
        syncTime(); 
        fetchWeather(); 
        fetchSkyTasks(); 
        fetchTickTickTasks(); 
        performDisplayUpdate(); 
        needs_refresh = false; 
        needs_partial_refresh = false; 
        needs_todo_partial = false; 
        last_sync = millis(); 
    } else {
        if (needs_todo_partial) {
            updateTodoPartial();
            needs_todo_partial = false;
        }
        if (needs_partial_refresh) {
            updateMinutePartial();
            needs_partial_refresh = false;
        }
    }
    delay(10);
}