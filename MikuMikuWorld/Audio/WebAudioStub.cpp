// Emscripten build: audio playback through the Web Audio API (see Platform/Emscripten/mmw_audio.js).
// This file replaces AudioManager.cpp and Sound.cpp, which depend on miniaudio.
// Music is decoded in the browser and played with an AudioBufferSourceNode; sound effects
// are decoded from res/sound and scheduled as short one-shots (hold sounds loop).
// The music buffer stays empty (samples are not kept in wasm memory), so waveform previews
// and audio inside exported video are not available in the web build.
#include "../Application.h"
#include "../IO.h"
#include "AudioManager.h"
#include <emscripten.h>
#include <fstream>
#include <vector>

EM_JS(void, mmw_audio_load_music, (const char* data, int size, const char* name), {
	if (!window.MMWAudio) return;
	MMWAudio.loadMusic(HEAPU8.subarray(data, data + size), UTF8ToString(name));
});
EM_JS(int, mmw_audio_is_music_ready, (), { return window.MMWAudio && MMWAudio.isMusicReady() ? 1 : 0; });
EM_JS(float, mmw_audio_music_length, (), { return window.MMWAudio ? MMWAudio.getLength() : 0; });
EM_JS(float, mmw_audio_music_position, (), { return window.MMWAudio ? MMWAudio.getPosition() : 0; });
EM_JS(int, mmw_audio_music_at_end, (), { return window.MMWAudio && MMWAudio.isAtEnd() ? 1 : 0; });
EM_JS(void, mmw_audio_play_music, (float currentTime, float offset, float speed), {
	if (window.MMWAudio) MMWAudio.play(currentTime, offset, speed);
});
EM_JS(void, mmw_audio_stop_music, (), { if (window.MMWAudio) MMWAudio.stop(); });
EM_JS(void, mmw_audio_seek_music, (float time, float offset), { if (window.MMWAudio) MMWAudio.seek(time, offset); });
EM_JS(void, mmw_audio_set_music_offset, (float currentTime, float offset, float speed), {
	if (window.MMWAudio) MMWAudio.setOffset(currentTime, offset, speed);
});
EM_JS(void, mmw_audio_set_music_speed, (float speed), { if (window.MMWAudio) MMWAudio.setSpeed(speed); });
EM_JS(void, mmw_audio_set_volumes, (float master, float musicVol, float seVol, float scoreSeVol), {
	if (window.MMWAudio) MMWAudio.setVolumes(master, musicVol, seVol, scoreSeVol);
});
EM_JS(void, mmw_audio_set_score_se_volume, (float volume), { if (window.MMWAudio) MMWAudio.setScoreSeVolume(volume); });
EM_JS(void, mmw_audio_dispose_music, (), { if (window.MMWAudio) MMWAudio.dispose(); });
EM_JS(void, mmw_audio_load_se, (const char* key, const char* path), {
	if (window.MMWAudio) MMWAudio.loadSE(UTF8ToString(key), UTF8ToString(path));
});
EM_JS(void, mmw_audio_play_se, (const char* key, float absStart, float absEnd, float currentTime, float speed, int hold, float volume), {
	if (window.MMWAudio) MMWAudio.playSE(UTF8ToString(key), absStart, absEnd, currentTime, speed, hold !== 0, volume);
});
EM_JS(void, mmw_audio_stop_se, (int all), { if (window.MMWAudio) MMWAudio.stopSE(all !== 0); });

namespace Audio
{
	namespace mmw = MikuMikuWorld;

	namespace
	{
		constexpr size_t soundEffectsCount = sizeof(mmw::SE_NAMES) / sizeof(const char*);
		constexpr std::array<SoundFlags, soundEffectsCount> soundEffectsFlags =
		{
			NONE, NONE, NONE, NONE, LOOP | EXTENDABLE, NONE, NONE, NONE, NONE, LOOP | EXTENDABLE
		};

		constexpr std::array<float, soundEffectsCount> soundEffectsVolumes =
		{
			0.75f, 0.75f, 0.90f, 0.80f, 0.70f, 0.75f, 0.80f, 0.92f, 0.82f, 0.70f
		};

		int findSoundEffectIndex(std::string_view name)
		{
			for (size_t i = 0; i < soundEffectsCount; ++i)
			{
				if (name == mmw::SE_NAMES[i])
					return static_cast<int>(i);
			}
			return -1;
		}

		std::string makeSoundEffectKey(std::string_view name, size_t profileIndex)
		{
			return IO::formatString("%s_%02d", std::string(name).c_str(), static_cast<int>(profileIndex + 1));
		}
	}

	// ----- SoundBuffer / SoundPool -----

	void SoundBuffer::initialize(const std::string& newName, ma_uint32 newSampleRate, ma_uint32 newChannelCount, ma_uint64 newFrameCount, int16_t* newSamples)
	{
		name = newName;
		sampleFormat = ma_format_s16;
		channelCount = newChannelCount;
		frameCount = newFrameCount;
		sampleRate = newSampleRate;
		samples = std::unique_ptr<int16_t[]>(newSamples);
		effectiveSampleRate = newSampleRate;
	}

