#pragma once

#include "raylib.h"
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <functional>

namespace MobSystem
{
	// Базовые константы фиксированной точки (1000 = 1.0) и углов (0..3599 = 0..359.9 град.)
	constexpr int32_t FIXED_ONE = 1000;
	constexpr int32_t ANGLE_MAX = 3600;
	constexpr float CHUNK_SIZE = 512.0f;
	constexpr float GRID_CELL_SIZE = 48.0f;

	enum class HitboxType : uint8_t
	{
		CIRCLE = 0,
		SQUARE = 1
	};

	enum class WalkType : uint8_t
	{
		WANDER = 0,
		CHASE = 1,
		KEEP_DISTANCE = 2,
		LINEAR = 3,
		STATIC = 4
	};

	enum class ChunkSimLod : uint8_t
	{
		FROZEN = 0, // > 2 экранов: 0% нагрузки
		BUFFER = 1, // ~1-2 экрана: редкий тик (раз в 8 тиков), только work_offscreen триггеры
		ACTIVE = 2  // Экран + 1-2 чанка: полный обсчёт каждый тик на пуле потоков
	};

	// Базовые статы сущности (в единицах фиксированной точки, 1000 = 1.0)
	struct EntityBaseStats
	{
		int64_t max_hp = 10000;
		int32_t damage_mult = 1000;
		int32_t firerate_div = 1000;
		int32_t proj_speed_mult = 1000;
		int32_t proj_size_mult = 1000;
		int32_t range_mult = 1000;
		int32_t luck = 0;
		int32_t crit_chance = 0;
		int32_t crit_mult = 2000;
	};

	// Flyweight-шаблон сущности из config/entities.txt [ENTITY]
	struct EntityTemplate
	{
		int id = 0;
		std::string name = "Unknown";
		std::string texture_path = "";
		Texture2D texture = { 0 };
		bool has_texture = false;
		Color color = WHITE;

		HitboxType hitbox_type = HitboxType::CIRCLE;
		float radius = 16.0f; // R: радиус для круга или половина стороны для квадрата

		WalkType walk_type = WalkType::WANDER;
		int32_t walk_param_x = 60; // Тики для WANDER, разброс угла [0..1800] для CHASE, дистанция для KEEP_DISTANCE
		float base_speed = 100.0f; // Пикселей/сек

		std::vector<int> enemy_ids; // 0 = игрок, 1 = все кроме игрока, >1 = конкретные template_id
		bool despawn_on_hit = true;
		int64_t contact_damage = 0;
		bool damage_non_enemies = false;

		EntityBaseStats stats;
		int32_t lifetime_ticks = 0; // 0 = бесконечно
		int drop_id = 0;

		std::vector<std::vector<int>> item_builds; // Наборы ID предметов/триггеров по индексам билдов

		// Коэффициенты наследования "отец -> сын" (в тысячных, 0 = не наследует)
		int32_t inherit_size = 0;
		int32_t inherit_damage = 0;
		int32_t inherit_speed = 0;
		int32_t inherit_hp = 0;
		int32_t inherit_lifetime = 0;

		float detect_radius = 450.0f;
	};

	// Параметры наследования при спавне от родителя
	struct SpawnInheritParams
	{
		bool has_parent = false;
		int parent_entity_id = -1;
		int32_t parent_look_angle = 0;
		float parent_radius = 16.0f;
		float parent_speed = 100.0f;
		EntityBaseStats parent_stats;
		int32_t parent_remaining_lifetime = 0;
	};

	// Живая сущность (минимальный слепок состояния без копирования векторов конфига)
	struct LiveEntity
	{
		int uid = 0;
		int template_id = 0;
		int parent_uid = -1;
		bool alive = true;

		Vector2 position = { 0.0f, 0.0f };
		Vector2 velocity = { 0.0f, 0.0f };

		int32_t moveAngle = 0; // 0..3599
		int32_t lookAngle = 0; // 0..3599

		float radius = 16.0f;
		float speed = 100.0f;
		int64_t hp = 10000;
		EntityBaseStats stats;

		int32_t age_ticks = 0;
		int32_t max_lifetime_ticks = 0; // 0 = бесконечно
		int32_t ai_timer_ticks = 0;
		int32_t hit_cooldown_ticks = 0;
		int active_build_index = 0;

		bool was_frozen = false; // Флаг пробуждения при выходе из замороженной зоны
		int64_t chunk_key = 0;
	};

	// Лежащий на полу лут / пикап
	struct WorldPickup
	{
		int uid = 0;
		int pickup_id = 0;
		int count = 1;
		Vector2 position = { 0.0f, 0.0f };
		float radius = 14.0f;
		Color tint = GOLD;
		int32_t age_ticks = 0;
	};

