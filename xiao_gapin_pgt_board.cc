#include "wifi_board.h"
#include "codecs/no_audio_codec.h"
#include "display/lcd_display.h"
#include "application.h"
#include "button.h"
#include "config.h"

#include <driver/spi_common.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_gc9a01.h>
#include <lvgl.h>
#include <ctime>
#include <cmath>
#include <cstdio>
#include <atomic>
#include <cJSON.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// Tampilan jam: muncul saat standby, hilang saat ngobrol
static lv_obj_t *clock_face, *lbl_day, *lbl_date, *lbl_time, *lbl_ampm, *lbl_set;
static lv_obj_t *lbl_light, *lbl_temp, *lbl_rain, *day_arc, *sun_dot;

// Data cuaca, diisi oleh WeatherTask. -999 = belum ada
static std::atomic<int> w_temp{-999}, w_rain{-999};
static std::atomic<int> w_sunrise{6 * 60}, w_sunset{18 * 60};  // menit sejak 00:00

static void WeatherTask(void*) {
    static char body[2048];
    const char* url = "https://api.open-meteo.com/v1/forecast?latitude=" WEATHER_LAT
        "&longitude=" WEATHER_LON "&current=temperature_2m"
        "&daily=sunrise,sunset,precipitation_probability_max&timezone=auto&forecast_days=1";
    while (true) {
        int wait_s = 10;
        if (Application::GetInstance().GetDeviceState() == kDeviceStateIdle) {
            esp_http_client_config_t cfg = {};
            cfg.url = url;
            cfg.crt_bundle_attach = esp_crt_bundle_attach;
            cfg.timeout_ms = 8000;
            esp_http_client_handle_t client = esp_http_client_init(&cfg);
            if (client && esp_http_client_open(client, 0) == ESP_OK) {
                esp_http_client_fetch_headers(client);
                int len = esp_http_client_read_response(client, body, sizeof(body) - 1);
                body[len > 0 ? len : 0] = 0;
                cJSON* root = cJSON_Parse(body);
                cJSON* cur = cJSON_GetObjectItem(root, "current");
                cJSON* daily = cJSON_GetObjectItem(root, "daily");
                cJSON* temp = cJSON_GetObjectItem(cur, "temperature_2m");
                cJSON* rain = cJSON_GetArrayItem(cJSON_GetObjectItem(daily, "precipitation_probability_max"), 0);
                cJSON* rise = cJSON_GetArrayItem(cJSON_GetObjectItem(daily, "sunrise"), 0);
                cJSON* set = cJSON_GetArrayItem(cJSON_GetObjectItem(daily, "sunset"), 0);
                if (cJSON_IsNumber(temp)) {
                    w_temp = (int)lround(temp->valuedouble);
                    wait_s = 15 * 60;
                }
                if (cJSON_IsNumber(rain)) w_rain = rain->valueint;
                int h, m;
                if (cJSON_IsString(rise) && sscanf(rise->valuestring, "%*[^T]T%d:%d", &h, &m) == 2) w_sunrise = h * 60 + m;
                if (cJSON_IsString(set) && sscanf(set->valuestring, "%*[^T]T%d:%d", &h, &m) == 2) w_sunset = h * 60 + m;
                cJSON_Delete(root);
            }
            if (client) esp_http_client_cleanup(client);
        }
        vTaskDelay(pdMS_TO_TICKS(wait_s * 1000));
    }
}

