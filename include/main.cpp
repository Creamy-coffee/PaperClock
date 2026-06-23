#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WiFiManager.h>
#include <time.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <Preferences.h>

// 核心图形库保留
#include <Adafruit_GFX.h>
#include <U8g2_for_Adafruit_GFX.h>

// 仅引入微雪底层硬件驱动
#include "DEV_Config.h"
#include "EPD.h"

// ==========================================
// 1. 屏幕分辨率 (7.5寸 800x480)
// ==========================================
#define EPD_WIDTH    800
#define EPD_HEIGHT   480

// ==========================================
// 2. 硬件与存储对象 (动态指针分配，防止爆内存)
// ==========================================
GFXcanvas1* canvas_bw = nullptr;
GFXcanvas1* canvas_red = nullptr;
U8G2_FOR_ADAFRUIT_GFX u8g2;
Preferences prefs;

// ==========================================
// 3. 全局数据
// ==========================================
WebServer server(80);
String current_memo = "1. 抛弃沉闷边框，拥抱高级留白\n2. 享受安静，代码极简重构完成\n3. 杂志排版与网格系统完美呈现\n4. API解析回滚至最稳定版本";
String sky_tasks[4] = {"未配置光遇 API", "请在网页后台设置", "", ""}; 
String timetable[7][4]; 
String class_times[4] = {"08:30-10:10", "10:30-12:10", "14:30-16:10", "16:30-18:10"}; 

// API 动态配置变量 
String sky_api_url = "https://api.t1qq.com/api/sky/gyrw";
String sky_api_key = ""; 
String weather_api_url = "http://api.seniverse.com/v3/weather/daily.json";
String weather_api_key = ""; 
String weather_location = "ip"; 

// 天气数据缓存
int current_weather_code = 0; 
String current_weather_text = "未知";
String current_temp = "--";
String rain_warning = "未配置天气API";
bool will_rain_today = false;

// 状态机制变量
bool show_sky_now = false; 
int current_active_class_index = -1; 
bool needs_refresh = false;

int cur_month = 1, cur_day = 1, cur_weekday = 1;
int cur_hour = 12, cur_min = 0;
unsigned long last_sync = 0; 
unsigned long last_sec_tick = 0; 

// ==========================================
// 4. 存储、API 与状态解析算法
// ==========================================
void loadData() {
    prefs.begin("table", true);
    for(int d=0; d<7; d++) {
        for(int c=0; c<4; c++) {
            timetable[d][c] = prefs.getString(("d" + String(d+1) + "c" + String(c+1)).c_str(), "空");
        }
    }
    for(int c=0; c<4; c++) {
        class_times[c] = prefs.getString(("t" + String(c+1)).c_str(), class_times[c]);
    }
    current_memo = prefs.getString("memo", current_memo);
    sky_api_url = prefs.getString("sky_url", sky_api_url);
    sky_api_key = prefs.getString("sky_key", sky_api_key);
    weather_api_url = prefs.getString("wx_url", weather_api_url);
    weather_api_key = prefs.getString("wx_key", weather_api_key);
    weather_location = prefs.getString("wx_loc", weather_location);
    prefs.end();
}

void saveData() {
    prefs.begin("table", false);
    for(int d=0; d<7; d++) {
        for(int c=0; c<4; c++) {
            prefs.putString(("d" + String(d+1) + "c" + String(c+1)).c_str(), timetable[d][c]);
        }
    }
    for(int c=0; c<4; c++) {
        prefs.putString(("t" + String(c+1)).c_str(), class_times[c]);
    }
    prefs.putString("memo", current_memo);
    prefs.putString("sky_url", sky_api_url);
    prefs.putString("sky_key", sky_api_key);
    prefs.putString("wx_url", weather_api_url);
    prefs.putString("wx_key", weather_api_key);
    prefs.putString("wx_loc", weather_location);
    prefs.end();
}

