// CoreP4X の電源の初期化
//
// 起動時に、IO エキスパンダ（M5IOE1）で周辺回路の 3.3V（L3B）を入れ、電源 IC（M5PM1）を初期化する。
// M5-Bus の 3.3V は L3B を通るので、これを呼ぶまでベース基板に 3.3V が出ない。
// 待ちを入れず、途中で失敗しても止まらない。結果は BoardPowerReport で返す。
#ifndef GAMMA_TURRET_P4X_FW__BOARD_POWER_HPP_
#define GAMMA_TURRET_P4X_FW__BOARD_POWER_HPP_

#include <cstdint>

#include <driver/i2c_master.h>
#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <M5IOE1.h>
#include <M5PM1.h>

struct BoardPowerReport
{
  // ioe1_err / pm1_err に入れる、begin を呼ばなかったときの値（ライブラリの戻り値は 0 以下の小さな負の数）
  static constexpr int NOT_RUN = -100;

  esp_err_t i2c_err;            // I2C バスの生成
  int ioe1_err;                 // M5IOE1::begin の最後の戻り値（0 が成功）
  uint32_t ioe1_attempts;       // M5IOE1::begin を呼んだ回数。応答するまでやり直す
  int pm1_err;                  // M5PM1::begin の戻り値（0 が成功）
  uint16_t ioe1_mode_before;    // 触る前の方向レジスタ。読めなければ 0xFFFF
  uint16_t ioe1_output_before;  // 触る前の出力レジスタ。読めなければ 0xFFFF
  int64_t l3b_on_us;            // L3B を入れ終えた時刻（esp_timer_get_time）。入れられなければ -1
  int64_t done_us;              // Init を抜ける時刻
};

class BoardPower
{
public:
  BoardPowerReport Init();

  // L3B（M5-Bus の 3.3V）を入り切りする。書いたあと出力レジスタを読み戻し、そのとおりなら true
  bool SetL3b(bool on);

  // 音の電源を入り切りする。戻り値は SetL3b と同じ。Init では入れない。
  // SetL3b と合わせて、別々のタスクから同時に呼んでよい
  bool SetAudioPower(bool on);   // コーデック
  bool SetSpeakerAmp(bool on);   // スピーカーのアンプ

  // 液晶。Init では触らない。成功なら true。別々のタスクから、ほかの関数と同時に呼んでよい。
  // リセットの前後の待ちは、呼ぶ側が入れる（排他を取ったまま待つと、音のアンプの入り切りが止まる）
  bool SetLcdPower(bool on);           // 液晶の電源。切るときは、先にリセットを掛ける
  bool SetLcdReset(bool asserted);     // 真でリセット（LOW）。オープンドレインの出力で駆動する
  bool SetBacklight(uint8_t percent);  // 0〜100。0 で PWM を止める

  // タッチのリセット。真でリセット（LOW）。オープンドレインの出力で駆動する。待ちは、呼ぶ側が入れる
  bool SetTouchReset(bool asserted);

  // microSD が入っているかを、検出のピンで読む。読めたら true を返し、*inserted に結果を入れる
  bool ReadSdDetect(bool * inserted);

  // Init が失敗していれば nullptr
  i2c_master_bus_handle_t bus() const {return bus_;}
  bool ioe1_ok() const {return ioe1_ok_;}
  bool pm1_ok() const {return pm1_ok_;}
  M5PM1 & pm1() {return pm1_;}
  M5IOE1 & ioe1() {return ioe1_;}

private:
  // IO エキスパンダのピンを 1 本、出力にして書く。レジスタを読み戻して、そのとおりなら true。
  // always_set_output が偽なら、出力への切り替えは、そのピンで最初に呼ばれたときだけ行う
  bool WritePin(uint8_t pin, bool on, bool always_set_output);
  // WritePin の中身。IO エキスパンダの排他を取った状態で呼ぶ。output_mode は、出力に切り替えるときのモード
  // （OUTPUT はプッシュプル、OUTPUT_OPEN_DRAIN はオープンドレイン）
  bool WritePinLocked(uint8_t pin, bool on, bool always_set_output, uint8_t output_mode = OUTPUT);
  // IO エキスパンダの排他を取る、放す。排他が作れていなければ何もしない
  void Lock();
  void Unlock();

  i2c_master_bus_handle_t bus_ = nullptr;
  SemaphoreHandle_t ioe1_mutex_ = nullptr;  // IO エキスパンダへの書き込みの排他。作れなければ nullptr のまま
  uint16_t output_pins_ = 0;                // WritePin で出力に切り替えたピン（ビットごと）
  M5IOE1 ioe1_;
  M5PM1 pm1_;
  bool ioe1_ok_ = false;
  bool pm1_ok_ = false;
};

#endif  // GAMMA_TURRET_P4X_FW__BOARD_POWER_HPP_
