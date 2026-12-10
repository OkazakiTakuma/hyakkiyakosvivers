#include "core/FlameWork.h"
#include "Logger.h"
#include "StringUtility.h"
#include <strsafe.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <minidumpapiset.h>
#include <Windows.h>
#include <wrl/client.h>
#include <excpt.h>
#include <memory>
#include <string>
#include <filesystem>
#include <particle/ParticleManager.h>
#include <SpriteCommon.h>
#include <TextureManager.h>
#include <camera/Camera.h>
#include <model/ModelManager.h>
#include <object/Object3dCommon.h>
#include <D3DResourceLeakChecker.h>
#include"LineCommon.h"
#include"LineDrawer.h"
#include "particle/TrailRenderer.h"
#include "instancing/InstancingModelCommon.h"
#include <DirectXCommon.h>
#include <ImGuiManager.h>
#include <FontManager.h>
#include <Input.h>
#include <SrvManager.h>
#include <sky/SkyBoxCommon.h>
#include <WinApp.h>
#include"PostEffect.h"
#include "GameTime.h"
namespace SVEngine {

using namespace Logger;
using namespace StringUtility;

// unique_ptrの前方宣言型が完全型になる翻訳単位で生成・破棄処理を定義する。
FlameWork::FlameWork() = default;
FlameWork::~FlameWork() = default;

static std::wstring GetExecutableDirectory() {
	wchar_t buffer[MAX_PATH]{};
	GetModuleFileNameW(nullptr, buffer, MAX_PATH);
	return std::filesystem::path(buffer).parent_path().wstring();
}
using namespace Microsoft::WRL;
static LONG WINAPI ExportDump(EXCEPTION_POINTERS* exception) {
	SYSTEMTIME time;
	GetLocalTime(&time);
	wchar_t filepath[MAX_PATH] = { 0 };
	StringCchPrintfW(filepath, MAX_PATH, L"Dump\\%04d-%02d-%02d_%02d%02d.dmp", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute);
	HANDLE dumpFileHandle = CreateFileW(filepath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
	DWORD processID = GetCurrentProcessId();
	DWORD threadID = GetCurrentThreadId();
	MINIDUMP_EXCEPTION_INFORMATION minidumpInformation = { 0 };
	minidumpInformation.ThreadId = threadID;
	minidumpInformation.ExceptionPointers = exception;
	minidumpInformation.ClientPointers = TRUE;
	MiniDumpWriteDump(GetCurrentProcess(), processID, dumpFileHandle, MiniDumpNormal, &minidumpInformation, nullptr, nullptr);

	return EXCEPTION_EXECUTE_HANDLER;
}


/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
void FlameWork::Initialize() {
#pragma region Setup
	SetUnhandledExceptionFilter(ExportDump);

	HRESULT hr = CoInitializeEx(0, COINIT_MULTITHREADED);
	winApp_ = std::make_unique<WinApp>();
	winApp_->Initialize();
	// シーンやTextComponentを生成する前に、DirectWriteから参照できるよう
	// 配布物に含めたフォントをプロセス専用で登録する。
	std::filesystem::path fontDirectory = std::filesystem::path(GetExecutableDirectory()) / L"Resources" / L"2d" / L"Font" / L"ShipporiMinchoB1";
	// 開発環境では作業ディレクトリがproject直下になるため、
	// 出力先にFontsが無い場合はそちらも確認する。
	if (!std::filesystem::exists(fontDirectory)) {
		fontDirectory = std::filesystem::current_path() / L"Resources" / L"2d" / L"Font" / L"ShipporiMinchoB1";
	}
	FontManager::GetInstance()->LoadFromDirectory(fontDirectory.wstring());


#if defined(_DEBUG)
	Microsoft::WRL::ComPtr<ID3D12Debug1> debugController1 = nullptr;
	if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController1)))) {
		debugController1->EnableDebugLayer();
#ifdef ENABLE_D3D12_GPU_VALIDATION
		debugController1->SetEnableGPUBasedValidation(TRUE);
#else
		debugController1->SetEnableGPUBasedValidation(FALSE);
#endif
	}