// ⚠️ 回滚到你原本最稳定的 getString() 解析逻辑
void fetchSkyTasks() {
    if (WiFi.status() != WL_CONNECTED) {
        sky_tasks[0] = "WiFi未连接"; return;
    }
    if (sky_api_key == "") {
        sky_tasks[0] = "未配置光遇 API Key";
        sky_tasks[1] = "请在网页后台填入 Key";
        sky_tasks[2] = sky_tasks[3] = "";
        return;
    }
    
    Serial.println("Fetching Sky Tasks...");
    WiFiClientSecure client; 
    client.setInsecure(); 
    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(8000); 
    
    http.begin(client, sky_api_url + "?key=" + sky_api_key);
    http.addHeader("User-Agent", "Mozilla/5.0");
    
    int httpCode = http.GET();
    if (httpCode == HTTP_CODE_OK) {
        // 退回最稳妥的缓冲读取方式
        String payload = http.getString();
        DynamicJsonDocument doc(4096); 
        DeserializationError error = deserializeJson(doc, payload);
        
        if (!error) {
            int api_code = doc["code"].as<int>();
            if (api_code == 200) {
                JsonArray rw = doc["rw"];
                for (int i=0; i<4; i++) {
                    sky_tasks[i] = (i < rw.size()) ? String(i+1) + ". " + rw[i]["text"].as<String>() : "";
                }
            } else {
                sky_tasks[0] = "API 拒绝请求！";
                sky_tasks[1] = "返回码: " + String(api_code);
                sky_tasks[2] = "请检查 Key 是否正确";
                sky_tasks[3] = "";
            }
        } else {
            sky_tasks[0] = "数据解析失败！";
            sky_tasks[1] = error.c_str();
            sky_tasks[2] = sky_tasks[3] = "";
            Serial.println("Sky JSON Error payload: " + payload);
        }
    } else {
        sky_tasks[0] = "网络请求失败！";
        sky_tasks[1] = "HTTP 状态码: " + String(httpCode);
        sky_tasks[2] = sky_tasks[3] = "";
    }
    http.end();
}

// 天气也同步回滚到稳定的 getString()
void fetchWeather() {
    if (WiFi.status() != WL_CONNECTED) return;
    if (weather_api_key == "") {
        current_weather_text = "未配置"; current_temp = "--°C"; rain_warning = "未配置天气 API"; return;
    }
    Serial.println("Fetching Weather...");
    WiFiClient client; HTTPClient http;
    String url = weather_api_url + "?key=" + weather_api_key + "&location=" + weather_location + "&language=zh-Hans&unit=c&start=0&days=1";
    http.begin(client, url);
    if (http.GET() == HTTP_CODE_OK) {
        String payload = http.getString();
        DynamicJsonDocument doc(4096);
        deserializeJson(doc, payload);
        int code = doc["results"][0]["daily"][0]["code_day"].as<int>();
        current_weather_text = doc["results"][0]["daily"][0]["text_day"].as<String>();
        String low = doc["results"][0]["daily"][0]["low"].as<String>();
        String high = doc["results"][0]["daily"][0]["high"].as<String>();
        current_temp = low + "~" + high + "°C";

        if (code <= 3) current_weather_code = 0; 
        else if (code >= 4 && code <= 9) current_weather_code = 1; 
        else if (code >= 10 && code <= 20) current_weather_code = 2; 
        else if (code >= 21 && code <= 25) current_weather_code = 3; 
        else current_weather_code = 1; 

        if (current_weather_text.indexOf("雨") >= 0) {
            will_rain_today = true; rain_warning = "今日有雨，记得带伞";
        } else if (current_weather_text.indexOf("雪") >= 0) {
            will_rain_today = true; rain_warning = "今日有雪，注意保暖";
        } else {
            will_rain_today = false; rain_warning = "今日无雨，放心出行";
        }
    }
    http.end();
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
    int today_idx = cur_weekday - 1;
    int end_time = 0; 
    for(int i=3; i>=0; i--) {
        if(timetable[today_idx][i] != "空" && timetable[today_idx][i] != "") {
            int s_val, e_val; parseTimeStr(class_times[i], s_val, e_val);
            end_time = e_val; break;
        }
    }
    if (end_time == 0) return true;
    return (cur_val > end_time);
}

