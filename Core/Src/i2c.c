#include "i2c.h"
#include <stdio.h>
#include <string.h>

extern uint8_t ledon;
extern uint8_t in_settings;

/*
 * ==============================================================================
 * Драйвер цветного TFT-экрана 3.5" 320x480 (ILI9488) по аппаратному SPI2
 * Портретная ориентация по эскизу заказчика:
 *   Сверху: огромные 7-сегментные цифры БАЛЛЫ (2 разряда)
 *   Снизу:  ИГРЫ: <режим>
 *           КОЛВ: <число>
 *           ТЕМП: <время>
 * ==============================================================================
 */

#define TFT_W 320
#define TFT_H 480

#define TFT_CS_LOW()   (GPIOB->BSRR = (uint32_t)GPIO_PIN_0 << 16U)
#define TFT_CS_HIGH()  (GPIOB->BSRR = GPIO_PIN_0)
#define TFT_DC_CMD()   (GPIOB->BSRR = (uint32_t)GPIO_PIN_1 << 16U)
#define TFT_DC_DATA()  (GPIOB->BSRR = GPIO_PIN_1)
#define TFT_RST_LOW()  (GPIOB->BSRR = (uint32_t)GPIO_PIN_10 << 16U)
#define TFT_RST_HIGH() (GPIOB->BSRR = GPIO_PIN_10)
#define TFT_LED_ON()   (GPIOB->BSRR = (uint32_t)GPIO_PIN_14 << 16U) /* PNP (2N5401): 0 = Вкл */
#define TFT_LED_OFF()  (GPIOB->BSRR = GPIO_PIN_14)                  /* PNP (2N5401): 1 = Выкл */

/* Цвета RGB888 (для ILI9488 SPI 18-bit) */
#define RGB_BG_R       11
#define RGB_BG_G       18
#define RGB_BG_B       32

#define RGB_SEG_ON_R   0
#define RGB_SEG_ON_G   255
#define RGB_SEG_ON_B   64

#define RGB_SEG_OFF_R  20
#define RGB_SEG_OFF_G  32
#define RGB_SEG_OFF_B  52

#define RGB_LABEL_R    40
#define RGB_LABEL_G    160
#define RGB_LABEL_B    255

#define RGB_YELLOW_R   255
#define RGB_YELLOW_G   230
#define RGB_YELLOW_B   0

#define RGB_RED_R      255
#define RGB_RED_G      45
#define RGB_RED_B      45

#define RGB_GREEN_R    0
#define RGB_GREEN_G    255
#define RGB_GREEN_B    64

#define RGB_LINE_R     30
#define RGB_LINE_G     80
#define RGB_LINE_B     140

static uint8_t cur_x = 0;
static uint8_t cur_y = 0;
static char row0_buf[17] = "                ";
static char row1_buf[17] = "                ";
static uint8_t last_bal_tens = 255;
static uint8_t last_bal_ones = 255;

