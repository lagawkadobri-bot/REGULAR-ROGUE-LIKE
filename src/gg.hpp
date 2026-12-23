#pragma once

#include "raylib.h"
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

// Фиксированная длительность 1 логического тика (0.01 сек = 100 тиков/сек)
constexpr float PLAYER_TICK_DT = 0.01f;
constexpr uint32_t RNG_ROLL_MAX = 1000000000u; // Диапазон бросков: 0 .. 999 999 999 (1 миллиард)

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

// --- 2. Быстрый детерминированный рандом (0 .. 999 999 999) ---
struct FastRng {
    uint32_t state = 0x9E3779B9u; // Не должно быть равно 0
};

// Возвращает число строго в [0, 999999999] без использования системного времени
uint32_t NextRoll(FastRng& rng);

// Проверка шанса с учётом удачи: threshold = chance + (luck * luckScale) / 1000
bool CheckChanceRoll(uint32_t roll, int64_t chance, int32_t luck, int32_t luckScale);

// Проверка попадания roll в [minVal, maxVal] с учётом удачи
bool CheckRollRange(uint32_t roll, uint32_t minVal, uint32_t maxVal, int32_t luck, int32_t luckScale = 100000);

// --- 3. Единый индекс ресурсов/статов (0..10 — статы, >= 11 — пользовательские валюты) ---
enum ResourceId : int {
    RES_CURRENT_HP      = 0,
    RES_MAX_HP          = 1,
    RES_MOVE_SPEED      = 2,
    RES_DAMAGE_MULT     = 3,
    RES_FIRE_RATE_DIV   = 4,
    RES_PROJ_SPEED_MULT = 5,
    RES_PROJ_SIZE_MULT  = 6,
    RES_RANGE_MULT      = 7,
    RES_LUCK            = 8,
    RES_CRIT_CHANCE     = 9,
    RES_CRIT_MULT       = 10,
    RES_CURRENCY_START  = 11
};

// --- 4. Характеристики персонажа (в тысячных, кроме шансов 0..999999999) ---
struct PlayerStats {
    int32_t maxHp = 3000;              // 3.0 ХП
    int32_t spawnHp = 3000;            // 3.0 стартового ХП
    int32_t moveSpeed = 300000;        // 300.0 пикс/сек
    int32_t damageMult = 1000;         // Множитель урона (1000 = x1.0)
    int32_t fireRateDiv = 1000;        // Делитель скорострельности (1000 = x1.0)
    int32_t projSpeedMult = 1000;      // Множитель скорости снаряда (1000 = x1.0)
    int32_t projSizeMult = 1000;       // Множитель размера снаряда (1000 = x1.0)
    int32_t rangeMult = 1000;          // Множитель дальности атаки (1000 = x1.0)
    int32_t luck = 0;                  // Удача в тысячных (1000 = +1.0 удачи)
    int32_t critChance = 50000000;     // Шанс крита в диапазоне 0 .. 999999999 (50000000 = 5%)
    int32_t critMult = 2000;           // Множитель крита (2000 = x2.0)
};

// --- 5. Система триггеров (config/triggers.txt) ---
enum class TriggerCondition {
    PASSIVE,
    HP_LESS,
    HP_GREATER,
    HP_PCT_LESS,
    HP_PCT_GREATER,
    ON_HURT_GREATER,
    ON_HURT_LESS,
    ON_ENTITY_HIT,
    ON_ENTITY_ALIVE,
    HP_DELTA_UP,
    HP_DELTA_DOWN,
    ENEMY_IN_RADIUS,
    ON_ATTACK_HOLD,
    ON_ATTACK_RELEASE
};

struct TriggerCallEntry {
    int triggerId = 0;
    int32_t callMult = 1;
};

struct TriggerActionBranch {
    std::vector/*<TriggerCallEntry>*/<TriggerCallEntry> callTriggers; // До 10 дочерних триггеров с call_mult
    int modResId = -1;                          // -1 = не изменять ресурс
    int64_t modResVal = 0;                      // Значение изменения ресурса/стата
    int spawnEntityId = 0;                      // 0 = не спавнить сущность
    int32_t spawnCount = 0;                     // Базовое количество спавна
    int spawnBlockId = 0;                       // 0 = не спавнить блок
};

struct TriggerDef {
    int id = 0;
    TriggerCondition condition = TriggerCondition::PASSIVE;
    int64_t condX = 0;
    int64_t condY = 0;
    std::vector<int> condList;

