#pragma once
#include <stdint.h>

// =============================================================
//  ESP32 新风 + 静电前置器 联动控制器
//  所有可调参数集中在这里，方便你按现场情况改
// =============================================================

// ---------------- 引脚定义 ----------------
// 说明：以 ESP32-S3-DevKitC-1 (N16R8) 为准。
// 12/13 是普通 GPIO，避开了 USB-JTAG(GPIO19/20)、Flash 与 PSRAM 占用的引脚。
#define PIN_RELAY_ION   12   // 继电器 1 → 高压静电前置器 (霍尼韦尔 FC400B)
#define PIN_RELAY_FAN   13   // 继电器 2 → 新风机 (曼瑞德 NET.150)
#define PIN_STATUS_LED  48   // 板载 RGB LED，显示当前状态
#define PIN_BOOT_BUTTON 0    // 板载 BOOT 键：短按 = 立即全关（物理急停）

// 继电器极性。
// 市面多数光耦继电器模块是「低电平触发」：IN 拉低 → 继电器吸合。
// 如果你的模块标注「高电平触发」，把这里改成 false。
constexpr bool RELAY_ACTIVE_LOW = true;

// ---------------- 联动时序（毫秒）----------------
constexpr uint32_t ION_WARMUP_MS   = 3000;   // 静电高压建立后等 3 秒再开风机
constexpr uint32_t FAN_SPINUP_MS   = 2000;   // 风机启动稳定 2 秒后算运行中
constexpr uint32_t FAN_SPINDOWN_MS = 10000;  // 关风机后继续抽气 10 秒（排空粉尘）
constexpr uint32_t ION_COOLDOWN_MS = 2000;   // 断高压前留 2 秒泄放

// 安全看门狗：主循环停摆超过这个时间，就强制断开两路输出。
// 万一程序跑飞或卡死，绝不允许 220V 侧一直带电。
// 方向是「宁可误断、不可带电」，所以阈值可以偏大（30 秒）。
constexpr uint32_t SAFETY_TIMEOUT_MS = 30000;

// ---------------- WiFi / 配网 ----------------
constexpr const char* AP_SSID_PREFIX = "AirControl-";  // 配网热点前缀
constexpr const char* AP_PASSWORD    = "air12345";      // 配网热点密码
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 15000;    // 连已保存 WiFi 的最长等待
constexpr uint32_t AP_PORTAL_TIMEOUT_MS     = 180000;  // 配网模式超时（3 分钟后重启）
constexpr uint32_t STATUS_PUSH_INTERVAL_MS  = 1000;    // 页面状态刷新间隔

// ---------------- 其他 ----------------
constexpr uint32_t SERIAL_BAUD = 115200;
constexpr uint16_t HTTP_PORT  = 80;
