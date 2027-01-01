#include "ExportOverlay.h"
#include "Application.h"
#include "ResourceManager.h"
#include "ScoreContext.h"
#include "File.h"
#include "ImGui/imgui.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdint>

namespace MikuMikuWorld
{
	namespace
	{
		constexpr float INTRO_BG_ALPHA = 0.82f;
		constexpr float INTRO_GRAD_ALPHA = 0.10f;
		constexpr float INTRO_GRAD_START_SEC = 1.0f;
		constexpr float INTRO_GRAD_DURATION_SEC = 2.0f;
		constexpr float INTRO_GRAD_DRAW_WIDTH = 2001.0f;
		constexpr float INTRO_GRAD_DRAW_HEIGHT = 1125.0f;
		constexpr float INTRO_GRAD_START_Y = 1500.0f;
		constexpr float INTRO_GRAD_END_Y = 0.0f;
		constexpr float INTRO_COVER_LEFT_PX = 148.0f;
		constexpr float INTRO_COVER_BOTTOM_PX = 104.0f;
		constexpr float INTRO_COVER_SIZE_PX = 350.0f;
		constexpr float INTRO_TEXT_LEFT_WITH_COVER_PX = 540.0f;
		constexpr float INTRO_TEXT_LEFT_NO_COVER_PX = 186.0f;
		constexpr float INTRO_TEXT_BOTTOM_PX = 110.0f;
		constexpr float INTRO_TEXT_BLOCK_SHIFT_Y_PX = 26.0f;
		constexpr float INTRO_DIFF_LABEL_Y_OFFSET_PX = 9.0f;
		constexpr float INTRO_TITLE_DRAW_SIZE_PX = 38.0f;
		constexpr float INTRO_TITLE_LETTER_SPACING_PX = 5.0f;
		constexpr float INTRO_DIFF_DRAW_SIZE_PX = 28.0f;
		// The difficulty card slides out from under the jacket while the white cover fades to the intro card.
		constexpr float INTRO_DIFF_SLIDE_DURATION_SEC = 2.0f;
		// PJSK UIPartsMusicCollaborationRibbon: a 40 px ribbon above the title.
		constexpr float INTRO_COLLAB_RIBBON_TOP_PX = 737.0f;
		constexpr float INTRO_COLLAB_RIBBON_HEIGHT_PX = 40.0f;
		// The ribbon starts 40 px left of the title text and pads its label by 40 px on the left.
		constexpr float INTRO_COLLAB_RIBBON_BACK_EXTEND_PX = 40.0f;
		constexpr float INTRO_COLLAB_RIBBON_TEXT_PADDING_PX = 46.0f;
		constexpr float INTRO_COLLAB_RIBBON_MAX_WIDTH_PX = 548.0f;
		constexpr float INTRO_COLLAB_TEXT_SIZE_PX = 28.0f;
		// PJSK LiveResultView: black fade lasts 0.2 s, then the result prefab spawns.
		constexpr float AP_EFFECT_DELAY_SEC = 0.2f;
		constexpr float AP_DIM_ALPHA = 0.5f;
		constexpr float UI_BASE_WIDTH = 1920.0f;
		constexpr float UI_BASE_HEIGHT = 1080.0f;
		constexpr float WATERMARK_ALPHA = 0.5f;
		constexpr float WATERMARK_DRAW_SIZE_PX = 26.0f;
		constexpr float WATERMARK_MARGIN_PX = 28.0f;
		constexpr const char* WATERMARK_TEXT = "Rendered by MikuMikuWorld";

		ImFont* gBodyFont{};
		ImFont* gTitleFont{};
		ImFont* gDifficultyFont{};
		ImFont* gWatermarkFont{};

		float clamp01(float value)
		{
			return std::max(0.0f, std::min(1.0f, value));
		}

		std::string trimText(const std::string& value)
		{
			size_t start = 0;
			size_t end = value.size();
			while (start < end && std::isspace(static_cast<unsigned char>(value[start])) != 0)
				++start;
			while (end > start && std::isspace(static_cast<unsigned char>(value[end - 1])) != 0)
				--end;
			return value.substr(start, end - start);
		}

		std::string toUpper(std::string value)
		{
			std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
			return value;
		}

		std::string normalizeDifficultyName(const std::string& value)
		{
			std::string text = toUpper(trimText(value));
			text.erase(std::remove_if(text.begin(), text.end(), [](unsigned char c) { return std::isspace(c) != 0; }), text.end());
			if (text == "0")
				return "EASY";
			if (text == "1")
				return "NORMAL";
			if (text == "2")
				return "HARD";
			if (text == "3")
				return "EXPERT";
			if (text == "4")
				return "MASTER";
			if (text == "5")
				return "APPEND";
			return text;
		}

		const Texture* getOverlayTexture(const std::string& filename)
		{
			const int textureIndex = ResourceManager::getTextureByFilename(Application::getAppDir() + "res/editor/overlay/" + filename);
			return textureIndex >= 0 ? &ResourceManager::textures[textureIndex] : nullptr;
		}

		struct UiTransform
		{
			float scale{ 1.0f };
			float offsetX{};
			float offsetY{};
		};

		UiTransform buildUiTransform(float width, float height)
		{
			UiTransform tx;
			tx.scale = std::min(width / UI_BASE_WIDTH, height / UI_BASE_HEIGHT);
			tx.offsetX = (width - UI_BASE_WIDTH * tx.scale) * 0.5f;
			tx.offsetY = (height - UI_BASE_HEIGHT * tx.scale) * 0.5f;
			return tx;
		}

		void drawImage(ImDrawList* drawList, unsigned int textureId, float x, float y, float width, float height, float alpha)
		{
			if (!drawList || textureId == 0 || width <= 0.1f || height <= 0.1f)
				return;
			const int value = static_cast<int>(std::lround(clamp01(alpha) * 255.0f));
			if (value <= 0)
				return;
			drawList->AddImage(
				static_cast<ImTextureID>(textureId),
				ImVec2(x, y),
				ImVec2(x + width, y + height),
				ImVec2(0.0f, 0.0f),
				ImVec2(1.0f, 1.0f),
				IM_COL32(255, 255, 255, value));
		}

		size_t utf8CodepointLength(unsigned char leadByte)
		{
			if ((leadByte & 0x80u) == 0)
				return 1;
			if ((leadByte & 0xE0u) == 0xC0u)
				return 2;
			if ((leadByte & 0xF0u) == 0xE0u)
				return 3;
			if ((leadByte & 0xF8u) == 0xF0u)
				return 4;
			return 1;
		}

		void drawSpacedText(ImDrawList* drawList, ImFont* font, float fontSize, ImVec2 position, ImU32 color,
			const std::string& text, float extraSpacing, float maxWidth)
		{
			if (!drawList || !font || text.empty() || (color & IM_COL32_A_MASK) == 0)
				return;

			const char* cursor = text.c_str();
			const char* end = cursor + text.size();
			float x = position.x;
			const float maxX = maxWidth > 0.0f ? position.x + maxWidth : FLT_MAX;

			while (cursor < end)
			{
				const size_t glyphLength = std::min(utf8CodepointLength(static_cast<unsigned char>(*cursor)), static_cast<size_t>(end - cursor));
				const std::string glyph(cursor, glyphLength);
				const float glyphWidth = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, glyph.c_str()).x;
				if (x + glyphWidth > maxX)
					break;
				drawList->AddText(font, fontSize, ImVec2(x, position.y), color, glyph.c_str());
				x += glyphWidth + extraSpacing;
				cursor += glyphLength;
			}
		}