/* Шрифт 5x7 ASCII (0x20..0x5A) */
static const uint8_t font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* ' ' 0x20 */
    {0x00,0x00,0x5F,0x00,0x00}, /* '!' 0x21 */
    {0x00,0x07,0x00,0x07,0x00}, /* '"' 0x22 */
    {0x14,0x7F,0x14,0x7F,0x14}, /* '#' 0x23 */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* '$' 0x24 */
    {0x23,0x13,0x08,0x64,0x62}, /* '%' 0x25 */
    {0x36,0x49,0x55,0x22,0x50}, /* '&' 0x26 */
    {0x00,0x05,0x03,0x00,0x00}, /* ''' 0x27 */
    {0x00,0x1C,0x22,0x41,0x00}, /* '(' 0x28 */
    {0x00,0x41,0x22,0x1C,0x00}, /* ')' 0x29 */
    {0x14,0x08,0x3E,0x08,0x14}, /* '*' 0x2A */
    {0x08,0x08,0x3E,0x08,0x08}, /* '+' 0x2B */
    {0x00,0x50,0x30,0x00,0x00}, /* ',' 0x2C */
    {0x08,0x08,0x08,0x08,0x08}, /* '-' 0x2D */
    {0x00,0x60,0x60,0x00,0x00}, /* '.' 0x2E */
    {0x20,0x10,0x08,0x04,0x02}, /* '/' 0x2F */
    {0x3E,0x51,0x49,0x45,0x3E}, /* '0' 0x30 */
    {0x00,0x42,0x7F,0x40,0x00}, /* '1' 0x31 */
    {0x42,0x61,0x51,0x49,0x46}, /* '2' 0x32 */
    {0x21,0x41,0x45,0x4B,0x31}, /* '3' 0x33 */
    {0x18,0x14,0x12,0x7F,0x10}, /* '4' 0x34 */
    {0x27,0x45,0x45,0x45,0x39}, /* '5' 0x35 */
    {0x3C,0x4A,0x49,0x49,0x30}, /* '6' 0x36 */
    {0x01,0x71,0x09,0x05,0x03}, /* '7' 0x37 */
    {0x36,0x49,0x49,0x49,0x36}, /* '8' 0x38 */
    {0x06,0x49,0x49,0x29,0x1E}, /* '9' 0x39 */
    {0x00,0x36,0x36,0x00,0x00}, /* ':' 0x3A */
    {0x00,0x56,0x36,0x00,0x00}, /* ';' 0x3B */
    {0x08,0x14,0x22,0x41,0x00}, /* '<' 0x3C */
    {0x14,0x14,0x14,0x14,0x14}, /* '=' 0x3D */
    {0x00,0x41,0x22,0x14,0x08}, /* '>' 0x3E */
    {0x02,0x01,0x51,0x09,0x06}, /* '?' 0x3F */
    {0x32,0x49,0x79,0x41,0x3E}, /* '@' 0x40 */
    {0x7E,0x11,0x11,0x11,0x7E}, /* 'A' 0x41 */
    {0x7F,0x49,0x49,0x49,0x36}, /* 'B' 0x42 */
    {0x3E,0x41,0x41,0x41,0x22}, /* 'C' 0x43 */
    {0x7F,0x41,0x41,0x22,0x1C}, /* 'D' 0x44 */
    {0x7F,0x49,0x49,0x49,0x41}, /* 'E' 0x45 */
    {0x7F,0x09,0x09,0x09,0x01}, /* 'F' 0x46 */
    {0x3E,0x41,0x49,0x49,0x7A}, /* 'G' 0x47 */
    {0x7F,0x08,0x08,0x08,0x7F}, /* 'H' 0x48 */
    {0x00,0x41,0x7F,0x41,0x00}, /* 'I' 0x49 */
    {0x20,0x40,0x41,0x3F,0x01}, /* 'J' 0x4A */
    {0x7F,0x08,0x14,0x22,0x41}, /* 'K' 0x4B */
    {0x7F,0x40,0x40,0x40,0x40}, /* 'L' 0x4C */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* 'M' 0x4D */
    {0x7F,0x04,0x08,0x10,0x7F}, /* 'N' 0x4E */
    {0x3E,0x41,0x41,0x41,0x3E}, /* 'O' 0x4F */
    {0x7F,0x09,0x09,0x09,0x06}, /* 'P' 0x50 */
    {0x3E,0x41,0x51,0x21,0x5E}, /* 'Q' 0x51 */
    {0x7F,0x09,0x19,0x29,0x46}, /* 'R' 0x52 */
    {0x46,0x49,0x49,0x49,0x31}, /* 'S' 0x53 */
    {0x01,0x01,0x7F,0x01,0x01}, /* 'T' 0x54 */
    {0x3F,0x40,0x40,0x40,0x3F}, /* 'U' 0x55 */
    {0x1F,0x20,0x40,0x20,0x1F}, /* 'V' 0x56 */
    {0x3F,0x40,0x38,0x40,0x3F}, /* 'W' 0x57 */
    {0x63,0x14,0x08,0x14,0x63}, /* 'X' 0x58 */
    {0x07,0x08,0x70,0x08,0x07}, /* 'Y' 0x59 */
    {0x61,0x51,0x49,0x45,0x43}, /* 'Z' 0x5A */
};

