#include "components/EnemyAttackEntity/EnemyAttackEntityComponent.h"

namespace SVEngine {

void EnemyAttackEntityComponent::Initialize() {}

void EnemyAttackEntityComponent::Update() {
	if (!GetOwner()) {
		return;
	}
	EulerTransform& transform = GetOwner()->GetTransform();
	previousPosition_ = transform.translate;
	const float deltaTime = GameTime::GetDeltaTime();
	const float previousTime = elapsedTime_;
	elapsedTime_ += deltaTime;
	if (elapsedTime_ <= windup_) return;
	const float activeDelta = elapsedTime_ - (std::max)(previousTime, windup_);
	const float frameScale = GameTime::GetFrameScale60() * (deltaTime > 0.0f ? activeDelta / deltaTime : 0.0f);

	// 敵弾は大量生成される短命オブジェクトなので、個別のheap確保と仮想呼び出しを避ける。
	switch (motionType_) {
	case EnemyAttackEntityMotionType::Homing: {
		if (homingTarget_) {
			Vector3 toTarget = homingTarget_->GetTransform().translate - transform.translate;
			toTarget.y = 0.0f;
			if (Length(toTarget) > MathConstants::kDirectionEpsilon) {
				if (homingTurnRate_ > 0.0f) {
					const float currentYaw = std::atan2(direction_.x, direction_.z);
					const float targetYaw = std::atan2(toTarget.x, toTarget.z);
					const float difference = std::remainder(targetYaw - currentYaw, MathConstants::kTwoPi);
					const float maxTurn = homingTurnRate_ * activeDelta;
					const float yaw = currentYaw + std::clamp(difference, -maxTurn, maxTurn);
					direction_ = {std::sin(yaw), 0.0f, std::cos(yaw)};
				} else {
					direction_ = Normalize(toTarget);
				}
			}
		}
		transform.translate = transform.translate + (speed_ * frameScale) * direction_;
		transform.rotate.y = std::atan2(direction_.x, direction_.z);
		break;
	}
	case EnemyAttackEntityMotionType::ExpandingOrbit:
	case EnemyAttackEntityMotionType::ContractingOrbit: {
		const float radialDirection = motionType_ == EnemyAttackEntityMotionType::ExpandingOrbit ? 1.0f : -1.0f;
		orbitRadius_ = (std::max)(0.15f, orbitRadius_ + radialDirection * orbitRadialSpeed_ * frameScale);
		orbitAngle_ += orbitAngularSpeed_ * activeDelta;
		transform.translate = orbitCenter_ + Vector3{
			std::sin(orbitAngle_) * orbitRadius_, orbitHeight_, std::cos(orbitAngle_) * orbitRadius_};
		const Vector3 movement = transform.translate - previousPosition_;
		if (Length(movement) > MathConstants::kDirectionEpsilon) {
			direction_ = Normalize(movement);
			transform.rotate.y = std::atan2(direction_.x, direction_.z);
		}
		break;
	}
	case EnemyAttackEntityMotionType::Linear:
	default:
		transform.translate = transform.translate + (speed_ * frameScale) * direction_;
		break;
	}
}

void EnemyAttackEntityComponent::SetDirection(const Vector3& direction) {
	direction_ = Length(direction) > MathConstants::kDirectionEpsilon ? Normalize(direction) : Vector3{0.0f, 0.0f, 1.0f};
}

const Vector3& EnemyAttackEntityComponent::GetDirection() const { return direction_; }

const Vector3& EnemyAttackEntityComponent::GetPreviousPosition() const { return previousPosition_; }

void EnemyAttackEntityComponent::SetMotionType(EnemyAttackEntityMotionType motionType) {
	motionType_ = motionType;
}

EnemyAttackEntityMotionType EnemyAttackEntityComponent::GetMotionType() const { return motionType_; }

void EnemyAttackEntityComponent::SetExpandingOrbit(
	const Vector3& center, float angle, float initialRadius, float angularSpeed, float radialSpeed, float height) {
	orbitCenter_ = center;
	orbitAngle_ = angle;
	orbitRadius_ = (std::max)(0.0f, initialRadius);
	orbitAngularSpeed_ = angularSpeed;
	orbitRadialSpeed_ = (std::max)(0.0f, radialSpeed);
	orbitHeight_ = height;
	SetMotionType(EnemyAttackEntityMotionType::ExpandingOrbit);
}

void EnemyAttackEntityComponent::SetContractingOrbit(
	const Vector3& center, float angle, float initialRadius, float angularSpeed, float radialSpeed, float height) {
	orbitCenter_ = center;
	orbitAngle_ = angle;
	orbitRadius_ = (std::max)(0.0f, initialRadius);
	orbitAngularSpeed_ = angularSpeed;
	orbitRadialSpeed_ = (std::max)(0.0f, radialSpeed);
	orbitHeight_ = height;
	SetMotionType(EnemyAttackEntityMotionType::ContractingOrbit);
}

void EnemyAttackEntityComponent::SetHomingTarget(Entity* target) {
	homingTarget_ = target;
	SetMotionType(EnemyAttackEntityMotionType::Homing);
}

void EnemyAttackEntityComponent::SetSpeed(float speed) { speed_ = (std::max)(0.0f, speed); }

void EnemyAttackEntityComponent::SetAttack(float attack) { attack_ = (std::max)(0.0f, attack); }

float EnemyAttackEntityComponent::GetAttack() const { return attack_; }

void EnemyAttackEntityComponent::SetSize(float size) { size_ = (std::max)(0.01f, size); }

float EnemyAttackEntityComponent::GetSize() const { return size_; }

void EnemyAttackEntityComponent::SetLifeTime(float lifeTime) { lifeTime_ = (std::max)(0.0f, lifeTime); }

void EnemyAttackEntityComponent::SetAppearance(EnemyAttackAppearance appearance, float windup, float homingTurnRate) {
	appearance_ = appearance;
	windup_ = windup;
	homingTurnRate_ = homingTurnRate;
}

bool EnemyAttackEntityComponent::CanHit() const {
	return !hit_ && !IsExpired() && elapsedTime_ >= windup_ && appearance_ != EnemyAttackAppearance::TenguShadow;
}

bool EnemyAttackEntityComponent::ShouldSplit() const {
	return IsEnabled() && appearance_ == EnemyAttackAppearance::SplitSeed && !hit_ && elapsedTime_ >= lifeTime_;
}

bool EnemyAttackEntityComponent::IsExpired() const {
	const bool finishPresentation = appearance_ == EnemyAttackAppearance::SkyLaser ||
		appearance_ == EnemyAttackAppearance::CatShadow;
	return elapsedTime_ >= lifeTime_ || (hit_ && !finishPresentation);
}

void EnemyAttackEntityComponent::MarkHit() { hit_ = true; }

} // namespace SVEngine

