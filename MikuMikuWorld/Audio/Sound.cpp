#include "../IO.h"
#include "../File.h"
#include "../Math.h"
#include "../Stopwatch.h"

#define MINIAUDIO_IMPLEMENTATION
#include "Sound.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

#if __has_include(<libavcodec/avcodec.h>) && __has_include(<libavformat/avformat.h>) && \
	__has_include(<libavutil/channel_layout.h>) && __has_include(<libavutil/error.h>) && \
	__has_include(<libavutil/frame.h>) && __has_include(<libavutil/samplefmt.h>)
#define MMW_AUDIO_HAS_FFMPEG 1
extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/samplefmt.h>
}
#else
#define MMW_AUDIO_HAS_FFMPEG 0
#endif

namespace Audio
{
	namespace mmw = MikuMikuWorld;

	namespace
	{
		bool equalsIgnoreCase(std::string_view a, std::string_view b)
		{
			if (a.size() != b.size())
				return false;

			for (size_t i = 0; i < a.size(); ++i)
			{
				if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
					return false;
			}

			return true;
		}

		std::string toLowerCopy(std::string str)
		{
			std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return str;
		}

#if MMW_AUDIO_HAS_FFMPEG
		bool appendFrameSamples(const AVFrame* frame, int channelCount, std::vector<int16_t>& samples)
		{
			const AVSampleFormat format = static_cast<AVSampleFormat>(frame->format);
			if (av_get_bytes_per_sample(format) <= 0)
				return false;

			const bool planar = av_sample_fmt_is_planar(format) != 0;
			const int frameSamples = frame->nb_samples;
			const size_t base = samples.size();
			samples.resize(base + static_cast<size_t>(frameSamples) * channelCount);
			int16_t* output = samples.data() + base;

			auto readSample = [&](int channel, int index) -> double
			{
				const uint8_t* plane = frame->extended_data[planar ? channel : 0];
				const size_t sampleIndex = planar ? static_cast<size_t>(index) : static_cast<size_t>(index) * channelCount + channel;

				switch (format)
				{
				case AV_SAMPLE_FMT_U8:
				case AV_SAMPLE_FMT_U8P:
					return (static_cast<int>(plane[sampleIndex]) - 128) / 128.0;
				case AV_SAMPLE_FMT_S16:
				case AV_SAMPLE_FMT_S16P:
					return reinterpret_cast<const int16_t*>(plane)[sampleIndex] / 32768.0;
				case AV_SAMPLE_FMT_S32:
				case AV_SAMPLE_FMT_S32P:
					return reinterpret_cast<const int32_t*>(plane)[sampleIndex] / 2147483648.0;
				case AV_SAMPLE_FMT_S64:
				case AV_SAMPLE_FMT_S64P:
					return static_cast<double>(reinterpret_cast<const int64_t*>(plane)[sampleIndex]) / 9223372036854775808.0;
				case AV_SAMPLE_FMT_FLT:
				case AV_SAMPLE_FMT_FLTP:
					return reinterpret_cast<const float*>(plane)[sampleIndex];
				case AV_SAMPLE_FMT_DBL:
				case AV_SAMPLE_FMT_DBLP:
					return reinterpret_cast<const double*>(plane)[sampleIndex];
				default:
					return 0.0;
				}
			};

			for (int i = 0; i < frameSamples; ++i)
			{
				for (int channel = 0; channel < channelCount; ++channel)
				{
					const double value = std::clamp(readSample(channel, i) * 32767.0, -32768.0, 32767.0);
					output[static_cast<size_t>(i) * channelCount + channel] = static_cast<int16_t>(std::lround(value));
				}
			}

			return true;
		}

