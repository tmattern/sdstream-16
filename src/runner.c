/* SDSTREAM mixed 8/16-bit benchmark on the real AVR ELF, case A (D8 continuous).
 * Host harness only; never linked into the Arduino firmware.
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include "sd_card.h"
#include "schedule.h"
#include "sim_avr.h"
#include "sim_elf.h"
#include "sim_io.h"
#include "sim_irq.h"
#include "avr_ioport.h"
#include "avr_spi.h"
#include "sim_vcd_file.h"

#define PINB_DATA  0x23
#define SPCR_DATA  0x4c
#define SPSR_DATA  0x4d
#define SPDR_DATA  0x4e
#define DDRB_DATA  0x24
#define PORTB_DATA 0x25
#define DDRD_DATA  0x2a
#define PORTD_DATA 0x2b

typedef struct {
    uint64_t cycle, data_bytes;
    uint32_t lba;
    uint16_t pos, wait;
    uint8_t mosi, miso, prior_stage, new_stage, cs, ddrd, portd;
} spi_trace_t;
#define SPI_TAIL 64u

typedef struct {
    spi_trace_t spi_tail[SPI_TAIL];
    unsigned spi_tail_count;
    avr_t *avr;
    avr_irq_t *spi_input;
    avr_irq_t *d8;
    sd_card_t sd;
    avr_vcd_t vcd;
    bool vcd_active;
    uint8_t *expected;
    size_t expected_len;
    unsigned nloops, grace, phase, max_cycles;
    unsigned ff, spi_bytes;
    const char *program;
    uint32_t rng;
    uint64_t tests, verified, byte_reads, word_reads;
    uint64_t max_release, sum_release;
    bool d8_asserted, diagnose;
    int failure;
} bench_t;

static void spi_out_hook(struct avr_irq_t *irq, uint32_t value, void *param)
{
    (void)irq;
    bench_t *b=(bench_t*)param;
    bool cs= ((b->avr->data[DDRB_DATA] & 4u) && !(b->avr->data[PORTB_DATA]&4u));
    if (cs != (bool)b->sd.selected) sd_card_select(&b->sd,cs);
    unsigned stage=b->sd.stream_stage;
    unsigned pos=b->sd.stream_pos;
    unsigned wait=b->sd.stream_wait;
    uint32_t lba=b->sd.stream_lba;
    uint8_t response=sd_card_exchange(&b->sd,(uint8_t)value);
    if(b->diagnose) {
        spi_trace_t *t=&b->spi_tail[b->spi_tail_count%SPI_TAIL];
        *t=(spi_trace_t){.cycle=b->avr->cycle, .data_bytes=b->sd.data_bytes,
            .lba=lba, .pos=(uint16_t)pos, .wait=(uint16_t)wait,
            .mosi=(uint8_t)value, .miso=response,
            .prior_stage=(uint8_t)stage, .new_stage=(uint8_t)b->sd.stream_stage,
            .cs=(uint8_t)cs, .ddrd=b->avr->data[DDRD_DATA],
            .portd=b->avr->data[PORTD_DATA]};
        b->spi_tail_count++;
    }
    avr_raise_irq(b->spi_input,response);
}

/* Registers are data-space addresses on ATmega328P, not I/O offsets. */
static void dump_state(const bench_t *b, const char *why)
{
    const avr_t *a=b->avr;
    fprintf(stderr,
        "DIAG %-20s cycle=%" PRIu64 " PC=0x%08" PRIX32
        " PINB=%02x DDRB=%02x PORTB=%02x DDRD=%02x PORTD=%02x"
        " SPCR=%02x SPSR=%02x SPDR=%02x"
        " SD{CMD18=%" PRIu64 ",CMD12=%" PRIu64 ",SPI=%" PRIu64
        ",DATA=%" PRIu64 ",stage=%u,wait=%u,lba=%u,mode=%d}\n",
        why,a->cycle,(uint32_t)a->pc,
        a->data[PINB_DATA],a->data[DDRB_DATA],a->data[PORTB_DATA],
        a->data[DDRD_DATA],a->data[PORTD_DATA],
        a->data[SPCR_DATA],a->data[SPSR_DATA],a->data[SPDR_DATA],
        b->sd.cmd18_count,b->sd.cmd12_count,b->sd.spi_count,
        b->sd.data_bytes,b->sd.stream_stage,b->sd.stream_wait,
        b->sd.stream_lba,b->sd.stream_mode);
}
static void dump_spi_tail(const bench_t *b)
{
    unsigned total=b->spi_tail_count;
    unsigned n=total<SPI_TAIL?total:SPI_TAIL;
    fprintf(stderr,"SPI last %u transfers (stage 0=wait,1=token,2=data,3/4=CRC):\n",n);
    for(unsigned j=0;j<n;j++) {
        const spi_trace_t *t=&b->spi_tail[(total-n+j)%SPI_TAIL];
        fprintf(stderr,"  cycle=%" PRIu64 " LBA=%" PRIu32
            " stage=%u>%u pos=%u wait=%u MOSI=%02X MISO=%02X"
            " data=%" PRIu64 " cs=%u DDRD=%02X PORTD=%02X\n",
            t->cycle,t->lba,t->prior_stage,t->new_stage,
            t->pos,t->wait,t->mosi,t->miso,t->data_bytes,
            t->cs,t->ddrd,t->portd);
    }
}
static bool advance(bench_t *b,uint64_t until)
{
    if(until > b->max_cycles) {b->failure=1;return false;}
    while(b->avr->cycle < until) {
        if(b->avr->state==cpu_Crashed || b->avr->state==cpu_Done) {
            b->failure=1;return false;
        }
        avr_run(b->avr);
        if(b->d8_asserted && (b->avr->data[PINB_DATA]&1u)) {
            fprintf(stderr,"FAIL PINB: PB0 rose while D8 actively held low; suspect GPIO/pull-up model\n");
            dump_state(b,"PB0 unexpected high");
            b->failure=1;
            return false;
        }
    }
    return true;
}
static bool until_cmd18(bench_t *b,uint64_t count)
{
    while(b->sd.cmd18_count < count) {
        if(!advance(b,b->avr->cycle+64)) return false;
    }
    return true;
}
static int sample(bench_t *b,size_t index,char opcode,unsigned half,uint64_t t)
{
    if(!advance(b,t)) return -1;
    uint8_t ddr=b->avr->data[DDRD_DATA], port=b->avr->data[PORTD_DATA];
    if(ddr!=0xff || port!=b->expected[index]) {
        fprintf(stderr,"FAIL DATA pos=%zu op=%c half=%u cycle=%" PRIu64
                       " DDRD=%02X PORTD=%02X expected=%02X\n",
                       index,opcode,half,b->avr->cycle,ddr,port,b->expected[index]);
        dump_state(b,"DATA mismatch");
        return -1;
    }
    return 0;
}
static bool verify_one(bench_t *b, instr_t ins, size_t offset, uint64_t begin)
{
    if(!advance(b,begin)) return false;
    /* Exactly one active-low pulse, even for width 2. A0 is not decoded. */
    avr_raise_irq(b->d8,0);
    b->d8_asserted=true;
    if(b->avr->data[PINB_DATA]&1u) {
        fprintf(stderr,"FAIL PINB: PB0 did not go low on D8 assertion\n");
        dump_state(b,"D8 assert");
        return false;
    }
    if(b->diagnose && b->tests==0) dump_state(b,"first D8 low");
    for(unsigned half=0;half<ins.width;half++) {
        /* Check throughout the last 2 AVR cycles of each 6809 bus access.
         * Ticks are instruction-quantized in simavr, not analog samples. */
        unsigned tick=half*16u;
        if(sample(b,offset+half,ins.name,half,begin+tick+14))return false;
        if(sample(b,offset+half,ins.name,half,begin+tick+15))return false;
    }
    uint64_t end=begin+ins.width*16u;
    if(!advance(b,end))return false;
    b->d8_asserted=false;
    avr_raise_irq(b->d8,1);
    if(!(b->avr->data[PINB_DATA]&1u)) {
        fprintf(stderr,"FAIL PINB: PB0 did not return high on D8 release\n");
        dump_state(b,"D8 release");
        return false;
    }
    /* Watch for the release, WITHOUT changing the next instruction time. */
    uint64_t limit=end+14;
    while(b->avr->data[DDRD_DATA] != 0 && b->avr->cycle < limit) {
        if(!advance(b,b->avr->cycle+1))return false;
    }
    if(b->avr->data[DDRD_DATA]) {
        fprintf(stderr,"FAIL BUS: DDRD still active %" PRIu64 " AVR cycles after D8 release\n",b->avr->cycle-end);
        return false;
    }
    uint64_t release=b->avr->cycle-end;
    if(release>b->max_release)b->max_release=release;
    b->sum_release+=release;
    b->verified += ins.width;
    b->tests++;
    if(ins.width==1)b->byte_reads++;else b->word_reads++;
    return true;
}
static bool run_stream(bench_t *b)
{
    for(unsigned loop=0;loop<b->nloops;loop++) {
        if(!until_cmd18(b,(uint64_t)loop+1)) {
            fprintf(stderr,"FAIL WAIT_CMD18 (cycle=%" PRIu64 ", seen=%" PRIu64 ")\n",b->avr->cycle,b->sd.cmd18_count);
            return false;
        }
        /* Verify SPI really progressed into CMD18 payload, not just command transmit.
         * On entry, CMD18_count increments at command byte 6, before R1/preload.
         * The baseline MUST be captured at CMD18 itself: when FF=0, the
         * preceding loop can run CMD12, CMD18 and preload 8+ bytes before
         * this host loop resumes. Sampling data_bytes here causes a false timeout.
         */
        uint64_t data_at_cmd=b->sd.cmd18_data_base;
        uint64_t ready_deadline=b->avr->cycle+20000u;
        while(b->sd.data_bytes < data_at_cmd+8u && b->avr->cycle<ready_deadline) {
            if(!advance(b,b->avr->cycle+32u)) return false;
        }
        if(b->sd.data_bytes < data_at_cmd+8u) {
            fprintf(stderr,"FAIL PREFILL: SD payload not read after CMD18 (8 bytes expected)\n");
            dump_state(b,"prefill timeout");
            return false;
        }
        if(b->diagnose) dump_state(b,"SD payload ready");
        /* The firmware V5 preloads eight bytes; no read before that. */
        uint64_t begin=b->avr->cycle+b->grace+b->phase;
        size_t pos=0;
        uint32_t opindex=0;
        while(pos<b->expected_len) {
            instr_t ins=sd_schedule_next(b->program,opindex++,&b->rng);
            if(pos+ins.width>b->expected_len)ins=sd_loads[0];
            if(!verify_one(b,ins,pos,begin))return false;
            pos+=ins.width;
            begin+=ins.cycles*16u;
        }
        /* The firmware must stop CMD18 and eventually start the next loop. */
        if(!advance(b,begin+1024))return false;
        if(b->sd.cmd12_count < (uint64_t)loop+1) {
            /* Wait some more: the final FIFO flush and SD stop may require it. */
            uint64_t deadline=b->avr->cycle+50000u;
            while(b->sd.cmd12_count < (uint64_t)loop+1 && b->avr->cycle<deadline)
                if(!advance(b,b->avr->cycle+64))return false;
            if(b->sd.cmd12_count < (uint64_t)loop+1) {
                fprintf(stderr,"FAIL CMD12: loop %u did not close (read %zu bytes)\n",loop,pos);
                return false;
            }
        }
    }
    return true;
}
static void usage(const char *arg)
{
    fprintf(stderr,"Usage: %s --elf firmware.elf --card fat16.img --expected test.bin [options]\n"
      "  --program byte|word|mixed|triplets   (default mixed)\n"
      "  --loops N    (default 1)\n"
      "  --ff N       (default 32)\n"
      "  --phase N    AVR cycles [0..15] (default 0)\n"
      "  --grace N    cycles after SD prefill observed (default 512)\n"
      "  --diagnose   dump GPIO, SPI, CPU and SD state on first read\n"
      "  --max-cycles N    CPU timeout (default 250000000)\n"
      "  --trace file.vcd    optional waveform\n",arg);
}
static unsigned parse_uint(const char *s,const char *label)
{
    char *end=NULL;
    unsigned long x=strtoul(s,&end,0);
    if(!*s||*end||x>1000000000ul) {fprintf(stderr,"invalid %s: %s\n",label,s);exit(2);}return (unsigned)x;
}
int main(int argc,char **argv)
{
    const char *elf=NULL,*card=NULL,*expected=NULL,*trace=NULL;
    bench_t b={0};
    b.program="mixed";b.rng=0x5F3759DFu;b.nloops=1;b.ff=32;b.grace=512;b.max_cycles=250000000u;
    for(int i=1;i<argc;i++) {
        if(!strcmp(argv[i],"--help")) {usage(argv[0]);return 0;}
        if(!strcmp(argv[i],"--diagnose")) {b.diagnose=true;continue;}
        if(i+1>=argc) {usage(argv[0]);return 2;}
        const char *v=argv[++i];
        if(!strcmp(argv[i-1],"--elf"))elf=v;
        else if(!strcmp(argv[i-1],"--card"))card=v;
        else if(!strcmp(argv[i-1],"--expected"))expected=v;
        else if(!strcmp(argv[i-1],"--program"))b.program=v;
        else if(!strcmp(argv[i-1],"--loops"))b.nloops=parse_uint(v,"loops");
        else if(!strcmp(argv[i-1],"--ff"))b.ff=parse_uint(v,"ff");
        else if(!strcmp(argv[i-1],"--phase"))b.phase=parse_uint(v,"phase");
        else if(!strcmp(argv[i-1],"--grace"))b.grace=parse_uint(v,"grace");
        else if(!strcmp(argv[i-1],"--max-cycles"))b.max_cycles=parse_uint(v,"max-cycles");
        else if(!strcmp(argv[i-1],"--trace"))trace=v;
        else {usage(argv[0]);return 2;}
    }
    if(!elf||!card||!expected||b.phase>15||!b.nloops) {usage(argv[0]);return 2;}
    FILE *f=fopen(expected,"rb");
    if(!f){perror(expected);return 2;}
    if(fseek(f,0,SEEK_END)){perror("seek");return 2;}
    long size=ftell(f);if(size<1||size>1024*1024){fprintf(stderr,"expected file length invalid\n");return 2;}
    rewind(f);b.expected_len=(size_t)size;b.expected=malloc((size_t)size);
    if(!b.expected||fread(b.expected,1,(size_t)size,f)!=(size_t)size) {fprintf(stderr,"reading expected failed\n");return 2;}
    fclose(f);
    if(sd_card_open(&b.sd,card,b.ff)){perror(card);return 2;}
    elf_firmware_t fw={0};
    if(elf_read_firmware(elf,&fw)){fprintf(stderr,"cannot load ELF: %s\n",elf);return 2;}
    b.avr=avr_make_mcu_by_name("atmega328p");
    if(!b.avr){fprintf(stderr,"atmega328p not available in simavr\n");return 2;}
    b.avr->frequency=16000000;
    /* D8 is driven by an external decoder, not a weak AVR pull-up.
     * simavr v1.8's SET_EXTERNAL masks may overwrite an asserted PB0=0
     * when another bit of PORTB/DDRB changes. Let the PIN0 IRQ own PB0.
     */
    b.avr->options.no_pullups=1;
    avr_init(b.avr);
    avr_load_firmware(b.avr,&fw);
    b.avr->frequency=16000000;
    b.d8=avr_io_getirq(b.avr,AVR_IOCTL_IOPORT_GETIRQ('B'),0);
    b.spi_input=avr_io_getirq(b.avr,AVR_IOCTL_SPI_GETIRQ(0),SPI_IRQ_INPUT);
    avr_irq_t *out=avr_io_getirq(b.avr,AVR_IOCTL_SPI_GETIRQ(0),SPI_IRQ_OUTPUT);
    if(!b.d8||!b.spi_input||!out){fprintf(stderr,"missing simavr PB0/SPI0 IRQ\n");return 2;}
    avr_irq_register_notify(out,spi_out_hook,&b);
    avr_raise_irq(b.d8,1);
    if(trace) {
        if(avr_vcd_init(b.avr,trace,&b.vcd,1)==0) {
            avr_vcd_add_signal(&b.vcd,b.d8,1,"D8");
            avr_vcd_add_signal(&b.vcd,avr_io_getirq(b.avr,AVR_IOCTL_IOPORT_GETIRQ('D'),IOPORT_IRQ_REG_PORT),8,"PORTD");
            avr_vcd_add_signal(&b.vcd,avr_io_getirq(b.avr,AVR_IOCTL_IOPORT_GETIRQ('D'),IOPORT_IRQ_DIRECTION_ALL),8,"DDRD");
            avr_vcd_add_signal(&b.vcd,out,8,"MOSI_SPI");
            avr_vcd_add_signal(&b.vcd,b.spi_input,8,"MISO_SPI");
            avr_vcd_start(&b.vcd);b.vcd_active=true;
        }
    }
    bool ok=run_stream(&b);
    if(!ok && b.diagnose) {
        dump_state(&b,"FINAL FAILURE");
        dump_spi_tail(&b);
    }
    if(b.vcd_active){avr_vcd_stop(&b.vcd);avr_vcd_close(&b.vcd);}
    printf("%s program=%s ff=%u phase=%u loops=%u bytes=%" PRIu64 "/%zu "
           "reads8=%" PRIu64 " reads16=%" PRIu64 " spi=%" PRIu64
           " CMD18=%" PRIu64 " CMD12=%" PRIu64 " badcmd=%u "
           "max_release=%" PRIu64 " AVR cycles cpu_cycle=%" PRIu64 "\n",
           ok?"PASS":"FAIL",b.program,b.ff,b.phase,b.nloops,b.verified,
           b.expected_len*b.nloops,b.byte_reads,b.word_reads,b.sd.spi_count,
           b.sd.cmd18_count,b.sd.cmd12_count,b.sd.bad_command,b.max_release,b.avr->cycle);
    sd_card_close(&b.sd);free(b.expected);
    return ok?0:1;
}
