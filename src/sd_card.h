#ifndef SD_CARD_H
#define SD_CARD_H
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>

typedef struct {
    FILE *disk;
    int selected;
    int ready;
    int app_command;
    int sd_hc;
    unsigned wait_ff;
    unsigned cmd_index;
    uint8_t cmd[6];
    uint8_t response[16];
    unsigned response_read, response_len;
    int stream_mode; /* 0 stopped, 1 CMD17, 2 CMD18 */
    uint32_t stream_lba;
    unsigned stream_stage; /* 0 wait, 1 token, 2 data, 3 crc1, 4 crc2 */
    unsigned stream_pos, stream_wait;
    uint8_t sector[512];
    uint64_t spi_count, commands, cmd18_count, cmd12_count;
    uint64_t data_bytes;
    /* Absolute payload counter captured when CMD18 is decoded, before any prefetch. */
    uint64_t cmd18_data_base;
    unsigned bad_command;
} sd_card_t;

int sd_card_open(sd_card_t *c, const char *path, unsigned ff);
void sd_card_close(sd_card_t *c);
void sd_card_select(sd_card_t *c, int selected);
uint8_t sd_card_exchange(sd_card_t *c, uint8_t mosi);
#endif
