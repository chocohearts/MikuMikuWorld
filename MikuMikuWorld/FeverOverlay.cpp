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
		constexpr const char* BANNER_SOLO_FILE = "fx_fever_v2.mp4";
		constexpr const char* BANNER_MULTI_FILE = "fx_super_fever_v2.mp4";
		constexpr const char* FRAME_FILE = "fx_fever_frame.mp4";
		constexpr const char* PARTICLES_FILE = "fx_fever_frame_pt.mp4";
		constexpr const char* RAINBOW_FILE = "rainbow.png";

		// The reference overlay is designed on a 1920x1080 screen. The same design is mapped onto
		// the lane rectangle of the preview stage.
		constexpr float FEVER_DESIGN_WIDTH = 1920.0f;
		constexpr float FEVER_DESIGN_HEIGHT = 1080.0f;

		// Lane rectangle in engine coordinates, the same space drawStage() uses:
		// the 12 lanes, from the top of the stage down to the judgement line.
		constexpr float LANE_LEFT = -Engine::STAGE_NUM_LANES * 0.5f;
		constexpr float LANE_RIGHT = Engine::STAGE_NUM_LANES * 0.5f;
		constexpr float LANE_TOP = Engine::STAGE_LANE_TOP / Engine::STAGE_LANE_HEIGHT;
		constexpr float LANE_BOTTOM = LANE_TOP + Engine::STAGE_LANE_BOTTOM / Engine::STAGE_LANE_HEIGHT;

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

		const int rainbowIndex = ResourceManager::getTextureByFilename(dir + RAINBOW_FILE);
		if (rainbowIndex >= 0)
			rainbowTexture = ResourceManager::textures[static_cast<size_t>(rainbowIndex)].getID();
	}

	void FeverOverlay::update(int liveMode, double chartTimeSeconds, double feverStartSeconds, double feverEndSeconds, bool sync)
	{
		inFever = false;
		if (!(feverEndSeconds > feverStartSeconds))
			return;
		if (chartTimeSeconds < feverStartSeconds || chartTimeSeconds >= feverEndSeconds)
			return;

		inFever = true;
		loadAssets();

		const int mode = liveMode == LiveModeMulti ? LiveModeMulti : LiveModeSolo;
		if (loadedBannerMode != mode)
		{
			const std::string dir = std::string(Application::getAppDir()) + FEVER_ASSET_DIR;
			if (mode == LiveModeMulti)
				bannerMulti.load(dir + BANNER_MULTI_FILE);
			else
				bannerSolo.load(dir + BANNER_SOLO_FILE);
			loadedBannerMode = mode;
		}

		localTime = chartTimeSeconds - feverStartSeconds;

		// The FEVER! / SUPER FEVER!!! burst plays once at the start of the fever.
		FeverVideo& banner = mode == LiveModeMulti ? bannerMulti : bannerSolo;
		const double bannerDuration = banner.getDuration();
		if (bannerDuration <= 0.0 || localTime < bannerDuration)
			banner.update(localTime, sync, false);

		// The frame and sparkles stay for the whole fever. The sparkles loop.
		particles.update(localTime, sync, true);
	}

	void FeverOverlay::draw(Renderer* renderer, const DirectX::XMMATRIX& viewProjection, float alpha) const
	{
		if (!inFever || alpha <= 0.001f)
			return;

		const int basicShaderIndex = ResourceManager::getShader("basic2d");
		if (basicShaderIndex == -1)
			return;

		Shader* basicShader = ResourceManager::shaders[basicShaderIndex];
		const auto positions = Engine::quadvPos(LANE_LEFT, LANE_RIGHT, LANE_TOP, LANE_BOTTOM);
		const auto uv = Engine::quadvPos(0.0f, 1.0f, 0.0f, 1.0f);
		const DirectX::XMMATRIX identity = DirectX::XMMatrixIdentity();
		const DirectX::XMFLOAT4 color{ 1.0f, 1.0f, 1.0f, alpha };

		basicShader->use();
		basicShader->setMatrix4("projection", viewProjection);

		// The reference layers are additive over the lane: the black background of the videos adds nothing.
		const auto drawAdditiveQuad = [&](unsigned int texture)
		{
			renderer->beginBatch();
			renderer->pushQuad(positions, uv, identity, color, static_cast<int>(texture), 0);
			renderer->endBatchWithBlending(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
		};

		// FEVER! (Solo Live) or SUPER FEVER!!! (Multi Live) burst.
		const FeverVideo& banner = loadedBannerMode == LiveModeMulti ? bannerMulti : bannerSolo;
		const double bannerDuration = banner.getDuration();
		if (banner.getTexture() != 0 && (bannerDuration <= 0.0 || localTime < bannerDuration))
			drawAdditiveQuad(banner.getTexture());

		// Rainbow frame: the rainbow gradient shows through the white frame shape and turns over time.
		const int feverShaderIndex = ResourceManager::getShader("fever");
		if (frameTexture != 0 && rainbowTexture != 0 && feverShaderIndex != -1)
		{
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
			renderer->pushQuadMasked(positions, rainbowUV, uv, color, static_cast<int>(rainbowTexture), static_cast<int>(frameTexture));
			renderer->endBatchWithBlending(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);

			basicShader->use();
			basicShader->setMatrix4("projection", viewProjection);
		}

		// Sparkles along the frame.
		if (particles.getTexture() != 0)
			drawAdditiveQuad(particles.getTexture());

		basicShader->use();
		basicShader->setMatrix4("projection", viewProjection);
	}
}
