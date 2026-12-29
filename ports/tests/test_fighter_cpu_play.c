/* A CPU point fighter can pick its first move before it has an opponent. */
#include <stdio.h>
#include "fighter_cpu_play.h"

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "%d: %s\n", __LINE__, #e); return 1; } } while (0)

SYSTEM_WORK SystemWork;
SYSTEM_WORK *Sys = &SystemWork;
PLAYER_WORK pl_work[6];
VS_SYS_WORK vs_sys_work;
CPU_LEVEL_WORK cpu_level_work;

int main(void) {
    const FighterCpu cpu = {.close = 120, .reach = 225, .grab = 155, .finisher_cost = 3};
    PLAYER_WORK *p = &pl_work[1], *e = &pl_work[0];
    int none[32], airborne = 0, attacking = 0;
    p->pl_no = 1;
    p->vital_new = 144;
    p->gauge_level = &vs_sys_work.gauge_level[1];
    vs_sys_work.gauge_level[1] = 1;
    Sys->cpu_level_max = 1;

    p->target_w = NULL;
    for (unsigned roll = 0; roll < 32; ++roll) none[roll] = fighter_decision(p, &cpu, roll);

    /* The same choices as against an opponent who is standing still. */
    p->target_w = e;
    e->pl_stance = STANCE_STAND;
    for (unsigned roll = 0; roll < 32; ++roll) CHECK(fighter_decision(p, &cpu, roll) == none[roll]);

    /* An opponent who is there is still read. */
    e->pl_stance = STANCE_AIR;
    for (unsigned roll = 0; roll < 32; ++roll) airborne |= fighter_decision(p, &cpu, roll) != none[roll];
    CHECK(airborne);
    e->pl_stance = STANCE_STAND;
    e->cg_atck_flag = CG_ATCK_ON;
    for (unsigned roll = 0; roll < 32; ++roll) attacking |= fighter_decision(p, &cpu, roll) != none[roll];
    CHECK(attacking);
    puts("fighter_cpu_play ok");
    return 0;
}