		bool decodeAudioFileWithFFmpeg(const std::string& filename, const std::string& nameWithoutExtension, SoundBuffer& sound)
		{
			AVFormatContext* format = nullptr;
			if (avformat_open_input(&format, filename.c_str(), nullptr, nullptr) < 0)
				return false;

			bool success = false;
			AVCodecContext* codec = nullptr;
			AVPacket* packet = nullptr;
			AVFrame* frame = nullptr;

			do
			{
				if (avformat_find_stream_info(format, nullptr) < 0)
					break;

				const AVCodec* decoder = nullptr;
				const int streamIndex = av_find_best_stream(format, AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
				if (streamIndex < 0 || !decoder)
					break;

				codec = avcodec_alloc_context3(decoder);
				if (!codec || avcodec_parameters_to_context(codec, format->streams[streamIndex]->codecpar) < 0)
					break;

				if (avcodec_open2(codec, decoder, nullptr) < 0)
					break;

				const int channels = codec->ch_layout.nb_channels;
				const int sampleRate = codec->sample_rate;
				if (channels <= 0 || sampleRate <= 0)
					break;

				packet = av_packet_alloc();
				frame = av_frame_alloc();
				if (!packet || !frame)
					break;

				std::vector<int16_t> samples;
				bool decodeOk = true;

				auto receiveFrames = [&]()
				{
					while (decodeOk)
					{
						const int result = avcodec_receive_frame(codec, frame);
						if (result == AVERROR(EAGAIN) || result == AVERROR_EOF)
							break;
						if (result < 0)
						{
							decodeOk = false;
							break;
						}

						if (!appendFrameSamples(frame, channels, samples))
							decodeOk = false;
						av_frame_unref(frame);
					}
				};

				while (decodeOk)
				{
					const int readResult = av_read_frame(format, packet);
					if (readResult < 0)
						break;

					if (packet->stream_index == streamIndex)
					{
						const int sendResult = avcodec_send_packet(codec, packet);
						if (sendResult == 0)
							receiveFrames();
						else if (sendResult != AVERROR(EAGAIN))
							decodeOk = false;
					}
					av_packet_unref(packet);
				}

				if (decodeOk && avcodec_send_packet(codec, nullptr) == 0)
					receiveFrames();

				if (decodeOk && !samples.empty())
				{
					const size_t totalSamples = samples.size();
					int16_t* pcm = new int16_t[totalSamples];
					std::memcpy(pcm, samples.data(), totalSamples * sizeof(int16_t));
					sound.initialize(nameWithoutExtension, static_cast<ma_uint32>(sampleRate), static_cast<ma_uint32>(channels), totalSamples / channels, pcm);
					success = true;
				}
			} while (false);

			av_frame_free(&frame);
			av_packet_free(&packet);
			avcodec_free_context(&codec);
			avformat_close_input(&format);
			return success;
		}
#endif
	}

	void SoundBuffer::initialize(const std::string& name, ma_uint32 sampleRate, ma_uint32 channelCount, ma_uint64 frameCount, int16_t* samples)
	{
		this->name = name;
		this->sampleFormat = ma_format_s16;
		this->channelCount = channelCount;
		this->frameCount = frameCount;
		this->sampleRate = sampleRate;
		this->samples = std::unique_ptr<int16_t[]>(samples);
		this->effectiveSampleRate = sampleRate;

		ma_audio_buffer_config bufferConfig = ma_audio_buffer_config_init(this->sampleFormat, channelCount, frameCount, this->samples.get(), nullptr);
		bufferConfig.sampleRate = sampleRate;
		ma_audio_buffer_init(&bufferConfig, &buffer);
	}

	void SoundBuffer::dispose()
	{
		name.clear();
		ma_audio_buffer_uninit(&buffer);
		samples.reset();

		sampleFormat	= ma_format_unknown;
		sampleRate		= 0;
		channelCount	= 0;
		frameCount		= 0;
		effectiveSampleRate = 0;
	}

	mmw::Result decodeAudioFile(std::string filename, SoundBuffer& sound)
	{
		if (!IO::File::exists(filename))
			return mmw::Result(mmw::ResultStatus::Error, "File not found");

		std::string fileExtension = toLowerCopy(IO::File::getFileExtension(filename));
		std::string nameWithoutExtension = IO::File::getFilenameWithoutExtension(filename);

		bool decoded = false;
		if (isSupportedFileFormat(fileExtension))
		{
			IO::File f(filename, IO::FileMode::ReadBinary);
			std::vector<uint8_t> bytes = f.readAllBytes();
			f.close();

			if (fileExtension == ".mp3")
			{
				ma_dr_mp3_config mp3Config{};
				uint64_t frameCount{};
				int16_t* samples = ma_dr_mp3_open_memory_and_read_pcm_frames_s16(bytes.data(), bytes.size(), &mp3Config, &frameCount, nullptr);
				if (samples != nullptr)
				{
					sound.initialize(nameWithoutExtension, mp3Config.sampleRate, mp3Config.channels, frameCount, samples);
					decoded = true;
				}
			}
			else if (fileExtension == ".wav")
			{
				uint32_t channels{};
				uint32_t sampleRate{};
				uint64_t frameCount{};
				int16_t* samples = ma_dr_wav_open_memory_and_read_pcm_frames_s16(bytes.data(), bytes.size(), &channels, &sampleRate, &frameCount, nullptr);
				if (samples != nullptr)
				{
					sound.initialize(nameWithoutExtension, sampleRate, channels, frameCount, samples);
					decoded = true;
				}
			}
			else if (fileExtension == ".flac")
			{
				uint32_t channels{};
				uint32_t sampleRate{};
				uint64_t frameCount{};
				int16_t* samples = ma_dr_flac_open_memory_and_read_pcm_frames_s16(bytes.data(), bytes.size(), &channels, &sampleRate, &frameCount, nullptr);
				if (samples != nullptr)
				{
					sound.initialize(nameWithoutExtension, sampleRate, channels, frameCount, samples);
					decoded = true;
				}
			}
			else if (fileExtension == ".ogg")
			{
				int32_t channels{};
				int32_t sampleRate{};
				int16_t* samples = nullptr;
				int32_t frameCount = stb_vorbis_decode_memory(bytes.data(), bytes.size(), &channels, &sampleRate, &samples);
				if (samples != nullptr)
				{
					sound.initialize(nameWithoutExtension, sampleRate, channels, frameCount, samples);
					decoded = true;
				}
			}
		}

#if MMW_AUDIO_HAS_FFMPEG
		if (!decoded)
			decoded = decodeAudioFileWithFFmpeg(filename, nameWithoutExtension, sound);
#endif

		return decoded ? mmw::Result::Ok() : mmw::Result(mmw::ResultStatus::Error, "Unsupported file format or failed to decode");
	}

