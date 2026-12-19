#include "sd_card.h"
#include <string.h>

static void enqueue(sd_card_t *c, uint8_t v)
{
    if (c->response_len < sizeof(c->response)) c->response[c->response_len++] = v;
}
static void enqueue_r1(sd_card_t *c, uint8_t status)
{
    /* One idle byte before R1: command polling must tolerate it. */
    enqueue(c, 0xff);
    enqueue(c, status);
}
static int sector_load(sd_card_t *c)
{
    if (fseek(c->disk, (long)(c->stream_lba * 512u), SEEK_SET)) return -1;
    size_t n=fread(c->sector,1,512,c->disk);
    if (n<512) memset(c->sector+n,0xff,512-n);
    return 0;
}
static void setup_stream(sd_card_t *c, unsigned mode, uint32_t lba)
{
    c->stream_mode = (int)mode;
    c->stream_lba = c->sd_hc ? lba : lba/512u;
    c->stream_stage = 0;
    c->stream_wait = c->wait_ff;
    c->stream_pos = 0;
}
static void command_done(sd_card_t *c)
{
    unsigned cmd = c->cmd[0]&63;
    uint32_t arg=((uint32_t)c->cmd[1]<<24)|((uint32_t)c->cmd[2]<<16)|((uint32_t)c->cmd[3]<<8)|c->cmd[4];
    c->commands++;
    c->response_len=c->response_read=0;
    switch (cmd) {
        case 0: c->ready=0; c->app_command=0; c->stream_mode=0; enqueue_r1(c,1);break;
        case 8:
            enqueue_r1(c,c->ready?0:1);
            enqueue(c,0);enqueue(c,0);enqueue(c,1);enqueue(c,0xaa);break;
        case 55: c->app_command=1;enqueue_r1(c,c->ready?0:1);break;
        case 41:
            if (!c->app_command) { c->bad_command++;enqueue_r1(c,4);break; }
            c->app_command=0;c->ready=1;enqueue_r1(c,0);break;
        case 58:
            enqueue_r1(c,c->ready?0:1);
            enqueue(c,0xc0);enqueue(c,0xff);enqueue(c,0x80);enqueue(c,0x00);break;
        case 16: enqueue_r1(c,c->ready?0:1);break;
        case 59: enqueue_r1(c,c->ready?0:1);break;
        case 17: enqueue_r1(c,c->ready?0:1);setup_stream(c,1,arg);break;
        case 18: enqueue_r1(c,c->ready?0:1);setup_stream(c,2,arg);c->cmd18_data_base=c->data_bytes;c->cmd18_count++;break;
        case 12:
            c->stream_mode=0;c->cmd12_count++;
            /* CMD12 supplies one extra stuff byte before R1. */
            enqueue(c,0xff);enqueue_r1(c,0);break;
        default:c->bad_command++;enqueue_r1(c,4);break;
    }
}
int sd_card_open(sd_card_t *c, const char *path, unsigned ff)
{
    memset(c,0,sizeof(*c));
    c->disk=fopen(path,"rb");
    if (!c->disk) return -1;
    c->wait_ff=ff;
    c->sd_hc=1;
    return 0;
}
void sd_card_close(sd_card_t *c)
{
    if(c->disk) fclose(c->disk);
    c->disk=NULL;
}
void sd_card_select(sd_card_t *c,int selected)
{
    if (c->selected && !selected) {
        c->cmd_index=0;
        c->response_len=c->response_read=0;
        /* CMD18 session is terminated by CMD12 in correct firmware. */
    }
    c->selected=selected;
}
static uint8_t next_data(sd_card_t *c)
{
    if(c->stream_stage==0) {
        if(c->stream_wait) {c->stream_wait--;return 0xff;}
        if(sector_load(c)) {c->bad_command++;return 0xff;}
        c->stream_stage=1;
    }
    if(c->stream_stage==1) {c->stream_stage=2;return 0xfe;}
    if(c->stream_stage==2) {
        uint8_t b=c->sector[c->stream_pos++];c->data_bytes++;
        if(c->stream_pos==512) c->stream_stage=3;
        return b;
    }
    if(c->stream_stage==3) {c->stream_stage=4;return 0xff;}
    c->stream_stage=0;c->stream_pos=0;c->stream_lba++;
    c->stream_wait=c->wait_ff;
    if(c->stream_mode==1) c->stream_mode=0;
    return 0xff;
}
uint8_t sd_card_exchange(sd_card_t *c,uint8_t mosi)
{
    c->spi_count++;
    if(!c->selected) return 0xff;
    /* Commands are accepted while CMD18 is active, to allow CMD12. */
    if(!c->cmd_index && (mosi&0xc0)==0x40) {
        c->cmd[0]=mosi;c->cmd_index=1;
        return 0xff;
    }
    if(c->cmd_index) {
        c->cmd[c->cmd_index++]=mosi;
        if(c->cmd_index==6) {c->cmd_index=0;command_done(c);}
        return 0xff;
    }
    if(c->response_read < c->response_len) {
        uint8_t b=c->response[c->response_read++];
        if(c->response_read==c->response_len) c->response_read=c->response_len=0;
        return b;
    }
    if(c->stream_mode) return next_data(c);
    return 0xff;
}
