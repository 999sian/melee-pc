#ifndef MELEE_GR_TYPES_H
#define MELEE_GR_TYPES_H
#include <Runtime/platform.h>

#include <melee/cm/forward.h>
#include <melee/gr/forward.h>
#include <melee/it/forward.h>
#include <melee/lb/forward.h>
#include <melee/mp/forward.h>
#include <melee/sc/forward.h>
#include <sysdolphin/baselib/forward.h>

#include <dat_macros.h>

#include <dolphin/gx.h>
#include <dolphin/gx/GXStruct.h>
#include <dolphin/mtx.h>
#include <melee/lb/types.h>
#include <sysdolphin/baselib/object.h>
#include <sysdolphin/baselib/spline.h>

/// Callback signatures selected by AObj_Arg_Type.
union grAnimeCallback {
    void* ptr;
    void (*a)(HSD_AObj*);
    void (*af)(HSD_AObj*, f32);
    void (*av)(HSD_AObj*, void*);
    void (*au)(HSD_AObj*, u32);
    void (*ao)(HSD_AObj*, void*);
    void (*aot)(HSD_AObj*, void*, HSD_Type);
    void (*aof)(HSD_AObj*, void*, f32);
    void (*aov)(HSD_AObj*, void*, void*);
    void (*aou)(HSD_AObj*, void*, u32);
    void (*aotf)(HSD_AObj*, void*, HSD_Type, f32);
    void (*aotv)(HSD_AObj*, void*, HSD_Type, void*);
    void (*aotu)(HSD_AObj*, void*, HSD_Type, u32);
};

typedef struct StageBlastZone {
    f32 left;   // 0x74
    f32 right;  // 0x78
    f32 top;    // 0x7C
    f32 bottom; // 0x80
} StageBlastZone;

/// @remarks This struct is based in part on the datasheet however the info
///          there is likely incorrect as this doesn't quite match @c
///          grGroundParam.
typedef struct StageCameraInfo {
    StageBlastZone cam_bounds; // 0x00
    f32 cam_x_offset;          // 0x10
    f32 cam_y_offset;          // 0x14
    f32 cam_vertical_tilt;     // 0x18
    f32 cam_pan_degrees;       // 0x1C
    f32 x20;                   // 0x20
    f32 x24;                   // 0x24
    f32 cam_track_ratio;       // 0x28
    f32 cam_fixed_zoom;        // 0x2C
    f32 cam_track_smooth;      // 0x30
    f32 cam_zoom_rate;         // 0x34
    f32 cam_max_depth;         // 0x38
    f32 x3C;                   // 0x3C
    f32 pausecam_zpos_min;     // 0x40
    f32 pausecam_zpos_init;    // 0x44
    f32 pausecam_zpos_max;     // 0x48
    f32 cam_angle_up;          // 0x4C
    f32 cam_angle_down;        // 0x50
    f32 cam_angle_left;        // 0x54
    f32 cam_angle_right;       // 0x58
    Vec3 fixed_cam_pos;        // 0x5C - 0x64
    f32 fixed_cam_fov;         // 0x68
    f32 fixed_cam_vert_angle;  // 0x6C
    f32 fixed_cam_horz_angle;  // 0x70
} StageCameraInfo;

/// An item script, as #StageInfo::ald_yaku_all lists them.
typedef struct DISC_STRUCT GroundItemScript {
    DISC_PTR(union CmdUnion) script DAT_SCRIPT(itCommandLength(_command));
} GroundItemScript;
DISC_ASSERT_SIZE(GroundItemScript, 4);

struct StageInfo {
    StageCameraInfo cam_info;  // 0x00 - 0x70
    StageBlastZone blast_zone; // 0x74 - 0x80

    u32 flags; // 0x84

    GrKind grkind; // 0x88

    struct StageInfo_unk8C {
        u8 b0 : 1;
        u8 b1 : 1;
        u8 b2 : 1;
        u8 b3 : 1;
        u8 b4 : 1;
        u8 b5 : 1;
        u8 b6 : 1;
        u8 b7 : 1;
    } unk8C;
    bool (*x90)(Vec3*, int);
    bool (*x94)(Vec3*, int);
    s32 x98;
    u32 x9C;
    /* Not one word plus filler: Ground_801C28CC fills xA0[0..34] from the
     * stage params and Ground_801C2AD8 hands the base to itspawn.c, which
     * indexes it the same way. GameCube: 0xA0 + 35 * 4 == 0x12C, exactly the
     * end of the old xA4_pad. No pointer lives in the run, so the offsets are
     * identical on x86-64 - this only makes the shape checkable. */
    s32 xA0[35];
    HSD_GObj* x12C;
    Vec3 x130, x13C, x148, x154, x160, x16C;
    lbColl_80008D30_arg1* (*on_touch_line)(int);
    bool (*on_check_shadow_render)(Vec3* fighter_pos, int, HSD_JObj*);
    Ground_GObj* map_gobjs[64];
    HSD_JObj* x280[261];
    void* x694[4];
    void* x6A4;
    /* +6A8 */ DiscU32* itemdata; /* GroundItemData*[] (disc), NULL-terminated */
    /* +6AC */ MapCollData* coll_data;
    /* +6B0 */ GroundParam* param;
    /* +6B4 */ DiscU32* ald_yaku_all; /* item script ptr[] (disc) */
    /* +6B8 */ void* map_ptcl;
    /* +6BC */ void* map_texg;
    /* +6C0 */ void* yakumono_param;
    /* +6C4 */ DiscU32* map_plit; /* LightList*[] (disc) */
    /* +6C8 */ void* x6C8;
    /* +6CC */ DynamicModelDesc* quake_model_set;
    s16 x6D0;
    s16 x6D2;
    s16 x6D4;
    s16 x6D6;
    s32 x6D8;
    s16 x6DC;
    s16 x6DE;
    f32 x6E0;
    int x6E4[2];
    u8 x6EC_pad[0x708 - 0x6EC];
    s16 x708;
    f32 x70C;
    f32 x710;
    s32 x714;
    f32 x718;
    f32 x71C;
    s32 x720;
    f32 x724;
    f32 x728;
    HSD_GObj* x72C;
    Vec3 x730;
    f32 x73C;
    s32 x740;
    u8 x744_pad[0x748 - 0x744];
};
ASSERT_SIZE(struct StageInfo, 0x748);

typedef struct StageCallbacks {
    /*  +0 */ HSD_GObjEvent on_init;
    /*  +4 */ HSD_GObjPredicate callback1;
    /*  +8 */ HSD_GObjEvent gobj_proc;
    /*  +C */ void (*callback3)(Ground_GObj*);
    /* Stage tables initialize `flags` numerically (e.g. 0xC0000000), so
     * flags_b0 must be bit 31: keep GameCube (MSB-first) packing. */
    /* +10 */ union DISC_STRUCT {
        /* +10 */ u32 flags;
        struct DISC_STRUCT {
            /* +10:0 */ u8 flags_b0 : 1;
            /* +10:1 */ u8 flags_b1 : 1;
            /* +10:2 */ u8 flags_b2 : 1;
            /* +10:3 */ u8 flags_b3 : 1;
            /* +10:4 */ u8 flags_b4 : 1;
            /* +10:5 */ u8 flags_b5 : 1;
            /* +10:6 */ u8 flags_b6 : 1;
            /* +10:7 */ u8 flags_b7 : 1;
        } x0;
    } x10;
} StageCallbacks;

/* Both a compiled-in table (StageData::joints) and disc data
 * (UnkStageDat_x8_t::unk20); big-endian either way. */
struct DISC_STRUCT GrJoint { ///< @todo rename fields
    s16 x;
    s16 y;
    s16 z;
};
DISC_ASSERT_SIZE(struct GrJoint, 6);

struct DISC_STRUCT GroundItemData {
    s32 unk0;
    DISC_PTR(Article) unk4;
};
DISC_ASSERT_SIZE(struct GroundItemData, 8);

struct StageData {
    GrKind grkind;
    StageCallbacks* callbacks;
    char* data1; // filename?
    Event on_init;
    void (*on_demo_init)(s32);
    Event on_load;
    Event on_start;
    Predicate callback4;
    GrTouchLineCallback on_touch_line;
    GrCheckShadowRenderCallback on_check_shadow_render;
    u32 flags2;
    GrJoint* joints;
    size_t joint_count;
};

typedef struct StageIdPair {
    GrKind grkind;
    StKind stkind;
} StageIdPair;

struct GroundVars_unk {
    int xC4;
    int xC8;
    int xCC;
    int xD0;
    HSD_GObj* text_gobj;
    int xD8;
    int xDC;
    int xE0;
};

struct GroundVars_izumi {
    HSD_TObj* xC4;
    HSD_GObj* xC8;
    HSD_GObj* xCC;
    HSD_JObj* xD0;
    HSD_JObj* xD4;
    int xD8;
    float xDC;
};

struct GroundVars_izumi2 {
    HSD_JObj* xC4;
    HSD_JObj* xC8;
    int xCC;
    int xD0;
    int xD4;
    int xD8;
    float xDC;
};

struct GroundVars_izumi3 {
    s16 xC4;
    s16 xC6;
    s16 xC8;
    s16 xCA;
    HSD_JObj* xCC;
    float xD0;
    float xD4;
    float xD8;
    float xDC;
};

struct GroundVars_flatzone {
    u8 xC4;
    u8 xC5;
    u8 xC6;
    u8 xC7;
    s16 xC8;
    s16 xCA;
    s16 xCC;
    s16 xCE;
    s32 xD0;
    s32 xD4;
};

struct GroundVars_flatzone3 {
    u8 xC4;
    u8 xC5;
    u8 xC6;
    u8 xC7;
    u8 xC8;
    u8 xC9;
    u8 xCA;
};

struct grDynamicAttr_UnkStruct {
    grDynamicAttr_UnkStruct* next;
    s32 unk4;
    Vec3 unk8;
    s32 unk14;
    f32 unk18;
    s32 unk1C;
    u8 x0_fill[0x24 - 0x20];
};

struct GroundVars_flatzone2 {
    s32 xC4;
    f32 xC8;
    grDynamicAttr_UnkStruct* xCC;
    int xD0;
    int timer;
};

/// @todo Should be merged with #grOldKongo_GroundVars
struct grKongo_GroundVars {
    /* gp+C4 */ f32 xC4;
    /* gp+C8 */ f32 xC8;
    /* gp+CC */ f32 xCC;
    /* gp+D0 */ union grKongo_GroundVars_u {
        struct grKongo_GroundVars_u_taru {
            void* keep;
        } taru;
    } u;
    /* gp+D4 */ f32 xD4;
    /* gp+D8 */ f32 xD8;
    /* gp+DC */ HSD_JObj* xDC;
    /* gp+E0 */ HSD_JObj* xE0;
    /* gp+E4 */ s16 xE4;
    /* gp+E6 */ s16 xE6;
    /* gp+E8 */ f32 xE8;
};

struct grKongo_GroundVars2 {
    HSD_Spline* xC4;
    f32 xC8;
    union {
        struct {
            s16 xCC;
            s16 xCE;
        };
        /// Spline arc position of the barrel rider (grKongo_801D651C); it is
        /// gp+CC either way, but #xC4 is pointer-wide so it is not
        /// #grKongo_GroundVars::xCC on PC.
        f32 xCC_pos;
    };
    f32 xD0;
    f32 xD4;
    f32 xD8;
    f32 xDC;
    f32 xE0;
    f32 xE4;
    f32 xE8;
};

/// @todo Investigate if these extra structs could be
/// shared among stages/other things as more are decompiled.
struct grKongo_GroundVars3 {
    /* gp+C4 */ s16 xC4;
    /* gp+C6 */ s16 xC6;
    /* gp+C8 */ s16 xC8;
    /* gp+CA */ s16 xCA;
    HSD_JObj* xCC;
    HSD_JObj* xD0;
    f32 xD4;
    f32 xD8;
    f32 xDC;
    f32 xE0;
    f32 xE4;
    f32 xE8;
};

struct grKraid_GroundVars {
    /*  + gp+C4 */ s8 x0;
    /*  + gp+C5 */ s8 x1;
    /*  + gp+C8 */ f32 x4;
    /*  + gp+CC */ f32 x8;
    /*  + gp+D0 */ f32 xC;
    /*  + gp+D4 */ s32 x10;
};

struct grKraid_GroundVars2 {
    /*  + gp+C4 */ s8 x0;
    /*  + gp+C5 */ s8 x1;
    /*  + gp+C6 */ s8 x2;
    /*  + gp+C7 */ s8 x3;
    /*  + gp+C8 */ s8 x4;
    /*  + gp+C9 */ s8 x5;
    /*  + gp+CC */ f32 x8;
    /*  + gp+D0 */ s32 xC;
    /*  + gp+D4 */ HSD_JObj* x10;
    /*  + gp+D8 */ HSD_JObj* x14;
};

typedef struct DISC_STRUCT grZakoGenerator_SpawnDesc {
    /* +0 */ u16 kind;
    /* +2 */ u8 x2;
    /* +3 */ u8 respawn;
} grZakoGenerator_SpawnDesc;
DISC_ASSERT_SIZE(grZakoGenerator_SpawnDesc, 4);

