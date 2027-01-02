#include "ApplicationConfiguration.h"
#include "IO.h"
#include "JsonIO.h"
#include "Constants.h"
#include <filesystem>
#include <fstream>

using namespace nlohmann;

namespace MikuMikuWorld
{
	ApplicationConfiguration config{};
	constexpr const char* CONFIG_VERSION{ "1.21.0" };

	ApplicationConfiguration::ApplicationConfiguration() : version{ CONFIG_VERSION }
	{
		recentFiles.reserve(maxRecentFilesEntries);
		restoreDefault();
	}

	void ApplicationConfiguration::read(const std::string& filename)
	{
#ifdef _WIN32
		std::wstring wFilename = IO::mbToWideStr(filename);
		if (!std::filesystem::exists(wFilename))
			return;

		std::ifstream configFile(wFilename);
#else
		if (!std::filesystem::exists(filename))
			return;

		std::ifstream configFile(filename);
#endif
		json config;
		configFile >> config;
		configFile.close();

		version = jsonIO::tryGetValue<std::string>(config, "version", "1.0");
		language = jsonIO::tryGetValue<std::string>(config, "language", "en-us");
		debugEnabled = jsonIO::tryGetValue<bool>(config, "debug", false);

		if (jsonIO::keyExists(config, "window"))
		{
			const json& window = config["window"];
			maximized = jsonIO::tryGetValue<bool>(window, "maximized", false);
			vsync = jsonIO::tryGetValue<bool>(window, "vsync", true);
			showFPS = jsonIO::tryGetValue<bool>(window, "show_fps", false);
			fullScreen = jsonIO::tryGetValue<bool>(window, "fullscreen", false);

			windowPos = jsonIO::tryGetValue(window, "position", Vector2{});
			if (windowPos.x <= 0) windowPos.x = 150;
			if (windowPos.y <= 0) windowPos.y = 100;

			windowSize = jsonIO::tryGetValue(window, "size", Vector2{});
			if (windowSize.x <= 0 || windowSize.y <= 0)
			{
				windowSize.x = 1000;
				windowSize.y = 800;
			}
		}

		if (jsonIO::keyExists(config, "panels"))
		{
			const json& panels = config["panels"];
			panelNotesTimeline = jsonIO::tryGetValue<bool>(panels, "notes_timeline", true);
			panelScorePreview = jsonIO::tryGetValue<bool>(panels, "score_preview", true);
			panelPjskMoe = jsonIO::tryGetValue<bool>(panels, "pjsk_moe", true);
			panelChartProperties = jsonIO::tryGetValue<bool>(panels, "chart_properties", true);
			panelOptions = jsonIO::tryGetValue<bool>(panels, "options", true);
			panelPresets = jsonIO::tryGetValue<bool>(panels, "presets", true);
			panelIssues = jsonIO::tryGetValue<bool>(panels, "issues", true);
		}

		if (jsonIO::keyExists(config, "timeline"))
		{
			auto& timeline = config["timeline"];
			timelineWidth = std::clamp(jsonIO::tryGetValue<int>(timeline, "lane_width", 26), MIN_LANE_WIDTH, MAX_LANE_WIDTH);
			notesHeight = std::clamp(jsonIO::tryGetValue<int>(timeline, "notes_height", 26), MIN_NOTES_HEIGHT, MAX_NOTES_HEIGHT);
			matchTimelineSizeToScreen = jsonIO::tryGetValue<bool>(timeline, "match_timeline_size_to_window", false);
			matchNotesSizeToTimeline = jsonIO::tryGetValue<bool>(timeline, "match_notes_size_to_timeline", true);

			division = jsonIO::tryGetValue<int>(timeline, "division", 8);
			zoom = jsonIO::tryGetValue<float>(timeline, "zoom", 2.0f);
			laneOpacity = jsonIO::tryGetValue<float>(timeline, "lane_opacity", 0.6f);
			backgroundBrightness = jsonIO::tryGetValue<float>(timeline, "background_brightness", 0.8f);
			drawBackground = jsonIO::tryGetValue<bool>(timeline, "draw_background", true);
			backgroundImage = jsonIO::tryGetValue<std::string>(timeline, "background_image", "");

			useSmoothScrolling = jsonIO::tryGetValue<bool>(timeline, "smooth_scrolling_enable", true);
			smoothScrollingTime = jsonIO::tryGetValue<float>(timeline, "smooth_scrolling_time", 48.0f);
			scrollSpeedNormal = jsonIO::tryGetValue<float>(timeline, "scroll_speed_normal", 2.0f);
			scrollSpeedShift = jsonIO::tryGetValue<float>(timeline, "scroll_speed_fast", 5.0f);

			hideStepOutlinesInPlayback = jsonIO::tryGetValue<bool>(timeline, "hide_step_outlines_in_playback", true);
			drawWaveform = jsonIO::tryGetValue<bool>(timeline, "draw_waveform", true);
			returnToLastSelectedTickOnPause = jsonIO::tryGetValue<bool>(timeline, "return_to_last_tick_on_pause", false);
			cursorPositionThreshold = jsonIO::tryGetValue<float>(timeline, "cursor_position_threshold", 0.5f);
			stopAtEnd = jsonIO::tryGetValue<bool>(timeline, "stop_at_end", true);
		}

		if (jsonIO::keyExists(config, "preview"))
		{
			auto& previewObj = config["preview"];
			notesSkin = jsonIO::tryGetValue<int>(previewObj, "notes_skin", 0);
			pvMirrorScore = jsonIO::tryGetValue<bool>(previewObj, "mirror", false);
			pvFlickAnimation = jsonIO::tryGetValue<bool>(previewObj, "marker_animation", true);
			pvHoldAnimation = jsonIO::tryGetValue<bool>(previewObj, "hold_animation", true);
			pvSimultaneousLine = jsonIO::tryGetValue<bool>(previewObj, "simultaneous_line", true);
			pvNoteSpeed = jsonIO::tryGetValue<float>(previewObj, "note_speed", 10.5f);
			pvHoldAlpha = jsonIO::tryGetValue<float>(previewObj, "hold_alpha", 1.f);
			pvGuideAlpha = jsonIO::tryGetValue<float>(previewObj, "guide_alpha", 0.6f);
			pvStageCover = jsonIO::tryGetValue<float>(previewObj, "stage_cover", 0.f);
			pvStageOpacity = jsonIO::tryGetValue<float>(previewObj, "stage_opacity", 1.f);
			pvBackgroundBrightness = jsonIO::tryGetValue<float>(previewObj, "background_brightness", 1.f);
			pvMusicVideoSpanFullWidth = jsonIO::tryGetValue<bool>(previewObj, "music_video_span_full_width", false);
			pvMusicVideoLine = jsonIO::tryGetValue<bool>(previewObj, "music_video_line", true);
			pvEffectsProfile = jsonIO::tryGetValue<int>(previewObj, "effects_profile", 0);
			pvDrawToolbar = jsonIO::tryGetValue<bool>(previewObj, "draw_toolbar", true);
			const bool drawHud = jsonIO::tryGetValue<bool>(previewObj, "draw_hud", true);
			pvDrawScoreHud = jsonIO::tryGetValue<bool>(previewObj, "draw_score_hud", drawHud);
			pvDrawLifeHud = jsonIO::tryGetValue<bool>(previewObj, "draw_life_hud", drawHud);
			pvDrawCombo = jsonIO::tryGetValue<bool>(previewObj, "draw_combo", true);
			pvDrawPerfect = jsonIO::tryGetValue<bool>(previewObj, "draw_perfect", true);
			pvJudgeType = std::clamp(jsonIO::tryGetValue<int>(previewObj, "judge_type", 0), 0, 5);
			pvLiveMode = std::clamp(jsonIO::tryGetValue<int>(previewObj, "live_mode", 0), 0, 1);
			pvFeverType = std::clamp(jsonIO::tryGetValue<int>(previewObj, "fever_type", 0), 0, 1);
			pvPlayerPosition = std::clamp(jsonIO::tryGetValue<int>(previewObj, "player_position", 1), 1, multiPlayerCardCount);
			pvPlayerThumbnails = getDefaultPlayerThumbnails();
			if (jsonIO::keyExists(previewObj, "player_thumbnails") && previewObj["player_thumbnails"].is_array())
			{
				const auto& thumbnails = previewObj["player_thumbnails"];
				for (size_t i = 0; i < pvPlayerThumbnails.size() && i < thumbnails.size(); ++i)
				{
					if (thumbnails[i].is_string())
						pvPlayerThumbnails[i] = thumbnails[i].get<std::string>();
				}
			}
			pvDrawSkillTag = jsonIO::tryGetValue<bool>(previewObj, "draw_skill_tag", true);
			pvSkillEffect = std::clamp(jsonIO::tryGetValue<int>(previewObj, "skill_effect", 0), 0, 2);
			pvSkillLevel = std::clamp(jsonIO::tryGetValue<int>(previewObj, "skill_level", 4), 1, 4);
			pvDrawAutoLive = jsonIO::tryGetValue<bool>(previewObj, "draw_auto_live", true);
			pvAutoLiveText = std::clamp(jsonIO::tryGetValue<int>(previewObj, "auto_live_text", 0), 0, 1);
			if (jsonIO::keyExists(previewObj, "skill_thumbnails") && previewObj["skill_thumbnails"].is_array())
			{
				pvSkillThumbnails.clear();
				for (const auto& thumbnail : previewObj["skill_thumbnails"])
				{
					if (thumbnail.is_string())
						pvSkillThumbnails.push_back(thumbnail.get<std::string>());
				}
			}
		}

		if (jsonIO::keyExists(config, "mp4_export"))
		{
			auto& mp4 = config["mp4_export"];
			mp4AspectRatio = std::clamp(jsonIO::tryGetValue<int>(mp4, "aspect_ratio", 0), 0, 3);
			mp4Resolution = std::clamp(jsonIO::tryGetValue<int>(mp4, "resolution", 1), 0, 3);
			mp4CustomRatioWidth = std::clamp(jsonIO::tryGetValue<float>(mp4, "custom_ratio_width", 16.f), 0.1f, 100.f);
			mp4CustomRatioHeight = std::clamp(jsonIO::tryGetValue<float>(mp4, "custom_ratio_height", 10.f), 0.1f, 100.f);
			mp4Fps = jsonIO::tryGetValue<int>(mp4, "fps", 60);
			if (mp4Fps != 30 && mp4Fps != 60 && mp4Fps != 120)
				mp4Fps = 60;
			mp4IncludeIntro = jsonIO::tryGetValue<bool>(mp4, "include_intro", true);
			mp4ShowDesigner = jsonIO::tryGetValue<bool>(mp4, "show_designer", true);
			mp4DesignerTag = jsonIO::tryGetValue<std::string>(mp4, "designer_tag", "\xE8\xAD\x9C");
			if (mp4DesignerTag.empty())
				mp4DesignerTag = "\xE8\xAD\x9C";
			mp4IncludeAllPerfect = jsonIO::tryGetValue<bool>(mp4, "include_all_perfect", true);
			mp4IncludeWatermark = jsonIO::tryGetValue<bool>(mp4, "include_watermark", true);
			mp4Encoder = std::clamp(jsonIO::tryGetValue<int>(mp4, "encoder", 0), 0, 5);
			mp4EncoderSpeed = std::clamp(jsonIO::tryGetValue<int>(mp4, "encoder_speed", 3), 0, 6);
			mp4Quality = std::clamp(jsonIO::tryGetValue<int>(mp4, "quality", 16), 0, 51);
			mp4AudioBitRate = jsonIO::tryGetValue<int>(mp4, "audio_bitrate", 192);
			if (mp4AudioBitRate != 128 && mp4AudioBitRate != 192 && mp4AudioBitRate != 256 && mp4AudioBitRate != 320)
				mp4AudioBitRate = 192;
		}

		if (jsonIO::keyExists(config, "theme"))
		{
			accentColor = jsonIO::tryGetValue<int>(config["theme"], "accent_color", 1);
			userColor = jsonIO::tryGetValue(config["theme"], "user_color", Color{});
			baseTheme = (BaseTheme)jsonIO::tryGetValue<int>(config["theme"], "base_theme", 0);
			uiFontSize = std::clamp(jsonIO::tryGetValue<float>(config["theme"], "ui_font_size", DEFAULT_UI_FONT_SIZE), MIN_UI_FONT_SIZE, MAX_UI_FONT_SIZE);
		}

		if (jsonIO::keyExists(config, "audio"))
		{
			seProfileIndex = std::max(0, jsonIO::tryGetValue<int>(config["audio"], "se_profile", 0));
			seCustomFolder = jsonIO::tryGetValue<std::string>(config["audio"], "se_custom_folder", "");
			masterVolume	= std::clamp(jsonIO::tryGetValue<float>(config["audio"], "master_volume", 1.0f), 0.0f, 1.0f);
			bgmVolume		= std::clamp(jsonIO::tryGetValue<float>(config["audio"], "bgm_volume", 1.0f), 0.0f, 1.0f);
			seVolume		= std::clamp(jsonIO::tryGetValue<float>(config["audio"], "se_volume", 1.0f), 0.0f, 1.0f);
			uiSounds		= jsonIO::tryGetValue<bool>(config["audio"], "ui_sounds", true);
			timelineSounds = jsonIO::tryGetValue<bool>(config["audio"], "timeline_sounds", true);
		}

		if (jsonIO::keyExists(config, "input") && jsonIO::keyExists(config["input"], "bindings"))
		{
			for (auto& [key, value] : config["input"]["bindings"].items())
			{
				for (int i = 0; i < sizeof(bindings) / sizeof(MultiInputBinding*); ++i)
				{
					if (bindings[i]->name == key)
					{
						bindings[i]->clear();

						int keysCount = std::min(value.size(), bindings[i]->bindings.size());
						for (int k = 0; k < keysCount; ++k)
							bindings[i]->addBinding(FromSerializedString(value[k]));
					}
				}
			}
		}

		if (jsonIO::arrayHasData(config, "recent_files"))
		{
			const json& recentFilesJson = config["recent_files"];
			const size_t count = std::min(recentFilesJson.size(), maxRecentFilesEntries);
			recentFiles.insert(recentFiles.end(), recentFilesJson.begin(), recentFilesJson.begin() + count);
		}
	}

