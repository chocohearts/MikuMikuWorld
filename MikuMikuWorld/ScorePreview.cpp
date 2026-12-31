#include "Application.h"
#include "ScorePreview.h"
#include "PreviewEngine.h"
#include "PreviewExporter.h"
#include "Rendering/Camera.h"
#include "ResourceManager.h"
#include "Colors.h"
#include "ImageCrop.h"
#include "NoteSkin.h"
#include "ApplicationConfiguration.h"
#include "File.h"
#include "UI.h"
#include "ImGui/imgui_impl_opengl3.h"
#include <glad/glad.h>
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace MikuMikuWorld
{
	struct PreviewPlaybackState
	{
		bool isPlaying{}, wasLastFramePlaying{};
	} playbackState;

	constexpr float EFFECTS_TARGET_ASPECT = 16.f / 9.f;
	constexpr int MP4_EXPORT_FRAMES_PER_UPDATE = 2;

	namespace Utils
	{
		// Scale a rectangle with specified aspect ratio to be visible inside the target rectangle
		inline void fitRect(float target_width, float target_height, long double source_aspect_ratio, float& width, float& height)
		{
			const float target_aspect_ratio = target_width / target_height;
			width  = target_aspect_ratio > source_aspect_ratio ? source_aspect_ratio * target_height : target_width;
			height = target_aspect_ratio < source_aspect_ratio ? target_width / source_aspect_ratio : target_height;
			return;
		}

		// Scale a rectangle with specified aspect ratio so it fill the area of the target rectangle
		inline void fillRect(float target_width, float target_height, long double source_aspect_ratio, float& width, float& height)
		{
			const float target_aspect_ratio = target_width / target_height;
			width  = target_aspect_ratio < source_aspect_ratio ? source_aspect_ratio * target_height : target_width;
			height = target_aspect_ratio > source_aspect_ratio ? target_width / source_aspect_ratio : target_height;
			return;
		}
	};

	static const int NOTE_SIDE_WIDTH = 91;
	static const int NOTE_SIDE_PAD = 10;
	static const int MAX_FLICK_SPRITES = 6;
	static const int HOLD_XCUTOFF = 36;
	static const int GUIDE_XCUTOFF = 3;
	static const int GUIDE_Y_TOP_CUTOFF = -41;
	static const int GUIDE_Y_BOTTOM_CUTOFF = -12;
	static Color defaultTint { 1.f, 1.f, 1.f, 1.f };

	namespace
	{
		constexpr float COMBO_BASE_SCALE = 0.85f;
		constexpr float COMBO_DIGIT_STEP = 92.0f;
		constexpr float COMBO_GROUP_SCALE = 1.25f;
		constexpr float COMBO_GROUP_OFFSET_Y = -12.0f;
		constexpr float COMBO_GROUP_CENTER_X = 1634.0f;
		constexpr float COMBO_GROUP_CENTER_Y = 478.0f;
		constexpr float SCORE_BAR_FULL_WIDTH = 354.0f;
		constexpr float SCORE_ROOT_SCALE = 1.5f;
		// Score delta popup, based on SekaiSL's ScoreView add-score animation.
		constexpr float SCORE_DELTA_DIGIT_SCALE = 0.6f;
		constexpr float SCORE_DELTA_SLIDE_IN_SEC = 0.2f;
		constexpr float SCORE_DELTA_VISIBLE_SEC = 0.5f;
		constexpr float SCORE_DELTA_SLIDE_DISTANCE = 54.0f;
		constexpr float SCORE_DELTA_ROOT_OFFSET_X = 46.0f;
		constexpr float SCORE_DELTA_SLOT_STEP = 20.3f;
		// Multi Live player cards, replicated from pjsekai-overlay-MULTI's Player1..Player5 objects (1920x1080 design).
		constexpr int MULTI_PLAYER_COUNT = multiPlayerCardCount;
		constexpr float MULTI_PLAYER_FIRST_X = 247.0f;
		constexpr float MULTI_PLAYER_STEP_X = 85.0f;
		constexpr float MULTI_PLAYER_CARD_CENTER_Y = 182.1f;
		constexpr float MULTI_PLAYER_FRAME_SIZE = 76.5f;
		constexpr float MULTI_PLAYER_ICON_SCALE = 0.5355f;
		constexpr float MULTI_PLAYER_YOU_TAG_SCALE = 0.945f;
		constexpr float MULTI_PLAYER_COMBO_CENTER_Y = 237.0f;
		constexpr float MULTI_PLAYER_COMBO_LABEL_CENTER_Y = 259.5f;
		constexpr float MULTI_PLAYER_COMBO_DIGIT_STEP = 16.2f;
		constexpr float MULTI_PLAYER_COMBO_DIGIT_SCALE = 0.1575f;
		constexpr float MULTI_PLAYER_COMBO_LABEL_SCALE = 0.315f;
		constexpr float MULTI_PLAYER_COMBO_POP_FRAMES = 8.0f;
		constexpr float MULTI_PLAYER_COMBO_GLOW_FRAMES = 14.0f;
		constexpr float JUDGE_VISIBLE_WINDOW_SEC = 0.24f;
		constexpr float HUD_LIFE_Y = 11.0f;
		constexpr float HUD_LIFE_HEIGHT = 104.0f;
		constexpr float PREVIEW_TOOLBAR_HUD_PADDING = 16.0f;
		constexpr float HUD_PAUSE_BUTTON_CENTER_X = 1834.56f;
		constexpr float HUD_PAUSE_BUTTON_CENTER_Y = 67.71f;
		constexpr float HUD_PAUSE_BUTTON_RADIUS = 39.55f;
		// v1 UI HUD layout, replicated from the v1-skin exo and Lua objects in pjsekai-overlay-APPEND (1920x1080 design).
		constexpr float V1_LIFE_X = 1423.0f;
		constexpr float V1_LIFE_Y = 25.5f;
		constexpr float V1_LIFE_WIDTH = 472.0f;
		constexpr float V1_LIFE_HEIGHT = 124.0f;
		constexpr float V1_LIFE_DIGIT_RIGHT_X = 1734.0f;
		constexpr float V1_LIFE_DIGIT_CENTER_Y = 54.05f;
		constexpr float V1_LIFE_DIGIT_STEP = 25.0f;
		constexpr float V1_LIFE_DIGIT_SCALE = 0.73f;
		constexpr float V1_PAUSE_BUTTON_CENTER_X = 1834.5f;
		constexpr float V1_PAUSE_BUTTON_CENTER_Y = 85.0f;
		constexpr float V1_PAUSE_BUTTON_RADIUS = 46.0f;
		constexpr float V1_SCORE_CENTER_X = 418.3f;
		constexpr float V1_SCORE_CENTER_Y = 92.0f;
		constexpr float V1_SCORE_WIDTH = 779.0f;
		constexpr float V1_SCORE_HEIGHT = 154.0f;
		constexpr float V1_SCORE_BAR_X = 125.0f;
		constexpr float V1_SCORE_BAR_WIDTH = 610.0f;
		constexpr float V1_SCORE_DIGIT_X = 173.8f;
		constexpr float V1_SCORE_DIGIT_CENTER_Y = 123.5f;
		constexpr float V1_SCORE_DIGIT_STEP = 34.5f;
		constexpr float V1_COMBO_CENTER_X = 1644.0f;
		constexpr float V1_COMBO_CENTER_Y = 450.0f;
		constexpr float V1_COMBO_OBJECT_SCALE = 1.44f;
		constexpr float V1_COMBO_DIGIT_SCALE = 0.70f;
		constexpr float V1_COMBO_DIGIT_STEP = 72.0f;
		constexpr float V1_COMBO_TAG_SCALE = 0.67f;
		constexpr float V1_COMBO_TAG_OFFSET_Y = -67.0f;
		constexpr float V1_COMBO_TAG_GLOW_OFFSET_Y = -70.0f;

		float clamp01(float value)
		{
			return std::max(0.0f, std::min(1.0f, value));
		}

		ImTextureID toImTextureID(const Texture& texture)
		{
			return static_cast<ImTextureID>(texture.getID());
		}

		void drawComboImage(ImDrawList* drawList, const Texture& texture, float x, float y, float width, float height, float alpha)
		{
			if (!drawList || texture.getID() == 0 || width <= 0.1f || height <= 0.1f)
				return;

			const int value = static_cast<int>(std::lround(clamp01(alpha) * 255.0f));
			if (value <= 0)
				return;

			drawList->AddImage(
				toImTextureID(texture),
				ImVec2(x, y),
				ImVec2(x + width, y + height),
				ImVec2(0.0f, 0.0f),
				ImVec2(1.0f, 1.0f),
				IM_COL32(255, 255, 255, value)
			);
		}

		void drawHudImageClipX(ImDrawList* drawList, const Texture& texture, float x, float y, float width, float height, float ratio, float alpha)
		{
			if (!drawList || texture.getID() == 0 || width <= 0.1f || height <= 0.1f)
				return;

			const float clippedRatio = clamp01(ratio);
			if (clippedRatio <= 0.001f)
				return;

			const int value = static_cast<int>(std::lround(clamp01(alpha) * 255.0f));
			if (value <= 0)
				return;

			drawList->AddImage(
				toImTextureID(texture),
				ImVec2(x, y),
				ImVec2(x + width * clippedRatio, y + height),
				ImVec2(0.0f, 0.0f),
				ImVec2(clippedRatio, 1.0f),
				IM_COL32(255, 255, 255, value)
			);
		}

		const Texture* getEditorTexture(const std::string& filename)
		{
			const int textureIndex = ResourceManager::getTextureByFilename(Application::getAppDir() + "res/editor/" + filename);
			return textureIndex >= 0 ? &ResourceManager::textures[textureIndex] : nullptr;
		}

		const Texture* getComboTexture(const std::string& filename)
		{
			return getEditorTexture("combo/" + filename);
		}

		const Texture* getHudTexture(const std::string& filename)
		{
			return getEditorTexture("hud/" + filename);
		}

		// Skill tag animation, replicated from the @Skill script in pjsekai-overlay-APPEND.
		// The overlay buffers are 600x136 pixels and centered at (140.5, 358.6) on a 1920x1080 screen.
		constexpr float SKILL_TAG_OBJECT_SCALE = 1.075f;
		constexpr float SKILL_TAG_CENTER_X = 140.5f;
		constexpr float SKILL_TAG_CENTER_Y = 358.6f;
		constexpr float SKILL_TAG_FRAMERATE = 60.0f;
		constexpr float SKILL_TAG_SPEED = 1.0f;
		constexpr float SKILL_TAG_DURATION_FRAMES = 240.0f;
		constexpr float SKILL_TAG_DIGIT_ZOOM = 0.78f;

		struct SkillTagAnimation
		{
			float shiftFax{};
			float shiftText1{};
			float alphaText1{ 1.0f };
			float shiftText2{ -1.0f };
			float alphaText2{ 0.0f };
		};

		SkillTagAnimation evaluateSkillTagAnimation(float progressFrame, float speed)
		{
			SkillTagAnimation animation;
			if (progressFrame < 0.0f || speed <= 0.0f)
			{
				animation.shiftFax = 0.0f;
				animation.shiftText2 = 0.0f;
				animation.alphaText1 = 0.0f;
				animation.alphaText2 = 0.0f;
				return animation;
			}

			const float progress = progressFrame * speed;
			const float open = (progressFrame / 12.0f) * speed;
			const float openEase = 1.0f - std::min(1.0f, open);
			animation.shiftFax = std::max(0.0f, 1.0f - openEase * openEase);
			if (progress >= 19.0f)
			{
				const float closeEase = 1.0f - std::min(1.0f, open - 19.0f);
				animation.shiftFax = std::min(1.0f, closeEase * closeEase);
			}

			if (progress >= 9.5f)
			{
				const float textEase = 1.0f - std::min(1.0f, 2.0f * open - 19.0f);
				animation.shiftText1 = std::max(0.0f, 1.0f - textEase * textEase);
				animation.alphaText1 = std::min(1.0f, textEase * textEase);
			}

			if (progress >= 10.0f)
			{
				const float textEase = 1.0f - std::min(1.0f, 2.0f * open - 20.0f);
				animation.shiftText2 = -std::min(1.0f, textEase * textEase);
				animation.alphaText2 = std::max(0.0f, std::min(1.0f, 1.0f - textEase * textEase));
			}

			return animation;
		}

		std::string getSkillTagValueText(int effect, int level)
		{
			const int clampedLevel = std::clamp(level, 1, 4);
			if (effect == 1)
				return std::to_string(350 + 50 * (clampedLevel - 1));
			if (effect == 2)
			{
				char buffer[16]{};
				std::snprintf(buffer, sizeof(buffer), "%.1fs", 5.5f + 0.5f * static_cast<float>(clampedLevel - 1));
				return buffer;
			}
			return std::to_string(100 + 5 * ((clampedLevel - 1) + std::max(0, clampedLevel - 3))) + "%";
		}

		std::string resolveSkillThumbnailPath(const std::string& name)
		{
			if (name.empty())
				return {};
			if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos)
				return IO::File::exists(name) ? name : std::string();

			const std::string cached = std::string(Application::getUserDataDir()) + "skill_tag/thumbnail/chara/" + name;
			if (IO::File::exists(cached))
				return cached;

			const std::string bundled = std::string(Application::getAppDir()) + "res/editor/overlay/skill/profile/" + name;
			if (IO::File::exists(bundled))
				return bundled;

			return {};
		}

		std::string resolvePlayerThumbnailPath(const std::string& name, int slot)
		{
			if (name.empty())
				return std::string(Application::getAppDir()) + "res/editor/hud/players/player" + std::to_string(slot + 1) + ".png";
			if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos)
				return IO::File::exists(name) ? name : std::string();

			const std::string cached = std::string(Application::getUserDataDir()) + "skill_tag/thumbnail/chara/" + name;
			if (IO::File::exists(cached))
				return cached;

			const std::string bundled = std::string(Application::getAppDir()) + "res/editor/overlay/skill/profile/" + name;
			if (IO::File::exists(bundled))
				return bundled;

			return {};
		}

		const Texture* loadHudTextureFile(const std::string& path)
		{
			if (path.empty())
				return nullptr;

			int textureIndex = ResourceManager::getTextureByFilename(path);
			if (textureIndex < 0)
			{
				if (!IO::File::exists(path))
					return nullptr;
				ResourceManager::loadTexture(path);
				textureIndex = ResourceManager::getTextureByFilename(path);
			}
			return textureIndex >= 0 && textureIndex < static_cast<int>(ResourceManager::textures.size())
				? &ResourceManager::textures[textureIndex]
				: nullptr;
		}

		// AUTO LIVE tag, replicated from the @Auto script in pjsekai-overlay-APPEND.
		// The overlay buffer is 330x74 pixels and sits at the bottom-right corner of the HUD on a 1920x1080 screen.
		constexpr float AUTO_LIVE_TAG_CENTER_X = 1704.5f;
		constexpr float AUTO_LIVE_TAG_CENTER_Y = 996.0f;
		constexpr float AUTO_LIVE_TAG_WIDTH = 330.0f;
		constexpr float AUTO_LIVE_TAG_HEIGHT = 74.0f;
		constexpr float AUTO_LIVE_TAG_START_SEC = 1.6f;
		constexpr float AUTO_LIVE_TAG_PULSE_PERIOD_SEC = 1.25f;
		constexpr float AUTO_LIVE_TAG_PULSE_CYCLE = 1.2f;

		float evaluateAutoLiveTagAlpha(float autoLiveTimeSec)
		{
			if (autoLiveTimeSec - AUTO_LIVE_TAG_START_SEC < 0.0f)
				return 0.0f;
			const float phase = std::fmod((autoLiveTimeSec - AUTO_LIVE_TAG_START_SEC) / AUTO_LIVE_TAG_PULSE_PERIOD_SEC,
				AUTO_LIVE_TAG_PULSE_CYCLE);
			return std::max(0.0f, std::sin(phase * 3.14159265358979323846f));
		}

		void drawAutoLiveTag(ImDrawList* drawList, float autoLiveTimeSec, float x, float y, float width, float height)
		{
			const float alpha = evaluateAutoLiveTagAlpha(autoLiveTimeSec);
			if (alpha <= 0.001f)
				return;

			const Texture* texture = getHudTexture(config.pvAutoLiveText == 1 ? "autolive-en.png" : "autolive.png");
			if (!texture)
				return;

			drawComboImage(drawList, *texture, x, y, width, height, alpha);
		}

		void drawSkillTag(ImDrawList* drawList, const ScoreContext& context, float chartTimeSec,
			float originX, float originY, float uiScale)
		{
			if (!drawList || context.score.skills.empty() || context.score.tempoChanges.empty())
				return;

			struct SkillEvent
			{
				double time;
				int order;
			};

			std::vector<SkillEvent> events;
			events.reserve(context.score.skills.size());
			for (size_t i = 0; i < context.score.skills.size(); ++i)
			{
				events.push_back({
					static_cast<double>(accumulateDuration(context.score.skills[i].tick, TICKS_PER_BEAT, context.score.tempoChanges)),
					static_cast<int>(i)
				});
			}
			std::sort(events.begin(), events.end(), [](const SkillEvent& left, const SkillEvent& right)
			{
				if (left.time != right.time)
					return left.time < right.time;
				return left.order < right.order;
			});

			int activeEvent = -1;
			for (int index = 0; index < static_cast<int>(events.size()); ++index)
			{
				if (events[index].time <= static_cast<double>(chartTimeSec) + 0.0001)
					activeEvent = index;
				else
					break;
			}
			if (activeEvent < 0)
				return;

			const float progressFrame = (chartTimeSec - static_cast<float>(events[activeEvent].time)) * SKILL_TAG_FRAMERATE;
			if (progressFrame < 0.0f || progressFrame * SKILL_TAG_SPEED >= SKILL_TAG_DURATION_FRAMES)
				return;

			const SkillTagAnimation animation = evaluateSkillTagAnimation(progressFrame, SKILL_TAG_SPEED);
			if (animation.shiftFax <= 0.001f)
				return;

			auto sx = [&](float x) { return originX + x * uiScale; };
			auto sy = [&](float y) { return originY + y * uiScale; };
			auto ss = [&](float value) { return value * uiScale; };

			auto loadSkillTexture = [](const std::string& path) -> const Texture*
			{
				if (path.empty())
					return nullptr;

				int textureIndex = ResourceManager::getTextureByFilename(path);
				if (textureIndex < 0)
				{
					if (!IO::File::exists(path))
						return nullptr;
					ResourceManager::loadTexture(path);
					textureIndex = ResourceManager::getTextureByFilename(path);
				}
				return textureIndex >= 0 && textureIndex < static_cast<int>(ResourceManager::textures.size())
					? &ResourceManager::textures[textureIndex]
					: nullptr;
			};

			auto drawTexture = [&](const Texture* texture, float offsetX, float offsetY, float zoom, float alpha)
			{
				if (!texture || texture->getID() == 0)
					return;
				const int alphaByte = static_cast<int>(std::lround(clamp01(alpha) * 255.0f));
				if (alphaByte <= 0)
					return;

				const float centerX = sx(SKILL_TAG_CENTER_X + offsetX * SKILL_TAG_OBJECT_SCALE);
				const float centerY = sy(SKILL_TAG_CENTER_Y + offsetY * SKILL_TAG_OBJECT_SCALE);
				const float width = ss(static_cast<float>(texture->getWidth()) * zoom * SKILL_TAG_OBJECT_SCALE);
				const float height = ss(static_cast<float>(texture->getHeight()) * zoom * SKILL_TAG_OBJECT_SCALE);
				if (width <= 0.1f || height <= 0.1f)
					return;

				drawList->AddImage(
					toImTextureID(*texture),
					ImVec2(centerX - width * 0.5f, centerY - height * 0.5f),
					ImVec2(centerX + width * 0.5f, centerY + height * 0.5f),
					ImVec2(0.0f, 0.0f),
					ImVec2(1.0f, 1.0f),
					IM_COL32(255, 255, 255, alphaByte));
			};

			auto drawSkinImage = [&](const std::string& relativePath, float offsetX, float offsetY, float zoom, float alpha)
			{
				if (alpha <= 0.001f)
					return;
				drawTexture(loadSkillTexture(std::string(Application::getAppDir()) + "res/editor/overlay/skill/" + relativePath),
					offsetX, offsetY, zoom, alpha);
			};

			const int effect = std::clamp(config.pvSkillEffect, 0, 2);
			const int level = std::clamp(config.pvSkillLevel, 1, 4);
			static const char* const skillTagBackgrounds[] = { "Score-UP.png", "Life-UP.png", "Skill-UP.png" };
			drawSkinImage(skillTagBackgrounds[effect], 64.0f * animation.shiftFax, 0.0f, 1.0f, animation.shiftFax);

			if (!config.pvSkillThumbnails.empty())
			{
				const std::string thumbnailName = config.pvSkillThumbnails[static_cast<size_t>(activeEvent) % config.pvSkillThumbnails.size()];
				const std::string thumbnailPath = resolveSkillThumbnailPath(thumbnailName);
				if (!thumbnailPath.empty())
				{
					const Texture* thumbnailTexture = loadSkillTexture(thumbnailPath);
					if (thumbnailTexture)
						drawTexture(thumbnailTexture, -97.0f + 64.0f * animation.shiftFax, 14.5f, 0.57f, animation.shiftFax);
				}
			}

			drawSkinImage("digit/Lv.png",
				120.0f + 64.0f * animation.shiftFax - 10.0f * animation.shiftText1, 31.5f, 1.0f,
				animation.shiftFax * animation.alphaText1);
			drawSkinImage("digit/" + std::to_string(level) + ".png",
				167.0f + 64.0f * animation.shiftFax - 10.0f * animation.shiftText1, 31.0f, 0.82f,
				animation.shiftFax * animation.alphaText1);

			const std::string valueText = getSkillTagValueText(effect, level);
			const int length = static_cast<int>(valueText.size());
			float shiftStartX = 0.0f;
			float shiftAfterX1 = 0.0f;
			float shiftAfterX2 = 0.0f;
			float shiftPeriodX = 0.0f;
			int specials = 0;
			for (int index = length - 1; index >= 0; --index)
			{
				const char digit = valueText[static_cast<size_t>(index)];
				const char digitAfter = index + 1 < length ? valueText[static_cast<size_t>(index + 1)] : '\0';
				float shiftSize = 1.0f;
				if (digit == '%' || digit == 's')
				{
					shiftStartX -= 4.0f;
					shiftSize = 1.0f / SKILL_TAG_DIGIT_ZOOM;
				}
				if (digitAfter == '%' || digitAfter == 's')
				{
					shiftAfterX1 -= 29.0f;
					++specials;
				}
				if (digit == '.')
					shiftPeriodX += 8.5f;
				if (digitAfter == '.')
				{
					shiftAfterX2 -= 17.5f;
					++specials;
				}

				const float x = 167.0f - 27.5f * static_cast<float>(length - 1 - index - specials) + shiftPeriodX +
					shiftStartX + shiftAfterX1 + shiftAfterX2 + 64.0f * animation.shiftFax - 10.0f * animation.shiftText2;
				drawSkinImage("digit/" + std::string(1, digit) + ".png", x, 33.0f, SKILL_TAG_DIGIT_ZOOM * shiftSize,
					animation.shiftFax * animation.alphaText2);
			}
		}

		constexpr int MP4_EXPORT_ASPECT_NUMERATORS[] = { 16, 4, 21 };
		constexpr int MP4_EXPORT_ASPECT_DENOMINATORS[] = { 9, 3, 9 };
		constexpr int MP4_EXPORT_ASPECT_CUSTOM = 3;
		constexpr float MP4_EXPORT_CUSTOM_RATIO_MIN = 0.1f;
		constexpr float MP4_EXPORT_CUSTOM_RATIO_MAX = 100.0f;
		constexpr int MP4_EXPORT_HEIGHTS[] = { 720, 1080, 1440, 2160 };
		constexpr int MP4_EXPORT_FPS_VALUES[] = { 30, 60, 120 };
		constexpr const char* MP4_EXPORT_ENCODERS[] = { "", "libx264", "h264_nvenc", "h264_amf", "h264_qsv", "libopenh264" };
		constexpr const char* MP4_EXPORT_ENCODER_SPEEDS[] = { "veryslow", "slower", "slow", "medium", "fast", "faster", "veryfast" };
		constexpr int MP4_EXPORT_AUDIO_BITRATES[] = { 128, 192, 256, 320 };

		float sanitizeMp4CustomRatioValue(float value)
		{
			if (!std::isfinite(value))
				return MP4_EXPORT_CUSTOM_RATIO_MIN;
			return std::clamp(value, MP4_EXPORT_CUSTOM_RATIO_MIN, MP4_EXPORT_CUSTOM_RATIO_MAX);
		}

		std::pair<int, int> getMp4ExportResolution(int aspectRatio, int resolution, float customRatioWidth, float customRatioHeight)
		{
			aspectRatio = std::clamp(aspectRatio, 0, MP4_EXPORT_ASPECT_CUSTOM);
			resolution = std::clamp(resolution, 0, 3);
			double numerator = MP4_EXPORT_ASPECT_NUMERATORS[std::min(aspectRatio, 2)];
			double denominator = MP4_EXPORT_ASPECT_DENOMINATORS[std::min(aspectRatio, 2)];
			if (aspectRatio == MP4_EXPORT_ASPECT_CUSTOM)
			{
				numerator = sanitizeMp4CustomRatioValue(customRatioWidth);
				denominator = sanitizeMp4CustomRatioValue(customRatioHeight);
			}
			const int height = MP4_EXPORT_HEIGHTS[resolution];
			const int width = static_cast<int>(height * numerator / denominator);
			return { std::max(2, width & ~1), height };
		}

		int getMp4ExportFpsIndex(int fps)
		{
			for (int index = 0; index < 3; ++index)
			{
				if (MP4_EXPORT_FPS_VALUES[index] == fps)
					return index;
			}
			return 1;
		}

		int getMp4ExportAudioBitRateIndex(int bitRate)
		{
			for (int index = 0; index < 4; ++index)
			{
				if (MP4_EXPORT_AUDIO_BITRATES[index] == bitRate)
					return index;
			}
			return 1;
		}

		struct Mp4ExportTimeline
		{
			double leadIn{};
			double apStart{};
			double duration{};
			double contentEnd{};
		};

		Mp4ExportTimeline computeMp4ExportTimeline(const ScoreContext& context, bool includeIntro, bool includeAllPerfect, int fps)
		{
			Mp4ExportTimeline timeline;
			const int maxTick = std::max(0, context.scorePreviewDrawData.maxTicks);
			const int maxMeasure = context.score.tempoChanges.empty() ? 0 : accumulateMeasures(maxTick, TICKS_PER_BEAT, context.score.timeSignatures) + 1;
			const double chartEnd = context.score.tempoChanges.empty() ? 0.0
				: static_cast<double>(accumulateDuration(measureToTicks(maxMeasure, TICKS_PER_BEAT, context.score.timeSignatures), TICKS_PER_BEAT, context.score.tempoChanges));
			const double musicEnd = context.audio.isMusicInitialized() ? static_cast<double>(context.audio.getMusicEndTime()) : 0.0;
			const double musicOffsetSec = static_cast<double>(context.workingData.musicOffset) / 1000.0;
			// The info card plays first, then chart time 0 starts after the lead-in.
			timeline.leadIn = includeIntro ? ExportOverlay::getLeadInSeconds(context) : std::max(-musicOffsetSec, 0.0);
			timeline.contentEnd = std::max(chartEnd, musicEnd);
			// The ALL PERFECT animation starts 1 s after the last note.
			double lastNoteTime = -1.0;
			for (const auto& [id, note] : context.score.notes)
			{
				const double noteTime = static_cast<double>(accumulateDuration(note.tick, TICKS_PER_BEAT, context.score.tempoChanges));
				if (noteTime > lastNoteTime)
					lastNoteTime = noteTime;
			}
			if (lastNoteTime < 0.0)
				lastNoteTime = timeline.contentEnd;
			timeline.apStart = timeline.leadIn + lastNoteTime + 1.0;
			// End the video right after the first fully black frame of the ALL PERFECT fade.
			timeline.duration = includeAllPerfect
				? std::max(timeline.apStart + ExportOverlay::AP_RESULT_BLACKOUT_SEC + 1.0 / std::max(1, fps), timeline.leadIn + timeline.contentEnd)
				: timeline.leadIn + timeline.contentEnd;
			return timeline;
		}

		std::string formatMp4TrimTime(double seconds)
		{
			if (!std::isfinite(seconds) || seconds < 0.0)
				seconds = 0.0;
			const int centiseconds = static_cast<int>(std::llround(seconds * 100.0));
			return IO::formatString("%02d:%02d.%02d", centiseconds / 6000, (centiseconds / 100) % 60, centiseconds % 100);
		}

		// Visual trim bar for the MP4 export. It shows the music waveform and the note positions of the
		// full preview, with draggable handles that select the exported range.
		void drawMp4ExportTrimControl(const ScoreContext& context, const Mp4ExportTimeline& timeline, double minTrimSpan,
			double& trimStart, double& trimEnd, double& previewTime, double frameStep, int& dragMode, double& dragOffset)
		{
			const double fullDuration = std::isfinite(timeline.duration) && timeline.duration > 0.0 ? timeline.duration : 0.0;
			const double musicOffsetSec = static_cast<double>(context.workingData.musicOffset) / 1000.0;

			ImGui::TextUnformatted(getString("mp4_trim"));
			ImGui::SameLine();
			ImGui::BeginDisabled(fullDuration <= 0.0 || (trimStart <= 0.0 && trimEnd >= fullDuration));
			if (ImGui::SmallButton(getString("mp4_trim_reset")))
			{
				trimStart = 0.0;
				trimEnd = fullDuration;
				previewTime = 0.0;
				dragMode = 0;
				dragOffset = 0.0;
			}
			ImGui::EndDisabled();

			ImGui::Text("%s: %s", getString("mp4_trim_start"), formatMp4TrimTime(trimStart).c_str());
			ImGui::SameLine();
			ImGui::Text("%s: %s", getString("mp4_trim_end"), formatMp4TrimTime(trimEnd).c_str());
			ImGui::SameLine();
			ImGui::Text("%s: %s", getString("mp4_trim_length"), formatMp4TrimTime(std::max(0.0, trimEnd - trimStart)).c_str());

			const float barWidth = ImGui::GetContentRegionAvail().x;
			constexpr float barHeight = 64.0f;
			const ImVec2 barMin = ImGui::GetCursorScreenPos();
			const ImVec2 barMax{ barMin.x + barWidth, barMin.y + barHeight };
			ImGui::InvisibleButton("##mp4_trim_bar", ImVec2(barWidth, barHeight), ImGuiButtonFlags_NoNavFocus);
			const bool barHovered = ImGui::IsItemHovered();
			const bool barActive = ImGui::IsItemActive();

			auto timeToX = [&](double time) -> float
			{
				if (fullDuration <= 0.0)
					return barMin.x;
				return barMin.x + static_cast<float>(std::clamp(time / fullDuration, 0.0, 1.0)) * barWidth;
			};
			auto xToTime = [&](float x) -> double
			{
				if (barWidth <= 0.0f || fullDuration <= 0.0)
					return 0.0;
				return std::clamp(static_cast<double>(x - barMin.x) / barWidth, 0.0, 1.0) * fullDuration;
			};

			const double minSpan = std::min(fullDuration, std::max(0.0, minTrimSpan));
			float startX = timeToX(trimStart);
			float endX = timeToX(trimEnd);
			auto updatePreviewTime = [&]()
			{
				previewTime = dragMode == 2 ? std::max(trimStart, trimEnd - std::max(0.0, frameStep)) : trimStart;
			};
			const float mouseX = ImGui::GetMousePos().x;
			constexpr float handleHalfWidth = 4.0f;
			constexpr float grabRadius = 10.0f;

			if (fullDuration > 0.0)
			{
				if (ImGui::IsItemActivated())
				{
					const double mouseTime = xToTime(mouseX);
					const float startDistance = std::abs(mouseX - startX);
					const float endDistance = std::abs(mouseX - endX);
					if (startDistance <= grabRadius && startDistance <= endDistance)
						dragMode = 1;
					else if (endDistance <= grabRadius)
						dragMode = 2;
					else if (mouseX > startX && mouseX < endX)
					{
						dragMode = 3;
						dragOffset = mouseTime - trimStart;
					}
					else
						dragMode = mouseX < startX ? 1 : 2;
					updatePreviewTime();
				}

				if (barActive && ImGui::IsMouseDown(ImGuiMouseButton_Left))
				{
					const double mouseTime = xToTime(mouseX);
					if (dragMode == 1)
						trimStart = std::clamp(mouseTime, 0.0, std::max(0.0, trimEnd - minSpan));
					else if (dragMode == 2)
						trimEnd = std::clamp(mouseTime, std::min(fullDuration, trimStart + minSpan), fullDuration);
					else if (dragMode == 3)
					{
						const double span = trimEnd - trimStart;
						const double newStart = std::clamp(mouseTime - dragOffset, 0.0, std::max(0.0, fullDuration - span));
						trimStart = newStart;
						trimEnd = newStart + span;
					}
					updatePreviewTime();
				}
				if (ImGui::IsItemDeactivated())
					dragMode = 0;
			}

			startX = timeToX(trimStart);
			endX = timeToX(trimEnd);

			int hoverHandle = 0;
			if (barHovered && !barActive && fullDuration > 0.0)
			{
				const float startDistance = std::abs(mouseX - startX);
				const float endDistance = std::abs(mouseX - endX);
				if (startDistance <= grabRadius && startDistance <= endDistance)
					hoverHandle = 1;
				else if (endDistance <= grabRadius)
					hoverHandle = 2;
				else if (mouseX > startX && mouseX < endX)
					hoverHandle = 3;
			}
			if (barActive || hoverHandle != 0)
				ImGui::SetMouseCursor(hoverHandle == 3 || (barActive && dragMode == 3) ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_ResizeEW);

			ImDrawList* drawList = ImGui::GetWindowDrawList();
			const ImU32 accent = ImGui::GetColorU32(ImGuiCol_SliderGrab);
			drawList->AddRectFilled(barMin, barMax, ImGui::GetColorU32(ImGuiCol_FrameBg), 4.0f);
			drawList->PushClipRect(barMin, barMax, true);

			// Music waveform at the same positions as in the exported video.
			const Audio::WaveformMipChain& waveform = !context.waveformL.isEmpty() ? context.waveformL : context.waveformR;
			if (!waveform.isEmpty() && waveform.isDoneProcessing() && barWidth >= 1.0f && fullDuration > 0.0)
			{
				const double secondsPerPixel = fullDuration / static_cast<double>(barWidth);
				const Audio::WaveformMip& mip = waveform.findClosestMip(secondsPerPixel);
				const float centerY = (barMin.y + barMax.y) * 0.5f;
				const float maxHalfHeight = barHeight * 0.45f;
				const int pixelCount = std::max(1, static_cast<int>(barWidth));
				for (int x = 0; x < pixelCount; ++x)
				{
					const double outputTime = fullDuration * (static_cast<double>(x) + 0.5) / pixelCount;
					const double sourceTime = outputTime - timeline.leadIn - musicOffsetSec;
					if (sourceTime < 0.0 || sourceTime >= waveform.durationInSeconds)
						continue;
					const float amplitude = std::min(1.0f, std::abs(waveform.getAmplitudeAt(mip, sourceTime, secondsPerPixel)));
					const float halfHeight = std::max(0.5f, amplitude * maxHalfHeight);
					const float px = barMin.x + static_cast<float>(x) + 0.5f;
					drawList->AddLine(ImVec2(px, centerY - halfHeight), ImVec2(px, centerY + halfHeight), IM_COL32(255, 255, 255, 48), 1.0f);
				}
			}

			// Note positions across the lanes.
			if (!context.score.tempoChanges.empty())
			{
				const float laneTop = barMin.y + 5.0f;
				const float laneStep = (barHeight - 10.0f) / static_cast<float>(MAX_LANE);
				for (const auto& [id, note] : context.score.notes)
				{
					const double noteTime = static_cast<double>(accumulateDuration(note.tick, TICKS_PER_BEAT, context.score.tempoChanges)) + timeline.leadIn;
					if (noteTime < 0.0 || noteTime > fullDuration)
						continue;
					const int lane = std::clamp(note.lane, MIN_LANE, MAX_LANE);
					const float x = timeToX(noteTime);
					const float y = laneTop + static_cast<float>(lane) * laneStep;
					ImU32 color = IM_COL32(235, 235, 235, 190);
					if (note.critical)
						color = IM_COL32(255, 196, 70, 230);
					else if (note.isFlick())
						color = IM_COL32(255, 120, 180, 210);
					else if (note.getType() == NoteType::Hold || note.getType() == NoteType::HoldEnd)
						color = IM_COL32(100, 210, 230, 200);
					drawList->AddRectFilled(ImVec2(x - 1.0f, y - 2.0f), ImVec2(x + 1.0f, y + 2.0f), color);
				}
			}

			// Dim the parts outside the selected range.
			drawList->AddRectFilled(barMin, ImVec2(startX, barMax.y), IM_COL32(0, 0, 0, 150));
			drawList->AddRectFilled(ImVec2(endX, barMin.y), barMax, IM_COL32(0, 0, 0, 150));
			drawList->AddRectFilled(ImVec2(startX, barMin.y), ImVec2(endX, barMax.y), IM_COL32(255, 255, 255, 10));
			drawList->AddLine(ImVec2(startX, barMin.y + 1.0f), ImVec2(endX, barMin.y + 1.0f), accent, 2.0f);
			drawList->AddLine(ImVec2(startX, barMax.y - 1.0f), ImVec2(endX, barMax.y - 1.0f), accent, 2.0f);
			drawList->PopClipRect();

			drawList->AddRect(barMin, barMax, ImGui::GetColorU32(ImGuiCol_Border), 4.0f);

			if (fullDuration > 0.0)
			{
				const float previewX = timeToX(previewTime);
				drawList->AddLine(ImVec2(previewX, barMin.y + 2.0f), ImVec2(previewX, barMax.y - 2.0f), IM_COL32(255, 255, 255, 210), 1.5f);
			}

			auto drawHandle = [&](float x, int index)
			{
				const bool highlighted = dragMode == index || (dragMode == 0 && hoverHandle == index);
				const ImU32 color = highlighted ? ImGui::GetColorU32(ImGuiCol_SliderGrabActive) : accent;
				const float handleMinX = std::clamp(x - handleHalfWidth, barMin.x, std::max(barMin.x, barMax.x - handleHalfWidth * 2.0f));
				const ImVec2 handleMin{ handleMinX, barMin.y };
				const ImVec2 handleMax{ handleMinX + handleHalfWidth * 2.0f, barMax.y };
				drawList->AddRectFilled(handleMin, handleMax, color, 3.0f);
				const float centerX = (handleMin.x + handleMax.x) * 0.5f;
				const float centerY = (barMin.y + barMax.y) * 0.5f;
				const ImU32 gripColor = ImGui::GetColorU32(ImGuiCol_Text);
				drawList->AddLine(ImVec2(centerX - 1.5f, centerY - 8.0f), ImVec2(centerX - 1.5f, centerY + 8.0f), gripColor, 1.0f);
				drawList->AddLine(ImVec2(centerX + 1.5f, centerY - 8.0f), ImVec2(centerX + 1.5f, centerY + 8.0f), gripColor, 1.0f);
			};
			drawHandle(startX, 1);
			drawHandle(endX, 2);

			ImGui::Spacing();
			ImGui::TextDisabled("%s", getString("mp4_trim_hint"));
		}

		std::string scoreDigitsText(int score)
		{
			std::string text = std::to_string(std::max(0, score));
			while (text.size() < 8)
				text.insert(text.begin(), 'n');

			return text;
		}

		float scoreDigitOpticalOffsetPx(char ch, bool shadow)
		{
			switch (ch)
			{
			case '0':
			case 'n':
				return shadow ? -0.024f : -0.036f;
			case '1':
				return shadow ? 3.089f : 3.166f;
			case '2':
				return shadow ? 0.498f : 0.472f;
			case '3':
				return shadow ? 1.294f : 2.255f;
			case '4':
				return shadow ? 0.436f : 0.966f;
			case '5':
				return shadow ? -0.421f : 0.086f;
			case '6':
				return shadow ? -0.071f : -0.876f;
			case '7':
				return shadow ? -0.891f : -0.689f;
			case '8':
				return shadow ? 0.216f : 0.203f;
			case '9':
				return shadow ? 0.067f : 0.868f;
			default:
				return 0.0f;
			}
		}
	}

	ScorePreviewBackground::ScorePreviewBackground() : backgroundFile(), jacketFile{}, brightness(0.5f), frameBuffer{2048, 2048}, init{false}
	{

	}

	ScorePreviewBackground::~ScorePreviewBackground()
	{
		frameBuffer.dispose();
	}

	void ScorePreviewBackground::setBrightness(float value)
	{
		brightness = value;
	}

	void ScorePreviewBackground::update(Renderer* renderer, const Jacket& jacket)
	{
		init = true;
		backgroundFile = config.backgroundImage;
		jacketFile = jacket.getFilename();
		brightness = config.pvBackgroundBrightness;
		bool useDefaultTexture = backgroundFile.empty() || !IO::File::exists(backgroundFile);
		Texture backgroundTex = { useDefaultTexture ? Application::getAppDir() + "res/editor/default.png" : backgroundFile};
		const float bgWidth = backgroundTex.getWidth(), bgHeight = backgroundTex.getHeight();
		if (bgWidth != frameBuffer.getWidth() || bgHeight != frameBuffer.getHeight())
			frameBuffer.resize(bgWidth, bgHeight);
		frameBuffer.bind();
		frameBuffer.clear(0, 0, 0, 0);
		int shaderId;
		if ((shaderId = ResourceManager::getShader("basic2d")) == -1) return;
		Shader* basicShader = ResourceManager::shaders[shaderId];
		int index = ResourceManager::getTexture("stage");
		if (index == -1)
			return;

		basicShader->use();

		// DirectXMath dies when projection size is too small
		const float projectionX{ std::max(bgWidth, 10.f) };
		const float projectionY{ std::max(bgHeight, 10.f) };
		basicShader->setMatrix4("projection", Camera::getOffCenterOrthographicProjection(0, projectionX, 0, projectionY));
		
		if (backgroundTex.getID() > 0)
		{
			renderer->beginBatch();
			renderer->drawRectangle({0, 0}, {bgWidth, bgHeight}, backgroundTex, 0, bgWidth, 0, bgHeight, defaultTint, 0);
			renderer->endBatch();
			if (useDefaultTexture && IO::File::exists(jacket.getFilename()))
				updateDrawDefaultJacket(renderer, jacket);
		}
		frameBuffer.unblind();
		backgroundTex.dispose();
	}

	void ScorePreviewBackground::updateDrawDefaultJacket(Renderer* renderer, const Jacket& jacket)
	{
		if (jacket.getFilename().empty()) return;
		int index = ResourceManager::getTexture("stage");
		if (index == -1) return;
		const Texture& stage = ResourceManager::textures[index];
		const Sprite* sprite;
		if (stage.sprites.size() < STAGE_SPR_COUNT) return;
		int shaderId;
		if ((shaderId = ResourceManager::getShader("basic2d")) == -1) return;
		Shader* basicShader = ResourceManager::shaders[shaderId];
		if ((shaderId = ResourceManager::getShader("masking")) == -1) return;
		Shader* maskShader = ResourceManager::shaders[shaderId];
		
		DirectX::XMFLOAT4 defCol = {defaultTint.r, defaultTint.g, defaultTint.b, defaultTint.a};
		DirectX::XMFLOAT4 mainCol = { 1, 1, 1, 0.65 };
		DirectX::XMFLOAT4 mirrorCol = { 1, 1, 1, 0.35 };
		auto mainLeftPos = Engine::quadvPos(602, 602 + 264, 816, 816 + 174);
		auto mainRightPos = Engine::quadvPos(1205, 1205 + 200, 629, 629 + 114);
		auto mirrorLeftPos = Engine::quadvPos(615, 615 + 256, 1170, 1170 + 162);
		auto mirrorRightPos = Engine::quadvPos(1186, 1186 + 196, 1387, 1387 + 105);
		auto mainLeftMask = Engine::quadUV(stage.sprites[SPR_JACKET_LEFT_MASK], stage);
		auto mainRightMask = Engine::quadUV(stage.sprites[SPR_JACKET_RIGHT_MASK], stage);
		auto mirrorLeftMask = Engine::quadUV(stage.sprites[SPR_MIRROR_JACKET_LEFT_MASK], stage);
		auto mirrorRightMask = Engine::quadUV(stage.sprites[SPR_MIRROR_JACKET_RIGHT_MASK], stage);

		maskShader->use();
		maskShader->setInt("baseTex", 0);
		maskShader->setInt("maskTex", 1);
		maskShader->setMatrix4("projection", Camera::getOffCenterOrthographicProjection(0, 2048, 0, 2048));
		renderer->beginBatch();
		renderer->pushQuadMasked(mainLeftPos, DefaultJacket::getLeftUV(), mainLeftMask, mainCol, jacket.getTexID(), stage.getID());
		renderer->pushQuadMasked(mainRightPos, DefaultJacket::getRightUV(), mainRightMask, mainCol, jacket.getTexID(), stage.getID());
		renderer->pushQuadMasked(mirrorLeftPos, DefaultJacket::getLeftMirrorUV(), mirrorLeftMask, mirrorCol, jacket.getTexID(), stage.getID());
		renderer->pushQuadMasked(mirrorRightPos, DefaultJacket::getRightMirrorUV(), mirrorRightMask, mirrorCol, jacket.getTexID(), stage.getID());
		renderer->endBatch();
		
		basicShader->use();
		basicShader->setMatrix4("projection", Camera::getOffCenterOrthographicProjection(0, 2048, 0, 2048));
		renderer->beginBatch();
		renderer->pushQuad(mainLeftPos, mainLeftMask, DirectX::XMMatrixIdentity(), defCol, stage.getID(), 0);
		renderer->pushQuad(mainRightPos, mainRightMask, DirectX::XMMatrixIdentity(), defCol, stage.getID(), 0);
		renderer->pushQuad(mirrorLeftPos, mirrorLeftMask, DirectX::XMMatrixIdentity(), defCol, stage.getID(), 0);
		renderer->pushQuad(mirrorRightPos, mirrorRightMask, DirectX::XMMatrixIdentity(), defCol, stage.getID(), 0);

		sprite = &stage.sprites[SPR_JACKET_WINDOW];
		renderer->drawRectangle({682, 497}, {686, 686}, stage, sprite->getX1(), sprite->getX2(), sprite->getY1(), sprite->getY2(), defaultTint, 1);
		sprite = &stage.sprites[SPR_MIRROR_JACKET_WINDOW];
		renderer->drawRectangle({699, 958}, {651, 650}, stage, sprite->getX1(), sprite->getX2(), sprite->getY1(), sprite->getY2(), defaultTint.scaleAlpha(0.6f), 1);
		renderer->endBatch();

		auto mainWindowPos = Engine::quadvPos(824, 824 + 400, 666, 666 + 384);
		auto mainWindowMask = Engine::quadUV(stage.sprites[SPR_JACKET_MASK], stage);
		auto mirrorWindowPos = Engine::quadvPos(834, 834 + 386, 1120, 1120 + 336);
		auto mirrorWindowMask = Engine::quadUV(stage.sprites[SPR_MIRROR_JACKET_MASK], stage);
		maskShader->use();
		renderer->beginBatch();
		renderer->pushQuadMasked(mainWindowPos, DefaultJacket::getCenterUV(), mainWindowMask, {1, 1, 1, 0.8}, jacket.getTexID(), stage.getID());
		renderer->pushQuadMasked(mirrorWindowPos, DefaultJacket::getMirrorCenterUV(), mirrorWindowMask, {1, 1, 1, 0.5}, jacket.getTexID(), stage.getID());
		renderer->endBatch();

		basicShader->use();
		renderer->beginBatch();
		renderer->pushQuad(mainWindowPos, mainWindowMask, DirectX::XMMatrixIdentity(), defCol, stage.getID(), 0);
		renderer->pushQuad(mirrorWindowPos, mirrorWindowMask, DirectX::XMMatrixIdentity(), defCol, stage.getID(), 0);
		sprite = &stage.sprites[SPR_SEKAI_FLOOR];
		renderer->drawRectangle({0, 1251}, {sprite->getWidth(), sprite->getHeight()}, stage, sprite->getX1(), sprite->getX2(), sprite->getY1(), sprite->getY2(), defaultTint.scaleAlpha(0.8f), 1);
		renderer->endBatch();
	}

	bool ScorePreviewBackground::shouldUpdate(const Jacket& jacket) const
	{
		return !init || backgroundFile != config.backgroundImage || jacketFile != jacket.getFilename();
	}

	void ScorePreviewBackground::draw(Renderer *renderer, float scrWidth, float scrHeight) const
	{
		float bgScrWidth = frameBuffer.getWidth(), bgScrHeight = frameBuffer.getHeight(), targetWidth, targetHeight;
		if (!backgroundFile.empty())
		{
			Utils::fillRect(scrWidth, scrHeight, bgScrWidth / bgScrHeight, bgScrWidth, bgScrHeight);
			targetWidth = Engine::STAGE_TARGET_WIDTH;
			targetHeight = Engine::STAGE_TARGET_HEIGHT;
		}
		else
		{
			bgScrWidth = Engine::BACKGROUND_SIZE;
			bgScrHeight = Engine::BACKGROUND_SIZE;
			targetWidth = Engine::STAGE_TARGET_WIDTH;
			targetHeight = Engine::STAGE_TARGET_HEIGHT;
		}
		
		const float bgWidth = bgScrWidth / (targetWidth * Engine::STAGE_WIDTH_RATIO);
		const float bgLeft = -bgWidth / 2;
		const float bgHeight = bgScrHeight / (targetHeight * Engine::STAGE_HEIGHT_RATIO);
		const float centerY = 0.5f / Engine::STAGE_HEIGHT_RATIO + Engine::STAGE_LANE_TOP / Engine::STAGE_LANE_HEIGHT;
		const float bgTop = centerY + -bgHeight / 2;
		auto vPos = Engine::quadvPos(bgLeft, bgLeft + bgWidth, bgTop, bgTop + bgHeight);
		auto uv = Engine::quadvPos(0, 1, 0, 1);
		renderer->pushQuad(vPos, uv, DirectX::XMMatrixIdentity(), DirectX::XMFLOAT4(brightness, brightness, brightness, 1), frameBuffer.getTexture(), -10);
	}

	std::array<DirectX::XMFLOAT4, 4> ScorePreviewBackground::DefaultJacket::getLeftUV()
	{
		return {{	
			{  303.8 / 740, 504.8 / 740, 0, 0 },
			{  317.5 / 740, 297.7 / 740, 0, 0 },
			{    5.5 / 740, 278.3 / 740, 0, 0 },
			{     -8 / 740, 497.4 / 740, 0, 0 }
		}};
	}

	std::array<DirectX::XMFLOAT4, 4> ScorePreviewBackground::DefaultJacket::getRightUV()
	{
		return {{
			{ 749.5 / 740, 377.7 / 740, 0, 0 },
			{ 738.2 / 740, 188.1 / 740, 0, 0 },
			{ 415.0 / 740, 171.4 / 740, 0, 0 },
			{ 432.1 / 740, 363.9 / 740, 0, 0 },
		}};
	}

	std::array<DirectX::XMFLOAT4, 4> ScorePreviewBackground::DefaultJacket::getLeftMirrorUV()
	{
		return {{
			{ 292.761414 / 740, 247.401382 / 740, 0, 0 },
			{ 310.765869 / 740, 491.944763 / 740, 0, 0 },
			{   6.892246 / 740, 498.470642 / 740, 0, 0 },
			{  -6.246704 / 740, 258.264862 / 740, 0, 0 }
		}};
	}

	std::array<DirectX::XMFLOAT4, 4> ScorePreviewBackground::DefaultJacket::getRightMirrorUV()
	{
		return {{
			{ 733.444458 / 740, 183.954681 / 740, 0, 0 },	
			{ 743.541321 / 740, 355.960449 / 740, 0, 0 },
			{ 418.899414 / 740, 332.759491 / 740, 0, 0 },
			{ 410.746246 / 740, 155.907684 / 740, 0, 0 },
		}};
	}

	std::array<DirectX::XMFLOAT4, 4> ScorePreviewBackground::DefaultJacket::getCenterUV()
	{
		return {{
			{ 755.541687 / 740, 744.057861 / 740, 0, 0 },
			{ 739.961182 / 740,  -1.859504 / 740, 0, 0 },
			{   0.043696 / 740,  -1.859504 / 740, 0, 0 },
			{ -17.484388 / 740, 744.057861 / 740, 0, 0 }
		}};
	}

	std::array<DirectX::XMFLOAT4, 4> ScorePreviewBackground::DefaultJacket::getMirrorCenterUV()
	{
		return {{
			{ 747.697083 / 740,   2.164453 / 740, 0, 0 },
			{ 743.909424 / 740, 731.297241 / 740, 0, 0 },
			{  -1.864066 / 740, 731.297241 / 740, 0, 0 },
			{   3.837242 / 740,   2.164453 / 740, 0, 0 }
		}};
	}

	ScorePreviewWindow::ScorePreviewWindow() : previewBuffer{ 1920, 1080 }, mp4PreviewBuffer{ 288, 162 }, background(), scaledAspectRatio(1)
	{
		noteEffectsCamera.setFov(50.f);
		noteEffectsCamera.setRotation(-90.f, 27.1f);
		noteEffectsCamera.setPosition({ 0, 5.32f, -5.86f, 0 });
		noteEffectsCamera.positionCamNormal();
	}

	ScorePreviewWindow::~ScorePreviewWindow()
	{
		cancelMp4Export();
	}

	// screenWidth/screenHeight are in stage units. The 2DMV keeps its aspect ratio and is never stretched.
	static void drawMusicVideo(Renderer* renderer, const MusicVideo& video, float screenWidth, float screenHeight)
	{
		float videoWidth{}, videoHeight{};
		getMusicVideoSize(screenWidth, screenHeight, video.getDisplayAspect(), config.pvMusicVideoSpanFullWidth, videoWidth, videoHeight);

		const float quadWidth = videoWidth / (Engine::STAGE_TARGET_WIDTH * Engine::STAGE_WIDTH_RATIO);
		const float quadHeight = videoHeight / (Engine::STAGE_TARGET_HEIGHT * Engine::STAGE_HEIGHT_RATIO);
		const float left = -quadWidth / 2;
		const float centerY = 0.5f / Engine::STAGE_HEIGHT_RATIO + Engine::STAGE_LANE_TOP / Engine::STAGE_LANE_HEIGHT;
		const float top = centerY - quadHeight / 2;

		// In fit mode the preview framebuffer stays black around the video, which makes the black bars.
		const float brightness = config.pvBackgroundBrightness;
		const auto videoPos = Engine::quadvPos(left, left + quadWidth, top, top + quadHeight);
		renderer->pushQuad(videoPos, Engine::quadvPos(0, 1, 0, 1),
			DirectX::XMMatrixIdentity(), DirectX::XMFLOAT4(brightness, brightness, brightness, 1), static_cast<int>(video.getTexture()), -10);

		// The MV line overlay sits directly in front of the 2DMV, below the stage and the notes.
		if (config.pvMusicVideoLine)
		{
			const Texture* mvLine = getEditorTexture("mv_line.png");
			if (mvLine && mvLine->getID() != 0)
				renderer->pushQuad(videoPos, Engine::quadvPos(0, 1, 0, 1),
					DirectX::XMMatrixIdentity(), DirectX::XMFLOAT4(1.f, 1.f, 1.f, 1.f), static_cast<int>(mvLine->getID()), -9);
		}
	}

	void ScorePreviewWindow::renderPreviewContent(ScoreContext& context, Renderer* renderer, float previewWidth, float previewHeight, bool includeHud,
		float playfieldVisibility, const ExportOverlayDrawState* overlay, Framebuffer* targetBuffer)
	{
		if (previewWidth <= 0.0f || previewHeight <= 0.0f)
			return;

		const float visibility = clamp01(playfieldVisibility);
		static int shaderId = ResourceManager::getShader("basic2d");
		static int pteShaderId = ResourceManager::getShader("particles");
		if (shaderId == -1 || pteShaderId == -1)
			return;

		Shader* shader = ResourceManager::shaders[shaderId];
		Shader* pteShader = ResourceManager::shaders[pteShaderId];
		shader->use();

		// Create a projection to the engine coordinate system
		float width = previewWidth, height = previewHeight;
		float scaledWidth = Engine::STAGE_TARGET_WIDTH * Engine::STAGE_WIDTH_RATIO;
		float scaledHeight = Engine::STAGE_TARGET_HEIGHT * Engine::STAGE_HEIGHT_RATIO;
		float scrTop = Engine::STAGE_TARGET_HEIGHT * Engine::STAGE_TOP_RATIO;
		Utils::fillRect(Engine::STAGE_TARGET_WIDTH, Engine::STAGE_TARGET_HEIGHT, previewWidth / previewHeight, width, height);

		// Visible preview screen in engine coordinates, from the same view transform as viewProjection.
		const float screenLeft = -width * 0.5f / scaledWidth;
		const float screenRight = width * 0.5f / scaledWidth;
		const float screenTop = (scrTop - height * 0.5f) / scaledHeight;
		const float screenBottom = (scrTop + height * 0.5f) / scaledHeight;

		float aspectRatio = width / height;
		scaledAspectRatio = scaledWidth / scaledHeight;

		auto view = DirectX::XMMatrixScaling(scaledWidth, scaledHeight, 1.f) * DirectX::XMMatrixTranslation(0.f, -scrTop, 0.f);
		auto projection = Camera::getOffCenterOrthographicProjection(-width / 2, width / 2, height / 2, -height / 2);
		auto viewProjection = view * projection;

		const auto pView = noteEffectsCamera.getViewMatrix();
		auto pProjection = noteEffectsCamera.getProjectionMatrix(aspectRatio, 0.3, 1000);
		float projectionScale = std::min(aspectRatio / EFFECTS_TARGET_ASPECT, 1.f);
		pProjection = DirectX::XMMatrixScaling(projectionScale, projectionScale, 1.f) * pProjection;

		shader->setMatrix4("projection", viewProjection);
		float currentTime = context.getTimeAtCurrentTick();

		const unsigned int bufferWidth = static_cast<unsigned int>(previewWidth);
		const unsigned int bufferHeight = static_cast<unsigned int>(previewHeight);
		Framebuffer& targetBufferRef = targetBuffer ? *targetBuffer : previewBuffer;
		if (targetBufferRef.getWidth() != bufferWidth || targetBufferRef.getHeight() != bufferHeight)
			targetBufferRef.resize(bufferWidth, bufferHeight);
		targetBufferRef.bind();
		targetBufferRef.clear();

		const MusicVideo& musicVideo = context.workingData.musicVideo;
		renderer->beginBatch();
		if (musicVideo.hasVideo())
		{
			if (musicVideo.isVisible())
				drawMusicVideo(renderer, musicVideo, width, height);
		}
		else if (config.drawBackground)
		{
			background.setBrightness(config.pvBackgroundBrightness);
			background.draw(renderer, width, height);
		}
		renderer->endBatch();

		// FEVER CHANCE dims the background image or MV. It is drawn before the stage, so the lane and notes
		// stay bright. The dim fades in and out with the gauge.
		feverOverlay.drawChanceDim(renderer, viewProjection, screenLeft, screenRight, screenTop, screenBottom, visibility);

		// The lane, notes, effects and HUD fade in after the info card.
		if (visibility > 0.001f)
		{
			const Color savedTint = defaultTint;
			defaultTint = Color{ 1.0f, 1.0f, 1.0f, visibility };

			shader->setMatrix4("projection", viewProjection);
			renderer->beginBatch();
			drawStage(renderer);
			renderer->endBatch();

			// FEVER lane animations stay on the lane, under the notes and their particles.
			feverOverlay.drawLane(renderer, viewProjection, screenLeft, screenRight, screenTop, screenBottom, visibility);

			context.scorePreviewDrawData.effectView.updateEffects(context, noteEffectsCamera, currentTime);

			shader->use();
			shader->setMatrix4("projection", viewProjection);
			renderer->beginBatch();
			drawLines(context, renderer);
			drawHoldCurves(context, renderer);
			if (config.pvStageCover != 0) {
				drawStageCoverMask(renderer);
				renderer->endBatchWithDepthTest(GL_LEQUAL); // using depth test to cull the notes drawn
			}
			else
				renderer->endBatch();

			pteShader->use();
			pteShader->setMatrix4("projection", pProjection);
			pteShader->setMatrix4("view", pView);
			renderer->beginBatch();
			context.scorePreviewDrawData.effectView.drawUnderNoteEffects(renderer, currentTime, visibility);
			renderer->endBatchWithBlending(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

			shader->use();
			shader->setMatrix4("projection", viewProjection);
			renderer->beginBatch();

			drawHoldTicks(context, renderer);
			drawNotes(context, renderer);
			if (config.pvStageCover != 0) {
				drawStageCoverMask(renderer);
				drawStageCover(renderer);
				drawStageCoverDecoration(renderer);
				renderer->endBatchWithDepthTest(GL_LEQUAL); // using depth test to cull the notes drawn
			}
			else
				renderer->endBatch();

			pteShader->use();
			pteShader->setMatrix4("projection", pProjection);
			pteShader->setMatrix4("view", pView);
			renderer->beginBatch();
			context.scorePreviewDrawData.effectView.drawEffects(renderer, currentTime, visibility);
			renderer->endBatchWithBlending(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

			defaultTint = savedTint;
		}

		if (visibility > 0.001f)
			feverOverlay.draw(renderer, viewProjection, screenLeft, screenRight, screenTop, screenBottom, visibility);

		if (includeHud || overlay)
			drawHudToBuffer(context, previewWidth, previewHeight, overlay);
		targetBufferRef.unblind();
	}

	void ScorePreviewWindow::drawHudToBuffer(const ScoreContext& context, float width, float height, const ExportOverlayDrawState* overlay)
	{
		const bool drawHud = config.pvDrawScoreHud || config.pvDrawLifeHud || config.pvDrawCombo || config.pvDrawPerfect || config.pvDrawSkillTag || config.pvDrawAutoLive;
		if (!drawHud && !overlay)
			return;

		ImDrawList drawList{ ImGui::GetDrawListSharedData() };
		drawList._ResetForNewFrame();
		drawList.PushTexture(ImGui::GetIO().Fonts->TexRef);
		drawList.PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(width, height), false);

		const float hudAlpha = overlay ? clamp01(overlay->hudAlpha) : 1.0f;
		if (drawHud && hudAlpha > 0.001f)
		{
			const int vtxStart = drawList.VtxBuffer.Size;
			drawHudOverlay(context, &drawList, ImVec2(0.0f, 0.0f), ImVec2(width, height), overlay);
			if (hudAlpha < 0.999f)
			{
				for (int i = vtxStart; i < drawList.VtxBuffer.Size; ++i)
				{
					ImDrawVert& vtx = drawList.VtxBuffer[i];
					const float alpha = static_cast<float>((vtx.col & IM_COL32_A_MASK) >> IM_COL32_A_SHIFT) * hudAlpha;
					const ImU32 value = static_cast<ImU32>(std::lround(std::max(0.0f, std::min(255.0f, alpha))));
					vtx.col = (vtx.col & ~IM_COL32_A_MASK) | (value << IM_COL32_A_SHIFT);
				}
			}
		}

		if (overlay)
		{
			if (overlay->intro)
				ExportOverlay::drawIntro(&drawList, *overlay->intro, overlay->outputTimeSeconds, width, height);
			if (overlay->showAllPerfect)
				ExportOverlay::drawAllPerfect(&drawList, overlay->outputTimeSeconds, overlay->apStartSeconds, width, height);
			if (overlay->showWatermark)
				ExportOverlay::drawWatermark(&drawList, width, height);
		}

		drawList.PopClipRect();
		drawList.PopTexture();

		// Include the font atlas textures so glyphs rasterized for the overlay are uploaded before rendering.
		ImVector<ImTextureData*> textures;
		for (ImTextureData* texture : ImGui::GetPlatformIO().Textures)
			textures.push_back(texture);
		if (ImFontAtlas* atlas = ImGui::GetIO().Fonts)
		{
			for (ImTextureData* texture : atlas->TexList)
			{
				if (textures.find(texture) == NULL)
					textures.push_back(texture);
			}
		}

		ImDrawData drawData;
		drawData.Valid = true;
		drawData.DisplayPos = ImVec2(0.0f, 0.0f);
		drawData.DisplaySize = ImVec2(width, height);
		drawData.FramebufferScale = ImVec2(1.0f, 1.0f);
		drawData.Textures = &textures;
		drawData.AddDrawList(&drawList);
		if (drawData.CmdListsCount > 0)
			ImGui_ImplOpenGL3_RenderDrawData(&drawData);
	}

	bool ScorePreviewWindow::getFeverTimeRange(const ScoreContext& context, double& startSeconds, double& endSeconds) const
	{
		startSeconds = 0.0;
		endSeconds = 0.0;
		if (context.score.tempoChanges.empty())
			return false;

		const Fever& fever = context.score.fever;
		if (fever.startTick < 0 || fever.endTick <= fever.startTick)
			return false;

		startSeconds = static_cast<double>(accumulateDuration(fever.startTick, TICKS_PER_BEAT, context.score.tempoChanges));
		endSeconds = static_cast<double>(accumulateDuration(fever.endTick, TICKS_PER_BEAT, context.score.tempoChanges));
		return endSeconds > startSeconds;
	}

	// The FEVER CHANCE gauge fills with the notes hit in the fever tag, like the combo: taps, flicks, long
	// note starts and ends, and the ticks while a long note is held. The progress is the weighted fraction of
	// those events reached at the given chart time, so long notes fill the gauge over their whole length.
	float ScorePreviewWindow::getFeverGaugeProgress(const ScoreContext& context, double chartTimeSeconds) const
	{
		if (context.score.tempoChanges.empty())
			return 0.0f;

		const Fever& fever = context.score.fever;
		if (fever.startTick < 0 || fever.endTick <= fever.startTick)
			return 0.0f;

		float total = 0.0f;
		float filled = 0.0f;
		for (const ComboEvent& event : context.scorePreviewDrawData.comboEvents)
		{
			if (event.tick < fever.startTick || event.tick >= fever.endTick)
				continue;

			const float weight = std::max(0.0f, event.weight);
			total += weight;
			const double eventTime = static_cast<double>(accumulateDuration(event.tick, TICKS_PER_BEAT, context.score.tempoChanges));
			if (eventTime <= chartTimeSeconds)
				filled += weight;
		}

		return total > 0.0f ? filled / total : 0.0f;
	}

	void ScorePreviewWindow::update(ScoreContext& context, Renderer* renderer)
	{
		const bool isWindowActive = !ImGui::IsWindowDocked() || ImGui::GetCurrentWindow()->TabId == ImGui::GetWindowDockNode()->SelectedTabId;
		if (mp4ExportState == Mp4ExportState::Exporting)
		{
			ImVec2 size{}, position{};
			ImDrawList* drawList = nullptr;
			if (isWindowActive)
			{
				size = ImGui::GetContentRegionAvail() - ImVec2{ this->getScrollbarWidth(), 0 };
				position = ImGui::GetCursorScreenPos();
				drawList = ImGui::GetWindowDrawList();
				drawList->AddRectFilled(position, position + size, 0xff202020);
			}

			updateMp4Export(context, renderer);

			if (isWindowActive && previewBuffer.getTexture() != 0 && size.x > 1.0f && size.y > 1.0f)
				drawList->AddImage((ImTextureID)(size_t)previewBuffer.getTexture(), position, position + size, { 0, 1 }, { 1, 0 });
			return;
		}

		if (!isWindowActive)
			// Don't draw anything if the window is not active.
			// SFX and music updates are handled in the timeline
			return;
		if (context.scorePreviewDrawData.noteSpeed != config.pvNoteSpeed)
			context.scorePreviewDrawData.calculateDrawData(context.score);
		ImVec2 size = ImGui::GetContentRegionAvail() - ImVec2{ this->getScrollbarWidth(), 0 }; // Reserve space for the scrollbar
		ImVec2 position = ImGui::GetCursorScreenPos();
		ImRect boundaries = ImRect(position, position + size);

		ImDrawList* drawList = ImGui::GetWindowDrawList();
		drawList->AddRectFilled(boundaries.Min, boundaries.Max, 0xff202020);

		const MusicVideo& musicVideo = context.workingData.musicVideo;
		if (config.drawBackground && !musicVideo.hasVideo() && background.shouldUpdate(context.workingData.jacket))
			background.update(renderer, context.workingData.jacket);

		if (!context.scorePreviewDrawData.effectView.isInitialized())
			context.scorePreviewDrawData.effectView.init();

		if (playbackState.isPlaying)
		{
			context.scorePreviewDrawData.effectView.update(context);
		}
		else if (playbackState.wasLastFramePlaying)
		{
			context.scorePreviewDrawData.effectView.reset();
		}

		{
			double feverStart = 0.0, feverEnd = 0.0;
			getFeverTimeRange(context, feverStart, feverEnd);
			const double chartTime = context.getTimeAtCurrentTick();
			feverOverlay.update(config.pvLiveMode, config.pvFeverType, chartTime, feverStart, feverEnd, getFeverGaugeProgress(context, chartTime), false);
		}
		renderPreviewContent(context, renderer, size.x, size.y, false);
		drawList->AddImage((ImTextureID)(size_t)previewBuffer.getTexture(), position, position + size, { 0, 1 }, { 1, 0 });
		drawHudOverlay(context, drawList, position, size);
	}

	bool ScorePreviewWindow::isMp4ExportAvailable()
	{
		return PreviewExporter::isAvailable();
	}

	void ScorePreviewWindow::openMp4ExportDialog(ScoreContext& context, ScoreEditorTimeline& timeline)
	{
		if (isMp4Exporting())
			return;

		if (!isMp4ExportAvailable())
		{
			IO::messageBox(APP_NAME, getString("mp4_export_unavailable"), IO::MessageBoxButtons::Ok,
				IO::MessageBoxIcon::Warning, Application::windowState.windowHandle);
			return;
		}

		if (context.score.tempoChanges.empty() || (context.score.notes.empty() && !context.audio.isMusicInitialized()))
		{
			IO::messageBox(APP_NAME, getString("mp4_export_empty"), IO::MessageBoxButtons::Ok,
				IO::MessageBoxIcon::Warning, Application::windowState.windowHandle);
			return;
		}

		if (timeline.isPlaying())
			timeline.setPlaying(context, false);

		mp4ExportError.clear();
		const int fps = MP4_EXPORT_FPS_VALUES[getMp4ExportFpsIndex(config.mp4Fps)];
		const Mp4ExportTimeline exportTimeline = computeMp4ExportTimeline(context, config.mp4IncludeIntro, config.mp4IncludeAllPerfect, fps);
		mp4ExportFullDuration = std::isfinite(exportTimeline.duration) && exportTimeline.duration > 0.0 ? exportTimeline.duration : 0.0;
		mp4ExportTrimStart = 0.0;
		mp4ExportTrimEnd = mp4ExportFullDuration;
		mp4ExportTrimDrag = 0;
		mp4ExportTrimDragOffset = 0.0;
		mp4ExportPreviewTime = 0.0;
		mp4ExportIntro = ExportOverlay::buildIntroCard(context);
		mp4ExportState = Mp4ExportState::Configuring;
		mp4ExportOpenDialog = true;
	}

	bool ScorePreviewWindow::chooseMp4ExportFilename(ScoreContext& context, std::string& filename)
	{
		std::string baseName = !context.workingData.filename.empty()
			? IO::File::getFilenameWithoutExtension(context.workingData.filename)
			: context.workingData.title;
		for (char& character : baseName)
		{
			const unsigned char value = static_cast<unsigned char>(character);
			if (value < 0x20 || std::string("<>:\"/\\|?*").find(character) != std::string::npos)
				character = '_';
		}
		while (!baseName.empty() && (baseName.back() == ' ' || baseName.back() == '.'))
			baseName.pop_back();
		if (baseName.empty())
			baseName = "preview";

		IO::FileDialog fileDialog{};
		fileDialog.title = getString("export_mp4");
		fileDialog.filters = { IO::mp4Filter };
		fileDialog.defaultExtension = "mp4";
		fileDialog.parentWindowHandle = Application::windowState.windowHandle;
		fileDialog.inputFilename = baseName;
		if (fileDialog.saveFile() != IO::FileDialogResult::OK)
			return false;

		filename = fileDialog.outputFilename;
		std::string extension = IO::File::getFileExtension(filename);
		std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		if (extension != ".mp4")
			filename += ".mp4";
		return true;
	}

	static void addMp4ExportSoundEffects(ScoreContext& context, PreviewExportAudio& audio, double leadInSeconds, double apStartSeconds, bool includeAllPerfect)
	{
		struct SoundEventRequest
		{
			std::string_view name;
			double startSeconds{};
			double endSeconds{ -1.0 };
		};

		const Score& score = context.score;
		std::vector<SoundEventRequest> requests;
		// The editor plays one sound effect for each tick and sound name. Notes that hit together share it.
		std::set<std::pair<int, std::string>> addedNoteSEs;

		auto addSingleNoteSE = [&](const Note& note, double noteTime)
		{
			bool playSE = true;
			if (note.getType() == NoteType::Hold)
			{
				const auto holdIt = score.holdNotes.find(note.ID);
				playSE = holdIt != score.holdNotes.end() && holdIt->second.startType == HoldNoteType::Normal;
			}
			else if (note.getType() == NoteType::HoldEnd)
			{
				const auto holdIt = score.holdNotes.find(note.parentID);
				playSE = holdIt != score.holdNotes.end() && holdIt->second.endType == HoldNoteType::Normal;
			}

			if (!playSE)
				return;

			const std::string_view se = getNoteSE(note, score);
			if (!se.empty() && addedNoteSEs.emplace(note.tick, std::string{ se }).second)
				requests.push_back({ se, noteTime, -1.0 });
		};

		for (const auto& [id, note] : score.notes)
		{
			const double noteTime = accumulateDuration(note.tick, TICKS_PER_BEAT, score.tempoChanges);
			addSingleNoteSE(note, noteTime);

			if (note.getType() != NoteType::Hold)
				continue;

			const auto holdIt = score.holdNotes.find(note.ID);
			if (holdIt == score.holdNotes.end() || holdIt->second.isGuide())
				continue;

			const auto endIt = score.notes.find(holdIt->second.end);
			if (endIt == score.notes.end())
				continue;

			const double endTime = accumulateDuration(endIt->second.tick, TICKS_PER_BEAT, score.tempoChanges);
			if (endTime <= noteTime)
				continue;

			const std::string_view connectSE = note.critical ? std::string_view{ SE_CRITICAL_CONNECT } : std::string_view{ SE_CONNECT };
			requests.push_back({ connectSE, noteTime, endTime });
		}

		// The ALL PERFECT sound plays at full volume when the result animation starts.
		if (includeAllPerfect)
		{
			Audio::SoundBuffer buffer{};
			const std::string soundFilename = Application::getAppDir() + "res/sound/se_live_all_perfect.mp3";
			if (Audio::decodeAudioFile(soundFilename, buffer).isOk() && buffer.isValid())
			{
				PreviewExportSound sound{};
				sound.sampleRate = buffer.sampleRate;
				sound.channelCount = buffer.channelCount;
				sound.frameCount = buffer.frameCount;
				sound.samples.assign(buffer.samples.get(), buffer.samples.get() + buffer.frameCount * buffer.channelCount);
				sound.volume = 1.0f;
				sound.ignoreSeGain = true;
				const int soundIndex = static_cast<int>(audio.sounds.size());
				audio.sounds.push_back(std::move(sound));
				buffer.dispose();
				audio.soundEvents.push_back({ apStartSeconds, -1.0, soundIndex });
			}
		}

		std::vector<double> skillTimes;
		if (config.pvDrawSkillTag)
		{
			for (const SkillTrigger& skill : score.skills)
			{
				const double skillTime = accumulateDuration(skill.tick, TICKS_PER_BEAT, score.tempoChanges);
				const bool duplicate = std::any_of(skillTimes.begin(), skillTimes.end(),
					[&](double time) { return std::abs(time - skillTime) < 0.000001; });
				if (!duplicate)
					skillTimes.push_back(skillTime);
			}
			std::sort(skillTimes.begin(), skillTimes.end());
		}

		if (requests.empty() && skillTimes.empty())
			return;

		const size_t profileIndex = context.audio.getSoundEffectsProfileIndex();
		const std::string soundDir = context.audio.getSoundEffectsProfilePath(profileIndex);
		std::map<std::string, int> soundIndexByName;
		for (const SoundEventRequest& request : requests)
		{
			const std::string name{ request.name };
			auto found = soundIndexByName.find(name);
			if (found == soundIndexByName.end())
			{
				int soundIndex = -1;
				Audio::SoundBuffer buffer{};
				const std::string soundFilename = Audio::findSoundEffectFile(soundDir, name);
				if (!soundFilename.empty() && Audio::decodeAudioFile(soundFilename, buffer).isOk() && buffer.isValid())
				{
					PreviewExportSound sound{};
					sound.sampleRate = buffer.sampleRate;
					sound.channelCount = buffer.channelCount;
					sound.frameCount = buffer.frameCount;
					sound.samples.assign(buffer.samples.get(), buffer.samples.get() + buffer.frameCount * buffer.channelCount);
					sound.volume = Audio::AudioManager::getSoundEffectVolume(name);
					if (Audio::AudioManager::isSoundEffectLooping(name))
					{
						const ma_uint64 margin = Audio::AudioManager::holdSoundEffectLoopMargin;
						if (buffer.frameCount > margin * 2)
						{
							sound.loopBegin = margin;
							sound.loopEnd = buffer.frameCount - margin;
						}
					}
					soundIndex = static_cast<int>(audio.sounds.size());
					audio.sounds.push_back(std::move(sound));
					buffer.dispose();
				}

				found = soundIndexByName.emplace(name, soundIndex).first;
			}

			if (found->second >= 0)
			{
				const double eventStart = request.startSeconds + leadInSeconds;
				if (request.endSeconds >= 0.0)
				{
					const double eventEnd = request.endSeconds + leadInSeconds;
					// A negative end time means a one-shot sound, so skip timed sounds that ended before the export.
					if (eventEnd <= 0.0)
						continue;
					audio.soundEvents.push_back({ eventStart, eventEnd, found->second });
				}
				else
					audio.soundEvents.push_back({ eventStart, -1.0, found->second });
			}
		}

		if (!skillTimes.empty())
		{
			Audio::SoundBuffer buffer{};
			const std::string skillSoundFilename = std::string(Application::getAppDir()) + "res/sound/" + Audio::skillSoundFileName;
			if (Audio::decodeAudioFile(skillSoundFilename, buffer).isOk() && buffer.isValid())
			{
				PreviewExportSound sound{};
				sound.sampleRate = buffer.sampleRate;
				sound.channelCount = buffer.channelCount;
				sound.frameCount = buffer.frameCount;
				sound.samples.assign(buffer.samples.get(), buffer.samples.get() + buffer.frameCount * buffer.channelCount);
				sound.volume = Audio::skillSoundEffectVolume;
				const int soundIndex = static_cast<int>(audio.sounds.size());
				audio.sounds.push_back(std::move(sound));
				buffer.dispose();
				for (double skillTime : skillTimes)
					audio.soundEvents.push_back({ skillTime + leadInSeconds, -1.0, soundIndex });
			}
		}

		for (const SEVolumeChange& change : score.seVolumeChanges)
		{
			const double time = accumulateDuration(change.tick, TICKS_PER_BEAT, score.tempoChanges) + leadInSeconds;
			audio.seVolumeChanges.push_back({ time, change.volume });
		}
		std::sort(audio.seVolumeChanges.begin(), audio.seVolumeChanges.end(),
			[](const PreviewExportSEVolumeChange& left, const PreviewExportSEVolumeChange& right) { return left.timeSeconds < right.timeSeconds; });
	}

	bool ScorePreviewWindow::startMp4Export(ScoreContext& context, const std::string& filename)
	{
		if (context.audio.isMusicInitialized())
			context.audio.stopMusic();

		if (context.scorePreviewDrawData.noteSpeed != config.pvNoteSpeed)
			context.scorePreviewDrawData.calculateDrawData(context.score);
		if (!context.scorePreviewDrawData.effectView.isInitialized())
			context.scorePreviewDrawData.effectView.init();

		const auto [width, height] = getMp4ExportResolution(config.mp4AspectRatio, config.mp4Resolution,
			config.mp4CustomRatioWidth, config.mp4CustomRatioHeight);
		const int fps = MP4_EXPORT_FPS_VALUES[getMp4ExportFpsIndex(config.mp4Fps)];
		const bool includeIntro = config.mp4IncludeIntro;
		const bool includeAllPerfect = config.mp4IncludeAllPerfect;
		const bool includeWatermark = config.mp4IncludeWatermark;

		const double musicOffsetSec = static_cast<double>(context.workingData.musicOffset) / 1000.0;
		const Mp4ExportTimeline timeline = computeMp4ExportTimeline(context, includeIntro, includeAllPerfect, fps);
		const double fullDuration = std::isfinite(timeline.duration) && timeline.duration > 0.0 ? timeline.duration : 0.0;
		const double trimStart = std::clamp(mp4ExportTrimStart, 0.0, fullDuration);
		const double trimEnd = std::clamp(mp4ExportTrimEnd, trimStart, fullDuration);
		const double leadIn = timeline.leadIn;
		const double apStart = timeline.apStart;
		const double duration = trimEnd - trimStart;
		if (!std::isfinite(duration) || duration <= 0.0)
		{
			IO::messageBox(APP_NAME, getString("mp4_export_empty"), IO::MessageBoxButtons::Ok,
				IO::MessageBoxIcon::Warning, Application::windowState.windowHandle);
			return false;
		}

		PreviewExportAudio audio{};
		if (context.audio.musicBuffer.isValid())
		{
			audio.sampleRate = context.audio.musicBuffer.sampleRate;
			audio.channelCount = context.audio.musicBuffer.channelCount;
			audio.frameCount = context.audio.musicBuffer.frameCount;
			audio.samples = context.audio.musicBuffer.samples.get();
			audio.offsetSeconds = static_cast<float>(leadIn + musicOffsetSec - trimStart);
		}
		addMp4ExportSoundEffects(context, audio, leadIn - trimStart, apStart - trimStart, includeAllPerfect);

		PreviewExportOptions options;
		options.width = width;
		options.height = height;
		options.fps = fps;
		options.encoder = MP4_EXPORT_ENCODERS[std::clamp(config.mp4Encoder, 0, 5)];
		options.encoderPreset = MP4_EXPORT_ENCODER_SPEEDS[std::clamp(config.mp4EncoderSpeed, 0, 6)];
		options.quality = std::clamp(config.mp4Quality, 0, 51);
		options.audioBitRate = MP4_EXPORT_AUDIO_BITRATES[getMp4ExportAudioBitRateIndex(config.mp4AudioBitRate)] * 1000;

		auto newExporter = std::make_unique<PreviewExporter>();
		if (!newExporter->start(filename, options, duration, audio))
		{
			IO::messageBox(APP_NAME, getString("mp4_export_start_failed"), IO::MessageBoxButtons::Ok,
				IO::MessageBoxIcon::Error, Application::windowState.windowHandle);
			return false;
		}

		exporter = std::move(newExporter);
		mp4ExportFilename = filename;
		mp4ExportError.clear();
		mp4ExportNextFrame = 0;
		mp4ExportTotalFrames = exporter->getTotalFrames();
		mp4ExportWarmedUp = false;
		mp4ExportSavedTick = context.currentTick;
		mp4ExportLeadIn = leadIn;
		mp4ExportApStart = apStart;
		mp4ExportFullDuration = fullDuration;
		mp4ExportTrimStart = trimStart;
		mp4ExportTrimEnd = trimEnd;
		mp4ExportWidth = width;
		mp4ExportHeight = height;
		mp4ExportFps = fps;
		mp4ExportIncludeIntro = includeIntro;
		mp4ExportIncludeAllPerfect = includeAllPerfect;
		mp4ExportIncludeWatermark = includeWatermark;
		mp4ExportIntro = ExportOverlay::buildIntroCard(context);
		mp4ExportState = Mp4ExportState::Exporting;
		mp4ExportOpenDialog = false;
		playbackState.isPlaying = false;
		playbackState.wasLastFramePlaying = false;
		context.scorePreviewDrawData.effectView.reset();
		return true;
	}

	void ScorePreviewWindow::updateMp4Export(ScoreContext& context, Renderer* renderer)
	{
		if (!exporter)
		{
			mp4ExportState = Mp4ExportState::None;
			return;
		}

		if (exporter->hasFailed())
		{
			finishMp4Export(context);
			return;
		}

		MusicVideo& musicVideo = context.workingData.musicVideo;
		if (config.drawBackground && !musicVideo.hasVideo() && background.shouldUpdate(context.workingData.jacket))
			background.update(renderer, context.workingData.jacket);

		// The first overlay draw can rasterize new glyphs into the ImGui font atlas. ImGui 1.92 then
		// swaps the atlas texture, and a frame drawn in the same update with the new texture is black.
		// Draw one throw-away frame first so the font atlas is ready before the first exported frame.
		if (!mp4ExportWarmedUp)
		{
			mp4ExportWarmedUp = true;
			const double warmupTime = mp4ExportTrimStart;
			const double warmupChartTime = warmupTime - mp4ExportLeadIn;
			const float warmupVisibility = mp4ExportIncludeIntro ? ExportOverlay::getPlayfieldVisibility(warmupTime) : 1.0f;
			ExportOverlayDrawState warmupState{};
			warmupState.outputTimeSeconds = warmupTime;
			warmupState.apStartSeconds = mp4ExportApStart;
			warmupState.hudAlpha = warmupVisibility;
			warmupState.intro = mp4ExportIncludeIntro ? &mp4ExportIntro : nullptr;
			warmupState.showAllPerfect = mp4ExportIncludeAllPerfect;
			warmupState.showWatermark = mp4ExportIncludeWatermark;
			{
				double feverStart = 0.0, feverEnd = 0.0;
				getFeverTimeRange(context, feverStart, feverEnd);
				feverOverlay.update(config.pvLiveMode, config.pvFeverType, warmupChartTime, feverStart, feverEnd,
					getFeverGaugeProgress(context, warmupChartTime), false);
			}
			const int savedTick = context.currentTick;
			context.currentTick = accumulateTicks(static_cast<float>(warmupChartTime), TICKS_PER_BEAT, context.score.tempoChanges);
			renderPreviewContent(context, renderer, static_cast<float>(mp4ExportWidth), static_cast<float>(mp4ExportHeight), true, warmupVisibility, &warmupState);
			context.currentTick = savedTick;
			return;
		}

		int renderedThisUpdate = 0;
		while (mp4ExportNextFrame < mp4ExportTotalFrames && renderedThisUpdate < MP4_EXPORT_FRAMES_PER_UPDATE && exporter->canAcceptFrame())
		{
			const int frameIndex = mp4ExportNextFrame;
			const double frameTime = mp4ExportTrimStart + static_cast<double>(frameIndex) / mp4ExportFps;
			const double chartTime = frameTime - mp4ExportLeadIn;
			const int frameTick = accumulateTicks(static_cast<float>(chartTime), TICKS_PER_BEAT, context.score.tempoChanges);
			const int savedTick = context.currentTick;
			context.currentTick = frameTick;
			if (musicVideo.hasVideo())
				musicVideo.updateSync(chartTime - (context.workingData.musicOffset + context.workingData.musicVideoOffset) / 1000.0);
			{
				double feverStart = 0.0, feverEnd = 0.0;
				getFeverTimeRange(context, feverStart, feverEnd);
				feverOverlay.update(config.pvLiveMode, config.pvFeverType, chartTime, feverStart, feverEnd, getFeverGaugeProgress(context, chartTime), true);
			}
			context.scorePreviewDrawData.effectView.update(context);
			const float visibility = mp4ExportIncludeIntro ? ExportOverlay::getPlayfieldVisibility(frameTime) : 1.0f;
			ExportOverlayDrawState overlayState{};
			overlayState.outputTimeSeconds = frameTime;
			overlayState.apStartSeconds = mp4ExportApStart;
			overlayState.hudAlpha = visibility;
			overlayState.intro = mp4ExportIncludeIntro ? &mp4ExportIntro : nullptr;
			overlayState.showAllPerfect = mp4ExportIncludeAllPerfect;
			overlayState.showWatermark = mp4ExportIncludeWatermark;
			renderPreviewContent(context, renderer, static_cast<float>(mp4ExportWidth), static_cast<float>(mp4ExportHeight), true, visibility, &overlayState);
			context.currentTick = savedTick;

			if (exporter->hasFailed())
			{
				finishMp4Export(context);
				return;
			}

			std::vector<uint8_t> pixels(static_cast<size_t>(mp4ExportWidth) * mp4ExportHeight * 4);
			previewBuffer.bind();
			glPixelStorei(GL_PACK_ALIGNMENT, 1);
			glReadPixels(0, 0, mp4ExportWidth, mp4ExportHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
			previewBuffer.unblind();

			if (!exporter->submitFrame(std::move(pixels)))
				break;
			++mp4ExportNextFrame;
			++renderedThisUpdate;
		}

		if (exporter && (exporter->hasFailed() || mp4ExportNextFrame >= mp4ExportTotalFrames))
			finishMp4Export(context);
	}

	void ScorePreviewWindow::finishMp4Export(ScoreContext& context)
	{
		std::string error;
		const bool succeeded = exporter && exporter->finish(error);
		if (!error.empty())
			mp4ExportError = error;
		else if (!succeeded)
			mp4ExportError = getString("mp4_export_failed");

		mp4ExportState = succeeded ? Mp4ExportState::Succeeded : Mp4ExportState::Failed;
		exporter.reset();
		context.scorePreviewDrawData.effectView.reset();
		context.currentTick = mp4ExportSavedTick;
	}

	void ScorePreviewWindow::closeMp4Export(ScoreContext& context)
	{
		if (exporter)
		{
			exporter->cancel();
			exporter.reset();
		}
		if (mp4ExportState == Mp4ExportState::Exporting)
			mp4ExportState = Mp4ExportState::Cancelled;
		context.scorePreviewDrawData.effectView.reset();
		context.currentTick = mp4ExportSavedTick;
	}

	void ScorePreviewWindow::cancelMp4Export()
	{
		if (exporter)
		{
			exporter->cancel();
			exporter.reset();
		}
		if (mp4ExportState == Mp4ExportState::Exporting)
			mp4ExportState = Mp4ExportState::Cancelled;
		mp4ExportOpenDialog = false;
	}

	void ScorePreviewWindow::updateMp4ExportDialog(ScoreContext& context, Renderer* renderer)
	{
		const char* modalTitle = MODAL_TITLE("export_mp4");
		if (mp4ExportOpenDialog)
		{
			ImGui::OpenPopup(modalTitle);
			mp4ExportOpenDialog = false;
		}

		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const float modalWidth = std::min(600.0f, std::max(240.0f, viewport->WorkSize.x - 16.0f));
		ImGui::SetNextWindowPos(viewport->GetWorkCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(modalWidth, 0.0f), ImGuiCond_Always);
		ImGui::SetNextWindowViewport(viewport->ID);
		if (!ImGui::BeginPopupModal(modalTitle, nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
			return;

		switch (mp4ExportState)
		{
		case Mp4ExportState::Configuring:
		{
			config.mp4AspectRatio = std::clamp(config.mp4AspectRatio, 0, MP4_EXPORT_ASPECT_CUSTOM);
			config.mp4Resolution = std::clamp(config.mp4Resolution, 0, 3);
			config.mp4CustomRatioWidth = sanitizeMp4CustomRatioValue(config.mp4CustomRatioWidth);
			config.mp4CustomRatioHeight = sanitizeMp4CustomRatioValue(config.mp4CustomRatioHeight);
			config.mp4Encoder = std::clamp(config.mp4Encoder, 0, 5);
			config.mp4EncoderSpeed = std::clamp(config.mp4EncoderSpeed, 0, 6);
			config.mp4Quality = std::clamp(config.mp4Quality, 0, 51);
			config.mp4Fps = MP4_EXPORT_FPS_VALUES[getMp4ExportFpsIndex(config.mp4Fps)];
			int audioBitRateIndex = getMp4ExportAudioBitRateIndex(config.mp4AudioBitRate);

			const Mp4ExportTimeline timeline = computeMp4ExportTimeline(context, config.mp4IncludeIntro, config.mp4IncludeAllPerfect, config.mp4Fps);
			const double fullDuration = std::isfinite(timeline.duration) && timeline.duration > 0.0 ? timeline.duration : 0.0;
			const double minTrimSpan = fullDuration > 0.0 ? std::min(fullDuration, std::max(0.05, 1.0 / std::max(1, config.mp4Fps))) : 0.0;
			if (std::abs(mp4ExportFullDuration - fullDuration) > 1e-6)
			{
				// Keep the end at the full duration when the video length changes and the end was not trimmed.
				if (mp4ExportTrimEnd >= mp4ExportFullDuration - 1e-4)
					mp4ExportTrimEnd = fullDuration;
				mp4ExportFullDuration = fullDuration;
			}
			if (fullDuration > 0.0)
			{
				mp4ExportTrimStart = std::clamp(mp4ExportTrimStart, 0.0, std::max(0.0, fullDuration - minTrimSpan));
				mp4ExportTrimEnd = std::clamp(mp4ExportTrimEnd, mp4ExportTrimStart + minTrimSpan, fullDuration);
			}
			else
			{
				mp4ExportTrimStart = 0.0;
				mp4ExportTrimEnd = 0.0;
			}

			const float labelWidth = 170.0f;
			auto beginRow = [&](const char* label)
			{
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted(getString(label));
				ImGui::SameLine(labelWidth);
				ImGui::SetNextItemWidth(-FLT_MIN);
				ImGui::PushID(label);
			};
			auto endRow = [&]() { ImGui::PopID(); };

			const char* aspectItems[] = { "16:9", "4:3", "21:9", getString("mp4_aspect_custom") };
			beginRow("mp4_aspect_ratio");
			ImGui::Combo("##value", &config.mp4AspectRatio, aspectItems, IM_ARRAYSIZE(aspectItems));
			endRow();

			if (config.mp4AspectRatio == MP4_EXPORT_ASPECT_CUSTOM)
			{
				beginRow("mp4_custom_ratio");
				const float ratioFieldWidth = 110.0f;
				ImGui::SetNextItemWidth(ratioFieldWidth);
				ImGui::InputFloat("##ratio_width", &config.mp4CustomRatioWidth, 0.0f, 0.0f, "%.3f");
				if (ImGui::IsItemDeactivatedAfterEdit())
					config.mp4CustomRatioWidth = sanitizeMp4CustomRatioValue(config.mp4CustomRatioWidth);
				ImGui::SameLine();
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted(":");
				ImGui::SameLine();
				ImGui::SetNextItemWidth(ratioFieldWidth);
				ImGui::InputFloat("##ratio_height", &config.mp4CustomRatioHeight, 0.0f, 0.0f, "%.3f");
				if (ImGui::IsItemDeactivatedAfterEdit())
					config.mp4CustomRatioHeight = sanitizeMp4CustomRatioValue(config.mp4CustomRatioHeight);
				endRow();
			}

			static const char* resolutionItems[] = { "720p", "1080p", "1440p", "2160p (4K)" };
			beginRow("mp4_resolution");
			ImGui::Combo("##value", &config.mp4Resolution, resolutionItems, IM_ARRAYSIZE(resolutionItems));
			endRow();

			static const char* fpsItems[] = { "30 fps", "60 fps", "120 fps" };
			int fpsIndex = getMp4ExportFpsIndex(config.mp4Fps);
			beginRow("mp4_frame_rate");
			if (ImGui::Combo("##value", &fpsIndex, fpsItems, IM_ARRAYSIZE(fpsItems)))
				config.mp4Fps = MP4_EXPORT_FPS_VALUES[fpsIndex];
			endRow();

			const char* encoderItems[] = {
				getString("mp4_encoder_auto"), getString("mp4_encoder_cpu"), getString("mp4_encoder_nvenc"),
				getString("mp4_encoder_amf"), getString("mp4_encoder_qsv"), getString("mp4_encoder_openh264")
			};
			beginRow("mp4_encoder");
			ImGui::Combo("##value", &config.mp4Encoder, encoderItems, IM_ARRAYSIZE(encoderItems));
			endRow();

			static const char* speedItems[] = { "veryslow", "slower", "slow", "medium", "fast", "faster", "veryfast" };
			beginRow("mp4_encoder_speed");
			ImGui::Combo("##value", &config.mp4EncoderSpeed, speedItems, IM_ARRAYSIZE(speedItems));
			endRow();

			beginRow("mp4_quality");
			ImGui::SliderInt("##value", &config.mp4Quality, 0, 51);
			const bool qualityHovered = ImGui::IsItemHovered();
			endRow();
			if (qualityHovered)
				ImGui::SetTooltip("%s", getString("mp4_quality_hint"));

			static const char* audioBitRateItems[] = { "128 kbps", "192 kbps", "256 kbps", "320 kbps" };
			beginRow("mp4_audio_bitrate");
			if (ImGui::Combo("##value", &audioBitRateIndex, audioBitRateItems, IM_ARRAYSIZE(audioBitRateItems)))
				config.mp4AudioBitRate = MP4_EXPORT_AUDIO_BITRATES[audioBitRateIndex];
			endRow();

			const bool introInRange = mp4ExportTrimStart < static_cast<double>(ExportOverlay::HUD_INTRO_DURATION_SEC);
			const bool allPerfectInRange = mp4ExportTrimEnd > timeline.apStart ||
				(mp4ExportTrimEnd >= fullDuration - 1e-4 && fullDuration <= timeline.apStart);

			ImGui::Spacing();
			ImGui::BeginDisabled(!introInRange);
			ImGui::Checkbox(getString("mp4_include_intro"), &config.mp4IncludeIntro);
			if (!introInRange && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
				ImGui::SetTooltip("%s", getString("mp4_option_out_of_range"));
			ImGui::EndDisabled();
			ImGui::BeginDisabled(!allPerfectInRange);
			ImGui::Checkbox(getString("mp4_include_all_perfect"), &config.mp4IncludeAllPerfect);
			if (!allPerfectInRange && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
				ImGui::SetTooltip("%s", getString("mp4_option_out_of_range"));
			ImGui::EndDisabled();
			ImGui::Checkbox(getString("mp4_include_watermark"), &config.mp4IncludeWatermark);

			const auto [width, height] = getMp4ExportResolution(config.mp4AspectRatio, config.mp4Resolution,
				config.mp4CustomRatioWidth, config.mp4CustomRatioHeight);
			const double frameStep = 1.0 / std::max(1, config.mp4Fps);

			ImGui::Separator();
			drawMp4ExportTrimControl(context, timeline, minTrimSpan, mp4ExportTrimStart, mp4ExportTrimEnd,
				mp4ExportPreviewTime, frameStep, mp4ExportTrimDrag, mp4ExportTrimDragOffset);
			mp4ExportPreviewTime = std::clamp(mp4ExportPreviewTime, 0.0, std::max(0.0, fullDuration - frameStep));

			// Show the frame at the current trim position.
			const double outputAspect = static_cast<double>(width) / std::max(1, height);
			const float maxPreviewWidth = std::min(288.0f, std::max(64.0f, ImGui::GetContentRegionAvail().x));
			constexpr float maxPreviewHeight = 162.0f;
			int previewWidth = static_cast<int>(maxPreviewWidth);
			int previewHeight = std::max(2, static_cast<int>(std::lround(previewWidth / outputAspect)));
			if (previewHeight > maxPreviewHeight)
			{
				previewHeight = static_cast<int>(maxPreviewHeight);
				previewWidth = std::max(2, static_cast<int>(std::lround(previewHeight * outputAspect)));
			}
			if (renderer && fullDuration > 0.0 && previewWidth >= 2 && previewHeight >= 2)
			{
				const double previewTime = std::clamp(mp4ExportPreviewTime, 0.0, fullDuration);
				const double previewChartTime = previewTime - timeline.leadIn;
				const int savedTick = context.currentTick;
				context.currentTick = accumulateTicks(static_cast<float>(previewChartTime), TICKS_PER_BEAT, context.score.tempoChanges);
				if (context.workingData.musicVideo.hasVideo())
					context.workingData.musicVideo.updateSync(previewChartTime - (context.workingData.musicOffset + context.workingData.musicVideoOffset) / 1000.0);
				{
					double feverStart = 0.0, feverEnd = 0.0;
					getFeverTimeRange(context, feverStart, feverEnd);
					feverOverlay.update(config.pvLiveMode, config.pvFeverType, previewChartTime, feverStart, feverEnd,
						getFeverGaugeProgress(context, previewChartTime), false);
				}
				if (config.drawBackground && !context.workingData.musicVideo.hasVideo() && background.shouldUpdate(context.workingData.jacket))
					background.update(renderer, context.workingData.jacket);
				context.scorePreviewDrawData.effectView.reset();
				context.scorePreviewDrawData.effectView.update(context);
				const float visibility = config.mp4IncludeIntro ? ExportOverlay::getPlayfieldVisibility(previewTime) : 1.0f;
				ExportOverlayDrawState previewState{};
				previewState.outputTimeSeconds = previewTime;
				previewState.apStartSeconds = timeline.apStart;
				previewState.hudAlpha = visibility;
				previewState.intro = config.mp4IncludeIntro ? &mp4ExportIntro : nullptr;
				previewState.showAllPerfect = config.mp4IncludeAllPerfect;
				previewState.showWatermark = config.mp4IncludeWatermark;
				renderPreviewContent(context, renderer, static_cast<float>(previewWidth), static_cast<float>(previewHeight), true,
					visibility, &previewState, &mp4PreviewBuffer);
				context.currentTick = savedTick;
				context.scorePreviewDrawData.effectView.reset();
			}

			ImGui::Spacing();
			ImGui::Text("%s: %s", getString("mp4_trim_preview"), formatMp4TrimTime(mp4ExportPreviewTime).c_str());
			const float previewContentWidth = ImGui::GetContentRegionAvail().x;
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (previewContentWidth - static_cast<float>(previewWidth)) * 0.5f));
			ImGui::Image((ImTextureID)(size_t)mp4PreviewBuffer.getTexture(), ImVec2(static_cast<float>(previewWidth), static_cast<float>(previewHeight)), ImVec2(0, 1), ImVec2(1, 0));
			ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(ImGuiCol_Border));

			ImGui::Separator();
			const double duration = std::max(0.0, mp4ExportTrimEnd - mp4ExportTrimStart);
			const int totalFrames = std::max(1, static_cast<int>(std::ceil(duration * config.mp4Fps - 1e-9)));
			const int totalSeconds = static_cast<int>(std::lround(duration));
			ImGui::Text("%s: %d x %d @ %d fps", getString("mp4_summary_output"), width, height, config.mp4Fps);
			ImGui::Text("%s: %02d:%02d (%d %s)", getString("mp4_summary_duration"), totalSeconds / 60, totalSeconds % 60, totalFrames, getString("mp4_frames"));

			ImGui::Spacing();
			if (ImGui::Button(getString("export"), ImVec2(120.0f, 0.0f)))
			{
				std::string filename;
				if (chooseMp4ExportFilename(context, filename))
					startMp4Export(context, filename);
			}
			ImGui::SameLine();
			if (ImGui::Button(getString("cancel"), ImVec2(120.0f, 0.0f)))
			{
				mp4ExportState = Mp4ExportState::None;
				ImGui::CloseCurrentPopup();
			}
			break;
		}
		case Mp4ExportState::Exporting:
		{
			ImGui::TextWrapped("%s", getString("mp4_export_in_progress"));
			ImGui::TextWrapped("%s", mp4ExportFilename.c_str());
			ImGui::Spacing();
			const int encoded = exporter ? exporter->getEncodedFrames() : 0;
			const float progress = exporter ? static_cast<float>(exporter->getProgress()) : 0.0f;
			const std::string overlay = IO::formatString("%d / %d", encoded, mp4ExportTotalFrames);
			ImGui::ProgressBar(progress, ImVec2(-FLT_MIN, 0.0f), overlay.c_str());
			ImGui::TextDisabled("%s", getString("mp4_export_hint"));
			ImGui::Spacing();
			if (ImGui::Button(getString("cancel"), ImVec2(120.0f, 0.0f)))
			{
				closeMp4Export(context);
				mp4ExportState = Mp4ExportState::None;
				ImGui::CloseCurrentPopup();
			}
			break;
		}
		case Mp4ExportState::Succeeded:
		{
			ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.55f, 1.0f), "%s", getString("mp4_export_complete"));
			ImGui::TextWrapped("%s", mp4ExportFilename.c_str());
			ImGui::Spacing();
			if (ImGui::Button(getString("close"), ImVec2(120.0f, 0.0f)))
			{
				mp4ExportState = Mp4ExportState::None;
				ImGui::CloseCurrentPopup();
			}
			break;
		}
		case Mp4ExportState::Failed:
		{
			ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.40f, 1.0f), "%s", getString("mp4_export_failed"));
			if (!mp4ExportError.empty())
				ImGui::TextWrapped("%s", mp4ExportError.c_str());
			ImGui::Spacing();
			if (ImGui::Button(getString("close"), ImVec2(120.0f, 0.0f)))
			{
				mp4ExportState = Mp4ExportState::None;
				ImGui::CloseCurrentPopup();
			}
			break;
		}
		default:
			mp4ExportState = Mp4ExportState::None;
			ImGui::CloseCurrentPopup();
			break;
		}

		ImGui::EndPopup();
	}

	void ScorePreviewWindow::updateUI(ScoreEditorTimeline& timeline, ScoreContext& context)
	{
		updateHudControls(timeline, context);
		updateToolbar(timeline, context);
		ImGuiIO io = ImGui::GetIO();
		float mouseWheel = io.MouseWheel * 1;
		if (!timeline.isPlaying() && ImGui::IsWindowHovered() && mouseWheel != 0)
		{
			context.currentTick += std::max(mouseWheel * TICKS_PER_BEAT / 2, (float)-context.currentTick);
			//timeline.focusCursor(context.currentTick, mouseWheel > 0 ? Direction::Up : Direction::Down);
		}
		updateScrollbar(timeline, context);

		playbackState.wasLastFramePlaying = playbackState.isPlaying;
		playbackState.isPlaying = timeline.isPlaying();

		if (isFullWindow())
		{
			if (ImGui::BeginPopupContextWindow("preview_context_menu", ImGuiPopupFlags_NoReopen | ImGuiPopupFlags_MouseButtonDefault_))
			{
				bool _fullWindow = fullWindow;
				if (ImGui::MenuItem(getString("fullscreen_preview"), ToShortcutString(config.input.togglePreviewFullWindow), &_fullWindow))
					setFullWindow(_fullWindow);

				ImGui::MenuItem(getString("preview_draw_toolbar"), NULL, &config.pvDrawToolbar);
				ImGui::MenuItem(getString("preview_draw_score_hud"), NULL, &config.pvDrawScoreHud);
				ImGui::MenuItem(getString("preview_draw_life_hud"), NULL, &config.pvDrawLifeHud);
				ImGui::MenuItem(getString("preview_draw_combo"), NULL, &config.pvDrawCombo);
				ImGui::MenuItem(getString("preview_draw_perfect"), NULL, &config.pvDrawPerfect);
				ImGui::MenuItem(getString("preview_v1_hud"), NULL, &config.pvV1Hud);
				ImGui::MenuItem(getString("preview_draw_skill_tag"), NULL, &config.pvDrawSkillTag);
				ImGui::MenuItem(getString("preview_draw_auto_live"), NULL, &config.pvDrawAutoLive);
				if (ImGui::BeginMenu(getString("live_mode")))
				{
					if (ImGui::MenuItem(getString("live_mode_solo"), nullptr, config.pvLiveMode == 0))
						config.pvLiveMode = 0;
					if (ImGui::MenuItem(getString("live_mode_multi"), nullptr, config.pvLiveMode == 1))
						config.pvLiveMode = 1;
					ImGui::Separator();
					const bool multiLive = config.pvLiveMode == 1;
					if (ImGui::MenuItem(getString("fever_type_fever"), nullptr, config.pvFeverType == 0, multiLive))
						config.pvFeverType = 0;
					if (ImGui::MenuItem(getString("fever_type_super"), nullptr, config.pvFeverType == 1, multiLive))
						config.pvFeverType = 1;
					ImGui::EndMenu();
				}
				ImGui::MenuItem(getString("return_to_last_tick"), NULL, &config.returnToLastSelectedTickOnPause);
				ImGui::Separator();
				if (ImGui::MenuItem(getString("export_mp4"), nullptr, false, isMp4ExportAvailable() && !isMp4Exporting()))
					openMp4ExportDialog(context, timeline);
				ImGui::EndPopup();
			}
		}
	}

	void ScorePreviewWindow::updateHudControls(ScoreEditorTimeline& timeline, ScoreContext& context) const
	{
		if (!config.pvDrawLifeHud)
			return;

		ImGuiIO& io = ImGui::GetIO();
		const ImVec2 previewPosition = ImGui::GetCursorScreenPos();
		const ImVec2 previewSize = ImGui::GetContentRegionAvail() - ImVec2{ this->getScrollbarWidth(), 0.0f };
		if (previewSize.x <= 1.0f || previewSize.y <= 1.0f)
			return;

		const float uiScale = std::min(previewSize.x / 1920.0f, previewSize.y / 1080.0f);
		const float offsetX = (previewSize.x - 1920.0f * uiScale) * 0.5f;
		const float pauseCenterX = config.pvV1Hud ? V1_PAUSE_BUTTON_CENTER_X : HUD_PAUSE_BUTTON_CENTER_X;
		const float pauseCenterY = config.pvV1Hud ? V1_PAUSE_BUTTON_CENTER_Y : HUD_PAUSE_BUTTON_CENTER_Y;
		const float pauseRadius = config.pvV1Hud ? V1_PAUSE_BUTTON_RADIUS : HUD_PAUSE_BUTTON_RADIUS;
		const ImVec2 buttonCenter{
			previewPosition.x + offsetX + pauseCenterX * uiScale,
			previewPosition.y + pauseCenterY * uiScale
		};
		const float radius = pauseRadius * uiScale;
		const ImVec2 delta = io.MousePos - buttonCenter;
		const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
			delta.x * delta.x + delta.y * delta.y <= radius * radius;

		if (!hovered)
			return;

		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
			timeline.setPlaying(context, !timeline.isPlaying());
	}

	void ScorePreviewWindow::setFullWindow(bool _fullWindow)
	{
		fullWindow = _fullWindow;
	}

	void ScorePreviewWindow::loadNoteEffects(Effect::EffectView& effectView)
	{
		int oldProfile = config.pvEffectsProfile == 1 ? 0 : 1;
		const std::string oldEffectsDir = Application::getAppDir() + "res/effect/" + std::to_string(oldProfile) + "/";
		const std::string effectsDir = Application::getAppDir() + "res/effect/" + std::to_string(config.pvEffectsProfile) + "/";
		size_t effectCount = arrayLength(Effect::effectNames);

		// Cleanup. We don't want all profiles and their resources loaded in memory
		ResourceManager::removeAllParticleEffects();
		int texIndex = ResourceManager::getTextureByFilename(oldEffectsDir + "tex_note_common_all_v2.png");
		if (texIndex > -1)
			ResourceManager::disposeTexture(ResourceManager::textures[texIndex].getID());

		ResourceManager::loadTexture(effectsDir + "tex_note_common_all_v2.png");

		std::vector<std::string> failedParticleFiles;
		for (size_t i = 0; i < effectCount; i++)
		{
			const std::string filename{ effectsDir + Effect::effectNames[i] + ".json" };
			int particleId = ResourceManager::loadParticleEffect(filename);

			if (particleId == -1)
				failedParticleFiles.push_back(filename);
		}

		if (!failedParticleFiles.empty())
		{
			std::string fullErrorMessage = "Failed to load the following note effects: \n\n";
			for (const auto& error : failedParticleFiles)
				fullErrorMessage.append(error).append("\n");

			IO::messageBox(
				APP_NAME,
				fullErrorMessage,
				IO::MessageBoxButtons::Ok,
				IO::MessageBoxIcon::Warning,
				Application::windowState.windowHandle
			);
		}

		effectView.reset();
		effectView.init();
	}

	void ScorePreviewWindow::drawHudOverlay(const ScoreContext& context, ImDrawList* drawList, ImVec2 position, ImVec2 size,
		const ExportOverlayDrawState* overlay)
	{
		if (!drawList || size.x <= 1.0f || size.y <= 1.0f)
			return;

		if (context.score.tempoChanges.empty())
			return;

		const auto& drawData = context.scorePreviewDrawData;
		const auto& comboTimes = drawData.comboTimes;
		const float chartTimeSec = static_cast<float>(context.getTimeAtCurrentTick());
		// The AUTO LIVE tag animation follows the HUD and lane: in exports it starts when their fade-in starts.
		const float autoLiveTimeSec = overlay
			? static_cast<float>(overlay->outputTimeSeconds - (overlay->intro ? ExportOverlay::HUD_INTRO_DURATION_SEC : 0.0))
			: chartTimeSec;
		int latestComboIndex = -1;
		if (!comboTimes.empty())
		{
			const auto comboIt = std::upper_bound(comboTimes.begin(), comboTimes.end(), chartTimeSec + 0.0001f);
			latestComboIndex = static_cast<int>(std::distance(comboTimes.begin(), comboIt)) - 1;
		}

		const int combo = latestComboIndex + 1;
		const int hudScore = latestComboIndex >= 0 && latestComboIndex < static_cast<int>(drawData.hudScores.size()) ? drawData.hudScores[latestComboIndex] : 0;
		const char hudRank = latestComboIndex >= 0 && latestComboIndex < static_cast<int>(drawData.hudRanks.size()) ? drawData.hudRanks[latestComboIndex] : 'd';
		const float hudScoreBar = latestComboIndex >= 0 && latestComboIndex < static_cast<int>(drawData.hudScoreBars.size()) ? drawData.hudScoreBars[latestComboIndex] : 0.0f;
		const float uiScale = std::min(size.x / 1920.0f, size.y / 1080.0f);
		const float offsetX = (size.x - 1920.0f * uiScale) * 0.5f;
		const float offsetY = (size.y - 1080.0f * uiScale) * 0.5f;

		auto px = [&](float x) { return position.x + offsetX + x * uiScale; };
		auto py = [&](float y) { return position.y + offsetY + y * uiScale; };
		auto topPy = [&](float y) { return position.y + y * uiScale; };
		auto bottomPy = [&](float y) { return position.y + size.y - (1080.0f - y) * uiScale; };
		auto ps = [&](float v) { return v * uiScale; };
		auto comboGroupX = [&](float x) {
			return COMBO_GROUP_CENTER_X + (x - COMBO_GROUP_CENTER_X) * COMBO_GROUP_SCALE;
		};
		auto comboGroupY = [&](float y) {
			return COMBO_GROUP_CENTER_Y + (y - COMBO_GROUP_CENTER_Y) * COMBO_GROUP_SCALE + COMBO_GROUP_OFFSET_Y;
		};
		auto comboGroupS = [&](float v) { return v * COMBO_GROUP_SCALE; };

		auto drawImage = [&](const Texture* texture, float x, float y, float width, float height, float alpha = 1.0f)
		{
			if (texture)
				drawComboImage(drawList, *texture, px(x), py(y), ps(width), ps(height), alpha);
		};
		auto drawTopImage = [&](const Texture* texture, float x, float y, float width, float height, float alpha = 1.0f)
		{
			if (texture)
				drawComboImage(drawList, *texture, px(x), topPy(y), ps(width), ps(height), alpha);
		};
		auto drawTopImageClipX = [&](const Texture* texture, float x, float y, float width, float height, float ratio, float alpha = 1.0f)
		{
			if (texture)
				drawHudImageClipX(drawList, *texture, px(x), topPy(y), ps(width), ps(height), ratio, alpha);
		};

		auto scoreX = [&](float v) { return 36.0f + v * SCORE_ROOT_SCALE; };
		auto scoreY = [&](float v) { return -3.0f + v * SCORE_ROOT_SCALE; };
		auto scoreS = [&](float v) { return v * SCORE_ROOT_SCALE; };

		if (config.pvDrawScoreHud)
		{
			const int hudScoreDelta = latestComboIndex >= 0 && latestComboIndex < static_cast<int>(drawData.hudScoreDeltas.size())
				? drawData.hudScoreDeltas[latestComboIndex] : 0;
			if (config.pvV1Hud)
			{
				// v1 SCORE panel, from the @score script and the 100% scale object in the v1 skin.
				const float panelX = V1_SCORE_CENTER_X - V1_SCORE_WIDTH * 0.5f;
				const float panelY = V1_SCORE_CENTER_Y - V1_SCORE_HEIGHT * 0.5f;
				drawTopImage(getHudTexture("v1/score/score.png"), panelX, panelY, V1_SCORE_WIDTH, V1_SCORE_HEIGHT);

				// inner.png holds the fill only between image x 125 and 735. The overlay mask shows image x < 125 + 610 * fill.
				const float fillRatio = (V1_SCORE_BAR_X + V1_SCORE_BAR_WIDTH * clamp01(hudScoreBar)) / V1_SCORE_WIDTH;
				drawTopImageClipX(getHudTexture("v1/score/inner.png"), panelX, panelY, V1_SCORE_WIDTH, V1_SCORE_HEIGHT, fillRatio);

				if (hudRank != 'd')
				{
					const Texture* rankTexture = getHudTexture(std::string("v1/score/") + hudRank + ".png");
					if (rankTexture)
					{
						const float width = static_cast<float>(rankTexture->getWidth());
						const float height = static_cast<float>(rankTexture->getHeight());
						const float centerX = V1_SCORE_CENTER_X - 315.0f;
						const float centerY = V1_SCORE_CENTER_Y + 3.1f;
						drawTopImage(rankTexture, centerX - width * 0.5f, centerY - height * 0.5f, width, height);
					}
				}

				drawTopImage(getHudTexture("v1/score/bars.png"), panelX, panelY, V1_SCORE_WIDTH, V1_SCORE_HEIGHT);

				const std::string scoreText = scoreDigitsText(hudScore);
				for (int pass = 0; pass < 2; ++pass)
				{
					for (size_t i = 0; i < scoreText.size(); ++i)
					{
						const char ch = scoreText[i];
						const Texture* texture = getHudTexture(std::string(pass == 0 ? "v1/score/b_" : "v1/score/f_") + ch + ".png");
						if (!texture)
							continue;
						const float width = static_cast<float>(texture->getWidth());
						const float height = static_cast<float>(texture->getHeight());
						const float centerX = V1_SCORE_DIGIT_X + V1_SCORE_DIGIT_STEP * static_cast<float>(i);
						drawTopImage(texture, centerX - width * 0.5f, V1_SCORE_DIGIT_CENTER_Y - height * 0.5f, width, height);
					}
				}

				if (hudScoreDelta > 0 && latestComboIndex >= 0 && latestComboIndex < static_cast<int>(comboTimes.size()))
				{
					const float diffFrames = (chartTimeSec - comboTimes[latestComboIndex]) * 60.0f;
					if (diffFrames >= 0.0f && diffFrames <= 30.0f)
					{
						// Score delta popup, same formula as the @score script.
						const float progress = clamp01(diffFrames / 12.0f);
						const float slide = 1.0f - std::pow(0.9f, progress * 12.0f);
						const float diffX = -9.5f + 67.5f * slide + 34.5f * (static_cast<float>(scoreText.size()) - 8.0f);
						const float diffY = 39.0f;
						const float diffAlpha = clamp01(1.3f * slide);
						const std::string deltaText = "+" + std::to_string(hudScoreDelta);
						for (int pass = 0; pass < 2; ++pass)
						{
							for (size_t i = 0; i < deltaText.size(); ++i)
							{
								const char ch = deltaText[i];
								const Texture* texture = getHudTexture(std::string(pass == 0 ? "v1/score/b_" : "v1/score/f_") + ch + ".png");
								if (!texture)
									continue;
								const float width = static_cast<float>(texture->getWidth()) * SCORE_DELTA_DIGIT_SCALE;
								const float height = static_cast<float>(texture->getHeight()) * SCORE_DELTA_DIGIT_SCALE;
								const float centerX = V1_SCORE_CENTER_X + diffX + 21.5f * static_cast<float>(i);
								const float centerY = V1_SCORE_CENTER_Y + diffY;
								drawTopImage(texture, centerX - width * 0.5f, centerY - height * 0.5f, width, height, diffAlpha);
							}
						}
					}
				}
			}
			else
			{
			drawTopImage(getHudTexture("score/bg.png"), scoreX(0.0f), scoreY(0.0f), scoreS(444.0f), scoreS(96.0f));
			drawTopImageClipX(
				getHudTexture("score/bar.png"),
				scoreX(79.0f),
				scoreY(37.0f),
				scoreS(SCORE_BAR_FULL_WIDTH),
				scoreS(16.0f),
				hudScoreBar
			);
			drawTopImage(getHudTexture("score/fg.png"), scoreX(0.0f), scoreY(0.0f), scoreS(444.0f), scoreS(96.0f));
			drawTopImage(
				getHudTexture(std::string("score/rank/chr/") + hudRank + ".png"),
				scoreX(10.0f),
				scoreY(13.0f),
				scoreS(49.0f),
				scoreS(58.0f)
			);
			drawTopImage(
				getHudTexture(std::string("score/rank/txt/en/") + hudRank + ".png"),
				scoreX(6.0f),
				scoreY(77.0f),
				scoreS(60.0f),
				scoreS(8.0f)
			);

			const std::string scoreText = scoreDigitsText(hudScore);
			for (size_t i = 0; i < scoreText.size(); ++i)
			{
				const char ch = scoreText[i];
				const Texture* shadow = getHudTexture(std::string("score/digit/s") + ch + ".png");
				const Texture* main = getHudTexture(std::string("score/digit/") + ch + ".png");
				if (!shadow || !main)
					continue;

				const float slotX = scoreX(82.0f + static_cast<float>(i) * 22.0f);
				const float slotY = scoreY(60.0f);
				const float shadowHeight = ps(scoreS(36.0f));
				const float mainHeight = ps(scoreS(29.0f));
				const float shadowWidth = shadowHeight * (static_cast<float>(shadow->getWidth()) / static_cast<float>(shadow->getHeight()));
				const float mainWidth = mainHeight * (static_cast<float>(main->getWidth()) / static_cast<float>(main->getHeight()));
				const float slotCenterX = px(slotX + scoreS(11.0f));
				const float shadowScaleX = shadowWidth / static_cast<float>(shadow->getWidth());
				const float mainScaleX = mainWidth / static_cast<float>(main->getWidth());
				const float shadowCenterX = slotCenterX - scoreDigitOpticalOffsetPx(ch, true) * shadowScaleX;
				const float mainCenterX = slotCenterX - scoreDigitOpticalOffsetPx(ch, false) * mainScaleX;
				drawComboImage(drawList, *shadow, shadowCenterX - shadowWidth * 0.5f, topPy(slotY - scoreS(4.0f)), shadowWidth, shadowHeight, 1.0f);
				drawComboImage(drawList, *main, mainCenterX - mainWidth * 0.5f, topPy(slotY), mainWidth, mainHeight, 1.0f);
			}

			if (hudScoreDelta > 0 && latestComboIndex >= 0 && latestComboIndex < static_cast<int>(comboTimes.size()))
			{
				const float deltaElapsedSec = chartTimeSec - comboTimes[latestComboIndex];
				if (deltaElapsedSec >= 0.0f && deltaElapsedSec < SCORE_DELTA_VISIBLE_SEC)
				{
					// Quad ease out, same as SekaiSL: slide in from the left while fading in, then hide at 0.5 s.
					const float slideProgress = clamp01(deltaElapsedSec / SCORE_DELTA_SLIDE_IN_SEC);
					const float slideEase = 1.0f - (1.0f - slideProgress) * (1.0f - slideProgress);
					const float deltaAlpha = slideEase;
					const float slideOffsetX = -SCORE_DELTA_SLIDE_DISTANCE * (1.0f - slideEase);
					const int alphaByte = static_cast<int>(std::lround(clamp01(deltaAlpha) * 255.0f));

					const float deltaMainHeightRaw = scoreS(29.0f) * SCORE_DELTA_DIGIT_SCALE;
					const float deltaShadowHeightRaw = scoreS(36.0f) * SCORE_DELTA_DIGIT_SCALE;
					const float deltaShadowOffsetYRaw = scoreS(4.0f) * SCORE_DELTA_DIGIT_SCALE;
					const float deltaBottomY = scoreY(60.0f) + scoreS(29.0f);
					const float deltaTopY = deltaBottomY - deltaMainHeightRaw;
					const float plusCenterX = scoreX(82.0f + 7.0f * 22.0f + 11.0f) + SCORE_DELTA_ROOT_OFFSET_X + slideOffsetX;
					const float plusCenterY = (deltaTopY + deltaBottomY) * 0.5f;

					const float plusArm = deltaMainHeightRaw * 0.68f;
					const float plusThickness = deltaMainHeightRaw * 0.16f;
					constexpr float plusOutline = 1.8f;
					const ImU32 plusShadowColor = IM_COL32(0, 0, 0, static_cast<int>(std::lround(alphaByte * 0.6f)));
					const ImU32 plusColor = IM_COL32(255, 255, 255, alphaByte);
					auto drawPlusBars = [&](float centerX, float centerY, float arm, float thickness, ImU32 color)
					{
						const float cx = px(centerX);
						const float cy = topPy(centerY);
						const float halfArm = ps(arm * 0.5f);
						const float halfThickness = ps(thickness * 0.5f);
						drawList->AddRectFilled(ImVec2(cx - halfArm, cy - halfThickness), ImVec2(cx + halfArm, cy + halfThickness), color);
						drawList->AddRectFilled(ImVec2(cx - halfThickness, cy - halfArm), ImVec2(cx + halfThickness, cy + halfArm), color);
					};
					drawPlusBars(plusCenterX, plusCenterY, plusArm + plusOutline * 2.0f, plusThickness + plusOutline * 2.0f, plusShadowColor);
					drawPlusBars(plusCenterX, plusCenterY, plusArm, plusThickness, plusColor);

					const std::string deltaText = std::to_string(hudScoreDelta);
					const float deltaShadowHeight = ps(deltaShadowHeightRaw);
					const float deltaMainHeight = ps(deltaMainHeightRaw);
					for (size_t i = 0; i < deltaText.size(); ++i)
					{
						const char ch = deltaText[i];
						const Texture* shadow = getHudTexture(std::string("score/digit/s") + ch + ".png");
						const Texture* main = getHudTexture(std::string("score/digit/") + ch + ".png");
						if (!shadow || !main)
							continue;

						const float slotCenterX = plusCenterX + static_cast<float>(i + 1) * SCORE_DELTA_SLOT_STEP;
						const float shadowWidth = deltaShadowHeight * (static_cast<float>(shadow->getWidth()) / static_cast<float>(shadow->getHeight()));
						const float mainWidth = deltaMainHeight * (static_cast<float>(main->getWidth()) / static_cast<float>(main->getHeight()));
						const float slotCenterScreenX = px(slotCenterX);
						const float shadowScaleX = shadowWidth / static_cast<float>(shadow->getWidth());
						const float mainScaleX = mainWidth / static_cast<float>(main->getWidth());
						const float shadowCenterX = slotCenterScreenX - scoreDigitOpticalOffsetPx(ch, true) * shadowScaleX;
						const float mainCenterX = slotCenterScreenX - scoreDigitOpticalOffsetPx(ch, false) * mainScaleX;
						drawComboImage(drawList, *shadow, shadowCenterX - shadowWidth * 0.5f, topPy(deltaTopY - deltaShadowOffsetYRaw), shadowWidth, deltaShadowHeight, deltaAlpha);
						drawComboImage(drawList, *main, mainCenterX - mainWidth * 0.5f, topPy(deltaTopY), mainWidth, deltaMainHeight, deltaAlpha);
					}
				}
			}
			}
		}

		if (config.pvLiveMode == 1 && config.pvDrawScoreHud)
		{
			const float comboElapsedSec = combo > 0 ? std::max(0.0f, chartTimeSec - comboTimes[latestComboIndex]) : 0.0f;
			const float comboProgressFrames = comboElapsedSec * 60.0f;
			const float comboPopScale = comboProgressFrames > MULTI_PLAYER_COMBO_POP_FRAMES
				? 1.0f
				: (comboProgressFrames / MULTI_PLAYER_COMBO_POP_FRAMES) * 0.5f + 0.5f;
			const float comboGlowAlpha = comboProgressFrames < MULTI_PLAYER_COMBO_GLOW_FRAMES
				? 1.0f - comboProgressFrames / MULTI_PLAYER_COMBO_GLOW_FRAMES
				: 0.0f;
			const std::string comboText = std::to_string(combo);
			const float comboMid = static_cast<float>(comboText.size()) * 0.5f;
			const int playerPosition = std::clamp(config.pvPlayerPosition, 1, MULTI_PLAYER_COUNT);

			for (int i = 0; i < MULTI_PLAYER_COUNT; ++i)
			{
				const float cardCenterX = MULTI_PLAYER_FIRST_X + MULTI_PLAYER_STEP_X * static_cast<float>(i);
				const std::string index = std::to_string(i + 1);
				drawTopImage(
					getHudTexture("players/frame" + index + ".png"),
					cardCenterX - MULTI_PLAYER_FRAME_SIZE * 0.5f,
					MULTI_PLAYER_CARD_CENTER_Y - MULTI_PLAYER_FRAME_SIZE * 0.5f,
					MULTI_PLAYER_FRAME_SIZE,
					MULTI_PLAYER_FRAME_SIZE
				);

				const std::string thumbnailName = static_cast<size_t>(i) < config.pvPlayerThumbnails.size()
					? config.pvPlayerThumbnails[static_cast<size_t>(i)]
					: std::string();
				const Texture* playerTexture = loadHudTextureFile(resolvePlayerThumbnailPath(thumbnailName, i));
				if (playerTexture)
				{
					const float width = static_cast<float>(playerTexture->getWidth()) * MULTI_PLAYER_ICON_SCALE;
					const float height = static_cast<float>(playerTexture->getHeight()) * MULTI_PLAYER_ICON_SCALE;
					drawTopImage(
						playerTexture,
						cardCenterX - width * 0.5f,
						MULTI_PLAYER_CARD_CENTER_Y - height * 0.5f,
						width,
						height
					);
				}

				if (i + 1 == playerPosition)
				{
					const Texture* youTag = getHudTexture("players/you.png");
					if (youTag)
					{
						const float width = static_cast<float>(youTag->getWidth()) * MULTI_PLAYER_YOU_TAG_SCALE;
						const float height = static_cast<float>(youTag->getHeight()) * MULTI_PLAYER_YOU_TAG_SCALE;
						drawTopImage(
							youTag,
							cardCenterX - width * 0.5f,
							MULTI_PLAYER_COMBO_CENTER_Y - height * 0.5f,
							width,
							height
						);
					}
					continue;
				}

				if (combo <= 0)
					continue;

				const Texture* comboLabel = getComboTexture("nt.png");
				if (comboLabel)
				{
					const float labelWidth = static_cast<float>(comboLabel->getWidth()) * MULTI_PLAYER_COMBO_LABEL_SCALE;
					const float labelHeight = static_cast<float>(comboLabel->getHeight()) * MULTI_PLAYER_COMBO_LABEL_SCALE;
					drawTopImage(
						comboLabel,
						cardCenterX - labelWidth * 0.5f,
						MULTI_PLAYER_COMBO_LABEL_CENTER_Y - labelHeight * 0.5f,
						labelWidth,
						labelHeight
					);
				}

				const float digitScale = MULTI_PLAYER_COMBO_DIGIT_SCALE * comboPopScale;
				for (size_t j = 0; j < comboText.size(); ++j)
				{
					const char ch = comboText[j];
					const float digitCenterX = cardCenterX + (static_cast<float>(j) - comboMid + 0.5f) * MULTI_PLAYER_COMBO_DIGIT_STEP * comboPopScale;
					const Texture* glow = getComboTexture(std::string("b") + ch + ".png");
					const Texture* main = getComboTexture(std::string("n") + ch + ".png");
					if (!main)
						continue;

					auto drawDigit = [&](const Texture& texture, float alpha)
					{
						const float width = static_cast<float>(texture.getWidth()) * digitScale;
						const float height = static_cast<float>(texture.getHeight()) * digitScale;
						drawTopImage(&texture, digitCenterX - width * 0.5f, MULTI_PLAYER_COMBO_CENTER_Y - height * 0.5f, width, height, alpha);
					};
					if (glow && comboGlowAlpha > 0.001f)
						drawDigit(*glow, comboGlowAlpha);
					drawDigit(*main, 1.0f);
				}
			}
		}

		if (config.pvDrawLifeHud)
		{
			constexpr float lifeRatio = 1.0f;
			const std::string lifeText = std::to_string(static_cast<int>(std::lround(1000.0f * lifeRatio)));
			if (config.pvV1Hud)
			{
				// v1 LIFE bar, from the @life script at X=699, Y=-452.5 on 1920x1080.
				drawTopImage(getHudTexture("v1/life/placeholder.png"), V1_LIFE_X, V1_LIFE_Y, V1_LIFE_WIDTH, V1_LIFE_HEIGHT);
				drawTopImage(getHudTexture("v1/life/bg.png"), V1_LIFE_X, V1_LIFE_Y, V1_LIFE_WIDTH, V1_LIFE_HEIGHT);
				drawTopImage(getHudTexture("v1/life/normal.png"), V1_LIFE_X, V1_LIFE_Y, V1_LIFE_WIDTH, V1_LIFE_HEIGHT);

				for (int pass = 0; pass < 2; ++pass)
				{
					for (size_t i = 0; i < lifeText.size(); ++i)
					{
						const char ch = lifeText[i];
						const Texture* texture = getHudTexture(std::string(pass == 0 ? "v1/life/digit/b_" : "v1/life/digit/f_") + ch + ".png");
						if (!texture)
							continue;
						const float width = static_cast<float>(texture->getWidth()) * V1_LIFE_DIGIT_SCALE;
						const float height = static_cast<float>(texture->getHeight()) * V1_LIFE_DIGIT_SCALE;
						const float centerX = V1_LIFE_DIGIT_RIGHT_X - static_cast<float>(lifeText.size() - 1 - i) * V1_LIFE_DIGIT_STEP;
						drawTopImage(texture, centerX - width * 0.5f, V1_LIFE_DIGIT_CENTER_Y - height * 0.5f, width, height);
					}
				}

				drawTopImage(getHudTexture("v1/life/border.png"), V1_LIFE_X, V1_LIFE_Y, V1_LIFE_WIDTH, V1_LIFE_HEIGHT);
			}
			else
			{
				drawTopImage(getHudTexture("life/bg.png"), 1442.0f, HUD_LIFE_Y, 444.0f, HUD_LIFE_HEIGHT);
				drawTopImageClipX(getHudTexture("life/normal.png"), 1442.0f, HUD_LIFE_Y, 444.0f, HUD_LIFE_HEIGHT, lifeRatio);
				for (size_t i = 0; i < lifeText.size(); ++i)
				{
					const char ch = lifeText[lifeText.size() - 1 - i];
					const Texture* shadow = getHudTexture(std::string("life/digit/s") + ch + ".png");
					const Texture* main = getHudTexture(std::string("life/digit/") + ch + ".png");
					if (!shadow || !main)
						continue;

					const float slotX = 1442.0f + 319.0f - static_cast<float>(i) * 22.0f;
					const float slotY = 21.0f;
					const float shadowHeight = ps(37.0f);
					const float mainHeight = ps(34.0f);
					const float shadowWidth = shadowHeight * (static_cast<float>(shadow->getWidth()) / static_cast<float>(shadow->getHeight()));
					const float mainWidth = mainHeight * (static_cast<float>(main->getWidth()) / static_cast<float>(main->getHeight()));
					const float centerX = px(slotX + 13.0f);
					drawComboImage(drawList, *shadow, centerX - shadowWidth * 0.5f, topPy(slotY - 2.0f), shadowWidth, shadowHeight, 1.0f);
					drawComboImage(drawList, *main, centerX - mainWidth * 0.5f, topPy(slotY), mainWidth, mainHeight, 1.0f);
				}
			}
		}

		if (config.pvDrawCombo && combo > 0)
		{
			const float comboElapsedSec = std::max(0.0f, chartTimeSec - comboTimes[latestComboIndex]);
			constexpr float AP_PULSE_ANGULAR = 3.14159265359f * (4.0f / 3.0f);
			const float pulseAlpha = clamp01((std::sin(chartTimeSec * AP_PULSE_ANGULAR) + 1.0f) * 0.5f);
			if (config.pvV1Hud)
			{
				// v1 COMBO, from the @combo script at X=684, Y=-90 and 144% scale on 1920x1080.
				const std::string comboText = std::to_string(combo);
				const float mid = static_cast<float>(comboText.size()) * 0.5f;
				const float tagScale = V1_COMBO_TAG_SCALE * V1_COMBO_OBJECT_SCALE;
				auto drawComboTexture = [&](const Texture* texture, float centerX, float centerY, float scale, float alpha)
				{
					if (!texture || texture->getID() == 0 || scale <= 0.001f || alpha <= 0.001f)
						return;
					const float width = static_cast<float>(texture->getWidth()) * scale;
					const float height = static_cast<float>(texture->getHeight()) * scale;
					drawComboImage(drawList, *texture, px(centerX - width * 0.5f), py(centerY - height * 0.5f), ps(width), ps(height), alpha);
				};

				drawComboTexture(getComboTexture("v1/b_c.png"), V1_COMBO_CENTER_X,
					V1_COMBO_CENTER_Y + V1_COMBO_TAG_GLOW_OFFSET_Y * V1_COMBO_OBJECT_SCALE, tagScale, pulseAlpha);
				drawComboTexture(getComboTexture("v1/p_c.png"), V1_COMBO_CENTER_X,
					V1_COMBO_CENTER_Y + V1_COMBO_TAG_OFFSET_Y * V1_COMBO_OBJECT_SCALE, tagScale, 1.0f);

				const float comboFrames = comboElapsedSec * 60.0f;
				for (int pass = 0; pass < 2; ++pass)
				{
					// The second pass is the short pop that fades out over 14 frames.
					if (pass == 1 && comboFrames >= 14.0f)
						continue;
					const float popEase = 0.5f + comboFrames / 16.0f;
					const float shiftFax = pass == 0 ? std::min(1.0f, popEase) : popEase;
					const float layerAlpha = pass == 0 ? 1.0f : clamp01(1.0f - comboFrames / 14.0f);
					const float digitScale = V1_COMBO_DIGIT_SCALE * V1_COMBO_OBJECT_SCALE * shiftFax;
					for (size_t i = 0; i < comboText.size(); ++i)
					{
						const char ch = comboText[i];
						const float centerX = V1_COMBO_CENTER_X + (static_cast<float>(i) + 0.5f - mid) *
							V1_COMBO_DIGIT_STEP * shiftFax * V1_COMBO_OBJECT_SCALE;
						drawComboTexture(getComboTexture(std::string("v1/b_") + ch + ".png"), centerX, V1_COMBO_CENTER_Y, digitScale, pulseAlpha * layerAlpha);
						drawComboTexture(getComboTexture(std::string("v1/p_") + ch + ".png"), centerX, V1_COMBO_CENTER_Y, digitScale, layerAlpha);
					}
				}
			}
			else
			{
			const Texture* comboTag = getComboTexture("pt.png");
			const Texture* comboTagGlow = getComboTexture("pe.png");
			if (comboTag && comboTagGlow)
			{
				constexpr float comboTagWidth = 127.0f;
				constexpr float comboTagHeight = 42.0f;
				const float comboTagGlowWidth = comboTagWidth * (static_cast<float>(comboTagGlow->getWidth()) / static_cast<float>(comboTag->getWidth()));
				const float comboTagGlowHeight = comboTagHeight * (static_cast<float>(comboTagGlow->getHeight()) / static_cast<float>(comboTag->getHeight()));
				drawComboImage(
					drawList,
					*comboTagGlow,
					px(comboGroupX(1634.0f - comboTagGlowWidth * 0.5f)),
					py(comboGroupY((478.0f - 70.0f) - comboTagGlowHeight * 0.5f)),
					ps(comboGroupS(comboTagGlowWidth)),
					ps(comboGroupS(comboTagGlowHeight)),
					pulseAlpha
				);
				drawComboImage(
					drawList,
					*comboTag,
					px(comboGroupX(1634.0f - comboTagWidth * 0.5f)),
					py(comboGroupY(478.0f - 67.0f - comboTagHeight * 0.5f)),
					ps(comboGroupS(comboTagWidth)),
					ps(comboGroupS(comboTagHeight)),
					1.0f
				);
			}

			const float numberRate = clamp01(comboElapsedSec / 0.1f);
			const float numberScale = COMBO_BASE_SCALE * (numberRate * 0.4f + 0.6f);
			const float effectRate = clamp01((comboElapsedSec - 0.08f) / 0.16f);
			const float effectScale = comboElapsedSec >= 0.08f ? COMBO_BASE_SCALE * (effectRate * 0.45f + 1.0f) : 0.0f;
			const float effectAlpha = comboElapsedSec >= 0.08f ? (1.0f - effectRate) * 0.8f : 0.0f;
			const std::string comboText = std::to_string(combo);
			const float mid = static_cast<float>(comboText.size()) / 2.0f;
			constexpr float comboCenterYOffset = 18.0f;

			for (size_t i = 0; i < comboText.size(); ++i)
			{
				const char ch = comboText[i];
				const Texture* glow = getComboTexture(std::string("b") + ch + ".png");
				const Texture* main = getComboTexture(std::string("p") + ch + ".png");
				if (!main)
					continue;

				auto digitCenter = [&](float layerScale)
				{
					const float left = (static_cast<float>(i) - mid + 0.5f) * COMBO_DIGIT_STEP * layerScale;
					const float centerX = comboGroupX(1634.0f + left);
					const float centerY = comboGroupY(478.0f + comboCenterYOffset * layerScale);
					return ImVec2(px(centerX), py(centerY));
				};

				auto drawDigitLayer = [&](const Texture& texture, float layerScale, float alpha)
				{
					if (layerScale <= 0.001f || alpha <= 0.001f)
						return;

					const ImVec2 center = digitCenter(layerScale);
					const float height = ps(comboGroupS(134.0f * layerScale));
					const float width = height * (static_cast<float>(texture.getWidth()) / static_cast<float>(texture.getHeight()));
					drawComboImage(drawList, texture, center.x - width * 0.5f, center.y - height * 0.5f, width, height, alpha);
				};

				if (glow && effectAlpha > 0.001f)
				{
					const ImVec2 center = digitCenter(effectScale);
					const float glowBaseHeight = 134.0f * (static_cast<float>(glow->getHeight()) / static_cast<float>(main->getHeight()));
					const float glowHeight = ps(comboGroupS(glowBaseHeight * effectScale));
					const float glowWidth = glowHeight * (static_cast<float>(glow->getWidth()) / static_cast<float>(glow->getHeight()));
					drawComboImage(drawList, *glow, center.x - glowWidth * 0.5f, center.y - glowHeight * 0.5f, glowWidth, glowHeight, effectAlpha);
				}
				drawDigitLayer(*main, effectScale, effectAlpha * 0.7f);

				if (glow && pulseAlpha > 0.001f)
				{
					const ImVec2 center = digitCenter(numberScale);
					const float glowBaseHeight = 134.0f * (static_cast<float>(glow->getHeight()) / static_cast<float>(main->getHeight()));
					const float glowHeight = ps(comboGroupS(glowBaseHeight * numberScale));
					const float glowWidth = glowHeight * (static_cast<float>(glow->getWidth()) / static_cast<float>(glow->getHeight()));
					drawComboImage(drawList, *glow, center.x - glowWidth * 0.5f, center.y - glowHeight * 0.5f, glowWidth, glowHeight, pulseAlpha);
				}
				drawDigitLayer(*main, numberScale, 1.0f);
			}
			}
		}

		const auto& judgeTimes = drawData.hudJudgeTimes;
		if (config.pvDrawPerfect && !judgeTimes.empty())
		{
			const auto judgeIt = std::upper_bound(judgeTimes.begin(), judgeTimes.end(), chartTimeSec + 0.0001f);
			const int latestJudgeIndex = static_cast<int>(std::distance(judgeTimes.begin(), judgeIt)) - 1;
			if (latestJudgeIndex >= 0)
			{
				const float judgeElapsedSec = chartTimeSec - judgeTimes[latestJudgeIndex];
				if (judgeElapsedSec >= 0.0f && judgeElapsedSec <= JUDGE_VISIBLE_WINDOW_SEC)
				{
					const float progressFrames = judgeElapsedSec * 60.0f;
					float alpha = 1.0f;
					float rawScale = 2.0f / 3.0f;
					if (progressFrames < 2.0f)
						alpha = 0.0f;
					else if (progressFrames < 5.0f)
						rawScale = (2.0f / 3.0f) - std::pow(-1.45f + progressFrames / 4.0f, 4.0f) * (2.0f / 3.0f);

					const float scale = std::max(0.01f, rawScale * 1.5f);
					static const std::string judgeTextures[] = {
						"judge/perfect.png", "judge/great.png", "judge/good.png",
						"judge/bad.png", "judge/miss.png", "judge/auto.png"
					};
					const int judgeTick = latestJudgeIndex < static_cast<int>(drawData.hudJudgeTicks.size())
						? drawData.hudJudgeTicks[latestJudgeIndex]
						: 0;
					const int judgeChangeIndex = findJudgeTypeChange(judgeTick, context.score.judgeTypeChanges);
					const int judgeType = judgeChangeIndex == -1
						? std::clamp(config.pvJudgeType, 0, 5)
						: std::clamp(context.score.judgeTypeChanges[judgeChangeIndex].judgeType, 0, 5);
					const Texture* judgeTexture = config.pvV1Hud
						? getHudTexture("v1/judge/" + std::to_string(judgeType + 1) + ".png")
						: getHudTexture(judgeTextures[judgeType]);
					if (!judgeTexture)
						judgeTexture = getHudTexture(config.pvV1Hud ? "v1/judge/1.png" : "judge/perfect.png");
					if (judgeTexture)
					{
						// v1 judgement images are 339x109 and drawn at 68.6% of the 150% object scale.
						const float judgeHeight = (config.pvV1Hud ? 109.0f * 0.686f : 81.0f) * scale;
						const float judgeWidth = judgeHeight * static_cast<float>(judgeTexture->getWidth()) / static_cast<float>(judgeTexture->getHeight());
						drawImage(
							judgeTexture,
							960.0f - judgeWidth * 0.5f,
							667.5f - judgeHeight * 0.5f,
							judgeWidth,
							judgeHeight,
							alpha
						);
					}
				}
			}
		}

		if (config.pvDrawSkillTag)
			drawSkillTag(drawList, context, chartTimeSec, position.x + offsetX, position.y + offsetY, uiScale);
		if (config.pvDrawAutoLive)
			drawAutoLiveTag(drawList, autoLiveTimeSec,
				px(AUTO_LIVE_TAG_CENTER_X - AUTO_LIVE_TAG_WIDTH * 0.5f),
				bottomPy(AUTO_LIVE_TAG_CENTER_Y - AUTO_LIVE_TAG_HEIGHT * 0.5f),
				ps(AUTO_LIVE_TAG_WIDTH), ps(AUTO_LIVE_TAG_HEIGHT));
	}

	const Texture &ScorePreviewWindow::getNoteTexture()
	{
		return ResourceManager::textures[noteSkins.getItemIndex(NoteSkinItem::Notes)];
	}

	void ScorePreviewWindow::drawStage(Renderer* renderer)
	{
		int index = ResourceManager::getTexture("stage");
		if (index == -1)
			return;
		const Texture& stage = ResourceManager::textures[index];
		if (!isArrayIndexInBounds(SPR_SEKAI_STAGE, stage.sprites))
			return;
		const Sprite& stageSprite = stage.sprites[SPR_SEKAI_STAGE];
		constexpr float stageWidth = (Engine::STAGE_TEX_WIDTH / Engine::STAGE_LANE_WIDTH) * Engine::STAGE_NUM_LANES;
		constexpr float stageLeft  = -stageWidth / 2;
		constexpr float stageTop = Engine::STAGE_LANE_TOP / Engine::STAGE_LANE_HEIGHT;
		constexpr float stageHeight = Engine::STAGE_TEX_HEIGHT / Engine::STAGE_LANE_HEIGHT;
		renderer->drawRectangle({stageLeft, stageTop}, {stageWidth, stageHeight}, stage, stageSprite.getX1(), stageSprite.getX2(), stageSprite.getY1(), stageSprite.getY2(), defaultTint.scaleAlpha(config.pvStageOpacity), -1);
	}

	void ScorePreviewWindow::drawStageCoverMask(Renderer* renderer)
	{
		int index = ResourceManager::getTexture("stage");
		if (index == -1)
			return;
		const Texture& stage = ResourceManager::textures[index];
		if (!isArrayIndexInBounds(SPR_SEKAI_STAGE, stage.sprites))
			return;
		const Sprite& stageSprite = stage.sprites[SPR_SEKAI_STAGE];
		constexpr float stageWidth = (Engine::STAGE_TEX_WIDTH / Engine::STAGE_LANE_WIDTH) * Engine::STAGE_NUM_LANES;
		constexpr float stageLeft = -stageWidth / 2, stageRight = stageWidth / 2;

		constexpr float stageTop = Engine::STAGE_LANE_TOP / Engine::STAGE_LANE_HEIGHT;
		const float stageHeight = config.pvStageCover * (1 - stageTop);
		const float spriteHeight = config.pvStageCover * (Engine::STAGE_LANE_HEIGHT - Engine::STAGE_LANE_TOP);

		static auto model = DirectX::XMMatrixTranslation(0, 0, 1);
		renderer->drawQuad(
			Engine::quadvPos(stageLeft, stageRight, stageTop + stageHeight, 0), model, stage,
			0, 0, 1, 1, defaultTint.scaleAlpha(0), 0
		);
	}

	void ScorePreviewWindow::drawStageCover(Renderer* renderer)
	{
		int index = ResourceManager::getTexture("stage");
		if (index == -1)
			return;
		const Texture& stage = ResourceManager::textures[index];
		if (!isArrayIndexInBounds(SPR_SEKAI_STAGE, stage.sprites))
			return;
		const Sprite& stageSprite = stage.sprites[SPR_SEKAI_STAGE];
		constexpr float stageWidth = (Engine::STAGE_TEX_WIDTH / Engine::STAGE_LANE_WIDTH) * Engine::STAGE_NUM_LANES;
		const float stageLeft = -stageWidth / 2, stageRight = stageWidth / 2;

		constexpr float stageTop = Engine::STAGE_LANE_TOP / Engine::STAGE_LANE_HEIGHT;
		const float stageHeight = config.pvStageCover * (1 - stageTop);
		const float spriteHeight = config.pvStageCover * (Engine::STAGE_LANE_HEIGHT - Engine::STAGE_LANE_TOP);

		static auto model = DirectX::XMMatrixTranslation(0, 0, 1);
		renderer->drawQuad(
			Engine::quadvPos(stageLeft, stageRight, stageTop + stageHeight, stageTop), model, stage,
			stageSprite.getX1(), stageSprite.getX2(), stageSprite.getY1(), stageSprite.getY1() + spriteHeight,
			Color{0.f, 0.f, 0.f, config.pvStageOpacity * defaultTint.a}, 0
		);
	}

	void MikuMikuWorld::ScorePreviewWindow::drawStageCoverDecoration(Renderer *renderer)
	{
		constexpr float stageTop = Engine::STAGE_LANE_TOP / Engine::STAGE_LANE_HEIGHT;
		const Texture& noteTex = getNoteTexture();
		size_t sprIndex = SPR_SIMULTANEOUS_CONNECTION;
		size_t transIndex = static_cast<size_t>(SpriteType::SimultaneousLine);
		if (!isArrayIndexInBounds(sprIndex, noteTex.sprites)) return;
		if (!isArrayIndexInBounds(transIndex, ResourceManager::spriteTransforms)) return;
		const SpriteTransform& lineTransform = ResourceManager::spriteTransforms[transIndex];
		const Sprite& sprite = noteTex.sprites[sprIndex];
		float x = 0.12 * (1 - config.pvStageCover);
		auto vPos = lineTransform.apply(Engine::perspectiveQuadvPos(-6 - x, 6 + x, 1. + Engine::getNoteHeight(), 1. - Engine::getNoteHeight()));
		float y = stageTop + config.pvStageCover * (1 - stageTop);
		auto model = DirectX::XMMatrixScaling(y, y, 1.f);
		renderer->drawQuad(vPos, model, noteTex,
			sprite.getX1(), sprite.getX2(), sprite.getY1(), sprite.getY2(),
			defaultTint.scaleAlpha(config.pvStageOpacity), -1
		);
	}

	void ScorePreviewWindow::drawNotes(const ScoreContext& context, Renderer *renderer)
	{
		double current_tm = accumulateDuration(context.currentTick, TICKS_PER_BEAT, context.score.tempoChanges);
		double scaled_tm = accumulateScaledDuration(context.currentTick, TICKS_PER_BEAT, context.score.tempoChanges, context.score.hiSpeedChanges);
		const auto& drawData = context.scorePreviewDrawData;
	
		for (auto& note : drawData.drawingNotes)
		{
			if (scaled_tm < note.visualTime.min || scaled_tm > note.visualTime.max)
				continue;
			const Note& noteData = context.score.notes.at(note.refID);
			double y = Engine::approach(note.visualTime.min, note.visualTime.max, scaled_tm);
			float l = Engine::laneToLeft(noteData.lane), r = Engine::laneToLeft(noteData.lane) + noteData.width;
			drawNoteBase(renderer, noteData, l, r, y);
			if (noteData.friction)
				drawTraceDiamond(renderer, noteData, l, r, y);
			if (noteData.isFlick()) 
				drawFlickArrow(renderer, noteData, y, current_tm);
		}
	}

	void ScorePreviewWindow::drawLines(const ScoreContext& context, Renderer* renderer)
	{
		if (!config.pvSimultaneousLine)
			return;

		if (noteSkins.getItemIndex(NoteSkinItem::Notes) == -1)
			return;
		double scaled_tm = accumulateScaledDuration(context.currentTick, TICKS_PER_BEAT, context.score.tempoChanges, context.score.hiSpeedChanges);
		const auto& drawData = context.scorePreviewDrawData.drawingLines;

		const Texture& texture = getNoteTexture();
		size_t sprIndex = SPR_SIMULTANEOUS_CONNECTION;
		if (!isArrayIndexInBounds(sprIndex, texture.sprites))
			return;
		const Sprite& sprite = texture.sprites[sprIndex];
		size_t transIndex = static_cast<size_t>(SpriteType::SimultaneousLine);
		if (!isArrayIndexInBounds(transIndex, ResourceManager::spriteTransforms))
			return;
		const SpriteTransform& lineTransform = ResourceManager::spriteTransforms[transIndex];
		const float noteTop = 1. + Engine::getNoteHeight(), noteBottom = 1. - Engine::getNoteHeight();

		for (auto& line : drawData)
		{
			if (scaled_tm < line.visualTime.min || scaled_tm > line.visualTime.max)
				continue;
			float noteLeft = line.xPos.min, noteRight = line.xPos.max;
			if (config.pvMirrorScore)
				std::swap(noteLeft *= -1, noteRight *= -1);
			float y = Engine::approach(line.visualTime.min, line.visualTime.max, scaled_tm);
			auto vPos = lineTransform.apply(Engine::perspectiveQuadvPos(noteLeft, noteRight, noteTop, noteBottom));
			auto model = DirectX::XMMatrixScaling(y, y, 1.f);
			renderer->drawQuad(vPos, model, texture, sprite.getX1(), sprite.getX2(), sprite.getY1(), sprite.getY2(), defaultTint, Engine::getZIndex(SpriteLayer::UNDER_NOTE_EFFECT, 0, y));
		}
	}

	void ScorePreviewWindow::drawHoldTicks(const ScoreContext &context, Renderer *renderer)
	{
		if (noteSkins.getItemIndex(NoteSkinItem::Notes) == -1)
			return;
		double scaled_tm = accumulateScaledDuration(context.currentTick, TICKS_PER_BEAT, context.score.tempoChanges, context.score.hiSpeedChanges);
		const float notesHeight = Engine::getNoteHeight() * 1.3f;
		const float w = notesHeight / scaledAspectRatio;
		const float noteTop = 1. + notesHeight, noteBottom = 1. - notesHeight;
		const Texture& texture = getNoteTexture();

		for (auto& tick : context.scorePreviewDrawData.drawingHoldTicks)
		{
			if (scaled_tm < tick.visualTime.min || scaled_tm > tick.visualTime.max)
				continue;
			int sprIndex = getNoteSpriteIndex(context.score.notes.at(tick.refID));
			if (!isArrayIndexInBounds(sprIndex, texture.sprites))
				continue;
			const Sprite& sprite = texture.sprites[sprIndex];
			size_t transIndex = static_cast<size_t>(SpriteType::HoldTick);
			if (!isArrayIndexInBounds(transIndex, ResourceManager::spriteTransforms))
				return;
			const SpriteTransform& transform = ResourceManager::spriteTransforms[transIndex];
			float y = Engine::approach(tick.visualTime.min, tick.visualTime.max, scaled_tm);
			const float tickCenter = tick.center * (config.pvMirrorScore ? -1 : 1);
			
			auto vPos = transform.apply(Engine::quadvPos(
				tickCenter - w, tickCenter + w,
				noteTop, noteBottom
			));
			auto model = DirectX::XMMatrixScaling(y, y, 1.f);
			int zIndex = Engine::getZIndex(SpriteLayer::DIAMOND, tickCenter, y);
			renderer->drawQuad(vPos, model, texture, sprite.getX1(), sprite.getX2(), sprite.getY1(), sprite.getY2(), defaultTint, zIndex);
		}
	}

	void ScorePreviewWindow::drawHoldCurves(const ScoreContext& context, Renderer* renderer)
	{
		const float total_tm = accumulateDuration(context.scorePreviewDrawData.maxTicks, TICKS_PER_BEAT, context.score.tempoChanges);
		const double current_tm = accumulateDuration(context.currentTick, TICKS_PER_BEAT, context.score.tempoChanges);
		const double current_stm = accumulateScaledDuration(context.currentTick, TICKS_PER_BEAT, context.score.tempoChanges, context.score.hiSpeedChanges);
		const float mirror = config.pvMirrorScore ? -1 : 1;
		const auto& drawData = context.scorePreviewDrawData;

		for (auto& segment : drawData.drawingHoldSegments)
		{
			const double visible_stm = current_stm + segment.visibleDuration;
			if ((std::min(segment.headTime, segment.tailTime) > visible_stm && segment.startTime > current_tm) || current_tm >= segment.endTime)
				continue;

			const Note& holdEnd = context.score.notes.at(segment.endID);
			const Note& holdStart = context.score.notes.at(holdEnd.parentID);
			float holdStartCenter = Engine::getNoteCenter(holdStart) * mirror;
			bool isHoldActivated = current_tm >= segment.activeTime;
			bool isSegmentActivated = current_tm >= segment.startTime;

			int textureID = noteSkins.getItemIndex(segment.isGuide ? NoteSkinItem::TouchLine : NoteSkinItem::LongNote);
			if (textureID == -1)
				continue;
			const Texture& texture = ResourceManager::textures[textureID];
			const int sprIndex = (!holdStart.critical ? 1 : 3);
			if (!isArrayIndexInBounds(sprIndex, texture.sprites))
				continue;
			const Sprite& segmentSprite = texture.sprites[sprIndex];

			double segmentHead_stm = std::min(segment.headTime, segment.tailTime);
			double segmentTail_stm = std::max(segment.headTime, segment.tailTime);
			// Clamp the segment to be within the visible stage
			double segmentStart_stm = std::max(segmentHead_stm, current_stm);
			double segmentEnd_stm = std::min(segmentTail_stm, visible_stm);
			double segmentStartProgress, segmentEndProgress, holdStartProgress, holdEndProgress;

			if (!isSegmentActivated)
			{
				segmentStartProgress = 0;
				segmentEndProgress = unlerpD(segmentHead_stm, segmentTail_stm, segmentEnd_stm);
			}
			else
			{
				segmentStartProgress = unlerpD(segment.startTime, segment.endTime, current_tm);
				segmentEndProgress = lerpD(segmentStartProgress, 1.0, unlerpD(current_stm, segmentTail_stm, segmentEnd_stm));
			}

			const int steps = (segment.ease == EaseType::Linear ? 10 : 15)
				+ static_cast<int>(std::log(std::max((segmentEnd_stm - segmentStart_stm) / segment.visibleDuration, 4.5399e-5)) + 0.5); // Reduce steps if the segment is relatively small
			const auto ease = getEaseFunction(segment.ease);
			float startLeft = segment.headLeft;
			float startRight = segment.headRight;
			float endLeft = segment.tailLeft;
			float endRight = segment.tailRight;

			if (isSegmentActivated && context.score.holdNotes.at(holdStart.ID).startType == HoldNoteType::Normal)
			{
				float l = ease(startLeft, endLeft, segmentStartProgress), r = ease(startRight, endRight, segmentStartProgress);
				drawNoteBase(renderer, holdStart, l, r, 1, segment.activeTime / total_tm);
				if (holdStart.friction)
					drawTraceDiamond(renderer, holdStart, l, r, 1);
			}

			if (config.pvMirrorScore)
			{
				std::swap(startLeft *= -1, startRight *= -1);
				std::swap(endLeft *= -1, endRight *= -1);
			}

			if (segment.isGuide)
			{
				const HoldNote& hold = context.score.holdNotes.at(holdStart.ID);
				// We'll assume guide don't have HoldStepType::Skip
				double totalJoints = 1 + hold.steps.size();
				double headProgress = segment.tailStepIndex / totalJoints;
				double tailProgress = (segment.tailStepIndex + 1) / totalJoints;

				if (!isSegmentActivated)
				{
					holdStartProgress = headProgress;
					holdEndProgress = lerpD(headProgress, tailProgress, unlerpD(segmentHead_stm, segmentTail_stm, segmentEnd_stm));
				}
				else
				{
					holdStartProgress = lerpD(headProgress, tailProgress, unlerp(segment.startTime, segment.endTime, current_tm));
					holdEndProgress = lerpD(holdStartProgress, tailProgress, unlerpD(current_stm, segment.tailTime, segmentEnd_stm));
				}
			}

			double from_percentage = 0;
			double stepStart_stm = segmentStart_stm;
			double stepTop = Engine::approach(stepStart_stm - segment.visibleDuration, stepStart_stm, current_stm);
			double stepStartProgress = segmentStartProgress;

			auto model = DirectX::XMMatrixIdentity();
			float alpha = segment.isGuide ? config.pvGuideAlpha : config.pvHoldAlpha;
			int zIndex = Engine::getZIndex(segment.isGuide ? SpriteLayer::GUIDE_PATH : SpriteLayer::HOLD_PATH, holdStartCenter, segment.activeTime / total_tm);

			for (int i = 0; i < steps; i++)
			{
				double to_percentage = double(i + 1) / steps;
				double stepEnd_stm = lerpD(segmentStart_stm, segmentEnd_stm, to_percentage);
				double stepBottom = Engine::approach(stepEnd_stm - segment.visibleDuration, stepEnd_stm, current_stm);
				double stepEndProgress = lerpD(segmentStartProgress, segmentEndProgress, to_percentage);

				float stepStartLeft = ease(startLeft, endLeft, stepStartProgress);
				float   stepEndLeft = ease(startLeft, endLeft, stepEndProgress);
				float stepStartRight = ease(startRight, endRight, stepStartProgress);
				float   stepEndRight = ease(startRight, endRight, stepEndProgress);

				auto vPos = Engine::perspectiveQuadvPos(stepStartLeft, stepEndLeft, stepStartRight, stepEndRight, stepTop, stepBottom);

				float spr_x1, spr_x2, spr_y1, spr_y2;
				if (segment.isGuide)
				{
					spr_x1 = segmentSprite.getX1() + GUIDE_XCUTOFF;
					spr_x2 = segmentSprite.getX2() - GUIDE_XCUTOFF;
					spr_y1 = lerp(segmentSprite.getY2() - GUIDE_Y_BOTTOM_CUTOFF, segmentSprite.getY1() + GUIDE_Y_TOP_CUTOFF, lerpD(holdStartProgress, holdEndProgress, from_percentage));
					spr_y2 = lerp(segmentSprite.getY2() - GUIDE_Y_BOTTOM_CUTOFF, segmentSprite.getY1() + GUIDE_Y_TOP_CUTOFF, lerpD(holdStartProgress, holdEndProgress, to_percentage));
				}
				else
				{
					spr_x1 = segmentSprite.getX1() + HOLD_XCUTOFF;
					spr_x2 = segmentSprite.getX2() - HOLD_XCUTOFF;
					spr_y1 = segmentSprite.getY1();
					spr_y2 = segmentSprite.getY2();
				}

				if (config.pvHoldAnimation && isHoldActivated && isArrayIndexInBounds(sprIndex - 1, texture.sprites))
				{
					const Sprite& activeSprite = texture.sprites[sprIndex - 1];
					const int norm2ActiveOffset = activeSprite.getY1() - segmentSprite.getY1();
					double delta_tm = current_tm - segment.activeTime;
					float normalAplha = (std::cos(delta_tm * NUM_PI * 2) + 2) / 3.;

					renderer->drawQuad(vPos, model, texture, spr_x1, spr_x2, spr_y1, spr_y2, defaultTint.scaleAlpha(alpha * normalAplha), zIndex);
					renderer->drawQuad(vPos, model, texture, spr_x1, spr_x2, spr_y1 + norm2ActiveOffset, spr_y2 + norm2ActiveOffset, defaultTint.scaleAlpha(alpha * (1.f - normalAplha)), zIndex);
				}
				else
					renderer->drawQuad(vPos, model, texture, spr_x1, spr_x2, spr_y1, spr_y2, defaultTint.scaleAlpha(alpha), zIndex);

				from_percentage = to_percentage;
				stepStart_stm = stepEnd_stm;
				stepTop = stepBottom;
				stepStartProgress = stepEndProgress;
			}
		}
	}

	void ScorePreviewWindow::drawNoteBase(Renderer* renderer, const Note& note, float noteLeft, float noteRight, float y, float zScalar)
	{
		if (noteSkins.getItemIndex(NoteSkinItem::Notes) == -1)
			return;

		const Texture& texture = getNoteTexture();
		const int sprIndex = getNoteSpriteIndex(note);
		if (!isArrayIndexInBounds(sprIndex, texture.sprites))
			return;
		const Sprite& sprite = texture.sprites[sprIndex];

		size_t transIndex = static_cast<size_t>(SpriteType::NoteMiddle);
		if (!isArrayIndexInBounds(transIndex, ResourceManager::spriteTransforms))
			return;
		const SpriteTransform& mTransform = ResourceManager::spriteTransforms[transIndex];

		transIndex = static_cast<size_t>(SpriteType::NoteLeft);
		if (!isArrayIndexInBounds(transIndex, ResourceManager::spriteTransforms))
			return;
		const SpriteTransform& lTransform = ResourceManager::spriteTransforms[transIndex];

		transIndex = static_cast<size_t>(SpriteType::NoteRight);
		if (!isArrayIndexInBounds(transIndex, ResourceManager::spriteTransforms))
			return;
		const SpriteTransform& rTransform = ResourceManager::spriteTransforms[transIndex];

		const float noteHeight = Engine::getNoteHeight();
		const float noteTop = 1. - noteHeight, noteBottom = 1. + noteHeight;
		if (config.pvMirrorScore)
			std::swap(noteLeft *= -1, noteRight *= -1);
		int zIndex = Engine::getZIndex(
			!note.friction ? SpriteLayer::BASE_NOTE : SpriteLayer::TICK_NOTE,
			noteLeft + (noteRight - noteLeft) / 2.f, y * zScalar
		);

		auto model = DirectX::XMMatrixScaling(y, y, 1.f);
		std::array<DirectX::XMFLOAT4, 4> vPos;
		// Middle
		vPos = mTransform.apply(Engine::perspectiveQuadvPos(noteLeft + 0.25f, noteRight - 0.3f, noteTop, noteBottom));
		renderer->drawQuad(vPos, model, texture,
			sprite.getX1() + NOTE_SIDE_WIDTH, sprite.getX2() - NOTE_SIDE_WIDTH, sprite.getY1(), sprite.getY2(),
			defaultTint, zIndex
		);

		// Left slice
		vPos = lTransform.apply(Engine::perspectiveQuadvPos(noteLeft, noteLeft + 0.25f, noteTop, noteBottom));
		renderer->drawQuad(vPos, model, texture,
			sprite.getX1() + NOTE_SIDE_PAD, sprite.getX1() + NOTE_SIDE_WIDTH, sprite.getY1(), sprite.getY2(),
			defaultTint, zIndex
		);
		
		// Right slice
		vPos = rTransform.apply(Engine::perspectiveQuadvPos(noteRight - 0.3, noteRight, noteTop, noteBottom));
		renderer->drawQuad(vPos, model, texture,
			sprite.getX2() - NOTE_SIDE_WIDTH, sprite.getX2() - NOTE_SIDE_PAD, sprite.getY1(), sprite.getY2(),
			defaultTint, zIndex
		);
	}

	void ScorePreviewWindow::drawTraceDiamond(Renderer *renderer, const Note &note, float noteLeft, float noteRight, float y)
	{
		if (noteSkins.getItemIndex(NoteSkinItem::Notes) == -1)
			return;
			
		const Texture& texture = getNoteTexture();
		int frictionSprIndex = getFrictionSpriteIndex(note);
		if (!isArrayIndexInBounds(frictionSprIndex, texture.sprites))
			return;
		const Sprite& frictionSpr = texture.sprites[frictionSprIndex];
		size_t transIndex = static_cast<size_t>(SpriteType::TraceDiamond);
		if (!isArrayIndexInBounds(transIndex, ResourceManager::spriteTransforms))
			return;
		const SpriteTransform& transform = ResourceManager::spriteTransforms[transIndex];

		const float w = Engine::getNoteHeight() / scaledAspectRatio;
		const float noteTop = 1. + Engine::getNoteHeight(), noteBottom = 1. - Engine::getNoteHeight();
		if (config.pvMirrorScore)
			std::swap(noteLeft *= -1, noteRight *= -1);
		const float noteCenter = noteLeft + (noteRight - noteLeft) / 2;
		int zIndex = Engine::getZIndex(SpriteLayer::DIAMOND, noteCenter, y);

		auto vPos = transform.apply(Engine::quadvPos(
			noteCenter - w,
			noteCenter + w,
			noteTop, noteBottom)
		);
		auto model = DirectX::XMMatrixScaling(y, y, 1.f);
		
		renderer->drawQuad(vPos, model, texture, frictionSpr.getX1(), frictionSpr.getX2(), frictionSpr.getY1(), frictionSpr.getY2(), defaultTint, zIndex);
	}

	void ScorePreviewWindow::drawFlickArrow(Renderer *renderer, const Note &note, float y, double time)
	{
		if (noteSkins.getItemIndex(NoteSkinItem::Notes) == -1)
			return;

		const Texture& texture = getNoteTexture();
		const int sprIndex = getFlickArrowSpriteIndex(note);
		if (!isArrayIndexInBounds(sprIndex, texture.sprites))
			return;
		const Sprite& arrowSprite = texture.sprites[sprIndex];
		size_t flickTransformIdx = std::clamp(note.width, 1, MAX_FLICK_SPRITES) - 1 + static_cast<int>((note.flick == FlickType::Left || note.flick == FlickType::Right) ? SpriteType::FlickArrowLeft : SpriteType::FlickArrowUp);
		if (!isArrayIndexInBounds(flickTransformIdx, ResourceManager::spriteTransforms))
			return;
		const SpriteTransform& transform = ResourceManager::spriteTransforms[flickTransformIdx];

		const int mirror = config.pvMirrorScore ? -1 : 1;
		const int flickDirection = mirror * (note.flick == FlickType::Left ? -1 : (note.flick == FlickType::Right ? 1 : 0));
		const float center = Engine::getNoteCenter(note) * mirror;
		const float w = std::clamp(note.width, 0, MAX_FLICK_SPRITES) * (note.flick == FlickType::Right ? -1 : 1) * mirror / 4.f;
		
		auto vPos = transform.apply(
			Engine::quadvPos(
				center - w,
				center + w,
				1, 1 - 2 * std::abs(w) * scaledAspectRatio
			)
		);
		int zIndex = Engine::getZIndex(SpriteLayer::FLICK_ARROW, center, y);
		
		if (config.pvFlickAnimation)
		{
			// Wrap the phase so arrows before chart time 0 (for example during the MP4 intro lead-in) animate in the correct direction and fade out.
			double t = std::fmod(time, 0.5) / 0.5;
			if (t < 0.0)
				t += 1.0;
			const auto cubicEaseIn = [](double t) { return t * t * t; };
			auto animationVector = DirectX::XMVectorScale(DirectX::XMVectorSet(flickDirection, -2 * scaledAspectRatio, 0.f, 0.f), t);
			auto model = DirectX::XMMatrixTranslationFromVector(animationVector) * DirectX::XMMatrixScaling(y, y, 1.f);
			
			renderer->drawQuad(vPos, model, texture,
				arrowSprite.getX1(), arrowSprite.getX2(), arrowSprite.getY1(), arrowSprite.getY2(),
				defaultTint.scaleAlpha(1 - cubicEaseIn(t)), zIndex
			);
		}
		else
		{
			auto model = DirectX::XMMatrixScaling(y, y, 1.f);

			renderer->drawQuad(vPos, model, texture,
				arrowSprite.getX1(), arrowSprite.getX2(), arrowSprite.getY1(), arrowSprite.getY2(),
				defaultTint, zIndex
			);
		}
	}

	void ScorePreviewWindow::updateToolbar(ScoreEditorTimeline &timeline, ScoreContext &context)
	{
		static float lastHoveredTime = -1;
		constexpr float MAX_NO_HOVER_TIME = 1.5f;
		static float toolBarWidth = UI::btnNormal.x * 4;
		if (!config.pvDrawToolbar)
			return;
		ImGuiIO io = ImGui::GetIO();
		ImGuiStyle& style = ImGui::GetStyle();
		const ImVec2 previewSize = ImGui::GetContentRegionAvail() - ImVec2{ this->getScrollbarWidth(), 0.0f };
		const float previewUiScale = std::max(0.0f, std::min(previewSize.x / 1920.0f, previewSize.y / 1080.0f));
		const float lifeHudBottom = config.pvV1Hud ? (V1_LIFE_Y + V1_LIFE_HEIGHT) : (HUD_LIFE_Y + HUD_LIFE_HEIGHT);
		const float toolbarHudAvoidanceY = config.pvDrawLifeHud ? (lifeHudBottom + PREVIEW_TOOLBAR_HUD_PADDING) * previewUiScale : 0.0f;
		ImGui::SetNextWindowPos(ImGui::GetWindowPos() + ImVec2{
			ImGui::GetContentRegionAvail().x - style.WindowPadding.x * 4 - toolBarWidth,
			style.WindowPadding.y * 5 + toolbarHudAvoidanceY
		});
		ImGui::SetNextWindowSizeConstraints({48, 0}, {120, FLT_MAX}, NULL);
		float childBgAlpha = std::clamp(easeInCubic(unlerp(MAX_NO_HOVER_TIME, 0, lastHoveredTime)), 0.25f, 1.f);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 5.f);
		
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetColorU32(ImGuiCol_WindowBg, childBgAlpha));
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{ 0.0f, 0.0f, 0.0f, 0.0f });
		
		ImGui::Begin("###preview_toolbar", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_ChildWindow);
		toolBarWidth = ImGui::GetWindowWidth();
		float centeredXBtn = toolBarWidth / 2 - UI::btnNormal.x / 2;
		if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
			lastHoveredTime = 0;
		else
			lastHoveredTime = std::min(io.DeltaTime + lastHoveredTime, MAX_NO_HOVER_TIME);

		ImGui::SetCursorPosX(centeredXBtn);
		if (UI::transparentButton(ICON_FA_ANGLE_DOUBLE_UP, UI::btnNormal, true, context.currentTick < context.scorePreviewDrawData.maxTicks + TICKS_PER_BEAT))
		{
			if (timeline.isPlaying()) timeline.setPlaying(context, false);
			context.currentTick = timeline.roundTickDown(context.currentTick, timeline.getDivision()) + (TICKS_PER_BEAT / (timeline.getDivision() / 4));
		}

		ImGui::SetCursorPosX(centeredXBtn);
		if (UI::transparentButton(ICON_FA_ANGLE_UP, UI::btnNormal, true, context.currentTick < context.scorePreviewDrawData.maxTicks + TICKS_PER_BEAT))
		{
			if (timeline.isPlaying()) timeline.setPlaying(context, false);
			context.currentTick++;
		}

		ImGui::SetCursorPosX(centeredXBtn);
		if (UI::transparentButton(ICON_FA_STOP, UI::btnNormal, false))
			timeline.stop(context);

		ImGui::SetCursorPosX(centeredXBtn);
		if (UI::transparentButton(timeline.isPlaying() ? ICON_FA_PAUSE : ICON_FA_PLAY, UI::btnNormal))
			timeline.setPlaying(context, !timeline.isPlaying());

		ImGui::SetCursorPosX(centeredXBtn);
		if (UI::transparentButton(ICON_FA_ANGLE_DOWN, UI::btnNormal, true, context.currentTick > 0))
		{
			if (timeline.isPlaying()) timeline.setPlaying(context, false);
			context.currentTick--;
		}

		ImGui::SetCursorPosX(centeredXBtn);
		if (UI::transparentButton(ICON_FA_ANGLE_DOUBLE_DOWN, UI::btnNormal, true, context.currentTick > 0))
		{
			if (timeline.isPlaying()) timeline.setPlaying(context, false);
			context.currentTick = std::max(timeline.roundTickDown(context.currentTick, timeline.getDivision()) - (TICKS_PER_BEAT / (timeline.getDivision() / 4)), 0);
		}

		ImGui::SetCursorPosX(centeredXBtn);
		if (UI::transparentButton(isFullWindow() ? ICON_FA_COMPRESS : ICON_FA_EXPAND))
			fullWindow = !isFullWindow();

		ImGui::SetCursorPosX(centeredXBtn);
		if (UI::transparentButton(ICON_FA_FILE_VIDEO, UI::btnNormal, false, isMp4ExportAvailable() && !isMp4Exporting()))
			openMp4ExportDialog(context, timeline);
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip("%s", getString("export_mp4"));

		ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal);

		ImGui::SetCursorPosX(centeredXBtn);
		if (UI::transparentButton(ICON_FA_MINUS, UI::btnNormal, false, timeline.getPlaybackSpeed() > 0.25f))
			timeline.setPlaybackSpeed(context, timeline.getPlaybackSpeed() - 0.25f);

		const float playbackStrWidth = ImGui::CalcTextSize("0000%").x;
		ImGui::SetCursorPosX(toolBarWidth / 2 - playbackStrWidth / 2);
		UI::transparentButton(IO::formatString("%.0f%%", timeline.getPlaybackSpeed() * 100).c_str(), ImVec2{playbackStrWidth, UI::btnNormal.y }, false, false);

		ImGui::SetCursorPosX(centeredXBtn);
		if (UI::transparentButton(ICON_FA_PLUS, UI::btnNormal, false, timeline.getPlaybackSpeed() < 1.0f))
			timeline.setPlaybackSpeed(context, timeline.getPlaybackSpeed() + 0.25f);

		ImGui::SeparatorEx(ImGuiSeparatorFlags_Horizontal);

		float currentTm = accumulateDuration(context.currentTick, TICKS_PER_BEAT, context.score.tempoChanges);
		double currentScaledTm = accumulateScaledDuration(context.currentTick, TICKS_PER_BEAT, context.score.tempoChanges, context.score.hiSpeedChanges);
		int currentMeasure = accumulateMeasures(context.currentTick, TICKS_PER_BEAT, context.score.timeSignatures);
		const TimeSignature& ts = context.score.timeSignatures[findTimeSignature(currentMeasure, context.score.timeSignatures)];
		const Tempo& tempo = getTempoAt(context.currentTick, context.score.tempoChanges);
		int hiSpeedIdx = findHighSpeedChange(context.currentTick, context.score.hiSpeedChanges);
		float speed = (hiSpeedIdx == -1 ? 1.0f : context.score.hiSpeedChanges[hiSpeedIdx].speed);
		int seVolumeIdx = findSEVolumeChange(context.currentTick, context.score.seVolumeChanges);
		float seVolume = (seVolumeIdx == -1 ? 1.0f : context.score.seVolumeChanges[seVolumeIdx].volume);

		char rhythmString[256];
		snprintf(rhythmString, sizeof(rhythmString), "%02d:%02d:%02d|%.2fs|%d/%d|%g BPM|%sx|SE %s",
			static_cast<int>(currentTm / 60), static_cast<int>(std::fmod(currentTm, 60.f)), static_cast<int>(std::fmod(currentTm * 100, 100.f)),
			currentScaledTm,
			ts.numerator, ts.denominator,
			tempo.bpm,
			IO::formatFixedFloatTrimmed(speed).c_str(),
			IO::formatFixedFloatTrimmed(seVolume).c_str()
		);
		char* str = strtok(rhythmString, "|");
		ImGui::SetCursorPosX(toolBarWidth / 2 - ImGui::CalcTextSize(str).x / 2);
		ImGui::Text(str);
		for (auto&& col : {feverColor, timeColor, tempoColor, speedColor, seVolumeColor})
		{
			str = strtok(NULL, "|");
			ImGui::SetCursorPosX(toolBarWidth / 2 - ImGui::CalcTextSize(str).x / 2);
			ImGui::TextColored(ImColor(col), str);
		}
		ImGui::EndChild();
		ImGui::PopStyleColor(2);
		ImGui::PopStyleVar();
	}

	float ScorePreviewWindow::getScrollbarWidth() const
	{
		ImGuiStyle& style = ImGui::GetStyle();
		return style.ScrollbarSize + 4;
	}

    void ScorePreviewWindow::updateScrollbar(ScoreEditorTimeline &timeline, ScoreContext &context) const
	{
		constexpr float scrollpadY = 30.f;
		ImGuiIO& io = ImGui::GetIO();
		ImGuiStyle& style = ImGui::GetStyle();
		ImVec2 contentSize = ImGui::GetWindowContentRegionMax();
		ImVec2 cursorBegPos = ImGui::GetCursorStartPos();
		ImVec2 scrollbarSize = { getScrollbarWidth(), contentSize.y - cursorBegPos.y };
		
		ImGui::SetCursorPos(cursorBegPos + ImVec2{ contentSize.x - scrollbarSize.x - style.WindowPadding.x / 2, 0 });
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_ScrollbarBg));
		ImGui::BeginChild("###scrollbar", scrollbarSize, false, ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar);
		ImGui::PopStyleColor();

		ImVec2 scrollContentSize = ImGui::GetContentRegionAvail();
		ImVec2 scrollMaxSize = ImGui::GetWindowContentRegionMax();
		int maxTicks = std::max(context.scorePreviewDrawData.maxTicks, 1);
		float scrollRatio = std::min(Engine::getNoteDuration(config.pvNoteSpeed) / accumulateDuration(context.scorePreviewDrawData.maxTicks, TICKS_PER_BEAT, context.score.tempoChanges), 1.f);
		float progress = 1.f - std::min(float(context.currentTick) / maxTicks, 1.f);
		float handleHeight = std::max(20.f, scrollContentSize.y * scrollRatio);
		
		bool scrollbarActive = false;
		ImGui::BeginDisabled(timeline.isPlaying());
		ImGui::SetCursorPos(ImGui::GetCursorStartPos());
		ImGui::InvisibleButton("##scroll_bg", contentSize, ImGuiButtonFlags_NoNavFocus);
		scrollbarActive |= ImGui::IsItemActive();

		ImVec2 handleSize = {style.ScrollbarSize, handleHeight};
		ImVec2 handlePos = {scrollMaxSize.x / 2 - handleSize.x / 2, lerp(0, scrollMaxSize.y - handleHeight, progress)};
		ImVec2 absHandlePos = ImGui::GetWindowPos() + handlePos;

		ImGui::SetCursorPos(handlePos);
		ImGui::InvisibleButton("##scroll_handle", handleSize);
		scrollbarActive |= ImGui::IsItemActive();

		ImGuiCol_ handleColBase = scrollbarActive ? ImGuiCol_ScrollbarGrabActive : ImGui::IsItemHovered() ? ImGuiCol_ScrollbarGrabHovered : ImGuiCol_ScrollbarGrab;
		
		ImGui::RenderFrame(absHandlePos, absHandlePos + ImGui::GetItemRectSize(), ImGui::GetColorU32(handleColBase), true, 3.f);
		ImGui::EndDisabled();

		if (scrollbarActive)
		{
			float absScrollStart = ImGui::GetWindowPos().y + handleSize.y / 2;
			float absScrollEnd = ImGui::GetWindowPos().y + scrollMaxSize.y - handleSize.y / 2;
			float mouseProgress = 1.f - std::clamp(unlerp(absScrollStart, absScrollEnd, io.MousePos.y), 0.f, 1.f);
			context.currentTick = std::round(lerp(0, maxTicks, mouseProgress));	
		}
		
		ImGui::EndChild();
	}
}
