#pragma once

namespace SVEngine {

/// <summary>Componentを各機能へ登録するときに共有する安定ID・表示名・保存キーです。</summary>
struct ComponentTypeMetadata {
	const char* id;
	const char* displayName;
	const char* jsonKey;
};

namespace ComponentTypes {
inline constexpr ComponentTypeMetadata kObject3d{"object3d", "3Dオブジェクト", "object3d"};
inline constexpr ComponentTypeMetadata kPointLight{"point_light", "点光源", "pointLightComponent"};
inline constexpr ComponentTypeMetadata kGlowBillboard{"glow_billboard", "発光ビルボード", "glowBillboard"};
inline constexpr ComponentTypeMetadata kSprite{"sprite", "スプライト", "sprite"};
inline constexpr ComponentTypeMetadata kText{"text", "テキスト", "text"};
inline constexpr ComponentTypeMetadata kCamera{"camera", "カメラ", "camera"};
inline constexpr ComponentTypeMetadata kParticleEmitter{"particle_emitter", "パーティクルエミッター", "particleEmitter"};
inline constexpr ComponentTypeMetadata kPlayer{"player", "プレイヤー", "player"};
inline constexpr ComponentTypeMetadata kPlayerAttack{"player_attack", "プレイヤー攻撃", "playerAttack"};
inline constexpr ComponentTypeMetadata kEnemySpawnPoint{"enemy_spawn_point", "敵の出現地点", "enemySpawnPoint"};
inline constexpr ComponentTypeMetadata kEnemy{"enemy", "敵", "enemy"};
inline constexpr ComponentTypeMetadata kOBBCollider{"obb_collider", "OBBコライダー", "obbCollider"};
inline constexpr ComponentTypeMetadata kSphereCollider{"sphere_collider", "球コライダー", "sphereCollider"};
} // namespace ComponentTypes

} // namespace SVEngine
