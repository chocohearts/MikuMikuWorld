#include "PreviewExporter.h"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <limits>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>

#if __has_include(<libavcodec/avcodec.h>) && __has_include(<libavformat/avformat.h>) && \
	__has_include(<libavutil/channel_layout.h>) && __has_include(<libavutil/opt.h>) && \
	__has_include(<libswscale/swscale.h>)
#define MMW_HAS_FFMPEG 1
extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/opt.h>
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}
#else
#define MMW_HAS_FFMPEG 0
#endif

namespace MikuMikuWorld
{
	namespace
	{
		constexpr int OUTPUT_AUDIO_SAMPLE_RATE = 48000;
		constexpr int OUTPUT_AUDIO_CHANNELS = 2;
		constexpr int OUTPUT_AUDIO_BIT_RATE = 192000;
		constexpr int HIGH_QUALITY_BIT_RATE = 20000000;
		constexpr size_t MAX_QUEUED_FRAMES = 4;

		int clampQuality(int quality)
		{
			return std::clamp(quality, 0, 51);
		}

		std::string normalizeEncoderPreset(std::string preset)
		{
			static const char* const presets[] = { "veryslow", "slower", "slow", "medium", "fast", "faster", "veryfast" };
			for (const char* value : presets)
			{
				if (preset == value)
					return preset;
			}
			return "medium";
		}

		int getPresetRank(const std::string& preset)
		{
			static const char* const presets[] = { "veryslow", "slower", "slow", "medium", "fast", "faster", "veryfast" };
			for (int index = 0; index < static_cast<int>(sizeof(presets) / sizeof(presets[0])); ++index)
			{
				if (preset == presets[index])
					return index;
				}
			return 3;
		}

		void removeFile(const std::string& filename)
		{
			std::error_code error;
			std::filesystem::remove(std::filesystem::u8path(filename), error);
		}
	}

#if MMW_HAS_FFMPEG
	namespace
	{
		std::string getFFmpegError(int code)
		{
			char buffer[AV_ERROR_MAX_STRING_SIZE]{};
			av_strerror(code, buffer, sizeof(buffer));
			return buffer;
		}

		bool codecSupportsPixelFormat(const AVCodec* codec, AVPixelFormat format)
		{
			if (!codec)
				return true;

			const AVPixelFormat* formats = nullptr;
#if LIBAVCODEC_VERSION_MAJOR >= 62
			if (avcodec_get_supported_config(nullptr, codec, AV_CODEC_CONFIG_PIX_FORMAT, 0,
				reinterpret_cast<const void**>(&formats), nullptr) < 0)
				return true;
#else
			formats = codec->pix_fmts;
#endif
			if (!formats)
				return true;

			for (const AVPixelFormat* current = formats; *current != AV_PIX_FMT_NONE; ++current)
			{
				if (*current == format)
					return true;
			}
			return false;
		}

		struct EncodingSession
		{
			struct PreparedSoundEvent
			{
				int64_t startSample{};
				int64_t endSample{ -1 };
				int soundIndex{ -1 };
				int64_t sourceOffsetSample{};
			};

			struct ActiveSoundEvent
			{
				int64_t startSample{};
				int64_t endSample{ -1 };
				int soundIndex{ -1 };
				int64_t sourceOffsetSample{};
			};

			std::string filename;
			int width{};
			int height{};
			int fps{};
			int totalFrames{};
			int64_t totalAudioSamples{};
			int encoderQuality{ 16 };
			int audioBitRate{ OUTPUT_AUDIO_BIT_RATE };
			std::string preferredEncoder;
			std::string encoderPreset{ "medium" };
			AVRational audioTimeBase{ 1, OUTPUT_AUDIO_SAMPLE_RATE };
			AVPixelFormat videoPixelFormat{ AV_PIX_FMT_YUV420P };

			AVFormatContext* format{};
			AVStream* videoStream{};
			AVCodecContext* videoContext{};
			AVFrame* videoFrame{};
			SwsContext* sws{};
			std::vector<uint8_t> flippedFrame;

			AVStream* audioStream{};
			AVCodecContext* audioContext{};
			AVFrame* audioFrame{};
			int audioFrameSize{};
			int64_t nextAudioSample{};
			int64_t audioEncodedSamples{};
			std::deque<float> pendingAudioLeft;
			std::deque<float> pendingAudioRight;

			AVPacket* packet{};
			bool fileOpened{ false };
			bool finished{ false };

			const PreviewExportAudio* sourceAudio{};
			const PreviewExportAudio* audioConfig{};
			std::vector<PreparedSoundEvent> preparedSoundEvents;
			std::vector<ActiveSoundEvent> activeSoundEvents;
			std::vector<PreviewExportSEVolumeChange> seVolumeChanges;
			size_t nextSoundEvent{};
			size_t seVolumeCursor{};
			float currentSeVolume{ 1.0f };

			~EncodingSession()
			{
				cleanup();
			}

