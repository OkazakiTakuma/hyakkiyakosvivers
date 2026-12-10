#include "DirectXCommon.h"
#include"SrvManager.h"
#include <thread>

namespace SVEngine {

using namespace logger;
using namespace stringUtility;



/// <summary>
/// DescriptorHeap を作成し、利用できる状態にします。
/// </summary>
Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> DirectXCommon::CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE type, UINT numDescriptors, bool shaderVisible) {
	assert(device_ != nullptr);
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> descriptorHeap = nullptr;
	D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
	heapDesc.Type = type;
	heapDesc.NumDescriptors = numDescriptors;
	heapDesc.Flags = shaderVisible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
	[[maybe_unused]] HRESULT hr = device_->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&descriptorHeap));
	assert(SUCCEEDED(hr));
	return descriptorHeap;
}

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
/// <param name="winApp">ウィンドウ管理オブジェクトを指定します。</param>
void DirectXCommon::Initialize(WinApp* winApp) {
	assert(winApp);
	this->winApp_ = winApp;
	winApp->UpdateClientSize();
	renderWidth_ = winApp->GetClientWidth();
	renderHeight_ = winApp->GetClientHeight();
	CreateDevice();
	CreateCommand();
	CreateSwapChain();
	CreateDepthBuffer();
	CreateDescriptorHeap();
	CreateRenderTargetView();
	CreateDepthStencilView();
	CreateFence();
	CreateViewportRect();
	CreateScissorRect();
	CreateDXCompiler();
	nextFrameTime_ = std::chrono::steady_clock::now();
}



/// <summary>
/// 描画に使用するバックバッファの完了を待ち、そのフレーム用のコマンド記録を開始します。
/// </summary>
void DirectXCommon::BeginFrame() {
	if (frameStarted_) {
		return;
	}

	// 動的アップロードバッファーは全バックバッファーで共有しているため、GPUが参照する可能性のある
	// データをCPU側の更新で上書きしないよう、前フレームの完了を待ちます。
	WaitForFenceValue(lastSubmittedFenceValue_);
	ResizeIfNeeded();
	currentFrameIndex_ = swapChain_->GetCurrentBackBufferIndex();
	WaitForFrame(currentFrameIndex_);

	FrameResource& frameResource = frameResources_[currentFrameIndex_];
	HRESULT hr = frameResource.commandAllocator->Reset();
	assert(SUCCEEDED(hr));
	hr = commandList_->Reset(frameResource.commandAllocator.Get(), nullptr);
	assert(SUCCEEDED(hr));
	frameStarted_ = true;
}

void DirectXCommon::PreDraw() {
	BeginFrame();
	dsvHandle_ = dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();

	const UINT backBufferIndex = currentFrameIndex_;

	D3D12_RESOURCE_BARRIER barrier{};

	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
	barrier.Transition.pResource = swapChainResources_[backBufferIndex].Get();
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
	commandList_->ResourceBarrier(1, &barrier);
	const float clearColor[4] = {0.1f, 0.25f, 0.5f, 1.0f};
	commandList_->OMSetRenderTargets(1, &rtvHandles_[backBufferIndex], false, &dsvHandle_);
	commandList_->ClearRenderTargetView(rtvHandles_[backBufferIndex], clearColor, 0, nullptr);
	commandList_->RSSetViewports(1, &viewport_);
	commandList_->RSSetScissorRects(1, &scissorRect_);


}

