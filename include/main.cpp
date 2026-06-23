#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WiFiManager.h>
#include <time.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <Preferences.h>

// 核心图形库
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
String current_memo = "1. UEG控制台图纸级还原\n2. 红黑巨无霸时钟已上线\n3. 倒计时排版像素级重构\n4. 长文本超过15字智能截断\n5. 悬浮红线，告别死板表格\n6. 这块屏幕现在太酷了！";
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
// ★ 核心绝招：在黑底中绘制极致纯红的标尺线
// ==========================================
void drawRedAccent(int x, int y, int w, int h) {
    canvas_bw->fillRect(x, y, w, h, 1); 
    canvas_red->fillRect(x, y, w, h, 0);
}

// ==========================================
// ★ UTF-8 智能截断算法 (防止长任务破坏排版)
// ==========================================
String truncateUTF8(String str, int maxChars) {
    int byteCount = 0;
    int charCount = 0;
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
// 4. 存储、API 与状态解析
// ==========================================
void loadData() {
    prefs.begin("table", true);
    for(int d=0; d<7; d++) {
        for(int c=0; c<4; c++) timetable[d][c] = prefs.getString(("d" + String(d+1) + "c" + String(c+1)).c_str(), "空");
    }
    for(int c=0; c<4; c++) class_times[c] = prefs.getString(("t" + String(c+1)).c_str(), class_times[c]);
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
        for(int c=0; c<4; c++) prefs.putString(("d" + String(d+1) + "c" + String(c+1)).c_str(), timetable[d][c]);
    }
    for(int c=0; c<4; c++) prefs.putString(("t" + String(c+1)).c_str(), class_times[c]);
    prefs.putString("memo", current_memo);
    prefs.putString("sky_url", sky_api_url);
    prefs.putString("sky_key", sky_api_key);
    prefs.putString("wx_url", weather_api_url);
    prefs.putString("wx_key", weather_api_key);
    prefs.putString("wx_loc", weather_location);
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
            } else { sky_tasks[0] = "API 拒绝请求！"; }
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

// 适配暗黑模式的纯白天气图标
void drawDarkWeatherIcon(int x, int y, int code) {
    if (code == 0) { 
        canvas_bw->fillCircle(x+20, y+20, 15, 1); 
        canvas_bw->fillCircle(x+20, y+20, 11, 0); 
        for(int i=0; i<8; i++){ 
            float rad = i * 45 * 3.14 / 180;
            canvas_bw->drawLine(x+20+cos(rad)*18, y+20+sin(rad)*18, x+20+cos(rad)*25, y+20+sin(rad)*25, 1); 
        }
    } else if (code == 1) { 
        canvas_bw->fillCircle(x+15, y+24, 10, 1); canvas_bw->fillCircle(x+25, y+16, 14, 1); canvas_bw->fillCircle(x+35, y+24, 10, 1);
        canvas_bw->fillRect(x+15, y+20, 20, 14, 1);
        canvas_bw->fillCircle(x+15, y+24, 8, 0); canvas_bw->fillCircle(x+25, y+16, 12, 0); canvas_bw->fillCircle(x+35, y+24, 8, 0);
        canvas_bw->fillRect(x+15, y+20, 20, 12, 0);
    } else if (code == 2 || code == 3) { 
        canvas_bw->fillCircle(x+15, y+20, 10, 1); canvas_bw->fillCircle(x+25, y+12, 14, 1); canvas_bw->fillCircle(x+35, y+20, 10, 1);
        canvas_bw->fillRect(x+15, y+16, 20, 14, 1);
        if (code == 2) {
            canvas_bw->drawLine(x+15, y+32, x+9, y+42, 1); canvas_bw->drawLine(x+25, y+32, x+19, y+42, 1); canvas_bw->drawLine(x+35, y+32, x+29, y+42, 1);
        } else {
            canvas_bw->drawLine(x+15, y+34, x+23, y+42, 1); canvas_bw->drawLine(x+23, y+34, x+15, y+42, 1);
            canvas_bw->drawLine(x+27, y+34, x+35, y+42, 1); canvas_bw->drawLine(x+35, y+34, x+27, y+42, 1);
        }
    }
}

