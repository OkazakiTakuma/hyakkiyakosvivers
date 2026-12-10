#pragma once
#include <cstdint>
#include "DirectXCommon.h"
#include "PerformanceMonitor.h"
#include "SrvManager.h"
#include "WinApp.h"
#include <string>
#include <chrono>
#include <unordered_map>
#include <vector>
#include <filesystem>
#include <functional>
#include <future>

#ifdef USE_IMGUI
#include "../../../imgui/imgui.h"
#include "../../../imgui/imgui_impl_dx12.h"
#include "../../../imgui/imgui_impl_win32.h"
struct ImGuiWindow;
#else
struct ImFont;
#endif

namespace SVEngine {

#ifndef USE_IMGUI
struct ImVec2 {
	float x = 0.0f;
	float y = 0.0f;
	ImVec2() = default;
	ImVec2(float xValue, float yValue) : x(xValue), y(yValue) {}
};
#endif

class ImGuiManager {
public:
	struct DroppedAssetPayload {
		enum class Type {
			kNone,
			kStageModel
		};

		Type type = Type::kNone;
		std::string path;
		float normalizedX = 0.5f;
		float normalizedY = 0.5f;
	};

	/// <summary>
	/// 共有インスタンスを取得します。
	/// </summary>
	static ImGuiManager* GetInstance();

	~ImGuiManager() = default;

	/// <summary>
	/// 必要なリソースを準備し、オブジェクトを初期化します。
	/// </summary>
	/// <param name="winApp">ウィンドウ管理オブジェクトを指定します。</param>
	/// <param name="dxCommon">DirectX 共通処理へアクセスするための参照を指定します。</param>
	void Initialize(WinApp* winApp, DirectXCommon* dxCommon);
	/// <summary>
	/// 確保したリソースを解放し、終了処理を行います。
	/// </summary>
	void Finalize();

	void Begin();
	void End();

	/// <summary>
	/// 現在の状態をもとに描画処理を行います。
	/// </summary>
	void Draw();
	void DrawPlatformWindows();
	bool ConsumeDroppedAsset(DroppedAssetPayload& outPayload);
	bool IsGameViewAssetTargetHovered() const { return gameViewAssetTargetHovered_; }
	std::vector<std::string> GetAvailableFontNames() const;
	ImFont* GetFont(const std::string& fontName) const;
	ImVec2 GetGameViewContentPosition() const { return gameViewContentPosition_; }
	ImVec2 GetGameViewContentSize() const { return gameViewContentSize_; }
#ifdef USE_IMGUI
	ImGuiWindow* GetGameViewWindow() const { return gameViewWindow_; }
#endif
	float GetGameViewAspectRatio() const;
	void SetGameViewAspectOverride(float aspect) { gameViewAspectOverride_ = aspect; }
	void SetWaveWorkspaceActive(bool active) { waveWorkspaceActive_ = active; }
	bool BeginWaveWorkspacePanel();
	void EndWaveWorkspacePanel();
	bool ApplyGameViewRenderArea();
	void RestoreFullRenderArea();
	/// <summary>
	/// 対象ファイルの変更監視、必要な再読み込み、Hot Reloadウィンドウの描画を行います。
	/// C++の再ビルド後に旧プロセスを終了する必要がある場合はtrueを返します。
	/// </summary>
	/// <param name="sceneJsonPath">現在のシーンが使用しているJSONファイルのパスです。</param>
	/// <param name="reloadScene">シーンJSONを実データへ反映するコールバックです。</param>
	bool UpdateHotReload(const std::string& sceneJsonPath, const std::function<bool()>& reloadScene);

private:
	ImGuiManager() = default;
	void SetupExternalEditorDockSpaces();
	void DrawUtilityWindows();
	void DrawGameViewWindow();
	void DrawEditorBackgroundMask(const ImVec2& gameViewPosition, const ImVec2& gameViewSize);
	bool CalculateGameViewRenderRect(float& left, float& top, float& width, float& height) const;
	void LoadGameFonts();
	/// <summary>全HLSLを検証し、成功した場合だけ各描画機能のPSOを再生成します。</summary>
	bool ReloadShaders();
	/// <summary>読み込み済みのファイル由来テクスチャをGPU上へ再転送します。</summary>
	bool ReloadTextures();
	/// <summary>Development構成のソリューションビルドを別スレッドで開始します。</summary>
	void StartCppBuild();
	/// <summary>非同期ビルドの完了を確認し、成功時は新しい実行ファイルを起動します。</summary>
	bool PollCppBuild();
	/// <summary>再ビルドした実行ファイルを、現在と同じ作業ディレクトリで起動します。</summary>
	bool LaunchRebuiltExecutable();
	/// <summary>拡張子で絞り込んだファイルの更新日時を比較し、変更の有無を返します。</summary>
	bool DetectFileChanges(const std::filesystem::path& root, const std::vector<std::string>& extensions, std::unordered_map<std::string, std::filesystem::file_time_type>& timestamps, bool recursive = true);

	ImGuiManager(const ImGuiManager&) = delete;
	ImGuiManager& operator=(const ImGuiManager&) = delete;

private:
	DirectXCommon* dxCommon_ = nullptr;
	HWND gameWindowHandle_ = nullptr;
	PerformanceMonitor performanceMonitor_;
	DroppedAssetPayload droppedAssetPayload_;
	bool hasDroppedAssetPayload_ = false;
	bool gameViewAssetTargetHovered_ = false;
	std::vector<std::string> fontNames_;
	std::unordered_map<std::string, ImFont*> fonts_;
	ImVec2 gameViewContentPosition_ = {};
	ImVec2 gameViewContentSize_ = {};
	float gameViewAspectOverride_ = 0.0f;
	bool waveWorkspaceActive_ = false;
	ImVec2 waveWorkspacePanelPosition_{};
	ImVec2 waveWorkspacePanelSize_{};
#ifdef USE_IMGUI
	ImGuiWindow* gameViewWindow_ = nullptr;
#endif
	bool isGameViewVisible_ = false;
	bool autoReloadShaders_ = true;
	bool autoReloadScene_ = true;
	bool autoReloadTextures_ = true;
	// C++は保存のたびにビルドと再起動が発生するため、初期状態では手動実行にする。
	bool autoReloadCpp_ = false;
	bool cppBuildRunning_ = false;
	bool restartRequested_ = false;
	std::future<int32_t> cppBuildFuture_;
	std::filesystem::path rebuiltExecutablePath_;
	std::string hotReloadStatus_ = "待機中";
	std::string hotReloadError_;
	// 初回走査では現在時刻を基準値として登録し、2回目以降の差分だけを変更とみなす。
	std::unordered_map<std::string, std::filesystem::file_time_type> shaderTimestamps_;
	std::unordered_map<std::string, std::filesystem::file_time_type> sceneTimestamps_;
	std::unordered_map<std::string, std::filesystem::file_time_type> textureTimestamps_;
	std::unordered_map<std::string, std::filesystem::file_time_type> cppTimestamps_;
	std::unordered_map<std::string, std::filesystem::file_time_type> enemyStatusTimestamps_;
	// 再帰的なファイル列挙を毎フレーム行わず、操作感を損なわない範囲でまとめて監視する。
	std::chrono::steady_clock::time_point nextHotReloadScanTime_{};
	std::future<uint32_t> hotReloadScanFuture_;
	bool hotReloadScanRunning_ = false;
};

} // namespace SVEngine
