# 111: Light and the Ghost perk follow the first player

**Status**: Fixed in 2.0.2, covered by check `ghostlight`.
**Files**: `src/object.cc` (`objectGetLightIntensity`), `src/perk.cc`
(`perkGetSkillModifier`).

## Symptom
Ghost gave its sneak bonus, or not, by the light where the first player stood. The glow of
any other player counted against them when sneaking and when being shot at in the dark.

## Root cause
`objectGetLightIntensity` took an object's own light off only for `gDude`, and the Ghost case
of `perkGetSkillModifier` asked for the light on `gDude`.

## Fix
Every player actor's own light is left out, and Ghost asks about the critter whose skill it
is.

## Note
The check reads each player's Sneak beside a lit flare and in the dark, and counts throws at the
second player in the dark and in the light.
