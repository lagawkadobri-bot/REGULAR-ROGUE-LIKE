#include "gg.hpp"
#include <algorithm>
#include <cmath>

namespace {
    Vector2 NormalizeSafe(Vector2 v, Vector2 fallback = { 0.0f, 0.0f }) {
        const float lenSq = v.x * v.x + v.y * v.y;
        if (lenSq <= 1e-8f) {
            return fallback;
        }
        const float invLen = 1.0f / std::sqrt(lenSq);
        return { v.x * invLen, v.y * invLen };
    }

    float ClampFloat(float value, float minVal, float maxVal) {
        if (maxVal < minVal) {
            return (minVal + maxVal) * 0.5f;
        }
        if (value < minVal) {
            return minVal;
        }
        if (value > maxVal) {
            return maxVal;
        }
        return value;
    }

    int32_t* GetStatFieldPtr(PlayerStats& stats, PlayerStatField field) {
        switch (field) {
            case PlayerStatField::MAX_HP:               return &stats.maxHp;
            case PlayerStatField::SPAWN_HP:             return &stats.spawnHp;
            case PlayerStatField::MOVE_SPEED:           return &stats.moveSpeed;
            case PlayerStatField::REGEN_INTERVAL_TICKS: return &stats.regenIntervalTicks;
            case PlayerStatField::REGEN_AMOUNT:         return &stats.regenAmount;
            case PlayerStatField::DAMAGE_MULT:          return &stats.damageMult;
            case PlayerStatField::FIRE_RATE_DIV:        return &stats.fireRateDiv;
            case PlayerStatField::PROJ_SPEED_MULT:      return &stats.projSpeedMult;
            case PlayerStatField::PROJ_SIZE_MULT:       return &stats.projSizeMult;
            case PlayerStatField::RANGE_MULT:           return &stats.rangeMult;
            case PlayerStatField::LUCK:                 return &stats.luck;
            case PlayerStatField::CRIT_CHANCE:          return &stats.critChance;
            case PlayerStatField::CRIT_MULT:            return &stats.critMult;
        }
        return nullptr;
    }

    void ApplyStatModifier(PlayerStats& stats, const StatModifier& mod) {
        int32_t* target = GetStatFieldPtr(stats, mod.field);
        if (!target) {
            return;
        }
        switch (mod.op) {
            case StatModOp::ADD_FLAT:
            case StatModOp::POST_ADD:
                *target += mod.value;
                break;
            case StatModOp::MULT_SELF:
                *target = FixedMul(*target, mod.value);
                break;
        }
    }
}

uint32_t NextRoll(FastRng& rng) {
    // Xorshift32 с защитой от нулевого состояния и без привязки ко времени
    uint32_t x = rng.state;
    if (x == 0u) {
        x = 0x9E3779B9u;
    }
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng.state = x;

    // Умножение Лемера (fixed-point 32-bit -> равномерное распределение)
    return static_cast<uint32_t>((static_cast<uint64_t>(x) * static_cast<uint64_t>(RNG_ROLL_MAX)) >> 32);
}

bool CheckRollRange(uint32_t roll, uint32_t minVal, uint32_t maxVal, int32_t luck) {
    if (roll >= RNG_ROLL_MAX || minVal > maxVal) {
        return false;
    }

    // 1.0 удачи (luck = 1000) расширяет верхний порог на +1% от шкалы 10 000 000 (+100 000)
    const int64_t luckBonus = (static_cast<int64_t>(luck) * 100000) / 1000;
    const int64_t adjustedMax = static_cast<int64_t>(maxVal) + luckBonus;

    if (adjustedMax < static_cast<int64_t>(minVal)) {
        return false;
    }

    const uint32_t clampedMax = (adjustedMax >= static_cast<int64_t>(RNG_ROLL_MAX))
        ? (RNG_ROLL_MAX - 1u)
        : static_cast<uint32_t>(adjustedMax);

    return (roll >= minVal && roll <= clampedMax);
}

