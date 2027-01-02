#pragma once
#include "UI.h"
#include "Math.h"
#include "InputBinding.h"

namespace MikuMikuWorld
{
	constexpr const char* APP_CONFIG_FILENAME = "app_config.json";

	struct InputConfiguration
	{
		MultiInputBinding togglePlayback = { "toggle_playback", {ImGuiKey_Space, ImGuiMod_None} };
		MultiInputBinding stop = { "stop", {ImGuiKey_Backspace} };
		MultiInputBinding decreaseNoteSize = { "decrease_note_size", {} };
		MultiInputBinding increaseNoteSize = { "increase_note_size", {} };
		MultiInputBinding shrinkDown = { "shrink_down", {} };
		MultiInputBinding shrinkUp = { "shrink_up", {} };
		MultiInputBinding connectHolds = { "connect_holds", {} };
		MultiInputBinding splitHold = { "split_hold", {} };
		MultiInputBinding openHelp = { "help", {ImGuiKey_F1} };
		MultiInputBinding openSettings = { "settings", {ImGuiKey_Comma, ImGuiMod_Ctrl} };
		MultiInputBinding deleteSelection = { "delete", {ImGuiKey_Delete} };
		MultiInputBinding copySelection = { "copy", {ImGuiKey_C, ImGuiMod_Ctrl} };
		MultiInputBinding cutSelection = { "cut", {ImGuiKey_X, ImGuiMod_Ctrl} };
		MultiInputBinding paste = { "paste", {ImGuiKey_V, ImGuiMod_Ctrl} };
		MultiInputBinding flipPaste = { "flip_paste", {ImGuiKey_V, ImGuiMod_Ctrl | ImGuiMod_Shift} };
		MultiInputBinding flip = { "flip", {ImGuiKey_F, ImGuiMod_Ctrl} };
		MultiInputBinding cancelPaste = { "cancel_paste", {ImGuiKey_Escape} };
		MultiInputBinding previousTick = { "previous_tick", {ImGuiKey_DownArrow} };
		MultiInputBinding nextTick = { "next_tick", {ImGuiKey_UpArrow} };
		MultiInputBinding create = { "new_chart", {ImGuiKey_N, ImGuiMod_Ctrl} };
		MultiInputBinding open = { "open", {ImGuiKey_O, ImGuiMod_Ctrl} };
		MultiInputBinding save = { "save", {ImGuiKey_S, ImGuiMod_Ctrl} };
		MultiInputBinding saveAs = { "save_as", {ImGuiKey_S, ImGuiMod_Ctrl | ImGuiMod_Shift} };
		MultiInputBinding exportScore = { "export", {ImGuiKey_E, ImGuiMod_Ctrl} };
		MultiInputBinding selectAll = { "select_all", {ImGuiKey_A, ImGuiMod_Ctrl} };
		MultiInputBinding undo = { "undo", {ImGuiKey_Z, ImGuiMod_Ctrl} };
		MultiInputBinding redo = { "redo", {ImGuiKey_Y, ImGuiMod_Ctrl} };
		MultiInputBinding zoomOut = { "zoom_out", {} };
		MultiInputBinding zoomIn = { "zoom_in", {} };

		MultiInputBinding timelineSelect = { "timeline_select", {ImGuiKey_1}, {ImGuiKey_Keypad1} };
		MultiInputBinding timelineTap = { "timeline_tap", {ImGuiKey_2}, {ImGuiKey_Keypad2} };
		MultiInputBinding timelineHold = { "timeline_hold", {ImGuiKey_3}, {ImGuiKey_Keypad3} };
		MultiInputBinding timelineHoldMid = { "timeline_hold_step", {ImGuiKey_4}, {ImGuiKey_Keypad4} };
		MultiInputBinding timelineFlick = { "timeline_flick", {ImGuiKey_5}, {ImGuiKey_Keypad5} };
		MultiInputBinding timelineCritical = { "timeline_critical", {ImGuiKey_6}, {ImGuiKey_Keypad6} };
		MultiInputBinding timelineFriction = { "timeline_trace", {ImGuiKey_7}, {ImGuiKey_Keypad7} };
		MultiInputBinding timelineGuide = { "timeline_guide", {} };
		MultiInputBinding timelineBpm = { "timeline_bpm", {ImGuiKey_8}, {ImGuiKey_Keypad8} };
		MultiInputBinding timelineTimeSignature = { "timeline_time_signature", {ImGuiKey_9}, {ImGuiKey_Keypad9} };
		MultiInputBinding timelineHiSpeed = { "timeline_hi_speed", {ImGuiKey_0}, {ImGuiKey_Keypad0} };
		MultiInputBinding timelineSEVolume = { "timeline_se_volume", {} };
		MultiInputBinding timelineJudgeType = { "timeline_judge_type", {} };
		
		MultiInputBinding insertSkill = { "insert_skill", {ImGuiKey_1, ImGuiMod_Alt} };
		MultiInputBinding insertFever = { "insert_fever", {} };

		MultiInputBinding togglePreviewFullWindow = { "fullscreen_preview", {ImGuiKey_F5} };
		MultiInputBinding toggleFullscreen = { "fullscreen", {ImGuiKey_F11} };
	};

	constexpr size_t maxRecentFilesEntries = 10;

	inline std::vector<std::string> getDefaultSkillThumbnails()
	{
		return {
			"res021_no016_after_training.png",
			"res021_no016_normal.png",
			"res021_no028_normal.png",
			"res021_no045_normal.png",
			"res021_no052_after_training.png"
		};
	}

