#define __assert libc_assert
#include <assert.h>
#undef __assert
#include "../src/melee/it/kinds/itlinkarrow.c"
/* Issue #195: the held arrow destroying itself must not leave its owner
 * pointing at it, or the next bow use reuses the freed arrow. */
static Fighter fighter;
static HSD_GObj owner, arrow, other;
static Item item;
static HSD_JObj jobj;
static int owner_left_bow = 1;
bool ftLk_SpecialN_IsActiveAnd2071b6(Fighter_GObj* gobj) {
    assert(gobj == &owner);
    return owner_left_bow;
}
void ftLk_SpecialN_UnsetArrow(Fighter_GObj* gobj) {
    assert(gobj == &owner);
    fighter.u.lk.arrow_gobj = NULL;
}
bool ftKb_SpecialNLk800FB470(Fighter_GObj* gobj) {
    assert(gobj == &owner);
    return owner_left_bow;
}
void ftKb_SpecialNLk800FB418(Fighter_GObj* gobj) {
    assert(gobj == &owner);
    fighter.u.kb.x74 = NULL;
}
void HSD_JObjSetMtxDirtySub(HSD_JObj* j) {
    (void)j;
}
static bool run(enum ItemKind kind) {
    item.kind = kind;
    item.owner = &owner;
    item.xDD4_itemVar.linkarrow.xE0 = &owner;
    return itLinkarrow_UnkMotion0_Anim(&arrow);
}
int main(void) {
    owner.user_data = &fighter;
    arrow.user_data = &item;
    arrow.hsd_obj = &jobj;
    /* Link stopped drawing: the arrow goes, and so does his pointer to it. */
    fighter.u.lk.arrow_gobj = &arrow;
    assert(run(It_Kind_Link_Arrow));
    assert(fighter.u.lk.arrow_gobj == NULL);
    assert(item.xDD4_itemVar.linkarrow.xE0 == NULL);
    /* A pointer to a different arrow is left alone. */
    fighter.u.lk.arrow_gobj = &other;
    assert(run(It_Kind_CLink_Arrow));
    assert(fighter.u.lk.arrow_gobj == &other);
    /* Kirby's Link copy keeps his arrow at u.kb.x74. */
    fighter.u.kb.x74 = &arrow;
    assert(run(It_Kind_Kirby_LinkArrow));
    assert(fighter.u.kb.x74 == NULL);
    /* Still drawing: nothing changes. */
    owner_left_bow = 0;
    fighter.u.lk.arrow_gobj = &arrow;
    assert(!run(It_Kind_Link_Arrow));
    assert(fighter.u.lk.arrow_gobj == &arrow);
    assert(item.xDD4_itemVar.linkarrow.xE0 == &owner);
    return 0;
}
