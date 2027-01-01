#pragma once
#include "NotesPreset.h"
#include "ScoreEditorTimeline.h"
#include "Stopwatch.h"
#include "InputBinding.h"
#include "Rendering/Texture.h"
#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace MikuMikuWorld
{
	enum class DialogResult : uint8_t
	{
		None,
		Ok,
		Cancel,
		Yes,
		No,
		Retry
	};

	class ScorePropertiesWindow
	{
	public:
		std::string pendingLoadMusicFilename{};
		bool isPendingLoadMusic{ false };
		bool isLoadingMusic{ false };
		bool isLoadingJacket{ false };
		void update(ScoreContext& context);

	private:
		std::string loadingText = "Loading...";
		std::array<uint8_t, 5> scoreStatsImages { 3, 0, 1, 2, 4 };

		void statsTableRow(const char* lbl, size_t row);
	};

	class ScoreOptionsWindow
	{
	public:
		void update(ScoreContext& context, EditArgs& edit, TimelineMode currentMode);
	};

	class PresetsWindow
	{
	private:
		ImGuiTextFilter presetFilter{};
		ImGuiListClipper listClipper{};
		std::string presetName{};
		std::string presetDesc{};
		std::vector<int> filterMatchPresets;
		bool dialogOpen{false};
		bool loadingPresets{ false };

		DialogResult updateCreationDialog();
		void memoizeFilterMatches(const std::vector<NotesPreset>& items);

	public:
		void update(ScoreContext& context, PresetManager& presetManager, bool* p_open = nullptr);
		inline void openCreatePresetDialog() { dialogOpen = true; }

		void notifyPresetsLoading();
		void notifyPresetsLoaded(const PresetManager& presetManager);
	};

	class DebugWindow
	{
	public:
		void update(ScoreContext& context, ScoreEditorTimeline& timeline);
	};

	class SettingsWindow
	{
	private:
		struct SkillBrowserLoadResult
		{
			bool ok{ false };
			std::vector<std::string> names;
			std::string error;
		};

		struct SkillDownloadTask
		{
			std::string name;
			std::future<void> future;
		};

		struct SkillThumbnailTexture
		{
			std::unique_ptr<Texture> texture;
			uint64_t lastUsed{};
			uint64_t lastUsedFrame{};
		};

		Stopwatch inputTimer;
		const int inputTimeoutSeconds = 5;
		bool listeningForInput = false;
		int editBindingIndex = -1;
		int selectedBindingIndex = 0;
		ImGuiListClipper keyConfigListClipper;

		// Card thumbnail browser (thumbnail/chara folder on pjsk.moe), used by skill tag and Multi Live player cards
		bool skillBrowserOpen = false;
		int skillBrowserPlayerSlot = -1;
		int skillBrowserServerIndex = 0;
		int skillBrowserRequestServer = 0;
		bool skillBrowserLoading = false;
		std::string skillBrowserSearch;
		std::map<int, std::vector<std::string>> skillBrowserCache;
		std::map<int, std::string> skillBrowserErrors;
		std::future<SkillBrowserLoadResult> skillBrowserLoadFuture;
		std::vector<SkillDownloadTask> skillDownloadTasks;
		std::vector<std::pair<int, std::string>> skillDownloadQueue;
		std::set<std::string> skillDownloadQueued;
		std::set<std::string> skillDownloadFailed;
		std::map<std::string, SkillThumbnailTexture> skillBrowserTextures;
		uint64_t skillTextureClock = 0;
		uint64_t skillTextureFrame = 0;

		void updateKeyConfig(MultiInputBinding* bindings[], int count);
		void setEffectsProfile(int profile);
		void openSkillCardBrowser(int playerSlot = -1);
		void startSkillBrowserLoad(int server);
		void pollSkillBrowserLoad();
		void updateSkillDownloads();
		void queueSkillThumbnailDownload(int server, const std::string& name);
		Texture* getSkillBrowserTexture(const std::string& path);
		void drawSkillTagSettings();
		void drawAutoLiveSettings();
		void drawMultiLiveSettings();
		void drawSkillCardBrowser();

	public:
		bool open = false;
		bool isBackgroundChangePending = false;
		bool isEffectProfileChangePending = false;
		DialogResult update(ScoreContext& context);
	};

	class RecentFileNotFoundDialog
	{
	public:
		std::string removeFilename;
		size_t removeIndex{ 0 };
		bool open{ false };

		DialogResult update();
		inline void close() { ImGui::CloseCurrentPopup(); }
	};

	class UnsavedChangesDialog
	{
	public:
		bool open = false;
		inline void close() { ImGui::CloseCurrentPopup(); open = false; }

		DialogResult update();
	};

	class AboutDialog
	{
	public:
		bool open = false;
		DialogResult update();
	};
}