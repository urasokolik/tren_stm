#include "i2c.h"
#include <stdio.h>

extern uint8_t ledon;

/*
 * ==============================================================================
 * Драйвер цветного TFT-экрана 3.5" 480x320 (ILI9488) по аппаратному SPI2
 * Распайка:
 *   CS    -> PB0
 *   DC/RS -> PB1
 *   RESET -> PB10
 *   SCK   -> PB13 (SPI2_SCK, AF5)
 *   LED   -> PB14 (подсветка, опционально через ключ; или 3.3V через резистор)
 *   MOSI  -> PB15 (SPI2_MOSI, AF5)
 * ==============================================================================
 */

#define TFT_W 480
#define TFT_H 320

#define TFT_CS_LOW()   (GPIOB->BSRR = (uint32_t)GPIO_PIN_0 << 16U)
#define TFT_CS_HIGH()  (GPIOB->BSRR = GPIO_PIN_0)
#define TFT_DC_CMD()   (GPIOB->BSRR = (uint32_t)GPIO_PIN_1 << 16U)
#define TFT_DC_DATA()  (GPIOB->BSRR = GPIO_PIN_1)
#define TFT_RST_LOW()  (GPIOB->BSRR = (uint32_t)GPIO_PIN_10 << 16U)
#define TFT_RST_HIGH() (GPIOB->BSRR = GPIO_PIN_10)
#define TFT_LED_ON()   (GPIOB->BSRR = GPIO_PIN_14)
#define TFT_LED_OFF()  (GPIOB->BSRR = (uint32_t)GPIO_PIN_14 << 16U)

/* Цвета RGB888 (для ILI9488 SPI 18-bit: передаются старшие 6 бит каждого канала) */
#define RGB_BG_R      11
#define RGB_BG_G      18
#define RGB_BG_B      32

#define RGB_WHITE_R   248
#define RGB_WHITE_G   250
#define RGB_WHITE_B   252

#define RGB_YELLOW_R  255
#define RGB_YELLOW_G  212
#define RGB_YELLOW_B  59

#define RGB_CYAN_R    56
#define RGB_CYAN_G    189
#define RGB_CYAN_B    248

#define RGB_GREEN_R   74
#define RGB_GREEN_G   222
#define RGB_GREEN_B   128

#define RGB_LINE_R    30
#define RGB_LINE_G    64
#define RGB_LINE_B    104

static uint8_t cur_x = 0;
static uint8_t cur_y = 0;

/* Компактный шрифт 5x7 (ASCII 0x20..0x5F: пробел, цифры, знаки, заглавные A..Z) */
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

static void tft_draw_char_cell(uint8_t col, uint8_t row, char ch)
{
    if (col >= 16 || row >= 2) return;

    /* Верхняя строка y=0: масштаб 4 (ячейка 28x44). Нижняя y=1: масштаб 5 (ячейка 28x48) */
    uint8_t scale = (row == 0) ? 4U : 5U;
    uint16_t cell_w = 28U;
    uint16_t cell_h = (row == 0) ? 44U : 48U;
    uint16_t x0 = 16U + (uint16_t)col * cell_w;
    uint16_t y0 = (row == 0) ? 44U : 184U;

    uint8_t fg_r = RGB_WHITE_R, fg_g = RGB_WHITE_G, fg_b = RGB_WHITE_B;
    if (row == 0 && col >= 12)
    {
        fg_r = RGB_YELLOW_R; fg_g = RGB_YELLOW_G; fg_b = RGB_YELLOW_B;
    }
    else if (row == 1)
    {
        if (col >= 10)
        {
            fg_r = RGB_GREEN_R; fg_g = RGB_GREEN_G; fg_b = RGB_GREEN_B;
        }
        else
        {
            fg_r = RGB_CYAN_R; fg_g = RGB_CYAN_G; fg_b = RGB_CYAN_B;
        }
    }

    if (ch >= 'a' && ch <= 'z') ch -= ('a' - 'A');
    uint8_t idx = (ch >= 0x20 && ch <= 0x5A) ? (uint8_t)(ch - 0x20) : 0U;
    const uint8_t *glyph = font5x7[idx];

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

static void tft_spi2_gpio_init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_SPI2_CLK_ENABLE();

    /* Управляющие пины: CS(PB0), DC(PB1), RESET(PB10), LED(PB14) */
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_10 | GPIO_PIN_14, GPIO_PIN_SET);
    GPIO_InitStruct.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_10 | GPIO_PIN_14;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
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
    while (*streeng != '\0')
    {
        if (cur_x < 16)
        {
            tft_draw_char_cell(cur_x, cur_y, *streeng);
            cur_x++;
        }
        streeng++;
    }
}

void lcd_number(int num)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", num);
    lcd_string(buf);
}

void lcd_clear(void)
{
    if (ledon == 0)
    {
        tft_fill_rect(0, 0, TFT_W, TFT_H, 0, 0, 0);
    }
    else
    {
        tft_fill_rect(0, 0, TFT_W, TFT_H, RGB_BG_R, RGB_BG_G, RGB_BG_B);
        tft_fill_rect(16, 136, 448, 4, RGB_LINE_R, RGB_LINE_G, RGB_LINE_B);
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

    /* Инициализация ILI9488 (4-wire SPI, 18-bit RGB666, альбомная 480x320) */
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

    tft_cmd(0x36); tft_data(0x28); /* Landscape 480x320 (MV=1, BGR=1) */
    tft_cmd(0x3A); tft_data(0x66); /* 18-bit/pixel (обязательно для SPI ILI9488) */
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