void DirectXCommon::CaptureFrameBeforeOverlay() {
	// 録画していない通常フレームは従来の PostDraw だけで完結させる。
	if (!frameStarted_ || !screenCapture_.IsRecording()) {
		return;
	}

	// ゲーム画面と ImGui までを PRESENT 状態にして録画へ渡す。
	// この時点では、画面確認用の「REC」表示はまだ描画されていない。
	const UINT backBufferIndex = currentFrameIndex_;
	D3D12_RESOURCE_BARRIER toPresent{};
	toPresent.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	toPresent.Transition.pResource = swapChainResources_[backBufferIndex].Get();
	toPresent.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
	toPresent.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
	commandList_->ResourceBarrier(1, &toPresent);

	HRESULT hr = commandList_->Close();
	assert(SUCCEEDED(hr));
	ID3D12CommandList* commandLists[] = {commandList_.Get()};
	commandQueue_->ExecuteCommandLists(_countof(commandLists), commandLists);
	screenCapture_.ProcessFrame(
		commandQueue_.Get(),
		swapChainResources_[backBufferIndex].Get(),
		static_cast<uint32_t>(renderWidth_),
		static_cast<uint32_t>(renderHeight_));
	captureProcessedThisFrame_ = true;

	// CaptureTexture は直前までのキュー完了を待つため、同じアロケーターを安全に再利用できる。
	// バックバッファを再び描画可能にし、この後の画面専用オーバーレイだけを追加する。
	FrameResource& frameResource = frameResources_[backBufferIndex];
	hr = frameResource.commandAllocator->Reset();
	assert(SUCCEEDED(hr));
	hr = commandList_->Reset(frameResource.commandAllocator.Get(), nullptr);
	assert(SUCCEEDED(hr));

	D3D12_RESOURCE_BARRIER toRenderTarget{};
	toRenderTarget.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	toRenderTarget.Transition.pResource = swapChainResources_[backBufferIndex].Get();
	toRenderTarget.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
	toRenderTarget.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
	commandList_->ResourceBarrier(1, &toRenderTarget);
	commandList_->OMSetRenderTargets(1, &rtvHandles_[backBufferIndex], false, &dsvHandle_);
	commandList_->RSSetViewports(1, &viewport_);
	commandList_->RSSetScissorRects(1, &scissorRect_);
}

void DirectXCommon::PostDraw() {
	assert(frameStarted_);
	HRESULT hr;
	const UINT backBufferIndex = currentFrameIndex_;
	D3D12_RESOURCE_BARRIER barrier{};

	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
	barrier.Transition.pResource = swapChainResources_[backBufferIndex].Get();
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
	commandList_->ResourceBarrier(1, &barrier);

	hr = commandList_->Close();
	assert(SUCCEEDED(hr));
	ID3D12CommandList* commandLists[] = {commandList_.Get()};
	commandQueue_->ExecuteCommandLists(_countof(commandLists), commandLists);
	// 録画はオーバーレイ前に処理済み。通常時のスクリーンショットだけここで完成画面を取得する。
	if (!captureProcessedThisFrame_) {
		screenCapture_.ProcessFrame(
			commandQueue_.Get(),
			swapChainResources_[backBufferIndex].Get(),
			static_cast<uint32_t>(renderWidth_),
			static_cast<uint32_t>(renderHeight_));
	}
	// 60fps上限は直後の高精度タイマーへ一本化する。Present側でもVSync待ちすると、
	// リフレッシュ周期とsleep_untilの位相差で定期的に1フレーム余分に待つことがある。
	hr = swapChain_->Present(0, 0);
	assert(SUCCEEDED(hr));

	const uint64_t submittedFenceValue = ++fenceValue_;
	hr = commandQueue_->Signal(fence_.Get(), submittedFenceValue);
	assert(SUCCEEDED(hr));
	frameResources_[backBufferIndex].fenceValue = submittedFenceValue;
	lastSubmittedFenceValue_ = submittedFenceValue;
	frameStarted_ = false;
	captureProcessedThisFrame_ = false;
	LimitFrameRate();
}

void DirectXCommon::WaitForGPU() {
	if (!commandQueue_ || !fence_) {
		return;
	}

	const uint64_t waitValue = ++fenceValue_;
	HRESULT hr = commandQueue_->Signal(fence_.Get(), waitValue);
	assert(SUCCEEDED(hr));
	if (fence_->GetCompletedValue() < waitValue) {
		hr = fence_->SetEventOnCompletion(waitValue, fenceEvent_);
		assert(SUCCEEDED(hr));
		WaitForSingleObject(fenceEvent_, INFINITE);
	}
}

void DirectXCommon::WaitForFrame(uint32_t frameIndex) {
	assert(frameIndex < frameResources_.size());
	WaitForFenceValue(frameResources_[frameIndex].fenceValue);
}

void DirectXCommon::WaitForFenceValue(uint64_t waitValue) {
	if (waitValue == 0 || fence_->GetCompletedValue() >= waitValue) {
		return;
	}

	[[maybe_unused]] HRESULT hr = fence_->SetEventOnCompletion(waitValue, fenceEvent_);
	assert(SUCCEEDED(hr));
	WaitForSingleObject(fenceEvent_, INFINITE);
}

