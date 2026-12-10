#pragma once
#include "base_scene/BaseScene.h"
#include "core/Entity.h"
#include "object/Object3dComponent.h"
#include "particle/ParticleEmitterComponent.h"
#include "sky/AtmosphereSky.h"
#include "SpriteComponent.h"
#include "instancing/GrassInstancingModel.h"
#include "DemoSceneControl.h"


class GamePlayScene: public SVEngine::BaseScene, public IDemoGameplayControl {
public:
	/// <summary>
	/// 必要なリソースを準備し、オブジェクトを初期化します。
	/// </summary>
	void Initialize() override;
	/// <summary>
	/// 毎フレームの状態更新を行います。
	/// </summary>
	void Update() override;
	/// <summary>
	/// スカイボックスの描画処理を行います。
	/// </summary>
	void DrawSkyBox() override;
	/// <summary>
	/// 2D 要素の描画処理を行います。
	/// </summary>
	void Draw2D() override;
	/// <summary>ゲームHUDより手前へポーズメニューを描画します。</summary>
	void DrawOverlay2D() override;
	/// <summary>
	/// 3D 要素の描画処理を行います。
	/// </summary>
	void Draw3D() override;
	/// <summary>
	/// 確保したリソースを解放し、終了処理を行います。
	/// </summary>
	void Finalize() override;
	/// ゲームプレイ画面の「Show Particles」設定を共通描画処理へ反映します。
	bool IsParticleRenderingEnabled() const override { return isShowParticles_; }
	bool DrawsGrassBetweenSceneLayers() const override { return isShowInstancing_ && instancingModel_ != nullptr; }
	const char* GetDemoParticleCue() const override { return demoParticleCue_; }

private:
	void UpdateParticleDemo();
	void FireDemoMagatama(SVEngine::Entity& player, const SVEngine::Entity& boss, float damage, int colorIndex);
	std::string demoPlayerName_;
	std::string demoBomberName_;
	std::string demoBossName_;
	const char* demoParticleCue_ = "自爆敵の導火線に注目";
	float demoPhaseElapsed_ = 0.0f;
	int demoShownPatterns_ = 0;
	bool demoShotFired_ = false;
	SVEngine::Vector3 demoDodgeTarget_{};
	bool isShowSkyBox_ = false;
	bool isShowSprite_ = true;
	bool isShowSprites_ = true;
	bool isShowObject3D_ = true;
	bool isShowInstancing_ = true;
	bool isShowSphere_ = true;
	bool isShowCylinder_ = true;
	bool isShowParticles_ = true;
	enum class PauseMenuItem { Resume, Retry, StageSelect, Count };
	int selectedPauseMenuItem_ = static_cast<int>(PauseMenuItem::Resume);
	std::unique_ptr<SVEngine::Sprite> pauseOverlaySprite_;
	std::unique_ptr<SVEngine::Sprite> pausePanelSprite_;
	std::unique_ptr<SVEngine::Sprite> pauseSelectionSprite_;
	std::unique_ptr<SVEngine::Entity> pauseTitleTextObject_;
	std::vector<std::unique_ptr<SVEngine::Entity>> pauseMenuTextObjects_;
	std::unique_ptr<SVEngine::Entity> pauseInstructionTextObject_;
	/// <summary>プレイ中だけ画面右下へ表示する操作ガイドを生成します。</summary>
	void InitializeControlGuide();
	/// <summary>直前に操作された入力デバイスを調べ、表示するアイコンを切り替えます。</summary>
	void UpdateControlGuideDevice();
	/// <summary>入力アイコンと対応する操作を画面右下へ描画します。</summary>
	void DrawControlGuide();
	bool controlGuideUsesGamepad_ = false;
	std::array<std::array<std::unique_ptr<SVEngine::Sprite>, 3>, 2> controlGuideIcons_;
	std::array<std::unique_ptr<SVEngine::Entity>, 3> controlGuideActionTextObjects_;
	std::unique_ptr<SVEngine::Entity> spriteObject_ = nullptr;
	SVEngine::SpriteComponent* spriteComponent_ = nullptr;

	std::vector<std::unique_ptr<SVEngine::Entity>> spriteObjects_;
	std::vector<SVEngine::SpriteComponent*> spriteComponents_;
	std::unique_ptr<SVEngine::Entity> object3dObject_ = nullptr;
	SVEngine::Object3dComponent* modelComponent_ = nullptr;
	std::unique_ptr<SVEngine::Entity> sphereGameObject_ = nullptr;
	SVEngine::Object3dComponent* sphereComponent_ = nullptr;
	std::unique_ptr<SVEngine::Entity> cylinderGameObject_ = nullptr;
	SVEngine::Object3dComponent* cylinderComponent_ = nullptr;

