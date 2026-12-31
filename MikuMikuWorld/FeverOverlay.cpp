#include "FeverOverlay.h"
#include "Application.h"
#include "File.h"
#include "IO.h"
#include "PreviewEngine.h"
#include "ResourceManager.h"
#include "Rendering/Renderer.h"
#include "Rendering/Shader.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace MikuMikuWorld
{
	namespace
	{
		constexpr const char* FEVER_ASSET_DIR = "res/editor/overlay/fever/";
		constexpr const char* BANNER_FEVER_FILE = "fx_fever_v2.mp4";
		constexpr const char* BANNER_SUPER_FILE = "fx_super_fever_v2.mp4";
		constexpr const char* SUPER_FRAME_FILE = "fx_super_fever_frame.mp4";
		constexpr const char* FRAME_FILE = "fx_fever_frame.mp4";
		constexpr const char* PARTICLES_FILE = "fx_fever_frame_pt.mp4";
		constexpr const char* RAINBOW_FILE = "rainbow.png";
		constexpr const char* GAUGE_FRAME_FILE = "t.png";
		constexpr const char* GAUGE_GLOW_FILE = "fx_fever_gauge.mp4";
		constexpr const char* CHANCE_BURST_FILE = "fx_fever_chance_v2.mp4";
		constexpr const char* GAUGE_FLASH_FILE = "fx_fever_gauge_flash_v2.mp4";

		// The fever tag marks the FEVER CHANCE period: the gauge appears at the tag start and the fever starts
		// at the tag end. The fever lasts 10 seconds, like the reference fever (frames 1501-2101, 600 frames).
		constexpr double FEVER_DURATION_SECONDS = 10.0;
		// The FEVER CHANCE gauge, the background dim and the rainbow frame fade in and out over this time.
		constexpr double GAUGE_FADE_SECONDS = 0.25;
		// The gauge fill eases out toward the hit progress with this time constant, so each fill step rises
		// slowly instead of jumping. A time jump larger than the reset gap snaps the fill to the progress.
		constexpr double GAUGE_FILL_TIME_CONSTANT = 0.4;
		constexpr double GAUGE_FILL_RESET_GAP = 0.25;
		// The background is dimmed by 60% during FEVER CHANCE.
		constexpr float CHANCE_DIM_ALPHA = 0.6f;

		// The reference overlay is designed on a 1920x1080 screen.
		constexpr float FEVER_DESIGN_WIDTH = 1920.0f;
		constexpr float FEVER_DESIGN_HEIGHT = 1080.0f;

		// In the reference overlay the lane texture (lane_full.png, 2048x1176) is drawn at 107% zoom, centred at
		// (960, 626.5) of the design screen. The preview draws the same lane texture into the stage rectangle
		// (see drawStage(): STAGE_TEX_WIDTH x STAGE_TEX_HEIGHT into STAGE_WORLD_WIDTH x STAGE_WORLD_HEIGHT).
		// Mapping the design through the lane keeps the gauge and the FEVER videos glued to the lane, like the
		// reference, at any preview aspect ratio.
		constexpr float REF_LANE_ZOOM = 1.07f;
		constexpr float REF_LANE_LEFT = 960.0f - (Engine::STAGE_TEX_WIDTH * 0.5f) * REF_LANE_ZOOM;
		constexpr float REF_LANE_TOP = 626.5f - (Engine::STAGE_TEX_HEIGHT * 0.5f) * REF_LANE_ZOOM;
		constexpr float STAGE_WORLD_WIDTH = (Engine::STAGE_TEX_WIDTH / Engine::STAGE_LANE_WIDTH) * Engine::STAGE_NUM_LANES;
		constexpr float STAGE_WORLD_LEFT = -STAGE_WORLD_WIDTH * 0.5f;
		constexpr float STAGE_WORLD_TOP = Engine::STAGE_LANE_TOP / Engine::STAGE_LANE_HEIGHT;
		constexpr float STAGE_WORLD_HEIGHT = Engine::STAGE_TEX_HEIGHT / Engine::STAGE_LANE_HEIGHT;

		constexpr float designToLaneX(float designX)
		{
			return STAGE_WORLD_LEFT + ((designX - REF_LANE_LEFT) / REF_LANE_ZOOM) * (STAGE_WORLD_WIDTH / Engine::STAGE_TEX_WIDTH);
		}

		constexpr float designToLaneY(float designY)
		{
			return STAGE_WORLD_TOP + ((designY - REF_LANE_TOP) / REF_LANE_ZOOM) * (STAGE_WORLD_HEIGHT / Engine::STAGE_TEX_HEIGHT);
		}

		// Tick marks on the gauge, in pixels of the 1920x1080 reference design from its top edge (measured from
		// t.png): the FEVER! mark on the arms and the SUPER FEVER!! mark above it. The gauge fills from the
		// bottom of the screen up to the mark of the selected fever type as the notes of the fever tag are tapped.
		constexpr float FEVER_MARK_Y = 225.0f;
		constexpr float SUPER_FEVER_MARK_Y = 100.0f;
		constexpr float GAUGE_EMPTY_Y = FEVER_DESIGN_HEIGHT;
		// Part of the SUPER FEVER gauge fill at which the gauge reaches the FEVER! mark.
		constexpr float FEVER_MARK_PROGRESS = (GAUGE_EMPTY_Y - FEVER_MARK_Y) / (GAUGE_EMPTY_Y - SUPER_FEVER_MARK_Y);

		// rainbow.png is shown at 850% zoom in the reference and turns twice during the 10 second fever.
		constexpr float RAINBOW_SIZE = 268.0f;
		constexpr float RAINBOW_ZOOM = 8.5f;
		constexpr float RAINBOW_START_DEGREES = 720.0f;
		constexpr float RAINBOW_DEGREES_PER_SECOND = -144.0f;

		void configureVideoTexture()
		{
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		}

		// Decodes the first frame of a video into a static texture. Returns 0 when decoding is not available.
		unsigned int loadFirstFrameTexture(const std::string& filename)
		{
			if (!IO::File::exists(filename))
				return 0;

			VideoDecoder decoder(filename, 0.0);
			const unsigned char* pixels = decoder.decodeFrameSync(0.0);
			if (!pixels || decoder.getWidth() <= 0 || decoder.getHeight() <= 0)
				return 0;

			unsigned int texture = 0;
			glGenTextures(1, &texture);
			glBindTexture(GL_TEXTURE_2D, texture);
			configureVideoTexture();
			glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
			glPixelStorei(GL_UNPACK_ROW_LENGTH, decoder.getStride() / 4);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, decoder.getWidth(), decoder.getHeight(), 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
			glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
			glBindTexture(GL_TEXTURE_2D, 0);
			return texture;
		}

		// A 1x1 white texture for solid color quads, such as the FEVER CHANCE background dim.
		unsigned int createSolidTexture()
		{
			unsigned int texture = 0;
			const unsigned char pixel[4] = { 255, 255, 255, 255 };
			glGenTextures(1, &texture);
			glBindTexture(GL_TEXTURE_2D, texture);
			configureVideoTexture();
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
			glBindTexture(GL_TEXTURE_2D, 0);
			return texture;
		}
	}

	FeverVideo::~FeverVideo()
	{
		releaseTexture();
	}

	void FeverVideo::releaseTexture()
	{
		// The editor can outlive the OpenGL context during application shutdown
		if (texture != 0 && glfwGetCurrentContext())
			glDeleteTextures(1, &texture);
		texture = 0;
	}

	bool FeverVideo::load(const std::string& filename)
	{
		decoder.reset();
		releaseTexture();
		missing = !IO::File::exists(filename);
		if (missing)
			return false;

		decoder = std::make_unique<VideoDecoder>(filename, 0.0);
		return true;
	}

	void FeverVideo::update(double seconds, bool sync, bool loop)
	{
		if (!decoder || decoder->getStatus() != VideoDecoderStatus::Ready)
			return;

		const double duration = decoder->getDuration();
		double target = std::max(seconds, 0.0);
		if (loop && duration > 0.0)
			target = std::fmod(target, duration);

		if (sync)
		{
			if (duration > 0.0)
				target = std::min(target, duration);
			if (const unsigned char* pixels = decoder->decodeFrameSync(target))
				uploadFrame(pixels);
		}
		else
		{
			decoder->setTargetTime(target);
			if (const unsigned char* pixels = decoder->acquireFrame())
				uploadFrame(pixels);
		}
	}

	void FeverVideo::uploadFrame(const unsigned char* pixels)
	{
		const int width = decoder->getWidth();
		const int height = decoder->getHeight();
		const bool created = texture == 0;

		if (created)
		{
			glGenTextures(1, &texture);
			glBindTexture(GL_TEXTURE_2D, texture);
			configureVideoTexture();
		}
		else
		{
			glBindTexture(GL_TEXTURE_2D, texture);
		}

		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, decoder->getStride() / 4);

		if (created)
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
		else
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);

		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
		glBindTexture(GL_TEXTURE_2D, 0);
	}

	FeverOverlay::~FeverOverlay()
	{
		if (frameTexture != 0 && glfwGetCurrentContext())
			glDeleteTextures(1, &frameTexture);
		frameTexture = 0;
		if (gaugeGlowTexture != 0 && glfwGetCurrentContext())
			glDeleteTextures(1, &gaugeGlowTexture);
		gaugeGlowTexture = 0;
		if (dimTexture != 0 && glfwGetCurrentContext())
			glDeleteTextures(1, &dimTexture);
		dimTexture = 0;
	}

	void FeverOverlay::loadAssets()
	{
		if (assetsLoaded)
			return;
		assetsLoaded = true;

		const std::string dir = std::string(Application::getAppDir()) + FEVER_ASSET_DIR;
		// The frame video only pulses slightly, so the first frame is used as a static frame shape.
		frameTexture = loadFirstFrameTexture(dir + FRAME_FILE);
		particles.load(dir + PARTICLES_FILE);
		superFrame.load(dir + SUPER_FRAME_FILE);

		const int rainbowIndex = ResourceManager::getTextureByFilename(dir + RAINBOW_FILE);
		if (rainbowIndex >= 0)
			rainbowTexture = ResourceManager::textures[static_cast<size_t>(rainbowIndex)].getID();
	}

	void FeverOverlay::loadGaugeAssets()
	{
		if (gaugeAssetsLoaded)
			return;
		gaugeAssetsLoaded = true;

		const std::string dir = std::string(Application::getAppDir()) + FEVER_ASSET_DIR;
		const int frameIndex = ResourceManager::getTextureByFilename(dir + GAUGE_FRAME_FILE);
		if (frameIndex >= 0)
			gaugeFrameTexture = ResourceManager::textures[static_cast<size_t>(frameIndex)].getID();

		// The gauge glow video is static, so the first frame is used as a static glow.
		gaugeGlowTexture = loadFirstFrameTexture(dir + GAUGE_GLOW_FILE);
		chanceBurst.load(dir + CHANCE_BURST_FILE);
		gaugeFlash.load(dir + GAUGE_FLASH_FILE);
		if (dimTexture == 0)
			dimTexture = createSolidTexture();
	}

	void FeverOverlay::update(int liveMode, int feverType, double chartTimeSeconds, double feverStartSeconds, double feverEndSeconds,
		float gaugeProgress, bool sync)
	{
		inFever = false;
		inChanceGauge = false;
		gaugeAlpha = 0.0f;
		frameAlpha = 1.0f;
		flashElapsed = -1.0;
		// FEVER animations only exist in Multi Live. Solo Live has no fever.
		if (liveMode != LiveModeMulti)
		{
			flashStartTime = -1.0;
			gaugeLastTime = -1.0;
			return;
		}
		if (!(feverEndSeconds > feverStartSeconds))
		{
			flashStartTime = -1.0;
			gaugeLastTime = -1.0;
			return;
		}

		// The gauge flash is a one-shot at the FEVER! milestone. Reset it when the fever type is not SUPER
		// FEVER, or when the time moves back before the tag or before the flash start, so it triggers again.
		if (feverType != FeverTypeSuper)
			flashStartTime = -1.0;
		else if (flashStartTime >= 0.0 && (chartTimeSeconds < feverStartSeconds || chartTimeSeconds < flashStartTime))
			flashStartTime = -1.0;

		// The FEVER CHANCE gauge appears at the fever tag start, fades in for 0.25 seconds, and fades out
		// for 0.25 seconds starting when the tag ends.
		const double gaugeFadeEndSeconds = feverEndSeconds + GAUGE_FADE_SECONDS;
		if (chartTimeSeconds >= feverStartSeconds && chartTimeSeconds < gaugeFadeEndSeconds)
		{
			const float fadeIn = static_cast<float>((chartTimeSeconds - feverStartSeconds) / GAUGE_FADE_SECONDS);
			const float fadeOut = static_cast<float>((gaugeFadeEndSeconds - chartTimeSeconds) / GAUGE_FADE_SECONDS);
			gaugeAlpha = std::clamp(std::min(fadeIn, fadeOut), 0.0f, 1.0f);
			inChanceGauge = gaugeAlpha > 0.001f;

			if (inChanceGauge)
			{
				loadGaugeAssets();

				gaugeTime = chartTimeSeconds - feverStartSeconds;
				chanceBurst.update(gaugeTime, sync, false);

				// Every note reached fills the gauge a step up, from the bottom of the lane to the FEVER! or
				// SUPER FEVER!! mark. Long notes fill it over their whole length.
				const float progress = std::clamp(gaugeProgress, 0.0f, 1.0f);
				const float markY = feverType == FeverTypeSuper ? SUPER_FEVER_MARK_Y : FEVER_MARK_Y;

				// The fill eases out toward the progress, so it rises slowly instead of jumping. It snaps
				// when the gauge appears, when the progress goes down, or after a time jump.
				const double deltaTime = gaugeLastTime >= 0.0 ? chartTimeSeconds - gaugeLastTime : 0.0;
				if (gaugeLastTime < 0.0 || deltaTime < 0.0 || deltaTime > GAUGE_FILL_RESET_GAP || progress < gaugeDisplayedProgress)
					gaugeDisplayedProgress = progress;
				else if (deltaTime > 0.0)
				{
					const float blend = 1.0f - std::exp(-static_cast<float>(deltaTime / GAUGE_FILL_TIME_CONSTANT));
					gaugeDisplayedProgress += (progress - gaugeDisplayedProgress) * blend;
				}
				gaugeLastTime = chartTimeSeconds;

				gaugeFillY = GAUGE_EMPTY_Y + (markY - GAUGE_EMPTY_Y) * gaugeDisplayedProgress;

				// In SUPER FEVER mode the gauge passes the FEVER! mark on its way to the SUPER FEVER!! mark.
				// The gauge flashes once when it reaches the FEVER! mark. In FEVER mode the gauge ends at the
				// mark together with the tag, so it does not flash.
				if (flashStartTime < 0.0 && feverType == FeverTypeSuper && progress >= FEVER_MARK_PROGRESS &&
					chartTimeSeconds < feverEndSeconds)
					flashStartTime = chartTimeSeconds;

				if (flashStartTime >= 0.0)
				{
					flashElapsed = chartTimeSeconds - flashStartTime;
					const double flashDuration = gaugeFlash.getDuration();
					if (flashElapsed >= 0.0 && (flashDuration <= 0.0 || flashElapsed < flashDuration))
						gaugeFlash.update(flashElapsed, sync, false);
				}
			}
		}
		else
			gaugeLastTime = -1.0;

		// The fever starts at the fever tag end and lasts for the reference fever time. The rainbow frame
		// fades in over 0.25 seconds at the fever start and fades out over 0.25 seconds after the fever ends,
		// like the gauge.
		localTime = chartTimeSeconds - feverEndSeconds;
		const double feverFadeEndSeconds = FEVER_DURATION_SECONDS + GAUGE_FADE_SECONDS;
		if (localTime < 0.0 || localTime >= feverFadeEndSeconds)
			return;

		inFever = true;
		loadAssets();

		const float frameFadeIn = static_cast<float>(localTime / GAUGE_FADE_SECONDS);
		const float frameFadeOut = static_cast<float>((feverFadeEndSeconds - localTime) / GAUGE_FADE_SECONDS);
		frameAlpha = std::clamp(std::min(frameFadeIn, frameFadeOut), 0.0f, 1.0f);

		const int mode = feverType == FeverTypeSuper ? FeverTypeSuper : FeverTypeFever;
		if (loadedBannerMode != mode)
		{
			const std::string dir = std::string(Application::getAppDir()) + FEVER_ASSET_DIR;
			if (mode == FeverTypeSuper)
				bannerSuper.load(dir + BANNER_SUPER_FILE);
			else
				bannerFever.load(dir + BANNER_FEVER_FILE);
			loadedBannerMode = mode;
		}

		if (localTime >= FEVER_DURATION_SECONDS)
			return;

		// The FEVER! or SUPER FEVER!!! burst plays once at the start of the fever.
		FeverVideo& banner = mode == FeverTypeSuper ? bannerSuper : bannerFever;
		const double bannerDuration = banner.getDuration();
		if (bannerDuration <= 0.0 || localTime < bannerDuration)
			banner.update(localTime, sync, false);

		// SUPER FEVER also plays a white frame flash over the rainbow frame.
		if (mode == FeverTypeSuper)
		{
			const double superFrameDuration = superFrame.getDuration();
			if (superFrameDuration <= 0.0 || localTime < superFrameDuration)
				superFrame.update(localTime, sync, false);
		}

		// The frame and sparkles stay for the whole fever. The sparkles loop.
		particles.update(localTime, sync, true);
	}

	void FeverOverlay::drawLane(Renderer* renderer, const DirectX::XMMATRIX& viewProjection, float screenLeft, float screenRight,
		float screenTop, float screenBottom, float alpha) const
	{
		if ((!inFever && !inChanceGauge) || alpha <= 0.001f)
			return;

		const int basicShaderIndex = ResourceManager::getShader("basic2d");
		if (basicShaderIndex == -1)
			return;

		Shader* basicShader = ResourceManager::shaders[basicShaderIndex];
		// The gauge, the FEVER CHANCE! burst and the FEVER! burst use the 1920x1080 design mapped through
		// the lane (see designToLaneX/Y), so they stay glued to the lane under the notes and particles.
		const auto lanePositions = Engine::quadvPos(designToLaneX(0.0f), designToLaneX(FEVER_DESIGN_WIDTH),
			designToLaneY(0.0f), designToLaneY(FEVER_DESIGN_HEIGHT));
		const auto uv = Engine::quadvPos(0.0f, 1.0f, 0.0f, 1.0f);
		const DirectX::XMMATRIX identity = DirectX::XMMatrixIdentity();
		const DirectX::XMFLOAT4 color{ 1.0f, 1.0f, 1.0f, alpha };
		// Additive blending ignores vertex alpha, so the gauge fades with its RGB color.
		const DirectX::XMFLOAT4 gaugeColor{ 1.0f, 1.0f, 1.0f, alpha * gaugeAlpha };
		const float gaugeAdditive = alpha * gaugeAlpha;
		const DirectX::XMFLOAT4 gaugeAdditiveColor{ gaugeAdditive, gaugeAdditive, gaugeAdditive, 1.0f };

		basicShader->use();
		basicShader->setMatrix4("projection", viewProjection);

		// The reference layers are additive: the black background of the videos adds nothing.
		const auto drawAdditiveQuad = [&](unsigned int texture, const std::array<DirectX::XMFLOAT4, 4>& quadPositions,
			const DirectX::XMFLOAT4& quadColor)
		{
			renderer->beginBatch();
			renderer->pushQuad(quadPositions, uv, identity, quadColor, static_cast<int>(texture), 0);
			renderer->endBatchWithBlending(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
		};

		// FEVER CHANCE gauge (Multi Live), glued to the lane like the reference overlay.
		if (inChanceGauge && gaugeAlpha > 0.001f)
		{
			// t.png is the gauge frame with the FEVER! and SUPER FEVER!! markers; it has alpha and is
			// drawn normally over the lane.
			if (gaugeFrameTexture != 0)
			{
				renderer->beginBatch();
				renderer->pushQuad(lanePositions, uv, identity, gaugeColor, static_cast<int>(gaugeFrameTexture), 0);
				renderer->endBatch();
			}

			// The gauge fill: only the part of the glowing arms below the fill line is drawn, so the gauge
			// fills up from the bottom of the lane to the FEVER! or SUPER FEVER!! mark. The glow is additive.
			if (gaugeGlowTexture != 0 && gaugeFillY < GAUGE_EMPTY_Y - 0.5f)
			{
				const float fillV = gaugeFillY / FEVER_DESIGN_HEIGHT;
				const float fillTop = designToLaneY(gaugeFillY);
				const auto fillPositions = Engine::quadvPos(designToLaneX(0.0f), designToLaneX(FEVER_DESIGN_WIDTH),
					fillTop, designToLaneY(FEVER_DESIGN_HEIGHT));
				const auto fillUV = Engine::quadvPos(0.0f, 1.0f, fillV, 1.0f);
				renderer->beginBatch();
				renderer->pushQuad(fillPositions, fillUV, identity, gaugeAdditiveColor, static_cast<int>(gaugeGlowTexture), 0);
				renderer->endBatchWithBlending(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
			}

			// The gauge flashes once when it reaches the FEVER! mark (SUPER FEVER only).
			const double flashDuration = gaugeFlash.getDuration();
			if (flashElapsed >= 0.0 && gaugeFlash.getTexture() != 0 && (flashDuration <= 0.0 || flashElapsed < flashDuration))
				drawAdditiveQuad(gaugeFlash.getTexture(), lanePositions, gaugeAdditiveColor);

			// FEVER CHANCE! burst plays once when the gauge appears.
			const double burstDuration = chanceBurst.getDuration();
			if (chanceBurst.getTexture() != 0 && (burstDuration <= 0.0 || gaugeTime < burstDuration))
				drawAdditiveQuad(chanceBurst.getTexture(), lanePositions, gaugeAdditiveColor);
		}

		// FEVER! or SUPER FEVER!!! burst.
		if (inFever)
		{
			const FeverVideo& banner = loadedBannerMode == FeverTypeSuper ? bannerSuper : bannerFever;
			const double bannerDuration = banner.getDuration();
			if (localTime < FEVER_DURATION_SECONDS && banner.getTexture() != 0 && (bannerDuration <= 0.0 || localTime < bannerDuration))
				drawAdditiveQuad(banner.getTexture(), lanePositions, color);
		}

		basicShader->use();
		basicShader->setMatrix4("projection", viewProjection);
	}

	void FeverOverlay::draw(Renderer* renderer, const DirectX::XMMATRIX& viewProjection, float screenLeft, float screenRight,
		float screenTop, float screenBottom, float alpha) const
	{
		if (!inFever || alpha <= 0.001f)
			return;

		const int basicShaderIndex = ResourceManager::getShader("basic2d");
		if (basicShaderIndex == -1)
			return;

		Shader* basicShader = ResourceManager::shaders[basicShaderIndex];
		// The frame layers (rainbow frame, sparkles, SUPER FEVER frame) fill the whole preview screen.
		const auto screenPositions = Engine::quadvPos(screenLeft, screenRight, screenTop, screenBottom);
		const auto uv = Engine::quadvPos(0.0f, 1.0f, 0.0f, 1.0f);
		const DirectX::XMMATRIX identity = DirectX::XMMatrixIdentity();
		const DirectX::XMFLOAT4 color{ 1.0f, 1.0f, 1.0f, alpha };

		basicShader->use();
		basicShader->setMatrix4("projection", viewProjection);

		// The reference layers are additive: the black background of the videos adds nothing.
		const auto drawAdditiveQuad = [&](unsigned int texture, const std::array<DirectX::XMFLOAT4, 4>& quadPositions,
			const DirectX::XMFLOAT4& quadColor)
		{
			renderer->beginBatch();
			renderer->pushQuad(quadPositions, uv, identity, quadColor, static_cast<int>(texture), 0);
			renderer->endBatchWithBlending(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
		};

		const bool inFeverEffect = localTime < FEVER_DURATION_SECONDS;

		// SUPER FEVER white frame flash, over the whole preview screen. It fades in over 0.25 seconds at the
		// fever start. Additive blending ignores vertex alpha, so it fades with its RGB color.
		const double superFrameDuration = superFrame.getDuration();
		if (inFeverEffect && loadedBannerMode == FeverTypeSuper && superFrame.getTexture() != 0 && (superFrameDuration <= 0.0 || localTime < superFrameDuration))
		{
			const float superFrameFade = static_cast<float>(std::clamp(localTime / GAUGE_FADE_SECONDS, 0.0, 1.0));
			drawAdditiveQuad(superFrame.getTexture(), screenPositions,
				DirectX::XMFLOAT4(superFrameFade, superFrameFade, superFrameFade, alpha));
		}

		// Rainbow frame: the rainbow gradient shows through the white frame shape and turns over time.
		// It fades in over 0.25 seconds at the fever start and fades out over 0.25 seconds after it ends.
		const int feverShaderIndex = ResourceManager::getShader("fever");
		if (frameTexture != 0 && rainbowTexture != 0 && feverShaderIndex != -1)
		{
			const DirectX::XMFLOAT4 rainbowColor{ 1.0f, 1.0f, 1.0f, alpha * frameAlpha };
			const float radians = DirectX::XMConvertToRadians(RAINBOW_START_DEGREES + RAINBOW_DEGREES_PER_SECOND * static_cast<float>(localTime));
			const float cosAngle = std::cos(radians);
			const float sinAngle = std::sin(radians);
			const float scale = RAINBOW_SIZE * RAINBOW_ZOOM;

			// Corner order of Engine::quadvPos: bottom-right, top-right, top-left, bottom-left.
			const float designX[4] = { FEVER_DESIGN_WIDTH, FEVER_DESIGN_WIDTH, 0.0f, 0.0f };
			const float designY[4] = { FEVER_DESIGN_HEIGHT, 0.0f, 0.0f, FEVER_DESIGN_HEIGHT };
			std::array<DirectX::XMFLOAT4, 4> rainbowUV{};
			for (int i = 0; i < 4; ++i)
			{
				const float x = designX[i] - FEVER_DESIGN_WIDTH * 0.5f;
				const float y = designY[i] - FEVER_DESIGN_HEIGHT * 0.5f;
				const float u = x * cosAngle + y * sinAngle;
				const float v = -x * sinAngle + y * cosAngle;
				rainbowUV[i] = { 0.5f + u / scale, 0.5f + v / scale, 0.0f, 0.0f };
			}

			Shader* feverShader = ResourceManager::shaders[feverShaderIndex];
			feverShader->use();
			feverShader->setMatrix4("projection", viewProjection);
			feverShader->setInt("baseTex", 0);
			feverShader->setInt("maskTex", 1);
			renderer->beginBatch();
			renderer->pushQuadMasked(screenPositions, rainbowUV, uv, rainbowColor, static_cast<int>(rainbowTexture), static_cast<int>(frameTexture));
			renderer->endBatchWithBlending(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);

			basicShader->use();
			basicShader->setMatrix4("projection", viewProjection);
		}

		// Sparkles along the frame.
		if (inFeverEffect && particles.getTexture() != 0)
			drawAdditiveQuad(particles.getTexture(), screenPositions, color);

		basicShader->use();
		basicShader->setMatrix4("projection", viewProjection);
	}

	void FeverOverlay::drawChanceDim(Renderer* renderer, const DirectX::XMMATRIX& viewProjection, float screenLeft, float screenRight,
		float screenTop, float screenBottom, float alpha) const
	{
		if (gaugeAlpha <= 0.001f || alpha <= 0.001f || dimTexture == 0)
			return;

		const int basicShaderIndex = ResourceManager::getShader("basic2d");
		if (basicShaderIndex == -1)
			return;

		Shader* basicShader = ResourceManager::shaders[basicShaderIndex];
		basicShader->use();
		basicShader->setMatrix4("projection", viewProjection);

		const auto screenPositions = Engine::quadvPos(screenLeft, screenRight, screenTop, screenBottom);
		const auto uv = Engine::quadvPos(0.0f, 1.0f, 0.0f, 1.0f);
		const float dimAlpha = alpha * gaugeAlpha * CHANCE_DIM_ALPHA;
		renderer->beginBatch();
		renderer->pushQuad(screenPositions, uv, DirectX::XMMatrixIdentity(),
			DirectX::XMFLOAT4(0.0f, 0.0f, 0.0f, dimAlpha), static_cast<int>(dimTexture), 0);
		renderer->endBatch();
	}
}
