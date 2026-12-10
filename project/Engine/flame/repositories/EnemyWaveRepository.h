#pragma once

#include "data/EnemyWaveData.h"

#include <map>

namespace SVEngine {

namespace EnemyWaveRepository {

using Library = std::map<std::string, EnemyWave>;

struct LoadResult {
	Library waves;
	bool valid = true;
};

const LoadResult& CachedLibrary();
bool Save(const std::string& name, const EnemyWave& wave);

} // namespace EnemyWaveRepository

} // namespace SVEngine
