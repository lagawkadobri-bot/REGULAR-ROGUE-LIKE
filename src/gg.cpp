#include "gg.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>

namespace {
    Vector2 NormalizeSafe(Vector2 v, Vector2 fallback = { 0.0f, 0.0f }) {
        const float lenSq = v.x * v.x + v.y * v.y;
        if (lenSq <= 1e-8f) {
            return fallback;
        }
        const float invLen = 1.0f / std::sqrt(lenSq);
        return { v.x * invLen, v.y * invLen };
    }

    int32_t ClampInt32FromInt64(int64_t val, int32_t minVal, int32_t maxVal) {
        if (val < static_cast<int64_t>(minVal)) {
            return minVal;
        }
        if (val > static_cast<int64_t>(maxVal)) {
            return maxVal;
        }
        return static_cast<int32_t>(val);
    }

    int32_t VectorToAngle3600(Vector2 v) {
        float deg = std::atan2(v.y, v.x) * RAD2DEG;
        if (deg < 0.0f) {
            deg += 360.0f;
        }
        int32_t angle = static_cast<int32_t>(std::lround(deg * 10.0f)) % 3600;
        if (angle < 0) {
            angle += 3600;
        }
        return angle;
    }

    std::string Trim(const std::string& s) {
        size_t start = 0;
        while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
            ++start;
        }
        size_t end = s.size();
        while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
            --end;
        }
        return s.substr(start, end - start);
    }

    std::string ToUpper(std::string s) {
        for (char& c : s) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        return s;
    }

    std::string StripComments(const std::string& line) {
        size_t posHash = line.find('#');
        size_t posSlash = line.find("//");
        size_t cut = std::string::npos;
        if (posHash != std::string::npos) {
            cut = posHash;
        }
        if (posSlash != std::string::npos && (cut == std::string::npos || posSlash < cut)) {
            cut = posSlash;
        }
        return (cut == std::string::npos) ? line : line.substr(0, cut);
    }

    std::vector/*<std::string>*/<std::string> SplitString(const std::string& s, char delimiter) {
        std::vector/*<std::string>*/<std::string> parts;
        std::stringstream ss(s);
        std::string item;
        while (std::getline(ss, item, delimiter)) {
            std::string t = Trim(item);
            if (!t.empty()) {
                parts.push_back(t);
            }
        }
        return parts;
    }

    std::vector/*<std::string>*/<std::string> SplitByWhitespace(const std::string& s) {
        std::vector/*<std::string>*/<std::string> parts;
        std::stringstream ss(s);
        std::string item;
        while (ss >> item) {
            if (!item.empty()) {
                parts.push_back(item);
            }
        }
        return parts;
    }

    int64_t ParseInt64Safe(const std::string& s, int64_t fallback = 0) {
        try {
            std::string t = Trim(s);
            if (t.empty()) {
                return fallback;
            }
            size_t idx = 0;
            long long v = std::stoll(t, &idx, 10);
            return static_cast<int64_t>(v);
        } catch (...) {
            return fallback;
        }
    }

    TriggerCondition ParseTriggerCondition(const std::string& raw) {
        const std::string u = ToUpper(Trim(raw));
        if (u == "PASSIVE")           return TriggerCondition::PASSIVE;
        if (u == "HP_LESS")           return TriggerCondition::HP_LESS;
        if (u == "HP_GREATER")        return TriggerCondition::HP_GREATER;
        if (u == "HP_PCT_LESS")       return TriggerCondition::HP_PCT_LESS;
        if (u == "HP_PCT_GREATER")    return TriggerCondition::HP_PCT_GREATER;
        if (u == "ON_HURT_GREATER")   return TriggerCondition::ON_HURT_GREATER;
        if (u == "ON_HURT_LESS")      return TriggerCondition::ON_HURT_LESS;
        if (u == "ON_ENTITY_HIT")     return TriggerCondition::ON_ENTITY_HIT;
        if (u == "ON_ENTITY_ALIVE")   return TriggerCondition::ON_ENTITY_ALIVE;
        if (u == "HP_DELTA_UP")       return TriggerCondition::HP_DELTA_UP;
        if (u == "HP_DELTA_DOWN")     return TriggerCondition::HP_DELTA_DOWN;
        if (u == "ENEMY_IN_RADIUS")   return TriggerCondition::ENEMY_IN_RADIUS;
        if (u == "ON_ATTACK_HOLD")    return TriggerCondition::ON_ATTACK_HOLD;
        if (u == "ON_ATTACK_RELEASE") return TriggerCondition::ON_ATTACK_RELEASE;
        return TriggerCondition::PASSIVE;
    }

    void ParseCallTriggersList(const std::string& val, std::vector<TriggerCallEntry>& outList) {
        outList.clear();
        const std::vector<std::string> tokens = SplitString(val, ',');
        for (const std::string& tok : tokens) {
            if (outList.size() >= 10) {
                break; // Лимит до 10 дочерних триггеров
            }
            size_t sep = tok.find(':');
            if (sep == std::string::npos) {
                sep = tok.find('*');
            }
            TriggerCallEntry entry{};
            if (sep != std::string::npos) {
                entry.triggerId = static_cast<int>(ParseInt64Safe(tok.substr(0, sep), 0));
                entry.callMult = static_cast<int32_t>(ParseInt64Safe(tok.substr(sep + 1), 1));
            } else {
                entry.triggerId = static_cast<int>(ParseInt64Safe(tok, 0));
                entry.callMult = 1;
            }
            if (entry.triggerId != 0) {
                outList.push_back(entry);
            }
        }
    }

    bool CheckTriggerConditionMet(const TriggerDef& trig, const TriggerContext& ctx) {
        if (!ctx.player) {
            return false;
        }
        const Player& p = *ctx.player;

        if (ctx.isOffscreen && !trig.workOffscreen) {
            return false;
        }

        switch (trig.condition) {
            case TriggerCondition::PASSIVE:
                return true;

            case TriggerCondition::HP_LESS:
                return static_cast<int64_t>(p.currentHp) < trig.condX;

            case TriggerCondition::HP_GREATER:
                return static_cast<int64_t>(p.currentHp) > trig.condX;

            case TriggerCondition::HP_PCT_LESS: {
                if (p.currentStats.maxHp <= 0) {
                    return false;
                }
                // condX в тысячных процента (например, 500 = 50.0%, 1000 = 100.0%)
                const int64_t hpPct = (static_cast<int64_t>(p.currentHp) * 1000) / static_cast<int64_t>(p.currentStats.maxHp);
                return hpPct < trig.condX;
            }

            case TriggerCondition::HP_PCT_GREATER: {
                if (p.currentStats.maxHp <= 0) {
                    return false;
                }
                const int64_t hpPct = (static_cast<int64_t>(p.currentHp) * 1000) / static_cast<int64_t>(p.currentStats.maxHp);
                return hpPct > trig.condX;
            }

            case TriggerCondition::ON_HURT_GREATER:
                return (ctx.activeEvent == TriggerCondition::ON_HURT_GREATER || ctx.activeEvent == TriggerCondition::ON_HURT_LESS)
                    && (ctx.eventValue > trig.condX);

            case TriggerCondition::ON_HURT_LESS:
                return (ctx.activeEvent == TriggerCondition::ON_HURT_GREATER || ctx.activeEvent == TriggerCondition::ON_HURT_LESS)
                    && (ctx.eventValue < trig.condX);

            case TriggerCondition::ON_ENTITY_HIT: {
                if (ctx.activeEvent != TriggerCondition::ON_ENTITY_HIT) {
                    return false;
                }
                if (trig.condX != 0 && ctx.eventEntityId != static_cast<int>(trig.condX)) {
                    return false;
                }
                if (!trig.condList.empty()) {
                    return std::find(trig.condList.begin(), trig.condList.end(), ctx.eventEntityId) != trig.condList.end();
                }
                return true;
            }

            case TriggerCondition::ON_ENTITY_ALIVE: {
                if (!ctx.checkEntityAlive) {
                    return false;
                }
                if (trig.condX != 0 && ctx.checkEntityAlive(static_cast<int>(trig.condX))) {
                    return true;
                }
                for (int entId : trig.condList) {
                    if (ctx.checkEntityAlive(entId)) {
                        return true;
                    }
                }
                return false;
            }

            case TriggerCondition::HP_DELTA_UP:
                return (ctx.activeEvent == TriggerCondition::HP_DELTA_UP) && (ctx.eventValue >= trig.condX);

            case TriggerCondition::HP_DELTA_DOWN:
                return (ctx.activeEvent == TriggerCondition::HP_DELTA_DOWN) && (ctx.eventValue >= trig.condX);

            case TriggerCondition::ENEMY_IN_RADIUS: {
                if (!ctx.countEnemiesInRadius) {
                    return false;
                }
                const float radius = static_cast<float>(trig.condX);
                const int minCount = (trig.condY > 0) ? static_cast<int>(trig.condY) : 1;
                return ctx.countEnemiesInRadius(p.position, radius) >= minCount;
            }

            case TriggerCondition::ON_ATTACK_HOLD:
                return ctx.activeEvent == TriggerCondition::ON_ATTACK_HOLD;

            case TriggerCondition::ON_ATTACK_RELEASE:
                return ctx.activeEvent == TriggerCondition::ON_ATTACK_RELEASE;
        }

        return false;
    }

    int32_t ComputeScaledCooldown(const TriggerDef& trig, const Player& p) {
        if (trig.cooldownTicks <= 0) {
            return 0;
        }
        if (trig.firerateScale == 0 || p.currentStats.fireRateDiv <= 0) {
            return trig.cooldownTicks;
        }
        // Эффективный делитель: 1000 + ((fireRateDiv - 1000) * firerateScale) / 1000
        const int64_t divDelta = static_cast<int64_t>(p.currentStats.fireRateDiv) - 1000;
        const int64_t effectiveDiv = 1000 + (divDelta * static_cast<int64_t>(trig.firerateScale)) / 1000;
if (effectiveDiv <= 1) {
return trig.cooldownTicks;
}
const int64_t scaled = (static_cast<int64_t>(trig.cooldownTicks) * 1000) / effectiveDiv;
return static_cast<int32_t>(std::max<int64_t>(1, scaled));
}
void ApplyTriggerBranch(const TriggerDef& trig, const TriggerActionBranch& branch, TriggerContext& ctx, int32_t multiplier, int depth) {
if (!ctx.player) {
return;
}
Player& player = *ctx.player;
const int64_t mult64 = static_cast<int64_t>(multiplier);
// 1. Изменение ресурса/стата с масштабированием на multiplier
if (branch.modResId >= 0 && branch.modResVal != 0) {
const int64_t scaledDelta = branch.modResVal * mult64;
ModifyPlayerResource(player, branch.modResId, scaledDelta);
// Если задан duration_ticks > 0 — регистрируем временный бафф для отката по истечении времени
if (trig.durationTicks > 0 && branch.modResId != RES_CURRENT_HP) {
ActiveTimedBuff buff{};
buff.triggerId = trig.id;
buff.modResId = branch.modResId;
buff.appliedDelta = scaledDelta;
buff.remainingTicks = trig.durationTicks;
player.activeBuffs.push_back(buff);
}
}
        // 2. Спавн сущности (снаряда/миньона/эффекта) с умножением количества на multiplier
        if (branch.spawnEntityId != 0 && branch.spawnCount > 0 && ctx.onSpawnEntity) {
            const int64_t totalSpawn = static_cast<int64_t>(branch.spawnCount) * mult64;
            const int32_t clampedSpawn = ClampInt32FromInt64(totalSpawn, 0, std::numeric_limits/*<int32_t>*/<int32_t>::max());
            if (clampedSpawn > 0) {
                ctx.onSpawnEntity(branch.spawnEntityId, clampedSpawn, player.position, player.lookAngle);
            }
        }

        // 2.1. Спавн блока в мировых координатах игрока
        if (branch.spawnBlockId > 0 && ctx.onSpawnBlock) {
            ctx.onSpawnBlock(branch.spawnBlockId, player.position, player.lookAngle);
        }

        // 3. Вызов дочерних триггеров (до 10 штук) с передачей multiplier * call_mult
for (const TriggerCallEntry& call : branch.callTriggers) {
if (call.triggerId == 0) {
continue;
}
const int64_t nextMult64 = mult64 * static_cast<int64_t>(call.callMult);
const int32_t nextMult = ClampInt32FromInt64(
nextMult64,
std::numeric_limits<int32_t>::min(),
std::numeric_limits<int32_t>::max()
);
ExecuteTrigger(call.triggerId, ctx, nextMult, depth + 1);
}
}
}
// --- 2. Быстрый детерминированный рандом ---
uint32_t NextRoll(FastRng& rng) {
uint32_t x = rng.state;
if (x == 0u) {
x = 0x9E3779B9u;
}
x ^= x << 13;
x ^= x >> 17;
x ^= x << 5;
rng.state = x;
// Равномерное отображение 32-бит в [0, 999 999 999] без системного времени
return static_cast<uint32_t>((static_cast<uint64_t>(x) * static_cast<uint64_t>(RNG_ROLL_MAX)) >> 32);
}
bool CheckChanceRoll(uint32_t roll, int64_t chance, int32_t luck, int32_t luckScale) {
const int64_t threshold = chance + (static_cast<int64_t>(luck) * static_cast<int64_t>(luckScale)) / 1000;
return (threshold >= 0) && (static_cast<int64_t>(roll) <= threshold);
}
bool CheckRollRange(uint32_t roll, uint32_t minVal, uint32_t maxVal, int32_t luck, int32_t luckScale) {
if (roll >= RNG_ROLL_MAX || minVal > maxVal) {
return false;
}
const int64_t adjustedMax = static_cast<int64_t>(maxVal) + (static_cast<int64_t>(luck) * static_cast<int64_t>(luckScale)) / 1000;
if (adjustedMax < static_cast<int64_t>(minVal)) {
return false;
}
return (static_cast<int64_t>(roll) >= static_cast<int64_t>(minVal)) && (static_cast<int64_t>(roll) <= adjustedMax);
}
// --- 3. Единый индекс ресурсов/статов (0..10 — статы, >= 11 — валюты) ---
int64_t GetPlayerResource(const Player& p, int resId) {
switch (resId) {
case RES_CURRENT_HP:      return p.currentHp;
case RES_MAX_HP:          return p.currentStats.maxHp;
case RES_MOVE_SPEED:      return p.currentStats.moveSpeed;
case RES_DAMAGE_MULT:     return p.currentStats.damageMult;
case RES_FIRE_RATE_DIV:   return p.currentStats.fireRateDiv;
case RES_PROJ_SPEED_MULT: return p.currentStats.projSpeedMult;
case RES_PROJ_SIZE_MULT:  return p.currentStats.projSizeMult;
case RES_RANGE_MULT:      return p.currentStats.rangeMult;
case RES_LUCK:            return p.currentStats.luck;
case RES_CRIT_CHANCE:     return p.currentStats.critChance;
case RES_CRIT_MULT:       return p.currentStats.critMult;
default: {
if (resId >= RES_CURRENCY_START) {
auto it = p.currencies.find(resId);
return (it != p.currencies.end()) ? it->second : 0;
}
return 0;
}
}
}
void ModifyPlayerResource(Player& p, int resId, int64_t delta) {
if (delta == 0) {
return;
}
switch (resId) {
case RES_CURRENT_HP: {
const int64_t nextHp = static_cast<int64_t>(p.currentHp) + delta;
p.currentHp = ClampInt32FromInt64(nextHp, 0, p.currentStats.maxHp);
break;
}
case RES_MAX_HP: {
const int32_t oldMax = p.currentStats.maxHp;
const int64_t nextMax = static_cast<int64_t>(p.currentStats.maxHp) + delta;
p.currentStats.maxHp = ClampInt32FromInt64(nextMax, 1, std::numeric_limits<int32_t>::max());
if (p.currentStats.maxHp > oldMax) {
p.currentHp += (p.currentStats.maxHp - oldMax);
}
if (p.currentHp > p.currentStats.maxHp) {
p.currentHp = p.currentStats.maxHp;
}
break;
}
case RES_MOVE_SPEED:
p.currentStats.moveSpeed = ClampInt32FromInt64(
static_cast<int64_t>(p.currentStats.moveSpeed) + delta,
0,
std::numeric_limits<int32_t>::max()
);
break;
case RES_DAMAGE_MULT:
p.currentStats.damageMult = ClampInt32FromInt64(
static_cast<int64_t>(p.currentStats.damageMult) + delta,
0,
std::numeric_limits<int32_t>::max()
);
break;
case RES_FIRE_RATE_DIV:
p.currentStats.fireRateDiv = ClampInt32FromInt64(
static_cast<int64_t>(p.currentStats.fireRateDiv) + delta,
1,
std::numeric_limits<int32_t>::max()
);
break;
case RES_PROJ_SPEED_MULT:
p.currentStats.projSpeedMult = ClampInt32FromInt64(
static_cast<int64_t>(p.currentStats.projSpeedMult) + delta,
0,
std::numeric_limits<int32_t>::max()
);
break;
case RES_PROJ_SIZE_MULT:
p.currentStats.projSizeMult = ClampInt32FromInt64(
static_cast<int64_t>(p.currentStats.projSizeMult) + delta,
0,
std::numeric_limits<int32_t>::max()
);
break;
case RES_RANGE_MULT:
p.currentStats.rangeMult = ClampInt32FromInt64(
static_cast<int64_t>(p.currentStats.rangeMult) + delta,
0,
std::numeric_limits<int32_t>::max()
);
break;
case RES_LUCK:
p.currentStats.luck = ClampInt32FromInt64(
static_cast<int64_t>(p.currentStats.luck) + delta,
std::numeric_limits<int32_t>::min(),
std::numeric_limits<int32_t>::max()
);
break;
case RES_CRIT_CHANCE:
p.currentStats.critChance = ClampInt32FromInt64(
static_cast<int64_t>(p.currentStats.critChance) + delta,
0,
static_cast<int32_t>(RNG_ROLL_MAX)
);
break;
case RES_CRIT_MULT:
p.currentStats.critMult = ClampInt32FromInt64(
static_cast<int64_t>(p.currentStats.critMult) + delta,
0,
std::numeric_limits<int32_t>::max()
);
break;
default: {
if (resId >= RES_CURRENCY_START) {
p.currencies[resId] += delta;
}
break;
}
}
}
// --- 5. Парсеры конфигов ---
bool LoadTriggersConfig(const std::string& path, GameConfigDatabase& db) {
std::ifstream file(path);
if (!file.is_open()) {
return false;
}
TriggerDef current{};
bool inBlock = false;
std::string rawLine;
auto commitBlock = [&]() {
if (inBlock && current.id != 0) {
db.triggers[current.id] = current;
}
};
while (std::getline(file, rawLine)) {
std::string line = Trim(StripComments(rawLine));
if (line.empty()) {
continue;
}
if (ToUpper(line) == "[TRIGGER]") {
commitBlock();
current = TriggerDef{};
inBlock = true;
continue;
}
if (!inBlock) {
continue;
}
const size_t eq = line.find('=');
if (eq == std::string::npos) {
continue;
}
const std::string key = ToUpper(Trim(line.substr(0, eq)));
const std::string val = Trim(line.substr(eq + 1));
if (key == "ID") {
current.id = static_cast<int>(ParseInt64Safe(val, 0));
} else if (key == "CONDITION") {
current.condition = ParseTriggerCondition(val);
} else if (key == "COND_X") {
current.condX = ParseInt64Safe(val, 0);
} else if (key == "COND_Y") {
current.condY = ParseInt64Safe(val, 0);
} else if (key == "COND_LIST") {
current.condList.clear();
for (const std::string& tok : SplitString(val, ',')) {
current.condList.push_back(static_cast<int>(ParseInt64Safe(tok, 0)));
}
} else if (key == "COOLDOWN_TICKS") {
current.cooldownTicks = static_cast<int32_t>(ParseInt64Safe(val, 0));
} else if (key == "FIRERATE_SCALE") {
current.firerateScale = static_cast<int32_t>(ParseInt64Safe(val, 0));
} else if (key == "DURATION_TICKS") {
current.durationTicks = static_cast<int32_t>(ParseInt64Safe(val, 0));
} else if (key == "WORK_OFFSCREEN") {
current.workOffscreen = (ParseInt64Safe(val, 0) != 0);
} else if (key == "CHANCE") {
current.chance = ParseInt64Safe(val, 1000000000LL);
} else if (key == "LUCK_SCALE") {
current.luckScale = static_cast<int32_t>(ParseInt64Safe(val, 0));
} else if (key == "ON_SUCCESS.CALL_TRIGGERS" || key == "SUCCESS_CALL_TRIGGERS" || key == "CALL_TRIGGERS") {
ParseCallTriggersList(val, current.onSuccess.callTriggers);
} else if (key == "ON_SUCCESS.MOD_RES_ID" || key == "SUCCESS_MOD_RES_ID" || key == "MOD_RES_ID") {
current.onSuccess.modResId = static_cast<int>(ParseInt64Safe(val, -1));
} else if (key == "ON_SUCCESS.MOD_RES_VAL" || key == "SUCCESS_MOD_RES_VAL" || key == "MOD_RES_VAL") {
current.onSuccess.modResVal = ParseInt64Safe(val, 0);
} else if (key == "ON_SUCCESS.SPAWN_ENTITY_ID" || key == "SUCCESS_SPAWN_ENTITY_ID" || key == "SPAWN_ENTITY_ID") {
current.onSuccess.spawnEntityId = static_cast<int>(ParseInt64Safe(val, 0));
        } else if (key == "ON_SUCCESS.SPAWN_COUNT" || key == "SUCCESS_SPAWN_COUNT" || key == "SPAWN_COUNT") {
            current.onSuccess.spawnCount = static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 0));
        } else if (key == "ON_SUCCESS.SPAWN_BLOCK" || key == "SUCCESS_SPAWN_BLOCK" || key == "SPAWN_BLOCK") {
            current.onSuccess.spawnBlockId = static_cast/*<int>*/<int>(ParseInt64Safe(val, 0));
        } else if (key == "ON_FAIL.CALL_TRIGGERS" || key == "FAIL_CALL_TRIGGERS") {
            ParseCallTriggersList(val, current.onFail.callTriggers);
        } else if (key == "ON_FAIL.MOD_RES_ID" || key == "FAIL_MOD_RES_ID") {
            current.onFail.modResId = static_cast/*<int>*/<int>(ParseInt64Safe(val, -1));
        } else if (key == "ON_FAIL.MOD_RES_VAL" || key == "FAIL_MOD_RES_VAL") {
            current.onFail.modResVal = ParseInt64Safe(val, 0);
        } else if (key == "ON_FAIL.SPAWN_ENTITY_ID" || key == "FAIL_SPAWN_ENTITY_ID") {
            current.onFail.spawnEntityId = static_cast/*<int>*/<int>(ParseInt64Safe(val, 0));
        } else if (key == "ON_FAIL.SPAWN_COUNT" || key == "FAIL_SPAWN_COUNT") {
            current.onFail.spawnCount = static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 0));
        } else if (key == "ON_FAIL.SPAWN_BLOCK" || key == "FAIL_SPAWN_BLOCK") {
            current.onFail.spawnBlockId = static_cast/*<int>*/<int>(ParseInt64Safe(val, 0));
        }
}
commitBlock();
return true;
}
bool LoadItemsConfig(const std::string& path, GameConfigDatabase& db) {
std::ifstream file(path);
if (!file.is_open()) {
return false;
}
ItemDef current{};
bool inBlock = false;
std::string rawLine;
auto commitBlock = [&]() {
if (inBlock && current.id != 0) {
if (!current.texturePath.empty() && FileExists(current.texturePath.c_str())) {
current.texture = LoadTexture(current.texturePath.c_str());
current.hasTexture = (current.texture.id > 0);
}
db.items[current.id] = current;
}
};
while (std::getline(file, rawLine)) {
std::string line = Trim(StripComments(rawLine));
if (line.empty()) {
continue;
}
if (ToUpper(line) == "[ITEM]") {
commitBlock();
current = ItemDef{};
inBlock = true;
continue;
}
if (!inBlock) {
continue;
}
const size_t eq = line.find('=');
if (eq == std::string::npos) {
continue;
}
const std::string key = ToUpper(Trim(line.substr(0, eq)));
const std::string val = Trim(line.substr(eq + 1));
if (key == "ID") {
current.id = static_cast<int>(ParseInt64Safe(val, 0));
} else if (key == "NAME") {
current.name = val;
} else if (key == "DESCRIPTION") {
current.description = val;
} else if (key == "TIER") {
current.tier = std::clamp(static_cast<int>(ParseInt64Safe(val, 0)), 0, 10);
} else if (key == "TEXTURE_PATH") {
current.texturePath = val;
} else if (key == "TRIGGERS") {
current.triggers.clear();
for (const std::string& tok : SplitString(val, ',')) {
int tid = static_cast<int>(ParseInt64Safe(tok, 0));
if (tid != 0) {
current.triggers.push_back(tid);
}
}
} else if (key == "IS_ACTIVE") {
current.isActive = (ParseInt64Safe(val, 0) != 0);
} else if (key == "ACTIVE_SLOTS_COST") {
current.activeSlotsCost = std::clamp(static_cast<int>(ParseInt64Safe(val, 1)), 1, 10);
} else if (key == "ACTIVE_COOLDOWN_TICKS") {
current.activeCooldownTicks = static_cast<int32_t>(std::max<int64_t>(0, ParseInt64Safe(val, 0)));
} else if (key == "COST_RESOURCE_ID") {
current.costResourceId = static_cast<int>(ParseInt64Safe(val, 0));
} else if (key == "COST_AMOUNT") {
current.costAmount = ParseInt64Safe(val, 0);
}
}
commitBlock();
return true;
}
bool LoadDropsConfig(const std::string& path, GameConfigDatabase& db) {
std::ifstream file(path);
if (!file.is_open()) {
return false;
}
DropTableDef currentTable{};
DropRule currentRule{};
bool inDrop = false;
bool hasPendingRule = false;
std::string rawLine;
auto flushRule = [&]() {
if (hasPendingRule) {
currentTable.rules.push_back(currentRule);
currentRule = DropRule{};
hasPendingRule = false;
}
};
auto commitDrop = [&]() {
flushRule();
if (inDrop && currentTable.id != 0) {
db.drops[currentTable.id] = currentTable;
}
};
while (std::getline(file, rawLine)) {
std::string line = Trim(StripComments(rawLine));
if (line.empty()) {
continue;
}
const std::string upperLine = ToUpper(line);
if (upperLine == "[DROP]") {
commitDrop();
currentTable = DropTableDef{};
currentRule = DropRule{};
inDrop = true;
hasPendingRule = false;
continue;
}
if (!inDrop) {
continue;
}
if (upperLine == "[RULE]") {
flushRule();
hasPendingRule = true;
continue;
}
const size_t eq = line.find('=');
if (eq == std::string::npos) {
continue;
}
const std::string key = ToUpper(Trim(line.substr(0, eq)));
const std::string val = Trim(line.substr(eq + 1));
if (key == "ID" && !hasPendingRule) {
currentTable.id = static_cast<int>(ParseInt64Safe(val, 0));
} else if (key == "RULE") {
// Компактный однострочный формат:
// rule = min_roll, max_roll, luck_scale, ITEM|RESOURCE, target_id, amount_min, amount_max
flushRule();
const std::vector<std::string> parts = SplitString(val, ',');
if (parts.size() >= 7) {
DropRule r{};
r.minRoll = static_cast<uint32_t>(std::max<int64_t>(0, ParseInt64Safe(parts[0], 0)));
r.maxRoll = static_cast<uint32_t>(std::max<int64_t>(0, ParseInt64Safe(parts[1], 999999999LL)));
r.luckScale = static_cast<int32_t>(ParseInt64Safe(parts[2], 0));
r.dropType = (ToUpper(parts[3]) == "ITEM") ? DropTargetType::ITEM : DropTargetType::RESOURCE;
r.targetId = static_cast<int>(ParseInt64Safe(parts[4], 0));
r.amountMin = ParseInt64Safe(parts[5], 1);
r.amountMax = ParseInt64Safe(parts[6], r.amountMin);
currentTable.rules.push_back(r);
}
} else {
// Многострочный формат параметров правила внутри [DROP]
hasPendingRule = true;
if (key == "MIN_ROLL") {
currentRule.minRoll = static_cast<uint32_t>(std::max<int64_t>(0, ParseInt64Safe(val, 0)));
} else if (key == "MAX_ROLL") {
currentRule.maxRoll = static_cast<uint32_t>(std::max<int64_t>(0, ParseInt64Safe(val, 999999999LL)));
} else if (key == "LUCK_SCALE") {
currentRule.luckScale = static_cast<int32_t>(ParseInt64Safe(val, 0));
} else if (key == "DROP_TYPE") {
currentRule.dropType = (ToUpper(val) == "ITEM") ? DropTargetType::ITEM : DropTargetType::RESOURCE;
} else if (key == "TARGET_ID") {
currentRule.targetId = static_cast<int>(ParseInt64Safe(val, 0));
} else if (key == "AMOUNT_MIN") {
currentRule.amountMin = ParseInt64Safe(val, 1);
} else if (key == "AMOUNT_MAX") {
currentRule.amountMax = ParseInt64Safe(val, currentRule.amountMin);
}
}
}
commitDrop();
return true;
}
bool LoadPickupsConfig(const std::string& path, GameConfigDatabase& db) {
std::ifstream file(path);
if (!file.is_open()) {
return false;
}
PickupDef current{};
bool inBlock = false;
std::string rawLine;
auto commitBlock = [&]() {
if (inBlock && current.id != 0) {
if (!current.texturePath.empty() && FileExists(current.texturePath.c_str())) {
current.texture = LoadTexture(current.texturePath.c_str());
current.hasTexture = (current.texture.id > 0);
}
db.pickups[current.id] = current;
}
};
while (std::getline(file, rawLine)) {
std::string line = Trim(StripComments(rawLine));
if (line.empty()) {
continue;
}
if (ToUpper(line) == "[PICKUP]") {
commitBlock();
current = PickupDef{};
inBlock = true;
continue;
}
if (!inBlock) {
continue;
}
const size_t eq = line.find('=');
if (eq == std::string::npos) {
continue;
}
const std::string key = ToUpper(Trim(line.substr(0, eq)));
const std::string val = Trim(line.substr(eq + 1));
if (key == "ID") {
current.id = static_cast<int>(ParseInt64Safe(val, 0));
} else if (key == "NAME" || key == "DISPLAY_NAME") {
current.displayName = val;
} else if (key == "TEXTURE_PATH") {
current.texturePath = val;
} else if (key == "DROP_TYPE" || key == "TARGET_TYPE") {
current.targetType = (ToUpper(val) == "ITEM") ? DropTargetType::ITEM : DropTargetType::RESOURCE;
} else if (key == "TARGET_ID") {
current.targetId = static_cast<int>(ParseInt64Safe(val, 0));
} else if (key == "DEFAULT_AMOUNT" || key == "AMOUNT") {
current.defaultAmount = ParseInt64Safe(val, 1);
}
}
commitBlock();
return true;
}
bool LoadCharactersConfig(const std::string& path, GameConfigDatabase& db) {
    std::ifstream file(path);
    if (!file.is_open()) {
        return false;
    }

    CharacterDef current{};
    bool inBlock = false;
    std::string rawLine;

    auto commitBlock = [&]() {
        if (inBlock && current.id != 0) {
            if (!current.portraitPath.empty() && FileExists(current.portraitPath.c_str())) {
                current.portrait = LoadTexture(current.portraitPath.c_str());
                current.hasPortrait = (current.portrait.id > 0);
            } else {
                current.hasPortrait = false;
            }
            db.characters.push_back(current);
        }
    };

    while (std::getline(file, rawLine)) {
        std::string line = Trim(StripComments(rawLine));
        if (line.empty()) {
            continue;
        }

        if (ToUpper(line) == "[CHARACTER]") {
            commitBlock();
            current = CharacterDef{};
            inBlock = true;
            continue;
        }

        if (!inBlock) {
            continue;
        }

        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }

        const std::string key = ToUpper(Trim(line.substr(0, eq)));
        const std::string val = Trim(line.substr(eq + 1));

        if (key == "ID") {
            current.id = static_cast/*<int>*/<int>(ParseInt64Safe(val, 0));
        } else if (key == "NAME") {
            current.name = val;
        } else if (key == "DESCRIPTION") {
            current.description = val;
        } else if (key == "PORTRAIT_PATH") {
            current.portraitPath = val;
        } else if (key == "MAX_HP") {
            current.baseStats.maxHp = std::max(1, static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 3000)));
        } else if (key == "SPAWN_HP") {
            current.baseStats.spawnHp = std::max(1, static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 3000)));
        } else if (key == "MOVE_SPEED") {
            current.baseStats.moveSpeed = std::max(0, static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 300000)));
        } else if (key == "DAMAGE_MULT") {
            current.baseStats.damageMult = std::max(0, static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 1000)));
        } else if (key == "FIRERATE_DIV" || key == "FIRE_RATE_DIV") {
            current.baseStats.fireRateDiv = std::max(1, static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 1000)));
        } else if (key == "PROJ_SPEED_MULT") {
            current.baseStats.projSpeedMult = std::max(0, static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 1000)));
        } else if (key == "PROJ_SIZE_MULT") {
            current.baseStats.projSizeMult = std::max(0, static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 1000)));
        } else if (key == "RANGE_MULT") {
            current.baseStats.rangeMult = std::max(0, static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 1000)));
        } else if (key == "LUCK") {
            current.baseStats.luck = static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 0));
        } else if (key == "CRIT_CHANCE") {
            current.baseStats.critChance = std::clamp(
                static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 50000000)),
                0,
                static_cast/*<int32_t>*/<int32_t>(RNG_ROLL_MAX)
            );
        } else if (key == "CRIT_MULT") {
            current.baseStats.critMult = std::max(0, static_cast/*<int32_t>*/<int32_t>(ParseInt64Safe(val, 2000)));
        } else if (key == "MAX_ACTIVE_SLOTS") {
            current.maxActiveSlots = std::clamp(static_cast/*<int>*/<int>(ParseInt64Safe(val, 2)), 0, 10);
        } else if (key == "STARTING_ITEMS") {
            current.startingItems.clear();
            for (const std::string& tok : SplitByWhitespace(val)) {
                const int itemId = static_cast/*<int>*/<int>(ParseInt64Safe(tok, 0));
                if (itemId != 0) {
                    current.startingItems.push_back(itemId);
                }
            }
        }
    }

    commitBlock();
    return true;
}

