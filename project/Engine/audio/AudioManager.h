#pragma once
#include <cstdint>
#include "Audio.h"

#include <array>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <unordered_map>

namespace SVEngine {

enum class SoundEvent {
	kPlayerAttack, kPlayerDamaged, kEnemyHit, kEnemyDefeated, kItemCollected,
	kLevelUp, kBossAppear, kBossReward, kUiDecide, kCount
};

class AudioManager {
public:
	static AudioManager& GetInstance();
	void Initialize();
	void Finalize();
	void Update(float seconds);
	void EnterScene(const std::string& layoutPath);
	void PlayEvent(SoundEvent event);
	void DrawEditor(bool* open);
	void StopPreview() { preview_.reset(); }

private:
	AudioManager() = default;

	enum class Bus { kBgm, kSe, kUi };
	static constexpr size_t kEventCount = static_cast<size_t>(SoundEvent::kCount);
	struct Track {
		std::string clip;
		float volume = 1.0f;
		bool loop = true;
		float fadeIn = 0.5f;
		float fadeOut = 0.5f;
	};
	struct SceneAudio {
		Track bgm;
		Track ambience;
	};
	struct EventAudio {
		std::vector<std::string> clips;
		float volume = 1.0f;
		float pitchVariation = 0.0f;
		float cooldown = 0.06f;
		int32_t maxVoices = 3;
		Bus bus = Bus::kSe;
	};
	struct Settings {
		float master = 1.0f;
		std::array<float, 3> buses{1.0f, 1.0f, 1.0f};
		std::unordered_map<std::string, SceneAudio> scenes;
		std::array<EventAudio, kEventCount> events;
	};
	struct DestroyVoice {
		void operator()(IXAudio2SourceVoice* voice) const { voice->DestroyVoice(); }
	};
	struct Playback {
		std::shared_ptr<const SoundData> sound;
		std::unique_ptr<IXAudio2SourceVoice, DestroyVoice> voice;
		float level = 1.0f;
		std::optional<SoundEvent> event;
		bool IsFinished() const;
	};
	struct TrackState {
		Track settings;
		std::unique_ptr<Playback> current;
		std::unique_ptr<Playback> outgoing;
		float elapsed = 0.0f;
		float outgoingElapsed = 0.0f;
		float outgoingDuration = 0.0f;
		float outgoingStartGain = 0.0f;
		bool loadFailed = false;
	};

	bool LoadSettings();
	bool SaveSettings();
	void ApplyScene(bool restart);
	void SetTrack(TrackState& state, const Track& track, Bus bus, bool restart);
	void UpdateTrack(TrackState& state, Bus bus, float seconds);
	float Gain(const Settings& settings, Bus bus) const;
	std::unique_ptr<Playback> Start(const std::string& path, bool loop, float level, float pitch, bool cache);
	void Preview(const std::string& clip, bool loop, float volume, Bus bus, float pitch = 1.0f);
	void RefreshAssets();
	bool SelectClip(const char* label, std::string& clip);

	Audio audio_;
	Settings settings_;
	Settings draft_;
	TrackState bgm_;
	TrackState ambience_;
	std::vector<std::unique_ptr<Playback>> effects_;
	std::unique_ptr<Playback> preview_;
	std::unordered_map<std::string, std::shared_ptr<SoundData>> effectCache_;
	std::array<float, kEventCount> cooldowns_{};
	std::mt19937 random_{std::random_device{}()};
	std::vector<std::string> assets_;
	std::string scenePath_;
	std::string status_;
	bool initialized_ = false;
	bool settingsReadable_ = true;
	bool dirty_ = false;
};

} // namespace SVEngine