typedef struct grZakoGenerator_Spawn {
    /* +0 */ Vec3 pos0;
    /* +C */ Vec3 pos1;
} grZakoGenerator_Spawn;

typedef HSD_Generator* (*grZakoGenerator_SpawnFunc)(Vec3*, s32);

typedef struct grZakoGenerator_Config {
    /* +0 */ grZakoGenerator_Spawn* spawn_descs;
    /* +4 */ grZakoGenerator_Spawn* spawns;
    /* +8 */ int count;
    /* +C */ grZakoGenerator_SpawnFunc callback;
    /* +10 */ f32 x10;
    /* +14 */ HSD_Generator* gen;
    /* +18 */ int x18;
} grZakoGenerator_Config;

typedef struct grZakoGenerator_Entry {
    /* +0 */ s16 x0;
    /* +2 */ s16 x2;
    /* +4 */ Item_GObj* x4;
    /* +8 */ s32 x8;
} grZakoGenerator_Entry;

typedef struct grZakoGenerator_Data {
    /* +0 */ grZakoGenerator_Entry entries[81];
} grZakoGenerator_Data;

struct grCorneria_GroundVars {
    union DISC_STRUCT { // `value = 1` sets bit7, not b0
        struct DISC_STRUCT {
            u8 b0 : 1;
            u8 b1 : 1;
            u8 b2 : 1;
        } flags;
        u8 value;
    } xC4;
    u8 xC5;
    union DISC_STRUCT {
        struct DISC_STRUCT {
            u8 b0 : 1;
        } flags;
        u8 value;
    } xC6;
    u8 xC7;
    grZakoGenerator_Config* xC8;
    grZakoGenerator_Config* xCC;
    f32 xD0;
    f32 base_x;
    f32 base_y;
    f32 offset_x;
    union DISC_STRUCT { // b0 is the float's sign bit on GameCube
        f32 val;
        struct DISC_STRUCT {
            u8 b0 : 1;
        } flags;
    } offset_y;
    Vec3 xE4;
    f32 xF0;
    f32 xF4;
    f32 xF8;
    f32 xFC;
    s32 x100;
    s32 x104;
    u32 x108;
    s32 x10C;
    s32 x110;
    f32 x114;
    s8 x118;
    u8 x119;
    u8 x11A;
    u8 x11B;
    u32 x11C;
    Item_GObj* left_cannon;
    Item_GObj* right_cannon;
    HSD_GObj* x128;
    HSD_JObj* x12C;
};

/// Ground vars shared by Corneria and Venom's Arwing stage articles.
struct grStarFox_GroundVars {
    /* `word` is written natively by the arwing init (u.starfox.xC4.word);
     * flags.b0 is bit 31 of it on GameCube. */
    /* +0 gp+C4 */ union DISC_STRUCT {
        struct DISC_STRUCT {
            u8 b0 : 1;
        } flags;
        u8 value;
        u32 word;
    } xC4;
    /* +4 gp+C8 */ s32 arwing_slot;
    /* +8 gp+CC */ s32 xCC;
    /* +C gp+D0 */ s32 xD0;
    /* +10 gp+D4 */ s32 xD4;
    /* +14 gp+D8 */ s32 xD8;
    /* +18 gp+DC */ HSD_GObj* linked_gobj;
    /* +1C gp+E0 */ HSD_GObj* article_gobjs[4];
    /* +2C gp+F0 */ s32 xF0;
    /* +30 gp+F4 */ s32 xF4;
    /* +34 gp+F8 */ s32 xF8;
    /* +38 gp+FC */ s32 xFC;
    /* +3C gp+100 */ s32 x100;
};

/// Arwing slot ground vars (callbacks 2 and 10).
/// Overlaps grCorneria_GroundVars in the u union but interprets
/// fields differently: pointers/integers instead of floats.
struct grCorneria_GroundVars2 {
    /* 0x00 gp+C4 */ union DISC_STRUCT {
        struct DISC_STRUCT {
            u8 b0 : 1;
        } flags;
        u8 value;
    } xC4;
    /* 0x01 gp+C5 */ u8 xC5;
    /* 0x02 gp+C6 */ u8 xC6;
    /* 0x03 gp+C7 */ u8 xC7;
    /* 0x04 gp+C8 */ s32 xC8;
    /* 0x08 gp+CC */ s32 xCC;
    /* 0x0C gp+D0 */ s32 xD0;
    /* 0x10 gp+D4 */ s32 xD4;
    /* 0x14 gp+D8 */ s32 xD8;
    /* 0x18 gp+DC */ HSD_GObj* xDC;
    /* 0x1C gp+E0 */ HSD_GObj* xE0;
    /* 0x20 gp+E4 */ HSD_GObj* xE4;
    /* 0x24 gp+E8 */ HSD_GObj* xE8;
    /* 0x28 gp+EC */ HSD_GObj* xEC;
    /* 0x2C gp+F0 */ s32 xF0;
    /* 0x30 gp+F4 */ s32 xF4;
    /* 0x34 gp+F8 */ s32 xF8;
    /* 0x38 gp+FC */ s32 xFC;
    /* 0x3C gp+100 */ s32 x100;
};

struct grKinokoRoute_GroundVars_Entry {
    /* +0 */ Vec3 pos;
    /* +C */ HSD_JObj* jobj;
};

struct grKinokoRoute_GroundVars {
    /* +0 */ struct grKinokoRoute_GroundVars_Entry entries[4];
};

struct grKinokoRoute_GroundVars2 {
    /* +00 gp+C4 */ u8 flags_0 : 1;
    /* +01 */ u8 pad_01[1];
    /* +02 gp+C6 */ s16 phase;
    /* +04 gp+C8 */ s16 spawn_idx;
    /* +06 gp+CA */ s16 zone_idx;
    /* +08 gp+CC */ s16 cam_timer;
    /* +0A */ u8 pad_0A[2];
    /* +0C gp+D0 */ Vec3 reb0_pos;
};

struct grSmashTaunt_GroundVars {
    /* +0 */ s16 state;
    /* +2 */ s16 timer;
    /* +4 */ s16 line;
    /* +6 */ s16 sis_data_idx;
    /* +8 */ s32 sound_id;
    /* +C */ HSD_JObj* jobj0;
    /* +10 */ HSD_JObj* jobj1;
    /* +14 */ HSD_JObj* jobj2;
    /* +18 */ s16 joint_idx0;
    /* +1A */ s16 joint_idx1;
    /* +1C */ s16 joint_idx2;
    /* +20 */ HSD_Text* text;
    /* +24 */ f32 xE8;
    /* +28 */ f32 xEC;
};

struct grVenom_Platform_GroundVars {
    /* +00 gp+C4 */ Ground_GObj* target_gobj;
    /* +04 gp+C8 */ s32 smash_taunt_timer;
    /* +08 gp+CC */ HSD_JObj* upper_jobj;
    /* +0C gp+D0 */ HSD_JObj* lower_jobj;
};

struct grVenom_GroundVars {
    /* +00 gp+C4 */ union grVenom_GroundVars_x0 {
        u32 xC4; ///< @todo Not a #u32, either

        /// #grSmashTaunt_GroundVars or #HSD_GObj
        struct grVenom_GroundVars_x0_xC4_flags {
            u8 b0 : 1;
        } xC4_flags;
    } x0;
    /* +04 gp+C8 */ u32 xC8;
    /* +08 gp+CC */ u32 xCC;
    /* +0C gp+D0 */ u32 xD0;
    /* +10 gp+D4 */ s32 xD4;
    /* +14 gp+D8 */ s32 xD8;
    /* +18 gp+DC */ union grVenom_GroundVars_x18 {
        f32 xDC;
        Ground_GObj* linked_gobj;
    } x18;
    /* +1C gp+E0 */ union grVenom_GroundVars_x1C {
        f32 xE0;
        s32 xE0_int;
    } x1C;
    /* +20 gp+E4 */ union grVenom_GroundVars_x20 {
        f32 xE4;
        s32 xE4_int;
    } x20;
    /* +24 gp+E8 */ union grVenom_GroundVars_x24 {
        f32 xE8;
        s32 xE8_int;
    } x24;
    /* +28 gp+EC */ union grVenom_GroundVars_x28 {
        f32 xEC;
        s32 xEC_int;
    } x28;
    /* +2C gp+F0 */ s32 xF0;
    /* +30 gp+F4 */ s32 xF4;
    /* +34 gp+F8 */ s32 xF8;
    /* +38 gp+FC */ s32 xFC;
    /* +3C gp+100 */ s32 x100;
};

struct grVenom_GroundVars2 {
    /* +00 gp+C4 */ HSD_JObj* xC4;
    /* +04 gp+C8 */ HSD_JObj* xC8;
    /* +08 gp+CC */ HSD_JObj* xCC;
    /* +0C gp+D0 */ HSD_JObj* xD0;
    /* +10 gp+D4 */ HSD_JObj* xD4;
    /* +14 gp+D8 */ HSD_JObj* xD8;
    /* +18 gp+DC */ HSD_JObj* xDC;
    /* `state` straddles bytes 0/1 and byte 0 is also read as a u8 mask. */
    /* +1C gp+E0 */ union DISC_STRUCT {
        struct DISC_STRUCT {
            u16 padding : 7;
            u16 state : 2;
            u16 padding2 : 7;
        } xE0_state_pad;
        struct DISC_STRUCT {
            u8 b0 : 1;
            u8 b1 : 1;
            u8 b2 : 1;
            u8 b3 : 1;
            u8 b4 : 1;
            u8 b5 : 1;
            u8 b6 : 1;
            u8 b7 : 1;
        } x0;
    } xE0_state;
    /* Was read/written as #grVenom_GroundVars::xE4 (gp+E4, same slot on
     * GameCube), which on PC lands inside this view's xD4 pointer. */
    /* +20 gp+E4 */ f32 previous_frame;
};

struct grArwing_GroundVars {
    u32 xC4;
    u32 xC8;
    u32 xCC;
    u32 xD0;
    s32 xD4;
    s32 xD8;
    f32 xDC;
    Vec3 xE0;
    f32 xEC;
};

struct grGreatBay_GroundVars {
    u8 xC4;
    struct grGreatBay_GroundVars_xC5 {
        u8 b0123456 : 7;
        u8 b7 : 1;
    } xC5;
    s16 xC6;
    HSD_Generator* xC8;
    f32 xCC;
    s32 xD0;
    s32 xD4;
    u32 xD8;
    f32 xDC;
    f32 xE0;
};

struct grGreatBay_GroundVars2 {
    HSD_GObj* gobjs[4];
    s16 x10;
    struct grGreatBay_GroundVars2_x12 {
        u8 b0 : 1;
        u8 b1 : 1;
        u8 b2 : 1;
        u8 b3 : 1;
        u8 b4567 : 4;
    } x12;
    s32 x14;
    u32 x18;
    f32 x1C;
    HSD_JObj* jobj;
};

struct grGreatBay_GroundVars3 {
    Vec3 translation;
    f32 xD0;
    f32 xD4;
    f32 xD8;
    f32 xDC;
    f32 xE0;
    HSD_JObj* jobj;
    f32 xE8;
    f32 xEC;
    s32 xF0;
};

/* The tingle Ground (grGb_StageCallbacks[10]) runs on this view, but its
 * joint-collision callback grGreatBay_801F5914 -- registered by
 * grGreatBay_801F5460 with that same gp -- writes gp+D4, gp+D8 and gp+E0
 * through grGreatBay_GroundVars. That view holds an HSD_Generator* at gp+C8,
 * so on the host everything from gp+C8 on sits four bytes later than a
 * packed spelling puts it: the ledge-grab flag landed on xDC, the hit
 * counter incremented xE0's float bits and the impact accumulator was added
 * into xE4.y, the tingle's world Y, which the proc tests against -50.0f to
 * destroy and respawn the item. Inherit that alignment by spelling gp+C8 as
 * the pointer slot that causes it: 4 bytes on GameCube, 8 here. */
struct grGreatBay_GroundVars4 {
    /* +00 gp+C4 */ s32 xC4;
    union {
        /* Alignment only: grGreatBay_GroundVars::xC8. */
        HSD_Generator* pad_gen;
        struct {
            /* +08 gp+C8 */ s32 xC8;
        };
    };
    /* +10 gp+CC */ s32 xCC;
    /* +14 gp+D0 */ s32 xD0;
    /* +18 gp+D4 */ s32 xD4;
    /* +1C gp+D8 */ s32 xD8;
    /* +20 gp+DC */ s32 xDC;
    /* +24 gp+E0 */ f32 xE0;
    /* +28 gp+E4 */ Vec3 xE4;
    /* +38 gp+F0 */ Item_GObj* xF0;
};

/* One GameCube offset, one host offset, for the three fields
 * grGreatBay_801F5914 writes through grGreatBay_GroundVars and
 * grGreatBay_801F5600 reads back through grGreatBay_GroundVars4. */
STATIC_ASSERT(offsetof(struct grGreatBay_GroundVars4, xD4) ==
              offsetof(struct grGreatBay_GroundVars, xD4));
STATIC_ASSERT(offsetof(struct grGreatBay_GroundVars4, xD8) ==
              offsetof(struct grGreatBay_GroundVars, xD8));
STATIC_ASSERT(offsetof(struct grGreatBay_GroundVars4, xE0) ==
              offsetof(struct grGreatBay_GroundVars, xE0));

