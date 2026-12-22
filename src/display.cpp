// Display (Arduino_GFX, ST7701 RGB panel) + GT911 touch, glued to LVGL 9.
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <lvgl.h>
#include "config.h"
#include "hw.h"

// Anti-drift: with a bounce buffer the CPU copies each strip of the frame from
// PSRAM into fast internal RAM before the LCD DMA reads it. Without it, the DMA
// reads PSRAM directly and gets starved whenever WiFi, flash writes or LVGL
// drawing are busy on the PSRAM bus, which makes the picture jump sideways.
// LCD_BOUNCE_LINES x 480 px, two of them in internal RAM. Must divide 480*480.
#define LCD_BOUNCE_BUFFER_PX (LCD_WIDTH * LCD_BOUNCE_LINES)

static Arduino_DataBus *bus = new Arduino_SWSPI(GFX_NOT_DEFINED /* DC */, LCD_SPI_CS, LCD_SPI_SCK,
                                                LCD_SPI_MOSI, GFX_NOT_DEFINED /* MISO */);

static Arduino_ESP32RGBPanel *rgbpanel = new Arduino_ESP32RGBPanel(
    LCD_DE, LCD_VSYNC, LCD_HSYNC, LCD_PCLK,
    LCD_R0, LCD_R1, LCD_R2, LCD_R3, LCD_R4,
    LCD_G0, LCD_G1, LCD_G2, LCD_G3, LCD_G4, LCD_G5,
    LCD_B0, LCD_B1, LCD_B2, LCD_B3, LCD_B4,
    1 /* hsync_polarity */, 10 /* hsync_front_porch */, 8 /* hsync_pulse_width */, 50 /* hsync_back_porch */,
    1 /* vsync_polarity */, 10 /* vsync_front_porch */, 8 /* vsync_pulse_width */, 20 /* vsync_back_porch */,
    0 /* pclk_active_neg */, LCD_PCLK_HZ /* prefer_speed */, false /* useBigEndian */,
    0 /* de_idle_high */, 0 /* pclk_idle_high */, LCD_BOUNCE_BUFFER_PX /* bounce_buffer_size_px */);

static Arduino_RGB_Display *gfx = new Arduino_RGB_Display(
    LCD_WIDTH, LCD_HEIGHT, rgbpanel, 0 /* rotation */, true /* auto_flush */,
    bus, GFX_NOT_DEFINED /* RST */, st7701_type9_init_operations, sizeof(st7701_type9_init_operations));

// ---------------------------------------------------------------- GT911 ----
static uint8_t gtAddr = 0;
static int16_t touchX = 0, touchY = 0;
static bool touchDown = false;

static bool gt_write(uint16_t reg, const uint8_t *data, uint8_t len) {
  Wire.beginTransmission(gtAddr);
  Wire.write(reg >> 8);
  Wire.write(reg & 0xFF);
  for (uint8_t i = 0; i < len; i++) Wire.write(data[i]);
  return Wire.endTransmission() == 0;
}

static bool gt_read(uint16_t reg, uint8_t *data, uint8_t len) {
  Wire.beginTransmission(gtAddr);
  Wire.write(reg >> 8);
  Wire.write(reg & 0xFF);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(gtAddr, len) != len) return false;
  for (uint8_t i = 0; i < len; i++) data[i] = Wire.read();
  return true;
}

static void touch_init() {
  Wire.begin(TOUCH_SDA, TOUCH_SCL, 400000);
  for (uint8_t a : {0x5D, 0x14}) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      gtAddr = a;
      break;
    }
  }
  Serial.printf("[touch] GT911 %s (0x%02X)\n", gtAddr ? "found" : "NOT found", gtAddr);
}

static void touch_poll() {
  if (!gtAddr) return;
  uint8_t status;
  if (!gt_read(0x814E, &status, 1)) return;
  if (!(status & 0x80)) return;  // no new data, keep last state
  uint8_t points = status & 0x0F;
  if (points > 0 && points <= 5) {
    uint8_t buf[4];
    if (gt_read(0x8150, buf, 4)) {
      int16_t x = buf[0] | (buf[1] << 8);
      int16_t y = buf[2] | (buf[3] << 8);
#if TOUCH_SWAP_XY
      int16_t t = x; x = y; y = t;
#endif
#if TOUCH_INVERT_X
      x = LCD_WIDTH - 1 - x;
#endif
#if TOUCH_INVERT_Y
      y = LCD_HEIGHT - 1 - y;
#endif
      touchX = constrain(x, 0, LCD_WIDTH - 1);
      touchY = constrain(y, 0, LCD_HEIGHT - 1);
      touchDown = true;
    }
  } else {
    touchDown = false;
  }
  uint8_t zero = 0;
  gt_write(0x814E, &zero, 1);
}

// ----------------------------------------------------------------- LVGL ----
static uint32_t lv_millis() { return millis(); }

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px) {
  uint32_t w = lv_area_get_width(area);
  uint32_t h = lv_area_get_height(area);
  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)px, w, h);
  lv_display_flush_ready(disp);
}

static void touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data) {
  touch_poll();
  data->point.x = touchX;
  data->point.y = touchY;
  data->state = touchDown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void display_set_backlight(uint8_t level) { ledcWrite(LCD_BACKLIGHT, level); }

void display_init() {
  if (!gfx->begin()) Serial.println("[display] gfx->begin() failed");
  gfx->fillScreen(0x0000);
  ledcAttach(LCD_BACKLIGHT, 5000, 8);
  display_set_backlight(255);

  touch_init();

  lv_init();
  lv_tick_set_cb(lv_millis);

  lv_display_t *disp = lv_display_create(LCD_WIDTH, LCD_HEIGHT);
  const uint32_t lines = 24;  // keep internal RAM free for the bounce buffers + WiFi
  const uint32_t bufBytes = LCD_WIDTH * lines * sizeof(uint16_t);
  void *buf1 = heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  void *buf2 = heap_caps_malloc(bufBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!buf1 || !buf2) {  // fall back to PSRAM if internal RAM is tight
    free(buf1);
    free(buf2);
    buf1 = heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM);
    buf2 = heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM);
  }
  lv_display_set_flush_cb(disp, flush_cb);
  lv_display_set_buffers(disp, buf1, buf2, bufBytes, LV_DISPLAY_RENDER_MODE_PARTIAL);

  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touch_read_cb);
}