	// Шаблон разрушаемого/интерактивного блока из config/blocks.txt [BLOCK]
	struct BlockTemplate
	{
		int id = 0;
		std::string name = "Block";
		int size_x = 1; // Размер хитбокса в клетках сетки по X
		int size_y = 1; // Размер хитбокса в клетках сетки по Y

		std::string texture_path = "";
		Texture2D texture = { 0 };
		bool has_texture = false;
		bool stretch_texture = true; // 1 = растягивать на весь хитбокс, 0 = рисовать по центру в исходном размере
		Color fallback_color = GRAY;

		std::vector<int> break_by_entity_ids; // 0 = игрок, -1 = любая сущность, >0 = конкретные template_id
		int drop_id = 0;

		std::string break_sound_path = "";
		Sound break_sound = { 0 };
		bool has_break_sound = false;

		int64_t damage_on_touch = 0; // Урон при касании (0 = нет урона)
		bool is_solid = true;        // 1 = блокирует движение (AABB выталкивание), 0 = проходимый (шипы/ловушка)
	};

	// Установленный в мире блок (привязан к координатам сетки GRID_CELL_SIZE)
	struct LiveBlock
	{
		int template_id = 0;
		int32_t cell_x = 0;
		int32_t cell_y = 0;
		bool broken = false;
		int32_t damage_cooldown_ticks = 0;
	};

	// Настройка одного слоя (октавы) 2D шума Перлина
	struct NoiseLayerConfig
	{
		float frequency = 0.001f; // Масштаб / длинность волн
		float amplitude = 1.0f;   // Сила / шершавость слоя
		float offset_x = 0.0f;    // Смещение координат по X
		float offset_y = 0.0f;    // Смещение координат по Y
	};

	// Конфигурация 4-слойного шума Перлина (секция [NOISE] в config/biomes.txt)
	struct WorldNoiseConfig
	{
		uint32_t seed = 1337u;
		NoiseLayerConfig layers[4] = {
			{ 0.0004f, 0.55f,   0.0f,   0.0f },
			{ 0.0012f, 0.25f, 137.0f, 293.0f },
			{ 0.0035f, 0.13f, 521.0f, 881.0f },
			{ 0.0100f, 0.07f, 997.0f, 419.0f }
		};
		float domain_warp = 120.0f; // Искривление пространства для органичных границ биомов
	};

	// Правило детерминированного спавна блоков в биоме по значению шума
	struct BiomeBlockRule
	{
		int block_id = 0;
		int noise_layer = -1;   // -1 = общий 4-слойный шум, 0..3 = конкретная октава
		float min_val = 0.65f;  // Нижний порог шума [-1.0 .. 1.0]
		float max_val = 1.0f;   // Верхний порог шума [-1.0 .. 1.0]
	};

	// Правило разрежённого детерминированного спавна объектов/сундуков по макро-секторам
	struct BiomeAmbientGridRule
	{
		int entity_id = 0;
		int grid_spacing = 20;        // Размер макро-сектора в клетках (не более 1 объекта на сектор)
		uint32_t chance = 150000000u; // Шанс в диапазоне 0 .. 999 999 999
	};

	// Правило рулетки спавна в биоме (0 .. 999 999 999)
	struct BiomeSpawnRule
	{
		uint32_t min_roll = 0;
		uint32_t max_roll = 999999999u;
		int entity_id = 0;
	};

	// Шаблон биома из config/biomes.txt [BIOME]
	struct BiomeDef
	{
		int id = 0;
		std::string name = "Plains";
		Color ground_color = { 34, 42, 34, 255 };

		float noise_min = -1.0f; // Нижний порог 4-слойного шума для выбора биома
		float noise_max = 1.0f;  // Верхний порог 4-слойного шума для выбора биома

		std::vector<std::string> ground_tile_paths;
		std::vector<Texture2D> ground_tiles;
		std::vector<bool> ground_tiles_loaded;

		std::vector<BiomeBlockRule> block_rules;          // Детерминированные блоки по шуму
		std::vector<BiomeAmbientGridRule> ambient_grid;   // Разрежённые сундуки/бочки по макро-секторам
		std::vector<BiomeSpawnRule> ambient_spawns;       // Резервные правила объектов окружения
		std::vector<BiomeSpawnRule> wave_spawns;          // Мобы, идущие со сторон за экраном
	};
	// Событие урона по игроку (если enemy_ids содержит 0 или касание блока с damage_on_touch)
	struct PlayerHitEvent
	{
		int source_uid = 0;
		int source_template_id = 0;
		int64_t raw_damage = 0;
		Vector2 hit_pos = { 0.0f, 0.0f };
	};

