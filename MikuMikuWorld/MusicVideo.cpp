#include "MusicVideo.h"
#include "File.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <utility>

namespace MikuMikuWorld
{
	void getMusicVideoSize(float targetWidth, float targetHeight, float videoAspect, bool spanFullWidth, float& width, float& height)
	{
		if (videoAspect <= 0.0f || targetWidth <= 0.0f || targetHeight <= 0.0f)
		{
			width = targetWidth;
			height = targetHeight;
			return;
		}

		const float targetAspect = targetWidth / targetHeight;
		// Fit matches the width only when the video is wider than the area, which leaves bars on the top and bottom.
		// Span full width matches the width when the video is narrower than the area, which fills the width and crops the top and bottom.
		// Otherwise the height is matched. The aspect ratio is kept in both modes.
		const bool matchWidth = spanFullWidth ? videoAspect < targetAspect : videoAspect >= targetAspect;
		width = matchWidth ? targetWidth : targetHeight * videoAspect;
		height = matchWidth ? targetWidth / videoAspect : targetHeight;
	}

	MusicVideo::~MusicVideo()
	{
		releaseTexture();
	}

	MusicVideo::MusicVideo(MusicVideo&& other) noexcept :
		filename{ std::move(other.filename) }, decoder{ std::move(other.decoder) },
		texture{ std::exchange(other.texture, 0) }, inRange{ other.inRange }, missingFile{ other.missingFile }
	{
	}

	MusicVideo& MusicVideo::operator=(MusicVideo&& other) noexcept
	{
		if (this != &other)
		{
			releaseTexture();
			filename = std::move(other.filename);
			decoder = std::move(other.decoder);
			texture = std::exchange(other.texture, 0);
			inRange = other.inRange;
			missingFile = other.missingFile;
		}

		return *this;
	}

	void MusicVideo::releaseTexture()
	{
		// The editor can outlive the OpenGL context during application shutdown
		if (texture != 0 && glfwGetCurrentContext())
			glDeleteTextures(1, &texture);

		texture = 0;
	}

	void MusicVideo::load(const std::string& newFilename)
	{
		decoder.reset();
		releaseTexture();
		filename = newFilename;
		inRange = false;
		missingFile = false;

		if (filename.empty())
			return;

		missingFile = !IO::File::exists(filename);
		if (!missingFile)
			decoder = std::make_unique<VideoDecoder>(filename, 0.0);
	}

	bool MusicVideo::hasLoadFailed() const
	{
		return missingFile || (decoder && decoder->getStatus() == VideoDecoderStatus::Failed);
	}

	float MusicVideo::getDisplayAspect() const
	{
		return decoder ? decoder->getDisplayAspect() : 1.0f;
	}

	void MusicVideo::update(double seconds)
	{
		if (!decoder || decoder->getStatus() != VideoDecoderStatus::Ready)
		{
			inRange = false;
			return;
		}

		const double duration = decoder->getDuration();
		inRange = seconds >= 0.0 && (duration <= 0.0 || seconds <= duration);
		if (inRange)
			decoder->setTargetTime(seconds);

		if (const unsigned char* pixels = decoder->acquireFrame())
			uploadFrame(pixels);
	}

	void MusicVideo::updateSync(double seconds)
	{
		if (!decoder || decoder->getStatus() == VideoDecoderStatus::Failed)
		{
			inRange = false;
			return;
		}

		// A negative time keeps the video hidden, so decode the first frame instead.
		const unsigned char* pixels = decoder->decodeFrameSync(std::max(seconds, 0.0));
		if (!pixels)
		{
			inRange = false;
			return;
		}

		const double duration = decoder->getDuration();
		inRange = seconds >= 0.0 && (duration <= 0.0 || seconds <= duration);
		if (inRange)
			uploadFrame(pixels);
	}

	void MusicVideo::uploadFrame(const unsigned char* pixels)
	{
		const int width = decoder->getWidth();
		const int height = decoder->getHeight();
		const bool created = texture == 0;

		if (created)
		{
			glGenTextures(1, &texture);
			glBindTexture(GL_TEXTURE_2D, texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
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
}