			void cleanup()
			{
				av_packet_free(&packet);
				av_frame_free(&audioFrame);
				av_frame_free(&videoFrame);
				sws_freeContext(sws);
				sws = nullptr;
				avcodec_free_context(&audioContext);
				avcodec_free_context(&videoContext);
				if (format)
				{
					if (format->pb)
						avio_closep(&format->pb);
					avformat_free_context(format);
					format = nullptr;
				}

				if (fileOpened && !finished)
					removeFile(filename);
				fileOpened = false;
			}

			bool openVideoEncoder(std::string& error)
			{
				int lastResult = AVERROR_ENCODER_NOT_FOUND;

				auto openCandidate = [&](const AVCodec* codec, auto&& configure) -> bool
				{
					if (!codec)
						return false;

					AVCodecContext* context = avcodec_alloc_context3(codec);
					if (!context)
					{
						lastResult = AVERROR(ENOMEM);
						return false;
					}

					context->width = width;
					context->height = height;
					context->time_base = { 1, fps };
					context->framerate = { fps, 1 };
					context->gop_size = fps * 2;
					context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
					context->color_primaries = AVCOL_PRI_BT709;
					context->color_trc = AVCOL_TRC_BT709;
					context->colorspace = AVCOL_SPC_BT709;
					context->color_range = AVCOL_RANGE_MPEG;

					AVPixelFormat pixelFormat = codecSupportsPixelFormat(codec, AV_PIX_FMT_YUV420P)
						? AV_PIX_FMT_YUV420P
						: codecSupportsPixelFormat(codec, AV_PIX_FMT_NV12) ? AV_PIX_FMT_NV12 : AV_PIX_FMT_NONE;
					if (pixelFormat == AV_PIX_FMT_NONE)
					{
						avcodec_free_context(&context);
						lastResult = AVERROR(EINVAL);
						return false;
					}
					context->pix_fmt = pixelFormat;

					configure(context);

					const int result = avcodec_open2(context, codec, nullptr);
					if (result < 0)
					{
						lastResult = result;
						avcodec_free_context(&context);
						return false;
					}

					videoContext = context;
					videoPixelFormat = pixelFormat;
					return true;
				};

				auto tryEncoder = [&](const char* name, auto&& configure) -> bool
				{
					return openCandidate(avcodec_find_encoder_by_name(name), configure);
				};

				const int presetRank = getPresetRank(encoderPreset);
				const int quality = clampQuality(encoderQuality);
				const std::string crf = std::to_string(quality);
				const std::string hardwareQp = std::to_string(std::clamp(quality + 2, 0, 51));

				auto tryLibx264 = [&]() -> bool
				{
					return tryEncoder("libx264", [&](AVCodecContext* context)
					{
						context->max_b_frames = 2;
						av_opt_set(context->priv_data, "preset", encoderPreset.c_str(), 0);
						av_opt_set(context->priv_data, "crf", crf.c_str(), 0);
						av_opt_set(context->priv_data, "profile", "high", 0);
					});
				};

				auto tryNvenc = [&]() -> bool
				{
					static const char* const nvencPresets[] = { "p7", "p7", "p6", "p5", "p4", "p3", "p2" };
					const char* preset = nvencPresets[std::clamp(presetRank, 0, 6)];
					return tryEncoder("h264_nvenc", [&](AVCodecContext* context)
					{
						context->max_b_frames = 2;
						av_opt_set(context->priv_data, "preset", preset, 0);
						av_opt_set(context->priv_data, "tune", "hq", 0);
						av_opt_set(context->priv_data, "rc", "constqp", 0);
						av_opt_set(context->priv_data, "qp", hardwareQp.c_str(), 0);
						av_opt_set(context->priv_data, "profile", "high", 0);
						av_opt_set(context->priv_data, "spatial-aq", "1", 0);
					});
				};

				auto tryAmf = [&]() -> bool
				{
					// AMF has fewer speed levels than x264. Map them from fastest to slowest.
					const char* qualityPreset = presetRank <= 3 ? "high_quality" : (presetRank <= 5 ? "balanced" : "speed");
					return tryEncoder("h264_amf", [&](AVCodecContext* context)
					{
						av_opt_set(context->priv_data, "usage", "transcoding", 0);
						av_opt_set(context->priv_data, "quality", qualityPreset, 0);
						av_opt_set(context->priv_data, "rc", "cqp", 0);
						av_opt_set(context->priv_data, "qp_i", hardwareQp.c_str(), 0);
						av_opt_set(context->priv_data, "qp_p", hardwareQp.c_str(), 0);
						av_opt_set(context->priv_data, "qp_b", hardwareQp.c_str(), 0);
						av_opt_set(context->priv_data, "profile", "high", 0);
					});
				};

				auto tryOpenH264 = [&]() -> bool
				{
					return tryEncoder("libopenh264", [](AVCodecContext* context)
					{
						context->bit_rate = HIGH_QUALITY_BIT_RATE;
						context->rc_max_rate = HIGH_QUALITY_BIT_RATE * 3 / 2;
						av_opt_set(context->priv_data, "profile", "high", 0);
						av_opt_set(context->priv_data, "coder", "cabac", 0);
						av_opt_set(context->priv_data, "rc_mode", "quality", 0);
						av_opt_set(context->priv_data, "allow_skip_frames", "0", 0);
					});
				};

				auto tryQsv = [&]() -> bool
				{
					return tryEncoder("h264_qsv", [&](AVCodecContext* context)
					{
						context->bit_rate = HIGH_QUALITY_BIT_RATE;
						context->rc_max_rate = HIGH_QUALITY_BIT_RATE * 3 / 2;
						av_opt_set(context->priv_data, "preset", encoderPreset.c_str(), 0);
						av_opt_set(context->priv_data, "profile", "high", 0);
						av_opt_set(context->priv_data, "look_ahead", "1", 0);
					});
				};

				auto tryMediaFoundation = [&]() -> bool
				{
					return tryEncoder("h264_mf", [](AVCodecContext* context)
					{
						context->bit_rate = HIGH_QUALITY_BIT_RATE;
						av_opt_set(context->priv_data, "rate_control", "quality", 0);
						av_opt_set(context->priv_data, "quality", "85", 0);
					});
				};

				auto tryFallback = [&]() -> bool
				{
					return openCandidate(avcodec_find_encoder(AV_CODEC_ID_H264), [](AVCodecContext* context)
					{
						context->bit_rate = HIGH_QUALITY_BIT_RATE;
					});
				};

				auto tryNamedEncoder = [&](const std::string& name, bool startWithFallback) -> bool
				{
					if (name == "libx264")
						return tryLibx264();
					if (name == "h264_nvenc")
						return tryNvenc();
					if (name == "h264_amf")
						return tryAmf();
					if (name == "h264_qsv")
						return tryQsv();
					if (name == "libopenh264")
						return tryOpenH264();
					if (startWithFallback && name == "h264_mf")
						return tryMediaFoundation();
					return false;
				};

				// Try the encoder selected by the user first. If it cannot open, use the automatic order.
				if (!preferredEncoder.empty() && tryNamedEncoder(preferredEncoder, true))
					return true;

				// Prefer encoders with high quality offline settings. Hardware encoders keep full quality with constant QP.
				if (tryLibx264())
					return true;
				if (tryNvenc())
					return true;
				if (tryAmf())
					return true;
				if (tryOpenH264())
					return true;
				if (tryQsv())
					return true;
				if (tryMediaFoundation())
					return true;
				if (tryFallback())
					return true;

				error = "No H.264 encoder is available in FFmpeg. " + getFFmpegError(lastResult);
				return false;
			}