	// Контекст интеграции с игроком и внешними системами (gg.hpp / triggers.txt / pickups.txt)
	struct EntityWorldContext
	{
		Vector2 player_pos = { 0.0f, 0.0f };
		float player_radius = 16.0f;
		bool player_alive = true;
		int32_t player_luck = 0;

		Camera2D camera = { 0 };
		int screen_width = 1280;
		int screen_height = 720;

		// Настройки закадрового спавна в кольце 1.15 .. 2.0 размеров экрана
		bool enable_offscreen_spawn = true;
		int32_t offscreen_spawn_interval_ticks = 75;
		int32_t ambient_spawn_chance_pct = 35; // Вероятность выбора ambient_spawns вместо wave_spawns (0..100)

		// Вызов триггеров из системы персонажа/предметов
		std::function<void(int entity_uid, int template_id, int build_index, Vector2 pos, int32_t look_angle, bool is_offscreen)> on_entity_tick_triggers;
		std::function<void(int entity_uid, int template_id, int build_index, Vector2 pos, int32_t look_angle)> on_entity_death_triggers;

		// Вызов таблицы дропа при смерти сущности или разрушении блока
		std::function<void(int drop_id, Vector2 pos, int32_t luck)> on_roll_drop;

		// Получение имени пикапа из pickups.txt для тултипа при наведении курсора
		std::function<std::string(int pickup_id)> get_pickup_name;
	};


	// Инициализация пула потоков и очистка состояния
	void InitMobSystem();
	void ShutdownMobSystem();

	// Загрузка шаблонов из config/entities.txt и выгрузка текстур
	bool LoadEntitiesConfig(const std::string& file_path = "config/entities.txt");
	void UnloadEntitiesResources();
	const EntityTemplate* GetEntityTemplate(int template_id);

	// Система разрушаемых блоков по сетке (config/blocks.txt)
	bool LoadBlocksConfig(const std::string& file_path = "config/blocks.txt");
	void UnloadBlocksResources();
	const BlockTemplate* GetBlockTemplate(int block_id);
	bool SpawnBlockAtWorldPos(int block_id, Vector2 world_pos);
	void ClearAllBlocks();
	void ResolvePlayerBlockCollisions(Vector2& io_player_pos, float player_half_size, const EntityWorldContext& ctx, std::vector<PlayerHitEvent>& out_player_hits);
	void DrawWorldBlocks(const EntityWorldContext& ctx);

	// Система биомов и 4-слойного шума Перлина (config/biomes.txt)
	bool LoadBiomesConfig(const std::string& file_path = "config/biomes.txt");
	void UnloadBiomesResources();
	void SetWorldNoiseConfig(const WorldNoiseConfig& cfg);
	const WorldNoiseConfig& GetWorldNoiseConfig();
	float SamplePerlinLayer(Vector2 world_pos, int layer_index);
	float SamplePerlin4Layer(Vector2 world_pos);
	const BiomeDef* GetBiomeById(int biome_id);
	const BiomeDef* GetBiomeAtWorldPos(Vector2 pos);
	void ResetGeneratedChunks();
	void DrawBiomeGround(const EntityWorldContext& ctx);

	// Спавн и управление сущностями
	int SpawnEntity(int template_id, Vector2 pos, int32_t initial_angle = 0, const SpawnInheritParams* inherit = nullptr);
	void DamageEntity(int entity_uid, int64_t damage);
	void SwitchEntityBuild(int entity_uid, int build_index);
	void ClearAllEntities();
	std::vector<LiveEntity>& GetLiveEntitiesMutable();
	const std::vector<LiveEntity>& GetLiveEntities();

	// Тик симуляции (0.01с): Noita-чанки с 3 кольцами LOD + многопоточный обсчёт + закадровый спавн
	void UpdateEntitiesTick(const EntityWorldContext& ctx, std::vector<PlayerHitEvent>& out_player_hits);

	// Управление лутом на земле (WorldPickup)
	int SpawnWorldPickup(int pickup_id, Vector2 pos, int count = 1, Color tint = GOLD);
	bool GetHoveredPickupTooltip(Vector2 screen_mouse_pos, const EntityWorldContext& ctx, std::string& out_name, Vector2& out_world_pos);
	int CollectPickupsInRadius(Vector2 collector_pos, float collector_radius, std::vector<WorldPickup>& out_collected);
	const std::vector<WorldPickup>& GetWorldPickups();

	// Отрисовка фона биома, блоков, пикапов и сущностей строго в видимой области Camera2D
	void DrawEntitiesAndPickups(const EntityWorldContext& ctx);
}
