#pragma once
#include <Windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <string>
#include <vector>
#include <wrl.h>
#include <xaudio2.h>

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

namespace SVEngine {

struct SoundData {
	WAVEFORMATEXTENSIBLE format{};
	std::vector<BYTE> buffer;
};

class Audio {
public:
	Audio();
	/// <summary>
	/// 破棄時に必要な解放処理を行います。
	/// </summary>
	~Audio();

	Audio(const Audio&) = delete;
	Audio& operator=(const Audio&) = delete;

	/// <summary>
	/// 必要なリソースを準備し、オブジェクトを初期化します。
	/// </summary>
	bool Initialize();
	/// <summary>
	/// 確保したリソースを解放し、終了処理を行います。
	/// </summary>
	void Finalize();
	/// <summary>
	/// 音声ファイルをPCMにデコードします。
	/// </summary>
	bool LoadWave(const std::string& filename, SoundData& outData);
	bool LoadWave(const std::wstring& filename, SoundData& outData);
	/// <summary>
	/// 再生を開始します。呼び出し側がVoiceと再生中のSoundDataを所有します。
	/// </summary>
	IXAudio2SourceVoice* Play(const SoundData& soundData, bool loop, float volume, float pitch);

private:
	Microsoft::WRL::ComPtr<IXAudio2> xAudio2_ = nullptr;
	IXAudio2MasteringVoice* masterVoice_ = nullptr;
	bool isInitialized_ = false;
};

} // namespace SVEngine
