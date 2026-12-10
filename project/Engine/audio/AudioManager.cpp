#include <cstdint>
#include "AudioManager.h"

#include "StringUtility.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <json.hpp>
#include <utility>

#ifdef USE_IMGUI
#include "../../../imgui/imgui.h"
#endif

namespace SVEngine {

namespace {
constexpr size_t kEffectCacheLimitBytes = 128 * 1024 * 1024;
constexpr size_t kMaxConcurrentEffects = 48;

using Json = nlohmann::json;
namespace fs = std::filesystem;
const fs::path kAudioRoot = "Resources/Audio";
const fs::path kSettingsPath = "Resources/Data/audio_settings.json";

struct EventDescription {
	const char* id;
	const char* label;
};
constexpr std::array kEvents{
	EventDescription{"Player.Attack", "プレイヤー攻撃"},
	EventDescription{"Player.Damaged", "プレイヤー被弾"},
	EventDescription{"Enemy.Hit", "敵への命中"},
	EventDescription{"Enemy.Defeated", "敵の撃破"},
	EventDescription{"Item.Collected", "アイテム・経験値取得"},
	EventDescription{"LevelUp", "レベルアップ"},
	EventDescription{"Boss.Appear", "ボス出現"},
	EventDescription{"Boss.Reward", "ボス報酬取得"},
	EventDescription{"UI.Decide", "UIの決定"}
};
static_assert(kEvents.size() == static_cast<size_t>(SoundEvent::kCount));
constexpr const char* kBusNames[] = {"BGM", "SE", "UI"};

bool IsAudioFile(const fs::path& path) {
	std::string extension = stringUtility::PathToUtf8(path.extension());
	std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char ch) {
		return static_cast<char>(std::tolower(ch));
	});
	return extension == ".wav" || extension == ".mp3";
}

bool IsAssetPath(const fs::path& path) {
	if (path.has_root_path() || !IsAudioFile(path)) {
		return false;
	}
	std::error_code error;
	const fs::path relative = fs::relative(path, kAudioRoot, error);
	return !error && !relative.empty() && *relative.begin() != ".." && fs::is_regular_file(path, error);
}
}

AudioManager& AudioManager::GetInstance() {
	static AudioManager sInstance;
	return sInstance;
}

void AudioManager::Initialize() {
	initialized_ = audio_.Initialize();
	settings_ = {};
	settings_.events[static_cast<size_t>(SoundEvent::kUiDecide)].bus = Bus::kUi;
	settingsReadable_ = LoadSettings();
	draft_ = settings_;
	dirty_ = false;
	RefreshAssets();
}

void AudioManager::Finalize() {
	preview_.reset();
	bgm_ = {};
	ambience_ = {};
	effects_.clear();
	effectCache_.clear();
	cooldowns_.fill(0.0f);
	scenePath_.clear();
	status_.clear();
	audio_.Finalize();
	initialized_ = false;
}

bool AudioManager::LoadSettings() {
	std::error_code error;
	if (!fs::exists(kSettingsPath, error)) {
		return !error;
	}
	try {
		std::ifstream input(kSettingsPath);
		Json root;
		input >> root;
		Settings loaded = settings_;
		loaded.master = std::clamp(root.value("master", 1.0f), 0.0f, 1.0f);
		const auto buses = root.value("buses", Json::object());
		for (size_t i = 0; i < loaded.buses.size(); ++i) {
			loaded.buses[i] = std::clamp(buses.value(kBusNames[i], 1.0f), 0.0f, 1.0f);
		}
		const auto readTrack = [](const Json& json) {
			Track track;
			track.clip = json.value("clip", std::string{});
			track.volume = std::clamp(json.value("volume", track.volume), 0.0f, 1.0f);
			track.loop = json.value("loop", track.loop);
			track.fadeIn = std::clamp(json.value("fadeIn", track.fadeIn), 0.0f, 10.0f);
			track.fadeOut = std::clamp(json.value("fadeOut", track.fadeOut), 0.0f, 10.0f);
			return track;
		};
		const auto scenes = root.value("scenes", Json::object());
		for (const auto& [key, scene] : scenes.items()) {
			loaded.scenes[key] = {readTrack(scene.value("bgm", Json::object())),
				readTrack(scene.value("ambience", Json::object()))};
		}
		const auto events = root.value("events", Json::object());
		for (size_t i = 0; i < kEvents.size(); ++i) {
			const auto json = events.value(kEvents[i].id, Json::object());
			auto& event = loaded.events[i];
			event.clips = json.value("clips", std::vector<std::string>{});
			std::erase_if(event.clips, [](const std::string& clip) { return clip.empty(); });
			event.volume = std::clamp(json.value("volume", event.volume), 0.0f, 1.0f);
			event.pitchVariation = std::clamp(json.value("pitchVariation", event.pitchVariation), 0.0f, 0.5f);
			event.cooldown = std::clamp(json.value("cooldown", event.cooldown), 0.0f, 5.0f);
			event.maxVoices = std::clamp(json.value("maxVoices", event.maxVoices), 1, 16);
			const std::string bus = json.value("bus", std::string(kBusNames[static_cast<size_t>(event.bus)]));
			for (size_t index = 0; index < std::size(kBusNames); ++index) {
				if (bus == kBusNames[index]) {
					event.bus = static_cast<Bus>(index);
					break;
				}
			}
		}
		settings_ = std::move(loaded);
		return true;
	} catch (const Json::exception&) {
		return false;
	}
}

