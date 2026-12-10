#pragma once
#include <cstdint>
#include "core/AbstractSceneFactory.h"
#include "base_scene/StageResultData.h"
#include "data/EnemyWaveData.h"
#include "DemoDirector.h"
#include "GameProgress.h"
#include "StageUnlockCatalog.h"
#include "Vector.h"

#include <memory>
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace SVEngine {
class BaseScene;
class Camera;
class Entity;
class Sprite;
struct PlayerStats;
} // namespace SVEngine

/// <summary>シーン切り替え時に使用する画面演出です。</summary>
enum class SceneTransitionType {
	kNone,           ///< 演出を行わず、次の更新で即時切り替えます。
	kFade,           ///< 指定色の透明度を変化させて画面全体を覆います。
	kFadeWhite,      ///< 白で画面を覆い、霧や閃光から自然につなぎます。
	kWipeLeft,       ///< 画面左端から右方向へ覆います。
	kWipeRight,      ///< 画面右端から左方向へ覆います。
	kCurtains,       ///< 画面の左右から中央へ向けて閉じます。
	kHorizontalBars  ///< 横帯を左右交互の方向から伸ばします。
};

/// <summary>シーン遷移の既定値です。ChangeSceneごとに種類だけ上書きすることもできます。</summary>
struct SceneTransitionSettings {
	SceneTransitionType type = SceneTransitionType::kFade; ///< ChangeSceneで使用する既定パターンです。
	float outDuration = 0.35f;                            ///< 現在のシーンを覆い切るまでの秒数です。
	float inDuration = 0.35f;                             ///< 新しいシーンを表示し切るまでの秒数です。
	SVEngine::Vector4 color = {0.0f, 0.0f, 0.0f, 1.0f};            ///< 遷移オーバーレイのRGBA色です。
};

/// <summary>
/// 現在のシーンと遷移先シーンを所有し、ライフサイクルと描画呼び出しを管理します。
/// シーン生成そのものはAbstractSceneFactoryへ委譲します。
/// </summary>
class SceneManager {
private:
	/// <summary>Idle → Out → シーン交換 → In → Idleの順で遷移します。</summary>
	enum class TransitionPhase { kIdle, kOut, kIn };

public:
	SceneManager();
	/// <summary>
	/// 破棄時に必要な解放処理を行います。
	/// </summary>
	~SceneManager();

	SceneManager(const SceneManager&) = delete;
	SceneManager& operator=(const SceneManager&) = delete;

	/// <summary>
	/// 次のシーンへの切り替えを予約します。
	/// </summary>
	/// <param name="sceneName">対象となるシーン名を指定します。</param>
	void ChangeScene(const std::string& sceneName);
	/// <summary>この切り替えに限り、指定した遷移パターンを使用します。</summary>
	void ChangeScene(const std::string& sceneName, SceneTransitionType transitionType);
	/// <summary>この切り替えに限り、遷移パターンとOut/In時間を指定します。</summary>
	void ChangeScene(const std::string& sceneName, SceneTransitionType transitionType,
		float outDuration, float inDuration);
	/// <summary>以降のシーン切り替えに使用する既定設定を更新します。</summary>
	void SetTransitionSettings(const SceneTransitionSettings& settings);
	/// <summary>現在のシーン遷移設定を取得します。</summary>
	const SceneTransitionSettings& GetTransitionSettings() const { return transitionSettings_; }
	/// <summary>フェードアウトまたはフェードインの途中かどうかを返します。</summary>
	bool IsTransitioning() const { return transitionPhase_ != TransitionPhase::kIdle; }
	/// <summary>現在表示中のシーン名を返します。</summary>
	const std::string& GetCurrentSceneName() const { return currentSceneName_; }
	bool IsDebugBattleActive() const { return currentSceneName_ == "DEBUG_BATTLE"; }
	/// <summary>選択画面で決定したプレイヤータイプを、ゲームプレイ生成時まで保持します。</summary>
	void SetSelectedPlayerTypeName(const std::string& playerTypeName) { selectedPlayerTypeName_ = playerTypeName; }
	/// <summary>現在選択されているプレイヤータイプ名を返します。</summary>
	const std::string& GetSelectedPlayerTypeName() const { return selectedPlayerTypeName_; }
	/// <summary>指定したプレイヤータイプが現在選択可能かを返します。</summary>
	bool IsPlayerTypeUnlocked(const std::string& playerTypeName) const;
	/// <summary>指定プレイヤーの開放に必要なクリア済みステージIDを返します。条件なしなら空文字です。</summary>
	std::string GetPlayerUnlockPrerequisiteStage(const std::string& playerTypeName) const;
	/// <summary>
	/// 毎フレームの状態更新を行います。
	/// </summary>
	void Update();
	/// <summary>
	/// スカイボックスの描画処理を行います。
	/// </summary>
	void DrawSkyBox();
	/// <summary>
	/// 2D 要素の描画処理を行います。
	/// </summary>
	void Draw2D();
	/// <summary>
	/// 3D 要素の描画処理を行います。
	/// </summary>
	void Draw3D();
	/// <summary>現在のシーンをライト視点の影テクスチャへ描画します。</summary>
	void DrawShadowMap();
	void DrawEditorImGui();