struct grGarden_GroundVars { // Cranky Kong
    s32 xc4;
    s32 xc8;
};

struct grGarden_GroundVars2 { // Klaptrap
    // HSD_GObj* xc4;
    Item_GObj* xc4;
    s8 xc8;
    s32 xcc;
};

struct grIceMt_GroundVars {
    /*  +0 gp+C4 */ s16 x0;
    /*  +2 gp+C6 */ s16 x2;
    /*  +4 gp+C8 */ s16 x4;
    /*  +6 gp+CA */ s16 x6;
    /*  +8 gp+CC */ s16 x8;
    /*  +A gp+CE */ s16 xA;
    /*  +C gp+D0 */ s16 xC;
    /*  +E gp+D2 */ s16 xE;
    /* +10 gp+D4 */ f32 x10;
    /* +14 gp+D8 */ s16 x14;
    /* +16 gp+DA */ s16 x16;
    /* +18 gp+DC */ s16 x18;
    /* +1A gp+DE */ s16 x1A;
    /* +1C gp+E0 */ s16 x1C;
    /* +1E gp+E2 */ s16 x1E;
    /* +20 gp+E4 */ f32 x20;
    /* +24 gp+E8 */ u32 x24;
    /* +28 gp+EC */ u32 x28;
    /* +2C gp+F0 */ u32 x2C;
    /* +30 gp+F4 */ s16 x30[2];
    /* +34 gp+F8 */ u32 x34[2];
    /* +44 gp+10E */ s16 x100[4];
    /* +44 gp+108 */ s16 x108[8];
};

/// @todo ::Map_GroundVars?
struct grIceMt_GObj1_GroundVars {
    /*  +0:0 gp+C4:0 */ u8 x0_b0 : 1;
    /*  +0:1 gp+C4:1 */ u8 x0_b1 : 1;
    /*  +4   gp+C8   */ HSD_JObj* x4;
    /*  +8   gp+CC   */ HSD_JObj* x8;
    /*  +C   gp+D0   */ HSD_JObj* xC;
    /* +10   gp+D4   */ HSD_JObj* x10;
    /* +14   gp+D8   */ HSD_JObj* x14;
    /* +18   gp+DC   */ HSD_JObj* x18;
    /* +1C   gp+E0   */ HSD_JObj* x1C;
    /* +20   gp+E4   */ HSD_JObj* x20;
    /* +24   gp+E8   */ HSD_JObj* x24;
    /* +28   gp+EC   */ HSD_JObj* x28;
    /* +2C   gp+F0   */ HSD_JObj* x2C;
    /* +30   gp+F4   */ HSD_JObj* x30;
    /* +34   gp+F8   */ HSD_GObj* x34[20];
};

struct grIceMt_BG_GroundVars {
    /*  +0 gp+C4 */ float x0;
};

struct grIceMt_FA364_State {
    /*  +0 */ s16 phase;
    /*  +2 */ s16 delay;
    /*  +4 */ s16 lerp_count;
    /*  +6 */ s16 burst_count;
    /*  +8 */ s16 idx;
    /*  +A */ s16 pad;
    /*  +C */ f32 cur;
};

struct grIceMt_GObj9_GObj10_UnderUpperIdPair {
    /* +0 */ s16 under;
    /* +2 */ s16 upper;
};

struct grIceMt_GObj9_GObj10_x0 {
    /*  +0 gp+C4 */ struct grIceMt_GObj9_GObj10_UnderUpperIdPair ids;
    /*  +4 gp+C8 */ struct grIceMt_FA364_State state;
};

struct grIceMt_GObj9_GroundVars {
    /*  +0 gp+C4 */ struct grIceMt_GObj9_GObj10_x0 x0;
    /* +14 gp+D8 */ s16 x14;
    /* +16 gp+DA */ s16 x16;
    /* +18 gp+DC */ s16 x18[12];
    /* +30 gp+F4 */ s16 x30[10];
    /* 0x01C */ char pad_1C[0xFC];
};

struct grIceMt_GObj10_GroundVars {
    /*  +0   gp+C4 */ struct grIceMt_GObj9_GObj10_x0 x0;
    /* +14:0 gp+D8:0 */ u8 x14_b0 : 1;
    /* +14:1 gp+D8:1 */ u8 x14_b1 : 1;
    /* +14:2 gp+D8:2 */ u8 x14_b2 : 1;
    /* +14:3 gp+D8:3 */ u8 x14_b3 : 1;
    /* +14:4 gp+D8:4 */ u8 x14_b4 : 1;
    /* +16 gp+DA */ s16 x16;
    /* +18 gp+DC */ s16 x18;
    /* +1A gp+DE */ s16 x1A;
    /* +1C gp+E0 */ s16 x1C;
    /* +20 gp+E4 */ float x20;
};

typedef struct grInishie1_Block {
    s16 status;
    s16 x2;
    s16 x4;
    s16 x6;
    f32 x8; ///< probably a y transform
    f32 xC; ///< probably a delta for x8
    f32 x10;
    HSD_JObj* jobj2;
    HSD_GObj* hatena_gobj; ///< named in an assert
    Item_GObj* item_gobj;
    s16 x20;
    s16 x22; ///< probably a timer for when a block first appears and flickers
} grInishie1_Block;

/// @todo probably mistakes in this and Vars2
/// @todo this is #Map_GroundVars
typedef struct grInishie1_GroundVars {
    u16 xC4;
    s16 xC6;
    s16 xC8;
    s16 xCA;
    s16 xCC;
    s32 xD0;
    s32 xD4;
    s32 xD8;
    grInishie1_Block*
        block; ///< @todo Occupies same offset as ::Map_GroundVars::lv_gobj
               ///< but both appear in asserts under `u.map`
    f32 xE0;
    f32 xE4;
    s16 xE8;
    s16 xEA;
    s16 xEC;
    s16 xEE;
    f32 xF0;
    f32 xF4;
    f32 xF8;
    f32 xFC;
    HSD_JObj* x100;
    HSD_JObj* x104;
    HSD_JObj* x108;
    HSD_JObj* x10C;
} grInishie1_GroundVars;

struct grInishie1_GroundVars2 {
    /*  +0 gp+C4 */ HSD_JObj* xC4;
    /*  +4 gp+C8 */ s32 xC8;
    /*  +8 gp+CC */ s32 xCC;
    /*  +C gp+D0 */ grInishie1_Block* blocks;
    /* +10 gp+D4 */ s16 xD4;
    /* +12 gp+D6 */ s16 xD6;
    /* +14 gp+D8 */ s16 xD8;
    /* +16 gp+DA */ s16 xDA;
};

/// likely for question mark blocks
struct grInishie1_GroundVars3 {
    HSD_JObj* xC4;
    s32 xC8;
    s32 xCC;
};

struct grInishie2_GroundVars {
    struct grInishie2_GroundVars_xC4_flags {
        u8 b0 : 1;
        u8 b1 : 1;
        u8 b2 : 1;
        u8 b3 : 1;
        u8 b4 : 1;
        u8 b5 : 1;
        u8 b6 : 1;
        u8 b7 : 1;
    } xC4_flags;
    s16 xC6;
    s16 xC8;
    s16 xCA;
    s16 xCC;
    u32 xD0;
    u32 xD4;
    Vec3 xD8;
};

struct grOldKongo_GroundVars {
    s16 xC4;
    s16 xC6;
    s16 xC8;
    s16 xCA;
    s16 xCC;
    s16 xCE;
    s16 hit_timer;
    Fighter_GObj* keep;
    f32 xD8;
    f32 xDC;
    f32 xE0;
    f32 xE4;
    f32 xE8;
    f32 xEC;
};

struct grOldPupupu_GroundVars {
    s32 xC4;
    s32 xC8;
    s32 xCC;
    s32 xD0;
    s32 xD4;
    s32 xD8;
    s32 xDC;
    s32 xE0;
};

struct grOldPupupu_GroundVars2 {
    s16 xC4;
    s16 xC6;
};

/// likely for Cathrine (Birdo)
struct grInishie2_GroundVars2 {
    Item_GObj* xC4;
    HSD_GObj* xC8;
    HSD_GObj* xCC;
};

struct grInishie2_GroundVars3 {
    s16 xC4;
    s16 xC6;
    struct grInishie2_GroundVars3_xC8_flags {
        u8 b0 : 1;
        u8 b1 : 1;
        u8 b2 : 1;
        u8 b3 : 1;
        u8 b4 : 1;
        u8 b5 : 1;
        u8 b6 : 1;
        u8 b7 : 1;
    } xC8_flags;
    s16 xCA;
    Vec3 xCC;
    Vec3 xD8;
    /// Spawner gobj, set by grInishie2_801FD7A8 and read back when the flyer
    /// leaves the blast zone. Kept here rather than in
    /// #grInishie2_GroundVars2::xC4 (gp+C4), which is pointer-wide and so
    /// covers #xC8_flags on PC.
    HSD_GObj* owner;
};

struct grStadium_GroundVars {
    /* +0 gp+C4:0 */ u8 xC4_b0 : 1;
    /* +0 gp+C4:1 */ u8 xC4_b1 : 1;
    /* +0 gp+C8:0 */ size_t xC8; ///< file size
    /* +4 gp+CC   */ HSD_MObj* xCC;
    /* +4 gp+D0   */ UnkArchiveStruct* xD0;
    /* +4 gp+D4   */ float xD4;
    /* +4 gp+D8   */ int xD8;
    /* +4 gp+DC   */ s16 xDC;
    /* +4 gp+DE   */ s16 xDE;
    /* +4 gp+E0   */ s16 xE0;
    /* +4 gp+E2   */ s16 xE2;
    /* +4 gp+E4   */ HSD_GObj* xE4;
    /* +4 gp+E8   */ HSD_GObj* xE8;
};

/// Specific to the Pokemon Stadium jumbotron
struct grStadium_Display {
    /* C4:0 */ u8 xC4_b0 : 1;
    /* C4:1 */ u8 xC4_b1 : 1;
    /* C8   */ HSD_TObj* xC8;
    /* CC   */ HSD_MObj* xCC;
    /* D0   */ HSD_ImageDesc* xD0;
    /* D4   */ HSD_GObj* xD4; ///< Text display
    /* D8   */ HSD_GObj* xD8; ///< Stage camera feed
    /* DC   */ HSD_GObj* xDC; ///< Zoomed camera feed
    /* E0   */ int xE0;
    /* E4   */ s16 xE4;
    /* E6   */ s16 xE6;
    /* E8   */ s16 xE8;
    /* EA   */ s16 xEA;
    /* EC   */ s16 xEC;
    /* EE   */ s16 xEE; ///< The focused player, or 99 if none
    /* F0   */ s16 xF0; ///< Slot type of the focused player
    /* F2   */ s16 xF2;
    /* F4   */ CmSubject* xF4;
    /* F8:0 */ u8 xF8_0 : 1;
    /* F8:1 */ u8 xF8_1 : 1;
    /* F8:2 */ u8 xF8_2 : 1;
};

/// Unknown, but used for IDS:
/// 6
/// 9
/// and possibly more
struct grStadium_type9_GroundVars {
    /* C4:0 */ u8 xC4_b0 : 1;
    /* C4:1 */ u8 xC4_b1 : 1;
    /* C8   */ HSD_Generator* xC8;
    /* CC   */ HSD_GObj* xCC_gobj;
    /* D0   */ HSD_GObj* xD0_gobj;
    /* D4   */ HSD_JObj* xD4_jobj;
};

struct grYorster_TrackElement {
    /* 0x00 */ s8 x00;
    /* 0x01 */ u8 x01;
    /* 0x02 */ u8 pad_02[2];
    /* 0x04 */ f32 x04;
    /* 0x08 */ f32 x08;
    /* 0x0C */ s32 x0C;
    /* 0x10 */ s32 x10;
    /* 0x14 */ s32 x14;
    /* 0x18 */ HSD_JObj* x18;
    /* 0x1C */ HSD_GObj* x1C;
};

struct grYorster_GroundVars {
    int xC4;
    struct grYorster_TrackElement elements[9];
};

/* grZebes_GroundVars5 is a second view of the SAME Ground: grZebes_801D9758
 * writes x4 = 1 on the acid Ground whose init grZebes_801D9798 seeds and
 * whose proc grZebes_801D99E0 reads back as zebes5.xC8. zebes5 puts gp+C8
 * inside a union holding real host pointers (HSD_LObj* xDC, and
 * grZe_AcidState's jobj/item slots), so gp+C8 is 8-aligned here and
 * 4-aligned on GameCube. Packed flat, x4 landed on host +4 -- zebes5's
 * alignment hole -- so the acid state machine never left state 0. Spell the
 * gap as the pointer alignment that causes it rather than as a byte count:
 * zero extra bytes on GameCube, four here, and gp+C8 lands where zebes5
 * puts it on both ABIs. */
struct grZebes_GroundVars {
    /*  +0 gp+C4:0 */ u8 x0_b0 : 1;
    /*  +8 gp+C8   */ HSD_JObj* stored_jobj;
    /* +10 gp+D0   */ s16 x8;
    /* +12 gp+D2   */ s16 xA;
};

struct grZebes_GroundVars2 {
    /*  +0 gp+C4 */ s16 xC4;
};