int checkCurrentClassIndex() {
    int cur_val = cur_hour * 100 + cur_min;
    int today_idx = cur_weekday - 1;
    for(int i=0; i<4; i++) {
        int s_val, e_val; parseTimeStr(class_times[i], s_val, e_val);
        if(cur_val >= s_val && cur_val <= e_val && timetable[today_idx][i] != "空" && timetable[today_idx][i] != "") {
            return i;
        }
    }
    return -1;
}

void drawWeatherIcon(int x, int y, int code) {
    if (code == 0) { // 晴 (红色点缀)
        canvas_red->fillCircle(x+20, y+20, 12, 0);
        for(int i=0; i<8; i++){ 
            float rad = i * 45 * 3.14 / 180;
            canvas_red->drawLine(x+20, y+20, x+20+cos(rad)*22, y+20+sin(rad)*22, 0);
        }
    } else if (code == 1) { // 多云/阴
        canvas_bw->fillCircle(x+12, y+24, 10, 0);
        canvas_bw->fillCircle(x+24, y+16, 14, 0);
        canvas_bw->fillCircle(x+36, y+24, 10, 0);
        canvas_bw->fillRect(x+12, y+20, 24, 16, 0);
    } else if (code == 2) { // 雨
        canvas_bw->fillCircle(x+12, y+20, 10, 0);
        canvas_bw->fillCircle(x+24, y+12, 14, 0);
        canvas_bw->fillCircle(x+36, y+20, 10, 0);
        canvas_bw->fillRect(x+12, y+16, 24, 16, 0);
        canvas_bw->drawLine(x+12, y+32, x+6, y+42, 0);
        canvas_bw->drawLine(x+24, y+32, x+18, y+42, 0);
        canvas_bw->drawLine(x+36, y+32, x+30, y+42, 0);
    } else if (code == 3) { // 雪
        canvas_bw->fillCircle(x+12, y+20, 10, 0);
        canvas_bw->fillCircle(x+24, y+12, 14, 0);
        canvas_bw->fillCircle(x+36, y+20, 10, 0);
        canvas_bw->fillRect(x+12, y+16, 24, 16, 0);
        canvas_bw->drawLine(x+12, y+34, x+20, y+42, 0);
        canvas_bw->drawLine(x+20, y+34, x+12, y+42, 0);
        canvas_bw->drawLine(x+28, y+34, x+36, y+42, 0);
        canvas_bw->drawLine(x+36, y+34, x+28, y+42, 0);
    }
}