bool AudioManager::SaveSettings() {
	const auto writeTrack = [](const Track& track) {
		return Json{{"clip", track.clip}, {"volume", track.volume}, {"loop", track.loop},
			{"fadeIn", track.fadeIn}, {"fadeOut", track.fadeOut}};
	};
	Json root{{"master", draft_.master}, {"buses", Json::object()},
		{"scenes", Json::object()}, {"events", Json::object()}};
	for (size_t i = 0; i < draft_.buses.size(); ++i) {
		root["buses"][kBusNames[i]] = draft_.buses[i];
	}
	for (const auto& [key, scene] : draft_.scenes) {
		root["scenes"][key] = {{"bgm", writeTrack(scene.bgm)}, {"ambience", writeTrack(scene.ambience)}};
	}
	for (size_t i = 0; i < kEvents.size(); ++i) {
		const auto& event = draft_.events[i];
		root["events"][kEvents[i].id] = {{"clips", event.clips}, {"volume", event.volume},
			{"pitchVariation", event.pitchVariation}, {"cooldown", event.cooldown},
			{"maxVoices", event.maxVoices}, {"bus", kBusNames[static_cast<size_t>(event.bus)]}};
	}
	const fs::path tempPath = kSettingsPath.wstring() + L".tmp";
	{
		std::ofstream output(tempPath);
		output << root.dump(2, ' ', false, Json::error_handler_t::replace) << '\n';
		output.close();
		if (!output) {
			return false;
		}
	}
	if (!MoveFileExW(tempPath.c_str(), kSettingsPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		return false;
	}
	settings_ = draft_;
	effectCache_.clear();
	cooldowns_.fill(0.0f);
	dirty_ = false;
	ApplyScene(false);
	return true;
}

bool AudioManager::Playback::IsFinished() const {
	XAUDIO2_VOICE_STATE state{};
	voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
	return state.BuffersQueued == 0;
}

float AudioManager::Gain(const Settings& settings, Bus bus) const {
	return settings.master * settings.buses[static_cast<size_t>(bus)];
}

std::unique_ptr<AudioManager::Playback> AudioManager::Start(
	const std::string& path, bool loop, float level, float pitch, bool cache) {
	if (!initialized_ || path.empty()) {
		return {};
	}
	std::shared_ptr<SoundData> sound;
	const auto found = effectCache_.find(path);
	if (cache && found != effectCache_.end()) {
		sound = found->second;
	} else {
		if (IsAssetPath(stringUtility::Utf8ToPath(path))) {
			sound = std::make_shared<SoundData>();
			if (!audio_.LoadWave(path, *sound)) {
				sound.reset();
			}
		}
		if (cache) {
			size_t bytes = sound ? sound->buffer.size() : 0;
			for (const auto& [key, entry] : effectCache_) {
				if (entry) bytes += entry->buffer.size();
			}
			if (bytes > kEffectCacheLimitBytes) effectCache_.clear();
			effectCache_.emplace(path, sound);
		}
	}
	if (!sound) {
		return {};
	}
	auto playback = std::make_unique<Playback>();
	playback->sound = std::move(sound);
	playback->voice.reset(audio_.Play(*playback->sound, loop, level, pitch));
	return playback->voice ? std::move(playback) : nullptr;
}

void AudioManager::EnterScene(const std::string& layoutPath) {
	const bool restart = scenePath_ == layoutPath;
	scenePath_ = layoutPath;
	preview_.reset();
	// 決定音など、遷移を起こしたSEは最後まで鳴らす。
	ApplyScene(restart);
}

void AudioManager::ApplyScene(bool restart) {
	const auto found = settings_.scenes.find(scenePath_);
	const SceneAudio scene = found != settings_.scenes.end() ? found->second : SceneAudio{};
	SetTrack(bgm_, scene.bgm, Bus::kBgm, restart);
	SetTrack(ambience_, scene.ambience, Bus::kSe, restart);
}

void AudioManager::SetTrack(TrackState& state, const Track& track, Bus bus, bool restart) {
	if (!restart && !state.loadFailed && state.settings.clip == track.clip && state.settings.loop == track.loop) {
		state.settings = track;
		return;
	}
	if (state.current) {
		state.outgoing = std::move(state.current);
		state.outgoingElapsed = 0.0f;
		state.outgoingDuration = state.settings.fadeOut;
		state.outgoingStartGain = state.outgoing->level;
		if (state.outgoingDuration <= 0.0f) state.outgoing.reset();
	}
	state.settings = track;
	state.elapsed = 0.0f;
	const float level = track.fadeIn > 0.0f ? 0.0f : track.volume;
	state.current = Start(track.clip, track.loop, level * Gain(settings_, bus), 1.0f, false);
	state.loadFailed = !track.clip.empty() && !state.current;
	if (state.current) state.current->level = level;
}

void AudioManager::UpdateTrack(TrackState& state, Bus bus, float seconds) {
	const float gain = Gain(settings_, bus);
	if (state.current && state.current->IsFinished()) state.current.reset();
	if (state.current) {
		state.elapsed += seconds;
		const float fade = state.settings.fadeIn > 0.0f
			? (std::min)(state.elapsed / state.settings.fadeIn, 1.0f) : 1.0f;
		state.current->level = fade * state.settings.volume;
		state.current->voice->SetVolume(state.current->level * gain);
	}
	if (state.outgoing) {
		state.outgoingElapsed += seconds;
		if (state.outgoingElapsed >= state.outgoingDuration || state.outgoing->IsFinished()) {
			state.outgoing.reset();
		} else {
			const float fade = 1.0f - state.outgoingElapsed / state.outgoingDuration;
			state.outgoing->voice->SetVolume(state.outgoingStartGain * fade * gain);
		}
	}
}

void AudioManager::Update(float seconds) {
	for (auto& cooldown : cooldowns_) cooldown = (std::max)(cooldown - seconds, 0.0f);
	UpdateTrack(bgm_, Bus::kBgm, seconds);
	UpdateTrack(ambience_, Bus::kSe, seconds);
	if (preview_ && preview_->IsFinished()) preview_.reset();
	std::erase_if(effects_, [](const auto& effect) { return effect->IsFinished(); });
	for (const auto& effect : effects_) {
		const auto& event = settings_.events[static_cast<size_t>(*effect->event)];
		effect->voice->SetVolume(event.volume * Gain(settings_, event.bus));
	}
}

void AudioManager::PlayEvent(SoundEvent event) {
	const auto index = static_cast<size_t>(event);
	const auto& setting = settings_.events[index];
	if (setting.clips.empty() || cooldowns_[index] > 0.0f || effects_.size() >= kMaxConcurrentEffects) {
		return;
	}
	const auto sameEvent = std::count_if(effects_.begin(), effects_.end(), [event](const auto& effect) {
		return effect->event == event && !effect->IsFinished();
	});
	if (sameEvent >= setting.maxVoices) {
		return;
	}
	std::uniform_int_distribution<size_t> clipDistribution(0, setting.clips.size() - 1);
	const std::string& path = setting.clips[clipDistribution(random_)];
	std::uniform_real_distribution<float> pitch(1.0f - setting.pitchVariation, 1.0f + setting.pitchVariation);
	auto playback = Start(path, false, setting.volume * Gain(settings_, setting.bus), pitch(random_), true);
	if (playback) {
		playback->event = event;
		effects_.push_back(std::move(playback));
		cooldowns_[index] = setting.cooldown;
	}
}

void AudioManager::Preview(const std::string& clip, bool loop, float volume, Bus bus, float pitch) {
	preview_.reset();
	preview_ = Start(clip, loop, volume * Gain(draft_, bus), pitch, false);
	status_ = preview_ ? "" : "再生できません。ファイルと音声デバイスを確認してください。";
}

void AudioManager::RefreshAssets() {
	assets_.clear();
	std::error_code error;
	for (fs::recursive_directory_iterator it(kAudioRoot, fs::directory_options::skip_permission_denied, error), end;
	     !error && it != end; it.increment(error)) {
		if (IsAssetPath(it->path())) {
			assets_.push_back(stringUtility::PathToUtf8(it->path()));
		}
	}
	std::sort(assets_.begin(), assets_.end());
	effectCache_.clear();
}

#ifdef USE_IMGUI
bool AudioManager::SelectClip(const char* label, std::string& clip) {
	const bool missing = !clip.empty() && !std::binary_search(assets_.begin(), assets_.end(), clip);
	const std::string current = missing ? clip + "（素材なし）" : clip;
	if (!ImGui::BeginCombo(label, clip.empty() ? "なし" : current.c_str())) {
		return false;
	}
	bool changed = false;
	if (ImGui::Selectable("なし", clip.empty()) && !clip.empty()) {
		clip.clear();
		changed = true;
	}
	for (const auto& asset : assets_) {
		if (ImGui::Selectable(asset.c_str(), clip == asset) && clip != asset) {
			clip = asset;
			changed = true;
		}
	}
	ImGui::EndCombo();
	return changed;
}
#endif

void AudioManager::DrawEditor(bool* open) {
#ifdef USE_IMGUI
	ImGui::SetNextWindowSize(ImVec2(520.0f, 540.0f), ImGuiCond_FirstUseEver);
	const bool visible = ImGui::Begin("音響設定###Audio Settings", open);
	if (!*open) preview_.reset();
	if (!visible || !*open) {
		ImGui::End();
		return;
	}
	if (!settingsReadable_) ImGui::TextWrapped("audio_settings.json を読み込めません。ファイルを修正して再起動してください。");
	if (!initialized_) ImGui::TextWrapped("音声デバイスを初期化できませんでした。");
	ImGui::BeginDisabled(!dirty_ || !settingsReadable_);
	if (ImGui::Button("保存して適用")) {
		status_ = SaveSettings() ? "音響設定を保存しました。" : "音響設定を保存できませんでした。";
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("素材を再検索")) {
		RefreshAssets();
		ApplyScene(false);
		status_ = {};
	}
	ImGui::SameLine();
	if (ImGui::Button("試聴を停止")) {
		preview_.reset();
		status_ = {};
	}
	if (dirty_) ImGui::TextUnformatted("未保存の変更があります。");
	if (preview_) ImGui::TextUnformatted("試聴中");
	if (!status_.empty()) ImGui::TextWrapped("%s", status_.c_str());
	if (assets_.empty()) ImGui::TextWrapped("Resources/Audio に WAV または MP3 を置き、素材を再検索してください。");

	const auto previewButton = [&](const std::string& clip, bool loop, float volume, Bus bus) {
		ImGui::BeginDisabled(clip.empty() || !initialized_);
		if (ImGui::Button("試聴")) Preview(clip, loop, volume, bus);
		ImGui::EndDisabled();
	};
	constexpr ImGuiSliderFlags kClampSlider = ImGuiSliderFlags_AlwaysClamp;
	if (ImGui::BeginTabBar("AudioSettingsTabs")) {
		if (ImGui::BeginTabItem("シーン音響")) {
			if (scenePath_.empty()) {
				ImGui::TextUnformatted("シーンを選択してください。");
			} else {
				ImGui::TextWrapped("%s", stringUtility::PathToUtf8(stringUtility::Utf8ToPath(scenePath_).filename()).c_str());
				auto& scene = draft_.scenes[scenePath_];
				const auto drawTrack = [&](const char* title, Track& track, Bus bus) {
					ImGui::PushID(title);
					ImGui::SeparatorText(title);
					dirty_ |= SelectClip("音声", track.clip);
					ImGui::SameLine();
					previewButton(track.clip, track.loop, track.volume, bus);
					dirty_ |= ImGui::Checkbox("ループ", &track.loop);
					dirty_ |= ImGui::SliderFloat("音量", &track.volume, 0.0f, 1.0f, "%.2f", kClampSlider);
					dirty_ |= ImGui::SliderFloat("フェードイン", &track.fadeIn, 0.0f, 10.0f, "%.2f 秒", kClampSlider);
					dirty_ |= ImGui::SliderFloat("フェードアウト", &track.fadeOut, 0.0f, 10.0f, "%.2f 秒", kClampSlider);
					ImGui::PopID();
				};
				drawTrack("BGM", scene.bgm, Bus::kBgm);
				drawTrack("環境音", scene.ambience, Bus::kSe);
				if (initialized_ && (bgm_.loadFailed || ambience_.loadFailed)) {
					ImGui::TextWrapped("保存済みのBGMまたは環境音を再生できません。音声ファイルを確認してください。");
				}
			}
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("イベントSE")) {
			for (size_t i = 0; i < kEvents.size(); ++i) {
				ImGui::PushID(kEvents[i].id);
				if (ImGui::CollapsingHeader(kEvents[i].label)) {
					auto& event = draft_.events[i];
					for (size_t clipIndex = 0; clipIndex < event.clips.size();) {
						ImGui::PushID(static_cast<int32_t>(clipIndex));
						auto& clip = event.clips[clipIndex];
						dirty_ |= SelectClip("##clip", clip);
						ImGui::SameLine();
						previewButton(clip, false, event.volume, event.bus);
						ImGui::SameLine();
						const bool remove = ImGui::SmallButton("削除") || clip.empty();
						if (remove) {
							event.clips.erase(event.clips.begin() + clipIndex);
							dirty_ = true;
						} else {
							++clipIndex;
						}
						ImGui::PopID();
					}
					std::string newClip;
					if (SelectClip("音声を追加", newClip) &&
					    std::find(event.clips.begin(), event.clips.end(), newClip) == event.clips.end()) {
						event.clips.push_back(std::move(newClip));
						dirty_ = true;
					}
					int32_t bus = static_cast<int32_t>(event.bus);
					if (ImGui::Combo("カテゴリ", &bus, kBusNames, IM_ARRAYSIZE(kBusNames))) {
						event.bus = static_cast<Bus>(bus);
						dirty_ = true;
					}
					dirty_ |= ImGui::SliderFloat("音量", &event.volume, 0.0f, 1.0f, "%.2f", kClampSlider);
					dirty_ |= ImGui::SliderFloat("ピッチの変化幅", &event.pitchVariation, 0.0f, 0.5f, "±%.2f", kClampSlider);
					dirty_ |= ImGui::SliderFloat("最短再生間隔", &event.cooldown, 0.0f, 5.0f, "%.2f 秒", kClampSlider);
					dirty_ |= ImGui::SliderInt("最大同時再生数", &event.maxVoices, 1, 16, "%d", kClampSlider);
					ImGui::BeginDisabled(event.clips.empty() || !initialized_);
					if (ImGui::Button("イベントを試聴")) {
						std::uniform_int_distribution<size_t> clip(0, event.clips.size() - 1);
						std::uniform_real_distribution<float> pitch(1.0f - event.pitchVariation, 1.0f + event.pitchVariation);
						Preview(event.clips[clip(random_)], false, event.volume, event.bus, pitch(random_));
					}
					ImGui::EndDisabled();
				}
				ImGui::PopID();
			}
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("全体音量")) {
			dirty_ |= ImGui::SliderFloat("Master", &draft_.master, 0.0f, 1.0f, "%.2f", kClampSlider);
			for (size_t i = 0; i < draft_.buses.size(); ++i) {
				dirty_ |= ImGui::SliderFloat(kBusNames[i], &draft_.buses[i], 0.0f, 1.0f, "%.2f", kClampSlider);
			}
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	ImGui::End();
#else
	(void)open;
#endif
}

} // namespace SVEngine