struct grZebes_GroundVars3 {
    /*  +0 gp+C4 */ Item_GObj* xC4;
    /*  +4 gp+C8 */ s32 xC8;
};

/* Brinstar acid state, shared by the two acid Grounds (zebes4 is exactly
 * this; the zebes5 Ground overlays it at gp+C8). */
typedef struct grZe_AcidState {
    /* +00 */ u8 x00_state;
    /* +01 */ u8 x01_next;
    /* +02 */ s16 x02_timer;
    /* +04 */ f32 x04_base_x;
    /* +08 */ f32 x08_offset;
    /* +0C */ f32 x0C_velocity;
    /* +10 */ f32 x10_damage;
    /* +14 */ HSD_JObj* x14_jobj1;
    /* +18 */ HSD_JObj* x18_jobj2;
    /* +1C */ Item_GObj* x1C_mat;
    /* +20 */ s16 x20_anim_idx;
} grZe_AcidState;

struct grZebes_GroundVars4 {
    /* +00 gp+C4 */ grZe_AcidState acid;
    /* +22 gp+E6 */ s16 xE6;
    /* +24 gp+E8 */ s32 xE8;
    /* +28 gp+EC */ grZakoGenerator_Config* xEC;
};

struct grZebes_GroundVars5 {
    /* +00 gp+C4 */ s16 xC4;
    /* +02 gp+C6 */ s16 xC6;
    union {
        struct {
            /* +08 gp+C8 */ u32 xC8;
            /* +0C gp+CC */ f32 xCC;
            /* +10 gp+D0 */ f32 xD0;
            /* +14 gp+D4 */ f32 xD4;
            /* +18 gp+D8 */ f32 xD8;
            /* +20 gp+DC */ HSD_LObj* xDC; /* acid light, grZebes_801DA254 */
            /* +28 gp+E8 */ s16 xE8;
            /* +2A gp+EA */ s16 xEA;
        };
        grZe_AcidState acid; /* the acid Ground's view of gp+C8..gp+EB */
    };
    /* +40 gp+EC */ u32 xEC;
    /* +44 gp+F0 */ HSD_GObj* xF0;
    /* +48 gp+F4 */ s16 xF4;
    /* +4A gp+F6 */ s16 xF6;
    /* +4C gp+F8 */ u32 xF8;
    /* +50 gp+FC */ grZakoGenerator_Config* xFC;
    /* +54 gp+100 */ HSD_GObj* x100;
};

struct grRCruise_Entry {
    /* 0x00 */ u8 x0;
    /* 0x01 */ u8 pad_01;
    /* 0x02 */ s16 x2;
    /* 0x04 */ s32 x4;
    /* 0x08 */ s32 x8;
    /* 0x0C */ f32 xC;
    /* 0x10 */ f32 x10;
    /* 0x14 */ HSD_JObj* x14;
};

struct grRCruise_SubEntry {
    /* 0x00 */ u8 x0;
    /* 0x01 */ u8 x1_b0 : 1;
    /* 0x02 */ s16 x2;
    /* 0x04 */ s32 x4;
    /* 0x08 */ s32 x8;
    /* 0x0C */ HSD_JObj* xC;
};

struct Map_VanishDesc {
    /* +0 */ s16 x0;
    /* +2 */ s16 x2;
    /* +4 */ bool x4;
};

struct Map_VanishEntry {
    /* +0 */ s16 x0;
    /* +2 */ s16 x2;
    /* +4 */ HSD_JObj* jobj;
};

struct grRCruise_GroundVars {
    struct grRCruise_GroundVars_xC4 {
        u8 b0 : 1;
        u8 b1 : 1;
        u8 b2 : 1;
        u8 b3 : 1;
        u8 b4 : 1;
        u8 b5 : 1;
        u8 b6 : 1;
        u8 b7 : 1;
    } xC4;
    /* +04 gp+C8 */ struct lb_80011A50_t* x4;
    /* +08 gp+CC */ f32 x8;
    /* +0C gp+D0 */ s32 xC;
    /* +10 gp+D4 */ int x10;
    /* +14 gp+D8 */ f32 x14;
    /* +18 gp+DC */ f32 x18;
    /* +1C gp+E0 */ f32 x1C;
    /* +20 gp+E4 */ f32 x20;
    /* +24 gp+E8 */ f32 x24;
    /* +28 gp+EC */ f32 x28;
    /* +2C gp+F0 */ s32 x2C;
    /* +30 gp+F4 */ s32 x30;
    /* +34 gp+F8 */ s32 x34;
    /* +38 gp+FC */ s32 x38;
    /* +3C gp+100 */ struct grRCruise_SubEntry x3C[3];
    /* +6C gp+130 */ struct grRCruise_Entry* entries;
    /* +70 gp+134 */ struct Map_VanishDesc* vanish;
    /* +74 gp+138 */ u8 pad_74[0xC];
};

struct grRCruise_GroundVars2 {
    /* +00 gp+C4 */ DynamicsDesc xC4;
    /* +00 gp+D0 */ DynamicsDesc xD0;
    /* +28 gp+EC */ HSD_GObj* xEC;
};

struct grFigureGet_GroundVars {
    /*  +0 gp+C4 */ s32 x0;
    /*  +4 gp+C8 */ s32 x4;
    /*  +8 gp+CC */ int x8;
    /*  +C gp+D0 */ int xC;
    /* +10 gp+D4 */ int x10[3];
    /* +1C gp+E0 */ int x1C[3];
    /* +28 gp+EC */ HSD_GObj* x28[3];
    /* +34 gp+F8 */ Item_GObj* x34[3];
};

struct grFourside_GroundVars {
    /*  +0 gp+C4 */ HSD_JObj* x0;
    /*  +4 gp+C8 */ HSD_JObj* x4;
    /*  +4 gp+C8 */ HSD_JObj* x8;
};

struct grFourside_CraneVars {
    /*  +0 gp+C4 */ u8 x0;
    /*  +0 gp+C5 */ struct grFourside_CraneVars_x1 {
        u8 b0 : 1;
        u8 b1 : 1;
        u8 b2 : 1;
        u8 b3 : 1;
        u8 b4 : 1;
        u8 b5 : 1;
        u8 b6 : 1;
        u8 b7 : 1;
    } x1;
    /*  +4 gp+C8 */ int x4;
    /*  +4 gp+CC */ float x8;
    /*  +4 gp+D0 */ float xC;
    /*  +4 gp+D4 */ float x10;
    /*  +4 gp+D8 */ float x14;
    /*  +4 gp+DC */ float x18;
    /*  +4 gp+E0 */ float x1C;
};

struct grFourside_UfoVars {
    /*  +0 gp+C4 */ u8 x0;
    /*  +0 gp+C5 */ u8 x1;
    /*  +4 gp+C6 */ u8 x2;
    /*  +4 gp+C6 */ u8 x3;
    /*  +4 gp+C8 */ int x4;
    /*  +4 gp+CC */ int x8;
    /*  +4 gp+D0 */ CmSubject* xC;
};

struct grFourside_GroundVars2 {
    /*  +0 gp+C4 */ u8 x0;
    /*  +1 gp+C5 */ u8 x1;
    /*  +4 gp+C8 */ s32 x4;
    /*  +4 gp+CC */ s32 x8;
};

struct grGreens_BlockVars {
    unsigned int status : 4;
    unsigned int index : 5;
    unsigned int x1_1 : 1;
    unsigned int x1_2 : 1;
    unsigned int x1_3 : 1;
    unsigned int x1_4 : 1;
    unsigned int x1_5 : 1;
    unsigned int x1_6 : 1;
    unsigned int x1_7 : 1;
    float x4;
    float x8;
    Ground_GObj* xC;
    Item_GObj* x10;
    HSD_JObj* x14;
    int x18;
    HSD_GObj* x1C;
};
ASSERT_SIZE(struct grGreens_BlockVars, 0x20);

struct grGreens_GroundVars {
    /*  +0 gp+C4 */ union grGreens_GroundVars_x0_flags {
        struct grGreens_GroundVars_x0_flags_x0 {
            u8 b0 : 1;
            u8 b1 : 1;
            u8 b2 : 1;
            u8 b3 : 1;
            u8 b4 : 1;
            u8 b5 : 1;
            u8 b6 : 1;
            u8 b7 : 1;
        } x0;
        int whole_thing;
    } x0_flags;
    /*  +4 gp+C8 */ Vec* x4;
    /*  +8 gp+CC */ struct grGreens_BlockVars (*x8_blocks)[6];
    /*  +C gp+D0 */ int xC;
    /* +10 gp+D4 */ int x10;
    /* +14 gp+D8 */ int x14;
    /* +18 gp+DC */ int x18;
    /* +1C gp+E0 */ int x1C;
};

struct grGreens_GroundVars2 {
    /*  +0 gp+C4 */ int x0;
    /*  +4 gp+C8 */ int x4;
    /*  +8 gp+CC */ int x8;
    /*  +C gp+D0 */ int xC;
    /* +10 gp+D4 */ int x10;
    /* +14 gp+D8 */ int x14;
    /* +18 gp+DC */ int x18;
    /* +1C gp+E0 */ int x1C;
    /* +20 gp+E4 */ int x20;
    /* +24 gp+E8 */ int x24;
};

struct grMuteCity_GroundVars {
    /* +0 gp+C4) */ s16 xC4;
    /* +2 gp+C6) */ s16 xC6;
    /* +4 gp+C8) */ HSD_GObj* xC8;
    /* +8 gp+CC) */ HSD_GObj* xCC;
    /* +C gp+D0) */ struct grMuteCity_GroundVars_xD0_flags {
        u8 b0 : 1;
        u8 b1 : 1;
        u8 b23 : 2;
        u8 b4 : 1;
        u8 b5 : 1;
        u8 b6 : 1;
        u8 b7 : 1;
    } xD0_flags;
    /* +D gp+D1) */ u8 xD1;
    /* +E gp+D2) */ s16 xD2;
    /* +10 gp+D4) */ f32 xD4;
    /* +14 gp+D8) */ f32 xD8;
    /* +18 gp+DC) */ HSD_JObj* xDC;
    /* +1C gp+E0) */ HSD_JObj* xE0;
    /* +20 gp+E4) */ Vec3 xE4;
    /* +2C gp+F0) */ Vec3 xF0;
    /* +38 gp+FC) */ HSD_JObj* xFC;
    /* +3C gp+100) */ HSD_JObj* x100;
    /* +40 gp+104) */ HSD_JObj* x104;
    /* +44 gp+108) */ HSD_JObj* x108;
    /* +48 gp+10C) */ HSD_JObj* x10C;
    /* +4C gp+110) */ HSD_LObj* x110;
    /* +50 gp+114) */ f32 x114;
    /* +54 gp+118) */ f32 x118;
    /* +58 gp+11C) */ f32 x11C;
    /* +5C gp+120) */ f32 x120;
    /* +60 gp+124) */ f32 x124;
    /* +64 gp+128) */ f32 x128;
    /* +68 gp+12C) */ f32 x12C;
    /* +6C gp+130) */ f32 x130;
};

struct grMuteCity_GroundVars2 {
    /* +0 gp+C4) */ struct grMuteCity_GroundVars2_xC4_flags {
        u8 b0 : 1;
        u8 b1 : 1;
        u8 b2 : 1;
        u8 b3 : 1;
        u8 b4 : 1;
        u8 b5 : 1;
        u8 b6 : 1;
        u8 b7 : 1;
    } xC4_flags;
    /* +4 gp+C8) */ HSD_JObj* xC8;
    /* +8 gp+CC) */ f32 xCC;
    /* +C gp+D0) */ f32 xD0;
    /* +10 gp+D4) */ GXColor saved_colors[4];
};

/// Onett awning physics element (0x1C bytes)
struct grOnett_AwningData {
    /* +0 */ HSD_JObj* jobj;
    /* +4 */ f32 initial_y;
    /* +8 */ f32 accumulator;
    /* +C */ f32 velocity;
    /* +10 */ f32 initial;
    /* +14 */ s16 counter;
    /* +16 */ s16 counter_prev;
    /* +18 */ s16 cooldown;
    /* +1A */ s16 flag;
};

/// Traffic/awning GroundVars (gobj ID 5)
struct grOnett_GroundVars {
    /*  +0 gp+C4 */ struct grOnett_AwningData awnings[2];
    /* +38 gp+FC */ s32 timer;
    /* +3C gp+100 */ HSD_Generator* gen;
    /* +40 gp+104 */ CmSubject* subject;
};

/// Building GroundVars (gobj ID 4)
struct grOnett_Building_GroundVars {
    /* +0 gp+C4 */ s16 state;
    /* +2 gp+C6 */ s16 next_state;
    /* +4 gp+C8 */ s32 hit_count;
    /* +8 gp+CC */ s32 frame;
    /* +C gp+D0 */ u32 timer;
};

