#pragma once
#ifdef __EMSCRIPTEN__
#include <functional>
#include <vector>

// Touch events forwarded by mmw_touch.js to the web timeline gestures, plus browser UI state they need.
namespace MikuMikuWorld::TouchInput
{
	enum EventType : int
	{
		EventStart = 0,
		EventMove = 1,
		EventEnd = 2,
		EventCancel = 3
	};

	struct Event
	{
		int type{};
		int id{};
		float x{};
		float y{};
		int area{};     // 1 = notes timeline, 0 = other UI
		double timeMs{};
	};

	void queueEvent(int type, int id, float x, float y, int area, double timeMs);
	std::vector<Event> takeEvents();

	// Set by the timeline: returns 0 outside the timeline grid, 1 on the grid, 2 on a note.
	void setHitTest(std::function<int(float, float)> fn);
	int hitTest(float x, float y);

	// False while the fullscreen preview covers the timeline.
	void setTimelineEnabled(bool enabled);
	bool isTimelineEnabled();

	// Two-finger pans outside the timeline turn into mouse wheel input for the panel under the fingers.
	void addPanelWheel(float wheel);
	float takePanelWheel();
}
#endif
