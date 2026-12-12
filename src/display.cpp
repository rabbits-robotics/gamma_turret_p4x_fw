#include "display.hpp"

#include <esp_check.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_log.h>
#include <esp_timer.h>

#include <esp_lcd_st7102.h>

namespace
{

constexpr const char * TAG = "display";

constexpr uint32_t DISPLAY_TASK_STACK = 4096;
constexpr UBaseType_t DISPLAY_TASK_PRIORITY = 1;

// 空の関数は、何もせずに成功とみなす
template<typename T>
bool Call(const std::function<bool(T)> & function, T value)
{
  return !function || function(value);
}

}  // namespace

Display::Display(const DisplayConfig & config)
: config_(config)
{
}

esp_err_t Display::Start()
{
  if (task_ != nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  mutex_ = xSemaphoreCreateMutex();
  if (mutex_ == nullptr) {
    return ESP_ERR_NO_MEM;
  }
  if (xTaskCreate(TaskEntry, "display", DISPLAY_TASK_STACK, this, DISPLAY_TASK_PRIORITY, &task_) != pdPASS) {
    task_ = nullptr;
    vSemaphoreDelete(mutex_);
    mutex_ = nullptr;
    return ESP_ERR_NO_MEM;
  }
  return ESP_OK;
}

esp_err_t Display::Draw(const uint8_t * rgb565)
{
  if (rgb565 == nullptr) {
    return ESP_ERR_INVALID_ARG;
  }
  if (!ok_ || taken_) {
    return ESP_ERR_INVALID_STATE;
  }
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (taken_) {
    xSemaphoreGive(mutex_);
    return ESP_ERR_INVALID_STATE;
  }
  const esp_err_t err = esp_lcd_panel_draw_bitmap(panel_, 0, 0, config_.h_res, config_.v_res, rgb565);
  xSemaphoreGive(mutex_);
  return err;
}

esp_err_t Display::Fill(uint16_t rgb565)
{
  if (!ok_ || taken_) {
    return ESP_ERR_INVALID_STATE;
  }
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (taken_) {
    xSemaphoreGive(mutex_);
    return ESP_ERR_INVALID_STATE;
  }
  // 画面のバッファへ直接書いて、そのバッファを指して描画を呼ぶ（ドライバはコピーをせず、キャッシュを書き出すだけ）
  uint16_t * pixels = reinterpret_cast<uint16_t *>(frame_buffer_);
  const size_t count = static_cast<size_t>(config_.h_res) * config_.v_res;
  for (size_t i = 0; i < count; ++i) {
    pixels[i] = rgb565;
  }
  const esp_err_t err = esp_lcd_panel_draw_bitmap(panel_, 0, 0, config_.h_res, config_.v_res, frame_buffer_);
  xSemaphoreGive(mutex_);
  return err;
}

esp_err_t Display::SetBacklight(uint8_t percent)
{
  if (!ok_) {
    return ESP_ERR_INVALID_STATE;
  }
  return Call<uint8_t>(config_.set_backlight, percent) ? ESP_OK : ESP_FAIL;
}

esp_lcd_panel_handle_t Display::TakePanel()
{
  if (!ok_) {
    return nullptr;
  }
  // 描いている途中の Draw / Fill が終わるのを待ってから渡す
  xSemaphoreTake(mutex_, portMAX_DELAY);
  taken_ = true;
  xSemaphoreGive(mutex_);
  return panel_;
}

DisplayStatus Display::status() const
{
  DisplayStatus status = {};
  status.ok = ok_;
  status.failed = failed_;
  status.shown_us = shown_us_;
  status.stack_free_bytes = stack_free_bytes_;
  return status;
}

void Display::TaskEntry(void * arg)
{
  static_cast<Display *>(arg)->Run();
  vTaskDelete(nullptr);
}

void Display::Run()
{
  const esp_err_t err = Init();
  if (err == ESP_OK) {
    ok_ = true;
    ESP_LOGI(TAG, "ready at %lld ms", static_cast<long long>(shown_us_ / 1000));
  } else {
    Release();
    failed_ = true;
    ESP_LOGE(TAG, "init failed (%s)", esp_err_to_name(err));
  }
  stack_free_bytes_ = static_cast<uint32_t>(uxTaskGetStackHighWaterMark(nullptr));
}

esp_err_t Display::Init()
{
  // バックライトを切ってから始める。IO エキスパンダは、マイコンのリセットをまたいで出力を保つので、
  // 前の起動で入れたバックライトが残っていると、初期化の途中の画面が見える。切れなくても、先へ進む
  Call<uint8_t>(config_.set_backlight, 0);

  // 液晶の電源とリセット。リセットを掛けたまま電源を入れ、離してから、液晶の中の回路が立ち上がるのを待つ
  ESP_RETURN_ON_FALSE(Call<bool>(config_.set_reset, true), ESP_FAIL, TAG, "assert reset failed");
  ESP_RETURN_ON_FALSE(Call<bool>(config_.set_power, true), ESP_FAIL, TAG, "power on failed");
  vTaskDelay(pdMS_TO_TICKS(config_.reset_low_ms));
  ESP_RETURN_ON_FALSE(Call<bool>(config_.set_reset, false), ESP_FAIL, TAG, "release reset failed");
  vTaskDelay(pdMS_TO_TICKS(config_.reset_settle_ms));

  // MIPI の PHY の電源
  esp_ldo_channel_config_t ldo_config = {};
  ldo_config.chan_id = config_.phy_ldo_channel;
  ldo_config.voltage_mv = config_.phy_ldo_mv;
  ESP_RETURN_ON_ERROR(esp_ldo_acquire_channel(&ldo_config, &ldo_), TAG, "acquire PHY LDO failed");

  // DSI のバスと、コマンドの口
  esp_lcd_dsi_bus_config_t bus_config = {};
  bus_config.bus_id = 0;
  bus_config.num_data_lanes = config_.dsi_lanes;
  bus_config.lane_bit_rate_mbps = static_cast<float>(config_.dsi_lane_mbps);
  ESP_RETURN_ON_ERROR(esp_lcd_new_dsi_bus(&bus_config, &bus_), TAG, "create DSI bus failed");

  esp_lcd_dbi_io_config_t io_config = {};
  io_config.virtual_channel = 0;
  io_config.lcd_cmd_bits = 8;
  io_config.lcd_param_bits = 8;
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_dbi(bus_, &io_config, &io_), TAG, "create panel IO failed");

  // パネル。画面のバッファは 1 枚で、ドライバが PSRAM に確保する（0 = 黒で始まる）
  esp_lcd_dpi_panel_config_t dpi_config = {};
  dpi_config.virtual_channel = 0;
  dpi_config.dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT;
  dpi_config.dpi_clock_freq_mhz = static_cast<float>(config_.dpi_clock_mhz);
  dpi_config.in_color_format = LCD_COLOR_FMT_RGB565;
  dpi_config.out_color_format = LCD_COLOR_FMT_RGB565;
  dpi_config.num_fbs = 1;
  dpi_config.video_timing.h_size = config_.h_res;
  dpi_config.video_timing.v_size = config_.v_res;
  dpi_config.video_timing.hsync_pulse_width = config_.hsync_pulse;
  dpi_config.video_timing.hsync_back_porch = config_.hsync_back;
  dpi_config.video_timing.hsync_front_porch = config_.hsync_front;
  dpi_config.video_timing.vsync_pulse_width = config_.vsync_pulse;
  dpi_config.video_timing.vsync_back_porch = config_.vsync_back;
  dpi_config.video_timing.vsync_front_porch = config_.vsync_front;

  st7102_vendor_config_t vendor_config = {};
  vendor_config.init_cmds = st7102_init_cmds;
  vendor_config.init_cmds_size = sizeof(st7102_init_cmds) / sizeof(st7102_init_cmds[0]);
  vendor_config.init_in_command_mode = false;
  vendor_config.mipi_config.dsi_bus = bus_;
  vendor_config.mipi_config.dpi_config = &dpi_config;

  // リセットのピンは渡さない（0 のままだと GPIO0 を動かす）。リセットは上で掛けてあり、ドライバはコマンドで掛け直す
  esp_lcd_panel_dev_config_t dev_config = {};
  dev_config.reset_gpio_num = -1;
  dev_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
  dev_config.bits_per_pixel = 16;
  dev_config.vendor_config = &vendor_config;
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7102(io_, &dev_config, &panel_), TAG, "create panel failed");

  ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel_), TAG, "reset panel failed");
  ESP_RETURN_ON_ERROR(esp_lcd_panel_init(panel_), TAG, "init panel failed");
  ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(panel_, true), TAG, "turn display on failed");

  void * frame_buffer = nullptr;
  ESP_RETURN_ON_ERROR(esp_lcd_dpi_panel_get_frame_buffer(panel_, 1, &frame_buffer), TAG, "get frame buffer failed");
  frame_buffer_ = static_cast<uint8_t *>(frame_buffer);

  // 起動の絵を描いてから、バックライトを入れる。描く前の画面を見せない
  const size_t frame_bytes = static_cast<size_t>(config_.h_res) * config_.v_res * 2;
  if (config_.boot_image != nullptr && config_.boot_image_bytes == frame_bytes) {
    ESP_RETURN_ON_ERROR(
      esp_lcd_panel_draw_bitmap(panel_, 0, 0, config_.h_res, config_.v_res, config_.boot_image),
      TAG, "draw boot image failed");
  } else if (config_.boot_image != nullptr) {
    ESP_LOGW(TAG, "boot image is %u bytes, expected %u. the screen stays black",
      static_cast<unsigned>(config_.boot_image_bytes), static_cast<unsigned>(frame_bytes));
  }
  ESP_RETURN_ON_FALSE(
    Call<uint8_t>(config_.set_backlight, config_.backlight_percent), ESP_FAIL, TAG, "turn backlight on failed");
  shown_us_ = esp_timer_get_time();
  return ESP_OK;
}

void Display::Release()
{
  // 作ったものを、作った順の逆に放す。放せなくても続ける
  if (panel_ != nullptr) {
    esp_lcd_panel_del(panel_);
    panel_ = nullptr;
  }
  frame_buffer_ = nullptr;
  if (io_ != nullptr) {
    esp_lcd_panel_io_del(io_);
    io_ = nullptr;
  }
  if (bus_ != nullptr) {
    esp_lcd_del_dsi_bus(bus_);
    bus_ = nullptr;
  }
  if (ldo_ != nullptr) {
    esp_ldo_release_channel(ldo_);
    ldo_ = nullptr;
  }
  // バックライトを切り、リセットを掛けてから、電源を切る。
  // リセットを離したまま電源を切ると、リセットの線から液晶へ電流が回り込む
  Call<uint8_t>(config_.set_backlight, 0);
  const bool reset_ok = Call<bool>(config_.set_reset, true);
  const bool power_ok = Call<bool>(config_.set_power, false);
  if (reset_ok && power_ok) {
    ESP_LOGW(TAG, "the LCD is powered off");
  } else {
    ESP_LOGE(TAG, "could not power the LCD off (reset %d, power %d)", reset_ok ? 1 : 0, power_ok ? 1 : 0);
  }
}
