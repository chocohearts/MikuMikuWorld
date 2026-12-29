#pragma once
#include "PjskMoeApi.h"
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace MikuMikuWorld
{
	class ScoreEditor;

	class PjskMoeWindow
	{
	public:
		PjskMoeWindow() = default;
		~PjskMoeWindow();

		PjskMoeWindow(const PjskMoeWindow&) = delete;
		PjskMoeWindow& operator=(const PjskMoeWindow&) = delete;

		void update(ScoreEditor& editor);
		void focus() { focusRequested = true; }
		bool consumeFocusRequest();
		bool consumeFocusTimeline();

	private:
		struct LoadResult
		{
			bool ok{};
			PjskMoe::ServerData data;
			std::string error;
		};

		void startLoad();
		void pollLoad();
		void startImport(const std::string& server, const PjskMoe::MusicInfo& music, const PjskMoe::VocalInfo* vocal);
		void pollImport(ScoreEditor& editor);
		void drawDetails(ScoreEditor& editor, const std::string& server, const PjskMoe::ServerData& data);

		int serverIndex{ 0 };
		int lastServerIndex{ -1 };
		std::string searchText;
		int selectedMusicId{ -1 };
		std::string selectedDifficulty;
		int selectedVocalId{ -1 };
		bool scrollToSelected{ false };

		std::map<std::string, PjskMoe::ServerData> serverCache;
		std::map<std::string, std::string> serverErrors;
		bool loading{ false };
		std::string loadingServer;
		std::future<LoadResult> loadFuture;

		bool importing{ false };
		std::shared_ptr<PjskMoe::ImportProgress> importProgress;
		std::future<PjskMoe::ImportResult> importFuture;

		std::string statusMessage;
		bool statusIsError{ false };
		std::vector<std::string> statusWarnings;

		bool focusRequested{ false };
		bool focusTimeline{ false };
	};
}