// ==========================================
// 5. UI 绘制逻辑 (极简杂志排版)
// ==========================================
void drawMainUI() {
    canvas_bw->fillScreen(1);  
    canvas_red->fillScreen(1); 
    
    // --- 1. 顶部极简星期导航栏 ---
    String ws[] = {"一", "二", "三", "四", "五", "六", "日"};
    int d_w = 800 / 7;
    for (int i = 0; i < 7; i++) {
        int x_center = i * d_w + d_w / 2 - 8;
        if ((i + 1) == cur_weekday) {
            canvas_red->fillRoundRect(i * d_w + 20, 12, d_w - 40, 32, 6, 0); 
            u8g2.begin(*canvas_red); 
            u8g2.setForegroundColor(1); u8g2.setBackgroundColor(0); 
            u8g2.setFontMode(0);
            u8g2.setFont(u8g2_font_wqy16_t_gb2312);
            u8g2.setCursor(x_center, 34); u8g2.print(ws[i]);
        } else {
            u8g2.begin(*canvas_bw); 
            u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1); 
            u8g2.setFontMode(0);
            u8g2.setFont(u8g2_font_wqy16_t_gb2312);
            u8g2.setCursor(x_center, 34); u8g2.print(ws[i]);
        }
    }
    canvas_bw->drawLine(30, 58, 770, 58, 0);

    // --- 2. 左侧控制中枢 ---
    u8g2.begin(*canvas_bw); 
    u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
    
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    u8g2.setCursor(40, 110); u8g2.printf("%d月", cur_month);
    
    u8g2.setFont(u8g2_font_logisoso58_tn);
    u8g2.setCursor(30, 185); u8g2.printf("%02d", cur_day);
    
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    u8g2.setCursor(120, 180); u8g2.print("日");
    
    drawWeatherIcon(40, 230, current_weather_code);
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    u8g2.setCursor(100, 250); u8g2.print(current_weather_text);
    u8g2.setCursor(100, 275); u8g2.print(current_temp);
    
    if (will_rain_today) {
        canvas_red->fillRoundRect(35, 330, 210, 40, 6, 0); 
        u8g2.begin(*canvas_red); 
        u8g2.setForegroundColor(1); u8g2.setBackgroundColor(0); 
        u8g2.setFont(u8g2_font_wqy16_t_gb2312);
        u8g2.setCursor(65, 356); u8g2.print(rain_warning);
    }

    u8g2.begin(*canvas_bw); 
    u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
    u8g2.setFont(u8g2_font_wqy12_t_gb2312);
    u8g2.setCursor(35, 440); u8g2.printf("系统最后同步: %02d:%02d", cur_hour, cur_min);

    canvas_bw->drawLine(270, 85, 270, 445, 0);

    // --- 3. 右上侧区域：灵感与备忘清单 ---
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    u8g2.setCursor(320, 110); u8g2.print("备忘清单 / NOTES");
    canvas_red->fillCircle(305, 105, 4, 0); 

    int py = 160; int start = 0;
    while(start < current_memo.length() && py < 280) {
        int n = current_memo.indexOf('\n', start);
        String l = (n == -1) ? current_memo.substring(start) : current_memo.substring(start, n);
        u8g2.setCursor(320, py); u8g2.print(l);
        py += 40; 
        if(n == -1) break; start = n + 1;
    }

    canvas_bw->drawLine(290, 305, 770, 305, 0);

    // --- 4. 右下侧区域：任务规划网格 ---
    int today_idx = cur_weekday - 1;

    if (!show_sky_now) {
        u8g2.setCursor(320, 345); u8g2.print("今日规划 / AGENDA");
        canvas_red->fillCircle(305, 340, 4, 0);

        for(int i=0; i<4; i++) {
            int col = i % 2; 
            int row = i / 2; 
            int px = 320 + col * 240;
            int py_item = 395 + row * 45;

            String txt = String(i+1) + ". " + timetable[today_idx][i];

            if(i == current_active_class_index) {
                canvas_red->fillRoundRect(px - 10, py_item - 20, 220, 32, 6, 0); 
                u8g2.begin(*canvas_red); 
                u8g2.setForegroundColor(1); u8g2.setBackgroundColor(0); 
                u8g2.setFont(u8g2_font_wqy16_t_gb2312);
                u8g2.setCursor(px, py_item); u8g2.print(txt);
            } else {
                u8g2.begin(*canvas_bw); 
                u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1); 
                u8g2.setFont(u8g2_font_wqy16_t_gb2312);
                u8g2.setCursor(px, py_item); u8g2.print(txt);
            }
        }
    } else {
        u8g2.begin(*canvas_red); 
        u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1); 
        u8g2.setCursor(320, 345); u8g2.print("光遇任务 / SKY TASKS");
        canvas_red->fillCircle(305, 340, 4, 0);
        
        u8g2.begin(*canvas_bw); 
        u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
        for(int i=0; i<4; i++) {
            u8g2.setFont(u8g2_font_wqy16_t_gb2312);
            u8g2.setCursor(320, 395 + i*28); u8g2.print(sky_tasks[i]);
        }
    }
}

// ==========================================
// 6. 核心更新任务调度
// ==========================================
void performDisplayUpdate() {
    Serial.println("\n--- Starting Hardware Refresh Cycle ---");
    Serial.println("Allocating 96KB of SRAM for Canvases...");
    
    canvas_bw = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    canvas_red = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    
    if (!canvas_bw || !canvas_bw->getBuffer() || !canvas_red || !canvas_red->getBuffer()) {
        Serial.println("CRITICAL ERROR: OOM! Cannot allocate framebuffer.");
        if (canvas_bw) { delete canvas_bw; canvas_bw = nullptr; }
        if (canvas_red) { delete canvas_red; canvas_red = nullptr; }
        return; 
    }

    Serial.println("Drawing to virtual framebuffer...");
    drawMainUI();

    Serial.println("Pushing buffer via SPI to Waveshare...");
    EPD_7IN5B_V2_Init_old();
    delay(10); 
    EPD_7IN5B_V2_Display_old((UBYTE*)canvas_bw->getBuffer(), (UBYTE*)canvas_red->getBuffer());
    delay(200);
    EPD_7IN5B_V2_Sleep_old();

    Serial.println("Destroying canvas & Releasing memory.");
    delete canvas_bw; canvas_bw = nullptr;
    delete canvas_red; canvas_red = nullptr;
    Serial.println("Refresh Finished successfully!\n");
}

