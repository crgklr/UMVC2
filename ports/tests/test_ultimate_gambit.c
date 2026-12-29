/* Gambit always comes back down off the wall after a Cajun Strike, whatever the move before it left in atck_level. */
#include <stdio.h>
#include <stdlib.h>
#include "s_pl28.c"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #x); exit(1); } } while (0)

SYSTEM_WORK SystemWork;
SYSTEM_WORK *Sys = &SystemWork;
VS_SYS_WORK vs_sys_work;
SCR_WORK scr_work;

Sint8 pl_char_move(PLAYER_WORK *p) { return p->routine_2 == 3 ? -1 : 0; }
void pl_char_set(PLAYER_WORK *p, Uint8 group, Uint8 no) { (void)p; (void)group; (void)no; }
void scr_excep_x_clr(void) {}
void pl_land_ef_set(PLAYER_WORK *p) { (void)p; }
void pl_se_req(PLAYER_WORK *p, Uint8 sound) { (void)p; (void)sound; }
Uint8 pl_land_ck(PLAYER_WORK *p) { return p->pos.y <= p->ground_y; }

/* Off the left or right wall until he lands: which way he went, and how long it took. */
static int off_wall(int right, int level, float *x)
{
    static PLAYER_WORK p;
    memset(&p, 0, sizeof p);
    p.pl_dir = p.disp_dir = right;
    p.atck_level = level;
    p.routine_2 = 3;
    p.pos.y = 175.0f;
    strike_wall(&p);
    CHECK(p.routine_2 == 4 && p.disp_dir == !right);
    for (int step = 1; step <= 120; ++step) {
        strike_fall(&p);
        if (p.routine_2 == 5) { *x = p.pos.x; return step; }
    }
    return 0;
}

int main(void)
{
    for (int rule = RULE_ORIGINAL; rule <= RULE_ULTIMATE; ++rule) {
        session_begin(HOME_VERSUS, rule);
        CHECK(ultimate_active() == (rule == RULE_ULTIMATE));
        for (int right = 0; right < 2; ++right) {
            float light, heavy, second;
            int a = off_wall(right, 0, &light), b = off_wall(right, 1, &heavy);
            CHECK(a && b && a != b);
            CHECK(right ? light < 0 && heavy < 0 : light > 0 && heavy > 0);
            if (rule != RULE_ULTIMATE) continue;
            /* The snapback with the second assist button leaves 2. */
            CHECK(off_wall(right, 2, &second) == b && second == heavy);
        }
    }
    puts("Gambit comes back off both walls");
    return 0;
}