/* Кириллица 5x7 (заглавные А..Я: Unicode U+0410..U+042F) */
static const uint8_t font5x7_cyr[32][5] = {
    {0x7E,0x11,0x11,0x11,0x7E}, /* А */
    {0x7F,0x49,0x49,0x49,0x31}, /* Б */
    {0x7F,0x49,0x49,0x49,0x36}, /* В */
    {0x7F,0x01,0x01,0x01,0x03}, /* Г */
    {0x60,0x3E,0x21,0x3F,0x60}, /* Д */
    {0x7F,0x49,0x49,0x49,0x41}, /* Е */
    {0x63,0x14,0x7F,0x14,0x63}, /* Ж */
    {0x22,0x41,0x49,0x49,0x36}, /* З */
    {0x7F,0x10,0x08,0x04,0x7F}, /* И */
    {0x7E,0x10,0x09,0x04,0x7E}, /* Й */
    {0x7F,0x08,0x14,0x22,0x41}, /* К */
    {0x40,0x3E,0x01,0x01,0x7F}, /* Л */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* М */
    {0x7F,0x08,0x08,0x08,0x7F}, /* Н */
    {0x3E,0x41,0x41,0x41,0x3E}, /* О */
    {0x7F,0x01,0x01,0x01,0x7F}, /* П */
    {0x7F,0x09,0x09,0x09,0x06}, /* Р */
    {0x3E,0x41,0x41,0x41,0x22}, /* С */
    {0x01,0x01,0x7F,0x01,0x01}, /* Т */
    {0x07,0x48,0x48,0x48,0x3F}, /* У */
    {0x0E,0x11,0x7F,0x11,0x0E}, /* Ф */
    {0x63,0x14,0x08,0x14,0x63}, /* Х */
    {0x3F,0x20,0x20,0x3F,0x60}, /* Ц */
    {0x07,0x08,0x08,0x08,0x7F}, /* Ч */
    {0x7F,0x40,0x7F,0x40,0x7F}, /* Ш */
    {0x3F,0x20,0x3F,0x20,0x7F}, /* Щ */
    {0x01,0x7F,0x48,0x48,0x30}, /* Ъ */
    {0x7F,0x48,0x30,0x00,0x7F}, /* Ы */
    {0x7F,0x48,0x48,0x48,0x30}, /* Ь */
    {0x22,0x41,0x49,0x49,0x3E}, /* Э */
    {0x7F,0x08,0x3E,0x41,0x3E}, /* Ю */
    {0x46,0x29,0x19,0x09,0x7F}, /* Я */
};

static inline void spi2_tx(uint8_t b)
{
    while ((SPI2->SR & SPI_SR_TXE) == 0U) {}
    *((__IO uint8_t *)&SPI2->DR) = b;
}

static inline void spi2_wait_idle(void)
{
    while ((SPI2->SR & SPI_SR_TXE) == 0U) {}
    while ((SPI2->SR & SPI_SR_BSY) != 0U) {}
}

static void tft_cmd(uint8_t cmd)
{
    TFT_DC_CMD();
    TFT_CS_LOW();
    spi2_tx(cmd);
    spi2_wait_idle();
    TFT_CS_HIGH();
}

static void tft_data(uint8_t data)
{
    TFT_DC_DATA();
    TFT_CS_LOW();
    spi2_tx(data);
    spi2_wait_idle();
    TFT_CS_HIGH();
}

static void tft_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    tft_cmd(0x2A);
    TFT_DC_DATA();
    TFT_CS_LOW();
    spi2_tx((uint8_t)(x0 >> 8));
    spi2_tx((uint8_t)(x0 & 0xFF));
    spi2_tx((uint8_t)(x1 >> 8));
    spi2_tx((uint8_t)(x1 & 0xFF));
    spi2_wait_idle();
    TFT_CS_HIGH();

    tft_cmd(0x2B);
    TFT_DC_DATA();
    TFT_CS_LOW();
    spi2_tx((uint8_t)(y0 >> 8));
    spi2_tx((uint8_t)(y0 & 0xFF));
    spi2_tx((uint8_t)(y1 >> 8));
    spi2_tx((uint8_t)(y1 & 0xFF));
    spi2_wait_idle();
    TFT_CS_HIGH();

    tft_cmd(0x2C);
}

