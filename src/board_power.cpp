#include "board_power.hpp"

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "board.hpp"

namespace
{

// IO エキスパンダは、電源を入れた直後は I2C に応答しない（実機で、リセットの解除から約 0.1 秒の時点で応答が無かった）。
// 応答するまで初期化をやり直す。応答しないままでも起動を止めないよう、この時間で打ち切る
constexpr int64_t IOE1_RETRY_LIMIT_US = 1000000;
constexpr TickType_t IOE1_RETRY_WAIT_TICKS = 1;

}  // namespace

BoardPowerReport BoardPower::Init()
{
  BoardPowerReport report = {};
  report.ioe1_err = BoardPowerReport::NOT_RUN;
  report.pm1_err = BoardPowerReport::NOT_RUN;
  report.ioe1_mode_before = 0xFFFF;
  report.ioe1_output_before = 0xFFFF;
  report.l3b_on_us = -1;

  i2c_master_bus_config_t bus_config = {};
  bus_config.i2c_port = board::I2C_PORT;
  bus_config.sda_io_num = board::I2C_SDA_PIN;
  bus_config.scl_io_num = board::I2C_SCL_PIN;
  bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
  bus_config.glitch_ignore_cnt = 7;
  bus_config.flags.enable_internal_pullup = true;  // 出荷時ファームウェアと同じ
  report.i2c_err = i2c_new_master_bus(&bus_config, &bus_);
  if (report.i2c_err != ESP_OK) {
    bus_ = nullptr;
    report.done_us = esp_timer_get_time();
    return report;
  }

  // IO エキスパンダへの書き込みの排他。作れなくても起動を止めない（排他なしで続ける）
  if (ioe1_mutex_ == nullptr) {
    ioe1_mutex_ = xSemaphoreCreateMutex();
  }

  // IO エキスパンダ。応答するまでやり直し、触る前のレジスタを読んでから、L3B を入れる
  const int64_t ioe1_start_us = esp_timer_get_time();
  while (true) {
    ++report.ioe1_attempts;
    report.ioe1_err = static_cast<int>(
      ioe1_.begin(bus_, board::IOE1_I2C_ADDR, board::IOE1_I2C_HZ, M5IOE1_INT_MODE_DISABLED));
    ioe1_ok_ = report.ioe1_err == static_cast<int>(M5IOE1_OK);
    if (ioe1_ok_ || esp_timer_get_time() - ioe1_start_us >= IOE1_RETRY_LIMIT_US) {
      break;
    }
    vTaskDelay(IOE1_RETRY_WAIT_TICKS);
  }
  if (ioe1_ok_) {
    uint16_t reg = 0;
    if (ioe1_.getModeReg(&reg) == M5IOE1_OK) {
      report.ioe1_mode_before = reg;
    }
    if (ioe1_.getOutputReg(&reg) == M5IOE1_OK) {
      report.ioe1_output_before = reg;
    }
    if (SetL3b(true)) {
      report.l3b_on_us = esp_timer_get_time();
    }
  }

  // 電源 IC。ウォッチドッグを止める（出荷時ファームウェアと同じ）
  report.pm1_err = static_cast<int>(pm1_.begin(bus_, board::PM1_I2C_ADDR, board::PM1_I2C_HZ));
  pm1_ok_ = report.pm1_err == static_cast<int>(M5PM1_OK);
  if (pm1_ok_) {
    pm1_.wdtSet(0);
  }

  report.done_us = esp_timer_get_time();
  return report;
}

bool BoardPower::SetL3b(bool on)
{
  return WritePin(board::IOE1_L3B_EN_PIN, on, true);
}

bool BoardPower::SetAudioPower(bool on)
{
  return WritePin(board::IOE1_AUDIO_PWR_EN_PIN, on, true);
}

bool BoardPower::SetSpeakerAmp(bool on)
{
  // 鳴らすたびに呼ばれるので、出力への切り替えは最初の 1 回だけにして、I2C のやり取りを減らす。
  // 同じバスの IMU の読み出しを待たせないため
  return WritePin(board::IOE1_SPK_PWR_EN_PIN, on, false);
}

