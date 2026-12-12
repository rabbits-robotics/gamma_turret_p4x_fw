// M5Stack CoreP4X のピンと I2C アドレス
// 出どころは CoreP4X の回路図と、出荷時ファームウェア（M5CoreP4X-UserDemo）のピン定義
#ifndef GAMMA_TURRET_P4X_FW__BOARD_HPP_
#define GAMMA_TURRET_P4X_FW__BOARD_HPP_

#include <cstdint>

#include <driver/gpio.h>
#include <driver/i2c_types.h>
#include <hal/spi_types.h>

#include <M5IOE1.h>

namespace board
{

// 本体の I2C。電源 IC、IO エキスパンダ、IMU、タッチ、RTC、音の IC が同じ線につながっている
constexpr i2c_port_num_t I2C_PORT = I2C_NUM_0;
constexpr gpio_num_t I2C_SDA_PIN = GPIO_NUM_11;
constexpr gpio_num_t I2C_SCL_PIN = GPIO_NUM_9;

// 電源 IC（M5PM1）
constexpr uint8_t PM1_I2C_ADDR = 0x6E;
constexpr uint32_t PM1_I2C_HZ = 100000;

// IO エキスパンダ（M5IOE1）。実機の I2C の走査で確かめたアドレス
constexpr uint8_t IOE1_I2C_ADDR = 0x4F;
constexpr uint32_t IOE1_I2C_HZ = 400000;

// IMU（LSM6DS3TR-C）
constexpr uint8_t IMU_I2C_ADDR = 0x6A;
constexpr uint32_t IMU_I2C_HZ = 400000;

// 周辺回路の 3.3V（L3B）のスイッチ。M5-Bus の 3.3V（12 番）はここを通る
constexpr uint8_t IOE1_L3B_EN_PIN = M5IOE1_PIN_12;

// 音の電源。コーデック（ES8311）と、スピーカーのアンプ
constexpr uint8_t IOE1_AUDIO_PWR_EN_PIN = M5IOE1_PIN_1;
constexpr uint8_t IOE1_SPK_PWR_EN_PIN = M5IOE1_PIN_3;

// microSD の検出。カードが入っていると LOW
constexpr uint8_t IOE1_SD_DETECT_PIN = M5IOE1_PIN_13;

// コーデック（ES8311）。制御は本体の I2C、音は I2S
constexpr uint8_t CODEC_I2C_ADDR = 0x18;
constexpr gpio_num_t I2S_MCLK_PIN = GPIO_NUM_2;
constexpr gpio_num_t I2S_BCLK_PIN = GPIO_NUM_6;
constexpr gpio_num_t I2S_WS_PIN = GPIO_NUM_4;
// データの 2 本は、出荷時ファームウェアのピンの表の名前（DATA_OUT が G5、DATA_IN が G3）と逆。
// 出荷時ファームウェアは、基板の配線に合わせて、この 2 本を入れ替えて使っている
constexpr gpio_num_t I2S_DOUT_PIN = GPIO_NUM_3;  // CoreP4X → コーデック
constexpr gpio_num_t I2S_DIN_PIN = GPIO_NUM_5;   // コーデック → CoreP4X。使っていない

// microSD（SPI）。ホストと周波数の上限は、出荷時ファームウェアと同じ
constexpr spi_host_device_t SD_SPI_HOST = SPI3_HOST;
constexpr gpio_num_t SD_SPI_CS_PIN = GPIO_NUM_50;
constexpr gpio_num_t SD_SPI_MOSI_PIN = GPIO_NUM_7;
constexpr gpio_num_t SD_SPI_MISO_PIN = GPIO_NUM_8;
constexpr gpio_num_t SD_SPI_CLK_PIN = GPIO_NUM_10;
constexpr int SD_SPI_MAX_KHZ = 20000;

// 液晶（480 × 480、MIPI DSI、パネルの IC は ST7102）。電源、リセット、バックライトは IO エキスパンダの先。
// パネルの設定の値は、出荷時ファームウェアと同じ
constexpr uint8_t IOE1_LCD_PWR_EN_PIN = M5IOE1_PIN_10;  // HIGH で電源が入る
constexpr uint8_t IOE1_LCD_RST_PIN = M5IOE1_PIN_11;     // LOW でリセット。オープンドレインで駆動する
constexpr uint8_t IOE1_LCD_BL_PWM_PIN = M5IOE1_PIN_9;   // バックライト。IO エキスパンダの PWM の 1 番
constexpr uint8_t IOE1_LCD_BL_PWM_CH = M5IOE1_PWM_CH1;
constexpr uint16_t LCD_BL_PWM_HZ = 50000;
constexpr uint16_t LCD_H_RES = 480;
constexpr uint16_t LCD_V_RES = 480;
constexpr uint8_t LCD_DSI_LANES = 2;
constexpr uint32_t LCD_DSI_LANE_MBPS = 700;
constexpr uint32_t LCD_DPI_CLOCK_MHZ = 24;
constexpr uint16_t LCD_HSYNC_PULSE = 2;
constexpr uint16_t LCD_HSYNC_BACK = 40;
constexpr uint16_t LCD_HSYNC_FRONT = 40;
constexpr uint16_t LCD_VSYNC_PULSE = 4;
constexpr uint16_t LCD_VSYNC_BACK = 8;
constexpr uint16_t LCD_VSYNC_FRONT = 200;
constexpr int LCD_PHY_LDO_CHANNEL = 3;     // MIPI の PHY の電源。チップの中の LDO
constexpr int LCD_PHY_LDO_MV = 2500;
constexpr uint32_t LCD_RESET_LOW_MS = 100;     // リセットを LOW にしておく時間
constexpr uint32_t LCD_RESET_SETTLE_MS = 120;  // リセットを離してから、コマンドを送るまでの時間
constexpr uint8_t LCD_DEFAULT_BACKLIGHT_PERCENT = 100;

// タッチ（CST3xx）。本体の I2C につながっている。リセットは IO エキスパンダの先、割り込みは GPIO。
// 設定の値は、出荷時ファームウェアと同じ
constexpr uint8_t TOUCH_I2C_ADDR = 0x58;
constexpr uint32_t TOUCH_I2C_HZ = 400000;
constexpr gpio_num_t TOUCH_INT_PIN = GPIO_NUM_1;       // LOW で有効
constexpr uint8_t IOE1_TOUCH_RST_PIN = M5IOE1_PIN_8;   // LOW でリセット。オープンドレインで駆動する
constexpr uint32_t TOUCH_RESET_LOW_MS = 100;           // リセットを LOW にしておく時間
constexpr uint32_t TOUCH_RESET_SETTLE_MS = 100;        // リセットを離してから、読み書きを始めるまでの時間

// M5-Bus の 21 番（G39）。ベース基板では装填サーボの TX。立ち上げ確認アプリで起動の目印に使う
constexpr gpio_num_t MARKER_PIN = GPIO_NUM_39;

}  // namespace board

#endif  // GAMMA_TURRET_P4X_FW__BOARD_HPP_