static void tft_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                          uint8_t r, uint8_t g, uint8_t b)
{
    if (x >= TFT_W || y >= TFT_H || w == 0 || h == 0) return;
    if (x + w > TFT_W) w = TFT_W - x;
    if (y + h > TFT_H) h = TFT_H - y;

    tft_set_window(x, y, x + w - 1, y + h - 1);

    uint32_t total = (uint32_t)w * (uint32_t)h;
    TFT_DC_DATA();
    TFT_CS_LOW();
    while (total--)
    {
        spi2_tx(r);
        spi2_tx(g);
        spi2_tx(b);
    }
    spi2_wait_idle();
    TFT_CS_HIGH();
}

static void tft_draw_glyph(uint16_t x0, uint16_t y0, uint8_t scale, uint16_t cell_w, uint16_t cell_h,
                           const uint8_t *glyph, uint8_t fg_r, uint8_t fg_g, uint8_t fg_b)
{
    uint16_t glyph_w = 5U * scale;
    uint16_t glyph_h = 7U * scale;

    tft_set_window(x0, y0, x0 + cell_w - 1, y0 + cell_h - 1);
    TFT_DC_DATA();
    TFT_CS_LOW();

    for (uint16_t py = 0; py < cell_h; py++)
    {
        uint8_t gy = (py < glyph_h) ? (uint8_t)(py / scale) : 255U;
        for (uint16_t px = 0; px < cell_w; px++)
        {
            uint8_t gx = (px < glyph_w) ? (uint8_t)(px / scale) : 255U;
            if (gy < 7U && gx < 5U && ((glyph[gx] >> gy) & 0x01U))
            {
                spi2_tx(fg_r);
                spi2_tx(fg_g);
                spi2_tx(fg_b);
            }
            else
            {
                spi2_tx(RGB_BG_R);
                spi2_tx(RGB_BG_G);
                spi2_tx(RGB_BG_B);
            }
        }
    }

    spi2_wait_idle();
    TFT_CS_HIGH();
}

static void tft_draw_text_utf8(uint16_t x, uint16_t y, uint8_t scale,
                               uint8_t fg_r, uint8_t fg_g, uint8_t fg_b,
                               const char *str)
{
    uint16_t cell_w = 6U * scale;
    uint16_t cell_h = 8U * scale;

    while (*str != '\0')
    {
        uint8_t b0 = (uint8_t)str[0];
        const uint8_t *glyph = font5x7[0];

        if ((b0 == 0xD0 || b0 == 0xD1) && str[1] != '\0')
        {
            uint8_t b1 = (uint8_t)str[1];
            uint16_t cp = ((uint16_t)(b0 & 0x1F) << 6) | (b1 & 0x3F);
            if (cp >= 0x0410 && cp <= 0x042F)
            {
                glyph = font5x7_cyr[cp - 0x0410];
            }
            else if (cp >= 0x0430 && cp <= 0x044F)
            {
                glyph = font5x7_cyr[cp - 0x0430];
            }
            str += 2;
        }
        else
        {
            char ch = (char)b0;
            if (ch >= 'a' && ch <= 'z') ch -= ('a' - 'A');
            uint8_t idx = (ch >= 0x20 && ch <= 0x5A) ? (uint8_t)(ch - 0x20) : 0U;
            glyph = font5x7[idx];
            str += 1;
        }

        if (x + cell_w <= TFT_W)
        {
            tft_draw_glyph(x, y, scale, cell_w, cell_h, glyph, fg_r, fg_g, fg_b);
            x += cell_w;
        }
    }
}

static void tft_draw_hseg(uint16_t x, uint16_t y, uint16_t len, uint16_t thick,
                          uint8_t r, uint8_t g, uint8_t b)
{
    uint16_t bevel = thick / 2;
    for (uint16_t dy = 0; dy < thick; dy++)
    {
        uint16_t inset = (dy < bevel) ? (bevel - dy) : (dy - bevel + 1);
        if (inset * 2 < len)
        {
            tft_fill_rect(x + inset, y + dy, len - 2 * inset, 1, r, g, b);
        }
    }
}

static void tft_draw_vseg(uint16_t x, uint16_t y, uint16_t len, uint16_t thick,
                          uint8_t r, uint8_t g, uint8_t b)
{
    uint16_t bevel = thick / 2;
    for (uint16_t dx = 0; dx < thick; dx++)
    {
        uint16_t inset = (dx < bevel) ? (bevel - dx) : (dx - bevel + 1);
        if (inset * 2 < len)
        {
            tft_fill_rect(x + dx, y + inset, 1, len - 2 * inset, r, g, b);
        }
    }
}

