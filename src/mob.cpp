#include "mob.hpp"
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <random>

namespace MobSystem
{
	namespace
	{
		constexpr float PI_F = 3.14159265358979323846f;
		constexpr float TICK_DT = 0.01f; // Фиксированный шаг 0.01 сек (100 тиков/сек)
		constexpr int BUFFER_LOD_INTERVAL = 8; // Опрос буферной зоны раз в 8 тиков

		// Потокобезопасный генератор для ИИ
		uint32_t FastHashRng(uint32_t& state)
		{
			state ^= state << 13;
			state ^= state >> 17;
			state ^= state << 5;
			return state;
		}

		int32_t NormalizeAngle(int32_t angle)
		{
			angle %= ANGLE_MAX;
			if (angle < 0) angle += ANGLE_MAX;
			return angle;
		}

		float AngleToRadians(int32_t angle)
		{
			return (static_cast<float>(NormalizeAngle(angle)) / static_cast<float>(ANGLE_MAX)) * (2.0f * PI_F);
		}

		int32_t VectorToAngle(Vector2 dir)
		{
			if (dir.x == 0.0f && dir.y == 0.0f) return 0;
			float rad = std::atan2(dir.y, dir.x);
			int32_t deg10 = static_cast<int32_t>(std::round((rad / (2.0f * PI_F)) * static_cast<float>(ANGLE_MAX)));
			return NormalizeAngle(deg10);
		}

		int64_t MulFixed64(int64_t val, int32_t mult_thousandths)
		{
			return (val * static_cast<int64_t>(mult_thousandths)) / FIXED_ONE;
		}

		float MulFixedFloat(float val, int32_t mult_thousandths)
		{
			return val * (static_cast<float>(mult_thousandths) / static_cast<float>(FIXED_ONE));
		}

		int64_t MakeChunkKey(int32_t cx, int32_t cy)
		{
			return (static_cast<int64_t>(cx) << 32) | static_cast<uint32_t>(cy);
		}

		void WorldToChunkCoords(Vector2 pos, int32_t& out_cx, int32_t& out_cy)
		{
			out_cx = static_cast<int32_t>(std::floor(pos.x / CHUNK_SIZE));
			out_cy = static_cast<int32_t>(std::floor(pos.y / CHUNK_SIZE));
		}

		std::string TrimString(const std::string& s)
		{
			size_t start = s.find_first_not_of(" \t\r\n");
			if (start == std::string::npos) return "";
			size_t end = s.find_last_not_of(" \t\r\n");
			return s.substr(start, end - start + 1);
		}

		std::vector<int> ParseIntList(const std::string& str, char delimiter)
		{
			std::vector<int> result;
			std::stringstream ss(str);
			std::string item;
			while (std::getline(ss, item, delimiter))
			{
				std::string trimmed = TrimString(item);
				if (!trimmed.empty())
				{
					result.push_back(std::stoi(trimmed));
				}
			}
			return result;
		}

		// --- Пул рабочих потоков ---
		struct ThreadPool
		{
			std::vector<std::thread> workers;
			std::mutex mtx;
			std::condition_variable cv_start;
			std::condition_variable cv_done;

			std::function<void(size_t worker_idx)> current_task;
			size_t total_jobs = 0;
			std::atomic<size_t> next_job{ 0 };
			size_t active_workers = 0;
			uint64_t generation = 0;
			bool stop = false;

			void Init()
			{
				if (!workers.empty()) return;
				unsigned int hw = std::thread::hardware_concurrency();
				size_t count = (hw > 1) ? static_cast<size_t>(hw - 1) : 1;
				if (count > 16) count = 16;

				workers.reserve(count);
				for (size_t i = 0; i < count; ++i)
				{
					workers.emplace_back([this, i]()
					{
						uint64_t local_gen = 0;
						while (true)
						{
							std::function<void(size_t)> task_copy;
							{
								std::unique_lock<std::mutex> lock(mtx);
								cv_start.wait(lock, [this, local_gen]() { return stop || generation != local_gen; });
								if (stop) return;
								local_gen = generation;
								task_copy = current_task;
								++active_workers;
							}

							while (true)
							{
								size_t job_idx = next_job.fetch_add(1, std::memory_order_relaxed);
								if (job_idx >= total_jobs) break;
								if (task_copy) task_copy(job_idx);
							}

							{
								std::lock_guard<std::mutex> lock(mtx);
								--active_workers;
								if (active_workers == 0)
								{
									cv_done.notify_one();
								}
							}
						}
					});
				}
			}