/// Car GroundVars (gobj ID 3)
struct grOnett_Car_GroundVars {
    /*  +0 gp+C4:0 */ u8 x0_b0 : 1;
    u8 pad0[3];
    /* +04 gp+C8 */ HSD_JObj* car_jobjs[4];
    /* +14 gp+D8 */ HSD_JObj* unk_jobj;
    /* +18 gp+DC */ Item_GObj* car_items[4];
    /* +28 gp+EC */ u8 pad28[4];
    /* +2C gp+F0 */ HSD_JObj* car_jobjs2[4];
    /* +3C gp+100 */ HSD_JObj* unk_jobj2;
    /* +40 gp+104 */ s8 curr_car;
    /* +41 gp+105 */ u8 state_a;
    u8 pad42[2];
    /* +44 gp+108 */ s32 x108;
    u8 pad48[4];
    /* +4C gp+110 */ s32 x110;
    /* +50 gp+114 */ f32 car_speed;
    /* +54 gp+118 */ s8 next_car;
    /* +55 gp+119 */ u8 state_b;
    u8 pad56[2];
    /* +58 gp+11C */ s32 timer_b;
    u8 pad5C[4];
    /* +60 gp+124 */ s32 sub_state_b;
    /* +64 gp+128 */ f32 speed_b;
};

struct grBigBlue_GroundData {
    /* gp+E4 gp+138 gp+18C */ u8 index;
    /* gp+E5 gp+139 gp+18D */ u8 x1;
    /* gp+E6 gp+13A gp+18E */ s8 x2;
    /* gp+E7 gp+13B gp+18F */ u8 x3;
    /* gp+E8 gp+13C gp+190 */ s32 x4;
    /* gp+EC gp+140 gp+194 */ f32 x8;
    /* gp+F0 gp+144 gp+198 */ Vec3 xC;
    /* gp+FC gp+150 gp+1A4 */ Vec3 x18;
    /* gp+108 gp+15C gp+1B0 */ f32 x24;
    /* gp+10C gp+160 gp+1B4 */ f32 x28;
    /* gp+110 gp+164 gp+1B8 */ s32 x2C;
    /* gp+114 gp+168 gp+1BC */ s32 x30;
    /* gp+118 gp+16C gp+1C0 */ s32 x34;
    /* gp+11C gp+170 gp+1C4 */ Vec3 x38;
    /* gp+128 gp+17C gp+1D0 */ Vec3 x44;
    /* gp+134 gp+188 gp+1DC */ HSD_GObj* x50;
};
ASSERT_SIZE(struct grBigBlue_GroundData, 0x54);

/// Platform manager state (gobj ID 32).
struct grBigBlue_ManagerVars {
    /* gp+C4 */ u32 flags;
    /* gp+C8 */ void* event_data[3];
    /* gp+D4 */ HSD_JObj* platform_jobjs[3];
    /* gp+E0 */ void* event_extra;
    /* gp+E4 */ struct grBigBlue_GroundData data[3];
};
ASSERT_SIZE(struct grBigBlue_ManagerVars, 0x11C);

struct grBigBlue_PlatformVars {
    /* gp+C4 */ u32 xC4;
    /* gp+C8 */ s32 xC8_timer;
    /* gp+CC */ s32 xCC_timer;
    /* gp+D0 */ s32 xD0_timer;
    /* gp+D4 */ f32 height_offset;
    /* gp+D8 */ f32 xD8;
    /* gp+DC */ f32 target_y;
    /* gp+E0 */ Vec3 velocity;
    /* gp+EC */ f32 xEC;
};

/// Falcon Flyer gobj state.
struct grBigBlue_FlyerVars {
    /* gp+C4 */ u8 state;
    /* gp+C5 */ u8 pad_C5[3];
    /* gp+C8 */ s32 timer;
    /* gp+CC */ f32 target_rot_z;
    /* gp+D0 */ f32 target_y;
    /* gp+D4 */ u8 pad_D4[4];
    /* gp+D8 */ f32 x_velocity;
};

/// Moving road gobj state (gobj ID 34).
struct grBigBlue_RoadVars {
    /* gp+C4 */ u32 flags;
    /* gp+C8 */ Vec3 position;
    /* gp+D4 */ Vec3 previous_position;
    /* gp+E0 */ Vec3 drift;
    /* gp+EC */ f32 lateral_drift;
    /* gp+F0 */ s16 direction;
    /* gp+F2 */ u8 pad_F2[6];
    /* gp+F8 */ f32 rotation;
};
ASSERT_SIZE(struct grBigBlue_RoadVars, 0x38);

/// Used by multiple Big Blue Ground subtypes (track, road, car gobjs).
/// Different gobjs interpret the same offsets differently.
///
/// Track gobj (ID 32): uses xC8 as HSD_JObj*[30], xCC as u8[30] flags.
/// Road gobj (ID 34): see #grBigBlue_RoadVars.
/// Car gobj (ID 33): per-lane data at 0x40-byte stride from gp+D4,
///   with fields: state(+0), target(+4), delta(+8), pos Vec3(+C),
///   lateral(+20), direction(+2C), gravity(+30), height(+34),
///   velocity(+38), accel(+3C), rotation(+40), amplitude(+44),
///   angular_vel(+48).

/// Per-lane data for the Big Blue car gobj (ID 33), 0x40-byte stride from
/// gp+D4.
struct grBigBlue_CarLane {
    union DISC_STRUCT grBigBlue_CarLane_x0 {
        /* +00 gp+D4 */ u16 status;
        struct DISC_STRUCT grBigBlue_CarLane_x0_x0 {
            /* +00 gp+D4 */ u8 state : 6;
            /* +00 gp+D4 */ u8 direction : 1;
            /* +00 gp+D4 */ u8 state_hi : 1;
            /* +01 gp+D5 */ u8 x1;
        } x0;
        struct DISC_STRUCT grBigBlue_CarLane_x0_x0_1 {
            /* +00 gp+D4 */ u16 pad_slot_0 : 7;
            /* +00 gp+D4 */ u16 collision_slot : 5;
            /* +00 gp+D4 */ u16 pad_slot_1 : 4;
        } x0_1;
    } x0;
    /* +02 gp+D6 */ s8 x2;
    /* +03 gp+D7 */ u8 x3;
    /* +04 gp+D8 */ f32 target;
    /* +08 gp+DC */ f32 delta;
    /* +0C gp+E0 */ Vec3 pos;
    /* +18 gp+EC */ f32 alpha;
    /* +1C gp+F0 */ s32 threshold;
    /* +20 gp+F4 */ f32 gravity;
    /* +24 gp+F8 */ f32 height;
    /* +28 gp+FC */ f32 velocity;
    /* +2C gp+100 */ f32 accel;
    /* +30 gp+104 */ f32 rotation;
    /* +34 gp+108 */ f32 amplitude;
    /* +38 gp+10C */ f32 angular_velocity;
    /* +3C gp+110 */ f32 x110;
};
ASSERT_SIZE(struct grBigBlue_CarLane, 0x40);

/// Car manager state (gobj ID 33).
struct grBigBlue_CarVars {
    /* gp+C4 */ u32 flags;
    /* gp+C8 */ HSD_JObj** collision_jobjs;
    /* gp+CC */ u8* ranks;
    /* gp+D0 */ s16 spawn_timer;
    /* gp+D2 */ u8 pad_D2[2];
    /* gp+D4 */ struct grBigBlue_CarLane lanes[4];
};
ASSERT_SIZE(struct grBigBlue_CarVars, 0x110);

struct grBigBlue_GroundVars {
    union grBigBlue_GroundVars_x0 {
        struct grBigBlue_GroundVars_x0_x0 {
            /* Route code toggles b0/b1 on the same bytes as x0..x3 and
             * x0_b1; keep GameCube bit order. */
            union DISC_STRUCT grBigBlue_GroundVars_x0_x0_x0 {
                /*  +0 gp+C4 */ u32 x0_w;
                struct DISC_STRUCT grBigBlue_GroundVars_x0_x0_x0_x0 {
                    /*  +0 gp+C5 */ u8 x0;
                    /*  +0 gp+C6 */ u8 x1;
                    /*  +0 gp+C7 */ u8 x2;
                    /*  +0 gp+C8 */ u8 x3;
                } x0_s;
                struct DISC_STRUCT grBigBlue_GroundVars_x0_x0_x0_x0_1 {
                    u8 x0_b1 : 1;
                    u8 pad[3];
                } x0_1;
                struct DISC_STRUCT grBigBlue_GroundVars_x0_x0_x0_x0_2 {
                    /* +0 gp+C4:0 */ u32 b0 : 1;
                    /* +0 gp+C4:1 */ u32 b1 : 1;
                    /* +0 gp+C4:2 */ u32 b2 : 1;
                    /* +0 gp+C4:3 */ u32 prev_lane : 7;
                    /* +1 gp+C5:2 */ u32 cur_lane : 7;
                    /* +2 gp+C6:1 */ u32 next_lane : 7;
                    /* +3 gp+C7:0 */ u32 nibble_hi : 4;
                    /* +3 gp+C7:4 */ u32 nibble_lo : 4;
                } x0_2;
            } x0_u;
            /*  +4 gp+C8 */ void* xC8;
            /*  +8 gp+CC */ void* xCC;
            /*  +C gp+D0 */ f32 xD0;
            /* +10 gp+D4 */ HSD_JObj* xD4[3];
            /* pad; keep #grBigBlue_ManagerVars::data aligned on PC */
            /* +1C gp+E0 */ void* pad_3;
            /* +20 gp+E4 */ struct grBigBlue_GroundData data[3];
        } x0_s;
        struct grBigBlue_ManagerVars manager;
        struct grBigBlue_PlatformVars platform;
        struct grBigBlue_FlyerVars flyer;
        struct grBigBlue_RoadVars road;
        struct grBigBlue_CarVars car;
    } x0_u;
};

struct grBigBlueRoute_GroundVars {
    /* +0 gp+C4 */ HSD_GObj* xC4;
    /* +4 gp+C8 */ void* car_info;
    /* +8 gp+CC */ HSD_Spline* xCC;
    /* +C gp+D0 */ HSD_Spline* xD0;
    /* +10 gp+D4 */ HSD_Spline* xD4;
    /* +14 gp+D8 */ Vec3 xD8;
    /* +20 gp+E4 */ Vec3 xE4;
    /* +2C gp+F0 */ Vec3 xF0;
    /* +38 gp+FC */ Vec3 xFC;
    /* +44 gp+108 */ s16 x108;
    /* +46 gp+10A */ s16 x10A;
};

struct grBigBlueRoute_Track {
    Vec3 offset;
    HSD_JObj* jobj;
};

/* Route map gobj 30 is driven through this view, but its deferred callback
 * grBigBlueRoute_8020BC34 stores a gobj through grBigBlueRoute_GroundVars
 * (u.car.xC4) on the same Ground. gp+C4 is a pointer slot, so spelling it as
 * four GameCube bytes put xC8 -- the route checkpoint index -- under the
 * upper half of that 8-byte store. Spell the slot as the pointer it holds:
 * 8 bytes here, 4 on GameCube, and gp+C8 stays clear of it on both. */
struct grBigBlueRoute_GroundVars2 {
    /* +00 gp+C4 */ HSD_GObj* xC4;
    /* +08 gp+C8 */ s16 xC8;
    /* +0A gp+CA */ u8 pad_CA[0xCC - 0xCA];
    /* +0C gp+CC */ Vec3 xCC;
    /* +18 gp+D8 */ struct grBigBlueRoute_Track tracks[4];
};

/* One GameCube offset, one host offset, for the two members map gobj 30
 * reaches through both views: gp+C4 is the same slot in both, and gp+C8 must
 * begin at or after its end. A GameCube-sized pad at gp+C4 fails here. */
STATIC_ASSERT(offsetof(struct grBigBlueRoute_GroundVars2, xC4) ==
              offsetof(struct grBigBlueRoute_GroundVars, xC4));
STATIC_ASSERT(offsetof(struct grBigBlueRoute_GroundVars2, xC8) >=
              offsetof(struct grBigBlueRoute_GroundVars, xC4) +
                  sizeof(((struct grBigBlueRoute_GroundVars*) 0)->xC4));

struct grCastle_GroundVars {
    /*  +0 gp+C4 */ u32 xC4;
    /*  +0 gp+C8 */ s16 xC8;
    u8 pad[0xE0 - 0xCC];
    /*  +0 gp+E0 */ HSD_Spline** xE0;
};

/* grCastle_801CD8A8 drives ONE Ground through five of these views at once, so
 * they all have to agree on the HOST layout, not just the GameCube one. The
 * pointer-bearing view (grCastle_GroundVars2 / 12: three HSD_GObj* at gp+C4,
 * C8, CC) sets the grid: those three slots are 24 bytes here, not 12, so
 * every GameCube offset from gp+D0 on sits 12 bytes later than its name.
 * A pad sized in GameCube bytes lands the field that follows it on top of
 * someone else's pointer -- which is exactly how grCastle_801CE19C's
 * satellite timer came to overwrite grCastle_801CF868's third satellite
 * gobj and segfault the opening movie. */
struct grCastle_GroundVars3 {
    /* Spelled as the three pointer slots plus the sixteen scalar bytes
     * rather than one byte count, so it stays correct on both ABIs: 24+16
     * here, 12+16 on GameCube, landing x1C on gp+E0 either way. */
    /* +00 gp+C4 */ HSD_GObj* pad_gobj[3];
    /* +18 gp+D0 */ u8 pad_D0[0xE0 - 0xD0];
    /* +28 gp+E0 */ DynamicsDesc x1C[12];
};