	void ApplicationConfiguration::write(const std::string& filename)
	{
		json config;

		// update to latest version
		config["version"] = CONFIG_VERSION;
		config["language"] = language;
		config["debug"] = debugEnabled;
		config["window"]["position"] = {
			{"x", windowPos.x},
			{"y", windowPos.y}
		};

		config["window"]["size"] = {
			{"x", windowSize.x},
			{"y", windowSize.y}
		};

		config["window"]["maximized"] = maximized;
		config["window"]["vsync"] = vsync;
		config["window"]["show_fps"] = showFPS;
		config["window"]["fullscreen"] = fullScreen;

		config["panels"] = {
			{"notes_timeline", panelNotesTimeline},
			{"score_preview", panelScorePreview},
			{"pjsk_moe", panelPjskMoe},
			{"chart_properties", panelChartProperties},
			{"options", panelOptions},
			{"presets", panelPresets},
			{"issues", panelIssues}
		};

		config["timeline"] = {
			{"lane_width", timelineWidth},
			{"notes_height", notesHeight},
			{"match_timeline_size_to_window", matchTimelineSizeToScreen},
			{"match_notes_size_to_timeline", matchNotesSizeToTimeline},
			{"division", division},
			{"zoom", zoom},
			{"lane_opacity", laneOpacity},
			{"background_brightness", backgroundBrightness},
			{"draw_background", drawBackground},
			{"background_image", backgroundImage},
			{"smooth_scrolling_enable", useSmoothScrolling},
			{"smooth_scrolling_time", smoothScrollingTime},
			{"scroll_speed_normal", scrollSpeedNormal},
			{"scroll_speed_fast", scrollSpeedShift},
			{"hide_step_outlines_in_playback", hideStepOutlinesInPlayback},
			{"draw_waveform", drawWaveform},
			{"return_to_last_tick_on_pause", returnToLastSelectedTickOnPause},
			{"cursor_position_threshold", cursorPositionThreshold},
			{"stop_at_end", stopAtEnd}
		};

		config["preview"] = {
			{"notes_skin", notesSkin},
			{"mirror", pvMirrorScore},
			{"marker_animation", pvFlickAnimation},
			{"hold_animation", pvHoldAnimation},
			{"simultaneous_line", pvSimultaneousLine},
			{"note_speed", pvNoteSpeed},
			{"hold_alpha", pvHoldAlpha},
			{"guide_alpha", pvGuideAlpha},
			{"stage_cover", pvStageCover},
			{"stage_opacity", pvStageOpacity},
			{"background_brightness", pvBackgroundBrightness},
			{"music_video_span_full_width", pvMusicVideoSpanFullWidth},
			{"music_video_line", pvMusicVideoLine},
			{"effects_profile", pvEffectsProfile},
			{"draw_toolbar", pvDrawToolbar},
			{"draw_score_hud", pvDrawScoreHud},
			{"draw_life_hud", pvDrawLifeHud},
			{"draw_combo", pvDrawCombo},
			{"draw_perfect", pvDrawPerfect},
			{"judge_type", pvJudgeType},
			{"live_mode", pvLiveMode},
			{"fever_type", pvFeverType},
			{"player_position", pvPlayerPosition},
			{"player_thumbnails", pvPlayerThumbnails},
			{"draw_skill_tag", pvDrawSkillTag},
			{"skill_effect", pvSkillEffect},
			{"skill_level", pvSkillLevel},
			{"skill_thumbnails", pvSkillThumbnails},
			{"draw_auto_live", pvDrawAutoLive},
			{"auto_live_text", pvAutoLiveText}
		};

		config["mp4_export"] = {
			{"aspect_ratio", mp4AspectRatio},
			{"resolution", mp4Resolution},
			{"custom_ratio_width", mp4CustomRatioWidth},
			{"custom_ratio_height", mp4CustomRatioHeight},
			{"fps", mp4Fps},
			{"include_intro", mp4IncludeIntro},
			{"show_designer", mp4ShowDesigner},
			{"designer_tag", mp4DesignerTag},
			{"include_all_perfect", mp4IncludeAllPerfect},
			{"include_watermark", mp4IncludeWatermark},
			{"encoder", mp4Encoder},
			{"encoder_speed", mp4EncoderSpeed},
			{"quality", mp4Quality},
			{"audio_bitrate", mp4AudioBitRate}
		};

		config["theme"] = {
			{"accent_color", accentColor},
			{"user_color",
				{
					{"r", userColor.r},
					{"g", userColor.g},
					{"b", userColor.b},
					{"a", userColor.a}
				}
			},
			{ "base_theme", static_cast<int>(baseTheme) },
			{ "ui_font_size", uiFontSize }
		};

		config["audio"] = {
			{"se_profile", seProfileIndex},
			{"se_custom_folder", seCustomFolder},
			{"master_volume", masterVolume},
			{"bgm_volume", bgmVolume},
			{"se_volume", seVolume},
			{"ui_sounds", uiSounds},
			{"timeline_sounds", timelineSounds}
		};

		json keyBindings;
		for (const auto& binding : bindings)
		{
			json keys;
			for (int k = 0; k < binding->getCount(); ++k)
			{
				if (binding->bindings[k].keyCode != ImGuiKey_None)
					keys.push_back(ToSerializedString(binding->bindings[k]));
			}

			keyBindings[binding->name] = keys;
		}

		config["input"] = {
			{"bindings", keyBindings}
		};

		config["recent_files"] = recentFiles;

#ifdef _WIN32
		std::wstring wFilename = IO::mbToWideStr(filename);
		std::ofstream configFile(wFilename);
#else
		std::ofstream configFile(filename);
#endif
		configFile << std::setw(4) << config;
		configFile.flush();
		configFile.close();
	}

