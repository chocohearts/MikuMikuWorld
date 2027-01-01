#pragma once
#include "ScoreEditorWindows.h"
#include "ScorePreview.h"
#include "ScoreSerializeWindow.h"
#include "PjskMoeWindow.h"
#include "ScoreIssuesWindow.h"
#include "DebugEffectView.h"
#include <future>

namespace MikuMikuWorld
{
	class ScoreEditor
	{
	private:
		ScoreContext context{};
		EditArgs edit{};
		std::unique_ptr<Renderer> renderer;
		PresetManager presetManager;

		ScoreEditorTimeline timeline{};
		ScorePreviewWindow preview{};
		ScorePropertiesWindow propertiesWindow{};
		ScoreOptionsWindow optionsWindow{};
		PresetsWindow presetsWindow{};
		DebugWindow debugWindow{};
		SettingsWindow settingsWindow{};
		RecentFileNotFoundDialog recentFileNotFoundDialog{};
		AboutDialog aboutDialog{};
		ScoreSerializeWindow serializeWindow;
		PjskMoeWindow pjskMoeWindow{};
		ScoreIssuesWindow issuesWindow{};
		Effect::DebugEffectView debugEffectView{};

		bool showImGuiDemoWindow{false};
		bool focusTimelineOnStartup{true};

		std::future<void> loadMusicFuture{};
		std::future<void> loadPresetsFuture{};
		std::future<void> importPresetFuture{};

		bool save(std::string filename);

	public:
		ScoreEditor();

		void update();

		void reset();
		void open();
		void loadScore(std::string filename);
		void loadMusic(std::string filename);
		void asyncLoadMusic(std::string filename);
		void applyImportedScore(Score score);
		void exportScore();
		bool saveAs();
		bool trySave(std::string);
		size_t updateRecentFilesList(const std::string& entry);

		void drawMenubar();
		void drawToolbar();
		void help();

		void loadPresets();
		void openImportPresetDialog();
		void importPreset(const std::string& path);
		void writeSettings();
		void uninitialize();
		
		inline std::string_view getWorkingFilename() const { return context.workingData.filename; }
		constexpr inline bool isUpToDate() const { return context.upToDate; }

		inline bool isFullScreenPreview() const { return preview.isFullWindow(); }
	};
}