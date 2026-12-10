#include "core/Game.h"
#include "AudioManager.h"
#include "GameTime.h"
#include "ImGuiManager.h"
#include "Input.h"
#include "LineDrawer.h"
#include "particle/TrailRenderer.h"
#include "object/Object3dCommon.h"
#include "particle/ParticleManager.h"
#include"LineCommon.h"
#include "PostEffect.h"
#include "SpriteCommon.h"
#include "SceneFactory.h"
#include "SceneManager.h"
#include "sky/SkyBoxCommon.h"
#include "TextComponent.h"
#include <DbgHelp.h>
#include <strsafe.h>
#include <Xinput.h>

namespace SVEngine {

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
void Game::Initialize() {

	FlameWork::Initialize();
	AudioManager::GetInstance().Initialize();
	camera_ = std::make_unique<Camera>();
	camera_->SetTranslate({ 0.0f, 0.0f, -20.0f });
	Object3dCommon::GetInstance()->SetDefaultCamera(camera_.get());

	ParticleManager::GetInstance()->SetCamera(camera_.get());
	// SceneManagerはSceneFactoryへの非所有参照を保持するため、Factoryを先に生成する。
	sceneFactory_ = std::make_unique<SceneFactory>();
	sceneManager_ = std::make_unique<SceneManager>();
	sceneManager_->SetFallbackCamera(camera_.get());
	sceneManager_->SetSceneFactory(sceneFactory_.get());
	sceneManager_->ChangeScene("TITLE");
	SkyBoxCommon::GetInstance()->SetDefaultCamera(camera_.get());

	// 録画状態は画面上で確認できるようにするが、録画データには含めない画面専用 UI とする。
	recordingIndicator_ = std::make_unique<Entity>();
	recordingIndicator_->SetName("ScreenRecordingIndicator");
	TextComponent* recordingText = recordingIndicator_->AddComponent<TextComponent>();
	recordingText->SetText("● REC");
	recordingText->SetFontSize(28.0f);
	recordingText->SetColor({1.0f, 0.08f, 0.08f, 1.0f});
	recordingText->SetAnchor(TextComponent::Anchor::kTopRight);
}

/// <summary>
/// 毎フレームの状態更新を行います。
/// </summary>
void Game::Update() {
	ImGuiManager::GetInstance()->Begin();

	FlameWork::Update();
	if (FlameWork::IsEndRequest()) {
		return;
	}
	// ImGuiフレーム内で監視と操作UIを更新する。C++再ビルド成功時だけ旧EXEを通常終了させる。
	if (ImGuiManager::GetInstance()->UpdateHotReload(
		sceneManager_ ? sceneManager_->GetCurrentSceneJsonPath() : std::string(),
		[this]() { return sceneManager_ && sceneManager_->ReloadCurrentSceneJson(); })) {
		RequestEnd();
		return;
	}
	Input::GetInstance()->Update();
	AudioManager::GetInstance().Update(GameTime::GetUnscaledDeltaTime());

	// F11 に加えて Pad の BACK（View）ボタンにも同じ操作を割り当てる。
	// シーン更新より前に共通処理として判定するため、タイトルを含む全シーンで
	// コントローラからウィンドウ／フルスクリーン表示を切り替えられる。
	if (Input::GetInstance()->TriggerKey(DIK_F11) ||
		Input::GetInstance()->TriggerGamepadButton(XINPUT_GAMEPAD_BACK)) {
		ToggleFullscreen();
	}
	if (Input::GetInstance()->TriggerKey(DIK_F10)) {
		// 実際の保存は描画完了後に行い、途中のバックバッファを取得しない。
		SpriteCommon::GetInstance()->GetDxCommon()->RequestScreenshot();
	}
	if (Input::GetInstance()->TriggerKey(DIK_F9)) {
		// F9 を押すたびに MP4 録画の開始／停止を切り替える。
		SpriteCommon::GetInstance()->GetDxCommon()->ToggleScreenRecording();
	}
	if (camera_) {
		float aspectRatio = GetRenderAspectRatio();
#ifdef USE_IMGUI
		const float gameViewAspectRatio = ImGuiManager::GetInstance()->GetGameViewAspectRatio();
		if (!sceneManager_->IsDemoPlayActive() && gameViewAspectRatio > 0.0f) {
			aspectRatio = gameViewAspectRatio;
		}
#endif
		camera_->SetAspectRatio(aspectRatio);
		camera_->Update();
	}
	PostEffect::GetInstance()->UpdateHotkeys();

	const bool wasWavePlaytest = sceneManager_->IsWavePlaytestActive();
	sceneManager_->Update();

	// ゲームプレイとウェーブテストではEscapeを各シーンの操作に使う。
	if (Input::GetInstance()->TriggerKey(DIK_ESCAPE) &&
	    !wasWavePlaytest && !sceneManager_->IsWavePlaytestActive() &&
	    !sceneManager_->IsDebugBattleActive() &&
	    (!sceneManager_ || sceneManager_->GetCurrentSceneName() != "GAMEPLAY")) {
		RequestEnd();
	}
}

/// <summary>
/// 現在の状態をもとに描画処理を行います。
/// </summary>
void Game::Draw() {
#pragma region Setup
	const bool isDemo = sceneManager_->IsDemoPlayActive();

	const auto drawHdrScene = [this]() {
		SkyBoxCommon::GetInstance()->SetDraw();
		sceneManager_->DrawSkyBox();

		Object3dCommon::GetInstance()->SetDraw();
		sceneManager_->Draw3D();
		Camera* defaultCamera = Object3dCommon::GetInstance()->GetDefaultCamera();
		TrailRenderer::GetInstance()->Draw(defaultCamera);
		LineDrawer::GetInstance()->Draw(defaultCamera);
	};

	PostEffect* postEffect = PostEffect::GetInstance();
	// 第2段階: 通常描画より先に、ライト視点から各オブジェクトの深度を書き込みます。
	Object3dCommon* object3dCommon = Object3dCommon::GetInstance();
	object3dCommon->BeginShadowMapPass();
	sceneManager_->DrawShadowMap();
	object3dCommon->EndShadowMapPass();
	// 3Dは常にHDRへ描画します。Master OFF時も表示にはHDRからsRGBへの変換が必要です。
	postEffect->PreDrawScene();
	drawHdrScene();
	postEffect->PostDrawScene();

	SkyBoxCommon::GetInstance()->GetDxCommon()->PreDraw();
	if (!isDemo) ImGuiManager::GetInstance()->ApplyGameViewRenderArea();
	postEffect->Draw();

	// UIはトーンマッピング後に描き、文字やメニューがBloomでにじむことを防ぎます。
	SpriteCommon::GetInstance()->SetDraw(BlendMode::kBlendModeNone);
	sceneManager_->Draw2D();
	ImGuiManager::GetInstance()->RestoreFullRenderArea();
	if (!isDemo) postEffect->DrawImGui();
	ImGuiManager::GetInstance()->End();
	if (!isDemo) ImGuiManager::GetInstance()->Draw();

	DirectXCommon* dxCommon = SpriteCommon::GetInstance()->GetDxCommon();
	if (dxCommon) {
		// REC 表示を描く前に録画フレームを確定し、保存動画へインジケーターが映り込むのを防ぐ。
		dxCommon->CaptureFrameBeforeOverlay();
	}
	if (recordingIndicator_ && dxCommon && dxCommon->IsScreenRecording()) {
		// 画面サイズが変わっても右上から一定の余白を保つ。
		recordingIndicator_->GetTransform().translate = {
			static_cast<float>(dxCommon->GetRenderWidth()) - 20.0f,
			16.0f,
			0.0f};
		recordingIndicator_->Draw2D();
	}

	SpriteCommon::GetInstance()->GetDxCommon()->PostDraw();
	ImGuiManager::GetInstance()->DrawPlatformWindows();

#pragma endregion
}

/// <summary>
/// 確保したリソースを解放し、終了処理を行います。
/// </summary>
void Game::Finalize() {
	recordingIndicator_.reset();
	sceneManager_.reset();
	sceneFactory_.reset();
	AudioManager::GetInstance().Finalize();
	camera_.reset();
	FlameWork::Finalize();
}

} // namespace SVEngine