	void SetSceneFactory(SVEngine::AbstractSceneFactory* factory) { sceneFactory_ = factory; }
	void SetFallbackCamera(SVEngine::Camera* camera) { fallbackCamera_ = camera; }
	void SetScenePlaying(bool isPlaying) { isScenePlaying_ = isPlaying; }
	bool IsScenePlaying() const { return isScenePlaying_; }
	/// <summary>F1で開始した自動デモが実行中かどうかを返します。</summary>
	bool IsDemoPlayActive() const { return demoDirector_.IsActive(); }
	bool RequestWavePlaytest(SVEngine::EnemyWave& wave);
	bool IsWavePlaytestActive() const { return suspendedPlaytestScene_ != nullptr; }
	bool IsWavePlacementEditing() const { return IsWavePlaytestActive() && wavePlacementEditing_; }
	void RequestWavePlaytestMode(bool editPlacement);
	void RequestFrameStep() { isFrameStepRequested_ = true; }
	/// <summary>シーン遷移中でなければ、現在の配置JSONからシーンを再構築します。</summary>
	bool ReloadCurrentSceneJson();
	/// <summary>現在のシーンまたはステージパターンが実際に使用しているJSONパスを返します。</summary>
	std::string GetCurrentSceneJsonPath() const;
	void RefreshGameplayStagePatterns();
	void SetSelectedGameplayStageId(const std::string& stageId);
	const std::string& GetSelectedGameplayStageId() const { return selectedGameplayStageId_; }
	const std::string& GetActiveGameplayStageId() const { return activeGameplayStageId_; }
	/// <summary>内部ステージIDをプレイヤー向けの表示名へ変換します。</summary>
	std::string GetGameplayStageDisplayName(const std::string& stageId) const;
	const std::vector<std::string>& GetGameplayStageIds() const { return gameplayStageIds_; }
	/// <summary>プレイヤー向けステージ選択へ表示するステージIDだけを返します。</summary>
	std::vector<std::string> GetSelectableGameplayStageIds() const;
	/// <summary>指定したステージが現在の進行度で選択可能かを返します。</summary>
	bool IsGameplayStageUnlocked(const std::string& stageId) const;
	/// <summary>指定ステージの開放に必要なクリア済みステージIDを返します。条件なしなら空文字です。</summary>
	std::string GetGameplayStageUnlockPrerequisite(const std::string& stageId) const;
	/// <summary>ステージクリアに応じて次のステージを開放し、進行データへ保存します。</summary>
	void RecordGameplayStageClear(const std::string& stageId);
	/// <summary>ゲームプレイ終了時の戦績をシーン遷移後まで保持します。</summary>
	void SetStageResultData(const SVEngine::StageResultData& resultData) { stageResultData_ = resultData; }
	/// <summary>最後に確定した戦績を返します。</summary>
	const SVEngine::StageResultData& GetStageResultData() const { return stageResultData_; }
	/// <summary>全シーンで共有する現在の所持金を返します。</summary>
	int32_t GetMoney() const { return gameProgress_.GetMoney(); }
	/// <summary>保存済みのゲーム進行と実行中の進行状態を初期状態へ戻します。</summary>
	void ResetGameProgress();
	/// <summary>獲得金を所持金へ加算し、進行データへ保存します。</summary>
	void AddMoney(int32_t amount);
	/// <summary>残高が足りる場合だけ所持金を消費し、進行データへ保存します。</summary>
	bool SpendMoney(int32_t amount);
	/// <summary>ショップ購入を一度だけ保存し、失敗時は残高とレベルを購入前へ戻します。</summary>
	ShopPurchaseResult PurchaseGlobalShopUpgrade(const std::string& upgradeId, int32_t price, int32_t maxLevel);
	/// <summary>指定プレイヤーへ共通ステータス強化を適用済みのレベルを取得します。</summary>
	int32_t GetShopUpgradeLevelForPlayer(const std::string& playerTypeName, const std::string& upgradeId) const;
	/// <summary>指定プレイヤーへ共通ステータス強化を適用済みのレベルを更新して保存します。</summary>
	void SetShopUpgradeLevelForPlayer(const std::string& playerTypeName, const std::string& upgradeId, int32_t level);
	/// <summary>全キャラクター共通商品の購入レベルを取得します。</summary>
	int32_t GetGlobalShopUpgradeLevel(const std::string& upgradeId) const;
	/// <summary>全キャラクター共通商品の購入レベルを更新して保存します。</summary>
	void SetGlobalShopUpgradeLevel(const std::string& upgradeId, int32_t level);
	/// <summary>全体強化による獲得経験値の加算率を百分率で返します。</summary>
	float GetGlobalExperienceBonusPercent() const;
	/// <summary>全体強化倍率を適用したステージ獲得Gを返します。</summary>
	int32_t ApplyGlobalGoldBonus(int32_t baseAmount) const;
	/// <summary>基礎定義を変更せず、購入レベルからプレイヤーの実効能力を計算します。</summary>
	SVEngine::PlayerStats ApplyGlobalShopStatUpgrades(const SVEngine::PlayerStats& stats) const;

private:
	/// <summary>
	/// FallbackCamera を現在の状態へ反映します。
	/// </summary>
	void ApplyFallbackCamera();
	/// <summary>遷移先シーンを生成し、交換まで待機させます。</summary>
	void QueueNextScene(const std::string& sceneName);
	/// <summary>現在のシーンを終了し、待機中のシーンを初期化して交換します。</summary>
	void SwitchToNextScene();
	/// <summary>経過時間から遷移のフェーズと画面被覆率を更新します。</summary>
	void UpdateTransition();
	/// <summary>F1入力とステージ2の自動デモの再上映を処理します。</summary>
	void UpdateDemoPlay();
	bool UpdateWavePlaytest();
	void EndWavePlaytest();
	/// <summary>デモ再生中であることと停止操作を、全シーン共通の最前面へ表示します。</summary>
	void DrawDemoPlayGuide();
	/// <summary>選択中のパターンに従って最前面の遷移オーバーレイを描画します。</summary>
	void DrawTransition();
	/// <summary>共有する単色スプライトの1枚を、指定矩形へ配置して描画します。</summary>
	void SetTransitionSpriteRect(size_t index, float x, float y, float width, float height, float alpha);
	std::string GetGameplayStageJsonPath(const std::string& stageId) const;
	void ApplyGameplayStagePath(SVEngine::BaseScene* scene, const std::string& stageId) const;
	/// <summary>所持金とショップ購入レベルを進行データJSONから読み込みます。</summary>
	void LoadGameProgress();
	/// <summary>所持金とショップ購入レベルを進行データJSONへ書き込みます。</summary>
	bool SaveGameProgress() const;
	/// <summary>ステージごとの開放条件を編集用JSONから読み込みます。</summary>
	void LoadStageUnlockConditions();
	/// <summary>ImGuiで編集したステージ開放条件をJSONへ保存します。</summary>
	void SaveStageUnlockConditions() const;
	bool IsValidGameplayStageId(const std::string& stageId) const;
	int32_t FindGameplayStageIndex(const std::string& stageId) const;

