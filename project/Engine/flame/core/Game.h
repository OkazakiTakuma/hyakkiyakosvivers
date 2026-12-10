#pragma once
#include "core/AbstractSceneFactory.h"
#include "camera/Camera.h"
#include "core/FlameWork.h"
#include "core/Entity.h"
#include "SceneManager.h"
#include <memory>

namespace SVEngine {

class Game : public FlameWork {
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
	/// 現在の状態をもとに描画処理を行います。
	/// </summary>
	void Draw() override;
	/// <summary>
	/// 確保したリソースを解放し、終了処理を行います。
	/// </summary>
	void Finalize() override;
private:
	std::unique_ptr<Camera> camera_ = nullptr;
	std::unique_ptr<AbstractSceneFactory> sceneFactory_ = nullptr;
	std::unique_ptr<SceneManager> sceneManager_ = nullptr;
	std::unique_ptr<Entity> recordingIndicator_ = nullptr;

};

} // namespace SVEngine

