# 7.5inch E-Ink 备忘录

基于 ESP32 + Waveshare 7.5inch B V2 墨水屏的 WiFi 备忘录，使用 U8g2 渲染中文。

## 功能

- **U8g2 中文渲染** — `u8g2_font_wqy16_t_gb2312` / `u8g2_font_wqy12_t_gb2312`，支持中英文混排
- **自动换行** — 逐 UTF-8 字符判断宽度，超出自动换行
- **红黑双色** — 红色标题栏 + 黑色正文，利用 7.5inch B V2 红黑双色能力
- **网页后台** — WiFi 配网后访问设备 IP，在线编辑备忘录
- **持久存储** — ESP32 Preferences 保存，重启不丢失
- **配网引导** — 首次上电在墨水屏显示配网提示
- **NTP 时间** — 自动同步，底栏显示更新时间和 IP

## 屏幕布局

```
┌──────────────────────────────────────────┐  红色标题栏
│  备 忘 录                    6月23日 周一 │
├──────────────────────────────────────────┤  黑色分隔线
│                                          │
│  1. 墨水屏驱动初始化成功                  │
│  2. U8g2 字体渲染正常                    │
│  3. 通过网页后台编辑备忘录                │
│  4. 重启后数据自动保存                    │
│                                          │
├──────────────────────────────────────────┤
│  更新 14:30               IP: 192.168.x.x│
└──────────────────────────────────────────┘
```

## 工作流程

1. 上电 → WiFi 配网（首次）→ NTP 同步时间
2. 绘制 UI 到 GFXcanvas1 双缓冲区（黑 + 红）
3. 缓冲区直接传给 Waveshare 驱动刷新墨水屏
4. 手机/电脑访问设备 IP → 编辑备忘录 → 保存后自动刷新

## 依赖库

| 库 | 用途 |
|----|------|
| `olikraus/U8g2` | U8g2 核心 |
| `olikraus/U8g2_for_Adafruit_GFX` | U8g2 字体桥接到 Adafruit_GFX |
| `adafruit/Adafruit GFX Library` | GFXcanvas1 双缓冲区 |
| `bblanchon/ArduinoJson` | JSON 解析（预留扩展） |
| `WiFiManager` | ESP32 自动配网 |

## 项目结构

```
include/
├── main.cpp              # 主程序
├── EPD.h                 # 墨水屏驱动总头文件
├── DEV_Config.h/.cpp     # 底层 SPI/GPIO 驱动
├── GUI_Paint.h           # Waveshare 绘图库（未使用，U8g2 替代）
├── fonts.h / font*.cpp   # Waveshare 字体（未使用）
└── utility/
    ├── EPD_7in5b_V2.h/.cpp     # 7.5inch B V2 驱动
    ├── EPD_7in5b_V2_old.h/.cpp # 旧版驱动
    └── ...
```

## 注意

- 当前 SPI 使用软件模拟（bit-banging），刷新 96KB 数据约需数秒
- 如需提速可将 `DEV_Config.cpp` 改为硬件 SPI