			bool openAudioEncoder(std::string& error)
			{
				const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_AAC);
				if (!codec)
				{
					error = "No AAC encoder is available in FFmpeg.";
					return false;
				}

				audioContext = avcodec_alloc_context3(codec);
				if (!audioContext)
				{
					error = "Could not allocate the AAC encoder.";
					return false;
				}

				audioContext->sample_rate = OUTPUT_AUDIO_SAMPLE_RATE;
				audioContext->sample_fmt = AV_SAMPLE_FMT_FLTP;
				audioContext->bit_rate = std::clamp(audioBitRate, 64000, 512000);
				audioContext->time_base = { 1, OUTPUT_AUDIO_SAMPLE_RATE };
				audioContext->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
				av_channel_layout_default(&audioContext->ch_layout, OUTPUT_AUDIO_CHANNELS);

				int result = avcodec_open2(audioContext, codec, nullptr);
				if (result < 0)
				{
					error = "Could not open the AAC encoder: " + getFFmpegError(result);
					return false;
				}

				audioFrameSize = audioContext->frame_size > 0 ? audioContext->frame_size : 1024;
				audioFrame = av_frame_alloc();
				if (!audioFrame)
				{
					error = "Could not allocate the audio frame.";
					return false;
				}

				audioFrame->nb_samples = audioFrameSize;
				audioFrame->format = audioContext->sample_fmt;
				audioFrame->sample_rate = audioContext->sample_rate;
				result = av_channel_layout_copy(&audioFrame->ch_layout, &audioContext->ch_layout);
				if (result < 0)
				{
					error = "Could not configure the audio frame: " + getFFmpegError(result);
					return false;
				}

				result = av_frame_get_buffer(audioFrame, 0);
				if (result < 0)
				{
					error = "Could not allocate the audio frame buffer: " + getFFmpegError(result);
					return false;
				}

				return true;
			}

