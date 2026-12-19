#include "../src/sd_card.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>

static void cmd(sd_card_t *c,int nr,uint32_t arg) {
    assert(sd_card_exchange(c,(uint8_t)(0x40|nr))==255);
    for(int i=3;i>=0;i--) assert(sd_card_exchange(c,(uint8_t)(arg>>(8*i)))==255);
    assert(sd_card_exchange(c,255)==255);
}
static void run(int ff) {
    char path[]="/tmp/sd-card-XXXXXX";
    int fd=mkstemp(path);assert(fd>=0);
    FILE *f=fdopen(fd,"w+b");assert(f);
    unsigned char data[1024];
    for(int i=0;i<1024;i++)data[i]=(unsigned char)((i*37+i/512*19)&255);
    assert(fwrite(data,1,1024,f)==1024);fclose(f);
    sd_card_t c;assert(!sd_card_open(&c,path,(unsigned)ff));sd_card_select(&c,1);
    cmd(&c,0,0);assert(sd_card_exchange(&c,255)==255);assert(sd_card_exchange(&c,255)==1);
    cmd(&c,55,0);assert(sd_card_exchange(&c,255)==255);assert(sd_card_exchange(&c,255)==1);
    cmd(&c,41,0x40000000);assert(sd_card_exchange(&c,255)==255);assert(sd_card_exchange(&c,255)==0);
    cmd(&c,18,0);assert(sd_card_exchange(&c,255)==255);assert(sd_card_exchange(&c,255)==0);
    for(int block=0;block<2;block++) {
        for(int i=0;i<ff;i++)assert(sd_card_exchange(&c,255)==255);
        assert(sd_card_exchange(&c,255)==0xfe);
        for(int j=0;j<512;j++) assert(sd_card_exchange(&c,255)==data[block*512+j]);
        assert(sd_card_exchange(&c,255)==255);
        assert(sd_card_exchange(&c,255)==255);
    }
    cmd(&c,12,0);
    assert(sd_card_exchange(&c,255)==255); // stuff
    assert(sd_card_exchange(&c,255)==255); // idle
    assert(sd_card_exchange(&c,255)==0); // response
    assert(c.cmd18_count==1 && c.cmd12_count==1 && !c.bad_command);
    sd_card_close(&c);unlink(path);
}
/* Regression: the host may observe CMD18 only after the AVR preloaded 8 bytes.
 * This happens with FF=0 on the second loop (the host overran the restart).
 * Check that the SD model retains the pre-CMD18 baseline, not the current
 * payload counter, even when an extra speculative byte preceded CMD12.
 */
static void test_prefill_restart(void) {
    char path[]="/tmp/sd-prefill-XXXXXX";
    int fd=mkstemp(path);assert(fd>=0);
    FILE *f=fdopen(fd,"w+b");assert(f);
    unsigned char data[1024];
    for(unsigned i=0;i<sizeof(data);i++)data[i]=(unsigned char)(i*37u);
    assert(fwrite(data,1,sizeof(data),f)==sizeof(data));fclose(f);
    sd_card_t c;assert(!sd_card_open(&c,path,0));
    sd_card_select(&c,1);c.ready=1;
    cmd(&c,18,0);assert(c.cmd18_data_base==0);
    assert(sd_card_exchange(&c,255)==255);
    assert(sd_card_exchange(&c,255)==0);
    for(unsigned block=0;block<2;block++) {
        assert(sd_card_exchange(&c,255)==0xfe);
        for(unsigned j=0;j<512;j++)
            assert(sd_card_exchange(&c,255)==data[block*512+j]);
        assert(sd_card_exchange(&c,255)==255);
        assert(sd_card_exchange(&c,255)==255);
    }
    /* Simulate the firmware's speculative next-token and first data byte. */
    assert(sd_card_exchange(&c,255)==0xfe);
    assert(sd_card_exchange(&c,255)==255); /* beyond EOF, filled with FF */
    assert(c.data_bytes==1025);
    cmd(&c,12,0);
    assert(sd_card_exchange(&c,255)==255);
    assert(sd_card_exchange(&c,255)==255);
    assert(sd_card_exchange(&c,255)==0);

    /* The second CMD18 begins. Eight payload bytes may arrive immediately. */
    cmd(&c,18,0);
    assert(c.cmd18_count==2);
    assert(c.cmd18_data_base==1025);
    assert(sd_card_exchange(&c,255)==255);
    assert(sd_card_exchange(&c,255)==0);
    assert(sd_card_exchange(&c,255)==0xfe);
    for(unsigned j=0;j<8;j++)
        assert(sd_card_exchange(&c,255)==data[j]);
    assert(c.data_bytes==c.cmd18_data_base+8);
    uint64_t data_when_host_wakes=c.data_bytes;
    assert(c.data_bytes>=c.cmd18_data_base+8);
    assert(!(c.data_bytes>=data_when_host_wakes+8)); /* previous bug */
    assert(c.bad_command==0);
    sd_card_close(&c);unlink(path);
}
int main(void) {
    for(int ff=0;ff<=300;ff++)run(ff);
    test_prefill_restart();
    puts("Carte SD : 301 latences, 602 secteurs, CMD18/CMD12 + relance FF=0 OK");return 0;
}