// ==========================================
// 7. 网络控制台
// ==========================================
void handleRoot() {
    String h = "<html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width, initial-scale=1'>"
               "<style>body{font-family:sans-serif;background:#eee;padding:10px} .box{background:#fff;padding:15px;border-radius:8px;margin-bottom:15px;box-shadow:0 2px 5px rgba(0,0,0,0.1);}"
               "h3{color:#333;margin-top:0;} table{width:100%;border-collapse:collapse;margin-top:10px;text-align:center;} "
               "th,td{border:1px solid #ccc;padding:2px;background:#fff} input{width:100%;border:none;outline:none;text-align:center;padding:5px;box-sizing:border-box;} "
               "textarea{width:100%;height:150px;padding:10px;box-sizing:border-box;} .api-input{text-align:left;border:1px solid #ccc;border-radius:4px;margin-bottom:5px;} "
               ".btn{background:#e74c3c;color:#fff;padding:15px;border:none;width:100%;border-radius:5px;font-weight:bold;font-size:16px;}</style></head><body>"
               "<form action='/save' method='POST'>"
               
               "<div class='box'><h3>⚙️ API 与数据源设置</h3>"
               "<b>☁️ 心知天气配置：</b><br>"
               "<input type='text' class='api-input' name='wx_url' placeholder='API地址' value='" + weather_api_url + "'>"
               "<input type='text' class='api-input' name='wx_key' placeholder='天气私钥 (必填)' value='" + weather_api_key + "'>"
               "<input type='text' class='api-input' name='wx_loc' placeholder='天气城市 (如: hengyang 或 ip)' value='" + weather_location + "'><br><br>"
               "<b>✨ 光遇任务配置：</b><br>"
               "<input type='text' class='api-input' name='sky_url' placeholder='API地址' value='" + sky_api_url + "'>"
               "<input type='text' class='api-input' name='sky_key' placeholder='光遇 API Key (必填)' value='" + sky_api_key + "'></div>"
               
               "<div class='box'><h3>📅 作息与课表矩阵</h3>"
               "<b>作息时间设置 (HH:MM-HH:MM)：</b><br><div style='display:flex;gap:5px;margin-top:5px;'>"
               "<input name='t1' style='border:1px solid #ccc' value='" + class_times[0] + "'><input name='t2' style='border:1px solid #ccc' value='" + class_times[1] + "'>"
               "<input name='t3' style='border:1px solid #ccc' value='" + class_times[2] + "'><input name='t4' style='border:1px solid #ccc' value='" + class_times[3] + "'></div>"
               "<table><tr><th>周</th><th>一</th><th>二</th><th>三</th><th>四</th></tr>";
    for(int d=0; d<7; d++) {
        h += "<tr><td>" + String(d+1) + "</td>";
        for(int c=0; c<4; c++) h += "<td><input name='d" + String(d+1) + "c" + String(c+1) + "' value='" + timetable[d][c] + "'></td>";
        h += "</tr>";
    }
    h += "</table></div>"
         "<div class='box'><h3>📝 超级便签区</h3><textarea name='memo'>" + current_memo + "</textarea></div>"
         "<input type='submit' class='btn' value='同步并永久保存'></form></body></html>";
    server.send(200, "text/html", h);
}