			bool open(const std::string& outputFilename, const PreviewExportOptions& options, int frameCount,
				double durationSeconds, const PreviewExportAudio& audio, std::string& error)
			{
				filename = outputFilename;
				width = options.width;
				height = options.height;
				fps = options.fps;
				preferredEncoder = options.encoder;
				encoderPreset = normalizeEncoderPreset(options.encoderPreset);
				encoderQuality = options.quality;
				audioBitRate = options.audioBitRate;
				totalFrames = frameCount;
				totalAudioSamples = static_cast<int64_t>(std::llround(durationSeconds * OUTPUT_AUDIO_SAMPLE_RATE));
				audioConfig = &audio;
				sourceAudio = audio.samples && audio.sampleRate > 0 && audio.frameCount > 0 && audio.channelCount > 0 ? &audio : nullptr;

				for (const PreviewExportSoundEvent& event : audio.soundEvents)
				{
					if (event.soundIndex < 0 || static_cast<size_t>(event.soundIndex) >= audio.sounds.size())
						continue;

					const PreviewExportSound& sound = audio.sounds[event.soundIndex];
					if (sound.samples.empty() || sound.sampleRate == 0 || sound.channelCount == 0 || sound.frameCount == 0 ||
						sound.samples.size() < static_cast<size_t>(sound.frameCount) * sound.channelCount)
						continue;

					int64_t rawStart = std::llround(event.startSeconds * OUTPUT_AUDIO_SAMPLE_RATE);
					int64_t sourceOffset = 0;
					if (rawStart < 0)
					{
						// The event started before the exported range: continue partway through the sound.
						sourceOffset = -rawStart;
						rawStart = 0;
					}

					const int64_t start = rawStart;
					if (start >= totalAudioSamples)
						continue;

					int64_t end = -1;
					if (event.endSeconds >= 0.0)
					{
						end = std::llround(event.endSeconds * OUTPUT_AUDIO_SAMPLE_RATE);
						if (end <= 0)
							continue;
						end = std::min(end, totalAudioSamples);
						if (end <= start)
							continue;
					}

					preparedSoundEvents.push_back({ start, end, event.soundIndex, sourceOffset });
				}

				std::stable_sort(preparedSoundEvents.begin(), preparedSoundEvents.end(),
					[](const PreparedSoundEvent& left, const PreparedSoundEvent& right) { return left.startSample < right.startSample; });

				// The editor keeps one voice for each looping sound effect. A hold that overlaps a running hold of the
				// same sound extends that hold instead of starting a second sound. Merge those events the same way so
				// the sustain continues without a gap or a doubled sound.
				std::vector<PreparedSoundEvent> mergedSoundEvents;
				mergedSoundEvents.reserve(preparedSoundEvents.size());
				std::unordered_map<int, size_t> lastLoopEventBySound;
				for (const PreparedSoundEvent& event : preparedSoundEvents)
				{
					const PreviewExportSound& sound = audio.sounds[event.soundIndex];
					const bool loops = sound.loopEnd > sound.loopBegin && sound.loopEnd <= sound.frameCount;
					if (loops && event.endSample >= 0)
					{
						auto active = lastLoopEventBySound.find(event.soundIndex);
						if (active != lastLoopEventBySound.end())
						{
							PreparedSoundEvent& previous = mergedSoundEvents[active->second];
							if (previous.endSample >= 0 && event.startSample < previous.endSample)
							{
								if (event.endSample > previous.endSample)
									previous.endSample = event.endSample;
								continue;
							}
						}
						lastLoopEventBySound[event.soundIndex] = mergedSoundEvents.size();
					}
					mergedSoundEvents.push_back(event);
				}
				preparedSoundEvents = std::move(mergedSoundEvents);

				seVolumeChanges = audio.seVolumeChanges;
				std::sort(seVolumeChanges.begin(), seVolumeChanges.end(),
					[](const PreviewExportSEVolumeChange& left, const PreviewExportSEVolumeChange& right) { return left.timeSeconds < right.timeSeconds; });

				const bool hasSoundEffects = !preparedSoundEvents.empty();

				int result = avformat_alloc_output_context2(&format, nullptr, "mp4", filename.c_str());
				if (result < 0 || !format)
				{
					error = "Could not create the MP4 file: " + getFFmpegError(result);
					return false;
				}

				if (!openVideoEncoder(error))
					return false;

				videoStream = avformat_new_stream(format, nullptr);
				if (!videoStream)
				{
					error = "Could not create the video stream.";
					return false;
				}
				videoStream->time_base = videoContext->time_base;
				videoStream->avg_frame_rate = { fps, 1 };
				result = avcodec_parameters_from_context(videoStream->codecpar, videoContext);
				if (result < 0)
				{
					error = "Could not configure the video stream: " + getFFmpegError(result);
					return false;
				}

				if ((sourceAudio || hasSoundEffects) && totalAudioSamples > 0)
				{
					if (!openAudioEncoder(error))
						return false;

					audioStream = avformat_new_stream(format, nullptr);
					if (!audioStream)
					{
						error = "Could not create the audio stream.";
						return false;
					}
					audioStream->time_base = audioTimeBase;
					result = avcodec_parameters_from_context(audioStream->codecpar, audioContext);
					if (result < 0)
					{
						error = "Could not configure the audio stream: " + getFFmpegError(result);
						return false;
					}
				}

				videoFrame = av_frame_alloc();
				if (!videoFrame)
				{
					error = "Could not allocate the video frame.";
					return false;
				}
				videoFrame->format = videoPixelFormat;
				videoFrame->width = width;
				videoFrame->height = height;
				result = av_frame_get_buffer(videoFrame, 32);
				if (result < 0)
				{
					error = "Could not allocate the video frame buffer: " + getFFmpegError(result);
					return false;
				}

				sws = sws_getContext(width, height, AV_PIX_FMT_RGBA, width, height, videoPixelFormat, SWS_BILINEAR, nullptr, nullptr, nullptr);
				if (!sws)
				{
					error = "Could not create the color converter.";
					return false;
				}
				sws_setColorspaceDetails(sws, sws_getCoefficients(SWS_CS_ITU709), 1,
					sws_getCoefficients(SWS_CS_ITU709), 0, 0, 1 << 16, 1 << 16);

				flippedFrame.resize(static_cast<size_t>(width) * height * 4);
				packet = av_packet_alloc();
				if (!packet)
				{
					error = "Could not allocate a packet.";
					return false;
				}

				result = avio_open(&format->pb, filename.c_str(), AVIO_FLAG_WRITE);
				if (result < 0)
				{
					error = "Could not open the output file: " + getFFmpegError(result);
					return false;
				}
				fileOpened = true;

				AVDictionary* muxOptions = nullptr;
				av_dict_set(&muxOptions, "movflags", "+faststart", 0);
				result = avformat_write_header(format, &muxOptions);
				av_dict_free(&muxOptions);
				if (result < 0)
				{
					error = "Could not write the MP4 header: " + getFFmpegError(result);
					return false;
				}

				return true;
			}