static void UpdateClock(lv_timer_t*) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    bool idle = Application::GetInstance().GetDeviceState() == kDeviceStateIdle;
    if (!idle || t.tm_year < 125) {
        lv_obj_add_flag(clock_face, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_remove_flag(clock_face, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(clock_face);

    static const char* days[] = {"MIN", "SEN", "SEL", "RAB", "KAM", "JUM", "SAB"};
    static const char* months[] = {"JAN", "FEB", "MAR", "APR", "MEI", "JUN",
                                   "JUL", "AGU", "SEP", "OKT", "NOV", "DES"};
    int h12 = t.tm_hour % 12 == 0 ? 12 : t.tm_hour % 12;
    int rise = w_sunrise, set = w_sunset;
    int light = set - rise;

    lv_label_set_text(lbl_day, days[t.tm_wday]);
    lv_label_set_text_fmt(lbl_date, "%s %d", months[t.tm_mon], t.tm_mday);
    lv_label_set_text_fmt(lbl_time, "%d:%02d", h12, t.tm_min);
    lv_label_set_text(lbl_ampm, t.tm_hour < 12 ? "AM" : "PM");
    lv_label_set_text_fmt(lbl_set, "%d:%02d", (set / 60) % 12, set % 60);
    lv_label_set_text_fmt(lbl_light, "SIANG %dJ %dM", light / 60, light % 60);

    if (w_temp > -999) lv_label_set_text_fmt(lbl_temp, "%d°", w_temp.load());
    if (w_rain > -999) lv_label_set_text_fmt(lbl_rain, "%d%% HUJAN", w_rain.load());

    // Posisi matahari di busur atas (190 sampai 350 derajat)
    float p = light > 0 ? (t.tm_hour * 60 + t.tm_min - rise) / (float)light : 0;
    p = p < 0 ? 0 : (p > 1 ? 1 : p);
    lv_arc_set_value(day_arc, (int)(p * 1000));
    float a = (190 + p * 160) * 3.14159f / 180;
    lv_obj_align(sun_dot, LV_ALIGN_CENTER, (int)lroundf(115 * cosf(a)), (int)lroundf(115 * sinf(a)));
}

static lv_obj_t* MakeBox(lv_obj_t* parent, int w, int h, int x, int y, uint32_t color) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(o, LV_ALIGN_CENTER, x, y);
    return o;
}

static lv_obj_t* MakeLabel(const lv_font_t* font, uint32_t color, int x, int y, const char* text) {
    lv_obj_t* l = lv_label_create(clock_face);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text);
    lv_obj_align(l, LV_ALIGN_CENTER, x, y);
    return l;
}