/* Скошенная 7-сегментная цифра (современный стиль LED-табло) */
static void tft_draw_7seg_digit(uint16_t x, uint16_t y, uint8_t digit)
{
    static const uint8_t seg_map[10] = {
        0x3F, /* 0: A B C D E F */
        0x06, /* 1: B C */
        0x5B, /* 2: A B D E G */
        0x4F, /* 3: A B C D G */
        0x66, /* 4: B C F G */
        0x6D, /* 5: A C D F G */
        0x7D, /* 6: A C D E F G */
        0x07, /* 7: A B C */
        0x7F, /* 8: A B C D E F G */
        0x6F  /* 9: A B C D F G */
    };

    const uint16_t w = 114;
    const uint16_t h = 198;
    const uint16_t t = 20;
    const uint16_t g = 4; /* зазор между сегментами */
    const uint16_t hlen = w - t - 2 * g;
    const uint16_t vlen = (h - t) / 2 - 2 * g;

    uint8_t mask = (digit < 10) ? seg_map[digit] : 0x00;

    #define SEG_COLOR(bit) \
        ((mask & (1U << (bit))) ? RGB_SEG_ON_R : RGB_SEG_OFF_R), \
        ((mask & (1U << (bit))) ? RGB_SEG_ON_G : RGB_SEG_OFF_G), \
        ((mask & (1U << (bit))) ? RGB_SEG_ON_B : RGB_SEG_OFF_B)

    /* A (верх) */
    tft_draw_hseg(x + t / 2 + g, y, hlen, t, SEG_COLOR(0));
    /* B (право-верх) */
    tft_draw_vseg(x + w - t, y + t / 2 + g, vlen, t, SEG_COLOR(1));
    /* C (право-низ) */
    tft_draw_vseg(x + w - t, y + h / 2 + g, vlen, t, SEG_COLOR(2));
    /* D (низ) */
    tft_draw_hseg(x + t / 2 + g, y + h - t, hlen, t, SEG_COLOR(3));
    /* E (лево-низ) */
    tft_draw_vseg(x, y + h / 2 + g, vlen, t, SEG_COLOR(4));
    /* F (лево-верх) */
    tft_draw_vseg(x, y + t / 2 + g, vlen, t, SEG_COLOR(5));
    /* G (середина) */
    tft_draw_hseg(x + t / 2 + g, y + (h - t) / 2, hlen, t, SEG_COLOR(6));

    #undef SEG_COLOR
}

static void tft_draw_score(uint8_t score)
{
    if (score > 99) score = 99;
    uint8_t tens = score / 10;
    uint8_t ones = score % 10;

    if (tens != last_bal_tens)
    {
        tft_draw_7seg_digit(30, 24, tens);
        last_bal_tens = tens;
    }
    if (ones != last_bal_ones)
    {
        tft_draw_7seg_digit(176, 24, ones);
        last_bal_ones = ones;
    }
}

static void tft_draw_labels(void)
{
    tft_fill_rect(20, 244, 280, 3, RGB_LINE_R, RGB_LINE_G, RGB_LINE_B);
    tft_draw_text_utf8(24, 268, 4, RGB_LABEL_R, RGB_LABEL_G, RGB_LABEL_B, "ИГРЫ:");
    tft_draw_text_utf8(24, 336, 4, RGB_LABEL_R, RGB_LABEL_G, RGB_LABEL_B, "КОЛВ:");
    tft_draw_text_utf8(24, 404, 4, RGB_LABEL_R, RGB_LABEL_G, RGB_LABEL_B, "ТЕМП:");
}

