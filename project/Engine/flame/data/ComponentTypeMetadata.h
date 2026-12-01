#pragma once

/// <summary>Componentを各機能へ登録するときに共有する安定ID・表示名・保存キーです。</summary>
struct ComponentTypeMetadata {
	const char* id;
	const char* displayName;
	const char* jsonKey;
};

namespace ComponentTypes {
inline constexpr ComponentTypeMetadata Object3d{"object3d", "3Dオブジェクト", "object3d"};
inline constexpr ComponentTypeMetadata PointLight{"point_light", "点光源", "pointLightComponent"};
inline constexpr ComponentTypeMetadata GlowBillboard{"glow_billboard", "発光ビルボード", "glowBillboard"};
inline constexpr ComponentTypeMetadata Sprite{"sprite", "スプライト", "sprite"};
inline constexpr ComponentTypeMetadata Text{"text", "テキスト", "text"};
inline constexpr ComponentTypeMetadata Camera{"camera", "カメラ", "camera"};
inline constexpr ComponentTypeMetadata ParticleEmitter{"particle_emitter", "パーティクルエミッター", "particleEmitter"};
inline constexpr ComponentTypeMetadata Player{"player", "プレイヤー", "player"};
inline constexpr ComponentTypeMetadata PlayerAttack{"player_attack", "プレイヤー攻撃", "playerAttack"};
inline constexpr ComponentTypeMetadata EnemySpawnPoint{"enemy_spawn_point", "敵の出現地点", "enemySpawnPoint"};
inline constexpr ComponentTypeMetadata Enemy{"enemy", "敵", "enemy"};
inline constexpr ComponentTypeMetadata OBBCollider{"obb_collider", "OBBコライダー", "obbCollider"};
inline constexpr ComponentTypeMetadata SphereCollider{"sphere_collider", "球コライダー", "sphereCollider"};
} // namespace ComponentTypes