void handleSave() {
    if(server.hasArg("wx_url")) weather_api_url = server.arg("wx_url");
    if(server.hasArg("wx_key")) weather_api_key = server.arg("wx_key");
    if(server.hasArg("wx_loc")) weather_location = server.arg("wx_loc");
    if(server.hasArg("sky_url")) sky_api_url = server.arg("sky_url");
    if(server.hasArg("sky_key")) sky_api_key = server.arg("sky_key");
    
    for(int c=0; c<4; c++) if(server.hasArg("t"+String(c+1))) class_times[c] = server.arg("t"+String(c+1));
    for(int d=0; d<7; d++) {
        for(int c=0; c<4; c++) {
            String key = "d" + String(d+1) + "c" + String(c+1);
            if(server.hasArg(key)) timetable[d][c] = server.arg(key);
        }
    }
    if(server.hasArg("memo")) current_memo = server.arg("memo");
    saveData();
    server.send(200, "text/html", "<html><head><meta charset='utf-8'></head><body><h2 style='text-align:center;margin-top:50px;'>数据已写入！正在刷新墨水屏...</h2><script>setTimeout(()=>location.href='/', 3000);</script></body></html>");
    needs_refresh = true;
}

void configModeCallback (WiFiManager *myWiFiManager) {
    Serial.println("Entered AP Mode. Drawing config screen...");
    canvas_bw = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    canvas_red = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    
    if(canvas_bw && canvas_red && canvas_bw->getBuffer() && canvas_red->getBuffer()) {
        canvas_bw->fillScreen(1); canvas_red->fillScreen(1);
        
        u8g2.begin(*canvas_bw); 
        u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
        u8g2.setFont(u8g2_font_wqy16_t_gb2312); 
        u8g2.setCursor(300, 200); u8g2.print("【配网模式】等待连接");
        u8g2.setCursor(300, 240); u8g2.print("请用手机连接WiFi:");
        
        u8g2.begin(*canvas_red); 
        u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
        u8g2.setFont(u8g2_font_logisoso24_tr);
        u8g2.setCursor(300, 300); u8g2.print(myWiFiManager->getConfigPortalSSID());
        
        EPD_7IN5B_V2_Init_old();
        EPD_7IN5B_V2_Display_old((UBYTE*)canvas_bw->getBuffer(), (UBYTE*)canvas_red->getBuffer());
        EPD_7IN5B_V2_Sleep_old();
    }
    
    if(canvas_bw) { delete canvas_bw; canvas_bw = nullptr; }
    if(canvas_red) { delete canvas_red; canvas_red = nullptr; }
}

void syncTime() {
    struct tm ti;
    if (getLocalTime(&ti)) {
        cur_month = ti.tm_mon + 1; cur_day = ti.tm_mday;
        cur_weekday = (ti.tm_wday == 0) ? 7 : ti.tm_wday;
        cur_hour = ti.tm_hour; cur_min = ti.tm_min;
    }
}

void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("\n\n--- System Boot ---");
    
    DEV_Module_Init();
    
    loadData(); 
    
    WiFiManager wm;
    wm.setAPCallback(configModeCallback);
    if(!wm.autoConnect("E-Paper-AP")) { delay(3000); ESP.restart(); }
    WiFi.mode(WIFI_STA);
    
    configTime(8 * 3600, 0, "ntp.aliyun.com");
    syncTime(); 
    fetchWeather(); 
    fetchSkyTasks();
    show_sky_now = checkShouldShowSky(); 
    current_active_class_index = checkCurrentClassIndex();
    
    server.on("/", handleRoot);
    server.on("/save", HTTP_POST, handleSave);
    server.begin();

    // 开机第一刷
    performDisplayUpdate(); 
    last_sync = millis();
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
                cur_month = ti.tm_mon + 1; cur_day = ti.tm_mday;
                cur_weekday = (ti.tm_wday == 0) ? 7 : ti.tm_wday;
                cur_hour = ti.tm_hour; cur_min = ti.tm_min;

                bool new_sky_mode = checkShouldShowSky();
                int new_class_idx = checkCurrentClassIndex();
                
                if (new_sky_mode != show_sky_now || new_class_idx != current_active_class_index || cur_min == 0) {
                    show_sky_now = new_sky_mode;
                    current_active_class_index = new_class_idx;
                    needs_refresh = true; 
                }
            }
        }
    }

    if (needs_refresh) {
        Serial.println("Triggering Event Refresh...");
        syncTime(); fetchWeather(); fetchSkyTasks(); 
        performDisplayUpdate(); 
        needs_refresh = false; last_sync = millis();
    }
    
    delay(10);
}