			void ParallelFor(size_t job_count, const std::function<void(size_t)>& fn)
			{
				if (job_count == 0) return;
				if (workers.empty() || job_count == 1)
				{
					for (size_t i = 0; i < job_count; ++i) fn(i);
					return;
				}

				{
					std::lock_guard<std::mutex> lock(mtx);
					current_task = fn;
					total_jobs = job_count;
					next_job.store(0, std::memory_order_relaxed);
					++generation;
				}
				cv_start.notify_all();

				// Главный поток тоже участвует в разборе задач
				while (true)
				{
					size_t job_idx = next_job.fetch_add(1, std::memory_order_relaxed);
					if (job_idx >= job_count) break;
					fn(job_idx);
				}

				std::unique_lock<std::mutex> lock(mtx);
				cv_done.wait(lock, [this]() { return active_workers == 0; });
			}

			void Shutdown()
			{
				{
					std::lock_guard<std::mutex> lock(mtx);
					stop = true;
					++generation;
				}
				cv_start.notify_all();
				for (auto& t : workers)
				{
					if (t.joinable()) t.join();
				}
				workers.clear();
				stop = false;
			}
		};

		// --- Буферы отложенных команд для потокобезопасного выполнения ---
		struct PendingDamageCmd
		{
			int target_index = -1;
			int64_t damage = 0;
		};

		struct PendingTriggerCmd
		{
			int entity_uid = 0;
			int template_id = 0;
			int build_index = 0;
			Vector2 pos = { 0.0f, 0.0f };
			int32_t look_angle = 0;
			bool is_offscreen = false;
		};

		struct ThreadLocalCommandBuffer
		{
			std::vector<PendingDamageCmd> damages;
			std::vector<PlayerHitEvent> player_hits;
			std::vector<PendingTriggerCmd> triggers;

			void Clear()
			{
				damages.clear();
				player_hits.clear();
				triggers.clear();
			}
		};

		// --- Глобальное состояние модуля мобов ---
		std::unordered_map<int, EntityTemplate> g_templates;
		std::vector<LiveEntity> g_entities;
		std::unordered_map<int, size_t> g_uid_to_index;
		std::unordered_map<int64_t, std::vector<size_t>> g_chunk_grid;

		std::vector<WorldPickup> g_pickups;
		int g_next_entity_uid = 1;
		int g_next_pickup_uid = 1;
		uint64_t g_global_tick = 0;

		ThreadPool g_thread_pool;
		std::vector<ThreadLocalCommandBuffer> g_thread_buffers;

		void RebuildSpatialGrid()
		{
			g_chunk_grid.clear();
			g_uid_to_index.clear();
			for (size_t i = 0; i < g_entities.size(); ++i)
			{
				LiveEntity& ent = g_entities[i];
				if (!ent.alive) continue;
				g_uid_to_index[ent.uid] = i;

				int32_t cx = 0, cy = 0;
				WorldToChunkCoords(ent.position, cx, cy);
				int64_t key = MakeChunkKey(cx, cy);
				ent.chunk_key = key;
				g_chunk_grid[key].push_back(i);
			}
		}

		bool IsEnemyTarget(const EntityTemplate& attacker_tpl, int target_template_id, bool is_player)
		{
			for (int eid : attacker_tpl.enemy_ids)
			{
				if (eid == 0 && is_player) return true;
				if (eid == 1 && !is_player && target_template_id != attacker_tpl.id) return true;
				if (eid > 1 && !is_player && eid == target_template_id) return true;
			}
			return false;
		}

		bool CheckEntityCollision(Vector2 pos_a, HitboxType type_a, float r_a, Vector2 pos_b, HitboxType type_b, float r_b)
		{
			if (type_a == HitboxType::CIRCLE && type_b == HitboxType::CIRCLE)
			{
				float dx = pos_a.x - pos_b.x;
				float dy = pos_a.y - pos_b.y;
				float sum_r = r_a + r_b;
				return (dx * dx + dy * dy) <= (sum_r * sum_r);
			}
			if (type_a == HitboxType::SQUARE && type_b == HitboxType::SQUARE)
			{
				return (std::abs(pos_a.x - pos_b.x) <= (r_a + r_b)) &&
					   (std::abs(pos_a.y - pos_b.y) <= (r_a + r_b));
			}

			// Круг против Квадрата
			Vector2 c_pos = (type_a == HitboxType::CIRCLE) ? pos_a : pos_b;
			float c_r = (type_a == HitboxType::CIRCLE) ? r_a : r_b;
			Vector2 s_pos = (type_a == HitboxType::SQUARE) ? pos_a : pos_b;
			float s_r = (type_a == HitboxType::SQUARE) ? r_a : r_b;

			float closest_x = std::clamp(c_pos.x, s_pos.x - s_r, s_pos.x + s_r);
			float closest_y = std::clamp(c_pos.y, s_pos.y - s_r, s_pos.y + s_r);
			float dx = c_pos.x - closest_x;
			float dy = c_pos.y - closest_y;
			return (dx * dx + dy * dy) <= (c_r * c_r);
		}