static lv_obj_t* MakeArc(int start, int end, uint32_t color) {
    lv_obj_t* arc = lv_arc_create(clock_face);
    lv_obj_set_size(arc, 236, 236);
    lv_obj_center(arc);
    lv_arc_set_bg_angles(arc, start, end);
    lv_arc_set_range(arc, 0, 1000);
    lv_arc_set_value(arc, 0);
    lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
    lv_obj_set_style_arc_width(arc, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 6, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(arc, LV_OPA_TRANSP, LV_PART_INDICATOR);
    return arc;
}

static void CreateClock() {
    clock_face = MakeBox(lv_screen_active(), DISPLAY_WIDTH, DISPLAY_HEIGHT, 0, 0, 0x000000);
    lv_obj_set_style_radius(clock_face, 0, 0);

    MakeArc(350, 190, 0x18213A);              // malam
    day_arc = MakeArc(190, 350, 0x5A4520);    // siang
    lv_obj_set_style_arc_opa(day_arc, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(day_arc, lv_color_hex(0xFFC940), LV_PART_INDICATOR);
    sun_dot = MakeBox(clock_face, 11, 11, -113, -20, 0xFFE080);

    lbl_day = MakeLabel(&lv_font_montserrat_16, 0xF0453A, -32, -60, "");
    lbl_date = MakeLabel(&lv_font_montserrat_16, 0x8E949E, 22, -60, "");
    lbl_time = MakeLabel(&lv_font_montserrat_48, 0xFFFFFF, -4, -12, "");
    lbl_set = MakeLabel(&lv_font_montserrat_14, 0xFF7A3D, 86, -18, "");
    lbl_ampm = MakeLabel(&lv_font_montserrat_14, 0x8E949E, 84, 6, "");
    MakeBox(clock_face, 14, 3, 111, -20, 0xFF7A3D);  // penanda sunset
    lbl_light = MakeLabel(&lv_font_montserrat_14, 0x8E949E, 0, 26, "");

    // Ikon awan hujan
    MakeBox(clock_face, 16, 16, -23, 52, 0x3D9BFF);
    MakeBox(clock_face, 30, 12, -22, 57, 0x3D9BFF);
    for (int i = 0; i < 3; i++) MakeBox(clock_face, 3, 8, -30 + i * 8, 69, 0x3D9BFF);
    lbl_temp = MakeLabel(&lv_font_montserrat_28, 0xFFFFFF, 20, 59, "--°");
    lbl_rain = MakeLabel(&lv_font_montserrat_14, 0x8E949E, 0, 87, "");

    lv_obj_add_flag(clock_face, LV_OBJ_FLAG_HIDDEN);
    lv_timer_create(UpdateClock, 500, nullptr);
    xTaskCreate(WeatherTask, "weather", 8192, nullptr, 1, nullptr);
}

class XiaoGapinPgtBoard : public WifiBoard {
private:
    Button boot_button_;
    Button user_button_;
    LcdDisplay* display_;

    void InitializeSpi() {
        spi_bus_config_t buscfg = {};
        buscfg.mosi_io_num = DISPLAY_SPI_MOSI_PIN;
        buscfg.miso_io_num = GPIO_NUM_NC;
        buscfg.sclk_io_num = DISPLAY_SPI_SCK_PIN;
        buscfg.quadwp_io_num = GPIO_NUM_NC;
        buscfg.quadhd_io_num = GPIO_NUM_NC;
        buscfg.max_transfer_sz = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(uint16_t);
        ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO));
    }

    void InitializeDisplay() {
        esp_lcd_panel_io_handle_t panel_io = nullptr;
        esp_lcd_panel_handle_t panel = nullptr;

        esp_lcd_panel_io_spi_config_t io_config = {};
        io_config.cs_gpio_num = DISPLAY_SPI_CS_PIN;
        io_config.dc_gpio_num = DISPLAY_DC_PIN;
        io_config.spi_mode = 0;
        io_config.pclk_hz = 40 * 1000 * 1000;
        io_config.trans_queue_depth = 10;
        io_config.lcd_cmd_bits = 8;
        io_config.lcd_param_bits = 8;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI2_HOST, &io_config, &panel_io));

        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = DISPLAY_RST_PIN;
        panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR;
        panel_config.bits_per_pixel = 16;
        ESP_ERROR_CHECK(esp_lcd_new_panel_gc9a01(panel_io, &panel_config, &panel));

        esp_lcd_panel_reset(panel);
        esp_lcd_panel_init(panel);
        esp_lcd_panel_invert_color(panel, true);
        esp_lcd_panel_swap_xy(panel, DISPLAY_SWAP_XY);
        esp_lcd_panel_mirror(panel, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
        esp_lcd_panel_disp_on_off(panel, true);

        display_ = new SpiLcdDisplay(panel_io, panel,
            DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_OFFSET_X, DISPLAY_OFFSET_Y,
            DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
    }

    void OnButtonClick() {
        auto& app = Application::GetInstance();
        if (app.GetDeviceState() == kDeviceStateStarting) {
            EnterWifiConfigMode();
            return;
        }
        app.ToggleChatState();
    }

public:
    XiaoGapinPgtBoard() : boot_button_(BOOT_BUTTON_GPIO), user_button_(USER_BUTTON_GPIO) {
        InitializeSpi();
        InitializeDisplay();
        {
            DisplayLockGuard lock(display_);
            CreateClock();
        }
        boot_button_.OnClick([this]() { OnButtonClick(); });
        user_button_.OnClick([this]() { OnButtonClick(); });
        GetBacklight()->SetBrightness(100);
    }

    virtual AudioCodec* GetAudioCodec() override {
        static NoAudioCodecDuplex codec(AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_GPIO_BCLK, AUDIO_I2S_GPIO_WS, AUDIO_I2S_GPIO_DOUT, AUDIO_I2S_GPIO_DIN);
        return &codec;
    }

    virtual Display* GetDisplay() override { return display_; }

    virtual Backlight* GetBacklight() override {
        static PwmBacklight backlight(DISPLAY_BACKLIGHT_PIN, DISPLAY_BACKLIGHT_OUTPUT_INVERT);
        return &backlight;
    }
};

DECLARE_BOARD(XiaoGapinPgtBoard);