/* The satellite-history view. grCastle_801CE054 is called from
 * grCastle_801CE19C on the SAME Ground grCastle_801CDFD8 seeded through
 * grCastle_GroundVars9, and the same one grCastle_801CF7B0 filled through
 * grCastle_GroundVars2 / 12, so the fields below must land where those views
 * put them. Spelled as the three pointer slots plus the six scalar bytes
 * rather than one 0x12 byte count: 24+6 here, 12+6 on GameCube, landing xD6
 * on gp+D6 either way. As a raw 0x12 it landed on host +0x12, i.e. inside
 * castle12's third satellite HSD_GObj* (host +0x10..+0x18) -- and since
 * grCastle_801CE054 both reads xD6 as an index and writes
 * (&xD8)[xD6], it shredded the upper half of that pointer plus the slot
 * number at gp+D0, which is what made grCastle_PickSatellite dereference
 * non-NULL garbage. */
struct grCastle_GroundVars4 {
    /* +00 gp+C4 */ HSD_GObj* pad_gobj[3];
    /* +18 gp+D0 */ u8 pad_D0[0xD6 - 0xD0];
    /* +1E gp+D6 */ s16 xD6;
    /* +20 gp+D8 */ s16 xD8;
    /* +22 gp+DA */ s16 xDA;
    /* +24 gp+DC */ s16 xDC;
};

struct grCastle_GroundVars2 {
    /*  +0 gp+C4 */ HSD_GObj* xC4;
    /*  +0 gp+C8 */ HSD_GObj* xC8;
    /*  +0 gp+CC */ HSD_GObj* xCC;
    /*  +0 gp+D0 */ s16 xD0;
    /*  +0 gp+D2 */ s16 xD2;
};

struct grCastle_GroundVars5 {
    /* +00 gp+C4 */ s16 xC4;
    /* +02 gp+C6 */ s16 xC6;
    /* +04 gp+C8 */ u8 pad_C8[4];
    /* +08 gp+CC */ HSD_GObj* xCC;
};

struct grCastle_GroundVars6 {
    /* +00 gp+C4 */ s16 xC4;
    /* +02 gp+C6 */ s16 xC6;
    /* +04 gp+C8 */ s16 xC8;
    /* +06 gp+CA */ u8 pad_CA[2];
    /* +08 gp+CC */ s32 xCC;
};

struct grCastle_GroundVars1 {
    /* +00 gp+C4 */ HSD_GObj* xC4;
    /* +08 gp+C8 */ CmSubject* xC8;
};

/* The satellite gobj (grCastle_801CF0F4 / grCastle_801CF308). Its gp+D0/D4/D8
 * slots MUST be read through this view only: grCastle_GroundVars11 describes a
 * different gobj and, because #xD0 is a real pointer here, the two views no
 * longer line up past gp+D0 on PC. */
struct grCastle_GroundVars7 {
    /* +00 gp+C4 */ s16 xC4;
    /* +02 gp+C6 */ u8 pad_xC6[0xA];
    /* +0C gp+D0 */ HSD_GObj* xD0;
    /* +10 gp+D4 */ HSD_JObj* xD4;
    /* +18 gp+D8 */ HSD_GObj* xD8;
};

struct grCastle_Platform {
    /* +00 */ HSD_JObj* jobj;
    /* +04 */ f32 pos;
    /* +08 */ s16 state;
    /* +0A */ s16 timer;
    /* +0C */ f32 wind;
};

struct grCastle_GroundVars8 {
    /* +00 gp+C4 */ struct grCastle_Platform plat[2];
};

struct grCastle_GroundVars9 {
    /* The first three slots are the same three satellite gobjs that
     * grCastle_GroundVars2 / 12 hold (this view only ever NULLs them,
     * grcastle.c:460-462), so they must be pointer-width here or every field
     * below lands inside one of them. */
    /* +00 gp+C4 */ HSD_GObj* xC4;
    /* +08 gp+C8 */ HSD_GObj* xC8;
    /* +10 gp+CC */ HSD_GObj* xCC;
    /* +18 gp+D0 */ u8 pad_xD0[4]; /* castle12's xD0 / xD2 */
    /* +1C gp+D4 */ s16 xD4;
    /* +1E gp+D6 */ s16 xD6;
    /* +20 gp+D8 */ s16 xD8;
    /* +22 gp+DA */ s16 xDA;
    /* +24 gp+DC */ s16 xDC;
    /* +26:0 gp+DE:0 */ u8 xDE_b0 : 1;
    /* +27 gp+DF */ u8 pad_xDF[1];
    /* +28 gp+E0 */ DynamicsDesc dynamics[12];
};

struct grCastle_GroundVars10 {
    /* +00 gp+C4 */ s16 xC4;
    /* +02 gp+C6 */ s16 xC6;
    /* +04 gp+C8 */ s16 xC8;
    /* +06 gp+CA */ s16 xCA;
    /* +08 gp+CC */ s32 xCC;
    /* +0C gp+D0 */ HSD_JObj* jobjs[5];
    /* +20 gp+E4 */ HSD_JObj* effect_a[5];
    /* +34 gp+F8 */ HSD_JObj* effect_b[5];
    /* +48 gp+10C */ HSD_GObj* x10C[5];
    /* +5C gp+120 */ s32 x120[5];
    /* +70 gp+134 */ u8 state[5];
    /* +75 gp+139 */ u8 idx[5];
    /* +7A gp+13E */ u8 pad_7A[2];
    /* +7C gp+140 */ f32 baseY[5];
};

struct grCastle_GroundVars11 {
    /* +00 gp+C4 */ struct grCastle_GroundVars11_xC4 {
        u8 b0 : 1;
        u8 b1 : 1;
        u8 b2 : 1;
        u8 b3 : 1;
        u8 b4 : 1;
        u8 b5 : 1;
        u8 b6 : 1;
        u8 b7 : 1;
    } xC4;
    /* +01 gp+C5 */ u8 pad_01;
    /* +02 gp+C6 */ s16 xC6; // ponytail: aligns with grCastle_GroundVars5::xC6
    /* +04 gp+C8 */ s16 xC8;
    /* +06 gp+CA */ s16 xCA;
    /* +08 gp+CC */ HSD_GObj* xCC;
    /* +10 gp+D0 */ HSD_GObj* xD0;
    /* +18 gp+D4 */ HSD_GObj* xD4;
    /* +20 gp+D8 */ CmSubject* xD8;
};

struct grCastle_GroundVars12 {
    /* Same slots as grCastle_GroundVars2 (host pointers on PC). */
    /* +00 gp+C4 */ HSD_GObj* xC4[3];
    /* +18 gp+D0 */ s16 xD0;
    /* +1A gp+D2 */ s16 xD2;
};

/* One GameCube offset, one host offset.
 *
 * grcastle.c drives each of its Ground objects through several of the views
 * above at once, so a field two views both reach on the SAME object has to
 * land on the same HOST byte. These are cross-view equalities rather than
 * byte counts on purpose: a pad respelled as a raw GameCube byte count
 * (which is how grCastle_GroundVars4 came to write the satellite timer over
 * grCastle_801CF868's third satellite gobj) moves one side only and fails
 * here at compile time instead of at the next dereference.
 *
 * Only the fields that actually alias are pinned. Object families and the
 * procs that establish them:
 *   main ground   id 3     801CD658 / 801CD8A8  -- views 2, 12, 9, 3, 4
 *   satellite     id 18-20 801CF0F4 / 801CF308  -- views 7, 5, 11, 8, base
 *   switch        id 5,7,17 801CEACC / 801CEF04 -- views 10, 6, 5, base
 */
#define GRCASTLE_ALIAS(ta, ma, tb, mb)                                        \
    STATIC_ASSERT(offsetof(struct ta, ma) == offsetof(struct tb, mb))
#define GRCASTLE_BELOW(ta, ma, tb, mb)                                        \
    STATIC_ASSERT(offsetof(struct ta, ma) + sizeof(((struct ta*) 0)->ma) <=   \
                  offsetof(struct tb, mb))

/* main ground: the three satellite gobjs and the slot/timer pair. */
GRCASTLE_ALIAS(grCastle_GroundVars2, xC4, grCastle_GroundVars12, xC4[0]);
GRCASTLE_ALIAS(grCastle_GroundVars2, xC8, grCastle_GroundVars12, xC4[1]);
GRCASTLE_ALIAS(grCastle_GroundVars2, xCC, grCastle_GroundVars12, xC4[2]);
GRCASTLE_ALIAS(grCastle_GroundVars2, xD0, grCastle_GroundVars12, xD0);
GRCASTLE_ALIAS(grCastle_GroundVars2, xD2, grCastle_GroundVars12, xD2);
GRCASTLE_ALIAS(grCastle_GroundVars9, xC4, grCastle_GroundVars12, xC4[0]);
GRCASTLE_ALIAS(grCastle_GroundVars9, xC8, grCastle_GroundVars12, xC4[1]);
GRCASTLE_ALIAS(grCastle_GroundVars9, xCC, grCastle_GroundVars12, xC4[2]);
GRCASTLE_ALIAS(grCastle_GroundVars3, pad_gobj, grCastle_GroundVars12, xC4);
GRCASTLE_ALIAS(grCastle_GroundVars4, pad_gobj, grCastle_GroundVars12, xC4);
/* main ground: the satellite history grCastle_801CDFD8 seeds through view 9
 * and grCastle_801CE054 walks through view 4. */
GRCASTLE_ALIAS(grCastle_GroundVars4, xD6, grCastle_GroundVars9, xD6);
GRCASTLE_ALIAS(grCastle_GroundVars4, xD8, grCastle_GroundVars9, xD8);
GRCASTLE_ALIAS(grCastle_GroundVars4, xDA, grCastle_GroundVars9, xDA);
GRCASTLE_ALIAS(grCastle_GroundVars4, xDC, grCastle_GroundVars9, xDC);
/* main ground: the DynamicsDesc block, gp+E0 in both views. */
GRCASTLE_ALIAS(grCastle_GroundVars3, x1C, grCastle_GroundVars9, dynamics);

/* satellite: the state word at gp+C4 (views 7, 5 and the s16 read of 2). */
GRCASTLE_ALIAS(grCastle_GroundVars7, xC4, grCastle_GroundVars5, xC4);
GRCASTLE_ALIAS(grCastle_GroundVars7, xC4, grCastle_GroundVars2, xC4);
/* satellite: view 7 owns gp+D0 onwards because #xD0 is a real pointer here.
 * Everything the other views touch on a satellite must stay below it. */
GRCASTLE_BELOW(grCastle_GroundVars, xC8, grCastle_GroundVars7, xD0);
GRCASTLE_BELOW(grCastle_GroundVars11, xCA, grCastle_GroundVars7, xD0);
GRCASTLE_BELOW(grCastle_GroundVars8, plat[0].state, grCastle_GroundVars7, xD0);

/* switch: the state/timer pair at gp+C4 / gp+C8. */
GRCASTLE_ALIAS(grCastle_GroundVars10, xC4, grCastle_GroundVars6, xC4);
GRCASTLE_ALIAS(grCastle_GroundVars10, xC4, grCastle_GroundVars5, xC4);
GRCASTLE_ALIAS(grCastle_GroundVars10, xC8, grCastle_GroundVars6, xC8);
GRCASTLE_ALIAS(grCastle_GroundVars10, xC8, grCastle_GroundVars, xC8);
GRCASTLE_BELOW(grCastle_GroundVars6, xCC, grCastle_GroundVars10, jobjs);

/* mover (id 8-16): grCastle_801CE19C reads view 5's xC6 off a Ground that
 * grCastle_801CE578 otherwise drives through view 11. */
GRCASTLE_ALIAS(grCastle_GroundVars5, xC6, grCastle_GroundVars11, xC6);

#undef GRCASTLE_ALIAS
#undef GRCASTLE_BELOW

struct grPura_GroundVars {
    /*  +0 gp+C4:0 */ s16 xC4;
    /*  +0 gp+C6:0 */ s16 xC6;
    /*  +0 gp+C8:0 */ s16 xC8;
};

struct grPura_GroundVars2 {
    /*  +0 gp+C4 */ u32 xC4;
    /*  +0 gp+C8 */ HSD_JObj* xC8;
};

struct grPura_GroundVars3 {
    /* +0 gp+C4 */ HSD_JObj* xC4[25];
    /* +64 gp+128 */ CmSubject* x128[25];
};

struct Randall {
    /* +0 gp+C4 */ s16 timer;
    /* +4 gp+C8 */ HSD_JObj* jobj;
};

struct ShyGuys {
    /* +0 gp+C4 */ s8 count;
    /* +1 gp+C5 */ s8 pattern;
    /* +4 gp+C8 */ int timer;
};

struct grShrineroute_GroundVars {
    /*  +0 gp+C4 */ u16 xC4;
    /*  +2 gp+C6 */ u16 xC6;
    /*  +4 gp+C8 */ u16 xC8;
    /*  +6 gp+CA */ u16 xCA;
    /*  +8 gp+CC */ u16 xCC;
    /*  +A gp+CE */ u16 xCE;
    /*  +C gp+D0 */ u16 xD0;
    u8 _pad[0xD4 - 0xD2];
    /* +10 gp+D4 */ HSD_GObj* xD4;
    /* +14 gp+D8 */ struct grShrineroute_GroundVars_platforms {
        /* +0 */ Vec3 offset;
        /* +C */ HSD_JObj* jobj;
    } platforms[3];
};

