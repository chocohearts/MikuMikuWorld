#pragma once
#include "VideoDecoder.h"
#include <DirectXMath.h>
#include <string>

namespace MikuMikuWorld
{
	class Renderer;

	// A video file that is decoded into a texture by VideoDecoder.
	class FeverVideo
	{
	public:
		~FeverVideo();

		bool load(const std::string& filename);

		// Decodes the frame at the given time in seconds. Looping videos wrap around their duration.
		// sync waits for the exact frame; use it for offline export.
		void update(double seconds, bool sync, bool loop);

		unsigned int getTexture() const { return texture; }
		double getDuration() const { return decoder ? decoder->getDuration() : 0.0; }

	private:
		std::unique_ptr<VideoDecoder> decoder;
		unsigned int texture{ 0 };
		bool missing{ false };

		void releaseTexture();
		void uploadFrame(const unsigned char* pixels);
	};

	// FEVER lane animation from the pjsekai-overlay-MULTI reference: a rainbow frame around the lane,
	// sparkles and a FEVER! (Solo Live) or SUPER FEVER!!! (Multi Live) burst at the fever start.
	// The 1920x1080 reference design is mapped to the lane rectangle in engine space, so the
	// animation stays aligned with the lane at any preview aspect ratio.
	class FeverOverlay
	{
	public:
		enum LiveMode : int
		{
			LiveModeSolo = 0,
			LiveModeMulti = 1
		};

		~FeverOverlay();

		// Call once per frame with chart times in seconds. A fever range with end <= start hides the overlay.
		void update(int liveMode, double chartTimeSeconds, double feverStartSeconds, double feverEndSeconds, bool sync);

		bool isVisible() const { return inFever; }

		// Draws the overlay with the preview view-projection. The basic2d shader is active again when this returns.
		void draw(Renderer* renderer, const DirectX::XMMATRIX& viewProjection, float alpha) const;

	private:
		FeverVideo bannerSolo;
		FeverVideo bannerMulti;
		FeverVideo particles;
		unsigned int frameTexture{ 0 };
		unsigned int rainbowTexture{ 0 };
		int loadedBannerMode{ -1 };
		bool assetsLoaded{ false };
		bool inFever{ false };
		double localTime{ 0.0 };

		void loadAssets();
	};
}