    int32_t cooldownTicks = 0;
    int32_t firerateScale = 0; // В тысячных (0 = не зависит от fireRateDiv, 1000 = 100% влияния)
    int32_t durationTicks = 0;
    bool workOffscreen = false;

    int64_t chance = 1000000000LL; // 0 .. 999999999 (1000000000 = гарантированно)
    int32_t luckScale = 0;

    TriggerActionBranch onSuccess{};
    TriggerActionBranch onFail{};
};

struct ActiveTimedBuff {
    int triggerId = 0;
    int modResId = -1;
    int64_t appliedDelta = 0;
    int32_t remainingTicks = 0;
};

// --- 6. Система предметов (config/items.txt), пассивный стакинг и слоты активок (Dota-style) ---
struct ItemDef {
    int id = 0;
    std::string name;
    std::string description;
    int tier = 0; // 0 .. 10
    std::string texturePath;
    Texture2D texture = { 0 };
    bool hasTexture = false;

    std::vector<int> triggers;     // ID триггеров предмета
    bool isActive = false;
    int activeSlotsCost = 1;       // Сколько слотов занимает активка (например, 1 или 2)
    int32_t activeCooldownTicks = 0;
    int costResourceId = RES_CURRENT_HP; // 0..10 — стат, >= 11 — валюта
    int64_t costAmount = 0;
};

struct PassiveItemStack {
    int itemId = 0;
    int32_t stackCount = 1;
};

struct ActiveItemSlot {
    int itemId = 0;
    int32_t cooldownRemainingTicks = 0;
};

// --- 7. Дроп-листы (config/drops.txt) и лут на полу (config/pickups.txt) ---
enum class DropTargetType {
    ITEM,
    RESOURCE
};

struct DropRule {
    uint32_t minRoll = 0;
    uint32_t maxRoll = 999999999u;
    int32_t luckScale = 0;
    DropTargetType dropType = DropTargetType::RESOURCE;
    int targetId = 0;
    int64_t amountMin = 1;
    int64_t amountMax = 1;
};

struct DropTableDef {
    int id = 0;
    std::vector<DropRule> rules;
};

struct DropResult {
    DropTargetType dropType = DropTargetType::RESOURCE;
    int targetId = 0;
    int64_t amount = 0;
};

struct PickupDef {
    int id = 0;
    std::string displayName;
    std::string texturePath;
    Texture2D texture = { 0 };
    bool hasTexture = false;
    DropTargetType targetType = DropTargetType::RESOURCE;
    int targetId = 0;
    int64_t defaultAmount = 1;
};

// --- 7.5. Шаблоны персонажей (config/characters.txt) ---
struct CharacterDef {
    int id = 0;
    std::string name;
    std::string description;
    std::string portraitPath;
    Texture2D portrait = { 0 };
    bool hasPortrait = false;

    PlayerStats baseStats{};
    int maxActiveSlots = 2; // 0 .. 10
    std::vector/*<int>*/<int> startingItems; // ID стартовых пассивок/активок из items.txt
};

// --- 8. База конфигов ядра ---
struct GameConfigDatabase {
    std::unordered_map/*<int, TriggerDef>*/<int, TriggerDef> triggers;
    std::unordered_map/*<int, ItemDef>*/<int, ItemDef> items;
    std::unordered_map/*<int, DropTableDef>*/<int, DropTableDef> drops;
    std::unordered_map/*<int, PickupDef>*/<int, PickupDef> pickups;
    std::vector/*<CharacterDef>*/<CharacterDef> characters; // Упорядоченный список для меню выбора персонажа
};

// --- 9. Игрок и контекст выполнения триггеров ---
struct PlayerInputState {
    bool moveUp = false;
    bool moveDown = false;
    bool moveLeft = false;
    bool moveRight = false;
    bool attackHold = false;
    bool attackReleased = false;
};

struct Player {
    Vector2 position = { 0.0f, 0.0f }; // Центр квадрата персонажа
    float size = 50.0f;                // Длина стороны квадрата
    Vector2 lookDir = { 1.0f, 0.0f };  // Нормализованный вектор взгляда на курсор
    int32_t moveAngle = 0;             // Угол движения 0..3599 (десятые доли градуса)
    int32_t lookAngle = 0;             // Угол взгляда на курсор 0..3599

    PlayerStats baseStats{};
    PlayerStats currentStats{};
    int32_t currentHp = 3000;
    std::unordered_map<int, int64_t> currencies; // Валюты с ID >= 11

