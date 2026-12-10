#pragma once

#include <cstdint>
#include "base_scene/BaseScene.h"
#include "DemoSceneControl.h"

/// <summary>左側の3Dモデルと右側の能力・初期武器情報からプレイヤーを選択します。</summary>
class PlayerSelectScene : public SVEngine::BaseScene, public IDemoPlayerSelectionControl {
public:
	void Initialize() override;
	void Update() override;
	void Draw2D() override;
	void Draw3D() override;
	void Finalize() override;
	bool IsParticleRenderingEnabled() const override { return false; }
	/// <summary>指定キャラクターを選び、通常の決定操作と同じ確定演出をデモ進行から開始します。</summary>
	bool BeginDemoPlayerConfirmation(const std::string& playerTypeName) override;

private:
	/// <summary>左右2カラムのパネル、見出し、操作案内を生成します。</summary>
	void CreateUi();
	/// <summary>選択変更時にモデル、能力値、初期武器表示をまとめて更新します。</summary>
	void RefreshSelectionPresentation();
	/// <summary>選択中タイプのモデルをプレビュー専用GameObjectとして生成し直します。</summary>
	void RebuildCharacterModel(const SVEngine::PlayerStats& stats);
	/// <summary>キャラクターごとの登場モーションと、その後の待機回転を更新します。</summary>
	void UpdateCharacterEntranceAnimation();
	/// <summary>選択を確定し、入力を止めて決定演出を開始します。</summary>
	void BeginSelectionConfirmation();
	/// <summary>決定したキャラクターの強調動作とゲーム開始への遷移を更新します。</summary>
	void UpdateSelectionConfirmation();
	/// <summary>決定時のフラッシュを最前面へ描画します。</summary>
	void DrawSelectionConfirmation(float width, float height);
	/// <summary>右上の能力パネルへ表示する文字列を生成します。</summary>
	std::string MakeStatusDescription(const SVEngine::PlayerStats& stats) const;
	/// <summary>右下の初期武器パネルへ表示する文字列を生成します。</summary>
	std::string MakeWeaponDescription(const SVEngine::PlayerStats& stats) const;

	/// <summary>Defaultを除いた、画面上で選択できるプレイヤータイプ一覧です。</summary>
	std::vector<std::string> playerTypeNames_;
	/// <summary>入力で現在フォーカスしているタイプの位置です。</summary>
	int32_t selectedPlayerIndex_ = 0;
	/// <summary>モデルと詳細表示へ最後に反映した位置です。</summary>
	int32_t presentedPlayerIndex_ = -1;
	/// <summary>プレビューモデルを緩やかに振るための経過時間です。</summary>
	float previewTime_ = 0.0f;
	/// <summary>決定演出中は選択移動と戻る入力を受け付けません。</summary>
	bool isSelectionConfirming_ = false;
	float selectionConfirmationElapsed_ = 0.0f;
	SVEngine::EulerTransform selectionConfirmationBaseTransform_{};
	/// <summary>現在表示中の登場演出スタイルと、その再生時間です。</summary>
	std::string entrancePresentationStyle_ = "pop";
	float entrancePresentationDuration_ = 1.2f;
	/// <summary>選択画面だけで使う3Dプレビュー用カメラです。</summary>
	std::unique_ptr<SVEngine::Camera> previewCamera_;
	/// <summary>選択中キャラクターの3D表示を所有します。</summary>
	std::unique_ptr<SVEngine::Entity> characterModelObject_;

	// 左のモデル領域と右の詳細領域を構成する単色パネルです。
	std::unique_ptr<SVEngine::Sprite> backgroundSprite_;
	std::unique_ptr<SVEngine::Sprite> modelPanelSprite_;
	std::unique_ptr<SVEngine::Sprite> modelPanelAccentSprite_;
	std::unique_ptr<SVEngine::Sprite> detailPanelSprite_;
	std::unique_ptr<SVEngine::Sprite> statusPanelSprite_;
	std::unique_ptr<SVEngine::Sprite> weaponPanelSprite_;
	std::unique_ptr<SVEngine::Sprite> weaponIconBackgroundSprite_;
	std::unique_ptr<SVEngine::Sprite> weaponIconSprite_;
	std::unique_ptr<SVEngine::Sprite> confirmationFlashSprite_;
	// キャラクター名、能力、武器詳細、操作案内を描画する文字オブジェクトです。
	std::unique_ptr<SVEngine::Entity> titleTextObject_;
	std::unique_ptr<SVEngine::Entity> characterNameTextObject_;
	std::unique_ptr<SVEngine::Entity> characterStateTextObject_;
	std::unique_ptr<SVEngine::Entity> statusHeadingTextObject_;
	std::unique_ptr<SVEngine::Entity> statusTextObject_;
	std::unique_ptr<SVEngine::Entity> weaponHeadingTextObject_;
	std::unique_ptr<SVEngine::Entity> weaponNameTextObject_;
	std::unique_ptr<SVEngine::Entity> weaponTextObject_;
	std::unique_ptr<SVEngine::Entity> pageTextObject_;
	std::unique_ptr<SVEngine::Entity> instructionTextObject_;
};