static void tft_update_field(uint8_t row, uint8_t start_col)
{
    char tmp[8];
    /* Значения: ярко-красные во время настройки (in_settings == 1), ярко-жёлтые в обычном режиме */
    uint8_t vr = in_settings ? RGB_RED_R : RGB_YELLOW_R;
    uint8_t vg = in_settings ? RGB_RED_G : RGB_YELLOW_G;
    uint8_t vb = in_settings ? RGB_RED_B : RGB_YELLOW_B;

    if (row == 0 && start_col >= 12)
    {
        memcpy(tmp, &row0_buf[12], 4);
        tmp[4] = '\0';
        tft_draw_text_utf8(168, 268, 4, vr, vg, vb, tmp);
    }
    else if (row == 0 && start_col >= 5 && strncmp(row0_buf, "KOLV:", 5) == 0)
    {
        memcpy(tmp, &row0_buf[5], 3);
        tmp[3] = '\0';
        tft_draw_text_utf8(168, 336, 4, vr, vg, vb, tmp);
    }
    else if (row == 1 && start_col >= 5 && start_col < 10 && strncmp(row1_buf, "TEMP:", 5) == 0)
    {
        memcpy(tmp, &row1_buf[5], 4);
        tmp[4] = '\0';
        tft_draw_text_utf8(168, 404, 4, vr, vg, vb, tmp);
    }
    else if (row == 1 && start_col >= 14)
    {
        uint8_t val = 0;
        if (row1_buf[14] >= '0' && row1_buf[14] <= '9')
        {
            val = (uint8_t)(row1_buf[14] - '0');
            if (row1_buf[15] >= '0' && row1_buf[15] <= '9')
            {
                val = (uint8_t)(val * 10 + (row1_buf[15] - '0'));
            }
        }
        tft_draw_score(val);
    }
    else if (row == 0 && strncmp(row0_buf, "HACTP.", 6) == 0)
    {
        tft_fill_rect(0, 0, TFT_W, 240, RGB_BG_R, RGB_BG_G, RGB_BG_B);
        last_bal_tens = 255;
        last_bal_ones = 255;
        tft_draw_text_utf8(40, 100, 4, RGB_RED_R, RGB_RED_G, RGB_RED_B, "ВЫБОР ИГРЫ");
        tft_draw_labels();
        memcpy(tmp, &row0_buf[12], 4);
        tmp[4] = '\0';
        tft_draw_text_utf8(168, 268, 4, vr, vg, vb, tmp);
    }
    else if (row == 0 && strstr(row0_buf, "YCTAHOBJEHO") != NULL)
    {
        tft_fill_rect(0, 0, TFT_W, 240, RGB_BG_R, RGB_BG_G, RGB_BG_B);
        last_bal_tens = 255;
        last_bal_ones = 255;
        tft_draw_text_utf8(28, 100, 4, RGB_GREEN_R, RGB_GREEN_G, RGB_GREEN_B, "УСТАНОВЛЕНО");
    }
    else if (row == 0 && strncmp(row0_buf, "KOLV:", 5) == 0)
    {
        tft_draw_labels();
        memcpy(tmp, &row0_buf[5], 3);
        tmp[3] = '\0';
        tft_draw_text_utf8(168, 336, 4, vr, vg, vb, tmp);
    }
    else if (row == 1 && strncmp(row1_buf, "TEMP:", 5) == 0)
    {
        memcpy(tmp, &row1_buf[5], 4);
        tmp[4] = '\0';
        tft_draw_text_utf8(168, 404, 4, vr, vg, vb, tmp);
    }
    else if (row == 1 && strncmp(&row1_buf[10], "BAL:", 4) == 0)
    {
        tft_draw_score(0);
    }
}

static void tft_spi2_gpio_init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_SPI2_CLK_ENABLE();

    /* Управляющие пины: CS(PB0), DC(PB1), RESET(PB10) — Push-Pull */
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_10, GPIO_PIN_SET);
    GPIO_InitStruct.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_10;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* LED(PB14) — Open-Drain (5V-tolerant) для управления PNP 2N5401 от +5V */
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_14, GPIO_PIN_SET);
    GPIO_InitStruct.Pin = GPIO_PIN_14;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_OD;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* Аппаратный SPI2: SCK(PB13), MOSI(PB15) */
    GPIO_InitStruct.Pin = GPIO_PIN_13 | GPIO_PIN_15;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF5_SPI2;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* SPI2: Master, 8-bit, Mode 0, Software NSS, FPCLK1/2 = 10.5 МГц */
    SPI2->CR1 = 0;
    SPI2->CR2 = 0;
    SPI2->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI;
    SPI2->CR1 |= SPI_CR1_SPE;
}

