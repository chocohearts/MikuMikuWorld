// Web build MP4 exporter: hands frames to mmw_webcodecs.js (VideoEncoder + MP4 muxer) instead of FFmpeg.
#ifdef __EMSCRIPTEN__

#include "../../PreviewExporter.h"
#include <emscripten.h>
#include <algorithm>
#include <cmath>
#include <memory>

EM_JS(void, mmw_wc_start, (const char* filename, int width, int height, int fps, double duration, int quality), {
	MMWWebCodecs.start(UTF8ToString(filename), width, height, fps, duration, quality);
});
EM_JS(int, mmw_wc_available, (), {
	return (typeof MMWWebCodecs !== 'undefined' && typeof VideoEncoder !== 'undefined') ? 1 : 0;
});
EM_JS(int, mmw_wc_can_accept, (), {
	return (typeof MMWWebCodecs !== 'undefined' && MMWWebCodecs.canAccept()) ? 1 : 0;
});
EM_JS(int, mmw_wc_submit, (const unsigned char* pixels, int size, int frameIndex), {
	return MMWWebCodecs.submit(pixels, size, frameIndex) ? 1 : 0;
});
EM_JS(void, mmw_wc_finish, (), {
	MMWWebCodecs.finish();
});
EM_JS(int, mmw_wc_state, (), {
	return typeof MMWWebCodecs !== 'undefined' ? MMWWebCodecs.state : 4;
});
EM_JS(void, mmw_wc_cancel, (), {
	if (typeof MMWWebCodecs !== 'undefined') MMWWebCodecs.cancel();
});
EM_JS(int, mmw_wc_encoded, (), {
	return typeof MMWWebCodecs !== 'undefined' ? MMWWebCodecs.encoded : 0;
});
EM_JS(int, mmw_wc_total, (), {
	return typeof MMWWebCodecs !== 'undefined' ? MMWWebCodecs.totalFrames : 0;
});
EM_JS(void, mmw_wc_error, (char* out, int outSize), {
	var message = (typeof MMWWebCodecs !== 'undefined' && MMWWebCodecs.error) ? MMWWebCodecs.error : '';
	stringToUTF8(message, out, outSize);
});

namespace MikuMikuWorld
{
	namespace
	{
		// States from mmw_webcodecs.js
		constexpr int WC_RUNNING = 1;
		constexpr int WC_DONE = 3;
		constexpr int WC_FAILED = 4;
		constexpr int WC_CANCELLED = 5;

		std::string readWebCodecsError()
		{
			char buffer[512]{ 0 };
			mmw_wc_error(buffer, static_cast<int>(sizeof(buffer)));
			return std::string(buffer);
		}
	}

	struct PreviewExporter::Impl
	{
		std::string filename;
		std::string error;
		int totalFrames{ 0 };
		int frameIndex{ 0 };
		bool started{ false };
		bool finished{ false };
		bool succeeded{ false };
		bool localFailed{ false };
	};

	bool PreviewExporter::isAvailable()
	{
		return mmw_wc_available() != 0;
	}

	PreviewExporter::PreviewExporter() : impl{ std::make_unique<Impl>() } {}

	PreviewExporter::~PreviewExporter()
	{
		if (impl && impl->started && !impl->finished)
			mmw_wc_cancel();
	}

	bool PreviewExporter::start(const std::string& filename, const PreviewExportOptions& options, double durationSeconds, const PreviewExportAudio&)
	{
		if (!isAvailable())
		{
			impl->error = "MP4 export needs WebCodecs (VideoEncoder), which this browser does not provide.";
			return false;
		}

		impl->filename = filename;
		impl->error.clear();
		impl->totalFrames = std::max(1, static_cast<int>(std::ceil(durationSeconds * options.fps - 1e-9)));
		impl->frameIndex = 0;
		impl->started = true;
		impl->finished = false;
		impl->succeeded = false;
		impl->localFailed = false;

		mmw_wc_start(filename.c_str(), options.width, options.height, options.fps, durationSeconds, options.quality);
		return true;
	}

	bool PreviewExporter::canAcceptFrame() const
	{
		if (!impl->started || impl->finished || impl->localFailed)
			return false;

		return mmw_wc_can_accept() != 0;
	}

	bool PreviewExporter::submitFrame(std::vector<uint8_t>&& rgbaBottomUp)
	{
		if (!canAcceptFrame())
			return false;

		if (mmw_wc_submit(rgbaBottomUp.data(), static_cast<int>(rgbaBottomUp.size()), impl->frameIndex) == 0)
		{
			impl->localFailed = true;
			impl->error = readWebCodecsError();
			return false;
		}

		++impl->frameIndex;
		return true;
	}

	bool PreviewExporter::finish(std::string& error)
	{
		if (impl->finished)
		{
			error = impl->error;
			return impl->succeeded;
		}

		if (!impl->started)
		{
			impl->error = "MP4 export was not started.";
			error = impl->error;
			return false;
		}

		mmw_wc_finish();

		// flush() and muxing in the browser are asynchronous. The web build runs single-threaded with
		// Asyncify, so sleep in small steps until the encoder reports done or failed.
		int state = mmw_wc_state();
		while (state != WC_DONE && state != WC_FAILED && state != WC_CANCELLED)
		{
			emscripten_sleep(5);
			state = mmw_wc_state();
		}

		impl->finished = true;
		if (state == WC_DONE)
		{
			impl->succeeded = true;
			return true;
		}

		impl->error = readWebCodecsError();
		if (impl->error.empty())
			impl->error = state == WC_CANCELLED ? "MP4 export was cancelled." : "MP4 export failed.";
		error = impl->error;
		return false;
	}

	void PreviewExporter::cancel()
	{
		if (impl->started && !impl->finished)
			mmw_wc_cancel();
		impl->finished = true;
		impl->localFailed = false;
	}

	bool PreviewExporter::hasFailed() const
	{
		if (!impl->started || impl->finished)
			return false;

		return impl->localFailed || mmw_wc_state() == WC_FAILED;
	}

	std::string PreviewExporter::getError() const
	{
		if (!impl->error.empty())
			return impl->error;
		return readWebCodecsError();
	}

	int PreviewExporter::getTotalFrames() const
	{
		return impl->totalFrames;
	}

	int PreviewExporter::getEncodedFrames() const
	{
		return impl->started && !impl->finished ? mmw_wc_encoded() : impl->frameIndex;
	}

	double PreviewExporter::getProgress() const
	{
		const int total = impl->totalFrames;
		return total > 0 ? std::clamp(static_cast<double>(getEncodedFrames()) / total, 0.0, 1.0) : 0.0;
	}
}

#endif // __EMSCRIPTEN__