	void SoundBuffer::dispose()
	{
		name.clear();
		samples.reset();
		sampleFormat = ma_format_unknown;
		sampleRate = 0;
		channelCount = 0;
		frameCount = 0;
		effectiveSampleRate = 0;
	}

	mmw::Result decodeAudioFile(std::string, SoundBuffer&)
	{
		return mmw::Result(mmw::ResultStatus::Error, "Audio is disabled in the web build");
	}

	bool isSupportedFileFormat(const std::string_view& fileExtension)
	{
		return std::find(supportedFileFormats.begin(), supportedFileFormats.end(), fileExtension) != supportedFileFormats.end();
	}

	ma_uint64 SoundPool::getDurationInFrames() const { return 0; }
	float SoundPool::getDurationInSeconds() const { return 0.0f; }
	void SoundPool::setLoopTime(ma_uint64, ma_uint64) {}
	bool SoundPool::isLooping() const { return (flags & SoundFlags::LOOP) != 0; }
	void SoundPool::setVolume(float newVolume) { volume = newVolume; }
	float SoundPool::getVolume() const { return volume; }
	void SoundPool::extendInstanceDuration(SoundInstance&, float) {}
	void SoundPool::play(float, float) {}
	void SoundPool::stopAll() {}
	bool SoundPool::isPlaying(const SoundInstance&) const { return false; }
	bool SoundPool::isAnyPlaying() const { return false; }
	void SoundPool::initialize(const std::string& newName, const std::string&, ma_engine*, ma_sound_group*, SoundFlags newFlags) { name = newName; flags = newFlags; }
	void SoundPool::initialize(const std::string&, ma_engine*, ma_sound_group*, SoundFlags newFlags) { flags = newFlags; }
	void SoundPool::initialize(SoundBuffer&, ma_engine*, ma_sound_group*, SoundFlags newFlags) { flags = newFlags; }
	void SoundPool::dispose() {}

	// ----- AudioManager -----

	float AudioManager::getSoundEffectVolume(std::string_view name)
	{
		const int index = findSoundEffectIndex(name);
		return index >= 0 ? soundEffectsVolumes[index] : 1.0f;
	}

	bool AudioManager::isSoundEffectLooping(std::string_view name)
	{
		const int index = findSoundEffectIndex(name);
		return index >= 0 && (soundEffectsFlags[index] & SoundFlags::LOOP) != 0;
	}

	void AudioManager::initializeAudioEngine()
	{
		musicBuffer.dispose();
	}

	void AudioManager::uninitializeAudioEngine()
	{
		disposeMusic();
		for (size_t index = 0; index < soundEffectsProfileCount; index++)
			sounds[index].pool.clear();
	}

	void AudioManager::syncAudioEngineTimer() {}
	void AudioManager::startEngine() {}
	void AudioManager::stopEngine() {}
	bool AudioManager::isEngineStarted() const { return false; }

	uint32_t AudioManager::getDeviceSampleRate() const { return 48000; }
	uint32_t AudioManager::getDeviceChannelCount() const { return 2; }
	float AudioManager::getDeviceLatency() const { return 0.0f; }
	float AudioManager::getAudioEngineAbsoluteTime() const { return 0.0f; }

	void AudioManager::loadSoundEffects()
	{
		debugSounds.resize(soundEffectsCount * soundEffectsProfileCount);

		for (size_t index = 0; index < soundEffectsProfileCount; index++)
		{
			for (size_t i = 0; i < soundEffectsCount; ++i)
			{
				std::string path = IO::formatString("%sres/sound/%02d/%s.mp3",
					mmw::Application::getAppDir().c_str(), static_cast<int>(index + 1), mmw::SE_NAMES[i]);
				const std::string key = makeSoundEffectKey(mmw::SE_NAMES[i], index);
				mmw_audio_load_se(key.c_str(), path.c_str());
			}
		}
	}

	mmw::Result AudioManager::loadMusic(const std::string& filename)
	{
		disposeMusic();
		if (filename.empty())
			return mmw::Result::Ok();

		std::ifstream file(filename, std::ios::binary | std::ios::ate);
		if (!file.is_open())
			return mmw::Result(mmw::ResultStatus::Error, "Could not open the music file");

		const std::streamsize size = file.tellg();
		if (size <= 0)
			return mmw::Result(mmw::ResultStatus::Error, "The music file is empty");

		std::vector<char> data(static_cast<size_t>(size));
		file.seekg(0, std::ios::beg);
		if (!file.read(data.data(), size))
			return mmw::Result(mmw::ResultStatus::Error, "Could not read the music file");

		// The browser decodes mp3/wav/ogg/flac asynchronously; isMusicInitialized() turns true when done.
		mmw_audio_load_music(data.data(), static_cast<int>(data.size()), filename.c_str());
		return mmw::Result::Ok();
	}