Player InitPlayer(Vector2 startPos) {
    Player player{};
    player.position = startPos;
    player.size = 50.0f;
    player.lookDir = { 1.0f, 0.0f };

    player.baseStats = PlayerStats{};
    player.currentStats = player.baseStats;
    player.currentHp = std::min(player.currentStats.spawnHp, player.currentStats.maxHp);
    player.regenTimerTicks = 0;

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

void RecalculatePlayerStats(Player& player) {
    const int32_t oldMaxHp = player.currentStats.maxHp;

    // 1. Сброс к базовым статам персонажа
    player.currentStats = player.baseStats;

    // 2. Сортировка предметов по приоритету (стабильная, чтобы сохранять порядок подбора)
    std::stable_sort(player.items.begin(), player.items.end(), [](const ItemDef& a, const ItemDef& b) {
        return a.priority < b.priority;
    });

    // 3. Последовательное применение модификаторов и кастомных формул предметов
    for (const ItemDef& item : player.items) {
        for (const StatModifier& mod : item.modifiers) {
            ApplyStatModifier(player.currentStats, mod);
        }
        if (item.customApply) {
            item.customApply(player.currentStats);
        }
    }

    // 4. Защита от некорректных граничных значений
    if (player.currentStats.maxHp < 1) {
        player.currentStats.maxHp = 1;
    }
    if (player.currentStats.moveSpeed < 0) {
        player.currentStats.moveSpeed = 0;
    }
    if (player.currentStats.fireRateDiv < 1) {
        player.currentStats.fireRateDiv = 1;
    }
    if (player.currentStats.critChance < 0) {
        player.currentStats.critChance = 0;
    } else if (player.currentStats.critChance > static_cast<int32_t>(RNG_ROLL_MAX)) {
        player.currentStats.critChance = static_cast<int32_t>(RNG_ROLL_MAX);
    }

    // 5. Корректное обновление currentHp при изменении maxHp
    if (player.currentStats.maxHp > oldMaxHp) {
        player.currentHp += (player.currentStats.maxHp - oldMaxHp);
    }
    if (player.currentHp > player.currentStats.maxHp) {
        player.currentHp = player.currentStats.maxHp;
    }
}

void AddItemToPlayer(Player& player, const ItemDef& item) {
    player.items.push_back(item);
    RecalculatePlayerStats(player);
}

ItemDef CreateTestItem(int testId) {
    if (testId == 1) {
        ItemDef item{};
        item.id = 1;
        item.name = "Test: Heart & Swiftness";
        item.priority = 10;
        item.modifiers = {
            { PlayerStatField::MAX_HP, StatModOp::ADD_FLAT, 1000 },       // +1.0 maxHp
            { PlayerStatField::MOVE_SPEED, StatModOp::MULT_SELF, 1200 },  // x1.2 скорости
            { PlayerStatField::REGEN_INTERVAL_TICKS, StatModOp::ADD_FLAT, 200 }, // Раз в 2.0 сек
            { PlayerStatField::REGEN_AMOUNT, StatModOp::ADD_FLAT, 250 }   // +0.25 ХП за тик регена
        };
        return item;
    }

    ItemDef item{};
    item.id = 2;
    item.name = "Test: Glass Cannon";
    item.priority = 50;
    item.modifiers = {
        { PlayerStatField::DAMAGE_MULT, StatModOp::MULT_SELF, 1500 }, // x1.5 урона
        { PlayerStatField::LUCK, StatModOp::ADD_FLAT, 2000 },         // +2.0 удачи
        { PlayerStatField::CRIT_CHANCE, StatModOp::ADD_FLAT, 1000000 } // +10% крита
    };
    item.customApply = [](PlayerStats& stats) {
        // Кастомный эффект поверх уже посчитанных множителей: +50% к множителю крита
        stats.critMult = FixedMul(stats.critMult, 1500);
    };
    return item;
}

void UpdatePlayerTick(Player& player, const PlayerInputState& input, Vector2 virtualCursorPos, int screenWidth, int screenHeight) {
    // 1. Тиковая регенерация ХП (1 тик = PLAYER_TICK_DT = 0.01 сек)
    if (player.currentStats.regenIntervalTicks > 0 && player.currentStats.regenAmount > 0 && player.currentHp > 0) {
        player.regenTimerTicks += 1;
        if (player.regenTimerTicks >= player.currentStats.regenIntervalTicks) {
            player.regenTimerTicks = 0;
            player.currentHp = std::min(player.currentStats.maxHp, player.currentHp + player.currentStats.regenAmount);
        }
    } else {
        player.regenTimerTicks = 0;
    }

    // 2. Расчёт вектора движения без привязки к конкретным клавишам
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

    moveDir = NormalizeSafe(moveDir, { 0.0f, 0.0f });

    const float moveSpeedPx = FixedToFloat(player.currentStats.moveSpeed);
    player.position.x += moveDir.x * moveSpeedPx * PLAYER_TICK_DT;
    player.position.y += moveDir.y * moveSpeedPx * PLAYER_TICK_DT;

    // 3. Ограничение границами экрана (с учётом половины размера квадрата)
    const float halfSize = player.size * 0.5f;
    player.position.x = ClampFloat(player.position.x, halfSize, static_cast<float>(screenWidth) - halfSize);
    player.position.y = ClampFloat(player.position.y, halfSize, static_cast<float>(screenHeight) - halfSize);

    // 4. Расчёт нормализованного вектора взгляда на виртуальный курсор
    const Vector2 toCursor = {
        virtualCursorPos.x - player.position.x,
        virtualCursorPos.y - player.position.y
    };
    player.lookDir = NormalizeSafe(toCursor, player.lookDir);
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
