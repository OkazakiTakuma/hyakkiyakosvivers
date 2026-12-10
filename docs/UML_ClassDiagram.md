# 百鬼夜行サバイバーズ 主要クラス図

## シーンの生成・所有

`Game` はシーンマネージャーとファクトリを所有する。`SceneManager` は現在・遷移先・テストプレイ中の退避シーンをそれぞれ `std::unique_ptr<BaseScene>` で管理する。`BaseScene::sceneManager_` はシーン切り替えなどを依頼するための非所有ポインタ。

```mermaid
classDiagram
direction TB

class FlameWork {
  <<abstract>>
  -bool endRequest_
  -unique_ptr~WinApp~ winApp_
  -unique_ptr~DirectXCommon~ dxCommon_
  -unique_ptr~ImGuiManager~ imguiManager_
  +Initialize()
  +Update()
  +Draw()
  +Finalize()
  +Run()
}

class Game {
  -unique_ptr~Camera~ camera_
  -unique_ptr~AbstractSceneFactory~ sceneFactory_
  -unique_ptr~SceneManager~ sceneManager_
  +Initialize()
  +Update()
  +Draw()
  +Finalize()
}

class AbstractSceneFactory {
  <<interface>>
  +CreateScene(sceneName) unique_ptr~BaseScene~
}

class SceneFactory {
  +CreateScene(sceneName) unique_ptr~BaseScene~
}

class SceneManager {
  -unique_ptr~BaseScene~ scene_
  -unique_ptr~BaseScene~ nextScene_
  -unique_ptr~BaseScene~ suspendedPlaytestScene_
  -GameProgress gameProgress_
  -DemoDirector demoDirector_
  +SetSceneFactory(factory)
  +ChangeScene(sceneName, transitionType)
  +Update()
  +Draw2D()
  +Draw3D()
}

class BaseScene {
  -SceneManager* sceneManager_
  -SceneWorld sceneObjects_
  -CombatSystem combatSystem_
  -EnemySpawnSystem enemySpawnSystem_
  -LootDropService lootDropService_
  -GameplaySession gameplaySession_
  -GameplayHud gameplayHud_
  +Initialize()
  +Update()
  +Draw2D()
  +Draw3D()
  +Finalize()
}

class TitleScene

class StageSelectScene

class PlayerSelectScene

class ShopScene

class GamePlayScene

class ResultScene

FlameWork <|-- Game
Game *-- SceneManager : owns
Game *-- AbstractSceneFactory : owns
AbstractSceneFactory <|.. SceneFactory
SceneManager --> AbstractSceneFactory : creates scenes
SceneManager *-- "0..3" BaseScene : current / next / suspended

BaseScene <|-- TitleScene
BaseScene <|-- StageSelectScene
BaseScene <|-- PlayerSelectScene
BaseScene <|-- ShopScene
BaseScene <|-- GamePlayScene
BaseScene <|-- ResultScene
```

## Entity と攻撃コンポーネント

`SceneWorld` は Entity の寿命と検索索引を管理する。`PlayerAttackComponent` と `EnemyComponent` は Entity が所有するコンポーネントで、それぞれ攻撃生成要求を返す。`EntityComponent::owner_` は所属先 Entity への非所有ポインタ。

