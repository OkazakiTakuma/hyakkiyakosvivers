#pragma once

#include "GameTime.h"

#include "data/EnemyStatsData.h"
#include "MathConstants.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace SVEngine {

enum class EnemyWaveMotion { kStationary, kTowardPlayer, kLinear, kOrbitPlayer };

struct EnemyWaveMotionSettings {
	EnemyWaveMotion type = EnemyWaveMotion::kStationary;
	float moveSeconds = 5.0f;
	float despawnSeconds = 10.0f;
	float directionDegrees = 0.0f;
	float orbitDegreesPerSecond = 90.0f;
	bool blocksPiercing = false;
};

struct EnemyWaveMember {
	std::string enemyType = "Default";
	Vector3 offset{};
	std::optional<EnemyStats> stats;
	EnemyWaveMotionSettings motion;
};

using EnemyWave = std::vector<EnemyWaveMember>;

inline Vector3 GetEnemyWaveLinearDirection(float degrees) {
	const float radians = degrees * mathConstants::kDegreesToRadians;
	return {std::sin(radians), 0.0f, std::cos(radians)};
}

// プレビューと実行時で共通のXZ移動計算。プレビューでは静止した原点をプレイヤーとする。
inline Vector3 AdvanceEnemyWaveMotion(const EnemyWaveMotionSettings& motion,
	const Vector3& position, const Vector3& initialOffset, const Vector3* player,
	float speed, float moveDelta, float moveElapsed) {
	Vector3 next = position;
	const float travel = speed * GameTime::kReferenceFrameRate * moveDelta;
	switch (motion.type) {
	case EnemyWaveMotion::kStationary:
		break;
	case EnemyWaveMotion::kTowardPlayer:
		if (player) {
			Vector3 direction = *player - position;
			direction.y = 0.0f;
			const float distance = Length(direction);
			if (distance > mathConstants::kDirectionEpsilon) {
				next = position + ((std::min)(travel, distance) / distance) * direction;
			}
		}
		break;
	case EnemyWaveMotion::kLinear:
		next = position + travel * GetEnemyWaveLinearDirection(motion.directionDegrees);
		break;
	case EnemyWaveMotion::kOrbitPlayer:
		if (player) {
			const float angle = motion.orbitDegreesPerSecond * mathConstants::kDegreesToRadians * moveElapsed;
			next.x = player->x + initialOffset.x * std::cos(angle) + initialOffset.z * std::sin(angle);
			next.z = player->z - initialOffset.x * std::sin(angle) + initialOffset.z * std::cos(angle);
		}
		break;
	}
	return next;
}

} // namespace SVEngine