    std::vector<PassiveItemStack> passiveItems;  // Стакающиеся пассивки
    int maxActiveSlots = 6;                      // Настраиваемое число слотов (0..10)
    std::vector<ActiveItemSlot> activeItems;     // Активки (индексы 0..9 под кнопки)

    std::unordered_map<int, int32_t> triggerCooldowns; // КД триггеров в тиках
    std::vector<ActiveTimedBuff> activeBuffs;          // Временные баффы от duration_ticks
    int32_t prevTickHp = 3000;

    Texture2D bodyTexture = { 0 };
    Texture2D eyeTexture = { 0 };
    bool hasBodyTexture = false;
    bool hasEyeTexture = false;
};

struct TriggerContext {
    Player* player = nullptr;
    GameConfigDatabase* db = nullptr;
    FastRng* rng = nullptr;

    TriggerCondition activeEvent = TriggerCondition::PASSIVE;
    int64_t eventValue = 0;     // Например, величина урона для ON_HURT_* или дельта ХП
    int eventEntityId = 0;      // ID сущности для ON_ENTITY_HIT / ON_ENTITY_ALIVE
    bool isOffscreen = false;   // Находится ли источник вне экрана

    // Внешние колбэки для связи с модулем мобов/снарядов без жёстких зависимостей
    std::function<void(int blockId, Vector2 worldPos, int32_t lookAngle)> onSpawnBlock;
    std::function<void(int entityId, int32_t count, Vector2 pos, int32_t angle)> onSpawnEntity;
    std::function<bool(int entityId)> checkEntityAlive;
    std::function<int(Vector2 center, float radius)> countEnemiesInRadius;
};

// --- Публичные функции модуля ---

// Единый доступ и изменение ресурсов/статов (0..10 — статы, >= 11 — валюты)
int64_t GetPlayerResource(const Player& p, int resId);
void ModifyPlayerResource(Player& p, int resId, int64_t delta);

// Парсинг конфигов (config/triggers.txt, config/items.txt, config/drops.txt, config/pickups.txt, config/characters.txt)
bool LoadTriggersConfig(const std::string& path, GameConfigDatabase& db);
bool LoadItemsConfig(const std::string& path, GameConfigDatabase& db);
bool LoadDropsConfig(const std::string& path, GameConfigDatabase& db);
bool LoadPickupsConfig(const std::string& path, GameConfigDatabase& db);
bool LoadCharactersConfig(const std::string& path, GameConfigDatabase& db);
bool LoadAllPlayerConfigs(GameConfigDatabase& db, const std::string& configDir = "config");
void UnloadAllPlayerConfigs(GameConfigDatabase& db);

// Единая мульти-функция воспроизведения триггеров с масштабированием multiplier
void ExecuteTrigger(int triggerId, TriggerContext& ctx, int32_t multiplier = 1, int depth = 0);

// Инициализация и выгрузка персонажа
Player InitPlayer(Vector2 startPos);
Player InitPlayerFromCharacter(const CharacterDef& charDef, const GameConfigDatabase& db, Vector2 startPos);
void UnloadPlayer(Player& player);

// Подбор предметов (стакинг пассивок или установка в слоты активок) и активация слота
bool GiveItemToPlayer(Player& player, const GameConfigDatabase& db, int itemId, int32_t count = 1);
int GetUsedActiveSlots(const Player& player, const GameConfigDatabase& db);
bool UseActiveItem(Player& player, int slotIndex, TriggerContext& ctx);

// Генерация дропа по таблице drops.txt с учётом FastRng и удачи персонажа
std::vector<DropResult> RollDropTable(int dropId, const GameConfigDatabase& db, FastRng& rng, int32_t luck);
// Отрисовка лежащего на полу лута (pickups.txt) с текстом при наведении курсора
void DrawWorldPickup(const PickupDef& pickup, Vector2 worldPos, Vector2 virtualCursorPos, int64_t amount = 1);
// Тиковое обновление персонажа с фиксированным шагом PLAYER_TICK_DT (0.01 сек) в бесконечном мире
void UpdatePlayerTick(Player& player, const PlayerInputState& input, Vector2 targetWorldPos, int screenWidth = 0, int screenHeight = 0, TriggerContext* ctx = nullptr);
// Отрисовка персонажа и индикатора направления взгляда
void DrawPlayer(const Player& player);