```mermaid
classDiagram
direction TB

class SceneWorld {
  -vector~unique_ptr Entity~ entities_
  -componentIndex_
  -nameIndex_
  +Update()
  +Draw2D()
  +Draw3D()
  +FindByName(name) Entity*
  +GetEntitiesWith~T~() Entity[]
  +Clear()
}

class Entity {
  -uint64 runtimeId_
  -string name_
  -EulerTransform transform_
  -vector~unique_ptr EntityComponent~ components_
  +AddComponent~T~() T*
  +GetComponent~T~() T*
  +RemoveComponent~T~()
  +Update()
  +Draw2D()
  +Draw3D()
  +Finalize()
}

class EntityComponent {
  -Entity* owner_
  -bool isEnabled_
  +Initialize()
  +Update()
  +Draw2D()
  +Draw3D()
  +Finalize()
}

class PlayerComponent {
  -PlayerStats stats_
  -float currentHealth_
  +AddExperience(value)
  +ApplyStats(stats)
}

class PlayerAttackComponent {
  -AttackSlotRuntime[] slots_
  -attackPatterns_
  -shotRequests_
  +Update()
  +AddAttackSlot(stats, level, enabled)
  +ConsumeShotRequests()
}

class EnemyComponent {
  -EnemyStats stats_
  -Entity* target_
  -float currentHealth_
  -shotRequests_
  +TakeDamage(value)
  +ConsumeShotRequests()
}

class IPlayerAttackPattern {
  <<interface>>
  +CreateShots(context, attackStats, levelStats, level) PlayerAttackShotRequest[]
}

class PlayerAttackEntityComponent

class EnemyAttackEntityComponent

SceneWorld *-- "0..*" Entity : owns
Entity *-- "0..*" EntityComponent : owns
EntityComponent <|-- PlayerComponent
EntityComponent <|-- PlayerAttackComponent
EntityComponent <|-- EnemyComponent
EntityComponent <|-- PlayerAttackEntityComponent
EntityComponent <|-- EnemyAttackEntityComponent
PlayerAttackComponent *-- IPlayerAttackPattern : strategies
PlayerAttackComponent --> PlayerComponent : reads attack modifiers
```

## ゲームプレイの責務

`BaseScene` はワールドと各サービスを保持し、更新順と Entity 生成を調整する。`SceneManager` は永続的なゲーム進行を `GameProgress` に、デモの進行を `DemoDirector` に委譲する。

| BaseScene が保持するクラス | 担当 |
|---|---|
| `SceneWorld` | Entity の所有と検索 |
| `EnemySpawnSystem` | スポーン地点、ボス戦、ステージクリアの判定 |
| `CombatSystem` | 衝突候補の検索、弾と対象の命中判定 |
| `LootDropService` | 敵撃破時の経験値、アイテム、ボス報酬の抽選 |
| `GameplaySession` | 撃破数、獲得金、生存時間などの戦績 |
| `GameplayHud` | HP、経験値、装備、獲得金の表示 |

## クラス間で受け渡すデータ

### 攻撃要求

```mermaid
classDiagram
direction LR

class PlayerAttackComponent {
  -AttackSlotRuntime[] slots_
  -attackPatterns_
  -shotRequests_
  +Update()
  +AddAttackSlot(stats, level, enabled)
  +ConsumeShotRequests()
}

class PlayerAttackShotRequest {
  +string attackName
  +string visualId
  +Vector3 position
  +Vector3 direction
  +float attack
  +float speed
  +float size
  +float lifeTime
  +Entity* motionAnchor
  +Entity* sourceOwner
}

class EnemyComponent {
  -EnemyStats stats_
  -Entity* target_
  -float currentHealth_
  -shotRequests_
  +TakeDamage(value)
  +ConsumeShotRequests()
}

class EnemyShotRequest {
  +Vector3 position
  +Vector3 direction
  +float speed
  +float attack
  +float size
  +float lifeTime
  +MotionType motionType
  +Entity* homingTarget
}

PlayerAttackComponent ..> PlayerAttackShotRequest : returns
EnemyComponent ..> EnemyShotRequest : returns
```

### 敵生成・命中・ドロップ

```mermaid
classDiagram
direction LR

class EnemySpawnSystem {
  -string activeBossObjectName_
  +Reset()
  +BeginBossEncounter(bossObjectName)
  +Update(world, selectionActive, pendingOffers) EnemySpawnUpdateResult
}

class EnemySpawnUpdateResult {
  +EnemySpawnRequest[] enemyRequests
  +bool hasBossEncounterRequest
  +BossEncounterRequest bossEncounter
  +bool stageCleared
}

class EnemySpawnRequest {
  +string enemyTypeName
  +Vector3 position
  +Entity* target
  +EnemyStatMultipliers statMultipliers
}

class CombatSystem {
  -CollisionSpatialGrid collisionSpatialGrid_
  -DebugStats collisionDebugStats_
  +UpdateColliderCollisions(world)
  +UpdateEnemyProjectileHits(world)
  +ResolvePlayerProjectileHit(projectile, enemy)
}

class PlayerProjectileHitResult {
  +bool hit
  +bool enemyDefeated
  +float damageDealt
}

class LootDropService {
  -mt19937 randomEngine_
  -BossRewardSettings bossRewardSettings_
  +Roll(enemy, position) LootDropResult
}

class LootDropResult {
  +ExperienceDropRequest experience
  +ItemDropRequest[] items
  +bool hasBossUpgrade
  +BossUpgradeDropRequest bossUpgrade
}

EnemySpawnSystem ..> EnemySpawnUpdateResult : returns
EnemySpawnUpdateResult *-- "0..*" EnemySpawnRequest : enemyRequests
CombatSystem ..> PlayerProjectileHitResult : returns
LootDropService ..> LootDropResult : returns
```