bool BoardPower::SetLcdPower(bool on)
{
  if (on) {
    return WritePin(board::IOE1_LCD_PWR_EN_PIN, true, true);
  }
  // リセットを HIGH のまま電源を切ると、リセットの線から液晶へ電流が回り込む（出荷時ファームウェアの注意書き）。
  // 先にリセットを掛けてから切る。リセットを掛けられなくても、電源は切る
  const bool reset_ok = SetLcdReset(true);
  const bool power_ok = WritePin(board::IOE1_LCD_PWR_EN_PIN, false, true);
  return reset_ok && power_ok;
}

bool BoardPower::SetLcdReset(bool asserted)
{
  if (!ioe1_ok_) {
    return false;
  }
  Lock();
  // オープンドレインの出力にする。ライブラリは、OUTPUT を指定するとプッシュプルに戻すので、
  // 駆動の種類を別に設定せず、出力への切り替えでオープンドレインを指定する
  const bool ok = WritePinLocked(board::IOE1_LCD_RST_PIN, !asserted, true, OUTPUT_OPEN_DRAIN);
  Unlock();
  return ok;
}

bool BoardPower::SetTouchReset(bool asserted)
{
  if (!ioe1_ok_) {
    return false;
  }
  Lock();
  // 液晶のリセットと同じく、出力への切り替えでオープンドレインを指定する
  const bool ok = WritePinLocked(board::IOE1_TOUCH_RST_PIN, !asserted, true, OUTPUT_OPEN_DRAIN);
  Unlock();
  return ok;
}

bool BoardPower::SetBacklight(uint8_t percent)
{
  if (!ioe1_ok_) {
    return false;
  }
  if (percent > 100) {
    percent = 100;
  }
  // 周波数、デューティ、プッシュプルの順（出荷時ファームウェアと同じ）。0 のときは PWM を止める
  Lock();
  bool ok = ioe1_.setPwmFrequency(board::LCD_BL_PWM_HZ) == M5IOE1_OK;
  ok = ok && ioe1_.setPwmDuty(board::IOE1_LCD_BL_PWM_CH, percent, false, percent > 0) == M5IOE1_OK;
  ok = ok && ioe1_.setDriveMode(board::IOE1_LCD_BL_PWM_PIN, M5IOE1_DRIVE_PUSHPULL) == M5IOE1_OK;
  Unlock();
  return ok;
}

bool BoardPower::ReadSdDetect(bool * inserted)
{
  if (!ioe1_ok_ || inserted == nullptr) {
    return false;
  }
  Lock();
  // カードが無いときにピンが浮かないよう、プルアップを付けてから読む（出荷時ファームウェアと同じ）
  m5ioe1_err_t err = M5IOE1_OK;
  ioe1_.pinModeWithRes(board::IOE1_SD_DETECT_PIN, INPUT_PULLUP, &err);
  int level = -1;
  if (err == M5IOE1_OK) {
    level = ioe1_.digitalReadWithRes(board::IOE1_SD_DETECT_PIN, &err);
  }
  Unlock();
  if (err != M5IOE1_OK || level < 0) {
    return false;
  }
  *inserted = level == LOW;
  return true;
}

void BoardPower::Lock()
{
  if (ioe1_mutex_ != nullptr) {
    xSemaphoreTake(ioe1_mutex_, portMAX_DELAY);
  }
}

void BoardPower::Unlock()
{
  if (ioe1_mutex_ != nullptr) {
    xSemaphoreGive(ioe1_mutex_);
  }
}

bool BoardPower::WritePin(uint8_t pin, bool on, bool always_set_output)
{
  if (!ioe1_ok_) {
    return false;
  }
  // ライブラリは出力レジスタを読んでから書き戻すので、別のタスクの書き込みと重なると、片方が消える
  Lock();
  const bool ok = WritePinLocked(pin, on, always_set_output);
  Unlock();
  return ok;
}

bool BoardPower::WritePinLocked(uint8_t pin, bool on, bool always_set_output, uint8_t output_mode)
{
  // 先に出力の値を書いてから、出力に切り替える（切り替えた瞬間に逆のレベルを出さない）。
  // どちらも、ライブラリがレジスタを読み戻して確かめる
  m5ioe1_err_t err = M5IOE1_OK;
  ioe1_.digitalWriteWithRes(pin, on ? HIGH : LOW, &err);
  if (err == M5IOE1_OK && (always_set_output || (output_pins_ & (1U << pin)) == 0)) {
    ioe1_.pinModeWithRes(pin, output_mode, &err);
    if (err == M5IOE1_OK) {
      output_pins_ |= static_cast<uint16_t>(1U << pin);
    }
  }
  return err == M5IOE1_OK;
}