	bool isSupportedFileFormat(const std::string_view& fileExtension)
	{
		return std::find(supportedFileFormats.begin(), supportedFileFormats.end(), fileExtension) != supportedFileFormats.end();
	}

	std::string findSoundEffectFile(const std::string& directory, std::string_view soundName)
	{
		if (directory.empty())
			return {};

#ifdef _WIN32
		const std::filesystem::path directoryPath(IO::mbToWideStr(directory));
#else
		const std::filesystem::path directoryPath(directory);
#endif
		std::error_code error;
		if (!std::filesystem::is_directory(directoryPath, error))
			return {};

		auto extensionRank = [](const std::string& extension) -> int
		{
			for (size_t i = 0; i < supportedFileFormats.size(); ++i)
			{
				if (extension == supportedFileFormats[i])
					return static_cast<int>(i);
			}
			return static_cast<int>(supportedFileFormats.size());
		};

		std::string bestFilename;
		int bestRank = 0;
		for (const auto& entry : std::filesystem::directory_iterator(directoryPath, std::filesystem::directory_options::skip_permission_denied, error))
		{
			std::error_code entryError;
			if (!entry.is_regular_file(entryError))
				continue;

			const std::filesystem::path filePath = entry.path();
			if (!equalsIgnoreCase(filePath.stem().u8string(), soundName))
				continue;

			const std::string extension = toLowerCopy(filePath.extension().u8string());
			if (extension.size() <= 1)
				continue;

			const int rank = extensionRank(extension);
			const std::string filename = directory + filePath.filename().u8string();
			if (bestFilename.empty() || rank < bestRank || (rank == bestRank && filename < bestFilename))
			{
				bestFilename = filename;
				bestRank = rank;
			}
		}

		return bestFilename;
	}

	bool writeWavFile(const std::string& filename, const SoundBuffer& sound)
	{
		if (!sound.isValid() || sound.sampleFormat != ma_format_s16 || sound.channelCount == 0 || sound.sampleRate == 0)
			return false;

		const uint64_t dataSize64 = sound.frameCount * sound.channelCount * sizeof(int16_t);
		if (dataSize64 > 0xFFFFFFFFull)
			return false;
		const uint32_t dataSize = static_cast<uint32_t>(dataSize64);
		const uint16_t channels = static_cast<uint16_t>(sound.channelCount);
		const uint16_t bitsPerSample = 16;
		const uint32_t byteRate = sound.sampleRate * channels * (bitsPerSample / 8);
		const uint16_t blockAlign = static_cast<uint16_t>(channels * (bitsPerSample / 8));

#ifdef _WIN32
		std::ofstream file(IO::mbToWideStr(filename), std::ios::binary | std::ios::trunc);
#else
		std::ofstream file(filename, std::ios::binary | std::ios::trunc);
#endif
		if (!file.is_open())
			return false;

		auto writeU16 = [&](uint16_t value) { file.write(reinterpret_cast<const char*>(&value), sizeof(value)); };
		auto writeU32 = [&](uint32_t value) { file.write(reinterpret_cast<const char*>(&value), sizeof(value)); };

		file.write("RIFF", 4);
		writeU32(36 + dataSize);
		file.write("WAVE", 4);
		file.write("fmt ", 4);
		writeU32(16);
		writeU16(1);
		writeU16(channels);
		writeU32(sound.sampleRate);
		writeU32(byteRate);
		writeU16(blockAlign);
		writeU16(bitsPerSample);
		file.write("data", 4);
		writeU32(dataSize);
		file.write(reinterpret_cast<const char*>(sound.samples.get()), dataSize);
		return file.good();
	}

