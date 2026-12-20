// 立ち上げ確認アプリの IMU（LSM6DS3TR-C）の読み出し
//
// I2C で 1 kHz で読めるか（周期のばらつき、取りこぼし）と、静止時のノイズを確かめるための最小の読み出し。
// 本番のドライバではない。
#ifndef GAMMA_TURRET_P4X_FW__BRINGUP_IMU_HPP_
#define GAMMA_TURRET_P4X_FW__BRINGUP_IMU_HPP_

#ifdef GAMMA_BRINGUP_TEST

#include <driver/i2c_master.h>

namespace bringup
{

// ESP-IDF の I2C ドライバのログの名前。測っている間は、このログを止める（転送が失敗するたびに 1 行出る）
constexpr const char * I2C_LOG_TAG = "i2c.master";

// USB コンソールに来ているキーを 1 つ返す。来ていなければ 0（ブロックしない）。改行は無視する
// （CRLF で送られた行の LF が、コマンドを読んだあとに残っている）
char PollKey();

// 次の測定から使う設定を差し替える。extra は（レジスタ、値）の組を extra_pairs 個ぶん並べたもので、
// CTRL1_XL と CTRL2_G の前に書く。extra を渡さないと、既定のジャイロのローパスフィルタも外れる。
// 集計（i）の物理量への換算は ±2000 dps / ±8 g のままなので、レンジを変えたときは生の値（r）で見る
void SetImuConfig(uint8_t ctrl1_xl, uint8_t ctrl2_g, const uint8_t * extra, int extra_pairs);

// IMU を 1 kHz で seconds 秒読み、集計を標準出力に出す。キーが押されたら、そこまでの集計を出してやめる。
// on_key を渡すと、押されたキーをまず on_key に渡し、真が返ったキーではやめない（読みながら別の操作をするため）
void RunImuStats(i2c_master_bus_handle_t bus, int seconds, bool (* on_key)(char key) = nullptr);

// IMU を 1 kHz で seconds 秒読んでメモリにため、終わってから CSV を標準出力に出す
void RunImuRaw(i2c_master_bus_handle_t bus, int seconds);

}  // namespace bringup

#endif  // GAMMA_BRINGUP_TEST

#endif  // GAMMA_TURRET_P4X_FW__BRINGUP_IMU_HPP_