struct grShrineroute_GroundVars2 {
    /*  +0 gp+C4 */ HSD_GObj* xC4;
    /*  +4 gp+C8 */ HSD_LObj* xC8[20];
    /* +54 gp+118 */ u32 x118[20];
    /* +A4 gp+168 */ u32 x168;
    /* +A8 gp+16C */ HSD_LObj* x16C;
    /* +AC gp+170 */ HSD_LObj* x170;
};

struct grShrineroute_GroundVars3 {
    /*  +0 gp+C4 */ HSD_JObj* xC4;
    /*  +4 gp+C8 */ f32 xC8;
    /*  +8 gp+CC */ f32 xCC;
    /*  +C gp+D0 */ f32 xD0;
    /* +10 gp+D4 */ f32 xD4;
    /* +14 gp+D8 */ f32 xD8;
    /* +18 gp+DC */ f32 xDC;
    /* +1C gp+E0 */ f32 xE0;
    /* +20 gp+E4 */ HSD_JObj* xE4;
};

struct grNBa_BG_Vars {
    /* +0 gp+C4 */ int state;
    /* +4 gp+C8 */ int curr;
    /* +8 gp+CC */ int prev;
    /* +C gp+D0 */ int timer;
};

struct Last_GroundVars {
    /* +00 gp+C4    */ float xC4;
    /* +04 gp+C8    */ float xC8;
    /* +08 gp+CC    */ float xCC;
    /* +0C gp+D0    */ float xD0;
    /* +10 gp+D4    */ float xD4;
    /* +14 gp+D8    */ float xD8;
    /* +18 gp+DC    */ float xDC;
    /* +1C gp+E0    */ HSD_Generator* xE0;
};

struct grPushOn_GroundVars {
    /* +00 gp+C4 */ void* gobj;
    /* +04 gp+C8 */ HSD_LObj* lobjs[20];
    /* +54 gp+118 */ u32 lobj_flags[20];
    /* +A4 gp+168 */ s32 count;
    /* +A8 gp+16C */ HSD_LObj* point_light;
    /* +AC gp+170 */ HSD_LObj* spot_light;
};

struct ScrollVars {
    /* +00 gp+C4 */ u8 x0 : 1;
    /* +04 gp+C8 */ Vec3 x4;
    /* +10 gp+D4 */ Vec3 x10;
    /* +1C gp+E0 */ Vec3 x1C;
    /* +28 gp+EC */ HSD_GObj* anim_gobj;
    /* +2C gp+F0 */ HSD_JObj* int_jobj;
    /* +30 gp+F4 */ HSD_JObj* cam_jobj;
    /* +34 gp+F8 */ HSD_JObj* ctr_jobj;
    /* +38 gp+FC */ HSD_JObj* x38[3];
    /* +44 gp+108 */ HSD_JObj* x44;
};

struct grHomeRun_GroundVars {
    /* +00 gp+C4 */ HSD_GObj** parts;
    /* +04 gp+C8 */ HSD_GObj** back;
    /* +08 gp+CC */ HSD_Text* xCC;
    /* +0C gp+D0 */ HSD_JObj* xD0;
    /* +10 gp+D4 */ HSD_GObj* xD4;
    /* +14 gp+D8 */ HSD_GObj* bg_gobj[4];
    /* +24 gp+E8 */ struct grHomeRun_GroundVars_xE8_flags {
        u8 b0 : 1;
        u8 b1 : 1;
        u8 b2 : 1;
        u8 b3 : 1;
        u8 b4 : 1;
        u8 b5 : 1;
        u8 b6 : 1;
        u8 b7 : 1;
    } xE8_flags;
};

/// View used by the per-target Ground gobjs created by #grHomeRun_8021E500.
struct grHomeRun_GroundVars2 {
    /* +00 gp+C4 */ u16 xC4;
    /* +02 gp+C6 */ u16 xC6;
    /* +04 gp+C8 */ HSD_Text* xC8;
    /* +08 gp+CC */ HSD_JObj* xCC;
    /* +0C gp+D0 */ float xD0;
};

struct Map_Chikuwa {
    char pad_0[0x198];
};

struct Map_GroundVars {
    /*  +0 gp+C4:0  */ u32 xC4_b0 : 1;
    /*  +0 gp+C4:1  */ u32 xC4_b1 : 1;
    /*  +0 gp+C4:2  */ u32 xC4_b2_25 : 16;
    /*  +0 gp+C4:26 */ u32 xC4_b26 : 1;
    /*  +0 gp+C4:27 */ u32 xC4_b27 : 1;
    /*  +0 gp+C4:28 */ u32 xC4_b28 : 1;
    /*  +0 gp+C4:29 */ u32 xC4_b29 : 1;
    /*  +0 gp+C4:30 */ u32 xC4_b30 : 1;
    /*  +0 gp+C4:31 */ u32 xC4_b31 : 1;
    /*  +4 gp+C8    */ float xC8;
    /*  +8 gp+CC    */ Ground_GObj* lv_gobj[6];
    /* +20 gp+E4    */ float xE4;
    /* +24 gp+E8    */ float xE8;
    /* +28 gp+EC    */ float xEC;
    /* +2C gp+F0    */ float xF0;
    /* +30 gp+F4    */ float xF4;
    /* +34 gp+F8    */ float xF8;
    /* +38 gp+FC    */ float xFC;
    /* +3C gp+100   */ float x100;
    /* +40 gp+104   */ float x104;
    /* +44 gp+108   */ HSD_GObj* symbol[6];
    /* +5C gp+120   */ char pad_5C[0x10];
    /* +6C gp+130   */ struct Map_Chikuwa* chikuwa;
    /* +70 gp+134   */ struct Map_VanishEntry* vanish;
    /* +74 gp+138   */ char pad_64[0x140 - 0x74];
};

struct grOldYoshi_Cloud {
    u32 xC4_0123 : 4;
    u32 xC4_4 : 1;
    u32 xC4_567 : 8;
    HSD_JObj* xC8;
    float xCC;
    float xD0;
    float xD4;
};

struct grOldYoshi_Cloud_GroundVars {
    struct grOldYoshi_Cloud cloud[3];
};

struct grOldYoshi_Guest_GroundVars {
    s16 xC4;
    s16 xC6;
};

struct Ground {
    int x0;         // 0x0
    HSD_GObj* gobj; // 0x4
    HSD_GObjEvent x8_callback;
    HSD_GObjEvent xC_callback;
    struct Ground_x10_flags {
        u8 b0 : 1;
        u8 b1 : 1;
        u8 b2 : 1;
        u8 b3 : 1;
        u8 b4 : 1;
        u8 b5 : 1;
        u8 b6 : 1;
        u8 b7 : 1;
    } x10_flags;
    struct Ground_x11_flags {
        u8 b012 : 3;
        u8 b3 : 1;
        u8 b4 : 1;
        u8 b5 : 1;
        u8 b6 : 1;
        u8 b7 : 1;
    } x11_flags;

    GrKind map_id; // 0x14
    HSD_GObj* x18; // 0x18
    HSD_GObjEvent x1C_callback;
    int x20[8];
    ColorOverlay color_overlay; // 0x40
    f32 xC0;

    /**
     * Union of Ground object subtypes
     *
     * A Ground object can be one of multiple subtypes. The toplevel Ground
     * object for the stage itself is a generic type, but uses different
     * subtypes for various stage hazards, graphics effects, backgrounds,
     * etc. used by the stage.
     *
     * Each index in a stage's StageCallbacks array may use a different
     * subtype of Ground object - but each callback in a single
     * StageCallbacks struct should operate on the same subtype.
     *
     * This is known from assert statements to contain at least the
     * following members:
     * - map
     *   - A generic member used for multiple stages - used in in Onett,
     *     RCruise, Home Run Contest, and more. Grep for `gp->u.map`
     *     to see lots of assert statements using it.
     * - scroll
     *   - Used for Rainbow Cruise
     * - car, carnull
     *   - Used in Big Blue
     */
    union GroundVars {
        struct grArwing_GroundVars arwing;
        struct grBigBlue_GroundVars bigblue;
        struct grBigBlueRoute_GroundVars2 bigblueroute2;
        struct grCastle_GroundVars castle;
        struct grCastle_GroundVars1 castle1;
        struct grCastle_GroundVars2 castle2;
        struct grCastle_GroundVars3 castle3;
        struct grCastle_GroundVars4 castle4;
        struct grCastle_GroundVars5 castle5;
        struct grCastle_GroundVars6 castle6;
        struct grCastle_GroundVars7 castle7;
        struct grCastle_GroundVars8 castle8;
        struct grCastle_GroundVars9 castle9;
        struct grCastle_GroundVars10 castle10;
        struct grCastle_GroundVars11 castle11;
        struct grCastle_GroundVars12 castle12;
        struct grCorneria_GroundVars corneria;
        struct grCorneria_GroundVars2 corneria2;
        struct grGreatBay_GroundVars greatbay;
        struct grGreatBay_GroundVars2 greatbay2;
        struct grGreatBay_GroundVars3 greatbay3;
        struct grGreatBay_GroundVars4 greatbay4;
        struct grFigureGet_GroundVars figureget;
        struct GroundVars_flatzone flatzone;
        struct GroundVars_flatzone2 flatzone2;
        struct GroundVars_flatzone3 flatzone3;
        struct grFourside_GroundVars fourside;
        struct grFourside_CraneVars foursideCrane;
        struct grFourside_UfoVars foursideUfo;
        struct grFourside_GroundVars2 fourside2;
        struct grGreens_GroundVars greens;
        struct grGreens_GroundVars2 greens2;
        struct grGarden_GroundVars garden;
        struct grGarden_GroundVars2 garden2;
        struct grIceMt_GroundVars icemt;
        struct grIceMt_GObj1_GroundVars icemt1;
        struct grIceMt_BG_GroundVars icemt_bg;
        struct grIceMt_GObj9_GroundVars icemt9;
        struct grIceMt_GObj10_GroundVars icemt10;
        struct grInishie1_GroundVars inishie1;
        struct grInishie1_GroundVars2 inishie12;
        struct grInishie1_GroundVars3 inishie13;
        struct grInishie2_GroundVars inishie2;
        struct grInishie2_GroundVars2 inishie22;
        struct grInishie2_GroundVars3 inishie23;

        /**
         * Japanese for "barrel," from #grKongo_801D828C and
         * #grOldKongo_802105C8 asserts.
         * @alias{oldkongo}
         */
        struct grOldKongo_GroundVars taru;

        struct grOldPupupu_GroundVars oldpupupu;
        struct grOldPupupu_GroundVars2 oldpupupu2;
        struct grOldYoshi_Cloud_GroundVars oldyoshicloud;
        struct grOldYoshi_Guest_GroundVars oldyoshiguest;
        struct GroundVars_izumi izumi;
        struct GroundVars_izumi2 izumi2;
        struct GroundVars_izumi3 izumi3;
        struct grKinokoRoute_GroundVars kinokoroute;
        struct grKinokoRoute_GroundVars2 kinokoroute2;
        struct grKongo_GroundVars kongo;
        struct grKongo_GroundVars2 kongo2;
        struct grKongo_GroundVars3 kongo3;
        struct grKraid_GroundVars kraid;
        struct grKraid_GroundVars2 kraid2;
        struct grMuteCity_GroundVars mutecity;
        struct grMuteCity_GroundVars2 mutecity2;
        struct grOnett_GroundVars onett;
        struct grOnett_Building_GroundVars onett_building;
        struct grOnett_Car_GroundVars onettcar;
        struct grPura_GroundVars pura;
        struct grPura_GroundVars2 pura2;
        struct grPura_GroundVars3 pura3;
        struct grRCruise_GroundVars rcruise;
        struct grRCruise_GroundVars2 rcruise2;
        struct grShrineroute_GroundVars shrineroute;
        struct grShrineroute_GroundVars2 shrineroute2;
        struct grShrineroute_GroundVars3 shrineroute3;
        struct grSmashTaunt_GroundVars smashtaunt;
        struct grStarFox_GroundVars starfox;
        struct GroundVars_unk unk;
        struct grHomeRun_GroundVars homerun;
        struct grHomeRun_GroundVars2 homerun2;
        struct grVenom_Platform_GroundVars venom_platform;
        struct grVenom_GroundVars venom;
        struct grVenom_GroundVars2 venom2;
        struct grYorster_GroundVars yorster;
        struct grZebes_GroundVars zebes;
        struct grZebes_GroundVars2 zebes2;
        struct grZebes_GroundVars3 zebes3;
        struct grZebes_GroundVars4 zebes4;
        struct grZebes_GroundVars5 zebes5;
        struct grStadium_GroundVars stadium;
        struct grStadium_type9_GroundVars stadium9;
        struct grStadium_Display display; ///< Pokemon Stadium jumbotron
        struct Randall randall;
        struct ShyGuys shyguys;
        struct grNBa_BG_Vars battle_bg;
        struct Last_GroundVars last;
        struct Map_GroundVars map;
        struct grPushOn_GroundVars pushon;
        struct ScrollVars scroll;
        struct grBigBlueRoute_GroundVars car;
        /// Legacy spellings retained for stringified assertion text.
        struct GroundVars_carnull {
            /*  +0 gp+C4 */ u32 xC4;
            /*  +4 gp+C8 */ HSD_JObj** coll_jobj;
            /*  +8 gp+CC */ u8* rank;
        } carnull;
    } u;
};
ASSERT_SIZE(union GroundVars, 0x140);
ASSERT_SIZE(struct Ground, 0x204);

