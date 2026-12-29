#pragma once
#include "VideoDecoder.h"
#include <memory>
#include <string>

namespace MikuMikuWorld
{
	// Size of a video with the given aspect ratio once scaled into the target area.
	// Fit shows the whole video and leaves black bars. Span full width scales the video
	// to cover the full width of the area and crops the overflow. Neither stretches the video.
	void getMusicVideoSize(float targetWidth, float targetHeight, float videoAspect, bool spanFullWidth, float& width, float& height);

	class MusicVideo
	{
	public:
		MusicVideo() = default;
		~MusicVideo();

		MusicVideo(MusicVideo&& other) noexcept;
		MusicVideo& operator=(MusicVideo&& other) noexcept;
		MusicVideo(const MusicVideo&) = delete;
		MusicVideo& operator=(const MusicVideo&) = delete;

		void load(const std::string& newFilename);

		// Call once per frame on the UI thread. Time is relative to the start of the video file.
		void update(double seconds);

		// Shows the frame for the exact time and waits until it is decoded. Use for offline export.
		void updateSync(double seconds);

		const std::string& getFilename() const { return filename; }
		bool hasLoadFailed() const;

		// True while the chart has a 2DMV that may still be loading. It replaces the normal background.
		bool hasVideo() const { return !filename.empty() && !hasLoadFailed(); }

		// False before the first frame arrives and when the playhead is outside the video
		bool isVisible() const { return texture != 0 && inRange; }
		unsigned int getTexture() const { return texture; }
		float getDisplayAspect() const;

	private:
		std::string filename{};
		std::unique_ptr<VideoDecoder> decoder{};
		unsigned int texture{ 0 };
		bool inRange{ false };
		bool missingFile{ false };

		void releaseTexture();
		void uploadFrame(const unsigned char* pixels);
	};
}