### ステージ戦績

```mermaid
classDiagram
direction LR

class GameplaySession

class SceneManager

class StageResultData {
  +StageResultEquipment[] attacks
  +StageResultEquipment[] statuses
  +bool stageCleared
  +int32_t defeatedEnemyCount
  +int32_t moneyEarned
  +float survivalTimeSeconds
}

class ResultScene

GameplaySession ..> StageResultData : makes
SceneManager *-- StageResultData : stores
ResultScene ..> StageResultData : displays
```

### 受け渡し内容一覧

| 送り元 | 受け取り先 | 渡すもの | 目的 |
|---|---|---|---|
| `SceneManager` | `AbstractSceneFactory` | シーン名 `string` | 指定された種類のシーンを生成する |
| `AbstractSceneFactory` | `SceneManager` | `unique_ptr<BaseScene>` | 生成したシーンの所有権を渡す |
| `PlayerAttackComponent` | `BaseScene` | `vector<PlayerAttackShotRequest>` | 攻撃の位置、方向、威力、速度、寿命、軌道を渡し、弾Entityを生成する |
| `EnemyComponent` | `BaseScene` | `vector<EnemyShotRequest>` | 敵弾の位置、方向、威力、速度、寿命、軌道を渡す |
| `BaseScene` | `EnemySpawnSystem` | `SceneWorld&`、選択画面状態、保留報酬状態 | スポーン地点とボスの状態を調べる |
| `EnemySpawnSystem` | `BaseScene` | `EnemySpawnUpdateResult` | 通常敵生成要求、ボス戦開始要求、ステージクリアを通知する |
| `BaseScene` | `CombatSystem` | `SceneWorld&`、弾Entity、敵Entity | 衝突候補の検索と精密判定を依頼する |
| `CombatSystem` | `BaseScene` | `PlayerProjectileHitResult` | 命中有無、撃破有無、実ダメージを返す |
| `BaseScene` | `LootDropService` | 撃破された `EnemyComponent` と座標 | 敵設定に基づくドロップ抽選を依頼する |
| `LootDropService` | `BaseScene` | `LootDropResult` | 経験値、アイテム、ボス報酬の生成要求を返す |
| `GameplaySession` | `BaseScene` | `StageResultData` | クリア状態、撃破数、獲得金、生存時間を確定する |
| `GamePlayScene` | `SceneManager` | `BaseScene` が組み立てた `StageResultData` | シーン切り替え後も戦績を保持する |
| `SceneManager` | `ResultScene` | `const StageResultData&` | 戦績と最終装備をリザルト画面に表示する |
| `BaseScene` | `GameplayHud` | `PlayerComponent*`、獲得金、表示可否 | HP、経験値、装備、獲得金を表示する |
| `BaseScene` | `SceneWorld` | `unique_ptr<Entity>` | 生成したEntityの所有権をSceneWorldへ移す |
| Repository群 | `BaseScene` / Assembler群 | `PlayerStats`、`EnemyStats`、攻撃定義 | JSONの保存データを実行時Componentへ反映する |

## 矢印の意味

- `<|--` は継承。
- `<|..` はインターフェースの実装。
- `*--` は合成。黒菱形は所有側に付く。
- `-->` は利用・非所有参照。
- `..>` は引数や戻り値などでの型への依存。
