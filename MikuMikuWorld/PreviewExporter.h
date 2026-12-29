#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace MikuMikuWorld
{
	// A decoded sound effect used for the MP4 soundtrack.
	struct PreviewExportSound
	{
		std::vector<int16_t> samples;
		uint32_t sampleRate{ 0 };
		uint32_t channelCount{ 0 };
		uint64_t frameCount{ 0 };
		float volume{ 1.0f };
		// Ignores the score sound effect gain and volume changes (used by the ALL PERFECT sound).
		bool ignoreSeGain{};
		// Loop points in source frames. loopEnd == 0 means the sound does not loop.
		uint64_t loopBegin{ 0 };
		uint64_t loopEnd{ 0 };
	};

	// One sound effect playback on the chart timeline, in seconds.
	// endSeconds < 0 plays the whole sound once.
	struct PreviewExportSoundEvent
	{
		double startSeconds{ 0.0 };
		double endSeconds{ -1.0 };
		int soundIndex{ -1 };
	};

	// Score sound effect volume at a chart time, in seconds.
	struct PreviewExportSEVolumeChange
	{
		double timeSeconds{ 0.0 };
		float volume{ 1.0f };
	};

	// Audio used for the MP4 soundtrack. The exporter copies the samples on start.
	struct PreviewExportAudio
	{
		uint32_t sampleRate{ 0 };
		uint32_t channelCount{ 0 };
		uint64_t frameCount{ 0 };
		const int16_t* samples{ nullptr };
		float offsetSeconds{ 0.0f };
		float gain{ 1.0f };

		std::vector<PreviewExportSound> sounds;
		std::vector<PreviewExportSoundEvent> soundEvents;
		std::vector<PreviewExportSEVolumeChange> seVolumeChanges;
		// Master volume times the sound effects volume.
		float soundEffectsGain{ 1.0f };
	};

	// Encodes rendered preview frames into an H.264/AAC MP4 file on a worker thread.
	// Frames are passed as RGBA pixels in OpenGL readback order (bottom row first).
	class PreviewExporter
	{
	public:
		static bool isAvailable();

		PreviewExporter();
		~PreviewExporter();

		PreviewExporter(const PreviewExporter&) = delete;
		PreviewExporter& operator=(const PreviewExporter&) = delete;

		bool start(const std::string& filename, int width, int height, int fps, double durationSeconds, const PreviewExportAudio& audio);
		bool canAcceptFrame() const;
		bool submitFrame(std::vector<uint8_t>&& rgbaBottomUp);
		bool finish(std::string& error);
		void cancel();

		bool hasFailed() const;
		std::string getError() const;

		int getTotalFrames() const;
		int getEncodedFrames() const;
		double getProgress() const;

	private:
		struct Impl;
		std::unique_ptr<Impl> impl;
	};
}
