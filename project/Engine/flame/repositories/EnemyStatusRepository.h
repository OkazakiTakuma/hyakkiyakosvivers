#pragma once

#include "data/EnemyStatsData.h"

#pragma warning(push)
#pragma warning(disable: 26495)
#include <json.hpp>
#pragma warning(pop)
#include <string>
#include <vector>

namespace SVEngine {

nlohmann::json EnemyStatsToJson(const EnemyStats& stats);
EnemyStats JsonToEnemyStats(const nlohmann::json& json, const EnemyStats& fallback);
void InvalidateEnemyStatsCache();
std::vector<std::string> LoadEnemyTypeNames();
EnemyStats LoadEnemyStats(const std::string& enemyTypeName);
void SaveEnemyStats(const std::string& enemyTypeName, const EnemyStats& stats);

} // namespace SVEngine