void DirectXCommon::LimitFrameRate() {
	using Clock = std::chrono::steady_clock;
	constexpr auto kFrameDuration = std::chrono::nanoseconds(1'000'000'000 / 60);

	nextFrameTime_ += kFrameDuration;
	const Clock::time_point now = Clock::now();
	if (now < nextFrameTime_) {
		std::this_thread::sleep_until(nextFrameTime_);
	} else if (now - nextFrameTime_ >= kFrameDuration) {
		// 遅延した複数フレームを一度に取り戻そうとしないようにします。
		nextFrameTime_ = now;
	}
}

void DirectXCommon::ResizeIfNeeded() {
	if (!winApp_ || !swapChain_ || frameStarted_) {
		return;
	}

	winApp_->UpdateClientSize();
	const int32_t width = winApp_->GetClientWidth();
	const int32_t height = winApp_->GetClientHeight();
	if (width == renderWidth_ && height == renderHeight_) {
		return;
	}

	ResizeBackBuffers(width, height);
}

void DirectXCommon::ResizeBackBuffers(int32_t width, int32_t height) {
	if (width <= 0 || height <= 0) {
		return;
	}

	WaitForGPU();

	for (Microsoft::WRL::ComPtr<ID3D12Resource>& swapChainResource : swapChainResources_) {
		swapChainResource.Reset();
	}
	depthStencilResource_.Reset();

	[[maybe_unused]] HRESULT hr = swapChain_->ResizeBuffers(
	    static_cast<UINT>(_countof(swapChainResources_)),
	    static_cast<UINT>(width),
	    static_cast<UINT>(height),
	    swapChainDesc_.Format,
	    swapChainDesc_.Flags
	);
	assert(SUCCEEDED(hr));

	renderWidth_ = width;
	renderHeight_ = height;
	swapChainDesc_.Width = static_cast<UINT>(width);
	swapChainDesc_.Height = static_cast<UINT>(height);

	CreateRenderTargetView();
	CreateDepthBuffer();
	CreateDepthStencilView();
	CreateViewportRect();
	CreateScissorRect();
}

/// <summary>
/// 指定された HLSL シェーダーをコンパイルします。
/// </summary>
Microsoft::WRL::ComPtr<IDxcBlob> DirectXCommon::CompileShader(const std::wstring& filepath, const wchar_t* profile) {
	std::string errorMessage;
	auto shaderBlob = TryCompileShader(filepath, profile, errorMessage);
	if (!shaderBlob) {
		// 起動時の必須シェーダー失敗は従来どおり致命的な構成エラーとして扱う。
		Log(errorMessage);
		assert(false);
	}
	return shaderBlob;
}

/// <summary>
/// 編集途中のHLSLエラーでアプリを停止させず、診断文字列と失敗結果を呼び出し元へ返します。
/// </summary>
Microsoft::WRL::ComPtr<IDxcBlob> DirectXCommon::TryCompileShader(const std::wstring& filepath, const wchar_t* profile, std::string& errorMessage) {
	errorMessage.clear();
	Log(ConvertString(std::format(L"Bigin CompileShader, path:{},profile:{}\n", filepath, profile)));
	Microsoft::WRL::ComPtr<IDxcBlobEncoding> shaderSource = nullptr;
	HRESULT hr = dxcUtils_->LoadFile(filepath.c_str(), nullptr, &shaderSource);
	if (FAILED(hr) || !shaderSource) {
		errorMessage = "Could not load shader: " + ConvertString(filepath) + "\n";
		return nullptr;
	}
	DxcBuffer shaderSourceBuffer;
	shaderSourceBuffer.Ptr = shaderSource->GetBufferPointer();
	shaderSourceBuffer.Size = shaderSource->GetBufferSize();
	shaderSourceBuffer.Encoding = DXC_CP_UTF8;

	LPCWSTR arguments[] = {
	    filepath.c_str(),
	    L"-E",
	    L"main",
	    L"-T",
	    profile,
	    L"-Zi",
#ifdef DEBUG
	    L"-Qembed_debug",
	    L"-Od",
#endif // DEBUG
	    L"-Zpr"};
	Microsoft::WRL::ComPtr<IDxcResult> shaderResult = nullptr;

	hr = dxcCompiler_->Compile(
	    &shaderSourceBuffer,
	    arguments,
	    _countof(arguments),
	    includeHandler_.Get(),
	    IID_PPV_ARGS(&shaderResult)
	);
	if (FAILED(hr) || !shaderResult) {
		errorMessage = "DXC failed to compile: " + ConvertString(filepath) + "\n";
		return nullptr;
	}
	Microsoft::WRL::ComPtr<IDxcBlobUtf8> shaderError = nullptr;
	Microsoft::WRL::ComPtr<IDxcBlobWide> dummyName = nullptr;
	shaderResult->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&shaderError), &dummyName);
	if (shaderError != nullptr && shaderError->GetStringLength() != 0) {
		// 警告もUIへ提示できるよう保存するが、最終的な成功判定はDXCのStatusで行う。
		errorMessage.assign(shaderError->GetStringPointer(), shaderError->GetStringLength());
		Log(errorMessage);
	}
	HRESULT compileStatus = E_FAIL;
	shaderResult->GetStatus(&compileStatus);
	if (FAILED(compileStatus)) {
		return nullptr;
	}
	Microsoft::WRL::ComPtr<IDxcBlob> shaderBlob = nullptr;
	hr = shaderResult->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&shaderBlob), nullptr);
	if (FAILED(hr) || !shaderBlob) {
		errorMessage = "DXC did not return shader bytecode: " + ConvertString(filepath) + "\n";
		return nullptr;
	}
	Log(ConvertString(std::format(L"Complete CompileShader, path:{},profile:{}\n", filepath, profile)));
	return shaderBlob;
}

