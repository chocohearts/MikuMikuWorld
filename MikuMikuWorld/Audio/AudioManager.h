#pragma once
#include "Sound.h"
#include <map>
#include <vector>
#include <deque>
#include <array>
#include <memory>

namespace Audio
{
	enum class UISound : uint8_t
	{
		Select = 0,
		Open,
		Close,
		Slide,
		NoteChoice,
		NoteSet,
		NoteMove,
		NoteExtend,
		NoteShrink,
		NoteDelete,
		Count
	};

	// Queues a UI sound for the end of the frame. An open or close sound replaces a select sound from the same frame.
	void requestUISound(UISound sound);
	void flushUISounds();

	class AudioManager
	{
	private:
		ma_engine engine;
		ma_sound music;
		ma_sound_group musicGroup;
		ma_sound_group soundEffectsGroup;
		ma_sound_group uiSoundGroup;
		std::array<std::unique_ptr<SoundPool>, static_cast<size_t>(UISound::Count)> uiSounds;
		std::vector<SoundEffectProfile> sounds;
		std::vector<std::string> soundEffectsProfileNameList;
		std::vector<std::string> tempSoundFiles;
		SoundPool skillSound{};

		// Offset from chart time in seconds
		float musicOffset{ 0.0f };

		float masterVolume{ 1.0f };
		float musicVolume{ 1.0f };
		float soundEffectsVolume{ 1.0f };
		float scoreSoundEffectsVolume{ 1.0f };

		float playbackSpeed{ 1.0f };
		size_t soundEffectsProfileIndex{ 0 };
		bool uiSoundsEnabled{ true };
		bool timelineSoundsEnabled{ true };

		float lastPlaybackTime{};

		UISound pendingUISound{ UISound::Count };
		ma_uint64 lastSlideSoundTimeMs{};
		bool uiSoundGroupInitialized{ false };

		void removeTempSoundFiles();
		void loadUISounds();

	public:
		SoundBuffer musicBuffer;
		std::deque<SoundInstance> debugSounds;

		void initializeAudioEngine();
		void uninitializeAudioEngine();
		void syncAudioEngineTimer();
		void startEngine();
		void stopEngine();
		bool isEngineStarted() const;

		uint32_t getDeviceSampleRate() const;
		uint32_t getDeviceChannelCount() const;
		float getDeviceLatency() const;
		float getAudioEngineAbsoluteTime() const;

		void loadSoundEffects();
		MikuMikuWorld::Result loadMusic(const std::string& filename);

		static float getSoundEffectVolume(std::string_view name);
		static bool isSoundEffectLooping(std::string_view name);
		static constexpr ma_uint64 holdSoundEffectLoopMargin = 3000;

		void setMasterVolume(float volume);
		float getMasterVolume() const;

		void setMusicVolume(float volume);
		float getMusicVolume() const;

		void setSoundEffectsVolume(float volume);
		float getSoundEffectsVolume() const;
		void setScoreSoundEffectsVolume(float volume);
		float getScoreSoundEffectsVolume() const;

		void setUISoundsEnabled(bool enabled);
		bool isUISoundsEnabled() const;
		void setTimelineSoundsEnabled(bool enabled);
		bool isTimelineSoundsEnabled() const;

		void setPlaybackSpeed(float speed, float currentTime);
		float getPlaybackSpeed() const;

		void playMusic(float currentTime);
		void stopMusic();
		void seekMusic(float time);
		void setMusicOffset(float currentTime, float offset);
		float getMusicPosition();
		float getMusicLength();
		float getMusicOffset() const;
		float getMusicEndTime() const;
		bool isMusicInitialized() const;
		bool isMusicAtEnd() const;
		void disposeMusic();

		void playOneShotSound(std::string_view name);
		void playUISound(UISound sound);
		void queueUISound(UISound sound);
		void flushQueuedUISound();
		void playSoundEffect(std::string_view name, float start, float end, float currentTime);
		// Schedules the skill activation sound. start is the engine time in seconds relative to the playback start.
		void playSkillSound(float start);
		void stopSoundEffects(bool all);
		bool isSoundPlaying(std::string_view name) const;

		size_t getSoundEffectsProfileIndex() const;
		void setSoundEffectsProfileIndex(size_t index);
		size_t getSoundEffectsProfileCount() const;
		const std::vector<std::string>& getSoundEffectsProfileNames() const;
		const std::string& getSoundEffectsProfilePath(size_t index) const;

		float getLastPlaybackTime() const;
		void setLastPlaybackTime(float time);

		using SoundPoolPair = std::pair<std::string_view, std::unique_ptr<SoundPool>>;
	};
}
