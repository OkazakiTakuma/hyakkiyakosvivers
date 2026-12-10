#include "Audio.h"
#include "StringUtility.h"

#include <cstring>

namespace SVEngine {

Audio::Audio() = default;

Audio::~Audio() { Finalize(); }

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
bool Audio::Initialize() {
	if (isInitialized_) {
		return true;
	}

	HRESULT hr = MFStartup(MF_VERSION);
	if (FAILED(hr)) {
		return false;
	}

	hr = XAudio2Create(&xAudio2_, 0, XAUDIO2_DEFAULT_PROCESSOR);
	if (FAILED(hr)) {
		MFShutdown();
		return false;
	}

	hr = xAudio2_->CreateMasteringVoice(&masterVoice_);
	if (FAILED(hr)) {
		xAudio2_.Reset();
		MFShutdown();
		return false;
	}

	isInitialized_ = true;
	return true;
}

/// <summary>
/// 確保したリソースを解放し、終了処理を行います。
/// </summary>
void Audio::Finalize() {
	if (masterVoice_ != nullptr) {
		masterVoice_->DestroyVoice();
		masterVoice_ = nullptr;
	}

	xAudio2_.Reset();

	if (isInitialized_) {
		MFShutdown();
		isInitialized_ = false;
	}
}

/// <summary>
/// Wave を読み込み、内部データへ反映します。
/// </summary>
bool Audio::LoadWave(const std::string& filename, SoundData& outData) {
	return LoadWave(stringUtility::Utf8ToPath(filename).wstring(), outData);
}

bool Audio::LoadWave(const std::wstring& filename, SoundData& outData) {
	if (!isInitialized_) {
		return false;
	}
	Microsoft::WRL::ComPtr<IMFSourceReader> pReader = nullptr;
	HRESULT hr = MFCreateSourceReaderFromURL(filename.c_str(), nullptr, &pReader);
	if (FAILED(hr)) {
		return false;
	}

	Microsoft::WRL::ComPtr<IMFMediaType> pPartialType = nullptr;
	hr = MFCreateMediaType(&pPartialType);
	if (FAILED(hr)) {
		return false;
	}

	constexpr DWORD kAllStreams = static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS);
	constexpr DWORD kAudioStream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
	if (FAILED(pPartialType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) ||
	    FAILED(pPartialType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM)) ||
	    FAILED(pReader->SetStreamSelection(kAllStreams, FALSE)) ||
	    FAILED(pReader->SetStreamSelection(kAudioStream, TRUE)) ||
	    FAILED(pReader->SetCurrentMediaType(kAudioStream, nullptr, pPartialType.Get()))) {
		return false;
	}

	Microsoft::WRL::ComPtr<IMFMediaType> pUncompressedAudioType = nullptr;
	if (FAILED(pReader->GetCurrentMediaType(kAudioStream, &pUncompressedAudioType))) {
		return false;
	}
	UINT32 cbFormat = 0;
	WAVEFORMATEX* pWav = nullptr;
	if (FAILED(MFCreateWaveFormatExFromMFMediaType(pUncompressedAudioType.Get(), &pWav, &cbFormat))) {
		return false;
	}
	SoundData decoded;
	const bool validFormat = pWav && cbFormat >= sizeof(WAVEFORMATEX) &&
		cbFormat <= sizeof(decoded.format) && sizeof(WAVEFORMATEX) + pWav->cbSize <= cbFormat;
	if (validFormat) {
		std::memcpy(&decoded.format, pWav, cbFormat);
	}
	CoTaskMemFree(pWav);
	if (!validFormat || decoded.format.Format.nBlockAlign == 0) {
		return false;
	}

	constexpr size_t kMaxDecodedBytes = 128 * 1024 * 1024;
	while (true) {
		Microsoft::WRL::ComPtr<IMFSample> pSample = nullptr;
		DWORD flags = 0;
		if (FAILED(pReader->ReadSample(kAudioStream, 0, nullptr, &flags, nullptr, &pSample)) ||
		    (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))) {
			return false;
		}

		if (pSample) {
			Microsoft::WRL::ComPtr<IMFMediaBuffer> buffer;
			DWORD length = 0;
			if (FAILED(pSample->ConvertToContiguousBuffer(&buffer)) ||
			    FAILED(buffer->GetCurrentLength(&length)) ||
			    length > kMaxDecodedBytes - decoded.buffer.size()) {
				return false;
			}
			if (length > 0) {
				const size_t offset = decoded.buffer.size();
				decoded.buffer.resize(offset + length);
				BYTE* data = nullptr;
				if (FAILED(buffer->Lock(&data, nullptr, nullptr))) {
					return false;
				}
				std::memcpy(decoded.buffer.data() + offset, data, length);
				buffer->Unlock();
			}
		}
		if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
			break;
		}
	}

	if (decoded.buffer.empty() || decoded.buffer.size() % decoded.format.Format.nBlockAlign != 0) {
		return false;
	}
	outData = std::move(decoded);
	return true;
}

/// <summary>
/// 読み込まれた音声データを再生します。
/// </summary>
IXAudio2SourceVoice* Audio::Play(const SoundData& soundData, bool loop, float volume, float pitch) {
	if (!xAudio2_ || soundData.buffer.empty()) {
		return nullptr;
	}

	IXAudio2SourceVoice* pSourceVoice = nullptr;
	HRESULT hr = xAudio2_->CreateSourceVoice(&pSourceVoice, &soundData.format.Format);
	if (FAILED(hr)) {
		return nullptr;
	}

	XAUDIO2_BUFFER buffer = {0};
	buffer.AudioBytes = static_cast<UINT32>(soundData.buffer.size());
	buffer.pAudioData = soundData.buffer.data();
	buffer.Flags = XAUDIO2_END_OF_STREAM;
	buffer.LoopCount = loop ? XAUDIO2_LOOP_INFINITE : 0;

	if (FAILED(pSourceVoice->SetVolume(volume)) || FAILED(pSourceVoice->SetFrequencyRatio(pitch)) ||
	    FAILED(pSourceVoice->SubmitSourceBuffer(&buffer)) || FAILED(pSourceVoice->Start())) {
		pSourceVoice->DestroyVoice();
		return nullptr;
	}
	return pSourceVoice;
}

} // namespace SVEngine
