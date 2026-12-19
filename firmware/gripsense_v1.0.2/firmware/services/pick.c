/** @file pick.c
 * @brief Deterministic pick transitions using caller-supplied completion and time.
 */
#include "pick.h"
#include <stddef.h>

/* Reset state-local timing on every transition. */
static void transition(pick_t *p, pick_state_t state, uint64_t now_us)
{
    p->state=state; p->entered=false; p->entered_us=now_us;
}
bool pick_start(pick_t *p, char carriage, bool dryrun, uint64_t now_us)
{
    if (p==NULL || p->state!=PICK_IDLE || (carriage!='L' && carriage!='R')) { return false; }
    *p=(pick_t){.carriage=carriage,.dryrun=dryrun};
    transition(p,PICK_LOWER,now_us); return true;
}
void pick_stop(pick_t *p)
{
    if (p==NULL) { return; }
    p->failed=true; p->state=PICK_STOPPED; p->entered=false;
}
void pick_fail(pick_t *p)
{
    if (p==NULL) { return; }
    p->failed=true;
    if (p->carry) { pick_stop(p); }
    else { transition(p,PICK_OPEN,p->entered_us); }
}
const char *pick_tick(pick_t *p, bool complete, bool valid, bool blocked, uint64_t now_us)
{
    if (p==NULL || p->state==PICK_IDLE || p->state==PICK_STOPPED) { return NULL; }
    if (!p->dryrun && p->carry && p->state!=PICK_RELEASE)
    {
        if (!valid) { pick_fail(p); return "GRIP_MISS"; }
        if (blocked) { p->clear_timing=false; }
        else if (!p->clear_timing) { p->clear_timing=true; p->clear_us=now_us; }
        else if (now_us-p->clear_us>=UINT64_C(300000)) { pick_fail(p); return "GRIP_MISS"; }
    }
    if (!complete) { return NULL; }
    switch (p->state)
    {
        case PICK_LOWER: p->hold=true; transition(p,PICK_CLOSE,now_us); break;
        case PICK_CLOSE:
            if (!p->dryrun && (!valid || !blocked)) { pick_fail(p); return "GRIP_MISS"; }
            transition(p,PICK_CHECK,now_us); break;
        case PICK_CHECK:
            if (now_us-p->entered_us>=UINT64_C(300000))
            { p->carry=true; transition(p,PICK_LIFT,now_us); return "GRIP_OK"; }
            break;
        case PICK_LIFT: transition(p,PICK_TURN,now_us); break;
        case PICK_TURN: transition(p,PICK_LOWER_PLACE,now_us); break;
        case PICK_LOWER_PLACE: transition(p,PICK_RELEASE,now_us); break;
        case PICK_RELEASE: p->carry=false; p->hold=false; transition(p,PICK_RAISE,now_us); break;
        case PICK_OPEN: p->hold=false; transition(p,PICK_RAISE,now_us); break;
        case PICK_RAISE: transition(p,PICK_RETURN,now_us); break;
        case PICK_RETURN: transition(p,PICK_IDLE,now_us); return p->failed ? NULL : "PLACED";
        default: pick_stop(p); break;
    }
    return NULL;
}
const char *pick_state_name(const pick_t *p)
{
    static const char *const names[]={"IDLE","LOWER","CLOSE","CHECK","LIFT","TURN","LOWER_PLACE","RELEASE","RAISE","RETURN","OPEN","STOPPED"};
    if (p==NULL || (unsigned)p->state>=sizeof(names)/sizeof(names[0])) { return "STOPPED"; }
    return names[p->state];
}