// ==========================================
// 5. UI 绘制逻辑 (完美复刻设计图)
// ==========================================
void drawMainUI() {
    canvas_bw->fillScreen(1);  
    canvas_red->fillScreen(1); 
    u8g2.setFontMode(0); 
    
    // ==============================================
    // 左侧模块 (纯黑底，缝隙极限压缩为10px)
    // ==============================================

    // --- 模块1：左上 倒计时图纸重构 ---
    canvas_bw->fillRoundRect(10, 10, 330, 140, 30, 0); 
    u8g2.begin(*canvas_bw); u8g2.setForegroundColor(1); u8g2.setBackgroundColor(0);
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    
    // "距离今日结束" - 伪加粗模拟"次大"字体
    u8g2.setCursor(30, 45); u8g2.print("距离今日结束");
    u8g2.setCursor(31, 45); u8g2.print("距离今日结束"); 
    
    // 左侧悬浮红线
    drawRedAccent(80, 65, 3, 55); 
    
    // "还有 16 小时" 错落排版
    u8g2.setCursor(95, 85); u8g2.print("还有");
    
    int hours_left = 24 - cur_hour;
    float time_pct = ((cur_hour * 60.0) + cur_min) / 1440.0 * 100.0;
    
    u8g2.begin(*canvas_red); u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
    u8g2.setFont(u8g2_font_logisoso42_tn);
    u8g2.setCursor(140, 100); u8g2.printf("%d", hours_left);
    
    u8g2.begin(*canvas_bw); u8g2.setForegroundColor(1); u8g2.setBackgroundColor(0);
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    u8g2.setCursor(215, 85); u8g2.print("小时");
    
    // "今日已经过去" 底部收尾
    u8g2.setCursor(95, 120); u8g2.print("今日已经过去 " + String(time_pct, 1) + "%"); 


    // --- 模块2：左中 今日任务 ---
    canvas_bw->fillRoundRect(10, 160, 330, 150, 30, 0); 
    u8g2.begin(*canvas_bw); u8g2.setForegroundColor(1); u8g2.setBackgroundColor(0);
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    
    u8g2.setCursor(105, 195); u8g2.print(!show_sky_now ? "今日行程/课表" : "光遇今日任务");
    // 不连接边缘的分割线
    drawRedAccent(50, 210, 250, 2); 
    
    int today_idx = cur_weekday - 1;
    for(int i=0; i<4; i++) {
        String txt = (!show_sky_now) ? (String(i+1) + ". " + timetable[today_idx][i]) : sky_tasks[i];
        // 智能截断超过15个字的长文本
        txt = truncateUTF8(txt, 15);
        u8g2.setCursor(40, 240 + i*20); 
        u8g2.print(txt);
    }

    // --- 模块3：左下 天气监控 ---
    canvas_bw->fillRoundRect(10, 320, 330, 150, 30, 0); 
    drawRedAccent(40, 340, 3, 20); // 左侧极短强调线
    
    u8g2.begin(*canvas_bw); u8g2.setForegroundColor(1); u8g2.setBackgroundColor(0);
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    u8g2.setCursor(50, 358); u8g2.print("今日天气");
    
    drawDarkWeatherIcon(40, 385, current_weather_code); 
    
    u8g2.begin(*canvas_red); u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
    if(will_rain_today) u8g2.setCursor(35, 450); else u8g2.setCursor(35, 450); 
    u8g2.print(current_weather_text + " " + current_temp); // 红色天气预警落款

    // 右侧独立的圆角纯白线框 (不连接)
    canvas_bw->drawRoundRect(150, 335, 170, 50, 25, 1); 
    canvas_bw->drawRoundRect(150, 395, 170, 50, 25, 1); 
    
    u8g2.begin(*canvas_bw); u8g2.setForegroundColor(1); u8g2.setBackgroundColor(0);
    u8g2.setCursor(165, 365); u8g2.print("湿度");
    u8g2.setCursor(240, 365); u8g2.print("78%"); 
    
    u8g2.setCursor(165, 425); u8g2.print("温度");
    
    int temp_val = current_temp.substring(0, current_temp.indexOf("-")).toInt();
    u8g2.setFont(u8g2_font_logisoso32_tn);
    u8g2.setCursor(220, 435); 
    if(current_temp == "--°C") u8g2.print("--"); else u8g2.printf("%d", temp_val);
    
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    u8g2.setCursor(285, 425); u8g2.print("°C");


    // ==============================================
    // 右侧模块 (纯白底)
    // ==============================================

    // --- 模块4：右上 完美图纸时钟 ---
    canvas_bw->drawRect(350, 10, 440, 160, 0); 
    canvas_red->fillRect(365, 25, 3, 130, 0); // 只有左侧红线，去掉了底部
    
    // 日期 - 月份 (变大)
    u8g2.begin(*canvas_bw); u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
    u8g2.setFont(u8g2_font_logisoso42_tn);
    u8g2.setCursor(380, 80); u8g2.printf("%d", cur_month);
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    u8g2.setCursor(440, 75); u8g2.print("月");

    // 日期 - 日数 (变大)
    u8g2.begin(*canvas_red); u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
    u8g2.setFont(u8g2_font_logisoso42_tn);
    u8g2.setCursor(380, 140); u8g2.printf("%d", cur_day);
    u8g2.begin(*canvas_bw); u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    u8g2.setCursor(440, 135); u8g2.print("日");

    // 时间 - 极致红色巨幅数字 (铺满)
    u8g2.begin(*canvas_red); u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
    u8g2.setFont(u8g2_font_inb63_mn); // 启用最大的 63px 工业字体铺满空间
    u8g2.setCursor(480, 130); u8g2.printf("%02d:%02d", cur_hour, cur_min);


    // --- 模块5：右下 纯粹极简备忘录瀑布流 ---
    u8g2.begin(*canvas_bw); u8g2.setForegroundColor(0); u8g2.setBackgroundColor(1);
    u8g2.setFont(u8g2_font_wqy16_t_gb2312);
    
    int py = 210; 
    int start = 0;
    while(start < current_memo.length() && py < 470) { 
        int n = current_memo.indexOf('\n', start);
        String l = (n == -1) ? current_memo.substring(start) : current_memo.substring(start, n);
        
        // 每一行前面的自动红色竖线
        canvas_red->fillRect(360, py - 14, 3, 16, 0);
        
        u8g2.setCursor(380, py); u8g2.print(l);
        
        py += 35; 
        if(n == -1) break; 
        start = n + 1;
    }
}