	void ApplicationConfiguration::restoreDefault()
	{
		windowPos = Vector2(150, 100);
		windowSize = Vector2(1100, 800);
		fullScreen = false;
		maximized = false;
		vsync = true;
		showFPS = false;
		accentColor = 1;
		baseTheme = BaseTheme::DARK;
		uiFontSize = DEFAULT_UI_FONT_SIZE;
		userColor = Color(0.2f, 0.2f, 0.2f, 1.0f);
		language = "en-us";

		panelNotesTimeline = true;
		panelScorePreview = true;
		panelPjskMoe = true;
		panelChartProperties = true;
		panelOptions = true;
		panelPresets = true;
		panelIssues = true;

		timelineWidth = 26;
		notesHeight = 26;
		matchNotesSizeToTimeline = true;
		division = 8;
		zoom = 2.0f;
		laneOpacity = 0.6f;
		backgroundBrightness = 0.8f;
		drawBackground = true;
		backgroundImage = "";
		useSmoothScrolling = true;
		smoothScrollingTime = 48.0f;
		scrollSpeedNormal = 2.0f;
		scrollSpeedShift = 5.0f;
		cursorPositionThreshold = 0.5;
		drawWaveform = true;
		followCursorInPlayback = true;
		returnToLastSelectedTickOnPause = false;
		hideStepOutlinesInPlayback = true;
		stopAtEnd = true;

		pvMirrorScore = false;
		pvFlickAnimation = true;
		pvSimultaneousLine = true;
		pvHoldAnimation = true;
		pvNoteSpeed = 10.5f;
		pvHoldAlpha = 1.f;
		pvGuideAlpha = 0.6f;
		pvStageCover = 0.f;
		pvStageOpacity = 1.f;
		pvBackgroundBrightness = 1.f;
		pvMusicVideoSpanFullWidth = false;
		pvMusicVideoLine = true;
		pvEffectsProfile = 0;
		notesSkin = 0;
		pvDrawToolbar = true;
		pvDrawScoreHud = true;
		pvDrawLifeHud = true;
		pvDrawCombo = true;
		pvDrawPerfect = true;
		pvJudgeType = 0;
		pvLiveMode = 0;
		pvFeverType = 0;
		pvPlayerPosition = 1;
		pvPlayerThumbnails = getDefaultPlayerThumbnails();
		pvDrawSkillTag = true;
		pvSkillEffect = 0;
		pvSkillLevel = 4;
		pvSkillThumbnails = getDefaultSkillThumbnails();
		pvDrawAutoLive = true;
		pvAutoLiveText = 0;

		mp4AspectRatio = 0;
		mp4Resolution = 1;
		mp4CustomRatioWidth = 16.f;
		mp4CustomRatioHeight = 10.f;
		mp4Fps = 60;
		mp4IncludeIntro = true;
		mp4ShowDesigner = true;
		mp4DesignerTag = "\xE8\xAD\x9C";
		mp4IncludeAllPerfect = true;
		mp4IncludeWatermark = true;
		mp4Encoder = 0;
		mp4EncoderSpeed = 3;
		mp4Quality = 16;
		mp4AudioBitRate = 192;

		seProfileIndex = 0;
		seCustomFolder = "";
		masterVolume = 1.0f;
		bgmVolume = 1.0f;
		seVolume = 1.0f;
		uiSounds = true;
		timelineSounds = true;

		debugEnabled = false;
	}
}