			bool writePacket(AVCodecContext* context, AVStream* stream, std::string& error)
			{
				av_packet_rescale_ts(packet, context->time_base, stream->time_base);
				packet->stream_index = stream->index;
				const int result = av_interleaved_write_frame(format, packet);
				av_packet_unref(packet);
				if (result < 0)
				{
					error = "Could not write an encoded packet: " + getFFmpegError(result);
					return false;
				}
				return true;
			}

			bool drainPackets(AVCodecContext* context, AVStream* stream, std::string& error)
			{
				while (true)
				{
					const int result = avcodec_receive_packet(context, packet);
					if (result == AVERROR(EAGAIN) || result == AVERROR_EOF)
						return true;
					if (result < 0)
					{
						error = "Could not receive an encoded packet: " + getFFmpegError(result);
						return false;
					}

					if (!writePacket(context, stream, error))
						return false;
				}
			}

			bool sendFrame(AVCodecContext* context, AVStream* stream, AVFrame* frame, std::string& error)
			{
				int result = avcodec_send_frame(context, frame);
				if (result < 0)
				{
					error = "Could not send a frame to the encoder: " + getFFmpegError(result);
					return false;
				}
				return drainPackets(context, stream, error);
			}

			float sampleAudio(int64_t outputSample, int channel) const
			{
				if (!sourceAudio)
					return 0.0f;

				const double chartTime = static_cast<double>(outputSample) / OUTPUT_AUDIO_SAMPLE_RATE;
				const double sourcePosition = (chartTime - sourceAudio->offsetSeconds) * sourceAudio->sampleRate;
				if (sourcePosition < 0.0 || sourcePosition >= static_cast<double>(sourceAudio->frameCount))
					return 0.0f;

				const uint64_t firstFrame = static_cast<uint64_t>(sourcePosition);
				const uint64_t secondFrame = std::min(firstFrame + 1, sourceAudio->frameCount - 1);
				const float fraction = static_cast<float>(sourcePosition - static_cast<double>(firstFrame));
				const uint32_t sourceChannel = std::min<uint32_t>(static_cast<uint32_t>(channel), sourceAudio->channelCount - 1);
				const size_t firstIndex = static_cast<size_t>(firstFrame) * sourceAudio->channelCount + sourceChannel;
				const size_t secondIndex = static_cast<size_t>(secondFrame) * sourceAudio->channelCount + sourceChannel;
				const float first = sourceAudio->samples[firstIndex] / 32768.0f;
				const float second = sourceAudio->samples[secondIndex] / 32768.0f;
				const float value = first + (second - first) * fraction;
				return std::clamp(value, -1.0f, 1.0f);
			}

			bool sampleSoundAt(const PreviewExportSound& sound, uint64_t elapsedFrames, uint32_t channel, float& value) const
			{
				const double sourcePosition = static_cast<double>(elapsedFrames) * sound.sampleRate / OUTPUT_AUDIO_SAMPLE_RATE;
				const int64_t firstFrame = static_cast<int64_t>(sourcePosition);
				const bool loops = sound.loopEnd > sound.loopBegin && sound.loopEnd <= sound.frameCount;
				if (!loops && firstFrame >= static_cast<int64_t>(sound.frameCount))
					return false;

				auto mapFrame = [&sound, loops](int64_t frame) -> int64_t
				{
					if (!loops)
						return std::min<int64_t>(frame, static_cast<int64_t>(sound.frameCount) - 1);

					if (frame < static_cast<int64_t>(sound.loopEnd))
						return frame;

					const int64_t loopLength = static_cast<int64_t>(sound.loopEnd - sound.loopBegin);
					return static_cast<int64_t>(sound.loopBegin) + (frame - static_cast<int64_t>(sound.loopEnd)) % loopLength;
				};

				const int64_t first = mapFrame(firstFrame);
				const int64_t second = mapFrame(firstFrame + 1);
				const float fraction = static_cast<float>(sourcePosition - static_cast<double>(firstFrame));
				const uint32_t sourceChannel = std::min<uint32_t>(channel, sound.channelCount - 1);
				const size_t firstIndex = static_cast<size_t>(first) * sound.channelCount + sourceChannel;
				const size_t secondIndex = static_cast<size_t>(second) * sound.channelCount + sourceChannel;
				const float firstSample = sound.samples[firstIndex] / 32768.0f;
				const float secondSample = sound.samples[secondIndex] / 32768.0f;
				value = firstSample + (secondSample - firstSample) * fraction;
				return true;
			}

