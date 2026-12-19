#ifndef SDSTREAM_SCHEDULE_H
#define SDSTREAM_SCHEDULE_H
#include <stdint.h>
#include <string.h>

typedef struct {char name; unsigned width, cycles;} instr_t;
static const instr_t sd_loads[7] = {
    {'A',1,4},{'B',1,4},{'D',2,5},{'X',2,5},{'U',2,5},{'Y',2,6},{'S',2,6}
};
static inline instr_t sd_schedule_next(const char *program,uint32_t opindex,uint32_t *rng)
{
    if(strcmp(program,"byte")==0) return sd_loads[opindex%2u];
    if(strcmp(program,"word")==0) return sd_loads[2u+(opindex%5u)];
    if(strcmp(program,"triplets")==0) {
        uint32_t triple=(opindex/3u)%343u, pos=opindex%3u;
        uint32_t which=pos==0 ? triple/49u : pos==1 ? (triple/7u)%7u : triple%7u;
        return sd_loads[which];
    }
    if(strcmp(program,"mixed")==0) {
        *rng ^= (*rng)<<13;*rng ^= (*rng)>>17;*rng ^= (*rng)<<5;
        return sd_loads[(*rng)%7u];
    }
    return sd_loads[opindex%7u];
}
#endif
