#include <cstdint>
#include "components/PlayerAttackEntity/PlayerAttackEntityComponent.h"
#include "core/Entity.h"
#include "MathConstants.h"
#include "GameTime.h"
#include <algorithm>
#include <cmath>

namespace SVEngine {

void PlayerAttackEntityComponent::Initialize() {}

void PlayerAttackEntityComponent::Update() {
	Entity* owner = GetOwner();
	if (!owner) {
		return;
	}

	const float deltaTime = GameTime::GetDeltaTime();
	UpdateHitCooldowns(deltaTime);
	const float frameScale = GameTime::GetFrameScale60();

	// プレイヤー弾も大量生成されるため、弾ごとのStrategy確保を行わず種類で直接振り分ける。
	switch (motionType_) {
	case PlayerAttackEntityMotionType::kMagatama:
		UpdateLinearMotion(owner, deltaTime, frameScale, true);
		break;
	case PlayerAttackEntityMotionType::kOrbit: {
		if (!motionAnchor_) {
			lifeTime_ = 0.0f;
			break;
		}
		orbitAngleRadians_ += orbitAngularSpeed_ * deltaTime;
		const Vector3 anchorPosition = motionAnchor_->GetTransform().translate;
		owner->GetTransform().translate = {
			anchorPosition.x + std::cos(orbitAngleRadians_) * orbitRadius_,
			anchorPosition.y + orbitHeight_,
			anchorPosition.z + std::sin(orbitAngleRadians_) * orbitRadius_};
		owner->GetTransform().rotate.y = -orbitAngleRadians_;
		lifeTime_ -= deltaTime;
		constexpr float kShrinkDurationSeconds = 0.75f;
		visualScaleRate_ = (std::clamp)(lifeTime_ / kShrinkDurationSeconds, 0.0f, 1.0f);
		const float visualSize = size_ * visualScaleRate_;
		owner->GetTransform().scale = {visualSize, visualSize, visualSize};
		break;
	}
	case PlayerAttackEntityMotionType::kPoisonCloud: {
		if (!motionAnchor_) {
			lifeTime_ = 0.0f;
			break;
		}
		const Vector3 anchorPosition = motionAnchor_->GetTransform().translate;
		// 毒霧はプレイヤーを中心に追従する円形フィールドとして扱う。
		owner->GetTransform().translate = anchorPosition + Vector3{0.0f, orbitHeight_, 0.0f};
		lifeTime_ -= deltaTime;
		break;
	}
	case PlayerAttackEntityMotionType::kFlameField:
		// 炎は生成時に決めたランダム地点へ留まる円形フィールド。
		lifeTime_ -= deltaTime;
		break;
	case PlayerAttackEntityMotionType::kSkyLaser:
		lifeTime_ -= deltaTime;
		break;
	case PlayerAttackEntityMotionType::kBoomerang:
		UpdateBoomerang(owner, deltaTime, frameScale);
		break;
	case PlayerAttackEntityMotionType::kRicochet:
		UpdateLinearMotion(owner, deltaTime, frameScale, false);
		break;
	case PlayerAttackEntityMotionType::kClawSlash:
		UpdateClawSlash(owner, deltaTime);
		break;
	case PlayerAttackEntityMotionType::kLinear:
	default:
		UpdateLinearMotion(owner, deltaTime, frameScale, false);
		break;
	}
}

void PlayerAttackEntityComponent::SetAttackName(const std::string& attackName) { attackName_ = attackName; }

const std::string& PlayerAttackEntityComponent::GetAttackName() const { return attackName_; }

void PlayerAttackEntityComponent::SetLevel(const std::string& level) { level_ = level; }

const std::string& PlayerAttackEntityComponent::GetLevel() const { return level_; }

void PlayerAttackEntityComponent::SetDirection(const Vector3& direction) { direction_ = Length(direction) > mathConstants::kDirectionEpsilon ? Normalize(direction) : Vector3{0.0f, 0.0f, 1.0f}; }

const Vector3& PlayerAttackEntityComponent::GetDirection() const { return direction_; }

void PlayerAttackEntityComponent::SetSpeed(float speed) { speed_ = speed < 0.0f ? 0.0f : speed; }

float PlayerAttackEntityComponent::GetSpeed() const { return speed_; }

void PlayerAttackEntityComponent::SetAttack(float attack) { attack_ = attack < 0.0f ? 0.0f : attack; }

float PlayerAttackEntityComponent::GetAttack() const { return attack_; }

void PlayerAttackEntityComponent::SetSize(float size) { size_ = size < 0.01f ? 0.01f : size; }

float PlayerAttackEntityComponent::GetSize() const { return size_ * visualScaleRate_; }

void PlayerAttackEntityComponent::SetHomingEnabled(bool homingEnabled) { homingEnabled_ = homingEnabled; }

bool PlayerAttackEntityComponent::IsHomingEnabled() const { return homingEnabled_; }

void PlayerAttackEntityComponent::SetHomingAccuracy(float homingAccuracy) { homingAccuracy_ = (std::clamp)(homingAccuracy, 0.0f, 1.0f); }

float PlayerAttackEntityComponent::GetHomingAccuracy() const { return homingAccuracy_; }

void PlayerAttackEntityComponent::SetMotionType(PlayerAttackEntityMotionType motionType) {
	motionType_ = motionType;
}

PlayerAttackEntityMotionType PlayerAttackEntityComponent::GetMotionType() const { return motionType_; }

PlayerAttackEntityPresentation PlayerAttackEntityComponent::GetMotionPresentation() const {
	struct MotionAppearance {
		PlayerAttackEntityMotionType type;
		PlayerAttackEntityPresentation presentation;
	};
	static const MotionAppearance kPresentations[] = {
		{PlayerAttackEntityMotionType::kMagatama, {
			.useMagatamaPalette = true,
			.addGlowEmitter = true,
		}},
		// 本体は生成側で陰陽の白黒二層へ塗り分け、青は周回軌跡へ残す。
		{PlayerAttackEntityMotionType::kOrbit, {
			.scaleMultiplier = {0.96f, 0.96f, 0.96f},
			.trailWidthMultiplier = 0.22f,
			.minimumTrailWidth = 0.08f,
			.trailLifeTime = 0.45f,
			.trailUsesMotionAnchor = true,
			.overrideTrailColors = true,
			.trailHeadColor = {0.45f, 0.90f, 1.0f, 0.9f},
			.trailTailColor = {0.10f, 0.30f, 1.0f, 0.0f},
			.repeatHitInterval = 0.75f,
			.expiresOutsideView = false,
		}},
		{PlayerAttackEntityMotionType::kPoisonCloud, {
			.modelVisible = false,
			.addTrail = false,
			.trailLifeTime = 0.60f,
			.trailUsesMotionAnchor = true,
			.overrideModelColor = true,
			.modelColor = {0.35f, 1.0f, 0.18f, 1.0f},
			.overrideTrailColors = true,
			.trailHeadColor = {0.55f, 1.0f, 0.20f, 0.95f},
			.trailTailColor = {0.05f, 0.35f, 0.02f, 0.0f},
			.expiresOutsideView = false,
		}},
		{PlayerAttackEntityMotionType::kFlameField, {
			.modelVisible = false,
			.addTrail = false,
			.trailLifeTime = 0.35f,
			.trailUsesMotionAnchor = true,
			.overrideModelColor = true,
			.modelColor = {1.0f, 0.20f, 0.03f, 1.0f},
			.overrideTrailColors = true,
			.trailHeadColor = {1.0f, 0.85f, 0.18f, 0.98f},
			.trailTailColor = {0.85f, 0.03f, 0.0f, 0.0f},
			.expiresOutsideView = false,
		}},
		{PlayerAttackEntityMotionType::kSkyLaser, {
			.scaleMultiplier = {0.30f, 5.0f, 0.30f},
			.modelVisible = false,
			.addSkyLaserVisual = true,
			.addTrail = false,
			.usesVerticalHitArea = true,
			.expiresOutsideView = false,
		}},
		// 本体は生成側で木の柄・白い紙垂・赤い結び目に塗り分ける。
		{PlayerAttackEntityMotionType::kBoomerang, {
			.overrideTrailColors = true,
			.trailHeadColor = {1.0f, 0.96f, 0.78f, 0.90f},
			.trailTailColor = {0.85f, 0.12f, 0.05f, 0.0f},
			.aimAtNearestEnemyOnSpawn = true,
			.expiresOutsideView = false,
		}},
		// 本体は生成側で生成り紙と朱色の印面へ塗り分ける。
		{PlayerAttackEntityMotionType::kRicochet, {
			.scaleMultiplier = {0.92f, 0.92f, 0.92f},
			.trailWidthMultiplier = 0.24f,
			.minimumTrailWidth = 0.08f,
			.trailLifeTime = 0.28f,
			.overrideTrailColors = true,
			.trailHeadColor = {0.65f, 1.0f, 0.30f, 0.95f},
			.trailTailColor = {0.05f, 0.80f, 0.15f, 0.0f},
			.ricochets = true,
			.expiresOutsideView = false,
		}},
		{PlayerAttackEntityMotionType::kClawSlash, {
			.scaleMultiplier = {0.18f, 0.18f, 0.18f},
			.modelVisible = false,
			.trailWidthMultiplier = 0.30f,
			.minimumTrailWidth = 0.14f,
			.trailLifeTime = 0.24f,
			.trailUsesMotionAnchor = true,
			.overrideModelColor = true,
			.modelColor = {1.0f, 0.22f, 0.10f, 1.0f},
			.overrideTrailColors = true,
			.trailHeadColor = {1.0f, 0.30f, 0.04f, 0.92f},
			.trailTailColor = {0.70f, 0.01f, 0.00f, 0.0f},
			.addCoreTrail = true,
			.expiresOutsideView = false,
		}},
	};
	for (const auto& entry : kPresentations) {
		if (entry.type == motionType_) return entry.presentation;
	}
	return {};
}

void PlayerAttackEntityComponent::SetMotionAnchor(Entity* motionAnchor) { motionAnchor_ = motionAnchor; }

void PlayerAttackEntityComponent::SetOrbitAngleRadians(float angle) { orbitAngleRadians_ = angle; }

void PlayerAttackEntityComponent::SetOrbitRadius(float radius) { orbitRadius_ = (std::max)(0.1f, radius); }

void PlayerAttackEntityComponent::SetOrbitHeight(float height) { orbitHeight_ = height; }

void PlayerAttackEntityComponent::SetOrbitAngularSpeed(float speed) { orbitAngularSpeed_ = speed; }

void PlayerAttackEntityComponent::SetTravelDistance(float distance) { travelDistance_ = (std::max)(0.1f, distance); }

void PlayerAttackEntityComponent::SetTravelOrigin(const Vector3& origin) { travelOrigin_ = origin; }

void PlayerAttackEntityComponent::SetClawSlashIndex(int32_t index) { clawSlashIndex_ = (std::max)(0, index); }

void PlayerAttackEntityComponent::SetClawSlashCount(int32_t count) { clawSlashCount_ = (std::max)(1, count); }

void PlayerAttackEntityComponent::SetHomingTarget(Entity* target) { homingTarget_ = target; }

Entity* PlayerAttackEntityComponent::GetHomingTarget() const { return homingTarget_; }

void PlayerAttackEntityComponent::SetLifeTime(float lifeTime) { lifeTime_ = lifeTime; initialLifeTime_ = lifeTime; }

void PlayerAttackEntityComponent::Expire() { lifeTime_ = 0.0f; }

bool PlayerAttackEntityComponent::IsExpired() const { return lifeTime_ <= 0.0f; }

void PlayerAttackEntityComponent::SetPierceCount(int32_t pierceCount) { pierceCount_ = pierceCount < 0 ? 0 : pierceCount; }

int32_t PlayerAttackEntityComponent::GetPierceCount() const { return pierceCount_; }

void PlayerAttackEntityComponent::SetKnockback(int32_t knockback) { knockback_ = (std::clamp)(knockback, 0, 3); }

int32_t PlayerAttackEntityComponent::GetKnockback() const { return knockback_; }

void PlayerAttackEntityComponent::SetInfinitePierce(bool infinitePierce) { infinitePierce_ = infinitePierce; }

bool PlayerAttackEntityComponent::IsInfinitePierce() const { return infinitePierce_; }

void PlayerAttackEntityComponent::SetRepeatHitInterval(float intervalSeconds) { repeatHitIntervalSeconds_ = (std::max)(0.0f, intervalSeconds); }

float PlayerAttackEntityComponent::GetRepeatHitInterval() const { return repeatHitIntervalSeconds_; }

bool PlayerAttackEntityComponent::HasHitObject(Entity* object) const {
		for (const HitRecord& hitRecord : hitRecords_) {
			if (hitRecord.object == object) {
				return true;
			}
		}
		return false;
	}

void PlayerAttackEntityComponent::RegisterHitObject(Entity* object) {
		if (!object || HasHitObject(object)) {
			return;
		}
		// 再ヒット間隔0では履歴を寿命まで保持し、周回弾などは指定秒数後に履歴を破棄する。
		hitRecords_.push_back({object, repeatHitIntervalSeconds_ > 0.0f ? repeatHitIntervalSeconds_ : -1.0f});
		if (infinitePierce_) {
			return;
		}
		if (pierceCount_ <= 0) {
			Expire();
			return;
		}
		--pierceCount_;
	}

void PlayerAttackEntityComponent::UpdateHitCooldowns(float deltaTime) {
		// 再ヒット対応弾だけ履歴の残り時間を進め、期限切れの敵を再び命中可能にする。
		if (repeatHitIntervalSeconds_ <= 0.0f) {
			return;
		}
		for (HitRecord& hitRecord : hitRecords_) {
			hitRecord.cooldownSeconds -= deltaTime;
		}
		hitRecords_.erase(
			std::remove_if(hitRecords_.begin(), hitRecords_.end(), [](const HitRecord& hitRecord) {
				return hitRecord.cooldownSeconds <= 0.0f;
			}),
			hitRecords_.end());
	}

void PlayerAttackEntityComponent::UpdateLinearMotion(Entity* owner, float deltaTime, float frameScale, bool rampHoming) {
	if (homingEnabled_ && homingTarget_) {
		Vector3 toTarget = homingTarget_->GetTransform().translate - owner->GetTransform().translate;
		toTarget.y = 0.0f;
		if (Length(toTarget) > mathConstants::kDirectionEpsilon) {
			const Vector3 targetDirection = Normalize(toTarget);
			float homingRate = (std::clamp)(homingAccuracy_, 0.0f, 1.0f);
			if (rampHoming) {
				magatamaElapsedSeconds_ += deltaTime;
				// 勾玉は短時間で追尾力を最大まで上げ、大きな発射角から敵へ収束させる。
				const float turnRamp = (std::clamp)(magatamaElapsedSeconds_ / 0.45f, 0.32f, 1.0f);
				homingRate *= turnRamp;
			}
			const float accuracy = 1.0f - std::pow(1.0f - homingRate, frameScale);
			direction_ = Normalize(Leap(direction_, targetDirection, accuracy));
		}
	}

	owner->GetTransform().translate = owner->GetTransform().translate + (speed_ * frameScale) * direction_;
	owner->GetTransform().rotate.y = std::atan2(direction_.x, direction_.z);
	lifeTime_ -= deltaTime;
}

void PlayerAttackEntityComponent::UpdateBoomerang(Entity* owner, float deltaTime, float frameScale) {
		if (!motionAnchor_) {
			lifeTime_ = 0.0f;
			return;
		}

		Vector3& position = owner->GetTransform().translate;
		if (!returning_) {
			// 発射位置から水平距離がTravel Distanceへ達した瞬間に、帰還方向を一度だけ確定する。
			Vector3 traveled = position - travelOrigin_;
			traveled.y = 0.0f;
			if (Length(traveled) >= travelDistance_) {
				returnTarget_ = motionAnchor_->GetTransform().translate;
				returnTarget_.y = position.y;
				const Vector3 toPlayer = returnTarget_ - position;
				if (Length(toPlayer) <= mathConstants::kDirectionEpsilon) {
					lifeTime_ = 0.0f;
					return;
				}
				direction_ = Normalize(toPlayer);
				returning_ = true;
			}
		}

		const float movement = speed_ * frameScale;
		if (returning_) {
			// 帰還開始時に保存した位置へ直進し、1フレームの移動量以内まで近づいたら消滅する。
			const Vector3 toReturnTarget = returnTarget_ - position;
			if (Length(toReturnTarget) <= (std::max)(movement, 0.05f)) {
				position = returnTarget_;
				lifeTime_ = 0.0f;
				return;
			}
		}

		position = position + movement * direction_;
		// 大幣を水平面で回転させながら飛ばす。進行方向とは別に角度を積算することで、
		// 帰還へ切り替わった瞬間にも回転が巻き戻ったり停止したりしないようにする。
		constexpr float kBoomerangSpinRadiansPerSecond = mathConstants::kTwoPi * 2.25f;
		boomerangSpinAngleRadians_ = std::fmod(
		    boomerangSpinAngleRadians_ + kBoomerangSpinRadiansPerSecond * deltaTime,
		    mathConstants::kTwoPi);
		owner->GetTransform().rotate.y =
		    std::atan2(direction_.x, direction_.z) + boomerangSpinAngleRadians_;
		lifeTime_ -= deltaTime;
	}

void PlayerAttackEntityComponent::UpdateClawSlash(Entity* owner, float deltaTime) {
		if (!motionAnchor_) {
			lifeTime_ = 0.0f;
			return;
		}

		lifeTime_ -= deltaTime;
		const float duration = (std::max)(0.01f, initialLifeTime_);
		const float progress = (std::clamp)(1.0f - lifeTime_ / duration, 0.0f, 1.0f);
		// 発動途中でプレイヤーが旋回しても爪同士の配置が回転しないよう、初回の向きを固定する。
		if (!isClawSlashYawInitialized_) {
			clawSlashYaw_ = motionAnchor_->GetTransform().rotate.y;
			isClawSlashYawInitialized_ = true;
		}
		const Vector3 forward{std::sin(clawSlashYaw_), 0.0f, std::cos(clawSlashYaw_)};
		const Vector3 right{std::cos(clawSlashYaw_), 0.0f, -std::sin(clawSlashYaw_)};
		// 爪番号を中央基準（3本なら-1, 0, 1）へ変換し、各爪を平行にずらす。
		const float centeredIndex = static_cast<float>(clawSlashIndex_) - (static_cast<float>(clawSlashCount_) - 1.0f) * 0.5f;
		const float localX = -0.9f + 1.8f * progress + centeredIndex * 0.34f;
		const float localY = 1.15f - 0.70f * progress + centeredIndex * 0.18f;
		const float localZ = 1.55f + std::abs(centeredIndex) * 0.03f;

		// 向きは固定する一方、基準位置は毎フレーム取得してプレイヤーの移動には追従させる。
		owner->GetTransform().translate = motionAnchor_->GetTransform().translate +
		    localX * right + Vector3{0.0f, localY, 0.0f} + localZ * forward;
		owner->GetTransform().rotate.y = clawSlashYaw_;
		owner->GetTransform().rotate.z = -0.65f;
	}

} // namespace SVEngine

