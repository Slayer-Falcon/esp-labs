#include "air_control.h"

#include <WiFi.h>

// =============================================================
//  联动控制器实现
//
//  安全时序（为什么这么排）：
//   开机：静电先通电 → 高压建立（3s）→ 风机启动。风机带气后静电才有效。
//   关机：风机先停 → 静电继续工作 10s 把残余粉尘抽干净 → 断高压。
//   在关机流程中再次按「关」＝立即全断（急停）。
// =============================================================

namespace {
// 板载状态灯（ESP32-S3-DevKitC-1 上是 GPIO48）。
// 注意：DevKitC-1 原版这颗是 WS2812，用普通 GPIO 驱动只会看到微弱彩色，
// 真正的状态以串口日志和网页为准。
constexpr uint8_t LED_PIN = PIN_STATUS_LED;
constexpr uint8_t LED_OFF_LEVEL = 0;
constexpr uint8_t LED_ON_LEVEL = 1;
}  // namespace

void AirControl::begin() {
  // 先把电平锁存成「断开」再切成输出，避免上电瞬间继电器误吸合。
  // 低电平触发的模块：断开 = 高电平；高电平触发：断开 = 低电平。
  const uint8_t off_level = RELAY_ACTIVE_LOW ? HIGH : LOW;
  digitalWrite(PIN_RELAY_ION, off_level);
  digitalWrite(PIN_RELAY_FAN, off_level);
  pinMode(PIN_RELAY_ION, OUTPUT);
  pinMode(PIN_RELAY_FAN, OUTPUT);

  // 上电默认两路都断开。低压时继电器不得吸合。
  driveIon(false);
  driveFan(false);

  digitalWrite(LED_PIN, LED_OFF_LEVEL);
  pinMode(PIN_STATUS_LED, OUTPUT);
  digitalWrite(LED_PIN, LED_OFF_LEVEL);

  phase_ = Phase::Off;
  ion_on_ = false;
  fan_on_ = false;
  phase_at_ = millis();
  run_start_ = 0;
  last_tick_ms_ = millis();
}

// ---------- 底层继电器驱动 ----------
void AirControl::writeRelay(uint8_t pin, bool on) {
  const bool level = RELAY_ACTIVE_LOW ? !on : on;
  digitalWrite(pin, level ? HIGH : LOW);
}

void AirControl::driveIon(bool on) {
  ion_on_ = on;
  writeRelay(PIN_RELAY_ION, on);
  Serial.printf("[继电器] 静电前置器 %s\n", on ? "接通" : "断开");
}

void AirControl::driveFan(bool on) {
  fan_on_ = on;
  writeRelay(PIN_RELAY_FAN, on);
  Serial.printf("[继电器] 新风机 %s\n", on ? "接通" : "断开");
}

// ---------- 对外操作 ----------
bool AirControl::requestOn() {
  if (phase_ != Phase::Off) {
    Serial.println("[指令] 已在运行或启动中，忽略开机指令");
    return false;
  }
  Serial.println("[指令] 开机：先启动静电前置器");
  driveIon(true);
  phase_ = Phase::IonWarming;
  phase_at_ = millis();
  return true;
}

bool AirControl::requestOff() {
  if (phase_ == Phase::Off) {
    Serial.println("[指令] 已经关闭，忽略关机指令");
    return false;
  }
  // 已经在关机流程中 → 立即全断（急停）
  if (phase_ == Phase::FanStopping || phase_ == Phase::IonCooling) {
    Serial.println("[指令] 关机流程中 → 立即全部断开");
    driveFan(false);
    driveIon(false);
    phase_ = Phase::Off;
    phase_at_ = millis();
    run_start_ = 0;
    return true;
  }
  Serial.println("[指令] 关机：先停风机，静电继续工作排空粉尘");
  driveFan(false);
  phase_ = Phase::FanStopping;
  phase_at_ = millis();
  return true;
}

bool AirControl::requestToggle() {
  return (phase_ == Phase::Off) ? requestOn() : requestOff();
}

