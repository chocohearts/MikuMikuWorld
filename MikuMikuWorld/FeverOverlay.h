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

	// FEVER animation from the pjsekai-overlay-MULTI reference. It only shows in Multi Live (Solo Live in
	// Project SEKAI has no fever): a rainbow frame around the preview screen, sparkles, a FEVER! or
	// SUPER FEVER!!! burst at the fever start, and the FEVER CHANCE gauge between the fever tag start and end.
	// The gauge and the FEVER videos map the 1920x1080 reference design through the lane, so they stay glued
	// to the lane at any aspect ratio. The frame layers fill the whole preview screen.
	class FeverOverlay
	{
	public:
		enum LiveMode : int
		{
			LiveModeSolo = 0,
			LiveModeMulti = 1
		};

		// Multi Live fever variant: FEVER! or SUPER FEVER!!!
		enum FeverType : int
		{
			FeverTypeFever = 0,
			FeverTypeSuper = 1
		};

		~FeverOverlay();

		// Call once per frame with chart times in seconds. Nothing shows outside Multi Live. In Multi Live,
		// feverStartSeconds and feverEndSeconds are the start and end of the fever tag: the FEVER CHANCE
		// gauge fades in over 0.25 seconds from the tag start, stays until the tag end, and then fades out
		// over 0.25 seconds. The fever starts at the tag end with the selected fever type, and its rainbow
		// frame fades in over 0.25 seconds from the fever start and fades out over 0.25 seconds after the fever ends.
		// gaugeProgress is the part of the notes in the fever tag that has been hit (0..1), including long
		// note ticks; the gauge fills to the selected fever mark slowly, easing out toward the progress. In SUPER
		// FEVER mode the gauge flashes once when it reaches the FEVER! mark. A tag with end <= start hides the overlay.
		void update(int liveMode, int feverType, double chartTimeSeconds, double feverStartSeconds, double feverEndSeconds,
			float gaugeProgress, bool sync);

		bool isVisible() const { return inFever || inChanceGauge; }

		// Draws the lane-anchored FEVER parts (FEVER CHANCE gauge, its flash and burst, and the FEVER! burst) with
		// the preview view-projection. Call it after the stage and before the notes and their particles, so the
		// parts stay on the lane under the notes. The basic2d shader is active again when this returns.
		void drawLane(Renderer* renderer, const DirectX::XMMATRIX& viewProjection, float screenLeft, float screenRight,
			float screenTop, float screenBottom, float alpha) const;

		// Draws the screen-wide FEVER layers (SUPER FEVER frame flash, rainbow frame, sparkles) with the preview
		// view-projection. screenLeft/Right/Top/Bottom are the visible preview screen in engine coordinates: the
		// frame layers fill that rectangle. The basic2d shader is active again when this returns.
		void draw(Renderer* renderer, const DirectX::XMMATRIX& viewProjection, float screenLeft, float screenRight,
			float screenTop, float screenBottom, float alpha) const;

		// Dims the preview background during FEVER CHANCE. Call it after the background or MV and before the
		// stage, so the lane and notes stay bright. The dim fades in and out with the gauge. The basic2d shader
		// is active again when this returns.
		void drawChanceDim(Renderer* renderer, const DirectX::XMMATRIX& viewProjection, float screenLeft, float screenRight,
			float screenTop, float screenBottom, float alpha) const;

		// Fade amount of the FEVER CHANCE gauge and background dim (0..1).
		float getGaugeAlpha() const { return gaugeAlpha; }

	private:
		FeverVideo bannerFever;
		FeverVideo bannerSuper;
		FeverVideo superFrame;
		FeverVideo particles;
		FeverVideo chanceBurst;
		FeverVideo gaugeFlash;
		unsigned int frameTexture{ 0 };
		unsigned int rainbowTexture{ 0 };
		unsigned int gaugeFrameTexture{ 0 };
		unsigned int gaugeGlowTexture{ 0 };
		unsigned int dimTexture{ 0 };
		int loadedBannerMode{ -1 };
		bool assetsLoaded{ false };
		bool gaugeAssetsLoaded{ false };
		bool inFever{ false };
		bool inChanceGauge{ false };
		float gaugeAlpha{ 0.0f };
		float frameAlpha{ 1.0f };
		float gaugeDisplayedProgress{ 0.0f };
		double localTime{ 0.0 };
		double gaugeTime{ 0.0 };
		double gaugeLastTime{ -1.0 };
		double flashStartTime{ -1.0 };
		double flashElapsed{ -1.0 };
		float gaugeFillY{ 1080.0f };

		void loadAssets();
		void loadGaugeAssets();
	};
}