/**
 * One row of #GroundParam::stage_params, describing a single #StKind. An
 * archive carries one row per #StKind built on its ground; ground.c calls
 * these rows stage params and sources them from @c StageParam.csv /
 * @c StageItem.csv (@c stdata.c).
 */
struct DISC_STRUCT StageParam {
    /// The #StKind this row describes; ground.c lists it as @c stageid.
    StKind stkind;
    s32 x4;
    s32 x8;
    u32 xC;
    u32 x10;
    s16 x14;
    s16 x16;
    s16 x18;
    /// Read as `((s16*) param)[0xD + j]` by Ground_801C28CC; an s16 array
    /// rather than padding. Same 74 bytes either way.
    s16 x1A[(0x64 - 0x1A) / 2];
};
DISC_ASSERT_SIZE(struct StageParam, 0x64);

/**
 * The stage archive's @c grGroundParam public symbol, reached through
 * #StageInfo::param; see #grDatFiles_801C6038.
 *
 * @todo Most fields are still unidentified.
 */
struct DISC_STRUCT GroundParam {
    float y;
    s16 x4;
    u8 x6_pad[2];
    s16 x8;
    s16 xA;
    s32 xC;
    s32 x10;
    s32 x14;
    f32 x18;
    f32 x1C, x20, x24, x28;
    u8 x2C_pad[0x2E - 0x2C];
    s16 x2E;
    s32 x30;
    s32 x34;
    s32 x38;
    f32 x3C, x40, x44, x48;
    s32 x4C_fixed_cam;
    f32 x50, x54, x58, x5C, x60, x64;
    s16 x68;
    /// Read as `((s16*) param)[0x35 + j]` by Ground_801C28CC, i.e. this is an
    /// array of s16, not padding. Same 70 bytes either way.
    s16 x6A[(0xB0 - 0x6A) / 2];
    /**
     * One row per #StKind this ground serves, looked up by
     * #StageParam::stkind.
     */
    DISC_PTR(StageParam) stage_params;
    s32 stage_param_count;
    GXColor xB8;
    GXColor xBC;
    GXColor xC0;
    GXColor xC4;
    GXColor xC8;
    GXColor xCC;
    GXColor xD0;
    GXColor xD4;
    GXColor xD8;
};
DISC_ASSERT_SIZE(struct GroundParam, 0xDC);

struct DISC_STRUCT UnkStageDatInternal {
    u8 x0_fill[0x4];
    u32 unk4; // flags
};
DISC_ASSERT_SIZE(struct UnkStageDatInternal, 8);

/* One @c map_gobj model group of the archive's @c map_head. */
struct DISC_STRUCT UnkStageDat_x8_t {
    /*  +0 */ DISC_PTR(struct HSD_Joint) unk0;
    /*  +4 */ DISC_PTR(DiscU32) unk4; /* HSD_AnimJoint*[] */
    /*  +8 */ DISC_PTR(DiscU32) unk8; /* HSD_MatAnimJoint*[] */
    /*  +C */ DISC_PTR(DiscU32) unkC; /* HSD_ShapeAnimJoint*[] */
    /* +10 */ DISC_PTR(HSD_CameraDescPerspective) x10;
    /* +14 */ DISC_PTR(void) x14;
    /* +18 */ DISC_PTR(DiscU32) x18; /* LightList*[] */
    /* +1C */ DISC_PTR(HSD_FogDesc) x1C;
    /* +20 */ DISC_PTR(GrJoint) unk20;
    /* +24 */ s32 unk24; // size of unk20 array
    /* +28 */ DISC_PTR(void) x28;
    /* +2C */ DISC_PTR(DiscS16) x2C;
    /* +30 */ int x30;
};
DISC_ASSERT_SIZE(struct UnkStageDat_x8_t, 0x34);

struct DISC_STRUCT GroundShadowEntry {
    DISC_PTR(HSD_LightAnim) unk0;
    u8 flag : 1;
};
DISC_ASSERT_SIZE(struct GroundShadowEntry, 8);

/* map_head::unk0 entry: maps a model group's joints to StageInfo::x280
 * slots via (joint index, slot) s16 pairs. */
struct DISC_STRUCT MapJointRemapEntry {
    /* +0 */ DISC_PTR(struct HSD_Joint) joint;
    /* +4 */ DISC_PTR(DiscS16) pairs; /* s16[pair_count][2] */
    /* +8 */ s32 pair_count;
};
DISC_ASSERT_SIZE(struct MapJointRemapEntry, 0xC);

/* The archive's @c map_head public symbol. */
struct DISC_STRUCT UnkStageDat {
    DISC_PTR(struct MapJointRemapEntry) unk0;
    s32 unk4;

    DISC_PTR(struct UnkStageDat_x8_t) unk8; // Suspect this may not be a
                                             // consistent type based on
                                             // un_802FD708 callers
    s32 unkC;

    DISC_PTR(DiscU32) unk10; /* HSD_Spline*[] */
    s32 unk14;

    DISC_PTR(void) unk18; /* LightOverrideEntry[] (ground.c) */
    s32 unk1C;

    DISC_PTR(struct GroundShadowEntry) unk20;
    s32 unk24;

    DISC_PTR(DiscU32) unk28; /* UnkStageDatInternal*[] */
    s32 unk2C; // size
};
DISC_ASSERT_SIZE(struct UnkStageDat, 0x30);
/* &map_head->unk8[i], resolving the disc pointer slot. */
#define MAP_GOBJ_DESC(dat, i) (&DP(struct UnkStageDat_x8_t, (dat)->unk8)[i])

struct UnkArchiveStruct {
    HSD_Archive* unk0;
    UnkStageDat* unk4; // symbols?
    u32 unk8;
};

struct grZebesRoute_LightData {
    Vec3 player_pos;
    Vec3 spot_pos;
    Vec3 spot_interest;
    Vec3 upper_point_pos;
    Vec3 lower_point_pos;
};

typedef struct {
    u8 b0 : 1;
    u8 b1 : 1;
    u8 b2_5 : 4;
    u8 b6 : 1;
    u8 b7 : 1;
} RouteEntryFlags;

typedef struct {
    RouteEntryFlags flags;
    u8 pad_1[3];
    f32 x4;
    f32 x8;
    f32 xC;
    f32 x10;
    f32 x14;
    f32 x18;
    f32 x1C;
    f32 x20;
    f32 x24;
    void* x28;
} RouteEntry;

struct DISC_STRUCT grFigureGet_YakumonoParam {
    s32 x0;
    s32 x4;
    s32 x8;
    f32 xC;
    f32 x10;
    f32 x14;
};
DISC_ASSERT_SIZE(struct grFigureGet_YakumonoParam, 0x18);

struct DISC_STRUCT grGreatBay_YakumonoParam {
    /* 0x00 */ s16 moon_fall_wait_a;
    /* 0x02 */ s16 moon_fall_wait_b;
    /* 0x04 */ f32 floatfloor_landing_rate;
    /* 0x08 */ f32 floatfloor_slant_mul;
    /* 0x0C */ f32 floatfloor_slant_add;
    /* 0x10 */ f32 floatfloor_slant_limit;
    /* 0x14 */ f32 floatfloor_slant_rate;
    /* 0x18 */ f32 floatfloor_slant_reb_rate;
    /* 0x1C */ f32 floatfloor_slide_mul;
    /* 0x20 */ f32 floatfloor_slide_add;
    /* 0x24 */ f32 floatfloor_slide_limit;
    /* 0x28 */ f32 floatfloor_slide_rate;
    /* 0x2C */ f32 floatfloor_slide_reb_rate;
    /* 0x30 */ f32 floatfloor_down_mul;
    /* 0x34 */ f32 floatfloor_down_add;
    /* 0x38 */ f32 floatfloor_down_limit;
    /* 0x3C */ f32 floatfloor_down_up_rate;
    /* 0x40 */ f32 floatfloor_down_down_rate;
    /* 0x44 */ s16 kame_wait_frame_a;
    /* 0x46 */ s16 kame_wait_frame_b;
    /* 0x48 */ s16 kame_rebirth_frame_a;
    /* 0x4A */ s16 kame_rebirth_frame_b;
    /* 0x4C */ f32 kame_x;
    /* 0x50 */ f32 kame_y;
    /* 0x54 */ f32 kame_x_offset_init;
    /* 0x58 */ f32 kame_x_lr_offset_a;
    /* 0x5C */ f32 kame_x_lr_offset_b;
    /* 0x60 */ f32 kame_x_fb_offset_a;
    /* 0x64 */ f32 kame_x_fb_offset_b;
    /* 0x68 */ f32 kame_scale;
    /* 0x6C */ f32 kame_ud_scale;
    /* 0x70 */ s16 kame_dir_prob[4];
    /* 0x78 */ f32 kame_item_prob;
    struct DISC_STRUCT grGreatBay_YakumonoParam_Item {
        s16 kind;
        s16 weight;
    } items[10];
};
DISC_ASSERT_SIZE(struct grGreatBay_YakumonoParam, 0xA4);

struct DISC_STRUCT grHeal_YakumonoParam {
    s32 x0;
    s32 x4;
};
DISC_ASSERT_SIZE(struct grHeal_YakumonoParam, 8);

struct DISC_STRUCT grKinokoRoute_YakumonoParam {
    int x0;
    /// Indexed by enemy spawn point, from 0x20
    grZakoGenerator_SpawnDesc spawn_descs[] DAT_EXTENT;
};
DISC_ASSERT_SIZE(struct grKinokoRoute_YakumonoParam, 4);

/// Color animation scripts, played by #grMaterial_801C9604.
struct DISC_STRUCT grLast_YakumonoParam {
    DISC_PTR(union ColorOverlay_x8_t) x0
        DAT_SCRIPT(colAnimCommandLength(_command));
    DISC_PTR(union ColorOverlay_x8_t) x4
        DAT_SCRIPT(colAnimCommandLength(_command));
    DISC_PTR(union ColorOverlay_x8_t) x8
        DAT_SCRIPT(colAnimCommandLength(_command));
    DISC_PTR(union ColorOverlay_x8_t) xC
        DAT_SCRIPT(colAnimCommandLength(_command));
};
DISC_ASSERT_SIZE(struct grLast_YakumonoParam, 0x10);

struct DISC_STRUCT grOldYoshi_YakumonoParam {
    s16 x0;
    s16 x2;
    float x4;
    float x8;
    float xC;
    s16 x10;
    s16 x12;
    s16 x14;
    s16 x16;
    s16 x18;
};
DISC_ASSERT_SIZE(struct grOldYoshi_YakumonoParam, 0x1C);

/// Onett stage yakumono parameters
struct DISC_STRUCT grOnett_YakumonoParam {
    /* 0x00 */ f32 awning_initial;
    /* 0x04 */ f32 max_velocity;
    /* 0x08 */ f32 vel_threshold;
    /* 0x0C */ f32 pos_threshold;
    /* 0x10 */ f32 damping;
    /* 0x14 */ f32 spring_force;
    /* 0x18 */ f32 spring_constant;
    /* 0x1C */ f32 max_displacement;
    /* 0x20 */ f32 awning_delta;
    /* 0x24 */ f32 x24;
    /* 0x28 */ f32 x28;
    /* 0x2C */ f32 x2C;
    /* 0x30 */ f32 x30;
    /* 0x34 */ f32 x34;
    /* 0x38 */ f32 x38;
    /* 0x3C */ f32 x3C;
    /* 0x40 */ f32 x40;
    /* 0x44 */ f32 x44;
    /* 0x48 */ f32 x48;
    /* 0x4C */ f32 x4C;
    /* 0x50 */ f32 x50;
    /* 0x54 */ f32 x54;
    /* 0x58 */ f32 x58;
    /* 0x5C */ f32 x5C;
    /* 0x60 */ f32 x60;
    /* 0x64 */ f32 x64;
};
DISC_ASSERT_SIZE(struct grOnett_YakumonoParam, 0x68);

struct DISC_STRUCT grPStadium_YakumonoParam {
    int x0;
    int x4;
    int x8;
    int xC;
    int x10;
    int x14;
    int x18;
    u8 r, g, b, a;
    u32 x20;
    u32 x24;
    u32 x28;
    u32 x2C;
    u32 x30;
    u32 x34;
    u32 x38;
    u32 x3C;
    u32 x40;
    u32 x44;
    s16 x48;
    s16 x4A;
    s16 x4C;
    s16 x4E;
    s16 x50;
    s16 pad_52;
};
DISC_ASSERT_SIZE(struct grPStadium_YakumonoParam, 0x54);

struct DISC_STRUCT grYorster_YakumonoParam {
    f32 x00;
    f32 x04;
    f32 x08;
    f32 x0C;
    s32 x10;
    s32 x14;
    s32 x18;
    s32 x1C;
};
DISC_ASSERT_SIZE(struct grYorster_YakumonoParam, 0x20);

#endif