	void AudioManager::setMasterVolume(float volume)
	{
		masterVolume = volume;
		mmw_audio_set_volumes(masterVolume, musicVolume, soundEffectsVolume, scoreSoundEffectsVolume);
	}
	float AudioManager::getMasterVolume() const { return masterVolume; }

	void AudioManager::setMusicVolume(float volume)
	{
		musicVolume = volume;
		mmw_audio_set_volumes(masterVolume, musicVolume, soundEffectsVolume, scoreSoundEffectsVolume);
	}
	float AudioManager::getMusicVolume() const { return musicVolume; }

	void AudioManager::setSoundEffectsVolume(float volume)
	{
		soundEffectsVolume = volume;
		mmw_audio_set_volumes(masterVolume, musicVolume, soundEffectsVolume, scoreSoundEffectsVolume);
	}
	float AudioManager::getSoundEffectsVolume() const { return soundEffectsVolume; }

	void AudioManager::setScoreSoundEffectsVolume(float volume)
	{
		scoreSoundEffectsVolume = volume;
		mmw_audio_set_score_se_volume(scoreSoundEffectsVolume);
	}
	float AudioManager::getScoreSoundEffectsVolume() const { return scoreSoundEffectsVolume; }

	void AudioManager::setPlaybackSpeed(float speed, float)
	{
		playbackSpeed = speed;
		mmw_audio_set_music_speed(playbackSpeed);
	}
	float AudioManager::getPlaybackSpeed() const { return playbackSpeed; }

	void AudioManager::playMusic(float currentTime)
	{
		mmw_audio_play_music(currentTime, musicOffset, playbackSpeed);
	}

	void AudioManager::stopMusic()
	{
		mmw_audio_stop_music();
	}

	void AudioManager::seekMusic(float time)
	{
		mmw_audio_seek_music(time, musicOffset);
	}

	void AudioManager::setMusicOffset(float currentTime, float offset)
	{
		musicOffset = offset / 1000.0f;
		mmw_audio_set_music_offset(currentTime, musicOffset, playbackSpeed);
	}

	float AudioManager::getMusicPosition()
	{
		return mmw_audio_music_position();
	}

	float AudioManager::getMusicLength()
	{
		return mmw_audio_music_length();
	}

	float AudioManager::getMusicOffset() const { return musicOffset; }

	float AudioManager::getMusicEndTime() const
	{
		if (!isMusicInitialized())
			return 0.0f;
		return mmw_audio_music_length() + musicOffset;
	}

	bool AudioManager::isMusicInitialized() const
	{
		return mmw_audio_is_music_ready() != 0;
	}

	bool AudioManager::isMusicAtEnd() const
	{
		return mmw_audio_music_at_end() != 0;
	}

	void AudioManager::disposeMusic()
	{
		mmw_audio_dispose_music();
		musicBuffer.dispose();
	}

	void AudioManager::playOneShotSound(std::string_view name)
	{
		const int index = findSoundEffectIndex(name);
		if (index < 0)
			return;

		const std::string key = makeSoundEffectKey(name, soundEffectsProfileIndex);
		const int hold = (soundEffectsFlags[index] & SoundFlags::EXTENDABLE) != 0 ? 1 : 0;
		mmw_audio_play_se(key.c_str(), 0.0f, -1.0f, 0.0f, 1.0f, hold, soundEffectsVolumes[index]);
	}

	void AudioManager::playSoundEffect(std::string_view name, float start, float end, float currentTime)
	{
		const int index = findSoundEffectIndex(name);
		if (index < 0)
			return;

		// Same time base as the desktop engine: absolute chart time in seconds.
		const float absoluteStart = start + lastPlaybackTime;
		const float absoluteEnd = end > -1.0f ? end + lastPlaybackTime : -1.0f;
		const std::string key = makeSoundEffectKey(name, soundEffectsProfileIndex);
		const int hold = (soundEffectsFlags[index] & SoundFlags::EXTENDABLE) != 0 ? 1 : 0;

		mmw_audio_play_se(key.c_str(), absoluteStart, absoluteEnd, currentTime, playbackSpeed, hold, soundEffectsVolumes[index]);
	}

	void AudioManager::stopSoundEffects(bool all)
	{
		mmw_audio_stop_se(all ? 1 : 0);
	}

	bool AudioManager::isSoundPlaying(std::string_view) const { return false; }

	size_t AudioManager::getSoundEffectsProfileIndex() const { return soundEffectsProfileIndex; }
	void AudioManager::setSoundEffectsProfileIndex(size_t index) { soundEffectsProfileIndex = index; }

	float AudioManager::getLastPlaybackTime() const { return lastPlaybackTime; }
	void AudioManager::setLastPlaybackTime(float time) { lastPlaybackTime = time; }
}