bool LoadAllPlayerConfigs(GameConfigDatabase& db, const std::string& configDir) {
    UnloadAllPlayerConfigs(db);
    const bool okTriggers   = LoadTriggersConfig(configDir + "/triggers.txt", db);
    const bool okItems      = LoadItemsConfig(configDir + "/items.txt", db);
    const bool okDrops      = LoadDropsConfig(configDir + "/drops.txt", db);
    const bool okPickups    = LoadPickupsConfig(configDir + "/pickups.txt", db);
    const bool okCharacters = LoadCharactersConfig(configDir + "/characters.txt", db);
    return okTriggers && okItems && okDrops && okPickups && okCharacters;
}

void UnloadAllPlayerConfigs(GameConfigDatabase& db) {
    for (auto& kv : db.items) {
        if (kv.second.hasTexture) {
            UnloadTexture(kv.second.texture);
            kv.second.texture = { 0 };
            kv.second.hasTexture = false;
        }
    }
    for (auto& kv : db.pickups) {
        if (kv.second.hasTexture) {
            UnloadTexture(kv.second.texture);
            kv.second.texture = { 0 };
            kv.second.hasTexture = false;
        }
    }
    for (CharacterDef& ch : db.characters) {
        if (ch.hasPortrait) {
            UnloadTexture(ch.portrait);
            ch.portrait = { 0 };
            ch.hasPortrait = false;
        }
    }
    db.triggers.clear();
    db.items.clear();
    db.drops.clear();
    db.pickups.clear();
    db.characters.clear();
}
// --- 6. Единая мульти-функция воспроизведения триггеров ---
void ExecuteTrigger(int triggerId, TriggerContext& ctx, int32_t multiplier, int depth) {
if (depth > 16 || multiplier == 0) {
return;
}
if (!ctx.player || !ctx.db) {
return;
}
auto it = ctx.db->triggers.find(triggerId);
if (it == ctx.db->triggers.end()) {
return;
}
const TriggerDef& trig = it->second;
Player& player = *ctx.player;
// 1. Проверка перезарядки (КД) на корневом вызове (depth == 0)
if (depth == 0 && trig.cooldownTicks > 0) {
auto cdIt = player.triggerCooldowns.find(triggerId);
if (cdIt != player.triggerCooldowns.end() && cdIt->second > 0) {
return;
}
}
// 2. Проверка условия срабатывания
if (!CheckTriggerConditionMet(trig, ctx)) {
return;
}
// Запуск КД с учётом fireRateDiv через коэффициент firerate_scale
if (depth == 0 && trig.cooldownTicks > 0) {
player.triggerCooldowns[triggerId] = ComputeScaledCooldown(trig, player);
}
// 3. Проверка шанса с учётом удачи и luck_scale
bool rolledSuccess = true;
if (trig.chance < static_cast<int64_t>(RNG_ROLL_MAX)) {
if (trig.chance <= 0 && trig.luckScale <= 0) {
rolledSuccess = false;
} else if (ctx.rng) {
const uint32_t roll = NextRoll(*ctx.rng);
rolledSuccess = CheckChanceRoll(roll, trig.chance, player.currentStats.luck, trig.luckScale);
} else {
rolledSuccess = (trig.chance > 0);
}
}
// 4. Выполнение ветки on_success или on_fail с масштабированием multiplier
if (rolledSuccess) {
ApplyTriggerBranch(trig, trig.onSuccess, ctx, multiplier, depth);
} else {
ApplyTriggerBranch(trig, trig.onFail, ctx, multiplier, depth);
}
}
// --- 7. Жизненный цикл и предметы персонажа ---
Player InitPlayer(Vector2 startPos) {
    Player player{};
    player.position = startPos;
    player.size = 50.0f;
    player.lookDir = { 1.0f, 0.0f };
    player.moveAngle = 0;
    player.lookAngle = 0;
    player.baseStats = PlayerStats{};
    player.currentStats = player.baseStats;
    player.currentHp = std::min(player.currentStats.spawnHp, player.currentStats.maxHp);
    player.prevTickHp = player.currentHp;
    player.maxActiveSlots = 6;

    const char* bodyPath = "assets/player/body.png";
    if (FileExists(bodyPath)) {
        player.bodyTexture = LoadTexture(bodyPath);
        player.hasBodyTexture = (player.bodyTexture.id > 0);
    }

    const char* eyePath = "assets/player/eye.png";
    if (FileExists(eyePath)) {
        player.eyeTexture = LoadTexture(eyePath);
        player.hasEyeTexture = (player.eyeTexture.id > 0);
    }

    return player;
}