	std::vector<std::unique_ptr<SVEngine::Entity>> emitterObjects_;
	std::vector<SVEngine::ParticleEmitterComponent*> emitters_;
	int currentParticleIndex_ = 0;
	std::vector<std::string> availableTextures_;
	SVEngine::Vector3 cameraPosition_={0.0f, 0.0f, 0.0f};
	SVEngine::Vector3 cameraRotation_={0.0f, 0.0f, 0.0f};

	SVEngine::EulerTransform spriteTransform_={};
	SVEngine::EulerTransform spriteUVTransform_={};
	SVEngine::Vector4 spriteColor_={};
	SVEngine::Vector2 spriteSize_={};
	SVEngine::Vector2 spriteAnchor_={0.0f, 0.0f};
	bool isFlipX_ = false;
	bool isFlipY_ = false;
	SVEngine::Vector2 textureLeftTop_={0.0f, 0.0f};
	SVEngine::Vector2 textureSize_={0.0f, 0.0f};
	SVEngine::Vector3 modelPosition_={0.0f, 0.0f, 0.0f};
	SVEngine::Vector3 modelRotation_={0.0f, 0.0f, 0.0f};
	SVEngine::Vector3 modelScale_={1.0f, 1.0f, 1.0f};
	/// <summary>
	/// SceneModels を読み込み、内部データへ反映します。
	/// </summary>
	void LoadSceneModels();
	/// <summary>プレイヤーが力尽きて倒れるゲームオーバー演出を開始します。</summary>
	void BeginDefeatPresentation();
	/// <summary>敵や攻撃を止めたまま、プレイヤーの倒れ込みと暗転を更新します。</summary>
	void UpdateDefeatPresentation();
	/// <summary>倒れ込みの後半に暗幕と「力尽きた」表示を重ねます。</summary>
	void DrawDefeatPresentation();
	/// <summary>ポーズメニューの描画リソースを生成します。</summary>
	void InitializePauseMenu();
	/// <summary>霧と選択キャラクター固有の登場動作を使う開始演出を準備します。</summary>
	void BeginStartPresentation();
	/// <summary>ゲーム時間を止めたまま開始演出だけを更新します。</summary>
	void UpdateStartPresentation();
	/// <summary>2D霧と粒状の深度霧を同じ進行度でフェードイン・フェードアウトさせます。</summary>
	void UpdateStartFogFade(float normalizedTime);
	/// <summary>霧と開戦表示をHUDより手前へ描画します。</summary>
	void DrawStartPresentation();
	/// <summary>ポーズ中の項目選択と決定入力を処理します。</summary>
	void UpdatePauseMenu();
	/// <summary>ポーズ状態を切り替え、ゲーム時間へ反映します。</summary>
	void SetPauseMenuOpen(bool isOpen);
	/// <summary>選択中のステージに合わせた環境光を全3Dモデルへ反映します。</summary>
	void ApplyStageLighting();
	/// <summary>プレイヤーと近い敵を、草を押し分けるGPU入力へ反映します。</summary>
	void UpdateGrassInteractors(const SVEngine::Vector3& cameraPosition);
	bool startPresentationInitialized_ = false;
	bool startPresentationActive_ = false;
	float startPresentationElapsed_ = 0.0f;
	float startFogAlpha_ = 1.0f;
	float startWhiteAlpha_ = 1.0f;
	SVEngine::Entity* startPresentationPlayer_ = nullptr;
	SVEngine::EulerTransform startPresentationBaseTransform_{};
	/// <summary>プレイヤー定義から取得したゲーム開始時の移動演出スタイルです。</summary>
	std::string startPresentationStyle_ = "pop";
	std::array<std::unique_ptr<SVEngine::Sprite>, 3> startFogSprites_;
	std::unique_ptr<SVEngine::Sprite> startWhiteSprite_;
	std::unique_ptr<SVEngine::Sprite> startMessageSprite_;
	bool defeatPresentationActive_ = false;
	bool defeatTransitionRequested_ = false;
	float defeatPresentationElapsed_ = 0.0f;
	SVEngine::Entity* defeatPresentationPlayer_ = nullptr;
	std::unique_ptr<SVEngine::Entity> defeatMessageTextObject_;
	/// <summary>
	/// ImGui によるデバッグ用 UI の表示と編集処理を行います。
	/// </summary>
	void ImGuiUpdate();
	SVEngine::Vector4 lightColor_ = {1.0f, 1.0f, 1.0f, 1.0f};
	SVEngine::Vector3 lightDirection_ = {0.0f, -1.0f, 0.0f};
	float lightIntensity_ = 1.0f;
	bool isParticleEmit_ = false;
	std::unique_ptr<SVEngine::AtmosphereSky> atmosphereSky_ = nullptr;
	std::unique_ptr<SVEngine::SkyBox> skyBox_ = nullptr;
	std::unique_ptr<SVEngine::GrassInstancingModel> instancingModel_ = nullptr;

};