/// <summary>
/// BufferResource を作成し、利用できる状態にします。
/// </summary>
Microsoft::WRL::ComPtr<ID3D12Resource> DirectXCommon::CreateBufferResource(size_t sizeInBytes) {
	HRESULT hr;
	Microsoft::WRL::ComPtr<ID3D12Resource> resource;

	D3D12_HEAP_PROPERTIES uploadHeapProperties{};
	uploadHeapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;

	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	resourceDesc.Width = sizeInBytes;
	resourceDesc.Height = 1;
	resourceDesc.DepthOrArraySize = 1;
	resourceDesc.MipLevels = 1;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	hr = device_->CreateCommittedResource(&uploadHeapProperties, D3D12_HEAP_FLAG_NONE, &resourceDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&resource));
	assert(SUCCEEDED(hr));

	return resource;
}
/// <summary>
/// TextureResource を作成し、利用できる状態にします。
/// </summary>
Microsoft::WRL::ComPtr<ID3D12Resource> DirectXCommon::CreateTextureResource(const DirectX::TexMetadata& metaData) {
	assert(device_ != nullptr);

	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Width = UINT(metaData.width);
	resourceDesc.Height = UINT(metaData.height);
	resourceDesc.MipLevels = UINT16(metaData.mipLevels);
	resourceDesc.DepthOrArraySize = UINT16(metaData.arraySize);
	resourceDesc.Format = metaData.format;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION(metaData.dimension);

	D3D12_HEAP_PROPERTIES heapProperties{};
	heapProperties.Type = D3D12_HEAP_TYPE_CUSTOM;
	heapProperties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_BACK;
	heapProperties.MemoryPoolPreference = D3D12_MEMORY_POOL_L0;

	Microsoft::WRL::ComPtr<ID3D12Resource> resource = nullptr;
	[[maybe_unused]] HRESULT hr = device_->CreateCommittedResource(
	    &heapProperties,
	    D3D12_HEAP_FLAG_NONE,
	    &resourceDesc,
	    D3D12_RESOURCE_STATE_COPY_DEST,
	    nullptr,
	    IID_PPV_ARGS(&resource)
	);

	assert(SUCCEEDED(hr));
	return resource;
}

