#ifndef PARTY_MEMBER_H
#define PARTY_MEMBER_H

#include <vector>

#include "pipboy.h" // PipboyRestDuration
#include "config.h"
#include "db.h"
#include "enums.h"
#include "obj_types.h"
#include "perk_defs.h"
#include "proto_types.h"

namespace fallout {

constexpr int kPartyMemberLookupByName = 0;

extern int gPartyMemberDescriptionsLength;
extern std::vector<ProtoId> gPartyMemberProtoIds;

// Ledger H-42: the rest-intent decoder takes PipboyRestDuration (pipboy.h).

// Ledger H-40: outcome of one rest-sim clock step.
typedef enum RestSimTickResult {
    REST_SIM_TICK_ADVANCED,
    REST_SIM_TICK_EVENT,
    REST_SIM_TICK_QUIT,
} RestSimTickResult;

int partyMembersParseConfig(Config* config, bool reindex = false);
int partyMembersInit();
void partyMembersReset();
void partyMembersExit();
int partyMemberAdd(Object* object);
int partyMemberRemove(Object* object);
int _partyMemberPrepSave();
int _partyMemberUnPrepSave();
int partyMembersSave(File* stream);
int _partyMemberPrepLoad();
int _partyMemberRecoverLoad();
// Server, after a save was loaded: what players 2 and up carry gets the scripts back that
// worlds saved before 2.0.2 lost.
void partyOtherPlayersRepairItemScripts();
int partyMembersLoad(File* stream);
void _partyMemberClear();
int _partyMemberSyncPosition();
// Co-op (bugs/067). Name the ONE player whose change of floor the next sync is for, so only
// their own companions go with them; nullptr = everybody arrived somewhere, place them all.
void partyMemberSyncSetMover(Object* mover);
// Who recruited whom, for the co-op save appendix: a count, then (object id, owner slot).
int partyMemberOwnersSave(File* stream);
int partyMemberOwnersLoad(File* stream);
int partyMemberOwnerSlot(Object* member);
void partyMemberSetOwnerSlot(Object* member, int ownerSlot);
// Co-op: the player this member follows (its recruiter when reachable, else the
// nearest live player on its elevation, else gDude). gDude in single-player.
Object* partyMemberLeader(Object* member);
int partyMemberCount(); // list length incl. the dude at index 0
Object* partyMemberAt(int index);
int _partyMemberRestingHeal(int hours);
void restHealReset();
void restHealSetMinutes(int minutes);
bool restHealCheck(int minutes);
bool restHealApply();
void restSimPacing(int hours, int minutes, double* minutesPhaseFrames, double* hoursPhaseFrames);
int restSimMinutesTick(unsigned int startTime, int frame, double frameCount, int minutes);
void restSimMinutesFinish(unsigned int startTime, int minutes);
int restSimHoursTick(unsigned int startTime, int frame, double frameCount, int hours);
void restSimHoursFinish(unsigned int startTime, int hours);
bool restSimOverdueEvents();
int restUntilHealedDuration();
void restUntilHourDuration(int* hours, int* minutes, int wakeUpHour);
void restOptionDecode(int option, int* hours, int* minutes, int* kind);
Object* partyMemberFindByProtoId(const ProtoId& protoId);
bool _isPotentialPartyMember(Object* object);
bool objectIsPartyMember(Object* object);
bool partyMemberUsesSharedStats(Object* object);
bool partyMemberProtoIdCanEquipArmor(const ProtoId& protoId);
// ►► COMPANIONS ONLY, and it must stay that way: scripts REFUSE ENTRY on this number
// ("leave some of your friends outside"), so counting player actors here walls a co-op
// party out of Vault City, the Sierra doors and every escort gate. See the body.
int _getPartyMemberCount();
// How many of us are actually standing here — companions plus every online living
// player. For sizing and offering things, NEVER for gating them.
int partyGroupSize();
bool partyHasRecruitedMembers();
int _partyMemberPrepItemSaveAll();
int partyMemberGetCurrentLevel(Object* object);
Skill partyMemberGetBestSkill(Object* object);
// ►► THE PARTY-SKILL READERS, WIDENED FOR CO-OP (party_member.cc has the why).
//
// Extra player actors are deliberately NOT in gPartyMembers — that list is saved,
// levelled, position-synced and garbage-collected as COMPANIONS, and one of its
// maintenance passes destroys objects. So "how good is the party at X" widens its
// CANDIDATE SET here instead of the registry growing.
//
// Two scopes, because the acts differ:
//   * `actor`-taking form = a SOLO act (a trade, a skill use). Companions plus THAT
//     player. Another player standing nearby does not haggle for you (owner ruling
//     2026-07-25: "BARTER is solo trade only; player barters -> his skill is taken
//     into consideration").
//   * no-actor form = a GROUP act (travelling, avoiding an encounter). Companions
//     plus every ONLINE, LIVING player actor.
// With one player both collapse to vanilla: slot 0 IS gPartyMembers[0].
Object* partyMemberGetBestInSkill(Skill skill, Object* actor = nullptr);
int partyGetBestSkillValue(Skill skill);
int partyGetBestPerkRank(Perk perk);
int partyGetBestSkillValueFor(Skill skill, Object* actor);
// The player actor holding the highest value of `skill` among online living players,
// or nullptr. For crediting a group roll to whoever actually carried it.
Object* partyGetBestSkillPlayerActor(Skill skill);
void _partyMemberSaveProtos();
bool partyMemberSupportsDisposition(Object* object, Disposition disposition);
bool partyMemberSupportsAreaAttackMode(Object* object, AreaAttackMode areaAttackMode);
bool partyMemberSupportsRunAwayMode(Object* object, RunAwayMode runAwayMode);
bool partyMemberSupportsBestWeapon(Object* object, BestWeapon bestWeapon);
bool partyMemberSupportsDistance(Object* object, DistanceMode distanceMode);
bool partyMemberSupportsAttackWho(Object* object, AttackWho attackWho);
bool partyMemberSupportsChemUse(Object* object, ChemUse chemUse);
int _partyMemberIncLevels();
bool partyMemberEngineLevelUpEnabled();
void partyMemberSetEngineLevelUpEnabled(bool enabled);
bool partyIsAnyoneCanBeHealedByRest();
int partyGetMaxWoundToHealByRest();
int partyMemberGetNpcLevel(int pid, const char* name = nullptr);
int partyMemberIncNpcLevel(int pid, const char* name = nullptr);
std::vector<Object*> get_all_party_members_objects(bool include_hidden);

} // namespace fallout

#endif /* PARTY_MEMBER_H */