			void generateAudio(int64_t targetSample)
			{
				if (!audioContext)
					return;

				targetSample = std::min(targetSample, totalAudioSamples);
				while (nextAudioSample < targetSample)
				{
					float left = sampleAudio(nextAudioSample, 0);
					float right = sampleAudio(nextAudioSample, 1);

					while (nextSoundEvent < preparedSoundEvents.size() &&
						preparedSoundEvents[nextSoundEvent].startSample <= nextAudioSample)
					{
						const PreparedSoundEvent& event = preparedSoundEvents[nextSoundEvent];
						activeSoundEvents.push_back({ event.startSample, event.endSample, event.soundIndex, event.sourceOffsetSample });
						++nextSoundEvent;
					}

					if (!activeSoundEvents.empty() && audioConfig)
					{
						const double chartTime = static_cast<double>(nextAudioSample) / OUTPUT_AUDIO_SAMPLE_RATE;
						while (seVolumeCursor < seVolumeChanges.size() && seVolumeChanges[seVolumeCursor].timeSeconds <= chartTime)
						{
							currentSeVolume = seVolumeChanges[seVolumeCursor].volume;
							++seVolumeCursor;
						}

						const float eventGain = currentSeVolume;
						for (size_t i = 0; i < activeSoundEvents.size();)
						{
							ActiveSoundEvent& active = activeSoundEvents[i];
							if (active.endSample >= 0 && nextAudioSample >= active.endSample)
							{
								active = activeSoundEvents.back();
								activeSoundEvents.pop_back();
								continue;
							}

							const PreviewExportSound& sound = audioConfig->sounds[active.soundIndex];
							const uint64_t elapsed = static_cast<uint64_t>(std::max<int64_t>(0, active.sourceOffsetSample) +
								std::max<int64_t>(0, nextAudioSample - active.startSample));
							float leftSample = 0.0f;
							float rightSample = 0.0f;
							if (!sampleSoundAt(sound, elapsed, 0, leftSample))
							{
								active = activeSoundEvents.back();
								activeSoundEvents.pop_back();
								continue;
							}
							sampleSoundAt(sound, elapsed, 1, rightSample);
							const float gain = sound.volume * (sound.ignoreSeGain ? 1.0f : eventGain);
							left += leftSample * gain;
							right += rightSample * gain;
							++i;
						}
					}

					pendingAudioLeft.push_back(std::clamp(left, -1.0f, 1.0f));
					pendingAudioRight.push_back(std::clamp(right, -1.0f, 1.0f));
					++nextAudioSample;
				}
			}

			bool encodePendingAudio(bool flush, std::string& error)
			{
				if (!audioContext)
					return true;

				while (pendingAudioLeft.size() >= static_cast<size_t>(audioFrameSize) ||
					(flush && !pendingAudioLeft.empty()))
				{
					const int result = av_frame_make_writable(audioFrame);
					if (result < 0)
					{
						error = "Could not prepare the audio frame: " + getFFmpegError(result);
						return false;
					}

					float* left = reinterpret_cast<float*>(audioFrame->data[0]);
					float* right = reinterpret_cast<float*>(audioFrame->data[1]);
					const size_t available = pendingAudioLeft.size();
					const size_t count = std::min(available, static_cast<size_t>(audioFrameSize));
					for (size_t i = 0; i < count; ++i)
					{
						left[i] = pendingAudioLeft.front();
						right[i] = pendingAudioRight.front();
						pendingAudioLeft.pop_front();
						pendingAudioRight.pop_front();
					}
					for (size_t i = count; i < static_cast<size_t>(audioFrameSize); ++i)
					{
						left[i] = 0.0f;
						right[i] = 0.0f;
					}

					audioFrame->pts = audioEncodedSamples;
					audioEncodedSamples += audioFrameSize;
					if (!sendFrame(audioContext, audioStream, audioFrame, error))
						return false;
				}
				return true;
			}

			bool encodeFrame(const std::vector<uint8_t>& rgbaBottomUp, int frameIndex, std::string& error)
			{
				const size_t rowBytes = static_cast<size_t>(width) * 4;
				if (rgbaBottomUp.size() != rowBytes * static_cast<size_t>(height))
				{
					error = "The preview frame has an unexpected size.";
					return false;
				}

				const int64_t targetAudioSample = audioContext
					? static_cast<int64_t>(std::llround(static_cast<double>(frameIndex + 1) * OUTPUT_AUDIO_SAMPLE_RATE / fps))
					: 0;
				generateAudio(targetAudioSample);
				if (!encodePendingAudio(false, error))
					return false;

				// OpenGL returns the bottom row first. FFmpeg needs the top row first.
				for (int y = 0; y < height; ++y)
				{
					const uint8_t* sourceRow = rgbaBottomUp.data() + static_cast<size_t>(height - 1 - y) * rowBytes;
					std::memcpy(flippedFrame.data() + static_cast<size_t>(y) * rowBytes, sourceRow, rowBytes);
				}

				int result = av_frame_make_writable(videoFrame);
				if (result < 0)
				{
					error = "Could not prepare the video frame: " + getFFmpegError(result);
					return false;
				}

				const uint8_t* sourceData[4]{ flippedFrame.data(), nullptr, nullptr, nullptr };
				const int sourceLinesize[4]{ static_cast<int>(rowBytes), 0, 0, 0 };
				result = sws_scale(sws, sourceData, sourceLinesize, 0, height, videoFrame->data, videoFrame->linesize);
				if (result <= 0)
				{
					error = "Could not convert the preview frame.";
					return false;
				}

				videoFrame->pts = frameIndex;
				videoFrame->duration = 1;
				return sendFrame(videoContext, videoStream, videoFrame, error);
			}