#endif

	OutputDebugStringA("Hello, World!\n");
	resourceLeakChecker_ = std::make_unique<D3DResourceLeakChecker>();

	Input::GetInstance()->Initialize(winApp_.get());
	dxCommon_ = std::make_unique<DirectXCommon>();
	dxCommon_->Initialize(winApp_.get());
	SrvManager::GetInstance()->Initialize(dxCommon_.get());
	ImGuiManager::GetInstance()->Initialize(winApp_.get(), dxCommon_.get());
	TextureManager::GetInstance()->Initialize(dxCommon_.get());
	PostEffect::GetInstance()->Initialize(dxCommon_.get());
	SpriteCommon::GetInstance()->Initialize(dxCommon_.get());
	SkyBoxCommon::GetInstance()->Initialize(dxCommon_.get());
	LineCommon::GetInstance()->Initialize(dxCommon_.get());
	LineDrawer::GetInstance()->Initialize();
	TrailRenderer::GetInstance()->Initialize(dxCommon_.get());
	Object3dCommon::GetInstance()->Initialize(dxCommon_.get());
	ModelManager::GetInstance()->Initialize(dxCommon_.get());
	ParticleManager::GetInstance()->Initialize(dxCommon_.get());
	InstancingModelCommon::GetInstance()->Initialize(dxCommon_.get());
	GameTime::Initialize();

}

/// <summary>
/// 毎フレームの状態更新を行います。
/// </summary>
void FlameWork::Update() {
	GameTime::Update();
	if (winApp_->ProcessMessage()) {
		RequestEnd();
		return;
	}
	if (dxCommon_) {
		Object3dCommon::GetInstance()->EnsureInitialized(dxCommon_.get());
		ModelManager::GetInstance()->EnsureInitialized(dxCommon_.get());
		dxCommon_->ResizeIfNeeded();
		dxCommon_->BeginFrame();
	}
}

void FlameWork::Draw() {}

/// <summary>
/// Fullscreen の状態を切り替えます。
/// </summary>
void FlameWork::ToggleFullscreen() {
	if (winApp_) {
		winApp_->ToggleFullscreen();
	}
	if (dxCommon_) {
		dxCommon_->ResizeIfNeeded();
	}
}

float FlameWork::GetRenderAspectRatio() const {
	const int32_t width = GetRenderWidth();
	const int32_t height = GetRenderHeight();
	if (height <= 0) {
		return 1.0f;
	}
	return static_cast<float>(width) / static_cast<float>(height);
}

int32_t FlameWork::GetRenderWidth() const {
	if (dxCommon_) {
		return dxCommon_->GetRenderWidth();
	}
	return WinApp::kClientWidth;
}

int32_t FlameWork::GetRenderHeight() const {
	if (dxCommon_) {
		return dxCommon_->GetRenderHeight();
	}
	return WinApp::kClientHeight;
}

/// <summary>
/// 確保したリソースを解放し、終了処理を行います。
/// </summary>
void FlameWork::Finalize() {
	ParticleManager::GetInstance()->Finalize();
	ModelManager::GetInstance()->Finalize();
	InstancingModelCommon::GetInstance()->Finalize();
	Object3dCommon::GetInstance()->Finalize();
	TrailRenderer::GetInstance()->Finalize();
	LineDrawer::GetInstance()->Finalize();
	LineCommon::GetInstance()->Finalize();
	SkyBoxCommon::GetInstance()->Finalize();
	SpriteCommon::GetInstance()->Finalize();
	PostEffect::GetInstance()->Finalize();
	TextureManager::GetInstance()->Finalize();
	// TextComponentが使い終わった後、登録したフォントを解放する。
	FontManager::GetInstance()->Finalize();

	ImGuiManager::GetInstance()->Finalize();
	SrvManager::GetInstance()->Finalize();

	if (dxCommon_) {
		dxCommon_->Release();
		dxCommon_.reset();
	}
	if (winApp_) {
		winApp_->Finalize();
		winApp_.reset();
	}
	resourceLeakChecker_.reset();
}

void FlameWork::Run() {
	Initialize();
	while (true) {
		Update();
		if (IsEndRequest()) {
			break;
		}
		Draw();
	}
	Finalize();
}

} // namespace SVEngine

