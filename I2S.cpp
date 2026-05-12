#include "I2S.h"

namespace {

constexpr i2s_port_t kI2SPort = I2S_NUM_0;

}  // namespace

bool I2S_Init(uint32_t sampleRate) {
  i2s_driver_uninstall(kI2SPort);

  const i2s_config_t i2sConfig = {
      .mode = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX),
      .sample_rate = static_cast<int>(sampleRate),
      .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
      .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
      .communication_format = static_cast<i2s_comm_format_t>(I2S_COMM_FORMAT_I2S | I2S_COMM_FORMAT_I2S_MSB),
      .intr_alloc_flags = 0,
      .dma_buf_count = 8,
      .dma_buf_len = 256,
      .use_apll = false,
      .tx_desc_auto_clear = true,
      .fixed_mclk = 0,
  };

  const i2s_pin_config_t pinConfig = {
      .bck_io_num = PIN_I2S_BCLK,
      .ws_io_num = PIN_I2S_LRC,
      .data_out_num = PIN_I2S_DOUT,
      .data_in_num = I2S_PIN_NO_CHANGE,
  };

  if (i2s_driver_install(kI2SPort, &i2sConfig, 0, nullptr) != ESP_OK) {
    return false;
  }

  if (i2s_set_pin(kI2SPort, &pinConfig) != ESP_OK) {
    i2s_driver_uninstall(kI2SPort);
    return false;
  }

  if (i2s_zero_dma_buffer(kI2SPort) != ESP_OK) {
    i2s_driver_uninstall(kI2SPort);
    return false;
  }

  if (i2s_set_clk(kI2SPort, sampleRate, I2S_BITS_PER_SAMPLE_16BIT, I2S_CHANNEL_STEREO) != ESP_OK) {
    i2s_driver_uninstall(kI2SPort);
    return false;
  }

  return true;
}

size_t I2S_Write(const uint8_t* data, size_t numBytes) {
  size_t bytesWritten = 0;
  if (i2s_write(kI2SPort, data, numBytes, &bytesWritten, portMAX_DELAY) != ESP_OK) {
    return 0;
  }

  return bytesWritten;
}