		float easeOutQuad(float value)
		{
			const float clamped = clamp01(value);
			return 1.0f - (1.0f - clamped) * (1.0f - clamped);
		}

		float introCardAlpha(float outputTimeSec)
		{
			const float fadeOutStartSec = std::max(0.0f, ExportOverlay::HUD_INTRO_DURATION_SEC - ExportOverlay::INTRO_EXIT_FADE_SEC);
			if (outputTimeSec < fadeOutStartSec)
				return 1.0f;
			if (outputTimeSec < ExportOverlay::HUD_INTRO_DURATION_SEC)
				return clamp01(1.0f - (outputTimeSec - fadeOutStartSec) / std::max(0.001f, ExportOverlay::INTRO_EXIT_FADE_SEC));
			return 0.0f;
		}

		// White cover: 1 at the first frame, then a linear 1 s fade to the info card. The fade starts at once.
		float introEnterWhiteAlpha(float outputTimeSec)
		{
			if (outputTimeSec < 0.0f || outputTimeSec >= ExportOverlay::INTRO_ENTER_FADE_SEC)
				return 0.0f;
			return 1.0f - clamp01(outputTimeSec / std::max(0.001f, ExportOverlay::INTRO_ENTER_FADE_SEC));
		}

		float hash01(std::uint32_t value)
		{
			value ^= value >> 16;
			value *= 0x7feb352du;
			value ^= value >> 15;
			value *= 0x846ca68bu;
			value ^= value >> 16;
			return static_cast<float>(value & 0x00ffffffu) / static_cast<float>(0x01000000u);
		}

		struct ApCurveKey
		{
			float time;
			float value;
			float inSlope;
			float outSlope;
		};

		template <size_t N>
		float sampleApCurve(const std::array<ApCurveKey, N>& keys, float time)
		{
			if (time <= keys.front().time)
				return keys.front().value;
			if (time >= keys.back().time)
				return keys.back().value;

			for (size_t index = 0; index + 1 < keys.size(); ++index)
			{
				const ApCurveKey& left = keys[index];
				const ApCurveKey& right = keys[index + 1];
				if (time > right.time)
					continue;
				if (left.value == right.value || !std::isfinite(left.outSlope) || !std::isfinite(right.inSlope))
					return left.value;

				const float duration = right.time - left.time;
				const float t = clamp01((time - left.time) / duration);
				const float t2 = t * t;
				const float t3 = t2 * t;
				const float h00 = 2.0f * t3 - 3.0f * t2 + 1.0f;
				const float h10 = t3 - 2.0f * t2 + t;
				const float h01 = -2.0f * t3 + 3.0f * t2;
				const float h11 = t3 - t2;
				return h00 * left.value + h10 * duration * left.outSlope + h01 * right.value + h11 * duration * right.inSlope;
			}
			return keys.back().value;
		}

		template <size_t N>
		float sampleLinearCurve(const std::array<std::pair<float, float>, N>& keys, float time)
		{
			if (time <= keys.front().first)
				return keys.front().second;
			if (time >= keys.back().first)
				return keys.back().second;
			for (size_t index = 0; index + 1 < keys.size(); ++index)
			{
				const auto& left = keys[index];
				const auto& right = keys[index + 1];
				if (time > right.first)
					continue;
				const float duration = right.first - left.first;
				if (duration <= 0.0f)
					return right.second;
				const float t = clamp01((time - left.first) / duration);
				return left.second + (right.second - left.second) * t;
			}
			return keys.back().second;
		}

		void drawImageUv(ImDrawList* drawList, unsigned int textureId, float x, float y, float width, float height,
			ImVec2 uv0, ImVec2 uv1, ImU32 tint)
		{
			if (!drawList || textureId == 0 || width <= 0.1f || height <= 0.1f)
				return;
			if ((tint & IM_COL32_A_MASK) == 0)
				return;
			drawList->AddImage(static_cast<ImTextureID>(textureId), ImVec2(x, y), ImVec2(x + width, y + height), uv0, uv1, tint);
		}