void write_comanda(uint8_t comanda)
{
    tft_cmd(comanda);
}

void write_data(uint8_t data)
{
    tft_data(data);
}

void tft_sleep(uint8_t sleep)
{
    if (sleep)
    {
        tft_fill_rect(0, 0, TFT_W, TFT_H, 0, 0, 0);
        tft_cmd(0x28); /* Display OFF */
        tft_cmd(0x10); /* Sleep IN */
        TFT_LED_OFF();
        last_bal_tens = 255;
        last_bal_ones = 255;
    }
    else
    {
        lcd_init();
    }
}

void lcd_goto(uint8_t x, uint8_t y)
{
    cur_x = (x < 16) ? x : 15;
    cur_y = (y < 2) ? y : 1;
}

void lcd_string(const char *streeng)
{
    uint8_t start_col = cur_x;
    char *dst = (cur_y == 0) ? row0_buf : row1_buf;

    while (*streeng != '\0')
    {
        if (cur_x < 16)
        {
            dst[cur_x] = *streeng;
            cur_x++;
        }
        streeng++;
    }
    tft_update_field(cur_y, start_col);
}

void lcd_number(int num)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", num);
    lcd_string(buf);
}

void lcd_clear(void)
{
    memset(row0_buf, ' ', 16);
    memset(row1_buf, ' ', 16);
    row0_buf[16] = '\0';
    row1_buf[16] = '\0';
    last_bal_tens = 255;
    last_bal_ones = 255;

    if (ledon == 0)
    {
        tft_fill_rect(0, 0, TFT_W, TFT_H, 0, 0, 0);
    }
    else
    {
        tft_fill_rect(0, 0, TFT_W, TFT_H, RGB_BG_R, RGB_BG_G, RGB_BG_B);
        tft_draw_labels();
        tft_draw_score(0);
    }
    cur_x = 0;
    cur_y = 0;
}

void lcd_init(void)
{
    tft_spi2_gpio_init();
    TFT_LED_ON();

    /* Аппаратный сброс ILI9488 */
    TFT_RST_HIGH();
    HAL_Delay(10);
    TFT_RST_LOW();
    HAL_Delay(20);
    TFT_RST_HIGH();
    HAL_Delay(120);

    /* Инициализация ILI9488 (4-wire SPI, 18-bit RGB666, портрет 320x480) */
    tft_cmd(0xE0);
    tft_data(0x00); tft_data(0x03); tft_data(0x09); tft_data(0x08); tft_data(0x16);
    tft_data(0x0A); tft_data(0x3F); tft_data(0x78); tft_data(0x4C); tft_data(0x09);
    tft_data(0x0A); tft_data(0x08); tft_data(0x16); tft_data(0x1A); tft_data(0x0F);

    tft_cmd(0xE1);
    tft_data(0x00); tft_data(0x16); tft_data(0x19); tft_data(0x03); tft_data(0x0F);
    tft_data(0x05); tft_data(0x32); tft_data(0x45); tft_data(0x46); tft_data(0x04);
    tft_data(0x0E); tft_data(0x0D); tft_data(0x35); tft_data(0x37); tft_data(0x0F);

    tft_cmd(0xC0); tft_data(0x17); tft_data(0x15);
    tft_cmd(0xC1); tft_data(0x41);
    tft_cmd(0xC5); tft_data(0x00); tft_data(0x12); tft_data(0x80);

    tft_cmd(0x36); tft_data(0x48); /* Портретная ориентация 320x480 (MX=1, BGR=1) */
    tft_cmd(0x3A); tft_data(0x66); /* 18-bit/pixel для SPI ILI9488 */
    tft_cmd(0xB0); tft_data(0x00);
    tft_cmd(0xB1); tft_data(0xA0);
    tft_cmd(0xB4); tft_data(0x02);
    tft_cmd(0xB6); tft_data(0x02); tft_data(0x02);
    tft_cmd(0xE9); tft_data(0x00);
    tft_cmd(0xF7); tft_data(0xA9); tft_data(0x51); tft_data(0x2C); tft_data(0x82);

    tft_cmd(0x11); /* Sleep Out */
    HAL_Delay(120);
    tft_cmd(0x29); /* Display ON */
    HAL_Delay(20);

    ledon = 1;
    lcd_clear();
}