// ==========================================
// 6. 核心更新任务调度
// ==========================================
void performDisplayUpdate() {
    Serial.println("\n--- Starting Hardware Refresh Cycle ---");
    canvas_bw = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    canvas_red = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    
    if (!canvas_bw || !canvas_bw->getBuffer() || !canvas_red || !canvas_red->getBuffer()) {
        Serial.println("CRITICAL ERROR: OOM!");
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
               "<input type='text' class='api-input' name='wx_url' placeholder='API地址' value='" + weather_api_url + "'>"
               "<input type='text' class='api-input' name='wx_key' placeholder='天气私钥' value='" + weather_api_key + "'>"
               "<input type='text' class='api-input' name='wx_loc' placeholder='天气城市' value='" + weather_location + "'><br><br>"
               "<input type='text' class='api-input' name='sky_url' placeholder='API地址' value='" + sky_api_url + "'>"
               "<input type='text' class='api-input' name='sky_key' placeholder='光遇 API Key' value='" + sky_api_key + "'></div>"
               "<div class='box'><h3>📅 作息与课表矩阵</h3>"
               "<div style='display:flex;gap:5px;margin-top:5px;'><input name='t1' style='border:1px solid #ccc' value='" + class_times[0] + "'><input name='t2' style='border:1px solid #ccc' value='" + class_times[1] + "'><input name='t3' style='border:1px solid #ccc' value='" + class_times[2] + "'><input name='t4' style='border:1px solid #ccc' value='" + class_times[3] + "'></div>"
               "<table><tr><th>周</th><th>一</th><th>二</th><th>三</th><th>四</th></tr>";
    for(int d=0; d<7; d++) {
        h += "<tr><td>" + String(d+1) + "</td>";
        for(int c=0; c<4; c++) h += "<td><input name='d" + String(d+1) + "c" + String(c+1) + "' value='" + timetable[d][c] + "'></td>";
        h += "</tr>";
    }
    h += "</table></div><div class='box'><h3>📝 备忘区(自动加红标尺)</h3><textarea name='memo'>" + current_memo + "</textarea></div>"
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
    for(int d=0; d<7; d++) for(int c=0; c<4; c++) if(server.hasArg("d"+String(d+1)+"c"+String(c+1))) timetable[d][c] = server.arg("d"+String(d+1)+"c"+String(c+1));
    if(server.hasArg("memo")) current_memo = server.arg("memo");
    saveData();
    server.send(200, "text/html", "<html><head><meta charset='utf-8'></head><body><h2 style='text-align:center;margin-top:50px;'>数据已写入！正在刷新墨水屏...</h2><script>setTimeout(()=>location.href='/', 3000);</script></body></html>");
    needs_refresh = true;
}

void configModeCallback (WiFiManager *myWiFiManager) {
    canvas_bw = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    canvas_red = new GFXcanvas1(EPD_WIDTH, EPD_HEIGHT);
    if(canvas_bw && canvas_red) {
        canvas_bw->fillScreen(1); canvas_red->fillScreen(1);
        canvas_bw->fillRoundRect(200, 140, 400, 200, 20, 0); 
        u8g2.begin(*canvas_bw); u8g2.setForegroundColor(1); u8g2.setBackgroundColor(0);
        u8g2.setFont(u8g2_font_wqy16_t_gb2312); 
        u8g2.setCursor(240, 200); u8g2.print("【配网模式】等待手机连接");
        
        drawRedAccent(240, 240, 320, 2); 
        
        u8g2.setFont(u8g2_font_logisoso32_tn);
        u8g2.setCursor(240, 300); u8g2.print(myWiFiManager->getConfigPortalSSID());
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
    syncTime(); fetchWeather(); fetchSkyTasks();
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
                }
            }
        }
    }
    if (needs_refresh) { syncTime(); fetchWeather(); fetchSkyTasks(); performDisplayUpdate(); needs_refresh = false; last_sync = millis(); }
    delay(10);
}