#pragma once

#include "raylib.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// Фиксированная длительность 1 логического тика (0.01 сек = 100 тиков/сек)
constexpr float PLAYER_TICK_DT = 0.01f;
constexpr uint32_t RNG_ROLL_MAX = 10000000u; // Диапазон бросков: 0 .. 9 999 999

// --- 1. Математика фиксированной точки (тысячные в int32_t, 1000 = 1.0) ---
inline int32_t FixedMul(int32_t a, int32_t b) {
    return static_cast<int32_t>((static_cast<int64_t>(a) * static_cast<int64_t>(b)) / 1000);
}

inline int32_t FixedDiv(int32_t a, int32_t b) {
    if (b == 0) {
        return 0;
    }
    return static_cast<int32_t>((static_cast<int64_t>(a) * 1000) / static_cast<int64_t>(b));
}

inline float FixedToFloat(int32_t v) {
    return static_cast<float>(v) / 1000.0f;
}

// --- 2. Быстрый детерминированный рандом (0 .. 9 999 999) ---
struct FastRng {
    uint32_t state = 0x9E3779B9u; // Не должно быть равно 0
};

// Возвращает число строго в [0, 9999999] без использования системного времени
uint32_t NextRoll(FastRng& rng);

// Проверка попадания roll в [minVal, maxVal] с расширением порога от luck (в тысячных)
bool CheckRollRange(uint32_t roll, uint32_t minVal, uint32_t maxVal, int32_t luck);

// --- 3. Характеристики персонажа (в тысячных, кроме тиков и шансов 0..10000000) ---
struct PlayerStats {
    int32_t maxHp = 3000;              // 3.0 ХП
    int32_t spawnHp = 3000;            // 3.0 стартового ХП
    int32_t moveSpeed = 300000;        // 300.0 пикс/сек
    int32_t regenIntervalTicks = 0;    // Интервал регенерации в тиках (1 тик = 0.01 сек, 0 = выкл)
    int32_t regenAmount = 0;           // Восстановление ХП в тысячных за срабатывание
    int32_t damageMult = 1000;         // Множитель урона (1000 = x1.0)
    int32_t fireRateDiv = 1000;        // Делитель скорострельности (1000 = x1.0)
    int32_t projSpeedMult = 1000;      // Множитель скорости снаряда (1000 = x1.0)
    int32_t projSizeMult = 1000;       // Множитель размера снаряда (1000 = x1.0)
    int32_t rangeMult = 1000;          // Множитель дальности атаки (1000 = x1.0)
    int32_t luck = 0;                  // Удача в тысячных (1000 = +1.0 удачи)
    int32_t critChance = 500000;       // Шанс крита в диапазоне 0 .. 10000000 (500000 = 5%)
    int32_t critMult = 2000;           // Множитель крита (2000 = x2.0)
};

// --- 4. Система модификаторов и предметов (Isaac-style) ---
enum class StatModOp {
    ADD_FLAT,
    MULT_SELF,
    POST_ADD
};

enum class PlayerStatField {
    MAX_HP,
    SPAWN_HP,
    MOVE_SPEED,
    REGEN_INTERVAL_TICKS,
    REGEN_AMOUNT,
    DAMAGE_MULT,
    FIRE_RATE_DIV,
    PROJ_SPEED_MULT,
    PROJ_SIZE_MULT,
    RANGE_MULT,
    LUCK,
    CRIT_CHANCE,
    CRIT_MULT
};

struct StatModifier {
    PlayerStatField field = PlayerStatField::DAMAGE_MULT;
    StatModOp op = StatModOp::ADD_FLAT;
    int32_t value = 0;
};

struct ItemDef {
    int id = 0;
    std::string name;
    int priority = 100; // Меньшее значение применяется раньше
    std::vector<StatModifier> modifiers;
    std::function<void(PlayerStats&)> customApply;
};

struct PlayerInputState {
    bool moveUp = false;
    bool moveDown = false;
    bool moveLeft = false;
    bool moveRight = false;
};

struct Player {
    Vector2 position = { 0.0f, 0.0f }; // Центр квадрата персонажа
    float size = 50.0f;                // Длина стороны квадрата
    Vector2 lookDir = { 1.0f, 0.0f };  // Нормализованный вектор взгляда на курсор

    PlayerStats baseStats{};
    PlayerStats currentStats{};
    int32_t currentHp = 3000;
    int32_t regenTimerTicks = 0;
    std::vector<ItemDef> items;

    Texture2D bodyTexture = { 0 };
    Texture2D eyeTexture = { 0 };
    bool hasBodyTexture = false;
    bool hasEyeTexture = false;
};

// Инициализация персонажа и загрузка текстур (или активация заглушек)
Player InitPlayer(Vector2 startPos);

// Выгрузка загруженных текстур персонажа
void UnloadPlayer(Player& player);

// Добавление предмета и пересчёт статов
void AddItemToPlayer(Player& player, const ItemDef& item);

// Полный пересчёт currentStats из baseStats с применением всех предметов по priority
void RecalculatePlayerStats(Player& player);

// Генерация тестовых предметов-пустышек для проверки системы пересчёта (testId: 1 или 2)
ItemDef CreateTestItem(int testId);

// Тиковое обновление персонажа с фиксированным шагом PLAYER_TICK_DT (0.01 сек)
void UpdatePlayerTick(Player& player, const PlayerInputState& input, Vector2 virtualCursorPos, int screenWidth, int screenHeight);

// Отрисовка персонажа и индикатора направления взгляда
void DrawPlayer(const Player& player);
