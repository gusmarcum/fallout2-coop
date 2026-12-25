#ifndef PROTO_H
#define PROTO_H

#include "db.h"
#include "message.h"
#include "obj_types.h"
#include "platform_compat.h"
#include "proto_types.h"

namespace fallout {

enum ItemDataMember : int {
    ITEM_DATA_MEMBER_PID = 0,
    ITEM_DATA_MEMBER_NAME = 1,
    ITEM_DATA_MEMBER_DESCRIPTION = 2,
    ITEM_DATA_MEMBER_FID = 3,
    ITEM_DATA_MEMBER_LIGHT_DISTANCE = 4,
    ITEM_DATA_MEMBER_LIGHT_INTENSITY = 5,
    ITEM_DATA_MEMBER_FLAGS = 6,
    ITEM_DATA_MEMBER_EXTENDED_FLAGS = 7,
    ITEM_DATA_MEMBER_SID = 8,
    ITEM_DATA_MEMBER_TYPE = 9,
    ITEM_DATA_MEMBER_MATERIAL = 11,
    ITEM_DATA_MEMBER_SIZE = 12,
    ITEM_DATA_MEMBER_WEIGHT = 13,
    ITEM_DATA_MEMBER_COST = 14,
    ITEM_DATA_MEMBER_INVENTORY_FID = 15,
    ITEM_DATA_MEMBER_WEAPON_RANGE = 555,
};

enum CritterDataMember : int {
    CRITTER_DATA_MEMBER_PID = 0,
    CRITTER_DATA_MEMBER_NAME = 1,
    CRITTER_DATA_MEMBER_DESCRIPTION = 2,
    CRITTER_DATA_MEMBER_FID = 3,
    CRITTER_DATA_MEMBER_LIGHT_DISTANCE = 4,
    CRITTER_DATA_MEMBER_LIGHT_INTENSITY = 5,
    CRITTER_DATA_MEMBER_FLAGS = 6,
    CRITTER_DATA_MEMBER_EXTENDED_FLAGS = 7,
    CRITTER_DATA_MEMBER_SID = 8,
    CRITTER_DATA_MEMBER_DATA = 9,
    CRITTER_DATA_MEMBER_HEAD_FID = 10,
    CRITTER_DATA_MEMBER_BODY_TYPE = 11,
};

enum SceneryDataMember : int {
    SCENERY_DATA_MEMBER_PID = 0,
    SCENERY_DATA_MEMBER_NAME = 1,
    SCENERY_DATA_MEMBER_DESCRIPTION = 2,
    SCENERY_DATA_MEMBER_FID = 3,
    SCENERY_DATA_MEMBER_LIGHT_DISTANCE = 4,
    SCENERY_DATA_MEMBER_LIGHT_INTENSITY = 5,
    SCENERY_DATA_MEMBER_FLAGS = 6,
    SCENERY_DATA_MEMBER_EXTENDED_FLAGS = 7,
    SCENERY_DATA_MEMBER_SID = 8,
    SCENERY_DATA_MEMBER_TYPE = 9,
    SCENERY_DATA_MEMBER_DATA = 10,
    SCENERY_DATA_MEMBER_MATERIAL = 11,
};

enum WallDataMember : int {
    WALL_DATA_MEMBER_PID = 0,
    WALL_DATA_MEMBER_NAME = 1,
    WALL_DATA_MEMBER_DESCRIPTION = 2,
    WALL_DATA_MEMBER_FID = 3,
    WALL_DATA_MEMBER_LIGHT_DISTANCE = 4,
    WALL_DATA_MEMBER_LIGHT_INTENSITY = 5,
    WALL_DATA_MEMBER_FLAGS = 6,
    WALL_DATA_MEMBER_EXTENDED_FLAGS = 7,
    WALL_DATA_MEMBER_SID = 8,
    WALL_DATA_MEMBER_MATERIAL = 9,
};

enum MiscDataMember : int {
    MISC_DATA_MEMBER_PID = 0,
    MISC_DATA_MEMBER_NAME = 1,
    MISC_DATA_MEMBER_DESCRIPTION = 2,
    MISC_DATA_MEMBER_FID = 3,
    MISC_DATA_MEMBER_LIGHT_DISTANCE = 4,
    MISC_DATA_MEMBER_LIGHT_INTENSITY = 5,
    MISC_DATA_MEMBER_FLAGS = 6,
    MISC_DATA_MEMBER_EXTENDED_FLAGS = 7,
};

enum ProtoDataMemberType : int {
    PROTO_DATA_MEMBER_TYPE_INVALID = -1,
    PROTO_DATA_MEMBER_TYPE_INT = 1,
    PROTO_DATA_MEMBER_TYPE_STRING = 2,
};

typedef union ProtoDataMemberValue {
    int integerValue;
    char* stringValue;
} ProtoDataMemberValue;

extern char _cd_path_base[COMPAT_MAX_PATH];

extern MessageList gProtoMessageList;
extern char* _proto_none_str;
extern char* gItemTypeNames[ITEM_TYPE_COUNT];

void proto_make_path(char* path, const ProtoId& protoId);
int _proto_list_str(const ProtoId& protoId, char* proto_path);
size_t proto_size(ObjectType type);
bool _proto_action_can_use(const ProtoId& protoId);
bool _proto_action_can_use_on(const ProtoId& protoId);
bool _proto_action_can_talk_to(const ProtoId& protoId);
int _proto_action_can_pickup(const ProtoId& protoId);
char* protoGetName(const ProtoId& protoId);
char* protoGetDescription(const ProtoId& protoId);

// Copy the host's sheet into every extra player actor's row, so an actor
// carrying pid kPlayerActorPidBase+slot resolves to its own CritterProto
// (PLAYER_SHEET_DESIGN.md stage 2). Must run before any extra is spawned or
// blob-loaded; harmless and unreachable when no extras exist.
void protoPlayerActorSheetsSeed();
// ONE slot (1..kMaxPlayerActors-1), for spawn-at-login. The bulk seeder above
// must NOT run once players are live â€” it resets every extra's sheet to the
// host's (ACCOUNT_IDENTITY_DESIGN.md trap 1).
void protoPlayerActorSheetSeedSlot(int slot);

// Skills + base/bonus SPECIAL for one actor (PLAYER_SHEET_DESIGN.md Â§5). Slot 0
// is gDudeProto. Seed the rows BEFORE reading â€” only critter.data is on the
// wire; see the definition.
int protoPlayerActorRowWrite(File* stream, int slot);
int protoPlayerActorRowRead(File* stream, int slot);
int proto_item_init(Proto* proto, const ProtoId& protoId);
int proto_item_subdata_init(Proto* proto, ItemType type);
int proto_critter_init(Proto* proto, const ProtoId& protoId);
void objectDataReset(Object* obj);
int objectDataRead(Object* obj, File* stream);
int objectDataWrite(Object* obj, File* stream);
int _proto_update_init(Object* obj);
int _proto_dude_update_gender();
// Co-op: re-derive all registered players' native (unarmored) vault-suit look,
// including slot 0 regardless of which actor is currently scoped as gDude.
// Idempotent derive from (MOVIE_VSUIT world flag, per-actor gender, armor state);
// drive it from the baseline choke so every rebuild carries the right fid.
void protoPlayerActorsUpdateLook();
// The art number of `actor`'s UNARMORED body: the world's native look (tribal until the
// vault suit movie has been seen) in the actor's OWN gender. For putting a player back
// into their bare body when armor comes off: the dude proto (0x1000000) and
// _art_vault_guy_num both answer for the HOST, so every path that read them dressed a
// second player in the host's gender (GitHub issue 28, bugs/070).
int protoPlayerActorBareFrmId(Object* actor);
int _proto_dude_init(const char* path);
int proto_scenery_init(Proto* proto, const ProtoId& protoId);
int proto_scenery_subdata_init(Proto* proto, SceneryType type);
int proto_wall_init(Proto* proto, const ProtoId& protoId);
int proto_tile_init(Proto* proto, const ProtoId& protoId);
int proto_misc_init(Proto* proto, const ProtoId& protoId);
int proto_copy_proto(const ProtoId& srcProtoId, const ProtoId& dstProtoId);
bool proto_is_subtype(Proto* proto, int subtype);
ProtoDataMemberType protoGetItemDataMember(Proto* proto, ItemDataMember member, ProtoDataMemberValue* value);
ProtoDataMemberType protoGetCritterDataMember(Proto* proto, CritterDataMember member, ProtoDataMemberValue* value);
ProtoDataMemberType protoGetSceneryDataMember(Proto* proto, SceneryDataMember member, ProtoDataMemberValue* value);
ProtoDataMemberType protoGetWallDataMember(Proto* proto, WallDataMember member, ProtoDataMemberValue* value);
ProtoDataMemberType protoGetMiscDataMember(Proto* proto, MiscDataMember member, ProtoDataMemberValue* value);
int protoInit();
void protoReset();
void protoExit();
int protoSaveProtoId(const ProtoId& protoId);
int proto_new(ProtoId& protoId, ObjectType type);
void _proto_remove_all();
int protoGetProto(const ProtoId& protoId, Proto** protoPtr);
int _ResetPlayer();
int proto_max_id(ObjectType type);

constexpr inline bool isExitGridProtoId(const ProtoId& protoId)
{
    return protoId.pid() >= ProtoId(MiscProtoTypeId::FirstExitGrid).pid() && protoId.pid() <= ProtoId(MiscProtoTypeId::LastExitGrid).pid();
}

} // namespace fallout

#endif /* PROTO_H */