			bool finish(std::string& error)
			{
				generateAudio(totalAudioSamples);
				if (!encodePendingAudio(true, error))
					return false;

				if (audioContext && !sendFrame(audioContext, audioStream, nullptr, error))
					return false;

				if (!sendFrame(videoContext, videoStream, nullptr, error))
					return false;

				const int result = av_write_trailer(format);
				if (result < 0)
				{
					error = "Could not finish the MP4 file: " + getFFmpegError(result);
					return false;
				}

				finished = true;
				cleanup();
				return true;
			}
		};
	}

	struct PreviewExporter::Impl
	{
		enum class Phase
		{
			Idle,
			Starting,
			Running,
			Succeeded,
			Failed,
			Cancelled
		};

		struct Settings
		{
			std::string filename;
			PreviewExportOptions options;
			double duration{};
			int totalFrames{};
			PreviewExportAudio audio;
			std::vector<int16_t> audioSamples;
		} settings;

		mutable std::mutex mutex;
		std::condition_variable wake;
		std::thread worker;
		std::deque<std::vector<uint8_t>> frames;
		Phase phase{ Phase::Idle };
		bool finishRequested{ false };
		bool abortRequested{ false };
		std::atomic<bool> failed{ false };
		std::atomic<int> encodedFrames{ 0 };
		std::string error;

		void setFailure(const std::string& message)
		{
			{
				std::lock_guard lock{ mutex };
				error = message;
				phase = Phase::Failed;
				finishRequested = false;
				frames.clear();
			}
			failed = true;
			wake.notify_all();
		}

		void run()
		{
			{
				std::lock_guard lock{ mutex };
				if (abortRequested)
				{
					phase = Phase::Cancelled;
					return;
				}
			}

			EncodingSession session;
			std::string sessionError;
			if (!session.open(settings.filename, settings.options, settings.totalFrames,
				settings.duration, settings.audio, sessionError))
			{
				setFailure(sessionError);
				return;
			}

			{
				std::lock_guard lock{ mutex };
				if (abortRequested)
				{
					phase = Phase::Cancelled;
					return;
				}
				phase = Phase::Running;
			}

			int frameIndex = 0;
			std::vector<uint8_t> frame;
			while (true)
			{
				bool shouldFinish = false;
				{
					std::unique_lock lock{ mutex };
					wake.wait(lock, [&] { return abortRequested || finishRequested || !frames.empty(); });
					if (abortRequested)
						break;
					if (!frames.empty())
					{
						frame = std::move(frames.front());
						frames.pop_front();
					}
					else if (finishRequested)
					{
						shouldFinish = true;
					}
				}

				if (shouldFinish)
				{
					if (frameIndex != settings.totalFrames)
					{
						setFailure("The MP4 export ended before all frames were rendered.");
						return;
					}

					if (!session.finish(sessionError))
					{
						setFailure(sessionError);
						return;
					}

					{
						std::lock_guard lock{ mutex };
						phase = Phase::Succeeded;
					}
					return;
				}

				if (abortRequested)
					break;

				if (!session.encodeFrame(frame, frameIndex, sessionError))
				{
					setFailure(sessionError);
					return;
				}

				++frameIndex;
				encodedFrames = frameIndex;
			}

			// Cancelled: the session destructor removes the unfinished output file.
			{
				std::lock_guard lock{ mutex };
				frames.clear();
				phase = Phase::Cancelled;
			}
		}

		bool joinWorker()
		{
			if (worker.joinable())
				worker.join();
			return true;
		}
	};

	bool PreviewExporter::isAvailable()
	{
		static const bool available = []()
		{
			if (avcodec_find_encoder_by_name("libx264") || avcodec_find_encoder(AV_CODEC_ID_H264))
				return true;
			return false;
		}();
		return available;
	}

	PreviewExporter::PreviewExporter() : impl{ std::make_unique<Impl>() } {}

	PreviewExporter::~PreviewExporter()
	{
		cancel();
	}

	bool PreviewExporter::start(const std::string& filename, const PreviewExportOptions& options, double durationSeconds, const PreviewExportAudio& audio)
	{
		if (impl->worker.joinable())
			impl->worker.join();

		const int width = options.width;
		const int height = options.height;
		const int fps = options.fps;
		if (filename.empty() || width <= 0 || height <= 0 || (width & 1) != 0 || (height & 1) != 0 || fps <= 0 || !std::isfinite(durationSeconds) || durationSeconds <= 0.0)
			return false;

		impl->settings = {};
		impl->settings.filename = filename;
		impl->settings.options = options;
		impl->settings.options.width = width;
		impl->settings.options.height = height;
		impl->settings.options.fps = fps;
		impl->settings.options.quality = clampQuality(options.quality);
		impl->settings.options.audioBitRate = std::clamp(options.audioBitRate, 64000, 512000);
		impl->settings.duration = durationSeconds;
		impl->settings.totalFrames = std::max(1, static_cast<int>(std::ceil(durationSeconds * fps - 1e-9)));
		impl->settings.audio = audio;
		if (audio.samples && audio.sampleRate > 0 && audio.channelCount > 0 && audio.frameCount > 0)
		{
			const uint64_t sampleCount = audio.frameCount * audio.channelCount;
			if (sampleCount <= static_cast<uint64_t>(std::numeric_limits<size_t>::max()))
			{
				impl->settings.audioSamples.assign(audio.samples, audio.samples + sampleCount);
				impl->settings.audio.samples = impl->settings.audioSamples.data();
			}
			else
			{
				impl->settings.audio.samples = nullptr;
			}
		}

		{
			std::lock_guard lock{ impl->mutex };
			impl->frames.clear();
			impl->finishRequested = false;
			impl->abortRequested = false;
			impl->phase = Impl::Phase::Starting;
			impl->error.clear();
		}
		impl->failed = false;
		impl->encodedFrames = 0;
		impl->worker = std::thread(&Impl::run, impl.get());
		return true;
	}

	bool PreviewExporter::canAcceptFrame() const
	{
		std::lock_guard lock{ impl->mutex };
		const bool active = impl->phase == Impl::Phase::Starting || impl->phase == Impl::Phase::Running;
		return active && !impl->finishRequested && !impl->abortRequested && !impl->failed && impl->frames.size() < MAX_QUEUED_FRAMES;
	}

	bool PreviewExporter::submitFrame(std::vector<uint8_t>&& rgbaBottomUp)
	{
		{
			std::lock_guard lock{ impl->mutex };
			const bool active = impl->phase == Impl::Phase::Starting || impl->phase == Impl::Phase::Running;
			if (!active || impl->finishRequested || impl->abortRequested || impl->failed || impl->frames.size() >= MAX_QUEUED_FRAMES)
				return false;

			impl->frames.push_back(std::move(rgbaBottomUp));
		}
		impl->wake.notify_one();
		return true;
	}

	bool PreviewExporter::finish(std::string& error)
	{
		{
			std::lock_guard lock{ impl->mutex };
			impl->finishRequested = true;
		}
		impl->wake.notify_all();
		impl->joinWorker();

		std::lock_guard lock{ impl->mutex };
		error = impl->error;
		return impl->phase == Impl::Phase::Succeeded;
	}

	void PreviewExporter::cancel()
	{
		{
			std::lock_guard lock{ impl->mutex };
			impl->abortRequested = true;
			impl->finishRequested = false;
			impl->frames.clear();
		}
		impl->wake.notify_all();
		impl->joinWorker();

		std::string fileToRemove;
		{
			std::lock_guard lock{ impl->mutex };
			if (impl->phase != Impl::Phase::Succeeded && impl->phase != Impl::Phase::Idle)
			{
				impl->phase = Impl::Phase::Cancelled;
				fileToRemove = impl->settings.filename;
			}
		}
		if (!fileToRemove.empty())
			removeFile(fileToRemove);
	}

	bool PreviewExporter::hasFailed() const
	{
		return impl->failed.load();
	}

	std::string PreviewExporter::getError() const
	{
		std::lock_guard lock{ impl->mutex };
		return impl->error;
	}

	int PreviewExporter::getTotalFrames() const
	{
		return impl->settings.totalFrames;
	}

	int PreviewExporter::getEncodedFrames() const
	{
		return impl->encodedFrames.load();
	}

	double PreviewExporter::getProgress() const
	{
		const int total = impl->settings.totalFrames;
		return total > 0 ? std::clamp(static_cast<double>(impl->encodedFrames.load()) / total, 0.0, 1.0) : 0.0;
	}

#else // MMW_HAS_FFMPEG

	struct PreviewExporter::Impl {};

	bool PreviewExporter::isAvailable() { return false; }
	PreviewExporter::PreviewExporter() : impl{ std::make_unique<Impl>() } {}
	PreviewExporter::~PreviewExporter() = default;
	bool PreviewExporter::start(const std::string&, const PreviewExportOptions&, double, const PreviewExportAudio&) { return false; }
	bool PreviewExporter::canAcceptFrame() const { return false; }
	bool PreviewExporter::submitFrame(std::vector<uint8_t>&&) { return false; }
	bool PreviewExporter::finish(std::string& error) { error = "MP4 export is not available in this build."; return false; }
	void PreviewExporter::cancel() {}
	bool PreviewExporter::hasFailed() const { return false; }
	std::string PreviewExporter::getError() const { return "MP4 export is not available in this build."; }
	int PreviewExporter::getTotalFrames() const { return 0; }
	int PreviewExporter::getEncodedFrames() const { return 0; }
	double PreviewExporter::getProgress() const { return 0.0; }
#endif
}
