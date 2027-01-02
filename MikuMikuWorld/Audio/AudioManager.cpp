#include "../Application.h"
#include "../IO.h"
#include "../UI.h"

// We need to add the implementation defines BEFORE including miniaudio's header
#define MINIAUDIO_IMPLEMENTATION
#define DR_MP3_IMPLEMENTATION
#define DR_WAV_IMPLEMENTATION
#define DR_FLAC_IMPLEMENTATION
#include "AudioManager.h"
#include <execution>
#include <filesystem>
#include <algorithm>
#include <chrono>

#undef STB_VORBIS_HEADER_ONLY

namespace Audio
{
	namespace mmw = MikuMikuWorld;

	namespace
	{
		AudioManager* activeAudioManager = nullptr;

		bool isTimelineSound(UISound sound)
		{
			switch (sound)
			{
			case UISound::NoteChoice:
			case UISound::NoteSet:
			case UISound::NoteMove:
			case UISound::NoteExtend:
			case UISound::NoteShrink:
			case UISound::NoteDelete:
				return true;
			default:
				return false;
			}
		}

		int getUISoundPriority(UISound sound)
		{
			switch (sound)
			{
			case UISound::Open: return 3;
			case UISound::Close: return 2;
			default: return 1;
			}
		}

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

		std::string createTempWavPath()
		{
			static uint64_t counter = 0;
			std::error_code error;
			std::filesystem::path tempDirectory = std::filesystem::temp_directory_path(error);
			std::string base = (error || tempDirectory.empty()) ? std::string() : tempDirectory.u8string();
			if (base.empty())
				base = mmw::Application::getAppDir();
			if (!base.empty() && base.back() != '/' && base.back() != '\\')
				base.push_back('/');

			const uint64_t id = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) ^ (++counter * 0x9E3779B97F4A7C15ull);
			return base + "mmw_note_se_" + std::to_string(id) + ".wav";
		}
	}

	void requestUISound(UISound sound)
	{
		if (activeAudioManager)
			activeAudioManager->queueUISound(sound);
	}

	void flushUISounds()
	{
		if (activeAudioManager)
			activeAudioManager->flushQueuedUISound();
	}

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
		std::string err = "";
		ma_result result = MA_SUCCESS;

		try
		{
			result = ma_engine_init(nullptr, &engine);
			if (result != MA_SUCCESS)
			{
				err = "FATAL: Failed to start audio engine. Aborting.\n";
				throw(result);
			}

			result = ma_sound_group_init(&engine, maSoundFlagsDefault, nullptr, &musicGroup);
			if (result != MA_SUCCESS)
			{
				err = "FATAL: Failed to initialize music sound group. Aborting.\n";
				throw(result);
			}

			result = ma_sound_group_init(&engine, maSoundFlagsDefault, nullptr, &soundEffectsGroup);
			if (result != MA_SUCCESS)
			{
				err = "FATAL: Failed to initialize sound effects sound group. Aborting.\n";
				throw(result);
			}

			result = ma_sound_group_init(&engine, maSoundFlagsDefault, nullptr, &uiSoundGroup);
			if (result != MA_SUCCESS)
			{
				err = "FATAL: Failed to initialize UI sound group. Aborting.\n";
				throw(result);
			}
			uiSoundGroupInitialized = true;
		}
		catch (ma_result)
		{
			err.append(ma_result_description(result));
			IO::messageBox(APP_NAME, err, IO::MessageBoxButtons::Ok, IO::MessageBoxIcon::Error, mmw::Application::windowState.windowHandle);

			exit(result);
		}

		activeAudioManager = this;
		loadUISounds();
	}

	void AudioManager::loadUISounds()
	{
		for (auto& sound : uiSounds)
		{
			if (sound)
			{
				sound->dispose();
				sound.reset();
			}
		}

		struct UISoundFile
		{
			UISound sound;
			const char* name;
		};

		static constexpr UISoundFile uiSoundFiles[] =
		{
			{ UISound::Select, "select" },
			{ UISound::Open, "open" },
			{ UISound::Close, "close" },
			{ UISound::Slide, "slide" },
			{ UISound::NoteChoice, "SE_SCORE_NOTES_CHOICE" },
			{ UISound::NoteSet, "SE_SCORE_NOTES_SET" },
			{ UISound::NoteMove, "SE_SCORE_NOTES_MOVE" },
			{ UISound::NoteExtend, "SE_SCORE_NOTES_EXTEND_1" },
			{ UISound::NoteShrink, "SE_SCORE_NOTES_SHRINK_1" },
			{ UISound::NoteDelete, "SE_UI_LAYER_DELETE" }
		};

		const std::string directory = std::string(mmw::Application::getAppDir()) + "res/sound/ui/";
		for (const UISoundFile& uiSoundFile : uiSoundFiles)
		{
			const std::string filename = findSoundEffectFile(directory, uiSoundFile.name);
			if (filename.empty())
				continue;

			auto soundPool = std::make_unique<SoundPool>();
			soundPool->initialize(IO::formatString("ui_%s", uiSoundFile.name), filename, &engine, &uiSoundGroup, NONE);
			if (!soundPool->isValid())
			{
				soundPool->dispose();
				continue;
			}

			soundPool->setVolume(1.0f);
			uiSounds[static_cast<size_t>(uiSoundFile.sound)] = std::move(soundPool);
		}
	}

	void AudioManager::playUISound(UISound sound)
	{
		if (isTimelineSound(sound) ? !timelineSoundsEnabled : !uiSoundsEnabled)
			return;

		const size_t index = static_cast<size_t>(sound);
		if (index >= uiSounds.size() || !uiSounds[index] || !uiSounds[index]->isValid())
			return;

		if (sound == UISound::Slide)
		{
			// The slide sound is short. Limit it while the slider keeps changing so copies do not pile up.
			constexpr ma_uint64 minIntervalMs = 50;
			const ma_uint64 now = ma_engine_get_time_in_milliseconds(&engine);
			if (lastSlideSoundTimeMs != 0 && now >= lastSlideSoundTimeMs && now - lastSlideSoundTimeMs < minIntervalMs)
				return;
			lastSlideSoundTimeMs = now;
		}

		uiSounds[index]->play(0, -1);
	}

	void AudioManager::queueUISound(UISound sound)
	{
		if (sound == UISound::Count)
			return;

		if (isTimelineSound(sound) ? !timelineSoundsEnabled : !uiSoundsEnabled)
			return;

		if (pendingUISound == UISound::Count || getUISoundPriority(sound) > getUISoundPriority(pendingUISound))
			pendingUISound = sound;
	}

	void AudioManager::flushQueuedUISound()
	{
		if (pendingUISound == UISound::Count)
			return;

		const UISound sound = pendingUISound;
		pendingUISound = UISound::Count;
		playUISound(sound);
	}

	void AudioManager::startEngine()
	{
		ma_engine_start(&engine);
	}

	void AudioManager::stopEngine()
	{
		ma_engine_stop(&engine);
	}

	bool AudioManager::isEngineStarted() const
	{
		return ma_device_get_state(engine.pDevice) == ma_device_state_started;
	}

	void AudioManager::loadSoundEffects()
	{
		removeTempSoundFiles();
		for (auto& debugSound : debugSounds)
		{
			if (debugSound.initialized)
			{
				ma_sound_uninit(&debugSound.source);
				debugSound.initialized = false;
			}
		}
		debugSounds.clear();
		soundEffectsProfileNameList.clear();

		std::vector<std::pair<std::string, std::string>> profileDirectories;
		for (size_t index = 0; index < soundEffectsProfileCount; index++)
		{
			std::string path = IO::formatString("%s%s%02d/", mmw::Application::getAppDir().c_str(), "res/sound/", index + 1);
			profileDirectories.emplace_back(soundEffectsProfileNames[index], std::move(path));
		}

		// Each subfolder of custom/note_se/ is a custom SE profile. The folder name is the profile name.
		const std::string customRoot = std::string(mmw::Application::getAppDir()) + "custom/note_se/";
		std::error_code error;
#ifdef _WIN32
		const std::filesystem::path customRootPath(IO::mbToWideStr(customRoot));
#else
		const std::filesystem::path customRootPath(customRoot);
#endif
		std::filesystem::create_directories(customRootPath, error);

		std::vector<std::string> customFolderNames;
		if (std::filesystem::is_directory(customRootPath, error))
		{
			for (const auto& entry : std::filesystem::directory_iterator(customRootPath, std::filesystem::directory_options::skip_permission_denied, error))
			{
				std::error_code entryError;
				if (!entry.is_directory(entryError))
					continue;

				std::string folderName = entry.path().filename().u8string();
				if (!folderName.empty())
					customFolderNames.push_back(std::move(folderName));
			}
		}
		std::sort(customFolderNames.begin(), customFolderNames.end());
		for (const std::string& folderName : customFolderNames)
			profileDirectories.emplace_back(folderName, customRoot + folderName + "/");

		for (size_t profileIndex = 0; profileIndex < profileDirectories.size(); profileIndex++)
		{
			SoundEffectProfile profile{};
			profile.name = profileDirectories[profileIndex].first;
			profile.path = profileDirectories[profileIndex].second;

			for (size_t i = 0; i < soundEffectsCount; ++i)
			{
				const std::string_view seName = mmw::SE_NAMES[i];
				const std::string filename = findSoundEffectFile(profile.path, seName);
				if (filename.empty())
					continue;

				std::string name = profileIndex < soundEffectsProfileCount
					? IO::formatString("%s_%02d", mmw::SE_NAMES[i], profileIndex + 1)
					: IO::formatString("%s/%s", profile.name.c_str(), mmw::SE_NAMES[i]);

				auto createPool = [&](const std::string& path) -> std::unique_ptr<SoundPool>
				{
					auto soundPool = std::make_unique<SoundPool>();
					soundPool->initialize(name, path, &engine, &soundEffectsGroup, soundEffectsFlags[i]);
					if (!soundPool->isValid())
					{
						soundPool->dispose();
						return nullptr;
					}
					return soundPool;
				};

				std::string extension = IO::File::getFileExtension(filename);
				std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

				std::string loadFilename = filename;
				std::unique_ptr<SoundPool> soundPool = isSupportedFileFormat(extension) ? createPool(loadFilename) : nullptr;

				// Other formats (for example m4a) are decoded with FFmpeg and stored as a temporary WAV file.
				if (!soundPool)
				{
					SoundBuffer buffer{};
					if (decodeAudioFile(filename, buffer).isOk() && buffer.isValid())
					{
						std::string tempFilename = createTempWavPath();
						if (writeWavFile(tempFilename, buffer))
						{
							tempSoundFiles.push_back(tempFilename);
							loadFilename = tempFilename;
							soundPool = createPool(loadFilename);
						}
						buffer.dispose();
					}
				}

				if (!soundPool)
					continue;

				soundPool->setVolume(soundEffectsVolumes[i]);
				profile.pool.emplace(seName, std::move(soundPool));

				debugSounds.emplace_back();
				SoundInstance& debugSound = debugSounds.back();
#ifdef _WIN32
				ma_result debugResult = ma_sound_init_from_file_w(&engine, IO::mbToWideStr(loadFilename).c_str(), maSoundFlagsDecode, &soundEffectsGroup, nullptr, &debugSound.source);
#else
				ma_result debugResult = ma_sound_init_from_file(&engine, loadFilename.c_str(), maSoundFlagsDecode, &soundEffectsGroup, nullptr, &debugSound.source);
#endif
				if (debugResult == MA_SUCCESS)
				{
					debugSound.initialized = true;
					debugSound.name = name;
				}
				else
				{
					debugSounds.pop_back();
				}
			}

			auto adjustLoop = [&](const char* seName)
			{
				auto it = profile.pool.find(seName);
				if (it == profile.pool.end())
					return;

				const ma_uint64 duration = it->second->getDurationInFrames();
				if (duration > holdSoundEffectLoopMargin * 2)
					it->second->setLoopTime(holdSoundEffectLoopMargin, duration - holdSoundEffectLoopMargin);
				else if (duration > 0)
					it->second->setLoopTime(0, duration);
			};

			// Adjust hold SE loop times for gapless playback
			adjustLoop(mmw::SE_CONNECT);
			adjustLoop(mmw::SE_CRITICAL_CONNECT);

			soundEffectsProfileNameList.push_back(profile.name);
			sounds.push_back(std::move(profile));
		}

		if (soundEffectsProfileIndex >= sounds.size())
			soundEffectsProfileIndex = 0;

		const std::string skillSoundPath = std::string(mmw::Application::getAppDir()) + "res/sound/" + skillSoundFileName;
		skillSound.initialize("se_live_skill", skillSoundPath, &engine, &soundEffectsGroup, NONE);
		skillSound.setVolume(skillSoundEffectVolume);
	}

	void AudioManager::uninitializeAudioEngine()
	{
		disposeMusic();
		skillSound.dispose();
		for (auto& debugSound : debugSounds)
		{
			if (debugSound.initialized)
			{
				ma_sound_uninit(&debugSound.source);
				debugSound.initialized = false;
			}
		}
		debugSounds.clear();
		for (auto& sound : uiSounds)
		{
			if (sound)
			{
				sound->dispose();
				sound.reset();
			}
		}
		pendingUISound = UISound::Count;
		if (uiSoundGroupInitialized)
		{
			ma_sound_group_uninit(&uiSoundGroup);
			uiSoundGroupInitialized = false;
		}
		if (activeAudioManager == this)
			activeAudioManager = nullptr;

		for (auto& profile : sounds)
		{
			for (auto& [name, sound] : profile.pool)
				sound->dispose();

			profile.pool.clear();
		}
		sounds.clear();
		soundEffectsProfileNameList.clear();

		ma_engine_uninit(&engine);
		removeTempSoundFiles();
	}

	void AudioManager::removeTempSoundFiles()
	{
		for (const std::string& path : tempSoundFiles)
		{
			std::error_code error;
#ifdef _WIN32
			std::filesystem::remove(IO::mbToWideStr(path), error);
#else
			std::filesystem::remove(path, error);
#endif
		}
		tempSoundFiles.clear();
	}

	mmw::Result AudioManager::loadMusic(const std::string& filename)
	{
		disposeMusic();
		mmw::Result result = decodeAudioFile(filename, musicBuffer);
		if (result.isOk())
		{
			// We want to always enable pitch here for miniaudio's resampler to work with playback speed
			ma_sound_init_from_data_source(&engine, &musicBuffer.buffer, MA_SOUND_FLAG_NO_SPATIALIZATION, &musicGroup, &music);

			// Sync
			setPlaybackSpeed(playbackSpeed, 0);
		}

		return result;
	}

	void AudioManager::playMusic(float currentTime)
	{
		ma_uint64 length{};
		ma_sound_get_length_in_pcm_frames(&music, &length);

		// Negative time means the sound is midways
		float time = musicOffset - currentTime;

		// Starting past the music end
		if (time * musicBuffer.sampleRate * -1 > length)
			return;

		ma_sound_set_start_time_in_milliseconds(&music, std::max(0.0f, time * 1000));
		ma_sound_start(&music);
	}

	void AudioManager::stopMusic()
	{
		ma_sound_stop(&music);
	}

	void AudioManager::setMusicOffset(float currentTime, float offset)
	{
		musicOffset = offset / 1000.0f;
		float seekTime = currentTime - musicOffset;
		ma_sound_seek_to_pcm_frame(&music, seekTime * musicBuffer.sampleRate);

		float start = getAudioEngineAbsoluteTime() + musicOffset - currentTime;
		ma_sound_set_start_time_in_milliseconds(&music, std::max(0.0f, start * 1000));
	}

	float AudioManager::getMusicPosition()
	{
		float cursor{};
		ma_sound_get_cursor_in_seconds(&music, &cursor);

		return cursor;
	}

	float AudioManager::getMusicLength()
	{
		float length{};
		ma_sound_get_length_in_seconds(&music, &length);

		return length;
	}

	void AudioManager::disposeMusic()
	{
		if (musicBuffer.isValid())
		{
			ma_sound_stop(&music);
			ma_sound_uninit(&music);
			musicBuffer.dispose();
		}
	}

	void AudioManager::seekMusic(float time)
	{
		ma_uint64 seekFrame = (time - musicOffset) * musicBuffer.sampleRate;
		ma_sound_seek_to_pcm_frame(&music, seekFrame);

		ma_uint64 length{};
		ma_result lengthResult = ma_sound_get_length_in_pcm_frames(&music, &length);
		if (lengthResult != MA_SUCCESS)
			return;

		if (seekFrame > length)
		{
			// Seeking beyond the sound's length
			music.atEnd = true;
		}
		else if (ma_sound_at_end(&music) && seekFrame < length)
		{
			// Sound reached the end but sought to an earlier frame
			music.atEnd = false;
		}
	}

	float AudioManager::getMasterVolume() const
	{
		return masterVolume;
	}

	void AudioManager::setMasterVolume(float volume)
	{
		masterVolume = volume;
		ma_engine_set_volume(&engine, volume);
	}

	float AudioManager::getMusicVolume() const
	{
		return musicVolume;
	}

	void AudioManager::setMusicVolume(float volume)
	{
		musicVolume = volume;
		ma_sound_group_set_volume(&musicGroup, volume);
	}

	float AudioManager::getSoundEffectsVolume() const
	{
		return soundEffectsVolume;
	}

	void AudioManager::setSoundEffectsVolume(float volume)
	{
		soundEffectsVolume = volume;
		ma_sound_group_set_volume(&soundEffectsGroup, soundEffectsVolume * scoreSoundEffectsVolume);
	}

	float AudioManager::getScoreSoundEffectsVolume() const
	{
		return scoreSoundEffectsVolume;
	}

	void AudioManager::setScoreSoundEffectsVolume(float volume)
	{
		scoreSoundEffectsVolume = volume;
		ma_sound_group_set_volume(&soundEffectsGroup, soundEffectsVolume * scoreSoundEffectsVolume);
	}

	void AudioManager::setUISoundsEnabled(bool enabled)
	{
		uiSoundsEnabled = enabled;
		if (enabled)
			return;

		if (pendingUISound != UISound::Count && !isTimelineSound(pendingUISound))
			pendingUISound = UISound::Count;

		for (size_t i = 0; i < uiSounds.size(); ++i)
		{
			const UISound sound = static_cast<UISound>(i);
			if (uiSounds[i] && !isTimelineSound(sound))
				uiSounds[i]->stopAll();
		}
	}

	bool AudioManager::isUISoundsEnabled() const
	{
		return uiSoundsEnabled;
	}

	void AudioManager::setTimelineSoundsEnabled(bool enabled)
	{
		timelineSoundsEnabled = enabled;
		if (enabled)
			return;

		if (pendingUISound != UISound::Count && isTimelineSound(pendingUISound))
			pendingUISound = UISound::Count;

		for (size_t i = 0; i < uiSounds.size(); ++i)
		{
			const UISound sound = static_cast<UISound>(i);
			if (uiSounds[i] && isTimelineSound(sound))
				uiSounds[i]->stopAll();
		}
	}

	bool AudioManager::isTimelineSoundsEnabled() const
	{
		return timelineSoundsEnabled;
	}

	float AudioManager::getPlaybackSpeed() const
	{
		return playbackSpeed;
	}

	void AudioManager::setPlaybackSpeed(float speed, float currentTime)
	{
		const ma_uint32 speedAdjustedSampleRate = static_cast<ma_uint32>(speed * musicBuffer.sampleRate);
		musicBuffer.effectiveSampleRate = speedAdjustedSampleRate;
		music.engineNode.sampleRate = speedAdjustedSampleRate;

		ma_uint32 sampleRateIn = speedAdjustedSampleRate;
		ma_uint32 sampleRateOut = engine.sampleRate;
		ma_uint32 gcf = mmw::gcf(sampleRateIn, sampleRateOut);
		sampleRateIn /= gcf;
		sampleRateOut /= gcf;

		ma_linear_resampler& resampler = music.engineNode.resampler;
		resampler.lpf.sampleRate = std::max(sampleRateIn, sampleRateOut);
		resampler.inAdvanceInt = sampleRateIn / sampleRateOut;
		resampler.inAdvanceFrac = sampleRateIn % sampleRateOut;
		resampler.config.sampleRateIn = sampleRateIn;
		resampler.config.sampleRateOut = sampleRateOut;

		// Adjust timing of extendable sounds
		if (soundEffectsProfileIndex >= sounds.size())
		{
			playbackSpeed = speed;
			return;
		}

		for (auto& [name, sound] : sounds[soundEffectsProfileIndex].pool)
		{
			if ((sound->flags & EXTENDABLE) != 0)
			{
				for (auto& instance : sound->pool)
				{
					if (instance.isPlaying())
						instance.extendDuration(currentTime, instance.absoluteEnd, speed);
				}
			}
		}

		playbackSpeed = speed;
	}

	void AudioManager::playOneShotSound(std::string_view name)
	{
		if (soundEffectsProfileIndex >= sounds.size())
			return;

		if (sounds[soundEffectsProfileIndex].pool.find(name) == sounds[soundEffectsProfileIndex].pool.end())
			return;

		sounds[soundEffectsProfileIndex].pool.at(name)->play(0, -1);
	}

	void AudioManager::playSoundEffect(std::string_view name, float start, float end, float currentTime)
	{
		if (soundEffectsProfileIndex >= sounds.size())
			return;

		if (sounds[soundEffectsProfileIndex].pool.find(name) == sounds[soundEffectsProfileIndex].pool.end())
			return;

		SoundPool* soundPool = sounds[soundEffectsProfileIndex].pool.at(name).get();
		const float absoluteStart = start + lastPlaybackTime;
		const float absoluteEnd = end + lastPlaybackTime;
		const int poolIndex = soundPool->getCurrentIndex();

		if (soundPool->flags & SoundFlags::EXTENDABLE)
		{
			// We want to re-use the currently playing instance
			SoundInstance& currentInstance = soundPool->pool[poolIndex];

			// If the start time is immediate, the source's time is effectively 0 and the sound isn't marked playing yet
			const bool isCurrentInstancePlaying = ma_sound_is_playing(&currentInstance.source) ||
				(absoluteStart == currentInstance.absoluteStart && currentInstance.lastStartTime != 0.0f);

			const bool isNewSoundWithinOldRange =
				mmw::isWithinRange(absoluteStart, currentInstance.absoluteStart, currentInstance.absoluteEnd) &&
				mmw::isWithinRange(absoluteEnd, currentInstance.absoluteStart, currentInstance.absoluteEnd);

			if (isNewSoundWithinOldRange && isCurrentInstancePlaying)
				return;

			if (isCurrentInstancePlaying && absoluteEnd > currentInstance.absoluteEnd)
			{
				currentInstance.extendDuration(currentTime, absoluteEnd, playbackSpeed);
				return;
			}
		}

		const float scaledEnd = ((absoluteEnd - absoluteStart) / playbackSpeed) + getAudioEngineAbsoluteTime();

		soundPool->pool[poolIndex].absoluteStart = absoluteStart;
		soundPool->pool[poolIndex].absoluteEnd = absoluteEnd;
		soundPool->play(start, end == -1 ? end : scaledEnd);
	}

	void AudioManager::playSkillSound(float start)
	{
		skillSound.play(start, -1);
	}

	void AudioManager::stopSoundEffects(bool all)
	{
		if (all)
		{
			for (auto& profile : sounds)
				for (auto& [se, sound] : profile.pool)
					sound->stopAll();
			skillSound.stopAll();
		}
		else
		{
			if (soundEffectsProfileIndex < sounds.size())
			{
				auto& pool = sounds[soundEffectsProfileIndex].pool;
				auto stopSE = [&](const char* seName)
				{
					auto it = pool.find(seName);
					if (it != pool.end())
						it->second->stopAll();
				};
				stopSE(mmw::SE_CONNECT);
				stopSE(mmw::SE_CRITICAL_CONNECT);
			}

			// Also stop any scheduled sounds
			for (auto& profile : sounds)
			{
				for (auto& [se, sound] : profile.pool)
				{
					for (auto& instance : sound->pool)
					{
						ma_uint64 cursor{};
						ma_sound_get_cursor_in_pcm_frames(&instance.source, &cursor);
						if (cursor <= 0)
							ma_sound_stop(&instance.source);
					}
				}
			}

			// Also stop scheduled skill activation sounds that have not started yet
			for (auto& instance : skillSound.pool)
			{
				ma_uint64 cursor{};
				ma_sound_get_cursor_in_pcm_frames(&instance.source, &cursor);
				if (cursor <= 0)
					ma_sound_stop(&instance.source);
			}
		}
	}

	uint32_t AudioManager::getDeviceChannelCount() const
	{
		return engine.pDevice->playback.channels;
	}

	float AudioManager::getDeviceLatency() const
	{
		return engine.pDevice->playback.internalPeriodSizeInFrames / static_cast<float>(engine.pDevice->playback.internalSampleRate);
	}

	uint32_t AudioManager::getDeviceSampleRate() const
	{
		return engine.pDevice->playback.internalSampleRate;
	}

	float AudioManager::getAudioEngineAbsoluteTime() const
	{
		return static_cast<float>(ma_engine_get_time_in_milliseconds(&engine)) / 1000.0f;
	}

	float AudioManager::getMusicOffset() const
	{
		return musicOffset;
	}

	float AudioManager::getMusicEndTime() const
	{
		if (!isMusicInitialized())
			return 0.0f;

		float length = 0.0f;
		ma_data_source_get_length_in_seconds(music.pDataSource, &length);

		return length + musicOffset;
	}

	void AudioManager::syncAudioEngineTimer()
	{
		ma_engine_set_time(&engine, 0);
	}

	bool AudioManager::isMusicInitialized() const
	{
		return musicBuffer.isValid();
	}

	bool AudioManager::isMusicAtEnd() const
	{
		return ma_sound_at_end(&music);
	}

	bool AudioManager::isSoundPlaying(std::string_view name) const
	{
		if (soundEffectsProfileIndex >= sounds.size())
			return false;

		if (sounds[soundEffectsProfileIndex].pool.find(name) == sounds[soundEffectsProfileIndex].pool.end())
			return false;

		return sounds[soundEffectsProfileIndex].pool.at(name)->isAnyPlaying();
	}

	size_t AudioManager::getSoundEffectsProfileIndex() const
	{
		return soundEffectsProfileIndex;
	}

	void AudioManager::setSoundEffectsProfileIndex(size_t index)
	{
		soundEffectsProfileIndex = index < sounds.size() ? index : 0;
	}

	size_t AudioManager::getSoundEffectsProfileCount() const
	{
		return sounds.size();
	}

	const std::vector<std::string>& AudioManager::getSoundEffectsProfileNames() const
	{
		return soundEffectsProfileNameList;
	}

	const std::string& AudioManager::getSoundEffectsProfilePath(size_t index) const
	{
		static const std::string empty;
		return index < sounds.size() ? sounds[index].path : empty;
	}

	float AudioManager::getLastPlaybackTime() const
	{
		return lastPlaybackTime;
	}

	void AudioManager::setLastPlaybackTime(float time)
	{
		lastPlaybackTime = time;
	}
}