		void useAdditiveBlend(const ImDrawList*, const ImDrawCmd*)
		{
			glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE);
		}

		void beginAdditive(ImDrawList* drawList)
		{
			drawList->AddCallback(useAdditiveBlend, nullptr);
		}

		void endAdditive(ImDrawList* drawList)
		{
			drawList->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
		}

		// PJSK grd_append.png (512 px horizontal gradient), sampled at 17 stops.
		constexpr int APPEND_GRADIENT_STOP_COUNT = 17;
		constexpr unsigned char APPEND_GRADIENT_STOPS[APPEND_GRADIENT_STOP_COUNT][3] =
		{
			{ 171, 147, 255 }, { 177, 147, 255 }, { 183, 146, 255 }, { 190, 144, 255 },
			{ 196, 143, 254 }, { 202, 141, 253 }, { 210, 138, 252 }, { 217, 136, 251 },
			{ 225, 133, 249 }, { 232, 130, 248 }, { 240, 128, 246 }, { 246, 126, 243 },
			{ 251, 124, 241 }, { 255, 123, 238 }, { 255, 123, 232 }, { 255, 123, 225 },
			{ 255, 124, 217 }
		};

		// PJSK MusicDifficultyAppend_Circle.mat: UIGradient shader with _Angle 315.
		// u runs from 0 (left) to 1 (right), v runs from 0 (bottom) to 1 (top).
		ImU32 appendGradientColor(float u, float v, int alpha)
		{
			constexpr float kAxis = 0.70710678f;
			const float t = clamp01(kAxis * (u - v) + 0.5f);
			const float scaled = t * static_cast<float>(APPEND_GRADIENT_STOP_COUNT - 1);
			const int index = std::min(static_cast<int>(scaled), APPEND_GRADIENT_STOP_COUNT - 2);
			const float f = scaled - static_cast<float>(index);
			const unsigned char* a = APPEND_GRADIENT_STOPS[index];
			const unsigned char* b = APPEND_GRADIENT_STOPS[index + 1];
			auto mix = [f](unsigned char c0, unsigned char c1)
			{
				return static_cast<int>(std::lround(c0 + (c1 - c0) * f));
			};
			return IM_COL32(mix(a[0], b[0]), mix(a[1], b[1]), mix(a[2], b[2]), alpha);
		}

		// PJSK label_grd_h40_dbl.png: #444466 with alpha fading from 255 on the left to 0 on the right.
		// Alpha is sampled at 17 columns of the 250 px wide texture.
		constexpr int COLLAB_GRADIENT_STOP_COUNT = 17;
		constexpr unsigned char COLLAB_GRADIENT_ALPHA[COLLAB_GRADIENT_STOP_COUNT] =
		{
			255, 252, 236, 216, 195, 172, 149, 125, 104,
			83, 63, 41, 23, 11, 4, 1, 0
		};

		int collabGradientAlpha(float t)
		{
			const float scaled = clamp01(t) * static_cast<float>(COLLAB_GRADIENT_STOP_COUNT - 1);
			const int index = std::min(static_cast<int>(scaled), COLLAB_GRADIENT_STOP_COUNT - 2);
			const float f = scaled - static_cast<float>(index);
			return static_cast<int>(std::lround(
				COLLAB_GRADIENT_ALPHA[index] + (COLLAB_GRADIENT_ALPHA[index + 1] - COLLAB_GRADIENT_ALPHA[index]) * f));
		}

		void drawCollabRibbon(ImDrawList* drawList, float x, float y, float width, float height, int alpha)
		{
			if (!drawList || width <= 0.1f || height <= 0.1f || alpha <= 0)
				return;

			constexpr int cells = 32;
			for (int cell = 0; cell < cells; ++cell)
			{
				const float left = static_cast<float>(cell) / static_cast<float>(cells);
				const float right = static_cast<float>(cell + 1) / static_cast<float>(cells);
				const int leftAlpha = alpha * collabGradientAlpha(left) / 255;
				const int rightAlpha = alpha * collabGradientAlpha(right) / 255;
				const ImU32 leftColor = IM_COL32(68, 68, 102, leftAlpha);
				const ImU32 rightColor = IM_COL32(68, 68, 102, rightAlpha);
				drawList->AddRectFilledMultiColor(
					ImVec2(x + width * left, y),
					ImVec2(x + width * right, y + height),
					leftColor, rightColor, rightColor, leftColor);
			}
		}

		// PJSK ColorUtility.GetDifficultyColor / PaletteUtility color codes.
		int difficultyColor(const std::string& upper, int alpha)
		{
			if (upper == "EASY")
				return IM_COL32(17, 221, 119, alpha);   // #11DD77
			if (upper == "NORMAL")
				return IM_COL32(51, 204, 255, alpha);   // #33CCFF
			if (upper == "HARD")
				return IM_COL32(255, 204, 0, alpha);    // #FFCC00
			if (upper == "EXPERT")
				return IM_COL32(255, 68, 119, alpha);   // #FF4477
			if (upper == "MASTER")
				return IM_COL32(204, 51, 255, alpha);   // #CC33FF
			if (upper == "APPEND")
				return IM_COL32(255, 125, 201, alpha);  // #FF7DC9
			if (upper == "NONE")
				return IM_COL32(136, 136, 170, alpha);  // #8888AA
			// PJSK uses the MASTER color when a custom score difficulty is unknown.
			return IM_COL32(204, 51, 255, alpha);
		}
	}

	void ExportOverlay::loadFonts(ImFontAtlas* atlas)
	{
		gBodyFont = nullptr;
		gTitleFont = nullptr;
		gDifficultyFont = nullptr;
		gWatermarkFont = nullptr;
		if (!atlas)
			return;

		auto loadFontFile = [&](const std::string& filename, float size) -> ImFont*
		{
			const std::string path = Application::getAppDir() + "res/fonts/" + filename;
			if (!IO::File::exists(path))
				return nullptr;

			ImFontConfig fontConfig{};
			fontConfig.OversampleH = 2;
			fontConfig.OversampleV = 2;
			return atlas->AddFontFromFileTTF(path.c_str(), size, &fontConfig);
		};

		gBodyFont = loadFontFile("FOT-RodinNTLGPro-DB.ttf", 42.0f);
		gTitleFont = loadFontFile("FOT-RodinNTLG Pro EB.otf", 38.0f);
		gDifficultyFont = loadFontFile("FOT-RodinNTLG Pro EB.otf", 20.0f);
		gWatermarkFont = loadFontFile("FOT-RodinNTLG Pro EB.otf", WATERMARK_DRAW_SIZE_PX);

		if (!gBodyFont && !atlas->Fonts.empty())
			gBodyFont = atlas->Fonts[0];
		if (!gBodyFont)
			gBodyFont = atlas->AddFontDefault();
		if (!gTitleFont)
			gTitleFont = gBodyFont;
		if (!gDifficultyFont)
			gDifficultyFont = gTitleFont;
		if (!gWatermarkFont)
			gWatermarkFont = gBodyFont;
	}

	double ExportOverlay::getLeadInSeconds(const ScoreContext& context)
	{
		const double musicOffsetSec = static_cast<double>(context.workingData.musicOffset) / 1000.0;
		return std::max(-musicOffsetSec, static_cast<double>(MIN_LEAD_IN_SEC));
	}

	ExportOverlay::IntroCardData ExportOverlay::buildIntroCard(const ScoreContext& context, bool showDesigner, const std::string& designerTag)
	{
		const EditorScoreData& data = context.workingData;

		IntroCardData intro;
		intro.title = trimText(data.title);
		if (intro.title.empty())
			intro.title = "Unknown Title";

		const std::string lyricist = trimText(data.lyricist).empty() ? std::string("-") : trimText(data.lyricist);
		std::string composer = trimText(data.composer);
		if (composer.empty())
			composer = "-";
		const std::string arranger = trimText(data.arranger).empty() ? std::string("-") : trimText(data.arranger);
		const std::string vocal = trimText(data.vocal).empty() ? std::string("-") : trimText(data.vocal);
		// UTF-8: "作詞：", "　作曲：", "　編曲："
		intro.description1 = std::string("\xE4\xBD\x9C\xE8\xA9\x9E\xEF\xBC\x9A") + lyricist +
			std::string("\xE3\x80\x80\xE4\xBD\x9C\xE6\x9B\xB2\xEF\xBC\x9A") + composer +
			std::string("\xE3\x80\x80\xE7\xB7\xA8\xE6\x9B\xB2\xEF\xBC\x9A") + arranger;
		intro.description2 = "Vo. " + vocal;
		if (showDesigner)
		{
			std::string tag = trimText(designerTag);
			if (tag.empty())
				tag = "\xE8\xAD\x9C"; // "譜"
			std::string designer = trimText(data.designer);
			if (designer.empty())
				designer = "-";
			// UTF-8: ideographic space, then the tag with a full-width colon like the song credits.
			intro.description2 += std::string("\xE3\x80\x80") + tag + "\xEF\xBC\x9A" + designer;
		}
		intro.collaborationLabel = trimText(data.collaborationLabel);
		intro.difficulty = normalizeDifficultyName(data.difficulty);

		const int jacketTexId = data.jacket.getTexID();
		intro.coverTexture = jacketTexId > 0 ? static_cast<unsigned int>(jacketTexId) : 0;
		intro.hasMusicVideo = data.musicVideo.hasVideo();
		return intro;
	}

	float ExportOverlay::getPlayfieldVisibility(double outputTimeSeconds)
	{
		if (outputTimeSeconds < static_cast<double>(HUD_INTRO_DURATION_SEC))
			return 0.0f;
		return clamp01(static_cast<float>((outputTimeSeconds - HUD_INTRO_DURATION_SEC) / INTRO_PLAYFIELD_FADE_IN_SEC));
	}

	void ExportOverlay::drawIntro(ImDrawList* drawList, const IntroCardData& intro, double outputTimeSeconds, float width, float height)
	{
		if (!drawList)
			return;

		const float outputTimeSec = static_cast<float>(outputTimeSeconds);
		const float cardAlpha = introCardAlpha(outputTimeSec);
		const float maskAlpha = (outputTimeSec >= 0.0f && outputTimeSec < HUD_INTRO_DURATION_SEC) ? INTRO_BG_ALPHA : 0.0f;
		const float whiteAlpha = introEnterWhiteAlpha(outputTimeSec);
		if (cardAlpha <= 0.001f && maskAlpha <= 0.001f && whiteAlpha <= 0.001f)
			return;

		const UiTransform tx = buildUiTransform(width, height);
		auto px = [&](float x) { return tx.offsetX + x * tx.scale; };
		// Anchor the card to the bottom edge of the frame so it fits aspect ratios taller than 16:9 (for example 4:3).
		auto py = [&](float y) { return height - (UI_BASE_HEIGHT - y) * tx.scale; };
		auto ps = [&](float value) { return value * tx.scale; };

		if (maskAlpha > 0.001f)
		{
			drawList->AddRectFilled(
				ImVec2(0.0f, 0.0f),
				ImVec2(width, height),
				IM_COL32(104, 104, 156, static_cast<int>(std::lround(clamp01(maskAlpha) * 255.0f))));
		}

		// The start gradient is not drawn over a 2DMV. It covers the frame and sweeps up in proportion to the frame height.
		const Texture* gradTexture = getOverlayTexture("start_grad.png");
		if (maskAlpha > 0.001f && !intro.hasMusicVideo && gradTexture && gradTexture->getID() != 0)
		{
			const float gradScale = std::max(width / INTRO_GRAD_DRAW_WIDTH, height / INTRO_GRAD_DRAW_HEIGHT);
			const float gradWidth = INTRO_GRAD_DRAW_WIDTH * gradScale;
			const float gradHeight = INTRO_GRAD_DRAW_HEIGHT * gradScale;
			const float gradTravelScale = height / UI_BASE_HEIGHT;
			const float introTimeSec = std::min(
				HUD_INTRO_DURATION_SEC + INTRO_GRAD_DURATION_SEC * 0.5f,
				std::max(0.0f, outputTimeSec + INTRO_GRAD_DURATION_SEC * 0.5f));
			for (int waveIndex = 0; waveIndex < 2; ++waveIndex)
			{
				const float waveStartSec = INTRO_GRAD_START_SEC + static_cast<float>(waveIndex) * INTRO_GRAD_DURATION_SEC;
				const float normalized = (introTimeSec - waveStartSec) / INTRO_GRAD_DURATION_SEC;
				if (normalized <= 0.0f || normalized >= 1.0f)
					continue;

				const float eased = easeOutQuad(normalized);
				const float offsetY = (INTRO_GRAD_START_Y + (INTRO_GRAD_END_Y - INTRO_GRAD_START_Y) * eased) * gradTravelScale;
				const float drawX = (width - gradWidth) * 0.5f;
				const float drawY = (height - gradHeight) * 0.5f + offsetY;
				drawImage(drawList, static_cast<unsigned int>(gradTexture->getID()),
					drawX, drawY, gradWidth, gradHeight, INTRO_GRAD_ALPHA);
			}
		}

		const bool hasCover = intro.coverTexture != 0;
		const float coverTop = UI_BASE_HEIGHT - INTRO_COVER_BOTTOM_PX - INTRO_COVER_SIZE_PX;
		if (cardAlpha > 0.001f && hasCover)
		{
			if (!intro.difficulty.empty())
			{
				const std::string upperDifficulty = toUpper(intro.difficulty);
				const int diffAlpha = static_cast<int>(std::lround(clamp01(cardAlpha) * 255.0f));
				const float diffSize = INTRO_COVER_SIZE_PX;
				// Project SEKAI: the difficulty card starts hidden behind the jacket and slides down-left (OutQuad, 2 s) with the white fade.
				const float slideProgress = easeOutQuad(clamp01(outputTimeSec / INTRO_DIFF_SLIDE_DURATION_SEC));
				const float diffX = INTRO_COVER_LEFT_PX - 40.0f * slideProgress;
				const float diffTop = coverTop + 36.0f * slideProgress;
				if (upperDifficulty == "APPEND")
				{
					// Project SEKAI fills APPEND with the MusicDifficultyAppend_Circle gradient (grd_append.png, angle 315).
					constexpr int appendCells = 16;
					for (int cellY = 0; cellY < appendCells; ++cellY)
					{
						const float top = static_cast<float>(cellY) / appendCells;
						const float bottom = static_cast<float>(cellY + 1) / appendCells;
						for (int cellX = 0; cellX < appendCells; ++cellX)
						{
							const float left = static_cast<float>(cellX) / appendCells;
							const float right = static_cast<float>(cellX + 1) / appendCells;
							drawList->AddRectFilledMultiColor(
								ImVec2(px(diffX + diffSize * left), py(diffTop + diffSize * top)),
								ImVec2(px(diffX + diffSize * right), py(diffTop + diffSize * bottom)),
								appendGradientColor(left, 1.0f - top, diffAlpha),
								appendGradientColor(right, 1.0f - top, diffAlpha),
								appendGradientColor(right, 1.0f - bottom, diffAlpha),
								appendGradientColor(left, 1.0f - bottom, diffAlpha));
						}
					}
				}
				else
				{
					drawList->AddRectFilled(
						ImVec2(px(diffX), py(diffTop)),
						ImVec2(px(diffX + diffSize), py(diffTop + diffSize)),
						difficultyColor(upperDifficulty, diffAlpha));
				}

				if (gDifficultyFont)
				{
					drawList->AddText(
						gDifficultyFont,
						ps(INTRO_DIFF_DRAW_SIZE_PX),
						ImVec2(px(diffX + 10.0f), py(diffTop + diffSize - 42.0f + INTRO_DIFF_LABEL_Y_OFFSET_PX)),
						IM_COL32(247, 250, 255, static_cast<int>(std::lround(cardAlpha * 255.0f))),
						intro.difficulty.c_str());
				}
			}

			drawImage(drawList, intro.coverTexture,
				px(INTRO_COVER_LEFT_PX), py(coverTop), ps(INTRO_COVER_SIZE_PX), ps(INTRO_COVER_SIZE_PX), cardAlpha);
		}

		if (cardAlpha > 0.001f)
		{
			const float textLeft = hasCover ? INTRO_TEXT_LEFT_WITH_COVER_PX : INTRO_TEXT_LEFT_NO_COVER_PX;
			const float blockTop = UI_BASE_HEIGHT - INTRO_TEXT_BOTTOM_PX - 180.0f + INTRO_TEXT_BLOCK_SHIFT_Y_PX;
			const float textMaxWidth = std::max(320.0f, UI_BASE_WIDTH - textLeft - 120.0f);
			const int alphaValue = static_cast<int>(std::lround(cardAlpha * 255.0f));
			const ImU32 titleColor = IM_COL32(246, 251, 255, alphaValue);
			const ImU32 metaColor = IM_COL32(255, 255, 255, alphaValue);

			if (gBodyFont && !intro.collaborationLabel.empty())
			{
				// Custom-SEKAI collaboration ribbon: the background starts 40 px left of the title text.
				const float labelWidthPx = gBodyFont->CalcTextSizeA(INTRO_COLLAB_TEXT_SIZE_PX, FLT_MAX, 0.0f, intro.collaborationLabel.c_str()).x;
				const float ribbonWidthPx = std::min(labelWidthPx + INTRO_COLLAB_RIBBON_TEXT_PADDING_PX, INTRO_COLLAB_RIBBON_MAX_WIDTH_PX);
				const float ribbonLeft = textLeft - INTRO_COLLAB_RIBBON_BACK_EXTEND_PX;
				drawCollabRibbon(drawList, px(ribbonLeft), py(INTRO_COLLAB_RIBBON_TOP_PX),
					ps(ribbonWidthPx), ps(INTRO_COLLAB_RIBBON_HEIGHT_PX), alphaValue);

				// Shrink the label only when it reaches the ribbon width limit.
				const float maxLabelWidthPx = ps(std::max(0.0f, ribbonWidthPx - INTRO_COLLAB_RIBBON_BACK_EXTEND_PX));
				float fontSize = ps(INTRO_COLLAB_TEXT_SIZE_PX);
				if (labelWidthPx > 0.0f && ps(labelWidthPx) > maxLabelWidthPx)
					fontSize *= maxLabelWidthPx / ps(labelWidthPx);
				const float textHeight = gBodyFont->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, intro.collaborationLabel.c_str()).y;
				const float ribbonCenterY = py(INTRO_COLLAB_RIBBON_TOP_PX + INTRO_COLLAB_RIBBON_HEIGHT_PX * 0.5f);
				drawList->AddText(gBodyFont, fontSize, ImVec2(px(textLeft), ribbonCenterY - textHeight * 0.5f),
					IM_COL32(255, 255, 255, alphaValue), intro.collaborationLabel.c_str());
			}

			drawSpacedText(drawList, gTitleFont, ps(INTRO_TITLE_DRAW_SIZE_PX),
				ImVec2(px(textLeft), py(blockTop)), titleColor, intro.title,
				ps(INTRO_TITLE_LETTER_SPACING_PX), ps(textMaxWidth));

			if (gBodyFont)
			{
				// Shrink each metadata line so that it stays on one line inside the text area.
				auto drawMetadataLine = [&](const std::string& text, float baseY)
				{
					if (text.empty())
						return;
					const float maxWidthPx = ps(textMaxWidth);
					float fontSize = ps(26.0f);
					const float textWidth = gBodyFont->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str()).x;
					if (textWidth > maxWidthPx && textWidth > 0.0f)
						fontSize *= maxWidthPx / textWidth;
					drawList->AddText(gBodyFont, fontSize, ImVec2(px(textLeft), py(baseY)), metaColor, text.c_str());
				};
				drawMetadataLine(intro.description1, blockTop + 88.0f);
				drawMetadataLine(intro.description2, blockTop + 136.0f);
			}
		}

		// Fade in from white to the info card.
		if (whiteAlpha > 0.001f)
		{
			drawList->AddRectFilled(
				ImVec2(0.0f, 0.0f),
				ImVec2(width, height),
				IM_COL32(255, 255, 255, static_cast<int>(std::lround(clamp01(whiteAlpha) * 255.0f))));
		}
	}

	void ExportOverlay::drawWatermark(ImDrawList* drawList, float width, float height)
	{
		if (!drawList || !gWatermarkFont || width <= 1.0f || height <= 1.0f)
			return;

		const float scale = std::min(width / UI_BASE_WIDTH, height / UI_BASE_HEIGHT);
		const float fontSize = WATERMARK_DRAW_SIZE_PX * scale;
		const float margin = WATERMARK_MARGIN_PX * scale;
		const ImVec2 textSize = gWatermarkFont->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, WATERMARK_TEXT);
		const ImVec2 position(margin, height - margin - textSize.y);
		const int alpha = static_cast<int>(std::lround(WATERMARK_ALPHA * 255.0f));
		drawList->AddText(gWatermarkFont, fontSize, position, IM_COL32(255, 255, 255, alpha), WATERMARK_TEXT);
	}

	void ExportOverlay::drawAllPerfect(ImDrawList* drawList, double outputTimeSeconds, double apStartSeconds, float width, float height)
	{
		if (!drawList)
			return;

		const float resultTime = static_cast<float>(outputTimeSeconds - apStartSeconds);
		if (resultTime < 0.0f || resultTime > AP_EFFECT_DURATION_SEC)
			return;

		const UiTransform tx = buildUiTransform(width, height);
		// The effect prefab is authored for a 1000 px tall canvas; it is scaled to 1080 px in the reference.
		constexpr float AP_EFFECT_SCALE = 1.08f;
		auto px = [&](float x) { return tx.offsetX + (UI_BASE_WIDTH * 0.5f + (x - UI_BASE_WIDTH * 0.5f) * AP_EFFECT_SCALE) * tx.scale; };
		auto py = [&](float y) { return tx.offsetY + (UI_BASE_HEIGHT * 0.5f + (y - UI_BASE_HEIGHT * 0.5f) * AP_EFFECT_SCALE) * tx.scale; };
		auto ps = [&](float value) { return value * AP_EFFECT_SCALE * tx.scale; };

		// Project SEKAI LiveResultView: black DOColor to alpha 0.5 over 0.2 s with OutCirc.
		const float fadeT = clamp01(resultTime / AP_EFFECT_DELAY_SEC);
		const float dimAlpha = AP_DIM_ALPHA * std::sqrt(std::max(0.0f, 1.0f - (fadeT - 1.0f) * (fadeT - 1.0f)));
		if (dimAlpha > 0.001f)
		{
			drawList->AddRectFilled(
				ImVec2(0.0f, 0.0f),
				ImVec2(width, height),
				IM_COL32(0, 0, 0, static_cast<int>(std::lround(clamp01(dimAlpha) * 255.0f))));
		}

		// The prefab spawns at 0.2 s; the clip runs from that point.
		const float effectTime = resultTime - AP_EFFECT_DELAY_SEC;
		if (effectTime < 0.0f)
			return;

		const Texture* textTexture = getOverlayTexture("all-perfect.png");
		const Texture* lineTexture = getOverlayTexture("all-perfect-line.png");
		const Texture* flareTexture = getOverlayTexture("flare.png");
		const Texture* flashTexture = getOverlayTexture("flash.png");
		const Texture* sparkleTexture = getOverlayTexture("sparkle.png");
		const Texture* circleTexture = getOverlayTexture("all-perfect-circle.png");
		const unsigned int textTextureId = textTexture ? static_cast<unsigned int>(textTexture->getID()) : 0;
		const unsigned int lineTextureId = lineTexture ? static_cast<unsigned int>(lineTexture->getID()) : 0;
		const unsigned int flareTextureId = flareTexture ? static_cast<unsigned int>(flareTexture->getID()) : 0;
		const unsigned int flashTextureId = flashTexture ? static_cast<unsigned int>(flashTexture->getID()) : 0;
		const unsigned int sparkleTextureId = sparkleTexture ? static_cast<unsigned int>(sparkleTexture->getID()) : 0;
		const unsigned int circleTextureId = circleTexture ? static_cast<unsigned int>(circleTexture->getID()) : 0;

		const std::array<ApCurveKey, 6> circleScale{{
			{0.0f, 0.0f, 0.0f, -INFINITY},
			{0.083333336f, 0.0f, 0.0f, 0.0f},
			{0.5f, 2.0517254f, 17.75283f, 17.752829f},
			{0.6666667f, 6.66377f, 7.368529f, 7.3685446f},
			{1.6666666f, 10.0f, 0.0f, -INFINITY},
			{2.5f, 10.0f, 0.0f, 0.0f},
		}};
		const std::array<ApCurveKey, 5> circleAlpha{{
			{0.0f, 0.0f, 0.0f, 4.0f},
			{0.25f, 1.0f, 2.0f, 2.0f},
			{0.5f, 1.0f, -0.42857146f, -0.42857143f},
			{1.6666666f, 0.0f, -0.42857137f, -0.42857143f},
			{2.5f, 0.0f, 0.0f, 0.0f},
		}};
		// Circle_01 material._MainTex_ST.w: scrolls the gradient edge along the ring.
		const std::array<ApCurveKey, 6> circleUvOffset{{
			{0.0f, -0.47f, 0.0f, -INFINITY},
			{0.25f, -0.47f, 0.0f, 0.0f},
			{0.33333334f, -0.49f, 0.0f, 0.0f},
			{0.8333333f, -0.49996352f, -0.0412283f, -0.0412283f},
			{1.6666666f, -0.51f, 0.0f, -INFINITY},
			{2.5f, -0.51f, 0.0f, 0.0f},
		}};
		const std::array<ApCurveKey, 6> glowScaleX{{
			{0.0f, 0.0f, 0.0f, -INFINITY},
			{0.05f, 0.0f, 0.0f, 0.0f},
			{0.33333334f, 1.7121953f, 0.0f, 0.0f},
			{0.5f, 3.5860062f, 0.0f, 0.0f},
			{1.3f, 2.0f, 0.0f, -INFINITY},
			{2.5f, 2.0f, 0.0f, 0.0f},
		}};
		const std::array<ApCurveKey, 6> glowScaleY{{
			{0.0f, 0.0f, 0.0f, -INFINITY},
			{0.05f, 0.0f, 0.0f, 0.0f},
			{0.33333334f, 0.6831986f, 0.0f, 0.0f},
			{0.5f, 1.6435859f, 0.0f, 0.0f},
			{1.3f, 0.8f, 0.0f, -INFINITY},
			{2.5f, 0.8f, 0.0f, 0.0f},
		}};
		const std::array<ApCurveKey, 5> glowAlpha{{
			{0.0f, 1.0f, 0.0f, -0.0028949906f},
			{0.16666667f, 1.0f, -0.0028949925f, -0.0028949906f},
			{0.5f, 1.0f, -0.002894993f, -0.0028949906f},
			{1.3f, 0.0f, 0.0000005282744f, -INFINITY},
			{2.5f, 0.0f, 0.0f, 0.0f},
		}};

		if (flashTextureId != 0 || circleTextureId != 0 || sparkleTextureId != 0)
		{
			beginAdditive(drawList);
			if (flashTextureId != 0 && effectTime < 1.3f)
			{
				// Glow sprite rect: 886.897 x 501.848 px at 100 PPU, scale 0.91/1.0 in the clip.
				constexpr float FLASH_SPRITE_WIDTH = 886.89716f;
				constexpr float FLASH_SPRITE_HEIGHT = 501.84778f;
				const float scaleX = sampleApCurve(glowScaleX, effectTime);
				const float scaleY = sampleApCurve(glowScaleY, effectTime);
				const float alpha = clamp01(sampleApCurve(glowAlpha, effectTime));
				drawImage(drawList, flashTextureId,
					px(960.0f - 0.5f * FLASH_SPRITE_WIDTH * scaleX), py(529.0f - 0.5f * FLASH_SPRITE_HEIGHT * scaleY),
					ps(FLASH_SPRITE_WIDTH * scaleX), ps(FLASH_SPRITE_HEIGHT * scaleY), alpha);
			}

			if (circleTextureId != 0)
			{
				const float scale = sampleApCurve(circleScale, effectTime);
				const float alpha = clamp01(sampleApCurve(circleAlpha, effectTime));
				// _TintColor.r/g/b ramp from 0 to 1 during 0..0.25 s.
				const float tintRgb = clamp01(effectTime / 0.25f);
				if (alpha > 0.001f && tintRgb > 0.001f && scale > 0.0001f)
				{
					const float offsetY = sampleApCurve(circleUvOffset, effectTime);
					const float outerUvY = 1.0f - clamp01(1.0f + offsetY);
					// Stop at the last black texel row so GL_REPEAT does not wrap to the white top row
					// and draw a second, smaller circle at the inner edge.
					const float innerUvY = std::min(1.0f - clamp01(0.5f + offsetY), 31.5f / 32.0f);
					const float outerRadius = ps(81.03861f * scale);
					const float innerRadius = outerRadius * (0.45179f / 0.810386f);
					const int tintValue = static_cast<int>(std::lround(tintRgb * 255.0f));
					const ImU32 tint = IM_COL32(tintValue, tintValue, tintValue, static_cast<int>(std::lround(alpha * 255.0f)));
					const ImVec2 center(px(960.0f), py(540.0f));
					constexpr int segmentCount = 60;
					for (int segment = 0; segment < segmentCount; ++segment)
					{
						const float angle0 = 6.28318530718f * static_cast<float>(segment) / static_cast<float>(segmentCount);
						const float angle1 = 6.28318530718f * static_cast<float>(segment + 1) / static_cast<float>(segmentCount);
						const ImVec2 outer0(center.x + std::cos(angle0) * outerRadius, center.y + std::sin(angle0) * outerRadius);
						const ImVec2 outer1(center.x + std::cos(angle1) * outerRadius, center.y + std::sin(angle1) * outerRadius);
						const ImVec2 inner1(center.x + std::cos(angle1) * innerRadius, center.y + std::sin(angle1) * innerRadius);
						const ImVec2 inner0(center.x + std::cos(angle0) * innerRadius, center.y + std::sin(angle0) * innerRadius);
						drawList->AddImageQuad(
							static_cast<ImTextureID>(circleTextureId),
							outer0, outer1, inner1, inner0,
							ImVec2(0.0f, outerUvY), ImVec2(1.0f, outerUvY),
							ImVec2(1.0f, innerUvY), ImVec2(0.0f, innerUvY),
							tint);
					}
				}
			}

			if (sparkleTextureId != 0)
			{
				auto drawParticle = [&](float x, float y, float size, ImU32 rgb, float alpha)
				{
					const ImU32 tint = (rgb & 0x00ffffffu) |
						(static_cast<ImU32>(std::lround(clamp01(alpha) * 255.0f)) << 24);
					drawList->AddImage(
						static_cast<ImTextureID>(sparkleTextureId),
						ImVec2(px(x - size * 0.5f), py(y - size * 0.5f)),
						ImVec2(px(x + size * 0.5f), py(y + size * 0.5f)),
						ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), tint);
				};

				// fx_result_all_perfect_v2 particle systems (pt_01, pt_02, pt_03_*).
				// Sizes and speeds are in PJSK units; 1 unit = 100 px at 1920x1080.
				const std::array<std::pair<float, float>, 9> burstSizeMax{{
					{0.0f, 0.0f}, {0.34015602f, 1.0f}, {0.40923154f, 0.0f}, {0.49028087f, 0.9796332f},
					{0.5459595f, 0.44986993f}, {0.6223182f, 0.88605654f}, {0.69617575f, 0.0f},
					{0.7686832f, 0.62154686f}, {1.0f, 0.0f},
				}};
				const std::array<std::pair<float, float>, 4> burstSizeMin{{
					{0.0f, 0.0f}, {0.3416443f, 1.0f}, {0.74268204f, 0.68577164f}, {1.0f, 0.0f},
				}};
				const std::array<std::pair<float, float>, 6> loopSizeMax{{
					{0.0f, 1.0f}, {0.14614339f, 0.8613277f}, {0.29603583f, 1.0f},
					{0.555949f, 0.46836066f}, {0.7637849f, 1.0f}, {1.0f, 0.0f},
				}};
				const std::array<std::pair<float, float>, 7> loopSizeMin{{
					{0.0f, 0.0f}, {0.16370104f, 1.0f}, {0.3238392f, 0.30939293f},
					{0.54804265f, 1.0f}, {0.74020606f, 0.34254074f}, {0.87900347f, 1.0f}, {1.0f, 0.0f},
				}};
				const std::array<std::pair<float, float>, 7> loopAlpha{{
					{0.0f, 0.35686275f}, {9947.0f / 65535.0f, 1.0f}, {19541.0f / 65535.0f, 0.62352943f},
					{29558.0f / 65535.0f, 1.0f}, {39575.0f / 65535.0f, 0.63529414f},
					{48887.0f / 65535.0f, 1.0f}, {1.0f, 0.0f},
				}};
				constexpr float BURST_ALPHA_RAMP = 12529.0f / 65535.0f;

				auto drawBurst = [&](float activation, int seedBase, float emitterX, float emitterY,
					float minSpeed, float maxSpeed, float minLife, float maxLife,
					float dampen, float speedLimit)
				{
					const float age = effectTime - activation;
					if (age < 0.0f || age > maxLife)
						return;

					const float drag = -std::log(std::max(0.0001f, 1.0f - dampen)) * 60.0f;
					for (int index = 0; index < 150; ++index)
					{
						const std::uint32_t seed = static_cast<std::uint32_t>(seedBase + index * 193);
						const float lifetime = minLife + (maxLife - minLife) * hash01(seed + 1u);
						if (age > lifetime)
							continue;

						const float normalizedAge = age / lifetime;
						const float angle = hash01(seed + 2u) * 6.28318530718f;
						const float radius = std::sqrt(hash01(seed + 3u));
						const float speed = minSpeed + (maxSpeed - minSpeed) * hash01(seed + 4u);
						const float travel = speedLimit * age +
							(speed - speedLimit) * (1.0f - std::exp(-drag * age)) / drag;
						const float x = 960.0f + std::cos(angle) * (emitterX * radius + travel);
						const float y = 540.0f + std::sin(angle) * (emitterY * radius + travel);
						const float alpha = clamp01(normalizedAge / BURST_ALPHA_RAMP);
						const float curveMix = hash01(seed + 6u);
						const float size = (0.05f + 0.10f * hash01(seed + 5u)) * 100.0f *
							(sampleLinearCurve(burstSizeMin, normalizedAge) * (1.0f - curveMix) +
								sampleLinearCurve(burstSizeMax, normalizedAge) * curveMix);
						if (size > 0.05f && alpha > 0.001f)
							drawParticle(x, y, size, IM_COL32(255, 255, 255, 255), alpha);
					}
				};
				drawBurst(0.16666667f, 1103, 330.0f, 20.0f, 100.0f, 3500.0f, 0.5f, 1.5f, 0.2f, 6.0f);
				drawBurst(0.5f, 7919, 100.0f, 100.0f, 1000.0f, 5000.0f, 0.5f, 2.0f, 0.15f, 30.0f);

				auto drawContinuous = [&](int seedBase, float emitStart, bool boxShape,
					float centerX, float centerY, float halfWidth, float halfHeight, float thickness,
					float minSpeed, float maxSpeed, float minLife, float maxLife,
					float minSize, float maxSize, bool colored)
				{
					const float localTime = effectTime - emitStart;
					if (localTime < 0.0f)
						return;

					const int latestBirth = static_cast<int>(std::floor(localTime * 30.0f));
					for (int birth = std::max(0, latestBirth - 32); birth <= latestBirth; ++birth)
					{
						const float age = localTime - static_cast<float>(birth) / 30.0f;
						if (age < 0.0f)
							continue;
						const std::uint32_t seed = static_cast<std::uint32_t>(seedBase + birth * 977);
						const float lifetime = minLife + (maxLife - minLife) * hash01(seed + 1u);
						if (age > lifetime)
							continue;

						const float normalizedAge = age / lifetime;
						float x, y, dirX, dirY;
						if (boxShape)
						{
							x = centerX + (hash01(seed + 2u) * 2.0f - 1.0f) * halfWidth;
							y = centerY + (hash01(seed + 3u) * 2.0f - 1.0f) * halfHeight;
							const float direction = hash01(seed + 8u) * 6.28318530718f;
							dirX = std::cos(direction);
							dirY = std::sin(direction);
						}
						else
						{
							const float angle = hash01(seed + 2u) * 6.28318530718f;
							const float radius = (1.0f - thickness) + thickness * std::sqrt(hash01(seed + 3u));
							x = centerX + std::cos(angle) * halfWidth * radius;
							y = centerY + std::sin(angle) * halfHeight * radius;
							dirX = std::cos(angle);
							dirY = std::sin(angle);
						}

						const float speed = minSpeed + (maxSpeed - minSpeed) * hash01(seed + 4u);
						x += dirX * speed * age;
						y += dirY * speed * age;
						const float alpha = sampleLinearCurve(loopAlpha, normalizedAge);
						const float curveMix = hash01(seed + 6u);
						const float size = (minSize + (maxSize - minSize) * hash01(seed + 5u)) * 100.0f *
							(sampleLinearCurve(loopSizeMin, normalizedAge) * (1.0f - curveMix) +
								sampleLinearCurve(loopSizeMax, normalizedAge) * curveMix);
						if (size <= 0.05f || alpha <= 0.001f)
							continue;

						ImU32 rgb = IM_COL32(255, 255, 255, 255);
						if (colored)
						{
							const float colorMix = hash01(seed + 7u);
							rgb = IM_COL32(
								static_cast<int>(std::lround(255.0f + (255.0f * 0.37924442f - 255.0f) * colorMix)),
								static_cast<int>(std::lround(255.0f + (255.0f * 0.30495727f - 255.0f) * colorMix)),
								static_cast<int>(std::lround(255.0f + (255.0f * 0.7264151f - 255.0f) * colorMix)),
								255);
						}
						drawParticle(x, y, size, rgb, alpha);
					}
				};
				// pt_03_sub and pt_03_all are active at spawn with a 0.2 s start delay.
				drawContinuous(5003, 0.2f, false, 960.0f, 523.0f, 600.0f, 100.0f, 1.0f,
					10.0f, 30.0f, 0.5f, 1.0f, 0.05f, 0.2f, false);
				drawContinuous(7001, 0.2f, true, 960.0f, 523.0f, 900.0f, 500.5f, 1.0f,
					10.0f, 30.0f, 0.5f, 1.0f, 0.05f, 0.2f, true);
				// pt_03_loop is enabled at 0.5 s with a 0.2 s start delay.
				drawContinuous(9007, 0.7f, false, 960.0f, 553.0f, 600.0f, 150.0f, 0.51f,
					2.0f, 10.0f, 0.5f, 1.0f, 0.05f, 0.15f, false);
			}
			endAdditive(drawList);
		}

		const std::array<ApCurveKey, 5> lineAlpha{{
			{0.0f, 0.0f, 0.0f, -INFINITY},
			{0.25f, 0.0f, 0.0f, 0.0f},
			{0.5833333f, 1.0f, 0.0f, 0.0f},
			{2.5f, 0.0f, -0.00000023887515f, 0.0f},
			{AP_EFFECT_DURATION_SEC, 0.0f, 0.0f, 0.0f},
		}};
		const std::array<ApCurveKey, 5> upperLineY{{
			{0.0f, 0.075f, 0.0f, -INFINITY},
			{0.5f, 0.075f, 0.0f, 0.0f},
			{0.6666667f, 0.5511882f, 3.7236898f, 3.7236893f},
			{0.75f, 0.7731918f, 1.1067581f, 1.1067588f},
			{2.5f, 1.4f, 0.0f, 0.0f},
		}};
		const std::array<ApCurveKey, 5> lowerLineY{{
			{0.0f, 0.075f, 0.0f, -INFINITY},
			{0.5f, 0.075f, 0.0f, 0.0f},
			{0.6666667f, -0.4752076f, -4.337098f, -4.337098f},
			{0.75f, -0.7382059f, -1.4085149f, -1.4085156f},
			{2.5f, -1.4f, 0.0f, 0.0f},
		}};
		if (lineTextureId != 0)
		{
			const float alpha = clamp01(sampleApCurve(lineAlpha, effectTime));
			// txt_allperfect_line_dgr sprite rect: 1430.897 x 168.848 px, transform scale 0.923.
			const float lineWidth = 1430.8971f * 0.923f;
			const float lineHeight = 168.84775f * 0.923f;
			auto drawLine = [&](float worldY)
			{
				const float centerY = 540.0f - worldY * 100.0f;
				drawImage(drawList, lineTextureId,
					px(960.0f - lineWidth * 0.5f), py(centerY - lineHeight * 0.5f),
					ps(lineWidth), ps(lineHeight), alpha);
			};
			drawLine(sampleApCurve(upperLineY, effectTime));
			drawLine(sampleApCurve(lowerLineY, effectTime));
		}

		struct GlyphData
		{
			float uvX;
			float width;
			std::array<ApCurveKey, 4> x;
			float alphaDelay;
			float alphaMidSlope;
		};
		auto xCurve = [](float x0, float out0, float x25, float slope25, float x50, float slope50, float xFinal)
		{
			return std::array<ApCurveKey, 4>{{
				{0.0f, x0, 0.0f, out0},
				{0.25f, x25, slope25, slope25},
				{0.5f, x50, slope50, slope50},
				{2.5f, xFinal, 0.0f, 0.0f},
			}};
		};
		const std::array<GlyphData, 12> glyphs{{
			{0.0f, 168.0f, xCurve(-5.04f, 0.0f, -5.22f, -1.4399986f, -6.463333f, -0.16829682f, -6.558f), 0.25f, 2.5481489f},
			{168.0f, 106.0f, xCurve(-3.5761826f, 0.0f, -3.9500003f, -2.9905415f, -5.074926f, -0.13168762f, -5.149f), 0.25f, 2.5481489f},
			{283.0f, 106.0f, xCurve(-2.91f, -INFINITY, -2.91f, 0.0f, -3.9027777f, -0.114173f, -3.967f), 0.18333334f, 2.0116966f},
			{431.0f, 120.0f, xCurve(-1.6128728f, -INFINITY, -1.6128728f, 0.0f, -2.292926f, -0.13168716f, -2.367f), 0.15f, 1.8201063f},
			{561.0f, 118.0f, xCurve(-0.7963553f, -INFINITY, -0.7963553f, 0.0f, -1.0227778f, -0.05728385f, -1.055f), 0.11666667f, 1.6618361f},
			{690.0f, 128.0f, xCurve(0.19527237f, -INFINITY, 0.19527237f, 0.0f, 0.31759256f, 0.03094656f, 0.335f), 0.083333336f, 1.5288894f},
			{829.0f, 108.0f, xCurve(1.05f, 0.0f, 1.09f, 0.32000065f, 1.6209259f, 0.07835388f, 1.665f), 0.11666667f, 1.6618361f},
			{944.0f, 118.0f, xCurve(2.06f, 0.0f, 2.12f, 0.47999954f, 2.81f, 0.09244448f, 2.862f), 0.15f, 1.8201063f},
			{1062.0f, 136.0f, xCurve(3.0299997f, 0.0f, 3.1699996f, 1.1199989f, 4.137f, 0.1671114f, 4.231f), 0.18333334f, 2.0116966f},
			{1202.0f, 124.0f, xCurve(4.01f, 0.0f, 4.19f, 1.4399986f, 5.488f, 0.1493337f, 5.572f), 0.25f, 2.5481489f},
			{1332.0f, 42.0f, xCurve(4.692918f, 0.0f, 4.892918f, 1.6000023f, 6.374f, 0.26133326f, 6.521f), 0.25f, 2.5481489f},
			{1395.0f, 42.0f, xCurve(5.128365f, 0.0f, 5.3283653f, 1.6000023f, 7.010847f, 0.2740497f, 7.1649995f), 0.25f, 2.5481489f},
		}};
		if (textTextureId != 0)
		{
			constexpr float textureWidth = 1444.0f;
			constexpr float glyphScale = 0.9f;
			constexpr float glyphHeight = 182.0f * glyphScale;
			for (const GlyphData& glyph : glyphs)
			{
				const std::array<ApCurveKey, 5> alphaCurve{{
					{0.0f, 0.0f, 0.0f, 0.0f},
					{glyph.alphaDelay, 0.1f, 0.62222236f, 0.6222223f},
					{0.41666666f, 0.25925928f, glyph.alphaMidSlope, glyph.alphaMidSlope},
					{0.5f, 1.0f, 0.0f, -INFINITY},
					{2.5f, 1.0f, 0.0f, 0.0f},
				}};
				const float alpha = clamp01(sampleApCurve(alphaCurve, effectTime));
				const float centerX = 960.0f + sampleApCurve(glyph.x, effectTime) * 90.0f;
				const float glyphWidth = glyph.width * glyphScale;
				drawImageUv(drawList, textTextureId,
					px(centerX - glyphWidth * 0.5f), py(533.0f - glyphHeight * 0.5f),
					ps(glyphWidth), ps(glyphHeight),
					ImVec2(glyph.uvX / textureWidth, 0.0f),
					ImVec2((glyph.uvX + glyph.width) / textureWidth, 1.0f),
					IM_COL32(255, 255, 255, static_cast<int>(std::lround(alpha * 255.0f))));
			}
		}

		// The flare is additive and composites over the glyphs at the impact frame.
		const std::array<ApCurveKey, 5> flareAlpha{{
			{0.0f, 0.0f, 0.0f, -INFINITY},
			{0.41666666f, 0.0f, 0.0f, 0.0f},
			{0.5f, 1.0f, -0.0000034968043f, 0.0f},
			{1.6666666f, 0.2f, -0.4000001f, -0.39999998f},
			{2.5f, 0.0f, -0.000000047713527f, 0.0f},
		}};
		if (flareTextureId != 0)
		{
			const float alpha = clamp01(sampleApCurve(flareAlpha, effectTime));
			// tex_allperfect_flare sprite rect: 1731.947 x 503.848 px, transform scale 0.91.
			constexpr float FLARE_SPRITE_WIDTH = 1731.9465f;
			constexpr float FLARE_SPRITE_HEIGHT = 503.84778f;
			beginAdditive(drawList);
			drawImage(drawList, flareTextureId,
				px(960.0f - 0.5f * FLARE_SPRITE_WIDTH * 0.91f), py(531.0f - 0.5f * FLARE_SPRITE_HEIGHT * 0.91f),
				ps(FLARE_SPRITE_WIDTH * 0.91f), ps(FLARE_SPRITE_HEIGHT * 0.91f), alpha);
			endAdditive(drawList);
		}

		// Fade the whole effect to black, reaching full black when the sound effect reaches 0:05.
		const float fadeOutAlpha = clamp01((resultTime - (AP_RESULT_BLACKOUT_SEC - AP_RESULT_FADE_SEC)) / AP_RESULT_FADE_SEC);
		if (fadeOutAlpha > 0.001f)
		{
			drawList->AddRectFilled(
				ImVec2(0.0f, 0.0f),
				ImVec2(width, height),
				IM_COL32(0, 0, 0, static_cast<int>(std::lround(fadeOutAlpha * 255.0f))));
		}
	}
}
