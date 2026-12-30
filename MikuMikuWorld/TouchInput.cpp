#include "TouchInput.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>

namespace MikuMikuWorld::TouchInput
{
	namespace
	{
		std::vector<Event> pendingEvents;
		std::function<int(float, float)> hitTestFn;
		bool timelineEnabled = true;
		float panelWheel = 0.0f;
	}

	void queueEvent(int type, int id, float x, float y, int area, double timeMs)
	{
		pendingEvents.push_back({ type, id, x, y, area, timeMs });
	}

	std::vector<Event> takeEvents()
	{
		std::vector<Event> events;
		events.swap(pendingEvents);
		return events;
	}

	void setHitTest(std::function<int(float, float)> fn)
	{
		hitTestFn = std::move(fn);
	}

	int hitTest(float x, float y)
	{
		return hitTestFn ? hitTestFn(x, y) : 0;
	}

	void setTimelineEnabled(bool enabled)
	{
		timelineEnabled = enabled;
	}

	bool isTimelineEnabled()
	{
		return timelineEnabled;
	}

	void addPanelWheel(float wheel)
	{
		panelWheel += wheel;
	}

	float takePanelWheel()
	{
		const float wheel = panelWheel;
		panelWheel = 0.0f;
		return wheel;
	}
}

extern "C"
{
	// Called from mmw_touch.js.
	EMSCRIPTEN_KEEPALIVE int mmw_touch_hit(float x, float y)
	{
		return MikuMikuWorld::TouchInput::hitTest(x, y);
	}

	EMSCRIPTEN_KEEPALIVE void mmw_touch_event(int type, int id, float x, float y, int area, double timeMs)
	{
		MikuMikuWorld::TouchInput::queueEvent(type, id, x, y, area, timeMs);
	}
}
#endif
