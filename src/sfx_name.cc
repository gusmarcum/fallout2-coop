#include <stdio.h>
#include <string.h>

// animation.h is included for the ANIM_* enum only (no client symbol is named
// here) — the same way core TUs like combat_ai.cc/actions.cc already use it.
#include "animation.h"
#include "art.h"
#include "combat.h"
#include "game_sound.h"
#include "item.h"
#include "object.h"
#include "platform_compat.h"
#include "proto.h"

namespace fallout {

// The sfx NAME BUILDERS, split out of the client's game_sound.cc playback TU
// ([[p5-cut-list]] tail, category C "relocate": the same H4 art lesson —
// when the closure of a scoped facade is already core-resident, move the whole
// family rather than build a seam).
//
// These six functions are pure string composition over proto/art metadata
// (artCopyFileName/_art_get_code, protoGetProto, weaponGetSoundId/DamageType,
// compat_strupr) — every one of those is resident in f2_core, and none of this
// touches SDL, the audio device, or a window. Only the *playing* of the named
// file is presentation.
//
// They MUST live in core rather than become no-op stubs: the sfx_build_*_name
// script opcodes (interpreter_extra.cc) do `strcpy(dst, sfxBuildXName(...))`,
// so a stub returning nullptr is a crash, and one returning "" would silently
// feed scripts a wrong name. The server composes the real name and hands it to
// clients to play (a future NetworkPresenter sfx event).

// 0x518E60
static constexpr char _snd_lookup_weapon_type[] = {
    'R', // WeaponSoundEffect::Ready
    'A', // WeaponSoundEffect::Attack
    'O', // WeaponSoundEffect::Out of ammo
    'F', // WeaponSoundEffect::Firing
    'H', // WeaponSoundEffect::Hit
};

// 0x518E65
static constexpr char _snd_lookup_scenery_action[] = {
    'O', // ScenerySoundEffect::Open
    'C', // ScenerySoundEffect::Close
    'L', // ScenerySoundEffect::Lock
    'N', // ScenerySoundEffect::Unlock
    'U', // ScenerySoundEffect::Use
};

// 0x596FB5
static char _sfx_file_name[13];

// sfx_build_char_name
// 0x451604
char* sfxBuildCharName(Object* a1, AnimationType anim, CharacterSoundEffect soundEffect)
{
    char artName[ART_NAME_SIZE];
    char weaponCode;
    char animationCode;

    const FrmId frmId = FrmId(a1);
    if (artCopyFileName(frmId, artName) == -1) {
        return nullptr;
    }

    // weapon animation and character sound effect is being mishmashed together within code
    WeaponAnimation weaponAnimation = weaponAnimationIsValid(static_cast<int>(soundEffect)) ? static_cast<WeaponAnimation>(soundEffect) : WeaponAnimation::None;

    if (anim == ANIM_TAKE_OUT) {
        if (_art_get_code(anim, weaponAnimation, &weaponCode, &animationCode) == -1) {
            return nullptr;
        }
    } else {
        if (_art_get_code(anim, frmId.weaponAnimation(), &weaponCode, &animationCode) == -1) {
            return nullptr;
        }
    }

    // TODO: Check.
    if (anim == ANIM_FALL_FRONT || anim == ANIM_FALL_BACK) {
        if (soundEffect == CharacterSoundEffect::PassOut) {
            weaponCode = 'Y';
        } else if (soundEffect == CharacterSoundEffect::Die) {
            weaponCode = 'Z';
        }
    } else if ((anim == ANIM_THROW_PUNCH || anim == ANIM_KICK_LEG) && soundEffect == CharacterSoundEffect::Contact) {
        weaponCode = 'Z';
    }

    snprintf(_sfx_file_name, sizeof(_sfx_file_name), "%s%c%c", artName, weaponCode, animationCode);
    compat_strupr(_sfx_file_name);
    return _sfx_file_name;
}

// sfx_build_ambient_name
// 0x4516F0
char* gameSoundBuildAmbientSoundEffectName(const char* a1)
{
    snprintf(_sfx_file_name, sizeof(_sfx_file_name), "A%6s%1d", a1, 1);
    compat_strupr(_sfx_file_name);
    return _sfx_file_name;
}

// sfx_build_interface_name
// 0x451718
char* gameSoundBuildInterfaceName(const char* a1)
{
    snprintf(_sfx_file_name, sizeof(_sfx_file_name), "N%6s%1d", a1, 1);
    compat_strupr(_sfx_file_name);
    return _sfx_file_name;
}

// sfx_build_weapon_name
// 0x451760
char* sfxBuildWeaponName(WeaponSoundEffect effectType, Object* weapon, HitMode hitMode, Object* target)
{
    int soundVariant = 1;
    char materialCode;
    char weaponSoundCode = weaponGetSoundId(weapon);
    int lookupIndex = static_cast<int>(effectType);
    char effectTypeCode = weaponSoundEffectIsValid(lookupIndex) ? _snd_lookup_weapon_type[lookupIndex] : _snd_lookup_weapon_type[0];

    if (effectType != WeaponSoundEffect::Ready
        && effectType != WeaponSoundEffect::OutOfAmmo) {
        if (hitMode != HIT_MODE_LEFT_WEAPON_PRIMARY
            && hitMode != HIT_MODE_RIGHT_WEAPON_PRIMARY
            && hitMode != HIT_MODE_PUNCH) {
            soundVariant = 2;
        }
    }

    DamageType damageType = weaponGetDamageType(nullptr, weapon);

    // SFALL
    if (effectTypeCode != 'H' || target == nullptr || damageType == explosionGetDamageType() || damageType == DAMAGE_TYPE_PLASMA || damageType == DAMAGE_TYPE_EMP) {
        materialCode = 'X';
    } else {
        MaterialType material;
        Proto* proto;
        switch (FrmId(target).objectType()) {
        case OBJ_TYPE_ITEM:
            protoGetProto(target, &proto);
            material = proto->item.material;
            break;
        case OBJ_TYPE_SCENERY:
            protoGetProto(target, &proto);
            material = proto->scenery.material;
            break;
        case OBJ_TYPE_WALL:
            protoGetProto(target, &proto);
            material = proto->wall.material;
            break;
        default:
            material = MATERIAL_TYPE_INVALID;
            break;
        }

        switch (material) {
        case MATERIAL_TYPE_GLASS:
        case MATERIAL_TYPE_METAL:
        case MATERIAL_TYPE_PLASTIC:
            materialCode = 'M';
            break;
        case MATERIAL_TYPE_WOOD:
            materialCode = 'W';
            break;
        case MATERIAL_TYPE_DIRT:
        case MATERIAL_TYPE_STONE:
        case MATERIAL_TYPE_CEMENT:
            materialCode = 'S';
            break;
        default:
            materialCode = 'F';
            break;
        }
    }

    snprintf(_sfx_file_name, sizeof(_sfx_file_name), "W%c%c%1d%cXX%1d", effectTypeCode, weaponSoundCode, soundVariant, materialCode, 1);
    compat_strupr(_sfx_file_name);
    return _sfx_file_name;
}

// sfx_build_scenery_name
// 0x451898
char* sfxBuildSceneryName(SoundEffectActionType actionType, ScenerySoundEffect action, const char* name)
{
    char actionTypeCode = actionType == SoundEffectActionType::Passive ? 'P' : 'A';
    int lookupIndex = static_cast<int>(action);
    char actionCode = scenerySoundEffectIsValid(lookupIndex) ? _snd_lookup_scenery_action[lookupIndex] : _snd_lookup_scenery_action[0];

    snprintf(_sfx_file_name, sizeof(_sfx_file_name), "S%c%c%4s%1d", actionTypeCode, actionCode, name, 1);
    compat_strupr(_sfx_file_name);

    return _sfx_file_name;
}

// sfx_build_open_name
// 0x4518D
char* sfxBuildOpenName(Object* object, ScenerySoundEffect action)
{
    int lookupIndex = static_cast<int>(action);
    char actionCode = scenerySoundEffectIsValid(lookupIndex) ? _snd_lookup_scenery_action[lookupIndex] : _snd_lookup_scenery_action[0];

    if (FrmId(object).objectType() == OBJ_TYPE_SCENERY) {
        char scenerySoundId;
        Proto* proto;
        if (protoGetProto(object, &proto) != -1) {
            scenerySoundId = proto->scenery.soundId;
        } else {
            scenerySoundId = 'A';
        }
        snprintf(_sfx_file_name, sizeof(_sfx_file_name), "S%cDOORS%c", actionCode, scenerySoundId);
    } else {
        Proto* proto;
        protoGetProto(object, &proto);
        snprintf(_sfx_file_name, sizeof(_sfx_file_name), "I%cCNTNR%c", actionCode, proto->item.soundId);
    }
    compat_strupr(_sfx_file_name);
    return _sfx_file_name;
}

} // namespace fallout
