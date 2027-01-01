#pragma once
#include <string>

struct ImDrawList;
struct ImFontAtlas;

namespace MikuMikuWorld
{
	class ScoreContext;

	// Opening info card and ALL PERFECT animation for MP4 exports,
	// based on SekaiSL's MusicInfoView / ComboView and sekai-mmw-preview's overlay timing.
	namespace ExportOverlay
	{
		constexpr float MIN_LEAD_IN_SEC = 9.0f;
		constexpr float HUD_INTRO_DURATION_SEC = 5.0f;
		constexpr float INTRO_PLAYFIELD_FADE_IN_SEC = 1.8f;
		// White cover fades to the info card in a linear 1 s fade, starting at once.
		constexpr float INTRO_ENTER_FADE_SEC = 1.0f;
		constexpr float INTRO_EXIT_FADE_SEC = 0.56f;
		constexpr float AP_EFFECT_DURATION_SEC = 10.3f;
		// The ALL PERFECT result fades to full black this many seconds after it starts.
		constexpr float AP_RESULT_BLACKOUT_SEC = 5.0f;
		constexpr float AP_RESULT_FADE_SEC = 1.0f;

		struct IntroCardData
		{
			std::string title;
			std::string description1;
			std::string description2;
			std::string collaborationLabel;
			std::string difficulty;
			unsigned int coverTexture{ 0 };
			bool hasMusicVideo{ false };
		};

		// Adds the info card fonts to the atlas. Call it from ImGuiManager::buildFonts.
		void loadFonts(ImFontAtlas* atlas);

		// Output time in seconds at which chart time 0 starts.
		double getLeadInSeconds(const ScoreContext& context);

		IntroCardData buildIntroCard(const ScoreContext& context, bool showDesigner = false, const std::string& designerTag = std::string());

		// 0 while the info card shows, then ramps to 1 for the lane and HUD fade-in.
		float getPlayfieldVisibility(double outputTimeSeconds);

		// Draws the white-to-card enter fade and the info card.
		void drawIntro(ImDrawList* drawList, const IntroCardData& intro, double outputTimeSeconds, float width, float height);

		// Draws the result dim and the ALL PERFECT animation. apStartSeconds is the output time where the result starts.
		void drawAllPerfect(ImDrawList* drawList, double outputTimeSeconds, double apStartSeconds, float width, float height);

		// Draws the "Rendered by MikuMikuWorld" watermark at the bottom left of the frame at 50% opacity.
		void drawWatermark(ImDrawList* drawList, float width, float height);
	}
}
