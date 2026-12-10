#include <cstdint>
#include "base_scene/BaseScene.h"
#include "helpers/BaseSceneCollisionHelpers.h"
#include "helpers/BaseSceneEditorGeometry.h"
#include "repositories/EnemyStatusRepository.h"
#include "repositories/ParticlePresetRepository.h"
#include "MathConstants.h"
#include "model/ModelManager.h"
#include "repositories/PlayerStatusRepository.h"
#include "SceneManager.h"
#include "StringUtility.h"
#include "particle/TrailRenderer.h"
#include <array>
#include <cmath>
#include <filesystem>
#include <limits>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <Xinput.h>
#ifdef USE_IMGUI
#include "../../../../../imgui/ImGuizmo.h"
#endif
#include "base_scene/details/BaseSceneRuntimeDetails.h"

namespace SVEngine {

using namespace baseSceneRuntimeDetails;

namespace {
constexpr float kWallClearance = 0.001f;

bool IsFixedPlayerObstacle(const OBBColliderComponent* collider) {
	return collider && collider->IsEnabled() && collider->GetPlayerOnly() && !collider->GetPushBackEnabled();
}

bool UsesObstacleSweep(const Entity& player, const OBBColliderComponent* collider) {
	const auto* controller = player.GetComponent<PlayerComponent>();
	return controller && controller->IsEnabled() && collider && collider->IsEnabled() && collider->GetPushBackEnabled();
}

struct HorizontalObstacle {
	Vector3 center;
	std::array<Vector3, 2> axes;
	std::array<float, 2> halfSizes;
};

bool SweepHorizontalObstacle(const HorizontalObstacle& obstacle, const Vector3& start,
	const Vector3& movement, float& hitTime, Vector3& normal) {
	const Vector3 offset = start - obstacle.center;
	float enter = 0.0f;
	float exit = hitTime;
	Vector3 enterNormal{};
	for (size_t axisIndex = 0; axisIndex < obstacle.axes.size(); ++axisIndex) {
		const Vector3& axis = obstacle.axes[axisIndex];
		const float position = Dot(offset, axis);
		const float travel = Dot(movement, axis);
		const float extent = obstacle.halfSizes[axisIndex];
		if (std::abs(travel) <= mathConstants::kDirectionEpsilon) {
			if (std::abs(position) >= extent) return false;
			continue;
		}
		const float direction = travel > 0.0f ? 1.0f : -1.0f;
		const float nearTime = (-direction * extent - position) / travel;
		const float farTime = (direction * extent - position) / travel;
		if (nearTime >= enter) {
			enter = nearTime;
			enterNormal = -direction * axis;
		}
		exit = (std::min)(exit, farTime);
		if (enter > exit) return false;
	}
	if (Dot(enterNormal, enterNormal) == 0.0f) return false;
	hitTime = enter;
	normal = enterNormal;
	return true;
}
}

void CombatSystem::ResolvePlayerObstacleMovement(const SceneWorld& world, Entity& player, const Vector3& start) {
	const auto* playerCollider = player.GetComponent<OBBColliderComponent>();
	if (!UsesObstacleSweep(player, playerCollider)) return;

	const OBBColliderShape playerShape = playerCollider->GetWorldOBB();
	// 向きを変えながら壁をこすっても判定幅が変わらないよう、足元の外接半径を使う。
	const float radius = std::hypot(playerShape.halfSize.x, playerShape.halfSize.z);
	std::vector<HorizontalObstacle> obstacles;
	for (const Entity* object : world.GetEntitiesWith<OBBColliderComponent>()) {
		const auto* collider = object->GetComponent<OBBColliderComponent>();
		if (!IsFixedPlayerObstacle(collider)) continue;
		const OBBColliderShape shape = collider->GetWorldOBB();
		obstacles.push_back({shape.center,
			{shape.orientation[0], shape.orientation[2]},
			{shape.halfSize.x + radius, shape.halfSize.z + radius}});
	}

	Vector3& position = player.GetTransform().translate;
	Vector3 remaining{position.x - start.x, 0.0f, position.z - start.z};
	const Vector3 requestedCenter = playerShape.center;
	Vector3 center = requestedCenter - remaining;

	// 転送や編集で初期位置がすでに壁に重なっていた場合も、近い面から水平方向へ戻す。
	for (int32_t pass = 0; pass < 4; ++pass) {
		bool hadOverlap = false;
		for (const HorizontalObstacle& obstacle : obstacles) {
			const Vector3 offset = center - obstacle.center;
			const float x = Dot(offset, obstacle.axes[0]);
			const float z = Dot(offset, obstacle.axes[1]);
			const float overlapX = obstacle.halfSizes[0] - std::abs(x);
			const float overlapZ = obstacle.halfSizes[1] - std::abs(z);
			if (overlapX <= 0.0f || overlapZ <= 0.0f) continue;
			const size_t axis = overlapX < overlapZ ? 0 : 1;
			const float coordinate = axis == 0 ? x : z;
			const float distance = (std::min)(overlapX, overlapZ) + kWallClearance;
			center = center + std::copysign(distance, coordinate) * obstacle.axes[axis];
			hadOverlap = true;
		}
		if (!hadOverlap) break;
	}

	// 最初に当たった壁へ寄せ、残りの移動から壁へ向かう成分だけを取り除く。
	for (int32_t pass = 0; pass < 4 && Dot(remaining, remaining) > 0.0f; ++pass) {
		float hitTime = 1.0f;
		Vector3 normal{};
		bool hit = false;
		for (const HorizontalObstacle& obstacle : obstacles) {
			if (SweepHorizontalObstacle(obstacle, center, remaining, hitTime, normal)) hit = true;
		}
		if (!hit) {
			center = center + remaining;
			break;
		}
		center = center + hitTime * remaining + kWallClearance * normal;
		remaining = (1.0f - hitTime) * remaining;
		remaining = remaining - (std::min)(0.0f, Dot(remaining, normal)) * normal;
	}
	position.x += center.x - requestedCenter.x;
	position.z += center.z - requestedCenter.z;
}

/// <summary>有効コライダーを空間分割へ登録し、近傍ペアだけを精密判定します。</summary>
void CombatSystem::UpdateColliderCollisions(SceneWorld& sceneObjects, bool sweptPlayerObstacles) {
	std::vector<EnemyPlayerContact> enemyPlayerContacts;
	// Entityが持つOBB・球と、それらをまとめたBroad Phase範囲を1レコードに保持する。
	struct ColliderRecord {
		Entity* owner = nullptr;
		OBBColliderComponent* obb = nullptr;
		SphereColliderComponent* sphere = nullptr;
		CollisionSpatialGrid::Bounds bounds{};
	};
	std::vector<ColliderRecord> colliderRecords;
	colliderRecords.reserve(sceneObjects.size());
	// グリッドと計測値はフレームごとに再構築する。
	collisionSpatialGrid_.Clear();
	collisionDebugStats_.colliderCandidatePairs = 0;
	collisionDebugStats_.colliderNarrowPhaseTests = 0;

	// 各Entityの有効コライダーを収集し、両方を持つ場合は結合範囲をグリッドへ登録する。
	for (const auto& object : sceneObjects) {
		OBBColliderComponent* collider = object->GetComponent<OBBColliderComponent>();
		const bool hasOBB = collider && collider->IsEnabled();
		if (collider) {
			collider->SetColliding(false);
		}
		SphereColliderComponent* sphereCollider = object->GetComponent<SphereColliderComponent>();
		const bool hasSphere = sphereCollider && sphereCollider->IsEnabled();
		if (sphereCollider) {
			sphereCollider->SetColliding(false);
		}

		if (!hasOBB && !hasSphere) {
			continue;
		}

		CollisionSpatialGrid::Bounds bounds{};
		if (hasOBB) {
			bounds = CollisionSpatialGrid::FromOBB(collider->GetWorldOBB());
		}
		if (hasSphere) {
			const CollisionSpatialGrid::Bounds sphereBounds =
				CollisionSpatialGrid::FromSphere(sphereCollider->GetWorldSphere());
			bounds = hasOBB ? CollisionSpatialGrid::Merge(bounds, sphereBounds) : sphereBounds;
		}
		colliderRecords.push_back({object.get(), hasOBB ? collider : nullptr, hasSphere ? sphereCollider : nullptr, bounds});
		collisionSpatialGrid_.Insert(object.get(), bounds);
	}

	collisionDebugStats_.colliderObjects = colliderRecords.size();
	collisionDebugStats_.occupiedCells = collisionSpatialGrid_.GetOccupiedCellCount();
	collisionDebugStats_.gridEntries = collisionSpatialGrid_.GetEntryCount();

	// グリッドから返るEntityを定数時間でColliderRecordへ引き直す。
	std::unordered_map<Entity*, size_t> recordIndices;
	recordIndices.reserve(colliderRecords.size());
	for (size_t index = 0; index < colliderRecords.size(); ++index) {
		recordIndices.emplace(colliderRecords[index].owner, index);
	}

	for (ColliderRecord& recordA : colliderRecords) {
		for (Entity* candidateOwner : collisionSpatialGrid_.Query(recordA.bounds)) {
			// RuntimeIdの小さい側だけで処理し、同じペアの二重判定を防ぐ。
			if (recordA.owner->GetRuntimeId() >= candidateOwner->GetRuntimeId()) {
				continue;
			}
			const auto recordIndex = recordIndices.find(candidateOwner);
			if (recordIndex == recordIndices.end()) {
				continue;
			}
			ColliderRecord* recordB = &colliderRecords[recordIndex->second];
			// 移動経路で解決済みの壁に3D押し戻しを重ねると、薄い壁や低い障害物を越える原因になる。
			if (sweptPlayerObstacles &&
				((IsFixedPlayerObstacle(recordA.obb) && UsesObstacleSweep(*recordB->owner, recordB->obb)) ||
				 (IsFixedPlayerObstacle(recordB->obb) && UsesObstacleSweep(*recordA.owner, recordA.obb)))) {
				continue;
			}
			if (ShouldSkipColliderPair(recordA.owner, recordB->owner)) {
				continue;
			}
			++collisionDebugStats_.colliderCandidatePairs;

			// 敵とプレイヤーの接触は通常の押し戻しとは別に、後段でダメージを合算する。
			auto registerContact = [&]() {
				return RegisterEnemyPlayerContact(recordA.owner, recordB->owner, enemyPlayerContacts);
			};

			if (recordA.obb && recordB->obb) {
				++collisionDebugStats_.colliderNarrowPhaseTests;
				const OBBColliderShape shapeA = recordA.obb->GetWorldOBB();
				const OBBColliderShape shapeB = recordB->obb->GetWorldOBB();
				if (IsCollisionOBBToOBB(shapeA, shapeB)) {
					recordA.obb->SetColliding(true);
					recordB->obb->SetColliding(true);
					if (!registerContact()) {
						Vector3 direction{};
						float penetration = 0.0f;
						if (baseSceneCollisionHelpers::CalculateOBBOBBPushBack(shapeA, shapeB, direction, penetration)) {
							baseSceneCollisionHelpers::ApplyColliderPushBack(
								recordA.owner, recordA.obb->GetPushBackEnabled(),
								recordB->owner, recordB->obb->GetPushBackEnabled(), direction, penetration);
						}
					}
				}
			}

			if (recordA.sphere && recordB->sphere) {
				++collisionDebugStats_.colliderNarrowPhaseTests;
				const SphereColliderShape shapeA = recordA.sphere->GetWorldSphere();
				const SphereColliderShape shapeB = recordB->sphere->GetWorldSphere();
				if (IsCollisionSphereToSphere(shapeA, shapeB)) {
					recordA.sphere->SetColliding(true);
					recordB->sphere->SetColliding(true);
					if (!registerContact()) {
						Vector3 direction{};
						float penetration = 0.0f;
						if (baseSceneCollisionHelpers::CalculateSphereSpherePushBack(shapeA, shapeB, direction, penetration)) {
							baseSceneCollisionHelpers::ApplyColliderPushBack(
								recordA.owner, recordA.sphere->GetPushBackEnabled(),
								recordB->owner, recordB->sphere->GetPushBackEnabled(), direction, penetration);
						}
					}
				}
			}

			// OBBと球の組み合わせは向きを入れ替えて再利用できる共通処理にまとめる。
			auto testOBBSphere = [&](ColliderRecord& obbRecord, OBBColliderComponent* obb,
				ColliderRecord& sphereRecord, SphereColliderComponent* sphere) {
				++collisionDebugStats_.colliderNarrowPhaseTests;
				const OBBColliderShape obbShape = obb->GetWorldOBB();
				const SphereColliderShape sphereShape = sphere->GetWorldSphere();
				if (!IsCollisionOBBToSphere(obbShape, sphereShape)) {
					return;
				}
				obb->SetColliding(true);
				sphere->SetColliding(true);
				if (registerContact()) {
					return;
				}
				Vector3 direction{};
				float penetration = 0.0f;
				if (baseSceneCollisionHelpers::CalculateOBBSpherePushBack(obbShape, sphereShape, direction, penetration)) {
					baseSceneCollisionHelpers::ApplyColliderPushBack(
						obbRecord.owner, obb->GetPushBackEnabled(), sphereRecord.owner,
						sphere->GetPushBackEnabled(), direction, penetration);
				}
			};
			if (recordA.obb && recordB->sphere) {
				testOBBSphere(recordA, recordA.obb, *recordB, recordB->sphere);
			}
			if (recordB->obb && recordA.sphere) {
				testOBBSphere(*recordB, recordB->obb, recordA, recordA.sphere);
			}
		}
	}

	std::vector<std::pair<PlayerComponent*, float>> playerDamageTotals;
	// 同じフレームで複数の敵へ触れた場合はプレイヤー単位で合算し、TakeDamageを一度だけ呼ぶ。
	for (const EnemyPlayerContact& contact : enemyPlayerContacts) {
		auto total = std::find_if(playerDamageTotals.begin(), playerDamageTotals.end(), [&contact](const std::pair<PlayerComponent*, float>& entry) {
			return entry.first == contact.player;
		});
		if (total == playerDamageTotals.end()) {
			playerDamageTotals.push_back({contact.player, contact.enemy->GetContactAttackDamage()});
		} else {
			total->second += contact.enemy->GetContactAttackDamage();
		}
	}
	for (const auto& [player, totalDamage] : playerDamageTotals) {
		player->TakeDamage(totalDamage);
	}
}

/// <summary>
/// マウスクリックによるエディタオブジェクト選択を更新します。
/// </summary>

} // namespace SVEngine