		// Симуляция одной сущности внутри чанка (выполняется в рабочем потоке)
		void SimulateSingleEntity(
			size_t idx,
			float dt,
			ChunkSimLod lod,
			const EntityWorldContext& ctx,
			ThreadLocalCommandBuffer& cmd_buf)
		{
			LiveEntity& ent = g_entities[idx];
			if (!ent.alive) return;

			auto tpl_it = g_templates.find(ent.template_id);
			if (tpl_it == g_templates.end())
			{
				ent.alive = false;
				return;
			}
			const EntityTemplate& tpl = tpl_it->second;

			uint32_t rng_state = static_cast<uint32_t>(ent.uid * 747796405u + static_cast<uint32_t>(g_global_tick) * 2891336453u + 1u);

			// Пробуждение из замороженной зоны
			if (ent.was_frozen)
			{
				ent.was_frozen = false;
				if (ent.ai_timer_ticks <= 0)
				{
					ent.ai_timer_ticks = 10;
				}
			}

			// Время жизни
			ent.age_ticks += (lod == ChunkSimLod::BUFFER) ? BUFFER_LOD_INTERVAL : 1;
			if (ent.max_lifetime_ticks > 0 && ent.age_ticks >= ent.max_lifetime_ticks)
			{
				ent.alive = false;
				return;
			}

			if (ent.hit_cooldown_ticks > 0)
			{
				ent.hit_cooldown_ticks = std::max(0, ent.hit_cooldown_ticks - ((lod == ChunkSimLod::BUFFER) ? BUFFER_LOD_INTERVAL : 1));
			}

			// Поиск ближайшей цели в соседних чанках (3x3 чанка)
			bool has_target = false;
			Vector2 best_target_pos = { 0.0f, 0.0f };
			float best_dist_sq = tpl.detect_radius * tpl.detect_radius;

			if (ctx.player_alive && IsEnemyTarget(tpl, 0, true))
			{
				float dx = ctx.player_pos.x - ent.position.x;
				float dy = ctx.player_pos.y - ent.position.y;
				float d2 = dx * dx + dy * dy;
				if (d2 <= best_dist_sq)
				{
					best_dist_sq = d2;
					best_target_pos = ctx.player_pos;
					has_target = true;
				}
			}

			int32_t cx = 0, cy = 0;
			WorldToChunkCoords(ent.position, cx, cy);
			for (int32_t dy_c = -1; dy_c <= 1; ++dy_c)
			{
				for (int32_t dx_c = -1; dx_c <= 1; ++dx_c)
				{
					auto chunk_it = g_chunk_grid.find(MakeChunkKey(cx + dx_c, cy + dy_c));
					if (chunk_it == g_chunk_grid.end()) continue;

					for (size_t other_idx : chunk_it->second)
					{
                        if (other_idx == idx) continue;
const LiveEntity& other = g_entities[other_idx];
if (!other.alive || other.uid == ent.parent_uid) continue;
if (IsEnemyTarget(tpl, other.template_id, false))
{
float dx = other.position.x - ent.position.x;
float dy = other.position.y - ent.position.y;
float d2 = dx * dx + dy * dy;
if (d2 <= best_dist_sq)
{
best_dist_sq = d2;
best_target_pos = other.position;
has_target = true;
}
}
}
}
}
// Логика движения (WalkType) и расчёт moveAngle
int32_t tick_step = (lod == ChunkSimLod::BUFFER) ? BUFFER_LOD_INTERVAL : 1;
ent.ai_timer_ticks -= tick_step;
switch (tpl.walk_type)
{
case WalkType::WANDER:
{
if (ent.ai_timer_ticks <= 0)
{
int32_t max_t = std::max(15, tpl.walk_param_x);
ent.ai_timer_ticks = 10 + static_cast<int32_t>(FastHashRng(rng_state) % static_cast<uint32_t>(max_t - 9));
ent.moveAngle = static_cast<int32_t>(FastHashRng(rng_state) % ANGLE_MAX);
}
break;
}
case WalkType::CHASE:
{
if (has_target)
{
if (ent.ai_timer_ticks <= 0)
{
ent.ai_timer_ticks = 12;
int32_t base_ang = VectorToAngle({ best_target_pos.x - ent.position.x, best_target_pos.y - ent.position.y });
int32_t spread = std::clamp(tpl.walk_param_x, 0, 1800);
int32_t offset = (spread > 0) ? (static_cast<int32_t>(FastHashRng(rng_state) % static_cast<uint32_t>(spread * 2 + 1)) - spread) : 0;
ent.moveAngle = NormalizeAngle(base_ang + offset);
}
}
else if (ent.ai_timer_ticks <= 0)
{
ent.ai_timer_ticks = 30;
ent.moveAngle = static_cast<int32_t>(FastHashRng(rng_state) % ANGLE_MAX);
}
break;
}
case WalkType::KEEP_DISTANCE:
{
if (has_target)
{
float desired_dist = static_cast<float>(std::max(10, tpl.walk_param_x));
float dist = std::sqrt(best_dist_sq);
int32_t to_target = VectorToAngle({ best_target_pos.x - ent.position.x, best_target_pos.y - ent.position.y });
if (dist < desired_dist * 0.85f)
{
ent.moveAngle = NormalizeAngle(to_target + 1800); // Отступаем
}
else if (dist > desired_dist * 1.15f)
{
ent.moveAngle = to_target; // Подходим ближе
}
else if (ent.ai_timer_ticks <= 0)
{
ent.ai_timer_ticks = 20;
int32_t strafe = (FastHashRng(rng_state) % 2 == 0) ? 900 : -900;
ent.moveAngle = NormalizeAngle(to_target + strafe);
}
}
else if (ent.ai_timer_ticks <= 0)
{
ent.ai_timer_ticks = 25;
ent.moveAngle = static_cast<int32_t>(FastHashRng(rng_state) % ANGLE_MAX);
}
break;
}
case WalkType::LINEAR:
{
// Движется строго по заданному moveAngle
break;
}
case WalkType::STATIC:
{
ent.velocity = { 0.0f, 0.0f };
break;
}
}
// Разделение "Корпус / Башня": lookAngle на ближайшую цель, иначе = moveAngle
if (has_target)
{
ent.lookAngle = VectorToAngle({ best_target_pos.x - ent.position.x, best_target_pos.y - ent.position.y });
}
else
{
ent.lookAngle = ent.moveAngle;
}
// Перемещение позиции
if (tpl.walk_type != WalkType::STATIC && ent.speed > 0.0f)
{
float rad = AngleToRadians(ent.moveAngle);
ent.velocity.x = std::cos(rad) * ent.speed;
ent.velocity.y = std::sin(rad) * ent.speed;
ent.position.x += ent.velocity.x * dt;
ent.position.y += ent.velocity.y * dt;
}
// Проверка контактного урона (только в активной зоне)
if (lod == ChunkSimLod::ACTIVE && tpl.contact_damage > 0 && ent.hit_cooldown_ticks <= 0)
{
int64_t final_dmg = MulFixed64(tpl.contact_damage, ent.stats.damage_mult);
bool hit_anything = false;
// Контакт с игроком
if (ctx.player_alive && (IsEnemyTarget(tpl, 0, true) || tpl.damage_non_enemies))
{
if (CheckEntityCollision(ent.position, tpl.hitbox_type, ent.radius, ctx.player_pos, HitboxType::CIRCLE, ctx.player_radius))
{
cmd_buf.player_hits.push_back({ ent.uid, ent.template_id, final_dmg, ent.position });
hit_anything = true;
}
}
// Контакт с другими сущностями в соседних чанках
if (!hit_anything || !tpl.despawn_on_hit)
{
for (int32_t dy_c = -1; dy_c <= 1; ++dy_c)
{
for (int32_t dx_c = -1; dx_c <= 1; ++dx_c)
{
auto chunk_it = g_chunk_grid.find(MakeChunkKey(cx + dx_c, cy + dy_c));
if (chunk_it == g_chunk_grid.end()) continue;
for (size_t other_idx : chunk_it->second)
{
if (other_idx == idx) continue;
const LiveEntity& other = g_entities[other_idx];
if (!other.alive || other.uid == ent.parent_uid) continue;
bool is_enemy = IsEnemyTarget(tpl, other.template_id, false);
if (!is_enemy && !tpl.damage_non_enemies) continue;
auto other_tpl_it = g_templates.find(other.template_id);
HitboxType other_hb = (other_tpl_it != g_templates.end()) ? other_tpl_it->second.hitbox_type : HitboxType::CIRCLE;
if (CheckEntityCollision(ent.position, tpl.hitbox_type, ent.radius, other.position, other_hb, other.radius))
{
cmd_buf.damages.push_back({ static_cast<int>(other_idx), final_dmg });
hit_anything = true;
if (tpl.despawn_on_hit) break;
}
}
if (hit_anything && tpl.despawn_on_hit) break;
}
if (hit_anything && tpl.despawn_on_hit) break;
}
}
if (hit_anything)
{
ent.hit_cooldown_ticks = 15; // Защита от нанесения урона каждый кадр при пробивании
if (tpl.despawn_on_hit)
{
ent.alive = false;
return;
}
}
}
// Запись запроса на выполнение триггеров текущего билда
if (!tpl.item_builds.empty())
{
cmd_buf.triggers.push_back({
ent.uid,
ent.template_id,
ent.active_build_index,
ent.position,
ent.lookAngle,
(lod == ChunkSimLod::BUFFER)
});
}
}
}
void InitMobSystem()
{
g_thread_pool.Init();
size_t buf_count = g_thread_pool.workers.size() + 1;
g_thread_buffers.resize(buf_count);
}
void ShutdownMobSystem()
{
g_thread_pool.Shutdown();
UnloadEntitiesResources();
ClearAllEntities();
g_pickups.clear();
}
bool LoadEntitiesConfig(const std::string& file_path)
{
std::ifstream file(file_path);
if (!file.is_open()) return false;
UnloadEntitiesResources();
EntityTemplate current;
bool in_block = false;
std::string line;
auto commit_current = [&]()
{
if (!in_block || current.id <= 0) return;
if (!current.texture_path.empty() && FileExists(current.texture_path.c_str()))
{
current.texture = LoadTexture(current.texture_path.c_str());
current.has_texture = (current.texture.id > 0);
}
g_templates[current.id] = current;
};
while (std::getline(file, line))
{
std::string trimmed = TrimString(line);
if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') continue;
if (trimmed == "[ENTITY]")
{
commit_current();
current = EntityTemplate{};
in_block = true;
continue;
}
if (!in_block) continue;
size_t eq = trimmed.find('=');
if (eq == std::string::npos) continue;
std::string key = TrimString(trimmed.substr(0, eq));
std::string val = TrimString(trimmed.substr(eq + 1));
if (key == "id") current.id = std::stoi(val);
else if (key == "name") current.name = val;
else if (key == "texture_path") current.texture_path = val;
else if (key == "color")
{
std::stringstream ss(val);
int r = 255, g = 255, b = 255, a = 255;
ss >> r >> g >> b >> a;
current.color = {
static_cast<uint8_t>(std::clamp(r, 0, 255)),
static_cast<uint8_t>(std::clamp(g, 0, 255)),
static_cast<uint8_t>(std::clamp(b, 0, 255)),
static_cast<uint8_t>(std::clamp(a, 0, 255))
};
}
else if (key == "hitbox_type")
{
current.hitbox_type = (val == "SQUARE") ? HitboxType::SQUARE : HitboxType::CIRCLE;
}
else if (key == "R" || key == "radius") current.radius = std::stof(val);
else if (key == "walk_type")
{
if (val == "CHASE") current.walk_type = WalkType::CHASE;
else if (val == "KEEP_DISTANCE") current.walk_type = WalkType::KEEP_DISTANCE;
else if (val == "LINEAR") current.walk_type = WalkType::LINEAR;
else if (val == "STATIC") current.walk_type = WalkType::STATIC;
else current.walk_type = WalkType::WANDER;
}
else if (key == "walk_param_x") current.walk_param_x = std::stoi(val);
else if (key == "base_speed") current.base_speed = std::stof(val);
else if (key == "enemy_ids") current.enemy_ids = ParseIntList(val, ',');
else if (key == "despawn_on_hit") current.despawn_on_hit = (std::stoi(val) != 0);
else if (key == "contact_damage") current.contact_damage = std::stoll(val);
else if (key == "damage_non_enemies") current.damage_non_enemies = (std::stoi(val) != 0);
else if (key == "max_hp") current.stats.max_hp = std::stoll(val);
else if (key == "damage_mult") current.stats.damage_mult = std::stoi(val);
else if (key == "firerate_div") current.stats.firerate_div = std::stoi(val);
else if (key == "proj_speed_mult") current.stats.proj_speed_mult = std::stoi(val);
else if (key == "proj_size_mult") current.stats.proj_size_mult = std::stoi(val);
else if (key == "range_mult") current.stats.range_mult = std::stoi(val);
else if (key == "luck") current.stats.luck = std::stoi(val);
else if (key == "crit_chance") current.stats.crit_chance = std::stoi(val);
else if (key == "crit_mult") current.stats.crit_mult = std::stoi(val);
else if (key == "lifetime_ticks") current.lifetime_ticks = std::stoi(val);
else if (key == "drop_id") current.drop_id = std::stoi(val);
else if (key == "detect_radius") current.detect_radius = std::stof(val);
else if (key == "inherit_size") current.inherit_size = std::stoi(val);
else if (key == "inherit_damage") current.inherit_damage = std::stoi(val);
else if (key == "inherit_speed") current.inherit_speed = std::stoi(val);
else if (key == "inherit_hp") current.inherit_hp = std::stoi(val);
else if (key == "inherit_lifetime") current.inherit_lifetime = std::stoi(val);
else if (key == "item_build")
{
// Формат: item_build = 101,102,105 (добавляет новый билд в вектор item_builds)
current.item_builds.push_back(ParseIntList(val, ','));
}
}
commit_current();
return true;
}
void UnloadEntitiesResources()
{
for (auto& kv : g_templates)
{
if (kv.second.has_texture && kv.second.texture.id > 0)
{
UnloadTexture(kv.second.texture);
kv.second.has_texture = false;
}
}
g_templates.clear();
}
const EntityTemplate* GetEntityTemplate(int template_id)
{
auto it = g_templates.find(template_id);
return (it != g_templates.end()) ? &it->second : nullptr;
}
int SpawnEntity(int template_id, Vector2 pos, int32_t initial_angle, const SpawnInheritParams* inherit)
{
auto it = g_templates.find(template_id);
if (it == g_templates.end()) return -1;
const EntityTemplate& tpl = it->second;
LiveEntity ent;
ent.uid = g_next_entity_uid++;
ent.template_id = template_id;
ent.alive = true;
ent.position = pos;
ent.moveAngle = NormalizeAngle(initial_angle);
ent.lookAngle = ent.moveAngle;
ent.radius = tpl.radius;
ent.speed = tpl.base_speed;
ent.stats = tpl.stats;
ent.hp = tpl.stats.max_hp;
ent.max_lifetime_ticks = tpl.lifetime_ticks;
ent.ai_timer_ticks = 10;
// Наследование "отец -> сын"
if (inherit != nullptr && inherit->has_parent)
{
ent.parent_uid = inherit->parent_entity_id;
ent.moveAngle = NormalizeAngle(inherit->parent_look_angle);
ent.lookAngle = ent.moveAngle;
if (tpl.inherit_size != 0)
{
ent.radius = std::max(1.0f, MulFixedFloat(inherit->parent_radius, tpl.inherit_size));
}
if (tpl.inherit_damage != 0)
{
ent.stats.damage_mult = static_cast<int32_t>(MulFixed64(inherit->parent_stats.damage_mult, tpl.inherit_damage));
}
if (tpl.inherit_speed != 0)
{
ent.speed = MulFixedFloat(inherit->parent_speed, tpl.inherit_speed);
}
if (tpl.inherit_hp != 0)
{
ent.stats.max_hp = std::max<int64_t>(1, MulFixed64(inherit->parent_stats.max_hp, tpl.inherit_hp));
ent.hp = ent.stats.max_hp;
}
if (tpl.inherit_lifetime != 0 && inherit->parent_remaining_lifetime > 0)
{
ent.max_lifetime_ticks = static_cast<int32_t>(MulFixed64(inherit->parent_remaining_lifetime, tpl.inherit_lifetime));
}
}
size_t new_index = g_entities.size();
int32_t cx = 0, cy = 0;
WorldToChunkCoords(ent.position, cx, cy);
ent.chunk_key = MakeChunkKey(cx, cy);
g_entities.push_back(ent);
g_uid_to_index[ent.uid] = new_index;
g_chunk_grid[ent.chunk_key].push_back(new_index);
return ent.uid;
}
void DamageEntity(int entity_uid, int64_t damage)
{
auto it = g_uid_to_index.find(entity_uid);
if (it == g_uid_to_index.end()) return;
LiveEntity& ent = g_entities[it->second];
if (!ent.alive) return;
ent.hp -= damage;
if (ent.hp <= 0)
{
ent.hp = 0;
ent.alive = false;
}
}
void SwitchEntityBuild(int entity_uid, int build_index)
{
auto it = g_uid_to_index.find(entity_uid);
if (it == g_uid_to_index.end()) return;
LiveEntity& ent = g_entities[it->second];
const EntityTemplate* tpl = GetEntityTemplate(ent.template_id);
if (tpl != nullptr && build_index >= 0 && build_index < static_cast<int>(tpl->item_builds.size()))
{
ent.active_build_index = build_index;
}
}
void ClearAllEntities()
{
g_entities.clear();
g_uid_to_index.clear();
g_chunk_grid.clear();
}
std::vector<LiveEntity>& GetLiveEntitiesMutable()
{
return g_entities;
}
const std::vector<LiveEntity>& GetLiveEntities()
{
return g_entities;
}
void UpdateEntitiesTick(const EntityWorldContext& ctx, std::vector<PlayerHitEvent>& out_player_hits)
{
++g_global_tick;
out_player_hits.clear();
if (g_entities.empty()) return;
// Обновляем пространственный индекс чанков перед тиком
RebuildSpatialGrid();
// Вычисление границ 3 колец LOD вокруг камеры / игрока
float zoom = (ctx.camera.zoom > 0.01f) ? ctx.camera.zoom : 1.0f;
float half_view_w = (static_cast<float>(ctx.screen_width) * 0.5f) / zoom;
float half_view_h = (static_cast<float>(ctx.screen_height) * 0.5f) / zoom;
Vector2 center = (ctx.camera.zoom > 0.01f) ? ctx.camera.target : ctx.player_pos;
int32_t center_cx = 0, center_cy = 0;
WorldToChunkCoords(center, center_cx, center_cy);
// Кольцо 1 (Active): экран + 2 чанка
int32_t active_rx = static_cast<int32_t>(std::ceil(half_view_w / CHUNK_SIZE)) + 2;
int32_t active_ry = static_cast<int32_t>(std::ceil(half_view_h / CHUNK_SIZE)) + 2;
// Кольцо 2 (Buffer): до ~2 экранов
int32_t buffer_rx = static_cast<int32_t>(std::ceil((half_view_w * 2.0f) / CHUNK_SIZE)) + 2;
int32_t buffer_ry = static_cast<int32_t>(std::ceil((half_view_h * 2.0f) / CHUNK_SIZE)) + 2;
std::vector<int64_t> active_chunks;
std::vector<int64_t> buffer_chunks;
active_chunks.reserve(g_chunk_grid.size());
for (auto& kv : g_chunk_grid)
{
int64_t key = kv.first;
int32_t cx = static_cast<int32_t>(key >> 32);
int32_t cy = static_cast<int32_t>(static_cast<uint32_t>(key & 0xFFFFFFFF));
int32_t dx = std::abs(cx - center_cx);
int32_t dy = std::abs(cy - center_cy);
if (dx <= active_rx && dy <= active_ry)
{
active_chunks.push_back(key);
}
else if (dx <= buffer_rx && dy <= buffer_ry)
{
buffer_chunks.push_back(key);
}
else
{
// Кольцо 3 (Frozen): 0% нагрузки, помечаем сущности для пинга при возврате
for (size_t idx : kv.second)
{
g_entities[idx].was_frozen = true;
}
}
}
if (g_thread_buffers.empty())
{
g_thread_buffers.resize(1);
}
for (auto& buf : g_thread_buffers)
{
buf.Clear();
}
// 1. Многопоточный обсчёт АКТИВНЫХ чанков (каждый тик)
g_thread_pool.ParallelFor(active_chunks.size(), [&](size_t job_idx)
{
size_t buf_idx = job_idx % g_thread_buffers.size();
ThreadLocalCommandBuffer& local_buf = g_thread_buffers[buf_idx];
const std::vector<size_t>& indices = g_chunk_grid[active_chunks[job_idx]];
for (size_t ent_idx : indices)
{
SimulateSingleEntity(ent_idx, TICK_DT, ChunkSimLod::ACTIVE, ctx, local_buf);
}
});
// 2. Редкий опрос БУФЕРНОЙ зоны (раз в BUFFER_LOD_INTERVAL тиков)
if ((g_global_tick % BUFFER_LOD_INTERVAL) == 0 && !buffer_chunks.empty())
{
float buffer_dt = TICK_DT * static_cast<float>(BUFFER_LOD_INTERVAL);
ThreadLocalCommandBuffer& main_buf = g_thread_buffers[0];
for (int64_t key : buffer_chunks)
{
for (size_t ent_idx : g_chunk_grid[key])
{
SimulateSingleEntity(ent_idx, buffer_dt, ChunkSimLod::BUFFER, ctx, main_buf);
}
}
}
// 3. Применение отложенных команд на главном потоке без гонок данных
for (const auto& buf : g_thread_buffers)
{
for (const auto& dmg : buf.damages)
{
if (dmg.target_index >= 0 && dmg.target_index < static_cast<int>(g_entities.size()))
{
LiveEntity& target = g_entities[dmg.target_index];
if (target.alive)
{
target.hp -= dmg.damage;
if (target.hp <= 0)
{
target.hp = 0;
target.alive = false;
}
}
}
}
out_player_hits.insert(out_player_hits.end(), buf.player_hits.begin(), buf.player_hits.end());
if (ctx.on_entity_tick_triggers)
{
for (const auto& trig : buf.triggers)
{
ctx.on_entity_tick_triggers(
trig.entity_uid,
trig.template_id,
trig.build_index,
trig.pos,
trig.look_angle,
trig.is_offscreen
);
}
}
}
// 4. Обработка смертей, дропа, триггеров смерти и сжатие вектора (swap-and-pop)
size_t i = 0;
while (i < g_entities.size())
{
if (!g_entities[i].alive)
{
const LiveEntity dead = g_entities[i];
const EntityTemplate* tpl = GetEntityTemplate(dead.template_id);
if (tpl != nullptr)
{
if (ctx.on_entity_death_triggers && !tpl->item_builds.empty())
{
ctx.on_entity_death_triggers(dead.uid, dead.template_id, dead.active_build_index, dead.position, dead.lookAngle);
}
if (ctx.on_roll_drop && tpl->drop_id > 0)
{
ctx.on_roll_drop(tpl->drop_id, dead.position, dead.stats.luck);
}
}
g_entities[i] = g_entities.back();
g_entities.pop_back();
}
else
{
++i;
}
}
RebuildSpatialGrid();
}
int SpawnWorldPickup(int pickup_id, Vector2 pos, int count, Color tint)
{
WorldPickup wp;
wp.uid = g_next_pickup_uid++;
wp.pickup_id = pickup_id;
wp.count = std::max(1, count);
wp.position = pos;
wp.tint = tint;
g_pickups.push_back(wp);
return wp.uid;
}
bool GetHoveredPickupTooltip(Vector2 screen_mouse_pos, const EntityWorldContext& ctx, std::string& out_name, Vector2& out_world_pos)
{
Vector2 world_mouse = (ctx.camera.zoom > 0.01f) ? GetScreenToWorld2D(screen_mouse_pos, ctx.camera) : screen_mouse_pos;
for (const auto& wp : g_pickups)
{
float dx = world_mouse.x - wp.position.x;
float dy = world_mouse.y - wp.position.y;
float hover_r = wp.radius + 6.0f;
if ((dx * dx + dy * dy) <= (hover_r * hover_r))
{
out_world_pos = wp.position;
if (ctx.get_pickup_name)
{
out_name = ctx.get_pickup_name(wp.pickup_id);
}
else
{
out_name = "Pickup #" + std::to_string(wp.pickup_id);
}
return true;
}
}
return false;
}
int CollectPickupsInRadius(Vector2 collector_pos, float collector_radius, std::vector<WorldPickup>& out_collected)
{
out_collected.clear();
size_t i = 0;
while (i < g_pickups.size())
{
const WorldPickup& wp = g_pickups[i];
float dx = collector_pos.x - wp.position.x;
float dy = collector_pos.y - wp.position.y;
float sum_r = collector_radius + wp.radius;
if ((dx * dx + dy * dy) <= (sum_r * sum_r))
{
out_collected.push_back(wp);
g_pickups[i] = g_pickups.back();
g_pickups.pop_back();
}
else
{
++i;
}
}
return static_cast<int>(out_collected.size());
}
const std::vector<WorldPickup>& GetWorldPickups()
{
return g_pickups;
}
void DrawEntitiesAndPickups(const EntityWorldContext& ctx)
{
float zoom = (ctx.camera.zoom > 0.01f) ? ctx.camera.zoom : 1.0f;
float half_w = (static_cast<float>(ctx.screen_width) * 0.5f) / zoom + 64.0f;
float half_h = (static_cast<float>(ctx.screen_height) * 0.5f) / zoom + 64.0f;
Vector2 center = (ctx.camera.zoom > 0.01f) ? ctx.camera.target : ctx.player_pos;
float min_x = center.x - half_w;
float max_x = center.x + half_w;
float min_y = center.y - half_h;
float max_y = center.y + half_h;
// 1. Отрисовка видимых пикапов на земле
for (const auto& wp : g_pickups)
{
if (wp.position.x < min_x || wp.position.x > max_x || wp.position.y < min_y || wp.position.y > max_y)
{
continue;
}
DrawCircleV(wp.position, wp.radius, wp.tint);
DrawCircleLines(static_cast<int>(wp.position.x), static_cast<int>(wp.position.y), wp.radius, BLACK);
}
// 2. Отрисовка сущностей только из чанков, попадающих в видимую область экрана
int32_t min_cx = 0, min_cy = 0, max_cx = 0, max_cy = 0;
WorldToChunkCoords({ min_x, min_y }, min_cx, min_cy);
WorldToChunkCoords({ max_x, max_y }, max_cx, max_cy);
for (int32_t cy = min_cy; cy <= max_cy; ++cy)
{
for (int32_t cx = min_cx; cx <= max_cx; ++cx)
{
auto chunk_it = g_chunk_grid.find(MakeChunkKey(cx, cy));
if (chunk_it == g_chunk_grid.end()) continue;
for (size_t idx : chunk_it->second)
{
const LiveEntity& ent = g_entities[idx];
if (!ent.alive) continue;
const EntityTemplate* tpl = GetEntityTemplate(ent.template_id);
if (tpl == nullptr) continue;
float rot_deg = (static_cast<float>(ent.lookAngle) / static_cast<float>(ANGLE_MAX)) * 360.0f;
if (tpl->has_texture && tpl->texture.id > 0)
{
float diameter = ent.radius * 2.0f;
Rectangle src = { 0.0f, 0.0f, static_cast<float>(tpl->texture.width), static_cast<float>(tpl->texture.height) };
Rectangle dst = { ent.position.x, ent.position.y, diameter, diameter };
Vector2 origin = { ent.radius, ent.radius };
DrawTexturePro(tpl->texture, src, dst, origin, rot_deg, tpl->color);
}
else
{
if (tpl->hitbox_type == HitboxType::SQUARE)
{
float side = ent.radius * 2.0f;
Rectangle rec = { ent.position.x, ent.position.y, side, side };
Vector2 origin = { ent.radius, ent.radius };
DrawRectanglePro(rec, origin, rot_deg, tpl->color);
}
else
{
DrawCircleV(ent.position, ent.radius, tpl->color);
}
// Индикатор направления башни (lookAngle)
float rad = AngleToRadians(ent.lookAngle);
Vector2 aim_end = {
ent.position.x + std::cos(rad) * (ent.radius + 6.0f),
ent.position.y + std::sin(rad) * (ent.radius + 6.0f)
};
DrawLineV(ent.position, aim_end, WHITE);
}
}
}
}
}
}