void DirectXCommon::UploadTextureData(Microsoft::WRL::ComPtr<ID3D12Resource> texture, const DirectX::ScratchImage& mipImages) {
	const DirectX::TexMetadata& metadata = mipImages.GetMetadata();

	for (size_t mipLevel = 0; mipLevel < metadata.mipLevels; ++mipLevel) {
		for (size_t arrayIndex = 0; arrayIndex < metadata.arraySize; ++arrayIndex) {

			const DirectX::Image* img = mipImages.GetImage(mipLevel, arrayIndex, 0);
			assert(img != nullptr);

			UINT subresourceIndex = static_cast<UINT>(mipLevel + (arrayIndex * metadata.mipLevels));

			[[maybe_unused]] HRESULT hr = texture->WriteToSubresource(
			    subresourceIndex,
			    nullptr,
			    img->pixels,
			    static_cast<UINT>(img->rowPitch),
			    static_cast<UINT>(img->slicePitch)
			);
			assert(SUCCEEDED(hr));
		}
	}
}
/// <summary>
/// Device を作成し、利用できる状態にします。
/// </summary>
void DirectXCommon::CreateDevice() {
	HRESULT hr;
	hr = CreateDXGIFactory1(IID_PPV_ARGS(&dxgiFactory_));
	assert(SUCCEEDED(hr));
	Microsoft::WRL::ComPtr<IDXGIAdapter4> useAdapter = nullptr;

	for (UINT i = 0; dxgiFactory_->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&useAdapter)) != DXGI_ERROR_NOT_FOUND; ++i) {
		DXGI_ADAPTER_DESC3 adapterDesc{};
		hr = useAdapter->GetDesc3(&adapterDesc);
		assert(SUCCEEDED(hr));
		if ((adapterDesc.Flags & DXGI_ADAPTER_FLAG3_SOFTWARE) == 0) {

			std::wstring wdesc(adapterDesc.Description);
			std::string desc = ConvertString(wdesc);
			Log("Use Adapter: " + desc + "\n");
			break;
		}
		useAdapter = nullptr;
	}
	assert(useAdapter != nullptr);

	D3D_FEATURE_LEVEL featureLevel[]{
	    D3D_FEATURE_LEVEL_12_2,
	    D3D_FEATURE_LEVEL_12_1,
	    D3D_FEATURE_LEVEL_12_0,
	};
	const char* featureLevelStrings[] = {
	    "12_2",
	    "12_1",
	    "12_0",
	};
	for (size_t i = 0; i < _countof(featureLevel); i++) {
		hr = D3D12CreateDevice(useAdapter.Get(), featureLevel[i], IID_PPV_ARGS(&device_));
		if (SUCCEEDED(hr)) {
			Log(std::string("D3D12 Device created with feature level: ") + featureLevelStrings[i]);
			break;
		}
	}
	assert(device_ != nullptr);
	Log("Comlete create D3D12 Device\n");

#ifdef Debug

	Microsoft::WRL::ComPtr<ID3D12InfoQueue> infoQueue = nullptr;
	if (SUCCEEDED(device_->QueryInterface(IID_PPV_ARGS(&infoQueue)))) {
		infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, true);
		infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, true);
		D3D12_MESSAGE_ID denyIds[] = {D3D12_MESSAGE_ID_RESOURCE_BARRIER_MISMATCHING_COMMAND_LIST_TYPE};
		D3D12_MESSAGE_SEVERITY severities[] = {D3D12_MESSAGE_SEVERITY_INFO};
		D3D12_INFO_QUEUE_FILTER filter{};
		filter.DenyList.NumIDs = _countof(denyIds);
		filter.DenyList.pIDList = denyIds;
		filter.DenyList.NumSeverities = _countof(severities);
		filter.DenyList.pSeverityList = severities;
		infoQueue->PushStorageFilter(&filter);
	}
#endif // Debug
}

/// <summary>
/// Command を作成し、利用できる状態にします。
/// </summary>
void DirectXCommon::CreateCommand() {
	HRESULT hr;
	for (FrameResource& frameResource : frameResources_) {
		hr = device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frameResource.commandAllocator));
		assert(SUCCEEDED(hr));
	}

	D3D12_COMMAND_QUEUE_DESC commandQueueDesc = {};
	hr = device_->CreateCommandQueue(&commandQueueDesc, IID_PPV_ARGS(&commandQueue_));
	assert(SUCCEEDED(hr));

	hr = device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, frameResources_[0].commandAllocator.Get(), nullptr, IID_PPV_ARGS(&commandList_));
	assert(SUCCEEDED(hr));
	hr = commandList_->Close();
	assert(SUCCEEDED(hr));
}

/// <summary>
/// SwapChain を作成し、利用できる状態にします。
/// </summary>
void DirectXCommon::CreateSwapChain() {
	HRESULT hr;
	swapChainDesc_.Width = renderWidth_;
	swapChainDesc_.Height = renderHeight_;
	swapChainDesc_.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	swapChainDesc_.SampleDesc.Count = 1;
	swapChainDesc_.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	swapChainDesc_.BufferCount = kFrameCount;
	swapChainDesc_.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain1 = nullptr;
	hr = dxgiFactory_->CreateSwapChainForHwnd(
	    commandQueue_.Get(),
	    winApp_->GetHwnd(),
	    &swapChainDesc_,
	    nullptr,
	    nullptr,
	    swapChain1.GetAddressOf()
	);
	assert(SUCCEEDED(hr));

	hr = swapChain1.As(&swapChain_);
}

