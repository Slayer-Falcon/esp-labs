#pragma once
#include <Arduino.h>
#include "config.h"

// =============================================================
//  联动控制器：两路继电器 + 安全时序状态机
// =============================================================

// 系统当前所处阶段
enum class Phase : uint8_t {
  Off = 0,       // 全部关闭
  IonWarming,    // 静电已通电，等高压建立
  FanStarting,   // 风机启动中
  Running,       // 正常运行中
  FanStopping,   // 风机已关，等余气排空
  IonCooling,    // 等静电高压泄放
};

class AirControl {
 public:
  void begin();            // 初始化引脚，务必先于 loop()
  void tick();             // 主循环调用，驱动时序状态机（非阻塞）

  bool requestOn();        // 按安全时序开机：先静电，后风机
  bool requestOff();       // 按安全时序关机：先风机，后静电
  bool requestToggle();
  void emergencyStop();    // 立即断开两路（BOOT 键 / 界面上的急停）

  Phase phase() const { return phase_; }
  bool ionOn() const { return ion_on_; }
  bool fanOn() const { return fan_on_; }
  uint32_t runningMs() const { return run_start_ ? (millis() - run_start_) : 0; }

  const char* phaseName() const;
  String stateJson() const;   // 给网页用的状态 JSON

 private:
  void writeRelay(uint8_t pin, bool on);
  void driveIon(bool on);
  void driveFan(bool on);
  void updateLed();

  Phase phase_ = Phase::Off;
  bool ion_on_ = false;
  bool fan_on_ = false;
  uint32_t phase_at_ = 0;    // 进入当前阶段的时刻
  uint32_t run_start_ = 0;   // 进入 Running 的时刻，0 表示未运行
  uint32_t last_tick_ms_ = 0; // 上一次 tick 的时刻，用于安全看门狗
};
