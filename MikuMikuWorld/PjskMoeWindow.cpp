#include "PjskMoeWindow.h"
#include "ScoreEditor.h"
#include "Application.h"
#include "IO.h"
#include "Localization.h"
#include "UI.h"
#include "ImGui/imgui_stdlib.h"
#include <algorithm>
#include <cctype>
#include <chrono>

namespace MikuMikuWorld
{
	namespace
	{
		std::string toLowerCopy(std::string str)
		{
			std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) { return (char)std::tolower(c); });
			return str;
		}

		bool containsNoCase(const std::string& haystack, const std::string& needleLower)
		{
			if (needleLower.empty())
				return true;
			return toLowerCopy(haystack).find(needleLower) != std::string::npos;
		}

		std::string toUpperCopy(std::string str)
		{
			std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) { return (char)std::toupper(c); });
			return str;
		}

		std::string difficultyLabel(const PjskMoe::DifficultyInfo& difficulty)
		{
			return IO::formatString("%s  Lv.%d  (%d notes)", toUpperCopy(difficulty.musicDifficulty).c_str(), difficulty.playLevel, difficulty.totalNoteCount);
		}

		const PjskMoe::DifficultyInfo* findDifficulty(const std::vector<const PjskMoe::DifficultyInfo*>& difficulties, const std::string& name)
		{
			for (const auto* difficulty : difficulties)
			{
				if (difficulty->musicDifficulty == name)
					return difficulty;
			}
			return nullptr;
		}
	}

	PjskMoeWindow::~PjskMoeWindow()
	{
		if (importProgress)
			importProgress->cancel.store(true);
		if (importFuture.valid())
			importFuture.wait();
		if (loadFuture.valid())
			loadFuture.wait();
	}

	bool PjskMoeWindow::consumeFocusRequest()
	{
		const bool value = focusRequested;
		focusRequested = false;
		return value;
	}

	bool PjskMoeWindow::consumeFocusTimeline()
	{
		const bool value = focusTimeline;
		focusTimeline = false;
		return value;
	}

	void PjskMoeWindow::startLoad()
	{
		if (loading)
			return;

		const std::string server = PjskMoe::SERVERS[serverIndex];
		loading = true;
		loadingServer = server;
		loadFuture = std::async(std::launch::async, [server]()
		{
			LoadResult result;
			result.ok = PjskMoe::loadServerData(server, result.data, result.error);
			return result;
		});
	}

	void PjskMoeWindow::pollLoad()
	{
		if (!loadFuture.valid())
			return;
		if (loadFuture.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
			return;

		LoadResult result = loadFuture.get();
		loading = false;

		const std::string server = loadingServer;
		loadingServer.clear();

		if (result.ok)
		{
			serverCache[server] = std::move(result.data);
			serverErrors.erase(server);

			const PjskMoe::ServerData& data = serverCache[server];
			if (server == PjskMoe::SERVERS[serverIndex])
			{
				if (data.musics.empty())
				{
					selectedMusicId = -1;
					selectedDifficulty.clear();
					selectedVocalId = -1;
				}
				else if (!PjskMoe::findMusic(data, selectedMusicId))
				{
					selectedMusicId = data.musics.front().id;
					selectedDifficulty.clear();
					selectedVocalId = -1;
					scrollToSelected = true;
				}
			}
		}
		else
		{
			serverErrors[server] = result.error;
		}
	}

	void PjskMoeWindow::startImport(const std::string& server, const PjskMoe::MusicInfo& music, const PjskMoe::VocalInfo* vocal)
	{
		if (importing)
			return;

		PjskMoe::ImportRequest request;
		request.server = server;
		request.music = music;
		if (vocal)
		{
			request.vocal = *vocal;
			request.hasVocal = true;
		}
		request.difficulty = selectedDifficulty;
		request.outputDir = std::string(Application::getUserDataDir()) + "pjsk_moe/";

		importProgress = std::make_shared<PjskMoe::ImportProgress>();
		importing = true;
		statusMessage.clear();
		statusWarnings.clear();

		const std::shared_ptr<PjskMoe::ImportProgress> progress = importProgress;
		importFuture = std::async(std::launch::async, [request, progress]()
		{
			return PjskMoe::importChart(request, progress);
		});
	}

	void PjskMoeWindow::pollImport(ScoreEditor& editor)
	{
		if (!importFuture.valid())
			return;
		if (importFuture.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
			return;

		PjskMoe::ImportResult result = importFuture.get();
		importing = false;
		importProgress.reset();

		if (result.ok)
		{
			statusMessage = IO::formatString(getString("pjsk_moe_import_success"), result.label.c_str());
			statusIsError = false;
			statusWarnings = std::move(result.warnings);

			editor.applyImportedScore(std::move(result.score));
			focusTimeline = true;
		}
		else
		{
			statusIsError = true;
			statusMessage = result.error == "Cancelled"
				? std::string(getString("pjsk_moe_import_cancelled"))
				: IO::formatString(getString("pjsk_moe_import_failed"), result.error.c_str());
			statusWarnings.clear();
		}
	}

	void PjskMoeWindow::update(ScoreEditor& editor)
	{
		pollLoad();
		pollImport(editor);

		const std::string server = PjskMoe::SERVERS[serverIndex];
		if (serverIndex != lastServerIndex)
		{
			lastServerIndex = serverIndex;
			selectedMusicId = -1;
			selectedDifficulty.clear();
			selectedVocalId = -1;
		}

		if (!serverCache.count(server) && !serverErrors.count(server) && !loading)
			startLoad();

		// Top bar: server, search, refresh
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(getString("pjsk_moe_server"));
		ImGui::SameLine();
		ImGui::SetNextItemWidth(80.0f);
		if (ImGui::BeginCombo("##pjsk_moe_server", PjskMoe::SERVER_LABELS[serverIndex]))
		{
			for (int i = 0; i < PjskMoe::SERVER_COUNT; ++i)
			{
				const bool selected = i == serverIndex;
				if (ImGui::Selectable(PjskMoe::SERVER_LABELS[i], selected) && i != serverIndex)
					serverIndex = i;
				if (selected)
					ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}

		ImGui::SameLine();
		const float refreshWidth = ImGui::CalcTextSize(getString("pjsk_moe_refresh")).x + ImGui::GetStyle().FramePadding.x * 2.0f;
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - refreshWidth - ImGui::GetStyle().ItemSpacing.x);
		ImGui::InputTextWithHint("##pjsk_moe_search", getString("pjsk_moe_search"), &searchText);
		ImGui::SameLine();
		if (ImGui::Button(getString("pjsk_moe_refresh")))
		{
			serverCache.erase(server);
			serverErrors.erase(server);
			statusMessage.clear();
			statusWarnings.clear();
			startLoad();
		}

		const auto errorIt = serverErrors.find(server);
		if (loading)
		{
			ImGui::TextUnformatted(getString("pjsk_moe_loading"));
		}
		else if (errorIt != serverErrors.end())
		{
			ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s: %s", getString("pjsk_moe_load_failed"), errorIt->second.c_str());
		}

		const auto cacheIt = serverCache.find(server);
		if (cacheIt == serverCache.end())
			return;

		PjskMoe::ServerData& data = cacheIt->second;
		if (!PjskMoe::findMusic(data, selectedMusicId))
		{
			selectedMusicId = data.musics.empty() ? -1 : data.musics.front().id;
			selectedDifficulty.clear();
			selectedVocalId = -1;
		}

		// Filter songs by title, artist, lyrics, arrangement or ID
		const std::string needle = toLowerCopy(searchText);
		std::vector<const PjskMoe::MusicInfo*> filtered;
		filtered.reserve(data.musics.size());
		for (const auto& music : data.musics)
		{
			if (needle.empty() ||
				containsNoCase(music.title, needle) ||
				containsNoCase(music.composer, needle) ||
				containsNoCase(music.lyricist, needle) ||
				containsNoCase(music.arranger, needle) ||
				std::to_string(music.id) == needle)
			{
				filtered.push_back(&music);
			}
		}

		const float lineHeight = ImGui::GetTextLineHeightWithSpacing();
		float detailsHeight = lineHeight * 7.0f + 38.0f;
		if (importing && importProgress)
			detailsHeight += lineHeight + 26.0f;
		if (!statusMessage.empty())
			detailsHeight += lineHeight;
		for (size_t i = 0; i < statusWarnings.size() && i < 2; ++i)
			detailsHeight += lineHeight;

		ImGui::BeginChild("##pjsk_moe_list", ImVec2(0.0f, -(detailsHeight + ImGui::GetStyle().ItemSpacing.y)), true);
		if (filtered.empty())
		{
			ImGui::TextUnformatted(getString("pjsk_moe_no_songs"));
		}
		else if (ImGui::BeginTable("##pjsk_moe_table", 4, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 44.0f);
			ImGui::TableSetupColumn(getString("title"), ImGuiTableColumnFlags_WidthStretch, 3.0f);
			ImGui::TableSetupColumn(getString("artist"), ImGuiTableColumnFlags_WidthStretch, 2.0f);
			ImGui::TableSetupColumn(getString("music_video"), ImGuiTableColumnFlags_WidthFixed, 46.0f);
			ImGui::TableHeadersRow();

			ImGuiListClipper clipper;
			clipper.Begin((int)filtered.size());
			while (clipper.Step())
			{
				for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
				{
					const PjskMoe::MusicInfo& music = *filtered[row];
					const std::string idText = IO::formatString("%d", music.id);
					const std::string artistText = music.getArtist();
					const bool selected = music.id == selectedMusicId;

					ImGui::TableNextRow();
					ImGui::TableNextColumn();
					ImGui::PushID(music.id);

					if (scrollToSelected && selected)
					{
						ImGui::SetScrollHereY(0.5f);
						scrollToSelected = false;
					}

					if (ImGui::Selectable(idText.c_str(), selected, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap))
					{
						if (selectedMusicId != music.id)
						{
							selectedMusicId = music.id;
							selectedDifficulty.clear();
							selectedVocalId = -1;
						}
					}

					ImGui::TableSetColumnIndex(1);
					ImGui::TextUnformatted(music.title.c_str());
					ImGui::TableSetColumnIndex(2);
					ImGui::TextUnformatted(artistText.c_str());
					ImGui::TableSetColumnIndex(3);
					ImGui::TextUnformatted(music.hasMusicVideo() ? "2D" : "");
					ImGui::PopID();
				}
			}

			ImGui::EndTable();
		}
		ImGui::EndChild();
		scrollToSelected = false;

		ImGui::BeginChild("##pjsk_moe_details", ImVec2(0.0f, detailsHeight), false);
		drawDetails(editor, server, data);
		ImGui::EndChild();
	}

	void PjskMoeWindow::drawDetails(ScoreEditor& editor, const std::string& server, const PjskMoe::ServerData& data)
	{
		const PjskMoe::MusicInfo* music = PjskMoe::findMusic(data, selectedMusicId);
		if (!music)
		{
			ImGui::TextUnformatted(getString("pjsk_moe_select_song"));
			ImGui::TextDisabled("%s", getString("pjsk_moe_credits"));
			return;
		}

		const std::vector<const PjskMoe::DifficultyInfo*> difficulties = PjskMoe::getDifficulties(data, music->id);
		if (!findDifficulty(difficulties, selectedDifficulty))
		{
			selectedDifficulty.clear();
			if (!difficulties.empty())
			{
				const PjskMoe::DifficultyInfo* pick = findDifficulty(difficulties, "master");
				if (!pick)
					pick = difficulties.back();
				selectedDifficulty = pick->musicDifficulty;
			}
		}

		const float delaySeconds = music->fillerSec;
		const float musicOffsetMs = -delaySeconds * 1000.0f;
		const std::string artistText = music->getArtist();

		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s", music->title.c_str());
		ImGui::PopTextWrapPos();
		ImGui::TextWrapped("%s: %s    %s: %d", getString("artist"), artistText.c_str(), getString("music_id"), music->id);
		ImGui::Text("%s: %.3f s    %s: %.3f ms", getString("pjsk_moe_delay"), delaySeconds, getString("music_offset"), musicOffsetMs);
		if (music->hasMusicVideo())
			ImGui::Text("%s: %.3f ms", getString("music_video_offset"), 0.0f);
		else
			ImGui::TextDisabled("%s: %s", getString("music_video"), getString("none"));

		// Vocal version
		const std::vector<const PjskMoe::VocalInfo*> vocals = PjskMoe::getVocals(data, music->id);
		const PjskMoe::VocalInfo* selectedVocal = PjskMoe::findVocal(data, selectedVocalId);
		if (!selectedVocal || selectedVocal->musicId != music->id)
		{
			selectedVocal = vocals.empty() ? nullptr : vocals.front();
			selectedVocalId = selectedVocal ? selectedVocal->id : -1;
		}

		ImGui::BeginDisabled(vocals.empty());
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(getString("pjsk_moe_vocal"));
		ImGui::SameLine();
		ImGui::SetNextItemWidth(-1.0f);
		const std::string selectedVocalLabel = selectedVocal ? selectedVocal->getLabel() : std::string(getString("none"));
		if (ImGui::BeginCombo("##pjsk_moe_vocal", selectedVocalLabel.c_str()))
		{
			for (const auto* vocal : vocals)
			{
				const bool selected = vocal->id == selectedVocalId;
				const std::string label = vocal->getLabel();
				if (ImGui::Selectable(label.c_str(), selected))
				{
					selectedVocalId = vocal->id;
					selectedVocal = vocal;
				}
				if (selected)
					ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}
		ImGui::EndDisabled();

		// Difficulty and import button
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(getString("pjsk_moe_difficulty"));
		ImGui::SameLine();
		ImGui::SetNextItemWidth(210.0f);
		const PjskMoe::DifficultyInfo* selectedInfo = findDifficulty(difficulties, selectedDifficulty);
		const std::string selectedLabel = selectedInfo ? difficultyLabel(*selectedInfo) : std::string(getString("none"));
		if (ImGui::BeginCombo("##pjsk_moe_difficulty", selectedLabel.c_str()))
		{
			for (const auto* difficulty : difficulties)
			{
				const bool selected = difficulty->musicDifficulty == selectedDifficulty;
				const std::string label = difficultyLabel(*difficulty);
				if (ImGui::Selectable(label.c_str(), selected))
				{
					selectedDifficulty = difficulty->musicDifficulty;
				}
				if (selected)
					ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}

		ImGui::SameLine();
		const bool canImport = !importing && !loading && selectedInfo != nullptr;
		ImGui::BeginDisabled(!canImport);
		if (ImGui::Button(getString("pjsk_moe_import"), ImVec2(150.0f, 0.0f)))
			startImport(server, *music, selectedVocal);
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::TextDisabled("%s", getString("pjsk_moe_credits"));

		if (importing && importProgress)
		{
			static const char* const stageKeys[] = {
				"pjsk_moe_stage_chart",
				"pjsk_moe_stage_music",
				"pjsk_moe_stage_jacket",
				"pjsk_moe_stage_2dmv",
				"pjsk_moe_stage_parse",
			};
			const int stage = std::clamp(importProgress->stage.load(), 0, 4);
			ImGui::TextUnformatted(getString(stageKeys[stage]));

			const uint64_t total = importProgress->total.load();
			const uint64_t downloaded = importProgress->downloaded.load();
			if (total > 0)
			{
				const float fraction = std::clamp((float)((double)downloaded / (double)total), 0.0f, 1.0f);
				const std::string overlay = IO::formatString("%.1f / %.1f MB", (double)downloaded / 1048576.0, (double)total / 1048576.0);
				ImGui::ProgressBar(fraction, ImVec2(-1.0f, 0.0f), overlay.c_str());
			}
			else
			{
				ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), ImVec2(-1.0f, 0.0f), getString("pjsk_moe_downloading"));
			}
		}

		if (!statusMessage.empty())
		{
			const ImVec4 color = statusIsError ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f) : ImVec4(0.45f, 0.9f, 0.45f, 1.0f);
			ImGui::TextColored(color, "%s", statusMessage.c_str());
		}

		for (size_t i = 0; i < statusWarnings.size() && i < 2; ++i)
			ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%s: %s", getString("pjsk_moe_warning"), statusWarnings[i].c_str());
	}
}