/// <summary>
/// DepthBuffer を作成し、利用できる状態にします。
/// </summary>
void DirectXCommon::CreateDepthBuffer() {
	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Width = renderWidth_;
	resourceDesc.Height = renderHeight_;
	resourceDesc.MipLevels = 1;
	resourceDesc.DepthOrArraySize = 1;
	resourceDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

	D3D12_HEAP_PROPERTIES heapProperties{};
	heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_CLEAR_VALUE depthClearValue{};
	depthClearValue.DepthStencil.Depth = 1.0f;
	depthClearValue.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;

	[[maybe_unused]] HRESULT hr = device_->CreateCommittedResource(
	    &heapProperties,
	    D3D12_HEAP_FLAG_NONE,
	    &resourceDesc,
	    D3D12_RESOURCE_STATE_DEPTH_WRITE,
	    &depthClearValue,
	    IID_PPV_ARGS(&depthStencilResource_));
	assert(SUCCEEDED(hr));
}

/// <summary>
/// DescriptorHeap を作成し、利用できる状態にします。
/// </summary>
void DirectXCommon::CreateDescriptorHeap() {
	rtvDescriptorSize_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	dsvDescriptorSize_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

	rtvDescriptorHeap_ = CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, kFrameCount, false);
	dsvDescriptorHeap_ = CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1, false);
}

/// <summary>
/// RenderTargetView を作成し、利用できる状態にします。
/// </summary>
void DirectXCommon::CreateRenderTargetView() {
	HRESULT hr;
	swapChainResources_[0].Reset();
	swapChainResources_[1].Reset();
	hr = swapChain_->GetBuffer(0, IID_PPV_ARGS(&swapChainResources_[0]));
	assert(SUCCEEDED(hr));
	hr = swapChain_->GetBuffer(1, IID_PPV_ARGS(&swapChainResources_[1]));
	assert(SUCCEEDED(hr));

	rtvDesc_.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	rtvDesc_.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
	D3D12_CPU_DESCRIPTOR_HANDLE rtvStartHandle = rtvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();

	rtvHandles_[0] = rtvStartHandle;
	device_->CreateRenderTargetView(swapChainResources_->GetAddressOf()[0], &rtvDesc_, rtvHandles_[0]);
	rtvHandles_[1] = {rtvStartHandle.ptr + device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV)};
	device_->CreateRenderTargetView(swapChainResources_->GetAddressOf()[1], &rtvDesc_, rtvHandles_[1]);
}

/// <param name="index">対象要素のインデックスを指定します。</param>
D3D12_CPU_DESCRIPTOR_HANDLE DirectXCommon::GetCPUDescriptorHandle(const Microsoft::WRL::ComPtr<ID3D12DescriptorHeap>& descriptorHeap, uint32_t descriptorSize, uint32_t index) {
	D3D12_CPU_DESCRIPTOR_HANDLE handleCPU = descriptorHeap->GetCPUDescriptorHandleForHeapStart();
	handleCPU.ptr += (descriptorSize * index);
	return handleCPU;
}

/// <param name="index">対象要素のインデックスを指定します。</param>
D3D12_GPU_DESCRIPTOR_HANDLE DirectXCommon::GetGPUDescriptorHandle(const Microsoft::WRL::ComPtr<ID3D12DescriptorHeap>& descriptorHeap, uint32_t descriptorSize, uint32_t index) {
	D3D12_GPU_DESCRIPTOR_HANDLE handleGPU = descriptorHeap->GetGPUDescriptorHandleForHeapStart();
	handleGPU.ptr += (descriptorSize * index);
	return handleGPU;
}