	ma_uint64 SoundPool::getDurationInFrames() const
	{
		ma_uint64 length{};
		ma_data_source_get_length_in_pcm_frames(pool[0].source.pDataSource, &length);

		return length;
	}

	float SoundPool::getDurationInSeconds() const
	{
		float length{};
		ma_data_source_get_length_in_seconds(pool[0].source.pDataSource, &length);

		return length;
	}

	void SoundPool::setLoopTime(ma_uint64 startFrames, ma_uint64 endFrames)
	{
		for (auto& instance : pool)
			ma_data_source_set_loop_point_in_pcm_frames(instance.source.pDataSource, startFrames, endFrames);
	}

	bool SoundPool::isLooping() const
	{
		return flags & SoundFlags::LOOP;
	}

	void SoundPool::setVolume(float volume)
	{
		for (auto& instance : pool)
			ma_sound_set_volume(&instance.source, volume);
	}

	float SoundPool::getVolume() const
	{
		return ma_sound_get_volume(&pool[0].source);
	}

	void SoundPool::initialize(const std::string& path, ma_engine* engine, ma_sound_group* group, SoundFlags flags)
	{
		this->flags = flags;
		currentIndex = 0;
		initialized = false;
#ifdef _WIN32
		std::wstring wPath = IO::mbToWideStr(path);
#endif
		for (size_t i = 0; i < pool.size(); i++)
		{
#ifdef _WIN32
			ma_result result = ma_sound_init_from_file_w(engine, wPath.c_str(), maSoundFlagsDecode, group, NULL, &pool[i].source);
#else
			ma_result result = ma_sound_init_from_file(engine, path.c_str(), maSoundFlagsDecode, group, NULL, &pool[i].source);
#endif
			if (result != MA_SUCCESS)
			{
				for (size_t j = 0; j < i; j++)
				{
					ma_sound_uninit(&pool[j].source);
					pool[j].initialized = false;
				}
				return;
			}

			pool[i].initialized = true;
			if (flags & SoundFlags::LOOP)
				ma_sound_set_looping(&pool[i].source, true);
		}

		initialized = true;
	}

	void SoundPool::initialize(const std::string& name, const std::string& path, ma_engine* engine, ma_sound_group* group, SoundFlags flags)
	{
		this->name = name;
		initialize(path, engine, group, flags);
	}

	void SoundPool::initialize(SoundBuffer& sound, ma_engine* engine, ma_sound_group* group, SoundFlags flags)
	{
		this->flags = flags;
		currentIndex = 0;
		initialized = false;
		for (size_t i = 0; i < pool.size(); i++)
		{
			ma_result result = ma_sound_init_from_data_source(engine, &sound.buffer, maSoundFlagsDefault, group, &pool[i].source);
			if (result != MA_SUCCESS)
			{
				for (size_t j = 0; j < i; j++)
				{
					ma_sound_uninit(&pool[j].source);
					pool[j].initialized = false;
				}
				return;
			}

			pool[i].initialized = true;
			if (flags & SoundFlags::LOOP)
				ma_sound_set_looping(&pool[i].source, true);
		}

		initialized = true;
	}

	void SoundPool::dispose()
	{
		for (auto& instance : pool)
		{
			if (instance.initialized)
			{
				ma_sound_uninit(&instance.source);
				instance.initialized = false;
			}
		}

		initialized = false;
	}

	void SoundPool::extendInstanceDuration(SoundInstance& instance, float newEndTime)
	{
		ma_sound_set_stop_time_in_milliseconds(&instance.source, newEndTime * 1000);
		instance.lastEndTime = newEndTime;
	}

	void SoundPool::play(float start, float end)
	{
		SoundInstance& instance = pool[currentIndex];

		instance.seek(0);
		ma_sound_set_start_time_in_milliseconds(&instance.source, start * 1000);
		
		if (end > -1)
			ma_sound_set_stop_time_in_milliseconds(&instance.source, end * 1000);

		instance.play();
		instance.lastStartTime = start;
		instance.lastEndTime = end;

		if ((flags & SoundFlags::EXTENDABLE) == 0)
			currentIndex = ++currentIndex % pool.size();
	}

	void SoundPool::stopAll()
	{
		for (auto& instance : pool)
		{
			instance.stop();
			instance.lastStartTime = 0;
			instance.lastEndTime = 0;
		}
	}

	bool SoundPool::isPlaying(const SoundInstance& soundInstance) const
	{
		return soundInstance.isPlaying();
	}

	bool SoundPool::isAnyPlaying() const
	{
		return std::any_of(pool.begin(), pool.end(), [this](const SoundInstance& a) { return isPlaying(a); });
	}
}
