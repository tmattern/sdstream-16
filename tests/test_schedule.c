#include "../src/schedule.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    uint8_t seen[343]={0};uint32_t rng=0x5F3759DFu;
    for(int triple=0;triple<343;triple++) {
        int a[3];
        for(int k=0;k<3;k++) {
            instr_t i=sd_schedule_next("triplets",3u*triple+k,&rng);
            int j=0;while(j<7&&i.name!=sd_loads[j].name)j++;
            assert(j<7);a[k]=j;
            assert(i.width==(j<2?1u:2u));
            assert(i.cycles==(j<2?4u:j<5?5u:6u));
        }
        int id=a[0]*49+a[1]*7+a[2];assert(!seen[id]);seen[id]=1;
    }
    for(int i=0;i<343;i++)assert(seen[i]);
    for(int i=0;i<10000;i++) {
        instr_t x=sd_schedule_next("mixed",i,&rng);
        assert(x.width>=1&&x.width<=2&&x.cycles>=4&&x.cycles<=6);
    }
    puts("Ordonnanceur : 343 triplets distincts + 10000 lectures mixtes OK");return 0;
}