void AirControl::emergencyStop() {
  Serial.println("[急停] 立即断开全部输出");
  driveFan(false);
  driveIon(false);
  phase_ = Phase::Off;
  phase_at_ = millis();
  run_start_ = 0;
}

// ---------- 时序状态机 ----------
void AirControl::tick() {
  const uint32_t now = millis();

  // 安全看门狗：主循环停摆（跑飞/卡死）超过阈值 → 强制断开两路。
  // 宁可误断，不可让 220V 侧一直带电。
  if (phase_ != Phase::Off && (now - last_tick_ms_) > SAFETY_TIMEOUT_MS) {
    Serial.println("[安全] 主循环停滞超过 30 秒 → 强制断开全部输出");
    driveFan(false);
    driveIon(false);
    phase_ = Phase::Off;
    phase_at_ = now;
    run_start_ = 0;
  }
  last_tick_ms_ = now;

  switch (phase_) {
    case Phase::IonWarming:
      // 静电高压已建立，可以带风机了
      if (now - phase_at_ >= ION_WARMUP_MS) {
        Serial.println("[时序] 静电就绪 → 启动新风机");
        driveFan(true);
        phase_ = Phase::FanStarting;
        phase_at_ = now;
      }
      break;

    case Phase::FanStarting:
      if (now - phase_at_ >= FAN_SPINUP_MS) {
        phase_ = Phase::Running;
        phase_at_ = now;
        run_start_ = now;
        Serial.println("[时序] 进入正常运行状态");
      }
      break;

    case Phase::FanStopping:
      // 风机已停，静电再工作一会儿把余尘抽走
      if (now - phase_at_ >= FAN_SPINDOWN_MS) {
        Serial.println("[时序] 排空完成 → 断开静电高压");
        driveIon(false);
        phase_ = Phase::IonCooling;
        phase_at_ = now;
      }
      break;

    case Phase::IonCooling:
      if (now - phase_at_ >= ION_COOLDOWN_MS) {
        phase_ = Phase::Off;
        phase_at_ = now;
        run_start_ = 0;
        Serial.println("[时序] 已全部关闭");
      }
      break;

    case Phase::Off:
    case Phase::Running:
      break;
  }

  updateLed();
}

// ---------- 状态指示灯 ----------
void AirControl::updateLed() {
  const bool transitioning = (phase_ == Phase::IonWarming || phase_ == Phase::FanStarting ||
                               phase_ == Phase::FanStopping || phase_ == Phase::IonCooling);

  if (phase_ == Phase::Running) {
    digitalWrite(LED_PIN, LED_ON_LEVEL);          // 常亮 = 正常运行
  } else if (transitioning) {
    // 过渡状态：快闪
    digitalWrite(LED_PIN, ((millis() / 200) % 2 == 0) ? LED_ON_LEVEL : LED_OFF_LEVEL);
  } else {
    digitalWrite(LED_PIN, LED_OFF_LEVEL);         // 熄灭 = 已关闭
  }
}

// ---------- 状态输出 ----------
const char* AirControl::phaseName() const {
  switch (phase_) {
    case Phase::Off:         return "已关闭";
    case Phase::IonWarming:  return "静电启动中";
    case Phase::FanStarting: return "风机启动中";
    case Phase::Running:     return "运行中";
    case Phase::FanStopping: return "风机停机排空中";
    case Phase::IonCooling:  return "静电泄放中";
  }
  return "未知";
}

String AirControl::stateJson() const {
  String j = "{";
  j += "\"phase\":\"" + String(phaseName()) + "\",";
  j += "\"phaseCode\":" + String(static_cast<int>(phase_)) + ",";
  j += "\"ion\":" + String(ion_on_ ? "true" : "false") + ",";
  j += "\"fan\":" + String(fan_on_ ? "true" : "false") + ",";
  j += "\"running\":" + String(phase_ == Phase::Running ? "true" : "false") + ",";
  j += "\"uptimeMs\":" + String(runningMs()) + ",";
  j += "\"ip\":\"" + String(WiFi.localIP().toString()) + "\",";
  j += "\"rssi\":" + String(WiFi.RSSI()) + "}";
  return j;
}
