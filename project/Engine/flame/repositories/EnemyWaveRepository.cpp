#include <cstdint>
#include "repositories/EnemyWaveRepository.h"
#include "helpers/SceneJsonUtility.h"
#include "repositories/EnemyStatusRepository.h"

#include <filesystem>
#include <fstream>

namespace SVEngine {

namespace enemyWaveRepository {

static const std::filesystem::path kWaveFile = "Resources/Data/enemy_waves.json";

static LoadResult Load() {
	try {
		if (!std::filesystem::exists(kWaveFile)) {
			return {};
		}
		std::ifstream file(kWaveFile);
		const auto root = nlohmann::json::parse(file);
		const auto& waves = root.at("waves");
		if (!waves.is_object()) {
			return {{}, false};
		}
		LoadResult result;
		for (auto it = waves.begin(); it != waves.end(); ++it) {
			if (!it.value().is_array()) {
				return {{}, false};
			}
			auto& wave = result.waves[it.key()];
			for (const auto& entry : it.value()) {
				EnemyWaveMember member;
				member.enemyType = entry.value("enemyType", member.enemyType);
				member.offset = sceneJsonUtility::JsonToVector3(entry.at("offset"), {});
				if (entry.contains("stats")) {
					member.stats = JsonToEnemyStats(entry.at("stats"), EnemyStats{});
				}
				auto& motion = member.motion;
				motion.type = static_cast<EnemyWaveMotion>(std::clamp(entry.value("motion", 0), 0, 3));
				motion.moveSeconds = (std::max)(0.0f, entry.value("moveSeconds", motion.moveSeconds));
				motion.despawnSeconds = (std::max)(0.01f, entry.value("despawnSeconds", motion.despawnSeconds));
				motion.directionDegrees = entry.value("directionDegrees", motion.directionDegrees);
				motion.orbitDegreesPerSecond = entry.value("orbitDegreesPerSecond", motion.orbitDegreesPerSecond);
				motion.blocksPiercing = entry.value("blocksPiercing", motion.blocksPiercing);
				wave.push_back(std::move(member));
			}
		}
		return result;
	} catch (const nlohmann::json::exception&) {
		return {{}, false};
	} catch (const std::filesystem::filesystem_error&) {
		return {{}, false};
	}
}

static LoadResult& MutableLibrary() {
	static LoadResult library = Load();
	return library;
}

const LoadResult& CachedLibrary() {
	return MutableLibrary();
}

bool Save(const std::string& name, const EnemyWave& wave) {
	if (name.find_first_not_of(" \t\r\n") == std::string::npos || wave.empty()) {
		return false;
	}
	auto current = Load();
	if (!current.valid) {
		return false;
	}
	current.waves[name] = wave;
	auto waves = nlohmann::json::object();
	for (const auto& [waveName, members] : current.waves) {
		auto& entries = waves[waveName] = nlohmann::json::array();
		for (const auto& member : members) {
			const auto& motion = member.motion;
			nlohmann::json entry{
				{"enemyType", member.enemyType},
				{"offset", sceneJsonUtility::Vector3ToJson(member.offset)},
				{"motion", static_cast<int32_t>(motion.type)},
				{"moveSeconds", motion.moveSeconds},
				{"despawnSeconds", motion.despawnSeconds},
				{"directionDegrees", motion.directionDegrees},
				{"orbitDegreesPerSecond", motion.orbitDegreesPerSecond},
				{"blocksPiercing", motion.blocksPiercing}};
			if (member.stats) {
				entry["stats"] = EnemyStatsToJson(*member.stats);
			}
			entries.push_back(std::move(entry));
		}
	}
	const auto temporary = kWaveFile.string() + ".tmp";
	try {
		const nlohmann::json root{{"waves", std::move(waves)}};
		std::ofstream file(temporary, std::ios::binary);
		file << root.dump(2) << '\n';
		file.close();
		if (!file) {
			return false;
		}
		std::filesystem::rename(temporary, kWaveFile);
	} catch (const std::exception&) {
		return false;
	}
	MutableLibrary() = std::move(current);
	return true;
}

} // namespace enemyWaveRepository

} // namespace SVEngine