	constexpr int multiPlayerCardCount = 5;

	// An empty name uses the bundled playerN.png card for that slot.
	inline std::vector<std::string> getDefaultPlayerThumbnails()
	{
		return std::vector<std::string>(multiPlayerCardCount);
	}

	struct ApplicationConfiguration
	{
		std::string version;

		// session state
		Vector2 windowPos;
		Vector2 windowSize;
		bool maximized;
		bool fullScreen;
		bool vsync;
		bool showFPS;
		int accentColor;
		Color userColor;
		BaseTheme baseTheme;
		float uiFontSize;
		std::string language;
		int division;
		float zoom;

		// editor panels
		bool panelNotesTimeline;
		bool panelScorePreview;
		bool panelPjskMoe;
		bool panelChartProperties;
		bool panelOptions;
		bool panelPresets;
		bool panelIssues;

		// settings
		int timelineWidth;
		int notesHeight;
		bool matchTimelineSizeToScreen;
		bool matchNotesSizeToTimeline;
		float laneOpacity;
		float backgroundBrightness;
		bool drawBackground;
		std::string backgroundImage;
		bool useSmoothScrolling;
		float smoothScrollingTime;
		float cursorPositionThreshold;
		float scrollSpeedNormal;
		float scrollSpeedShift;
		bool returnToLastSelectedTickOnPause;
		bool followCursorInPlayback;
		bool drawWaveform;
		bool hideStepOutlinesInPlayback;
		bool stopAtEnd;
		float masterVolume;
		float bgmVolume;
		float seVolume;
		bool uiSounds;
		bool timelineSounds;
		int seProfileIndex;
		std::string seCustomFolder;
		bool debugEnabled;
		bool pvMirrorScore;
		bool pvFlickAnimation;
		bool pvSimultaneousLine;
		bool pvHoldAnimation;
		float pvNoteSpeed;
		float pvHoldAlpha;
		float pvGuideAlpha;
		float pvStageCover;
		float pvStageOpacity;
		float pvBackgroundBrightness;
		bool pvMusicVideoSpanFullWidth;
		bool pvMusicVideoLine;
		int pvEffectsProfile;
		int notesSkin;
		bool pvDrawToolbar;
		bool pvDrawScoreHud;
		bool pvDrawLifeHud;
		bool pvDrawCombo;
		bool pvDrawPerfect;
		int pvJudgeType;
		int pvLiveMode;
		int pvFeverType;
		int pvPlayerPosition;
		std::vector<std::string> pvPlayerThumbnails;
		bool pvDrawSkillTag;
		int pvSkillEffect;
		int pvSkillLevel;
		std::vector<std::string> pvSkillThumbnails;
		bool pvDrawAutoLive;
		int pvAutoLiveText;

		// MP4 export
		int mp4AspectRatio;
		int mp4Resolution;
		float mp4CustomRatioWidth;
		float mp4CustomRatioHeight;
		int mp4Fps;
		bool mp4IncludeIntro;
		bool mp4ShowDesigner;
		std::string mp4DesignerTag;
		bool mp4IncludeAllPerfect;
		bool mp4IncludeWatermark;
		int mp4Encoder;
		int mp4EncoderSpeed;
		int mp4Quality;
		int mp4AudioBitRate;

		InputConfiguration input;

		std::vector<std::string> recentFiles;

		ApplicationConfiguration();

		void read(const std::string& filename);
		void write(const std::string& filename);
		void restoreDefault();
	};

	extern ApplicationConfiguration config;

	static MultiInputBinding* bindings[] =
	{
		&config.input.create,
		&config.input.open,
		&config.input.save,
		&config.input.saveAs,
		&config.input.exportScore,
		&config.input.undo,
		&config.input.redo,

		&config.input.cutSelection,
		&config.input.copySelection,
		&config.input.paste,
		&config.input.flipPaste,
		&config.input.flip,
		&config.input.cancelPaste,
		&config.input.deleteSelection,
		&config.input.shrinkDown,
		&config.input.shrinkUp,
		&config.input.connectHolds,
		&config.input.splitHold,
		&config.input.selectAll,

		&config.input.togglePlayback,
		&config.input.stop,
		&config.input.previousTick,
		&config.input.nextTick,
		&config.input.decreaseNoteSize,
		&config.input.increaseNoteSize,
		&config.input.zoomOut,
		&config.input.zoomIn,

		&config.input.timelineSelect,
		&config.input.timelineTap,
		&config.input.timelineHold,
		&config.input.timelineHoldMid,
		&config.input.timelineFlick,
		&config.input.timelineCritical,
		&config.input.timelineFriction,
		&config.input.timelineGuide,
		&config.input.timelineBpm,
		&config.input.timelineTimeSignature,
		&config.input.timelineHiSpeed,
		&config.input.timelineSEVolume,
		&config.input.timelineJudgeType,
		
		&config.input.insertSkill,
		&config.input.insertFever,

		&config.input.openHelp,
		&config.input.openSettings,
		&config.input.togglePreviewFullWindow,
		&config.input.toggleFullscreen
	};

	static_assert(sizeof(InputConfiguration) / sizeof(MultiInputBinding) == (sizeof(bindings) / sizeof(MultiInputBinding*)),
		"Too many or too few items in MikuMikuWorld::bindings");
}