void DirectXCommon::Release() {
	screenCapture_.Finalize();
	if (commandQueue_ && fence_) {
		fenceValue_++;
		commandQueue_->Signal(fence_.Get(), fenceValue_);
		if (fence_->GetCompletedValue() < fenceValue_ && fenceEvent_) {
			fence_->SetEventOnCompletion(fenceValue_, fenceEvent_);
			WaitForSingleObject(fenceEvent_, INFINITE);
		}
	}

	if (fenceEvent_) {
		CloseHandle(fenceEvent_);
		fenceEvent_ = nullptr;
	}

	includeHandler_.Reset();
	dxcCompiler_.Reset();
	dxcUtils_.Reset();
	fence_.Reset();
	commandList_.Reset();
	for (FrameResource& frameResource : frameResources_) {
		frameResource.commandAllocator.Reset();
		frameResource.fenceValue = 0;
	}
	commandQueue_.Reset();

	for (Microsoft::WRL::ComPtr<ID3D12Resource>& swapChainResource : swapChainResources_) {
		swapChainResource.Reset();
	}
	swapChain_.Reset();

	depthStencilResource_.Reset();
	wvpResource_.Reset();
	modelWvpResource_.Reset();
	rtvDescriptorHeap_.Reset();
	dsvDescriptorHeap_.Reset();
	device_.Reset();
	dxgiFactory_.Reset();
	winApp_ = nullptr;
}

/// <summary>
/// RenderTextureResource を作成し、利用できる状態にします。
/// </summary>
/// <param name="width">幅を指定します。</param>
/// <param name="height">高さを指定します。</param>
/// <param name="color">色を指定します。</param>
Microsoft::WRL::ComPtr<ID3D12Resource> DirectXCommon::CreateRenderTextureResource(Microsoft::WRL::ComPtr<ID3D12Device> device, int32_t width, int32_t height, DXGI_FORMAT format, const Vector4& color) {
	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Width = width;
	resourceDesc.Height = height;
	resourceDesc.MipLevels = 1;
	resourceDesc.DepthOrArraySize = 1;
	resourceDesc.Format = format;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

	D3D12_HEAP_PROPERTIES heapProperties{};
	heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_CLEAR_VALUE clearValue{};
	clearValue.Format = format;
	clearValue.Color[0] = color.x;
	clearValue.Color[1] = color.y;
	clearValue.Color[2] = color.z;
	clearValue.Color[3] = color.w;

	Microsoft::WRL::ComPtr<ID3D12Resource> renderTexture;
	[[maybe_unused]] HRESULT hr = device->CreateCommittedResource(
	    &heapProperties,
	    D3D12_HEAP_FLAG_NONE,
	    &resourceDesc,
	    D3D12_RESOURCE_STATE_RENDER_TARGET,
	    &clearValue,
	    IID_PPV_ARGS(&renderTexture));
	assert(SUCCEEDED(hr));

	return renderTexture;
}

/// <summary>
/// DepthStencilView を作成し、利用できる状態にします。
/// </summary>
void DirectXCommon::CreateDepthStencilView() {
	D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
	dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	device_->CreateDepthStencilView(depthStencilResource_.Get(), &dsvDesc, dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart());
}

/// <summary>
/// Fence を作成し、利用できる状態にします。
/// </summary>
void DirectXCommon::CreateFence() {
	HRESULT hr;
	hr = device_->CreateFence(fenceValue_, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_));
	assert(SUCCEEDED(hr));

	fenceEvent_ = CreateEvent(nullptr, false, false, nullptr);
	assert(fenceEvent_ != nullptr);
}

/// <summary>
/// ViewportRect を作成し、利用できる状態にします。
/// </summary>
void DirectXCommon::CreateViewportRect() {

	viewport_.Width = static_cast<float>(renderWidth_);
	viewport_.Height = static_cast<float>(renderHeight_);
	viewport_.MinDepth = 0.0f;
	viewport_.MaxDepth = 1.0f;
	viewport_.TopLeftX = 0.0f;
	viewport_.TopLeftY = 0.0f;
}

/// <summary>
/// ScissorRect を作成し、利用できる状態にします。
/// </summary>
void DirectXCommon::CreateScissorRect() {
	scissorRect_.left = 0;
	scissorRect_.top = 0;
	scissorRect_.right = renderWidth_;
	scissorRect_.bottom = renderHeight_;
}

/// <summary>
/// DXCompiler を作成し、利用できる状態にします。
/// </summary>
void DirectXCommon::CreateDXCompiler() {
	HRESULT hr;
	hr = DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&dxcUtils_));
	assert(SUCCEEDED(hr));
	hr = DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&dxcCompiler_));
	assert(SUCCEEDED(hr));

	hr = dxcUtils_->CreateDefaultIncludeHandler(&includeHandler_);
	assert(SUCCEEDED(hr));
}

} // namespace SVEngine