Player InitPlayerFromCharacter(const CharacterDef& charDef, const GameConfigDatabase& db, Vector2 startPos) {
    Player player = InitPlayer(startPos);
    player.baseStats = charDef.baseStats;
    if (player.baseStats.maxHp < 1) {
        player.baseStats.maxHp = 1;
    }
    if (player.baseStats.fireRateDiv < 1) {
        player.baseStats.fireRateDiv = 1;
    }
    player.currentStats = player.baseStats;
    player.currentHp = std::min(player.currentStats.spawnHp, player.currentStats.maxHp);
    player.prevTickHp = player.currentHp;
    player.maxActiveSlots = std::clamp(charDef.maxActiveSlots, 0, 10);

    for (int itemId : charDef.startingItems) {
        GiveItemToPlayer(player, db, itemId, 1);
    }

    return player;
}
void UnloadPlayer(Player& player) {
if (player.hasBodyTexture) {
UnloadTexture(player.bodyTexture);
player.bodyTexture = { 0 };
player.hasBodyTexture = false;
}
if (player.hasEyeTexture) {
UnloadTexture(player.eyeTexture);
player.eyeTexture = { 0 };
player.hasEyeTexture = false;
}
}
int GetUsedActiveSlots(const Player& player, const GameConfigDatabase& db) {
int used = 0;
for (const ActiveItemSlot& slot : player.activeItems) {
auto it = db.items.find(slot.itemId);
if (it != db.items.end()) {
used += std::max(1, it->second.activeSlotsCost);
} else {
used += 1;
}
}
return used;
}
bool GiveItemToPlayer(Player& player, const GameConfigDatabase& db, int itemId, int32_t count) {
if (count <= 0) {
return false;
}
auto it = db.items.find(itemId);
if (it == db.items.end()) {
return false;
}
const ItemDef& def = it->second;
if (!def.isActive) {
// Оптимизированный стакинг пассивок: не дублируем запись, увеличиваем stackCount
for (PassiveItemStack& entry : player.passiveItems) {
if (entry.itemId == itemId) {
entry.stackCount += count;
return true;
}
}
PassiveItemStack newStack{};
newStack.itemId = itemId;
newStack.stackCount = count;
player.passiveItems.push_back(newStack);
return true;
}
// Активный предмет: проверяем ограничение maxActiveSlots (0..10) и индекс кнопки (0..9)
const int clampedMaxSlots = std::clamp(player.maxActiveSlots, 0, 10);
const int slotCost = std::max(1, def.activeSlotsCost);
bool addedAny = false;
for (int32_t i = 0; i < count; ++i) {
if (player.activeItems.size() >= 10) {
break;
}
const int usedSlots = GetUsedActiveSlots(player, db);
if (usedSlots + slotCost > clampedMaxSlots) {
break;
}
ActiveItemSlot slot{};
slot.itemId = itemId;
slot.cooldownRemainingTicks = 0;
player.activeItems.push_back(slot);
addedAny = true;
}
return addedAny;
}
bool UseActiveItem(Player& player, int slotIndex, TriggerContext& ctx) {
if (!ctx.db) {
return false;
}
if (slotIndex < 0 || slotIndex >= static_cast<int>(player.activeItems.size())) {
return false;
}
ActiveItemSlot& slot = player.activeItems[static_cast<size_t>(slotIndex)];
if (slot.cooldownRemainingTicks > 0) {
return false;
}
auto it = ctx.db->items.find(slot.itemId);
if (it == ctx.db->items.end()) {
return false;
}
const ItemDef& def = it->second;
if (!def.isActive) {
return false;
}
// Проверка наличия нужного стата (0..10) или валюты (>= 11)
if (def.costAmount > 0) {
const int64_t available = GetPlayerResource(player, def.costResourceId);
if (available < def.costAmount) {
return false;
}
// Защита от самоубийства при оплате текущим ХП (оставляем минимум 1 тысячную ХП, если цена == текущему ХП)
if (def.costResourceId == RES_CURRENT_HP && available <= def.costAmount) {
return false;
}
ModifyPlayerResource(player, def.costResourceId, -def.costAmount);
}
// Запуск КД активки и исполнение её триггеров
slot.cooldownRemainingTicks = std::max(0, def.activeCooldownTicks);
ctx.player = &player;
for (int trigId : def.triggers) {
ExecuteTrigger(trigId, ctx, 1, 0);
}
return true;
}
// --- 8. Дроп-листы и лут на полу ---
std::vector<DropResult> RollDropTable(int dropId, const GameConfigDatabase& db, FastRng& rng, int32_t luck) {
std::vector<DropResult> results;
auto it = db.drops.find(dropId);
if (it == db.drops.end()) {
return results;
}
for (const DropRule& rule : it->second.rules) {
const uint32_t roll = NextRoll(rng);
if (CheckRollRange(roll, rule.minRoll, rule.maxRoll, luck, rule.luckScale)) {
int64_t amount = rule.amountMin;
if (rule.amountMax > rule.amountMin) {
const uint64_t span = static_cast<uint64_t>(rule.amountMax - rule.amountMin) + 1ULL;
const uint32_t amtRoll = NextRoll(rng);
amount = rule.amountMin + static_cast<int64_t>(amtRoll % span);
}
if (amount > 0) {
DropResult res{};
res.dropType = rule.dropType;
res.targetId = rule.targetId;
res.amount = amount;
results.push_back(res);
}
}
}
return results;
}
void DrawWorldPickup(const PickupDef& pickup, Vector2 worldPos, Vector2 virtualCursorPos, int64_t amount) {
const float pickupSize = 32.0f;
const float halfSize = pickupSize * 0.5f;
if (pickup.hasTexture) {
const Rectangle src = {
0.0f,
0.0f,
static_cast<float>(pickup.texture.width),
static_cast<float>(pickup.texture.height)
};
const Rectangle dest = { worldPos.x, worldPos.y, pickupSize, pickupSize };
DrawTexturePro(pickup.texture, src, dest, { halfSize, halfSize }, 0.0f, WHITE);
} else {
const Color fillColor = (pickup.targetType == DropTargetType::ITEM) ? GOLD : LIME;
DrawCircleV(worldPos, halfSize * 0.85f, fillColor);
DrawCircleLines(static_cast<int>(worldPos.x), static_cast<int>(worldPos.y), halfSize * 0.85f, BLACK);
}
// Отображение названия при наведении виртуального курсора
const float dx = virtualCursorPos.x - worldPos.x;
const float dy = virtualCursorPos.y - worldPos.y;
const float hoverRadius = halfSize + 8.0f;
if ((dx * dx + dy * dy) <= (hoverRadius * hoverRadius) && !pickup.displayName.empty()) {
std::string label = pickup.displayName;
if (amount > 1) {
label += " x" + std::to_string(amount);
}
const int fontSize = 16;
const int textWidth = MeasureText(label.c_str(), fontSize);
const int padX = 6;
const int padY = 4;
const int boxX = static_cast<int>(worldPos.x) - (textWidth / 2) - padX;
const int boxY = static_cast<int>(worldPos.y - halfSize) - fontSize - (padY * 2) - 6;
DrawRectangle(boxX, boxY, textWidth + padX * 2, fontSize + padY * 2, Fade(BLACK, 0.8f));
DrawRectangleLines(boxX, boxY, textWidth + padX * 2, fontSize + padY * 2, WHITE);
DrawText(label.c_str(), boxX + padX, boxY + padY, fontSize, RAYWHITE);
}
}
// --- 9. Тиковое обновление персонажа ---
void UpdatePlayerTick(Player& player, const PlayerInputState& input, Vector2 targetWorldPos, int screenWidth, int screenHeight, TriggerContext* ctx) {
    (void)screenWidth;
    (void)screenHeight;

    // 1. Обновление таймеров КД триггеров и слотов активок

for (auto it = player.triggerCooldowns.begin(); it != player.triggerCooldowns.end();) {
if (it->second > 1) {
it->second -= 1;
++it;
} else {
it = player.triggerCooldowns.erase(it);
}
}
for (ActiveItemSlot& slot : player.activeItems) {
if (slot.cooldownRemainingTicks > 0) {
slot.cooldownRemainingTicks -= 1;
}
}
// 2. Обновление временных баффов (duration_ticks) и откат по окончании
for (size_t i = 0; i < player.activeBuffs.size();) {
player.activeBuffs[i].remainingTicks -= 1;
if (player.activeBuffs[i].remainingTicks <= 0) {
ModifyPlayerResource(player, player.activeBuffs[i].modResId, -player.activeBuffs[i].appliedDelta);
player.activeBuffs.erase(player.activeBuffs.begin() + static_cast<ptrdiff_t>(i));
} else {
++i;
}
}
// 3. Расчёт вектора движения, угла moveAngle (0..3599) и позиции
Vector2 moveDir = { 0.0f, 0.0f };
if (input.moveUp) {
moveDir.y -= 1.0f;
}
if (input.moveDown) {
moveDir.y += 1.0f;
}
if (input.moveLeft) {
moveDir.x -= 1.0f;
}
if (input.moveRight) {
moveDir.x += 1.0f;
}
if (moveDir.x != 0.0f || moveDir.y != 0.0f) {
moveDir = NormalizeSafe(moveDir, { 0.0f, 0.0f });
player.moveAngle = VectorToAngle3600(moveDir);
}
    const float moveSpeedPx = FixedToFloat(player.currentStats.moveSpeed);
    player.position.x += moveDir.x * moveSpeedPx * PLAYER_TICK_DT;
    player.position.y += moveDir.y * moveSpeedPx * PLAYER_TICK_DT;

    // 4. Расчёт нормализованного вектора взгляда и угла lookAngle (0..3599) в мировых координатах
    const Vector2 toTarget = {
        targetWorldPos.x - player.position.x,
        targetWorldPos.y - player.position.y
    };
    player.lookDir = NormalizeSafe(toTarget, player.lookDir);
    player.lookAngle = VectorToAngle3600(player.lookDir);
// 6. Исполнение триггеров стакнутых пассивок (multiplier = stackCount)
if (ctx != nullptr && ctx->db != nullptr) {
ctx->player = &player;
auto runPassiveStackTriggers = [&](TriggerCondition eventType, int64_t eventVal) {
ctx->activeEvent = eventType;
ctx->eventValue = eventVal;
for (const PassiveItemStack& stack : player.passiveItems) {
if (stack.stackCount <= 0) {
continue;
}
auto itemIt = ctx->db->items.find(stack.itemId);
if (itemIt == ctx->db->items.end() || itemIt->second.isActive) {
continue;
}
for (int trigId : itemIt->second.triggers) {
ExecuteTrigger(trigId, *ctx, stack.stackCount, 0);
}
}
};
// Постоянный тиковый проход (PASSIVE, HP_LESS/GREATER, ENEMY_IN_RADIUS, ON_ENTITY_ALIVE и т.д.)
runPassiveStackTriggers(TriggerCondition::PASSIVE, 0);
// События удержания / отпускания атаки
if (input.attackHold) {
runPassiveStackTriggers(TriggerCondition::ON_ATTACK_HOLD, 0);
}
if (input.attackReleased) {
runPassiveStackTriggers(TriggerCondition::ON_ATTACK_RELEASE, 0);
}
// Отслеживание изменения ХП за тик (HP_DELTA_UP / HP_DELTA_DOWN)
const int32_t hpDiff = player.currentHp - player.prevTickHp;
if (hpDiff > 0) {
runPassiveStackTriggers(TriggerCondition::HP_DELTA_UP, hpDiff);
} else if (hpDiff < 0) {
runPassiveStackTriggers(TriggerCondition::HP_DELTA_DOWN, -hpDiff);
}
}
player.prevTickHp = player.currentHp;
}
void DrawPlayer(const Player& player) {
    const float halfSize = player.size * 0.5f;
    const Rectangle destRect = {
        player.position.x,
        player.position.y,
        player.size,
        player.size
    };
    const Vector2 origin = { halfSize, halfSize };

    // Отрисовка тела персонажа (текстура или программная заглушка)
    if (player.hasBodyTexture) {
        const Rectangle srcRect = {
            0.0f,
            0.0f,
            static_cast<float>(player.bodyTexture.width),
            static_cast<float>(player.bodyTexture.height)
        };
        DrawTexturePro(player.bodyTexture, srcRect, destRect, origin, 0.0f, WHITE);
    } else {
        DrawRectanglePro(destRect, origin, 0.0f, SKYBLUE);
        const Rectangle outlineRect = {
            player.position.x - halfSize,
            player.position.y - halfSize,
            player.size,
            player.size
        };
        DrawRectangleLinesEx(outlineRect, 2.0f, DARKBLUE);
    }

    // Расчёт позиции индикатора взгляда внутри квадрата
    const float eyeRadius = player.size * 0.14f;
    const float eyeOffset = halfSize - eyeRadius - 4.0f;
    const Vector2 eyeCenter = {
        player.position.x + player.lookDir.x * eyeOffset,
        player.position.y + player.lookDir.y * eyeOffset
    };

    // Отрисовка индикатора взгляда (текстура или кружок-заглушка)
    if (player.hasEyeTexture) {
        const float eyeDiameter = eyeRadius * 2.0f;
        const Rectangle eyeSrc = {
            0.0f,
            0.0f,
            static_cast<float>(player.eyeTexture.width),
            static_cast<float>(player.eyeTexture.height)
        };
        const Rectangle eyeDest = {
            eyeCenter.x,
            eyeCenter.y,
            eyeDiameter,
            eyeDiameter
        };
        const Vector2 eyeOrigin = { eyeRadius, eyeRadius };
        const float angleDeg = std::atan2(player.lookDir.y, player.lookDir.x) * RAD2DEG;
        DrawTexturePro(player.eyeTexture, eyeSrc, eyeDest, eyeOrigin, angleDeg, WHITE);
    } else {
        DrawCircleV(eyeCenter, eyeRadius, YELLOW);
        DrawCircleLines(static_cast<int>(eyeCenter.x), static_cast<int>(eyeCenter.y), eyeRadius, BLACK);
    }
}