	std::unique_ptr<SVEngine::BaseScene> scene_ = nullptr;
	std::unique_ptr<SVEngine::BaseScene> nextScene_ = nullptr;
	std::unique_ptr<SVEngine::BaseScene> suspendedPlaytestScene_;
	SVEngine::EnemyWave* wavePlaytestDraft_ = nullptr; // ウェーブエディターが保持する下書き
	std::optional<bool> requestedWavePlacementMode_;
	std::optional<SVEngine::Vector3> lastWavePlacementCameraPosition_;
	bool wavePlacementEditing_ = false;
	std::string sceneNameBeforePlaytest_;
	bool wavePlaytestExitRequested_ = false;
	bool wasScenePlayingBeforePlaytest_ = false;
	bool wasGamePausedBeforePlaytest_ = false;
	float timeScaleBeforePlaytest_ = 1.0f;
	float radialBlurBeforePlaytest_ = 0.0f;
	/// <summary>HorizontalBarsで使用する横帯の数であり、共有スプライトの最大数です。</summary>
	static constexpr size_t kTransitionSpriteCount = 8;
	/// <summary>実行時生成した1px白テクスチャを拡大して描く遷移用スプライトです。</summary>
	std::array<std::unique_ptr<SVEngine::Sprite>, kTransitionSpriteCount> transitionSprites_{};
	/// <summary>デモ再生中の操作案内を読みやすくする半透明パネルです。</summary>
	std::unique_ptr<SVEngine::Sprite> demoGuideBackgroundSprite_;
	/// <summary>デモ再生中に全シーンで表示するF1停止案内です。</summary>
	std::unique_ptr<SVEngine::Entity> demoGuideTextObject_;
	/// <summary>ゲーム画面で、現在発生中のパーティクルと使用箇所を説明します。</summary>
	std::unique_ptr<SVEngine::Entity> demoParticleGuideTextObject_;
	std::unique_ptr<SVEngine::Sprite> demoParticleGuideBackgroundSprite_;
	TransitionPhase transitionPhase_ = TransitionPhase::kIdle;
	SceneTransitionSettings transitionSettings_{};
	/// <summary>遷移開始時に確定し、途中の設定変更によるパターン切り替わりを防ぎます。</summary>
	SceneTransitionType activeTransitionType_ = SceneTransitionType::kFade;
	/// <summary>現在フェーズが開始してからの経過秒数です。</summary>
	float transitionElapsed_ = 0.0f;
	/// <summary>現在の切り替えに確定したフェードアウト時間です。</summary>
	float activeTransitionOutDuration_ = 0.35f;
	/// <summary>現在の切り替えに確定したフェードイン時間です。</summary>
	float activeTransitionInDuration_ = 0.35f;
	/// <summary>FadeWhiteのOut開始からIn終了まで途切れず進む、霧移動専用の経過秒数です。</summary>
	float transitionFogElapsed_ = 0.0f;
	/// <summary>画面が遷移色で覆われている割合です。0が表示、1が完全被覆です。</summary>
	float transitionCoverage_ = 0.0f;
	/// <summary>新シーンを白で隠したまま先に描画する準備フレーム数です。</summary>
	uint32_t transitionInWarmupFrames_ = 0;
	SVEngine::AbstractSceneFactory* sceneFactory_ = nullptr;
	SVEngine::Camera* fallbackCamera_ = nullptr;
	std::string currentSceneName_ = "None";
	bool audioEditorOpen_ = false;
	std::string nextSceneName_ = "None";
	int32_t selectedSceneIndex_ = 0;
	bool isScenePlaying_ = true;
	bool isFrameStepRequested_ = false;
	/// <summary>自動デモのタイマー・周回順・進行判断を所有します。</summary>
	DemoDirector demoDirector_;
	bool demoToggleRequested_ = false;
	std::string stageBeforeDemo_;
	/// <summary>シーンをまたいで引き継ぐプレイヤータイプです。初回は唯一開放済みの巫女を使用します。</summary>
	std::string selectedPlayerTypeName_ = "巫女";
	std::vector<std::string> gameplayStageIds_ = {"default"};
	std::string selectedGameplayStageId_ = "default";
	std::string activeGameplayStageId_ = "default";
	int32_t selectedGameplayStageIndex_ = 0;
	std::array<char, 64> newGameplayStageIdBuffer_{};
	std::string gameplayStageMessage_;
	/// <summary>GamePlaySceneからResultSceneへ受け渡す戦績のスナップショットです。</summary>
	SVEngine::StageResultData stageResultData_;
	/// <summary>遷移状態から分離した所持金・永続強化の正本です。</summary>
	GameProgress gameProgress_;
	/// <summary>進行状態とは分離した、ステージ・キャラクター開放条件の正本です。</summary>
	StageUnlockCatalog stageUnlockCatalog_;
};
