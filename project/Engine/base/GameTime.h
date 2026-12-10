#pragma once

#include <algorithm>
#include <chrono>

namespace SVEngine {

/// <summary>フレーム間隔と一時停止状態をアプリケーション全体で共有します。</summary>
class GameTime final {
public:
	// 既存の移動速度は、このフレームレートでの1フレームあたりの値を基準にする。
	static constexpr float kReferenceFrameRate = 60.0f;

	/// <summary>計測基準時刻と初期フレーム時間を設定します。</summary>
	static void Initialize() {
		sPreviousTime_ = Clock::now();
		sDeltaTime_ = 1.0f / kReferenceFrameRate;
		sIsInitialized_ = true;
	}

	/// <summary>前フレームからの経過時間を計測します。</summary>
	static void Update() {
		const Clock::time_point now = Clock::now();
		if (!sIsInitialized_) {
			Initialize();
			return;
		}

		const float elapsed = std::chrono::duration<float>(now - sPreviousTime_).count();
		sPreviousTime_ = now;
		if (elapsed > 0.0f) {
			// デバッガ停止やウィンドウ操作後に、ゲーム時間が一度に進みすぎるのを防ぐ。
			sDeltaTime_ = elapsed > kMaxDeltaTime ? kMaxDeltaTime : elapsed;
		}
	}

	static void SetPaused(bool paused) { sIsPaused_ = paused; }
	static bool IsPaused() { return sIsPaused_; }
	/// <summary>ゲーム世界へ適用する時間倍率を設定します。0で更新を止め、1で等速になります。</summary>
	static void SetTimeScale(float timeScale) { sTimeScale_ = std::clamp(timeScale, 0.0f, 4.0f); }
	static float GetTimeScale() { return sTimeScale_; }
	static float GetDeltaTime() { return sIsPaused_ ? 0.0f : sDeltaTime_ * sTimeScale_; }
	/// <summary>ポーズ中も進める画面演出向けに、実時間のフレーム間隔を返します。</summary>
	static float GetUnscaledDeltaTime() { return sDeltaTime_; }
	static float GetFrameRate() { return sDeltaTime_ > 0.0f ? 1.0f / sDeltaTime_ : 0.0f; }
	static float GetFrameScale60() { return GetDeltaTime() * kReferenceFrameRate; }

private:
	static constexpr float kMaxDeltaTime = 0.25f;
	/// <summary>システム時刻の変更に影響されない経過時間計測用クロックです。</summary>
	using Clock = std::chrono::steady_clock;
	/// <summary>直前のUpdateを実行した時刻です。</summary>
	static inline Clock::time_point sPreviousTime_{};
	/// <summary>前フレームからの経過秒数です。</summary>
	static inline float sDeltaTime_ = 1.0f / kReferenceFrameRate;
	/// <summary>初回計測が完了しているかを表します。</summary>
	static inline bool sIsInitialized_ = false;
	/// <summary>ゲーム内時間を停止しているかを表します。</summary>
	static inline bool sIsPaused_ = false;
	/// <summary>ヒットストップやスローモーションに使うゲーム世界の時間倍率です。</summary>
	static inline float sTimeScale_ = 1.0f;
};

} // namespace SVEngine
