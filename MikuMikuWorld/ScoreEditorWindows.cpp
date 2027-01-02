#include "Application.h"
#include "ScoreEditorWindows.h"
#include "UI.h"
#include "Audio/AudioManager.h"
#include "File.h"
#include "Constants.h"
#include "Utilities.h"
#include "ImGui/imgui_stdlib.h"
#include "ApplicationConfiguration.h"
#include "NoteSkin.h"
#include "ResourceManager.h"
#include "PjskMoeApi.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <utility>

namespace MikuMikuWorld
{
	namespace
	{
		constexpr size_t MAX_SKILL_BROWSER_TEXTURES = 192;

		std::string toLowerCopy(std::string str)
		{
			std::transform(str.begin(), str.end(), str.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
			return str;
		}

		bool containsCaseInsensitive(const std::string& haystack, const std::string& lowerNeedle)
		{
			if (lowerNeedle.empty())
				return true;
			if (haystack.size() < lowerNeedle.size())
				return false;

			for (size_t i = 0; i + lowerNeedle.size() <= haystack.size(); ++i)
			{
				size_t j = 0;
				while (j < lowerNeedle.size() &&
					static_cast<char>(std::tolower(static_cast<unsigned char>(haystack[i + j]))) == lowerNeedle[j])
					++j;
				if (j == lowerNeedle.size())
					return true;
			}
			return false;
		}

		std::string getSkillThumbnailCachePath(const std::string& name)
		{
			return std::string(Application::getUserDataDir()) + "skill_tag/thumbnail/chara/" + name;
		}

		std::string resolveSkillThumbnailPath(const std::string& name)
		{
			if (name.empty())
				return {};
			if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos)
				return IO::File::exists(name) ? name : std::string();

			const std::string cached = getSkillThumbnailCachePath(name);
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

			const std::string cached = getSkillThumbnailCachePath(name);
			if (IO::File::exists(cached))
				return cached;

			const std::string bundled = std::string(Application::getAppDir()) + "res/editor/overlay/skill/profile/" + name;
			if (IO::File::exists(bundled))
				return bundled;

			return {};
		}

		std::string getSkillCardDisplayLabel(const std::string& name)
		{
			std::string label = name;
			if (label.size() > 4 && label.compare(label.size() - 4, 4, ".png") == 0)
				label.erase(label.size() - 4);

			bool afterTraining = false;
			const std::string afterSuffix = "_after_training";
			const std::string normalSuffix = "_normal";
			if (label.size() > afterSuffix.size() &&
				label.compare(label.size() - afterSuffix.size(), afterSuffix.size(), afterSuffix) == 0)
			{
				label.erase(label.size() - afterSuffix.size());
				afterTraining = true;
			}
			else if (label.size() > normalSuffix.size() &&
				label.compare(label.size() - normalSuffix.size(), normalSuffix.size(), normalSuffix) == 0)
			{
				label.erase(label.size() - normalSuffix.size());
			}

			if (label.rfind("res", 0) == 0 && label.size() > 3)
				label.erase(0, 3);
			if (afterTraining)
				label += " (T)";
			if (label.size() > 14)
				label = label.substr(0, 13) + "\xE2\x80\xA6";
			return label;
		}
	}
	void ScorePropertiesWindow::statsTableRow(const char* lbl, size_t row)
	{
		ImGui::TableSetColumnIndex(0);

		int index = ResourceManager::getTexture("note_stats");
		if (isArrayIndexInBounds(index, ResourceManager::textures))
		{
			const Texture& tex = ResourceManager::textures[index];
			if (row < scoreStatsImages.size() && isArrayIndexInBounds(scoreStatsImages[row], tex.sprites))
			{
				const Sprite& spr = tex.sprites[scoreStatsImages[row]];
				ImVec2 uv0{ spr.getX1() / tex.getWidth(), spr.getY1() / tex.getHeight() };
				ImVec2 uv1{ spr.getX2() / tex.getWidth(), spr.getY2() / tex.getHeight() };
				ImGui::Image((ImTextureID)(size_t)tex.getID(), { 20, 20 }, uv0, uv1);
			}
			else
			{
				ImGui::Text(getString(lbl));
			}
		}
		else
		{
			ImGui::Text(getString(lbl));
		}

		ImGui::TableSetColumnIndex(1);
	}

	void ScorePropertiesWindow::update(ScoreContext& context)
	{
		if (UI::collapsingHeader(IO::concat(ICON_FA_ALIGN_LEFT, getString("metadata"), " ").c_str(), ImGuiTreeNodeFlags_DefaultOpen))
		{
			UI::beginPropertyColumns();
			UI::addStringProperty(getString("title"), context.workingData.title);
			UI::addStringProperty(getString("designer"), context.workingData.designer);
			UI::addStringProperty(getString("composer"), context.workingData.composer);
			UI::addStringProperty(getString("arranger"), context.workingData.arranger);
			UI::addStringProperty(getString("lyricist"), context.workingData.lyricist);
			UI::addStringProperty(getString("vocal"), context.workingData.vocal);
			UI::addStringProperty(getString("collaboration_label"), context.workingData.collaborationLabel);
			UI::addSelectStringProperty(getString("difficulty"), context.workingData.difficulty, difficultyNames, arrayLength(difficultyNames));
			UI::addIntProperty(getString("music_id"), context.workingData.musicId);

			std::string jacketFile = context.workingData.jacket.getFilename();

			ImGui::BeginDisabled(isLoadingJacket);
			int result = UI::addFileProperty(getString("jacket"), isLoadingJacket ? loadingText : jacketFile);
			ImGui::EndDisabled();
			
			if (result == 1)
			{
				context.workingData.jacket.load(jacketFile);
			}
			else if (result == 2)
			{
				IO::FileDialog fileDialog{};
				fileDialog.title = "Open Image File";
				fileDialog.filters = { IO::imageFilter, IO::allFilter };
				fileDialog.parentWindowHandle = Application::windowState.windowHandle;

				if (fileDialog.openFile() == IO::FileDialogResult::OK)
					context.workingData.jacket.load(fileDialog.outputFilename);
			}
			 
			context.workingData.jacket.draw();

			std::string musicVideoFile = context.workingData.musicVideo.getFilename();
			int musicVideoResult = UI::addFileProperty(getString("music_video"), musicVideoFile);
			if (musicVideoResult == 1)
			{
				context.workingData.musicVideo.load(musicVideoFile);
				context.upToDate = false;
			}
			else if (musicVideoResult == 2)
			{
				IO::FileDialog fileDialog{};
				fileDialog.title = "Open Video File";
				fileDialog.filters = { IO::videoFilter, IO::allFilter };
				fileDialog.parentWindowHandle = Application::windowState.windowHandle;

				if (fileDialog.openFile() == IO::FileDialogResult::OK)
				{
					context.workingData.musicVideo.load(fileDialog.outputFilename);
					context.upToDate = false;
				}
			}

			float musicVideoOffset = context.workingData.musicVideoOffset;
			UI::addDragFloatProperty(getString("music_video_offset"), musicVideoOffset, "%.3fms");
			if (musicVideoOffset != context.workingData.musicVideoOffset)
			{
				context.workingData.musicVideoOffset = musicVideoOffset;
				context.upToDate = false;
			}

			if (context.workingData.musicVideo.hasLoadFailed())
				ImGui::TextWrapped(getString("music_video_load_failed"));

			UI::endPropertyColumns();
		}

		if (UI::collapsingHeader(IO::concat(ICON_FA_VOLUME_UP, getString("audio"), " ").c_str(), ImGuiTreeNodeFlags_DefaultOpen))
		{
			UI::beginPropertyColumns();
			
			std::string musicFilename = context.workingData.musicFilename;

			ImGui::BeginDisabled(isLoadingMusic);
			int filePickResult = UI::addFileProperty(getString("music_file"), isLoadingMusic ? loadingText : musicFilename);
			ImGui::EndDisabled();

			if (filePickResult == 1 && musicFilename != context.workingData.musicFilename)
			{
				isPendingLoadMusic = true;
				pendingLoadMusicFilename = musicFilename;
			}
			else if (filePickResult == 2)
			{
				IO::FileDialog fileDialog{};
				fileDialog.title = "Open Audio File";
				fileDialog.filters = { IO::audioFilter, IO::allFilter };	
				fileDialog.parentWindowHandle = Application::windowState.windowHandle;

				if (fileDialog.openFile() == IO::FileDialogResult::OK)
				{
					pendingLoadMusicFilename = fileDialog.outputFilename;
					isPendingLoadMusic = true;
				}
			}

			float offset = context.workingData.musicOffset;
			UI::addDragFloatProperty(getString("music_offset"), offset, "%.3fms");
			if (offset != context.workingData.musicOffset)
			{
				context.workingData.musicOffset = offset;
				context.audio.setMusicOffset(context.getTimeAtCurrentTick(), offset);
			}

			// volume controls
			float master = context.audio.getMasterVolume();
			float bgm = context.audio.getMusicVolume();
			float se = context.audio.getSoundEffectsVolume();

			UI::addPercentSliderProperty(getString("volume_master"), master);
			UI::addPercentSliderProperty(getString("volume_bgm"), bgm);
			UI::addPercentSliderProperty(getString("volume_se"), se);
			UI::endPropertyColumns();

			if (master != context.audio.getMasterVolume())
				context.audio.setMasterVolume(master);

			if (bgm != context.audio.getMusicVolume())
				context.audio.setMusicVolume(bgm);

			if (se != context.audio.getSoundEffectsVolume())
				context.audio.setSoundEffectsVolume(se);
		}

		if (UI::collapsingHeader(IO::concat(ICON_FA_CHART_BAR, getString("statistics"), " ").c_str(), ImGuiTreeNodeFlags_DefaultOpen))
		{
			constexpr ImGuiTableFlags tableFlags
			{	ImGuiTableFlags_BordersInner |
				ImGuiTableFlags_ScrollY |
				ImGuiTableFlags_SizingStretchSame |
				ImGuiTableFlags_PadOuterX |
				ImGuiTableFlags_RowBg
			};

			float tableHeight{ std::min(ImGui::GetFrameHeight() * (scoreStatsImages.size() + 2), ImGui::GetContentRegionAvail().y) };
			if (ImGui::BeginTable("stats_table", 2, tableFlags, { 0, tableHeight }))
			{
				ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, { 10, 1 });

				ImGui::TableNextRow();
				statsTableRow("tap", 0);
				ImGui::Text("%d", context.scoreStats.getTaps());

				ImGui::TableNextRow();
				statsTableRow("flick", 1);
				ImGui::Text("%d", context.scoreStats.getFlicks());

				ImGui::TableNextRow();
				statsTableRow("hold", 2);
				ImGui::Text("%d", context.scoreStats.getHolds());

				ImGui::TableNextRow();
				statsTableRow("step", 3);
				ImGui::Text("%d", context.scoreStats.getSteps());

				ImGui::TableNextRow();
				statsTableRow("trace", 4);
				ImGui::Text("%d", context.scoreStats.getTraces());

				ImGui::TableNextRow();
				statsTableRow("total", 5);
				ImGui::Text("%d", context.scoreStats.getTotal());

				ImGui::TableNextRow();
				statsTableRow("combo", 6);
				ImGui::Text("%d", context.scoreStats.getCombo());

				ImGui::PopStyleVar();
				ImGui::EndTable();
			}
		}
	}

	void ScoreOptionsWindow::update(ScoreContext& context, EditArgs& edit, TimelineMode currentMode)
	{
		UI::beginPropertyColumns();
		switch (currentMode)
		{
		case TimelineMode::InsertBPM:
			UI::addFloatProperty(getString("bpm"), edit.bpm, "%g BPM");
			edit.bpm = std::clamp(edit.bpm, MIN_BPM, MAX_BPM);
			break;

		case TimelineMode::InsertTimeSign:
			UI::timeSignatureSelect(edit.timeSignatureNumerator, edit.timeSignatureDenominator);
			break;

		case TimelineMode::InsertHiSpeed:
			UI::addFloatProperty(getString("hi_speed_speed"), edit.hiSpeed, "%gx");
			break;

		case TimelineMode::InsertSEVolume:
			UI::addFloatProperty(getString("se_volume_value"), edit.seVolume, "%g");
			break;

		case TimelineMode::InsertJudgeType:
			UI::addSelectProperty(getString("judge_type"), edit.judgeType, judgeTypes, judgeTypeCount);
			edit.judgeType = std::clamp(edit.judgeType, 0, judgeTypeCount - 1);
			break;

		default:
			UI::addIntProperty(getString("note_width"), edit.noteWidth, MIN_NOTE_WIDTH, MAX_NOTE_WIDTH);
			UI::addSelectProperty(getString("step_type"), edit.stepType, stepTypes, arrayLength(stepTypes));
			UI::addSelectProperty(getString("ease_type"), edit.easeType, easeTypes, arrayLength(easeTypes));
			UI::addSelectProperty<FlickType>(getString("flick"), edit.flickType, flickTypes, arrayLength(flickTypes));
			break;
		}
		UI::endPropertyColumns();
	}

	void PresetsWindow::update(ScoreContext& context, PresetManager& presetManager, bool* p_open)
	{
		if (ImGui::Begin(IMGUI_TITLE(ICON_FA_DRAFTING_COMPASS, "presets"), p_open, ImGuiWindowFlags_Static))
		{
			int removePattern = -1;

			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, ImGui::GetStyle().ItemSpacing.y));
			ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
			float filterWidth = ImGui::GetContentRegionAvail().x - UI::btnSmall.x - 2;

			if (Utilities::ImGuiTextFilterWithHint(&presetFilter, "##preset_filter", IO::concat(ICON_FA_SEARCH, getString("search"), " ").c_str(), filterWidth))
			{
				memoizeFilterMatches(presetManager.presets);
			}
			ImGui::SameLine();
			if (UI::button(ICON_FA_TIMES, UI::btnSmall))
			{
				presetFilter.Clear();
				memoizeFilterMatches(presetManager.presets);
			}

			ImGui::PopStyleVar();
			ImGui::PopStyleColor();

			const int deletePresetId{presetManager.deletedPreset.getID()};
			if (deletePresetId > -1)
			{
				const float itemSpacingX = ImGui::GetStyle().ItemSpacing.x * 2;
				float availableWidth = ImGui::GetContentRegionAvail().x + (UI::btnSmall.x * 2) + itemSpacingX;
				ImGui::SetNextItemWidth(availableWidth);
				ImGui::Text(getString("preset_deleted"));
				ImGui::SameLine();

				// Shift undo and close to the right end of the window
				ImGui::SetCursorPosX(ImGui::GetWindowWidth() - (UI::btnSmall.x * 2) - itemSpacingX - ImGui::GetStyle().WindowPadding.x);
				if (UI::iconButton(ICON_FA_UNDO, UI::btnSmall, false))
				{
					presetManager.undoDeletePreset();
					memoizeFilterMatches(presetManager.presets);
				}

				UI::tooltip(getString("undo"));
				ImGui::SameLine();

				// Conflict with preset filter clear button
				ImGui::PushID("undo_preset_delete");
				if (UI::iconButton(ICON_FA_TIMES, UI::btnSmall, false))
				{
					presetManager.deletedPreset = {};
					Audio::requestUISound(Audio::UISound::Close);
				}

				UI::tooltip(getString("close"));
				ImGui::PopID();
			}

			float presetButtonHeight = ImGui::GetFrameHeight();
			float windowHeight = ImGui::GetContentRegionAvail().y - presetButtonHeight - ImGui::GetStyle().WindowPadding.y;
			if (ImGui::BeginChild("presets_child_window", ImVec2(-1, windowHeight), true))
			{
				if (loadingPresets)
				{
					Utilities::ImGuiCenteredText("Loading...");
				}
				else if (presetManager.presets.empty())
				{
					ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().DisabledAlpha);
					Utilities::ImGuiCenteredText(getString("no_presets"));
					ImGui::PopStyleVar();
				}
				else
				{
					listClipper.Begin(filterMatchPresets.size(), presetButtonHeight + ImGui::GetStyle().ItemSpacing.y);
					while (listClipper.Step())
					{
						for (size_t i = listClipper.DisplayStart; i < listClipper.DisplayEnd; i++)
						{
							const auto& preset = presetManager.presets.at(filterMatchPresets.at(i));
							if (!presetFilter.PassFilter(preset.getName().c_str()))
								continue;

							ImGui::PushID(preset.getID());

							if (UI::button(preset.getName().c_str(), ImVec2(ImGui::GetContentRegionAvail().x - UI::btnSmall.x - 2.0f, presetButtonHeight)))
								presetManager.applyPreset(filterMatchPresets.at(i), context);

							if (!preset.description.empty())
								UI::tooltip(preset.description.c_str());

							ImGui::SameLine();
							if (UI::iconButton(ICON_FA_TRASH, ImVec2(UI::btnSmall.x, presetButtonHeight)))
								removePattern = filterMatchPresets.at(i);

							ImGui::PopID();
						}
					}
					listClipper.End();
				}
			}
			ImGui::EndChild();
			ImGui::Separator();

			ImGui::BeginDisabled(context.selectedNotes.empty() || loadingPresets);
			if (UI::button(getString("create_preset"), ImVec2(-1, presetButtonHeight)))
				dialogOpen = true;

			ImGui::EndDisabled();

			if (removePattern != -1)
			{
				presetManager.removePreset(removePattern);
				memoizeFilterMatches(presetManager.presets);
			}
		}

		ImGui::End();

		if (dialogOpen)
		{
			ImGui::OpenPopup(MODAL_TITLE("create_preset"));
			dialogOpen = false;
		}

		if (updateCreationDialog() == DialogResult::Ok)
		{
			presetManager.createPreset(context, presetName, presetDesc);
			presetName.clear();
			presetDesc.clear();
			memoizeFilterMatches(presetManager.presets);
		}
	}

	DialogResult PresetsWindow::updateCreationDialog()
	{
		DialogResult result = DialogResult::None;

		ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetWorkCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(500, 300), ImGuiCond_Always);
		ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
		if (ImGui::BeginPopupModal(MODAL_TITLE("create_preset"), NULL, ImGuiWindowFlags_NoResize))
		{
			ImVec2 padding = ImGui::GetStyle().WindowPadding;
			ImVec2 spacing = ImGui::GetStyle().ItemSpacing;

			float xPos = padding.x;
			float yPos = ImGui::GetWindowSize().y - UI::btnSmall.y - 2.0f - (padding.y * 2);

			ImGui::Text(getString("name"));
			ImGui::SetNextItemWidth(-1);
			ImGui::InputText("##preset_name", &presetName);

			ImGui::Text(getString("description"));
			ImGui::InputTextMultiline("##preset_desc", &presetDesc,
				{ -1, ImGui::GetContentRegionAvail().y - UI::btnSmall.y - 10.0f - padding.y });

			ImVec2 btnSz{ (ImGui::GetContentRegionAvail().x - spacing.x - (padding.x * 0.5f)) / 2.0f, ImGui::GetFrameHeight() };
			ImGui::SetCursorPos(ImVec2(xPos, yPos));
			if (UI::button(getString("cancel"), btnSz))
			{
				result = DialogResult::Cancel;
				ImGui::CloseCurrentPopup();
			}

			ImGui::SameLine();
			ImGui::BeginDisabled(presetName.empty());
			if (UI::button(getString("confirm"), btnSz))
			{
				result = DialogResult::Ok;
				ImGui::CloseCurrentPopup();
			}

			ImGui::EndDisabled();
			ImGui::EndPopup();
		}

		return result;
	}

	void PresetsWindow::notifyPresetsLoading()
	{
		loadingPresets = true;
	}

	void PresetsWindow::notifyPresetsLoaded(const PresetManager& presetManager)
	{
		loadingPresets = false;
		memoizeFilterMatches(presetManager.presets);
	}

	void PresetsWindow::memoizeFilterMatches(const std::vector<NotesPreset>& presets)
	{
		filterMatchPresets.clear();
		for (size_t i = 0; i < presets.size(); i++)
		{
			if (presetFilter.PassFilter(presets.at(i).getName().c_str()))
				filterMatchPresets.push_back(i);
		}
	}

	DialogResult RecentFileNotFoundDialog::update()
	{
		DialogResult result{ DialogResult::None };
		if (open)
		{
			ImGui::OpenPopup(MODAL_TITLE("file_not_found"));
			open = false;
		}

		std::string dialogText = IO::formatString("%s \"%s\" %s. %s",
			getString("file_not_found_msg1"),
			removeFilename.c_str(),
			getString("file_not_found_msg2"),
			getString("remove_recent_file_not_found")
		);

		float maxDialogSizeX{ ImGui::GetMainViewport()->WorkSize.x * 0.80f };
		ImVec2 padding = ImGui::GetStyle().WindowPadding;
		ImVec2 spacing = ImGui::GetStyle().ItemSpacing;
		ImVec2 textSize = ImGui::CalcTextSize(dialogText.c_str());

		ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetWorkCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(std::min(maxDialogSizeX, textSize.x + (padding.x * 2) + spacing.x ), 0), ImGuiCond_Always);
		ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
		if (ImGui::BeginPopupModal(MODAL_TITLE("file_not_found"), NULL, ImGuiWindowFlags_NoResize))
		{
			ImGui::TextWrapped(dialogText.c_str());
			
			// New line to move the buttons a bit down
			ImGui::Text("\n");

			ImVec2 btnSz{ (ImGui::GetContentRegionAvail().x - spacing.x - (padding.x * 0.5f)) / 2.0f, ImGui::GetFrameHeight() };
			btnSz.x = std::min(btnSz.x, 150.0f);
			
			// Right align buttons
			ImGui::SetCursorPos(ImVec2(ImGui::GetWindowSize().x - (btnSz.x * 2) - spacing.x - padding.x, ImGui::GetCursorPosY()));

			if (UI::button(getString("yes"), btnSz))
			{
				close();
				result = DialogResult::Yes;
			}

			ImGui::SameLine();
			if (UI::button(getString("no"), btnSz))
			{
				close();
				result = DialogResult::No;
			}

			ImGui::EndPopup();
		}

		return result;
	}

	DialogResult UnsavedChangesDialog::update()
	{
		DialogResult result = DialogResult::None;
		ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetWorkCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(450, 200), ImGuiCond_Always);
		ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
		if (ImGui::BeginPopupModal(MODAL_TITLE("unsaved_changes"), NULL, ImGuiWindowFlags_NoResize))
		{
			ImGui::Text(getString("ask_save"));
			ImGui::Text(getString("warn_unsaved"));

			ImVec2 padding = ImGui::GetStyle().WindowPadding;
			ImVec2 spacing = ImGui::GetStyle().ItemSpacing;
			
			float btnsHeight = ImGui::GetFrameHeight();
			float xPos = padding.x;
			float yPos = ImGui::GetWindowSize().y - btnsHeight - padding.y;
			ImGui::SetCursorPos(ImVec2(xPos, yPos));

			ImVec2 btnSz{ (ImGui::GetContentRegionAvail().x - spacing.x - (padding.x * 0.5f)) / 3.0f, btnsHeight };

			if (UI::button(getString("save_changes"), btnSz))
			{
				close();
				result = DialogResult::Yes;
			}

			ImGui::SameLine();
			if (UI::button(getString("discard_changes"), btnSz))
			{
				close();
				result = DialogResult::No;
			}

			ImGui::SameLine();
			if (UI::button(getString("cancel"), btnSz))
			{
				close();
				result = DialogResult::Cancel;
			}

			ImGui::EndPopup();
		}

		return result;
	}

	DialogResult AboutDialog::update()
	{
		constexpr const char* PROJECT_URL = "https://github.com/chocohearts/MikuMikuWorld";
		constexpr const char* PROJECT_LABEL = "chocohearts/MikuMikuWorld";
		constexpr const char* MIKUMIKUWORLD_LICENSE =
			"MIT License\n"
			"\n"
			"Copyright (c) 2022 Crash5b\n"
			"\n"
			"Permission is hereby granted, free of charge, to any person obtaining a copy\n"
			"of this software and associated documentation files (the \"Software\"), to deal\n"
			"in the Software without restriction, including without limitation the rights\n"
			"to use, copy, modify, merge, publish, distribute, sublicense, and/or sell\n"
			"copies of the Software, and to permit persons to whom the Software is\n"
			"furnished to do so, subject to the following conditions:\n"
			"\n"
			"The above copyright notice and this permission notice shall be included in all\n"
			"copies or substantial portions of the Software.\n"
			"\n"
			"THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR\n"
			"IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,\n"
			"FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE\n"
			"AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER\n"
			"LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,\n"
			"OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE\n"
			"SOFTWARE.";

		if (open)
		{
			ImGui::OpenPopup(MODAL_TITLE("about"));
			open = false;
		}

		ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetWorkCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(650, 520), ImGuiCond_Always);
		ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
		if (ImGui::BeginPopupModal(MODAL_TITLE("about"), NULL, ImGuiWindowFlags_NoResize))
		{
			ImGui::Text("MikuMikuWorld\nCopyright (C) 2022 Crash5b\n\n");
			ImGui::Separator();

			float okButtonHeight = ImGui::GetFrameHeight();

			ImGui::Text("Version %s", Application::getAppVersion().c_str());
			ImGui::Text("Project");
			ImGui::SameLine();
			ImGui::TextLinkOpenURL(PROJECT_LABEL, PROJECT_URL);

			ImGui::Separator();
			ImGui::Text("Original MikuMikuWorld License");

			const ImGuiStyle& style = ImGui::GetStyle();
			const float okButtonY = ImGui::GetWindowSize().y - okButtonHeight - style.WindowPadding.y;
			const float licenseHeight = okButtonY - ImGui::GetCursorPosY() - style.ItemSpacing.y;
			if (licenseHeight > 0.0f)
			{
				ImGui::BeginChild("##mikumiku_world_license", ImVec2(-1.0f, licenseHeight), ImGuiChildFlags_Borders);
				ImGui::TextWrapped("%s", MIKUMIKUWORLD_LICENSE);
				ImGui::EndChild();
			}

			ImGui::SetCursorPos({ style.WindowPadding.x, okButtonY });

			if (UI::button("OK", { ImGui::GetContentRegionAvail().x, okButtonHeight }))
			{
				ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
				return DialogResult::Ok;
			}

			ImGui::EndPopup();
		}

		return DialogResult::None;
	}

	void DebugWindow::update(ScoreContext& context, ScoreEditorTimeline& timeline)
	{
		if (ImGui::Begin(IMGUI_TITLE(ICON_FA_BUG, "debug")))
		{
			constexpr ImGuiTreeNodeFlags headerFlags = ImGuiTreeNodeFlags_DefaultOpen;
			constexpr ImGuiTreeNodeFlags treeNodeFlags = headerFlags | ImGuiTreeNodeFlags_Framed;
			if (UI::treeNodeEx("Audio", treeNodeFlags))
			{
				if (UI::collapsingHeader("Engine", headerFlags))
				{
					UI::beginPropertyColumns();
					UI::addReadOnlyProperty("Sample Rate", context.audio.getDeviceSampleRate());
					UI::addReadOnlyProperty("Channel Count", context.audio.getDeviceChannelCount());
					UI::addReadOnlyProperty("Latency", IO::formatString("%.2fms", context.audio.getDeviceLatency() * 1000));
					UI::endPropertyColumns();
				}

				if (UI::collapsingHeader("Music", headerFlags))
				{
					UI::beginPropertyColumns();
					UI::addReadOnlyProperty("Music Initialized", boolToString(context.audio.isMusicInitialized()));
					UI::addReadOnlyProperty("Music Filename", context.audio.musicBuffer.name);

					float musicTime = context.audio.getMusicPosition(), musicLength = context.audio.getMusicLength();
					int musicTimeSeconds = static_cast<int>(musicTime), musicLengthSeconds = static_cast<int>(musicLength);
					UI::addReadOnlyProperty("Music Time",IO::formatString("%02d:%02d/%02d:%02d",
						musicTimeSeconds, static_cast<int>((musicTime - musicTimeSeconds) * 100),
						musicLengthSeconds, static_cast<int>((musicLength - musicLengthSeconds) * 100)
					));

					UI::addReadOnlyProperty("Sample Rate", context.audio.musicBuffer.sampleRate);
					UI::addReadOnlyProperty("Effective Sample Rate", context.audio.musicBuffer.effectiveSampleRate);
					UI::addReadOnlyProperty("Channel Count", context.audio.musicBuffer.channelCount);
					UI::endPropertyColumns();
				}

				if (UI::collapsingHeader("Waveform", headerFlags))
				{
					UI::beginPropertyColumns();
					UI::addReadOnlyProperty("Waveform L", boolToString(!context.waveformL.isEmpty()));
					UI::addReadOnlyProperty("Waveform L Mip Count", context.waveformL.getUsedMipCount());
					UI::addReadOnlyProperty("Waveform L Samples", context.waveformL.mips->absoluteSamples.size());
					UI::addReadOnlyProperty("Waveform R", boolToString(!context.waveformR.isEmpty()));
					UI::addReadOnlyProperty("Waveform R Mip Count", context.waveformR.getUsedMipCount());
					UI::addReadOnlyProperty("Waveform R Samples", context.waveformL.mips->absoluteSamples.size());
					UI::endPropertyColumns();

					if (UI::button("Re-Generate Waveform", { -1, UI::btnSmall.y }))
					{
						context.waveformL.generateMipChainsFromSampleBuffer(context.audio.musicBuffer, 0);
						context.waveformR.generateMipChainsFromSampleBuffer(context.audio.musicBuffer, 1);
					}
				}

				if (UI::collapsingHeader("Sound Test", headerFlags))
				{
					constexpr ImGuiTableFlags tableFlags =
						ImGuiTableFlags_BordersOuter |
						ImGuiTableFlags_BordersInnerH |
						ImGuiTableFlags_BordersInnerV |
						ImGuiTableFlags_ScrollY |
						ImGuiTableFlags_RowBg;

					const int rowHeight = ImGui::GetFrameHeight() + 5;

					if (ImGui::BeginTable("##sound_test_table", 3, tableFlags, { -1, 200 }))
					{
						ImGui::TableSetupScrollFreeze(0, 1);
						ImGui::TableSetupColumn("Name");
						ImGui::TableSetupColumn("Duration (sec)", ImGuiTableColumnFlags_WidthFixed);
						ImGui::TableSetupColumn("Play/Stop", ImGuiTableColumnFlags_WidthFixed);
						ImGui::TableHeadersRow();

						for (size_t i = 0; i < context.audio.debugSounds.size(); i++)
						{
							Audio::SoundInstance& sound = context.audio.debugSounds[i];

							ImGui::PushID(i);
							ImGui::TableNextRow(0, rowHeight);
							ImGui::TableSetColumnIndex(0);

							float ratio = sound.getCurrentFrame() / static_cast<float>(sound.getLengthInFrames());
							if (!sound.isPlaying())
								ratio = 0.0f;

							ImGui::ProgressBar(ratio, { -1, 0 }, sound.name.c_str());
							
							float duration = sound.getDuration(); int durationSecondsOnly = duration;
							float time = sound.isPlaying() ? sound.getCurrentTime() : 0.0f; int timeSecondsOnly = time;
							ImGui::TableSetColumnIndex(1);
							ImGui::Text("%02d:%02d/%02d:%02d",
								timeSecondsOnly,
								static_cast<int>((time - timeSecondsOnly) * 100),
								durationSecondsOnly,
								static_cast<int>((duration - durationSecondsOnly) * 100)
							);

							ImGui::TableSetColumnIndex(2);
							if (UI::iconButton(ICON_FA_PLAY, UI::btnSmall))
							{
								sound.seek(0);
								sound.play();
							}

							ImGui::SameLine();
							ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
							ImGui::SameLine();
							if (UI::iconButton(ICON_FA_STOP, UI::btnSmall))
								sound.stop();

							ImGui::PopID();
						}

						ImGui::EndTable();
					}
				}

				ImGui::TreePop();
			}

			if (UI::treeNodeEx("Timeline", treeNodeFlags))
			{
				timeline.debug(context);
				ImGui::TreePop();
			}
		}

		ImGui::End();
	}

	void SettingsWindow::updateKeyConfig(MultiInputBinding* bindings[], int count)
	{
		ImVec2 size = ImVec2(-1, ImGui::GetContentRegionAvail().y * 0.7);
		constexpr ImGuiTableFlags tableFlags =
			ImGuiTableFlags_BordersOuter |
			ImGuiTableFlags_BordersInnerH |
			ImGuiTableFlags_ScrollY |
			ImGuiTableFlags_RowBg;

		constexpr ImGuiSelectableFlags selectionFlags =
			ImGuiSelectableFlags_SpanAllColumns |
			ImGuiSelectableFlags_AllowOverlap;

		const int rowHeight = ImGui::GetFrameHeight() + 5;

		if (ImGui::BeginTable("##commands_table", 2, tableFlags, size))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn(getString("action"));
			ImGui::TableSetupColumn(getString("keys"));
			ImGui::TableHeadersRow();

			keyConfigListClipper.Begin(count, rowHeight);
			while (keyConfigListClipper.Step())
			{
				for (int i = keyConfigListClipper.DisplayStart; i < keyConfigListClipper.DisplayEnd; ++i)
				{
					ImGui::TableNextRow(0, rowHeight);

					ImGui::TableSetColumnIndex(0);
					ImGui::PushID(i);
					if (UI::selectable(getString(bindings[i]->name), i == selectedBindingIndex, selectionFlags))
					{
						listeningForInput = false;
						selectedBindingIndex = i;
					}

					ImGui::PopID();
					ImGui::TableSetColumnIndex(1);
					ImGui::Text(ToFullShortcutsString(*bindings[i]).c_str());
				}
			}
			keyConfigListClipper.End();
			ImGui::EndTable();
		}
		ImGui::Separator();

		if (selectedBindingIndex > -1 && selectedBindingIndex < count)
		{
			int deleteBinding = -1;
			int moveIndex = -1;
			int moveDirection = 0;

			const float btnHeight = ImGui::GetFrameHeight();

			UI::beginPropertyColumns();
			ImGui::Text(getString(bindings[selectedBindingIndex]->name));
			ImGui::NextColumn();

			ImGui::BeginDisabled(!bindings[selectedBindingIndex]->canAdd());
			if (UI::button(getString("add"), {-1, btnHeight}))
				bindings[selectedBindingIndex]->addBinding(InputBinding{});
			ImGui::EndDisabled();

			UI::endPropertyColumns();

			ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(5, 5));
			ImGui::BeginChild("##binding_keys_edit_window", ImVec2(-1, -1), true);

			float btnWidth = (UI::btnSmall.x * 2) + 100 + (ImGui::GetStyle().ItemSpacing.x * 3);
			for (int b = 0; b < bindings[selectedBindingIndex]->getCount(); ++b)
			{
				const bool canMoveDown = !(bindings[selectedBindingIndex]->getCount() <= b + 1);
				const bool canMoveUp = !(b < 1);
				ImGui::PushID(b);

				std::string buttonText = ToShortcutString(bindings[selectedBindingIndex]->bindings[b]);;
				if (!buttonText.size())
					buttonText = getString("none");

				if (listeningForInput && editBindingIndex == b)
					buttonText = getString("cmd_key_listen");

				if (UI::button(buttonText.c_str(), ImVec2(ImGui::GetContentRegionAvail().x - btnWidth, btnHeight)))
				{
					listeningForInput = true;
					inputTimer.reset();
					editBindingIndex = b;
				}

				ImGui::SameLine();
				ImGui::BeginDisabled(!canMoveUp);
				if (UI::button(ICON_FA_CARET_UP, { btnHeight, btnHeight }))
				{
					listeningForInput = false;
					moveIndex = b;
					moveDirection = -1;
				}
				ImGui::EndDisabled();

				ImGui::SameLine();
				ImGui::BeginDisabled(!canMoveDown);
				if (UI::button(ICON_FA_CARET_DOWN, { btnHeight, btnHeight }))
				{
					listeningForInput = false;
					moveIndex = b;
					moveDirection = 1;
				}
				ImGui::EndDisabled();

				ImGui::SameLine();
				if (UI::button(getString("remove"), { -1, btnHeight }))
					deleteBinding = b;

				ImGui::PopID();
			}
			ImGui::EndChild();
			ImGui::PopStyleVar();
			ImGui::PopStyleColor();

			if (moveIndex > -1)
			{
				listeningForInput = false;
				if (moveDirection == -1) bindings[selectedBindingIndex]->moveUp(moveIndex);
				if (moveDirection == 1) bindings[selectedBindingIndex]->moveDown(moveIndex);
			}

			if (deleteBinding > -1)
			{
				listeningForInput = false;
				bindings[selectedBindingIndex]->removeAt(deleteBinding);
			}
		}

		if (listeningForInput)
		{
			if (inputTimer.elapsed() >= inputTimeoutSeconds)
			{
				listeningForInput = false;
				editBindingIndex = -1;
			}
			else
			{
				for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_MouseLeft; ++key)
				{
					bool isCtrl = key == ImGuiKey_LeftCtrl || key == ImGuiKey_RightCtrl || key == ImGuiMod_Ctrl;
					bool isShift = key == ImGuiKey_LeftShift || key == ImGuiKey_RightShift || key == ImGuiMod_Shift;
					bool isAlt = key == ImGuiKey_LeftAlt || key == ImGuiKey_RightAlt || key == ImGuiMod_Alt;
					bool isSuper = key == ImGuiKey_LeftSuper || key == ImGuiKey_RightSuper || key == ImGuiMod_Super;

					// execute if a non-modifier key is tapped
					if (ImGui::IsKeyPressed((ImGuiKey)key) && !isCtrl && !isShift && !isAlt && !isSuper)
					{
						bindings[selectedBindingIndex]->bindings[editBindingIndex] = InputBinding((ImGuiKey)key, (ImGuiKey)ImGui::GetIO().KeyMods);
						listeningForInput = false;
						editBindingIndex = -1;
						break;
					}
				}
			}
		}
	}

	void SettingsWindow::setEffectsProfile(int profile)
	{
		if (profile != config.pvEffectsProfile && profile >= 0 && profile <= 1)
		{
			isEffectProfileChangePending = true;
			config.pvEffectsProfile = profile;
		}
	}

	void SettingsWindow::openSkillCardBrowser(int playerSlot)
	{
		skillBrowserOpen = true;
		skillBrowserPlayerSlot = playerSlot >= 0 && playerSlot < multiPlayerCardCount ? playerSlot : -1;
		skillBrowserSearch.clear();
		skillDownloadFailed.clear();
		const int server = std::clamp(skillBrowserServerIndex, 0, PjskMoe::SERVER_COUNT - 1);
		if (!skillBrowserLoading && skillBrowserCache.find(server) == skillBrowserCache.end() &&
			skillBrowserErrors.find(server) == skillBrowserErrors.end())
			startSkillBrowserLoad(server);
	}

	void SettingsWindow::startSkillBrowserLoad(int server)
	{
		if (skillBrowserLoading)
			return;

		server = std::clamp(server, 0, PjskMoe::SERVER_COUNT - 1);
		skillBrowserLoading = true;
		skillBrowserRequestServer = server;
		skillBrowserErrors.erase(server);
		const std::string serverName = PjskMoe::SERVERS[server];
		skillBrowserLoadFuture = std::async(std::launch::async, [serverName]()
		{
			SkillBrowserLoadResult result;
			result.ok = PjskMoe::loadCardThumbnails(serverName, result.names, result.error);
			return result;
		});
	}

	void SettingsWindow::pollSkillBrowserLoad()
	{
		if (!skillBrowserLoading || !skillBrowserLoadFuture.valid())
			return;
		if (skillBrowserLoadFuture.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
			return;

		SkillBrowserLoadResult result = skillBrowserLoadFuture.get();
		skillBrowserLoading = false;
		if (result.ok)
		{
			skillBrowserCache[skillBrowserRequestServer] = std::move(result.names);
			skillBrowserErrors.erase(skillBrowserRequestServer);
		}
		else
		{
			skillBrowserErrors[skillBrowserRequestServer] =
				result.error.empty() ? std::string("Request failed") : result.error;
		}
	}

	void SettingsWindow::updateSkillDownloads()
	{
		for (auto it = skillDownloadTasks.begin(); it != skillDownloadTasks.end();)
		{
			if (it->future.valid() && it->future.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready)
			{
				it->future.get();
				skillDownloadQueued.erase(it->name);
				if (resolveSkillThumbnailPath(it->name).empty())
					skillDownloadFailed.insert(it->name);
				it = skillDownloadTasks.erase(it);
			}
			else
			{
				++it;
			}
		}

		constexpr size_t MAX_CONCURRENT_DOWNLOADS = 3;
		while (skillDownloadTasks.size() < MAX_CONCURRENT_DOWNLOADS && !skillDownloadQueue.empty())
		{
			const std::pair<int, std::string> request = skillDownloadQueue.front();
			skillDownloadQueue.erase(skillDownloadQueue.begin());
			const std::string& name = request.second;
			if (skillDownloadFailed.count(name) != 0 || !resolveSkillThumbnailPath(name).empty())
			{
				skillDownloadQueued.erase(name);
				continue;
			}

			const std::string serverName = PjskMoe::SERVERS[request.first];
			const std::string destPath = getSkillThumbnailCachePath(name);
			SkillDownloadTask task;
			task.name = name;
			task.future = std::async(std::launch::async, [serverName, name, destPath]()
			{
				std::string error;
				PjskMoe::downloadCardThumbnail(serverName, name, destPath, error);
			});
			skillDownloadTasks.push_back(std::move(task));
		}
	}

	void SettingsWindow::queueSkillThumbnailDownload(int server, const std::string& name)
	{
		if (name.empty() || name.find('/') != std::string::npos || name.find('\\') != std::string::npos ||
			name.find("..") != std::string::npos)
			return;
		if (!resolveSkillThumbnailPath(name).empty() || skillDownloadFailed.count(name) != 0 ||
			skillDownloadQueued.count(name) != 0)
			return;

		skillDownloadQueued.insert(name);
		skillDownloadQueue.emplace_back(std::clamp(server, 0, PjskMoe::SERVER_COUNT - 1), name);
	}

	Texture* SettingsWindow::getSkillBrowserTexture(const std::string& path)
	{
		if (path.empty())
			return nullptr;

		auto it = skillBrowserTextures.find(path);
		if (it == skillBrowserTextures.end())
		{
			std::unique_ptr<Texture> texture = std::make_unique<Texture>(path);
			if (texture->getID() == 0 || texture->getWidth() <= 0 || texture->getHeight() <= 0)
			{
				texture->dispose();
				return nullptr;
			}

			SkillThumbnailTexture entry;
			entry.texture = std::move(texture);
			entry.lastUsed = ++skillTextureClock;
			entry.lastUsedFrame = skillTextureFrame;
			it = skillBrowserTextures.emplace(path, std::move(entry)).first;
		}
		else
		{
			it->second.lastUsed = ++skillTextureClock;
			it->second.lastUsedFrame = skillTextureFrame;
		}

		while (skillBrowserTextures.size() > MAX_SKILL_BROWSER_TEXTURES)
		{
			auto oldest = skillBrowserTextures.end();
			for (auto candidate = skillBrowserTextures.begin(); candidate != skillBrowserTextures.end(); ++candidate)
			{
				if (candidate == it || candidate->second.lastUsedFrame >= skillTextureFrame)
					continue;
				if (oldest == skillBrowserTextures.end() || candidate->second.lastUsed < oldest->second.lastUsed)
					oldest = candidate;
			}
			if (oldest == skillBrowserTextures.end())
				break;

			if (oldest->second.texture)
				oldest->second.texture->dispose();
			skillBrowserTextures.erase(oldest);
		}

		return it->second.texture.get();
	}

	void SettingsWindow::drawSkillTagSettings()
	{
		if (!UI::collapsingHeader(getString("skill_tag"), ImGuiTreeNodeFlags_DefaultOpen))
			return;

		UI::beginPropertyColumns();
		UI::addCheckboxProperty(getString("preview_draw_skill_tag"), config.pvDrawSkillTag);
		static const char* const skillEffects[] = { "skill_effect_score", "skill_effect_life", "skill_effect_skill" };
		UI::addSelectProperty(getString("skill_effect"), config.pvSkillEffect, skillEffects, arrayLength(skillEffects));
		int skillLevelIndex = std::clamp(config.pvSkillLevel, 1, 4) - 1;
		static const char* const skillLevels[] = { "Lv.1", "Lv.2", "Lv.3", "Lv.4" };
		UI::addSelectProperty(getString("skill_level"), skillLevelIndex, skillLevels, arrayLength(skillLevels));
		config.pvSkillLevel = skillLevelIndex + 1;
		UI::endPropertyColumns();

		ImGui::TextUnformatted(getString("skill_card_thumbnails"));
		ImGui::TextWrapped(getString("skill_tag_help"));

		int removeIndex = -1;
		ImGui::BeginChild("##skill_tag_thumbnail_list", ImVec2(0.0f, 132.0f), ImGuiChildFlags_Borders);
		if (config.pvSkillThumbnails.empty())
		{
			ImGui::TextDisabled(getString("skill_no_cards"));
		}
		else
		{
			const float previewSize = 40.0f;
			for (int i = 0; i < static_cast<int>(config.pvSkillThumbnails.size()); ++i)
			{
				const std::string name = config.pvSkillThumbnails[static_cast<size_t>(i)];
				ImGui::PushID(i);
				const std::string path = resolveSkillThumbnailPath(name);
				Texture* texture = path.empty() ? nullptr : getSkillBrowserTexture(path);
				if (texture)
					ImGui::Image((ImTextureID)(size_t)texture->getID(), ImVec2(previewSize, previewSize));
				else
					ImGui::Dummy(ImVec2(previewSize, previewSize));

				ImGui::SameLine();
				const float rowY = ImGui::GetCursorPosY();
				ImGui::SetCursorPosY(rowY + (previewSize - ImGui::GetTextLineHeight()) * 0.5f);
				ImGui::TextUnformatted(getSkillCardDisplayLabel(name).c_str());
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("%s", name.c_str());

				ImGui::SameLine();
				const float buttonWidth = 72.0f;
				const float buttonX = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - buttonWidth;
				ImGui::SetCursorPos(ImVec2(buttonX, rowY + (previewSize - ImGui::GetFrameHeight()) * 0.5f));
				if (UI::button(getString("remove"), ImVec2(buttonWidth, 0.0f)))
					removeIndex = i;
				ImGui::PopID();
			}
		}
		ImGui::EndChild();

		if (removeIndex >= 0 && removeIndex < static_cast<int>(config.pvSkillThumbnails.size()))
			config.pvSkillThumbnails.erase(config.pvSkillThumbnails.begin() + removeIndex);

		if (UI::button(getString("skill_browse_cards")))
			openSkillCardBrowser();
		ImGui::SameLine();
		if (UI::button(getString("skill_reset_cards"), ImVec2(0, 0)))
			config.pvSkillThumbnails = getDefaultSkillThumbnails();
		ImGui::SameLine();
		ImGui::TextDisabled("%s: %d", getString("skill_cards_selected"), static_cast<int>(config.pvSkillThumbnails.size()));
	}

	void SettingsWindow::drawAutoLiveSettings()
	{
		if (!UI::collapsingHeader(getString("auto_live_tag"), ImGuiTreeNodeFlags_DefaultOpen))
			return;

		UI::beginPropertyColumns();
		UI::addCheckboxProperty(getString("preview_draw_auto_live"), config.pvDrawAutoLive);
		static const char* const autoLiveTexts[] = { "AUTO LIVE", "AUTO-PLAY" };
		UI::addSelectProperty(getString("auto_live_text"), config.pvAutoLiveText, autoLiveTexts, arrayLength(autoLiveTexts));
		UI::endPropertyColumns();
	}

	void SettingsWindow::drawMultiLiveSettings()
	{
		if (!UI::collapsingHeader(getString("multi_live_player_cards"), ImGuiTreeNodeFlags_DefaultOpen))
			return;

		UI::beginPropertyColumns();
		static const char* const playerPositions[] = { "1", "2", "3", "4", "5" };
		int playerPositionIndex = std::clamp(config.pvPlayerPosition, 1, multiPlayerCardCount) - 1;
		UI::addSelectProperty(getString("player_position"), playerPositionIndex, playerPositions, arrayLength(playerPositions));
		config.pvPlayerPosition = playerPositionIndex + 1;
		UI::endPropertyColumns();

		ImGui::TextWrapped(getString("multi_live_player_cards_help"));

		if (static_cast<int>(config.pvPlayerThumbnails.size()) != multiPlayerCardCount)
			config.pvPlayerThumbnails.resize(multiPlayerCardCount);

		int resetIndex = -1;
		int pickIndex = -1;
		ImGui::BeginChild("##multi_live_player_card_list", ImVec2(0.0f, 232.0f), ImGuiChildFlags_Borders);
		const float previewSize = 40.0f;
		for (int i = 0; i < multiPlayerCardCount; ++i)
		{
			const std::string name = config.pvPlayerThumbnails[static_cast<size_t>(i)];
			ImGui::PushID(i);
			const std::string path = resolvePlayerThumbnailPath(name, i);
			Texture* texture = path.empty() ? nullptr : getSkillBrowserTexture(path);
			if (texture)
				ImGui::Image((ImTextureID)(size_t)texture->getID(), ImVec2(previewSize, previewSize));
			else
				ImGui::Dummy(ImVec2(previewSize, previewSize));

			ImGui::SameLine();
			const float rowY = ImGui::GetCursorPosY();
			ImGui::SetCursorPosY(rowY + (previewSize - ImGui::GetTextLineHeight()) * 0.5f);
			const std::string cardLabel = name.empty() ? std::string(getString("default")) : getSkillCardDisplayLabel(name);
			ImGui::TextUnformatted(("Player " + std::to_string(i + 1) + ": " + cardLabel).c_str());
			if (ImGui::IsItemHovered() && !name.empty())
				ImGui::SetTooltip("%s", name.c_str());

			ImGui::SameLine();
			const float selectWidth = 120.0f;
			const float defaultWidth = 72.0f;
			const float spacing = ImGui::GetStyle().ItemSpacing.x;
			const float selectX = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - selectWidth;
			const float buttonY = rowY + (previewSize - ImGui::GetFrameHeight()) * 0.5f;
			ImGui::SetCursorPos(ImVec2(selectX, buttonY));
			if (UI::button(getString("player_card_select"), ImVec2(selectWidth, 0.0f)))
				pickIndex = i;
			ImGui::SetCursorPos(ImVec2(selectX - defaultWidth - spacing, buttonY));
			ImGui::BeginDisabled(name.empty());
			if (UI::button(getString("default"), ImVec2(defaultWidth, 0.0f)))
				resetIndex = i;
			ImGui::EndDisabled();
			ImGui::PopID();
		}
		ImGui::EndChild();

		if (resetIndex >= 0 && resetIndex < multiPlayerCardCount)
			config.pvPlayerThumbnails[static_cast<size_t>(resetIndex)].clear();
		if (pickIndex >= 0)
			openSkillCardBrowser(pickIndex);
		if (UI::button(getString("skill_reset_cards"), ImVec2(0, 0)))
			config.pvPlayerThumbnails = getDefaultPlayerThumbnails();
	}

	void SettingsWindow::drawSkillCardBrowser()
	{
		const bool playerMode = skillBrowserPlayerSlot >= 0 && skillBrowserPlayerSlot < multiPlayerCardCount;
		const char* browserTitle = playerMode ? "player_card_select" : "skill_cards_title";
		if (skillBrowserOpen)
		{
			ImGui::OpenPopup(MODAL_TITLE(browserTitle));
			skillBrowserOpen = false;
		}

		ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetWorkCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(720.0f, 580.0f), ImGuiCond_Always);
		ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
		if (!ImGui::BeginPopupModal(MODAL_TITLE(browserTitle), NULL, ImGuiWindowFlags_NoResize))
			return;

		bool closeAfterSelect = false;

		const int server = std::clamp(skillBrowserServerIndex, 0, PjskMoe::SERVER_COUNT - 1);
		if (skillBrowserCache.find(server) == skillBrowserCache.end() &&
			skillBrowserErrors.find(server) == skillBrowserErrors.end() && !skillBrowserLoading)
			startSkillBrowserLoad(server);

		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(getString("pjsk_moe_server"));
		ImGui::SameLine();
		ImGui::SetNextItemWidth(110.0f);
		if (UI::beginCombo("##skill_cards_server", PjskMoe::SERVER_LABELS[server]))
		{
			for (int i = 0; i < PjskMoe::SERVER_COUNT; ++i)
			{
				if (UI::selectable(PjskMoe::SERVER_LABELS[i], i == server))
				{
					skillBrowserServerIndex = i;
					if (!skillBrowserLoading && skillBrowserCache.find(i) == skillBrowserCache.end() &&
						skillBrowserErrors.find(i) == skillBrowserErrors.end())
						startSkillBrowserLoad(i);
				}
			}
			ImGui::EndCombo();
		}

		ImGui::SameLine();
		const float refreshWidth = 90.0f;
		const float searchWidth = std::max(120.0f,
			ImGui::GetContentRegionAvail().x - refreshWidth - ImGui::GetStyle().ItemSpacing.x);
		ImGui::SetNextItemWidth(searchWidth);
		ImGui::InputTextWithHint("##skill_cards_search", getString("skill_cards_search"), &skillBrowserSearch);
		ImGui::SameLine();
		ImGui::BeginDisabled(skillBrowserLoading);
		if (UI::button(getString("skill_cards_refresh"), ImVec2(refreshWidth, 0.0f)))
		{
			skillBrowserCache.erase(server);
			skillBrowserErrors.erase(server);
			skillDownloadFailed.clear();
			startSkillBrowserLoad(server);
		}
		ImGui::EndDisabled();

		ImGui::TextWrapped(getString(playerMode ? "player_card_select_hint" : "skill_cards_hint"));

		const float footerHeight = ImGui::GetFrameHeightWithSpacing();
		ImGui::BeginChild("##skill_cards_grid", ImVec2(0.0f, -footerHeight), ImGuiChildFlags_Borders);
		const auto cacheIt = skillBrowserCache.find(server);
		if (cacheIt == skillBrowserCache.end())
		{
			const auto errorIt = skillBrowserErrors.find(server);
			if (errorIt != skillBrowserErrors.end())
				ImGui::TextWrapped("%s: %s", getString("skill_cards_load_failed"), errorIt->second.c_str());
			else
				ImGui::TextDisabled(getString("skill_cards_loading"));
		}
		else
		{
			const std::string query = toLowerCopy(skillBrowserSearch);
			std::vector<const std::string*> visible;
			visible.reserve(cacheIt->second.size());
			for (const std::string& name : cacheIt->second)
			{
				if (containsCaseInsensitive(name, query))
					visible.push_back(&name);
			}

			if (visible.empty())
			{
				ImGui::TextDisabled(getString("skill_cards_no_results"));
			}
			else
			{
				const float thumbSize = 84.0f;
				const float cellWidth = 108.0f;
				const ImGuiStyle& style = ImGui::GetStyle();
				const float cellHeight = thumbSize + style.FramePadding.y * 2.0f + style.ItemSpacing.y +
					ImGui::GetTextLineHeight() + style.ItemSpacing.y * 2.0f;
				const int columns = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + style.ItemSpacing.x) / (cellWidth + style.ItemSpacing.x)));
				const int rows = (static_cast<int>(visible.size()) + columns - 1) / columns;
				ImGuiListClipper clipper;
				clipper.Begin(rows, cellHeight);
				while (clipper.Step())
				{
					for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
					{
						for (int column = 0; column < columns; ++column)
						{
							const int index = row * columns + column;
							if (index >= static_cast<int>(visible.size()))
								break;

							const std::string& name = *visible[static_cast<size_t>(index)];
							if (column > 0)
								ImGui::SameLine();

							ImGui::PushID(name.c_str());
							ImGui::BeginGroup();
							const bool selected = playerMode
								? (static_cast<size_t>(skillBrowserPlayerSlot) < config.pvPlayerThumbnails.size() &&
									config.pvPlayerThumbnails[static_cast<size_t>(skillBrowserPlayerSlot)] == name)
								: std::find(config.pvSkillThumbnails.begin(), config.pvSkillThumbnails.end(), name) != config.pvSkillThumbnails.end();
							const std::string path = resolveSkillThumbnailPath(name);
							Texture* texture = path.empty() ? nullptr : getSkillBrowserTexture(path);
							bool clicked = false;
							if (texture)
								clicked = ImGui::ImageButton("##thumbnail", (ImTextureID)(size_t)texture->getID(), ImVec2(thumbSize, thumbSize));
							else
							{
								queueSkillThumbnailDownload(server, name);
								clicked = UI::button(ICON_FA_IMAGE, ImVec2(thumbSize, thumbSize));
							}
							if (ImGui::IsItemHovered())
								ImGui::SetTooltip("%s", name.c_str());

							if (clicked)
							{
								Audio::requestUISound(Audio::UISound::Select);
								if (playerMode)
								{
									if (config.pvPlayerThumbnails.size() < static_cast<size_t>(multiPlayerCardCount))
										config.pvPlayerThumbnails.resize(multiPlayerCardCount);
									config.pvPlayerThumbnails[static_cast<size_t>(skillBrowserPlayerSlot)] = name;
									closeAfterSelect = true;
								}
								else
								{
									const auto selectedIt = std::find(config.pvSkillThumbnails.begin(), config.pvSkillThumbnails.end(), name);
									if (selectedIt != config.pvSkillThumbnails.end())
										config.pvSkillThumbnails.erase(selectedIt);
									else
										config.pvSkillThumbnails.push_back(name);
								}
							}

							if (selected)
							{
								ImDrawList* drawList = ImGui::GetWindowDrawList();
								const ImVec2 itemMin = ImGui::GetItemRectMin();
								const ImVec2 itemMax = ImGui::GetItemRectMax();
								const ImU32 highlight = ImGui::GetColorU32(ImGuiCol_ButtonActive);
								drawList->AddRect(itemMin, itemMax, highlight, 0.0f, 0, 3.0f);
								const char* checkLabel = ICON_FA_CHECK;
								const ImVec2 checkSize = ImGui::CalcTextSize(checkLabel);
								const ImVec2 badgeMin(itemMax.x - checkSize.x - 10.0f, itemMin.y);
								const ImVec2 badgeMax(itemMax.x, itemMin.y + checkSize.y + 6.0f);
								drawList->AddRectFilled(badgeMin, badgeMax, highlight);
								drawList->AddText(ImVec2(badgeMin.x + 5.0f, badgeMin.y + 3.0f), IM_COL32(255, 255, 255, 255), checkLabel);
							}

							ImGui::TextUnformatted(getSkillCardDisplayLabel(name).c_str());
							ImGui::EndGroup();
							ImGui::PopID();
						}
					}
				}
			}
		}
		ImGui::EndChild();

		if (playerMode)
		{
			const size_t slot = static_cast<size_t>(skillBrowserPlayerSlot);
			const std::string currentName = slot < config.pvPlayerThumbnails.size() ? config.pvPlayerThumbnails[slot] : std::string();
			const std::string currentLabel = currentName.empty() ? std::string(getString("default")) : getSkillCardDisplayLabel(currentName);
			ImGui::TextDisabled("Player %d: %s", skillBrowserPlayerSlot + 1, currentLabel.c_str());
		}
		else
			ImGui::TextDisabled("%s: %d", getString("skill_cards_selected"), static_cast<int>(config.pvSkillThumbnails.size()));
		const float closeWidth = 100.0f;
		const float closeX = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - closeWidth;
		ImGui::SameLine();
		ImGui::SetCursorPosX(closeX);
		if (UI::button(getString("close"), ImVec2(closeWidth, 0.0f)))
			ImGui::CloseCurrentPopup();
		if (closeAfterSelect)
			ImGui::CloseCurrentPopup();

		ImGui::EndPopup();
	}

	DialogResult SettingsWindow::update(ScoreContext& context)
	{
		++skillTextureFrame;
		pollSkillBrowserLoad();
		updateSkillDownloads();

		auto drawNotesSESelector = [&]()
		{
			const std::vector<std::string>& profileNames = context.audio.getSoundEffectsProfileNames();
			const size_t builtInCount = Audio::soundEffectsProfileCount;
			const size_t customCount = profileNames.size() > builtInCount ? profileNames.size() - builtInCount : 0;

			// Built-in profiles plus a Custom option. The custom folder is picked in a second dropdown.
			std::vector<std::string> options;
			options.reserve(builtInCount + 1);
			for (size_t i = 0; i < builtInCount && i < profileNames.size(); ++i)
				options.push_back(profileNames[i]);
			if (customCount > 0)
				options.push_back(getString("se_custom"));

			int selection = config.seProfileIndex < static_cast<int>(builtInCount) ? config.seProfileIndex : static_cast<int>(builtInCount);
			if (selection < 0 || selection >= static_cast<int>(options.size()))
				selection = 0;

			const int previousSelection = selection;
			UI::addSelectProperty(getString("notes_se"), selection, options, static_cast<int>(options.size()));
			if (selection != previousSelection)
			{
				if (selection < static_cast<int>(builtInCount))
				{
					config.seProfileIndex = selection;
				}
				else
				{
					int customIndex = -1;
					if (!config.seCustomFolder.empty())
					{
						for (size_t i = builtInCount; i < profileNames.size(); ++i)
						{
							if (profileNames[i] == config.seCustomFolder)
							{
								customIndex = static_cast<int>(i - builtInCount);
								break;
							}
						}
					}
					if (customIndex < 0)
						customIndex = 0;

					config.seProfileIndex = static_cast<int>(builtInCount) + customIndex;
					config.seCustomFolder = profileNames[config.seProfileIndex];
				}
			}

			if (config.seProfileIndex >= static_cast<int>(builtInCount) && customCount > 0)
			{
				std::vector<std::string> customNames(profileNames.begin() + builtInCount, profileNames.end());
				int currentCustomIndex = config.seProfileIndex - static_cast<int>(builtInCount);
				if (currentCustomIndex < 0 || currentCustomIndex >= static_cast<int>(customNames.size()))
				{
					currentCustomIndex = 0;
					config.seProfileIndex = static_cast<int>(builtInCount);
					config.seCustomFolder = customNames[0];
				}

				int customSelection = currentCustomIndex;
				UI::addSelectProperty(getString("se_custom_folder"), customSelection, customNames, static_cast<int>(customNames.size()));
				if (customSelection != currentCustomIndex)
				{
					config.seProfileIndex = static_cast<int>(builtInCount) + customSelection;
					config.seCustomFolder = customNames[customSelection];
				}
			}
		};

		if (open)
		{
			ImGui::OpenPopup(MODAL_TITLE("settings"));
			open = false;
		}

		ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetWorkCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(750, 600), ImGuiCond_Always);
		ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 10));

		if (ImGui::BeginPopupModal(MODAL_TITLE("settings"), NULL, ImGuiWindowFlags_NoResize))
		{
			ImVec2 padding = ImGui::GetStyle().WindowPadding;
			ImVec2 spacing = ImGui::GetStyle().ItemSpacing;
			ImVec2 confirmBtnPos = ImGui::GetWindowSize() + ImVec2(-100, -UI::btnNormal.y) - padding;

			if (ImGui::BeginTabBar("##settings_tabs"))
			{
				const ImVec2 tabChildWindowSize = ImGui::GetContentRegionAvail() - ImVec2(0, UI::btnNormal.y + padding.y);
				if (UI::beginTabItem(IMGUI_TITLE("", "general")))
				{
					ImGui::BeginChild("##settings_tab_general", tabChildWindowSize, ImGuiChildFlags_Borders);
					if (UI::collapsingHeader(getString("language"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						UI::beginPropertyColumns();
						UI::propertyLabel(getString("language"));

						std::string curr = getString("auto");
						auto langIt = Localization::languages.find(config.language);
						if (langIt != Localization::languages.end())
							curr = langIt->second->getDisplayName();

						if (UI::beginCombo("##language", curr.c_str()))
						{
							if (UI::selectable(getString("auto"), config.language == "auto"))
								config.language = "auto";

							for (const auto& [code, language] : Localization::languages)
							{
								const bool selected = curr == code;
								std::string str = language->getDisplayName();

								if (UI::selectable(str.c_str(), selected))
									config.language = code;
							}

							ImGui::EndCombo();
						}

						UI::endPropertyColumns();
					}

					if (UI::collapsingHeader(getString("theme"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						UI::beginPropertyColumns();
						UI::addSelectProperty(getString("base_theme"), config.baseTheme, baseThemes, (int)BaseTheme::BASE_THEME_MAX);
						UI::addSliderProperty(getString("ui_font_size"), config.uiFontSize, MIN_UI_FONT_SIZE, MAX_UI_FONT_SIZE, "%.0f px", 1.0f, 2.0f);
						UI::endPropertyColumns();

						ImGui::TextWrapped(getString("accent_color_help"));
						ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x + 3, 15));
						ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.5f);

						for (int i = 0; i < UI::accentColors.size(); ++i)
						{
							bool apply = false;
							std::string id = i == config.accentColor ? ICON_FA_CHECK : i == 0 ? "C" : "##" + std::to_string(i);
							ImGui::PushStyleColor(ImGuiCol_Button, UI::accentColors[i]);
							ImGui::PushStyleColor(ImGuiCol_ButtonHovered, UI::accentColors[i]);
							ImGui::PushStyleColor(ImGuiCol_ButtonActive, UI::accentColors[i]);

							apply = ImGui::Button(id.c_str(), UI::btnNormal);
							if (apply)
								Audio::requestUISound(Audio::UISound::Select);

							ImGui::PopStyleColor(3);

							if ((i < UI::accentColors.size() - 1) && ImGui::GetCursorPosX() < ImGui::GetWindowSize().x - UI::btnNormal.x - 50.0f)
								ImGui::SameLine();

							if (apply)
								config.accentColor = i;
						}
						ImGui::PopStyleVar(2);

						ImVec4& customColor = UI::accentColors[0];
						float col[]{ customColor.x, customColor.y, customColor.z };
						static ColorDisplay displayMode = ColorDisplay::HEX;

						ImGui::Separator();
						ImGui::Text(getString("select_accent_color"));
						UI::beginPropertyColumns();
						UI::propertyLabel(getString("display_mode"));
						if (UI::beginCombo("##color_display_mode", colorDisplayStr[(int)displayMode]))
						{
							for (int i = 0; i < 3; ++i)
							{
								const bool selected = (int)displayMode == i;
								if (UI::selectable(colorDisplayStr[i], selected))
									displayMode = (ColorDisplay)i;
							}

							ImGui::EndCombo();
						}
						ImGui::NextColumn();
						UI::propertyLabel(getString("custom_color"));

						ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x + 3, 15));
						ImGuiColorEditFlags flags = 1 << (20 + (int)displayMode);
						if (ImGui::ColorEdit3("##custom_accent_color", col, flags))
							customColor.x = col[0]; customColor.y = col[1]; customColor.z = col[2];

						UI::endPropertyColumns();
						ImGui::PopStyleVar();
					}

					if (UI::collapsingHeader(getString("video"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						bool vsync = Application::windowState.vsync;
						UI::beginPropertyColumns();
						UI::addCheckboxProperty(getString("vsync"), Application::windowState.vsync);
						UI::endPropertyColumns();

						if (vsync != Application::windowState.vsync)
							glfwSwapInterval(Application::windowState.vsync ? 1 : 0);
					}

					if (UI::collapsingHeader(getString("audio"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						UI::beginPropertyColumns();
						UI::addCheckboxProperty(getString("ui_sounds"), config.uiSounds);
						UI::endPropertyColumns();

						if (config.uiSounds != context.audio.isUISoundsEnabled())
							context.audio.setUISoundsEnabled(config.uiSounds);
					}

					ImGui::EndChild();
					ImGui::EndTabItem();
				}

				if (UI::beginTabItem(IMGUI_TITLE("", "timeline")))
				{
					ImGui::BeginChild("##settings_tab_timeline", tabChildWindowSize, ImGuiChildFlags_Borders);
					if (UI::collapsingHeader(getString("timeline"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						UI::beginPropertyColumns();
						UI::addCheckboxProperty(getString("match_timeline_size_to_window"), config.matchTimelineSizeToScreen);
						UI::addCheckboxProperty(getString("match_notes_size_to_timeline"), config.matchNotesSizeToTimeline);
						UI::addIntProperty(getString("lane_width"), config.timelineWidth, "%dpx", MIN_LANE_WIDTH, MAX_LANE_WIDTH);
						
						UI::addIntProperty(getString("notes_height"), config.notesHeight, "%dpx", MIN_NOTES_HEIGHT, MAX_NOTES_HEIGHT);
						ImGui::Separator();

						UI::addCheckboxProperty(getString("draw_waveform"), config.drawWaveform);
						UI::addCheckboxProperty(getString("return_to_last_tick"), config.returnToLastSelectedTickOnPause);
						UI::addCheckboxProperty(getString("cursor_auto_scroll"), config.followCursorInPlayback);
						UI::addPercentSliderProperty(getString("cursor_auto_scroll_amount"), config.cursorPositionThreshold);
						UI::endPropertyColumns();
					}

					if (UI::collapsingHeader(getString("scrolling"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						UI::beginPropertyColumns();
						UI::addFloatProperty(getString("scroll_speed_normal"), config.scrollSpeedNormal, "%.1fx");
						UI::addFloatProperty(getString("scroll_speed_shift"), config.scrollSpeedShift, "%.1fx");
						config.scrollSpeedNormal = std::max(0.1f, config.scrollSpeedNormal);
						config.scrollSpeedShift = std::max(0.1f, config.scrollSpeedShift);
						ImGui::Separator();

						UI::addCheckboxProperty(getString("use_smooth_scroll"), config.useSmoothScrolling);
						UI::addSliderProperty(getString("smooth_scroll_time"), config.smoothScrollingTime, 10.0f, 150.0f, "%.2fms", 1.0f, 10.0f);
						UI::endPropertyColumns();
					}

					if (UI::collapsingHeader(getString("audio"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						UI::beginPropertyColumns();
						UI::addCheckboxProperty(getString("timeline_sounds"), config.timelineSounds);
						drawNotesSESelector();
						UI::endPropertyColumns();

						if (config.timelineSounds != context.audio.isTimelineSoundsEnabled())
							context.audio.setTimelineSoundsEnabled(config.timelineSounds);
					}

					if (UI::collapsingHeader(getString("background"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						UI::beginPropertyColumns();
						UI::addCheckboxProperty(getString("draw_background"), config.drawBackground);

						std::string backgroundFile = config.backgroundImage;
						int result = UI::addFileProperty(getString("background_image"), backgroundFile);
						if (result == 1)
						{
							config.backgroundImage = backgroundFile;
							isBackgroundChangePending = true;
						}
						else if (result == 2)
						{
							IO::FileDialog fileDialog{};
							fileDialog.title = "Open Image File";
							fileDialog.filters = { IO::imageFilter, IO::allFilter };
							fileDialog.parentWindowHandle = Application::windowState.windowHandle;

							if (fileDialog.openFile() == IO::FileDialogResult::OK)
							{
								config.backgroundImage = fileDialog.outputFilename;
								isBackgroundChangePending = true;
							}
						}

						UI::addPercentSliderProperty(getString("background_brightnes"), config.backgroundBrightness);
						ImGui::Separator();

						UI::addPercentSliderProperty(getString("lanes_opacity"), config.laneOpacity);
						UI::endPropertyColumns();
					}

					ImGui::EndChild();
					ImGui::EndTabItem();
				}

				if (UI::beginTabItem(IMGUI_TITLE("", "preview")))
				{
					ImGui::BeginChild("##settings_tab_preview", tabChildWindowSize, ImGuiChildFlags_Borders);
					if (UI::collapsingHeader(getString("general"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						UI::beginPropertyColumns();
						UI::addSliderProperty(getString("notes_speed"), config.pvNoteSpeed, 1, 12, "%.2f");
						UI::addCheckboxProperty(getString("mirror_score"), config.pvMirrorScore);
						UI::addCheckboxProperty(getString("preview_draw_toolbar"), config.pvDrawToolbar);
						UI::addCheckboxProperty(getString("preview_draw_score_hud"), config.pvDrawScoreHud);
						UI::addCheckboxProperty(getString("preview_draw_life_hud"), config.pvDrawLifeHud);
						UI::addCheckboxProperty(getString("preview_draw_combo"), config.pvDrawCombo);
						UI::addCheckboxProperty(getString("preview_draw_perfect"), config.pvDrawPerfect);
						static const char* const previewJudgeTypes[] = {
							"judge_perfect", "judge_great", "judge_good", "judge_bad", "judge_miss", "judge_auto"
						};
						UI::addSelectProperty(getString("preview_judge"), config.pvJudgeType, previewJudgeTypes, arrayLength(previewJudgeTypes));
						static const char* const liveModes[] = { "live_mode_solo", "live_mode_multi" };
						UI::addSelectProperty(getString("live_mode"), config.pvLiveMode, liveModes, arrayLength(liveModes));
						if (config.pvLiveMode == 1)
						{
							static const char* const feverTypes[] = { "fever_type_fever", "fever_type_super" };
							UI::addSelectProperty(getString("fever_type"), config.pvFeverType, feverTypes, arrayLength(feverTypes));
						}
						UI::endPropertyColumns();
					}

					drawSkillTagSettings();
					drawAutoLiveSettings();
					if (config.pvLiveMode == 1)
						drawMultiLiveSettings();

					if (UI::collapsingHeader(getString("background"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						UI::beginPropertyColumns();
						UI::addCheckboxProperty(getString("draw_background"), config.drawBackground);

						std::string backgroundFile = config.backgroundImage;
						int result = UI::addFileProperty(getString("background_image"), backgroundFile);
						if (result == 1)
						{
							config.backgroundImage = backgroundFile;
							isBackgroundChangePending = true;
						}
						else if (result == 2)
						{
							IO::FileDialog fileDialog{};
							fileDialog.title = "Open Image File";
							fileDialog.filters = { IO::imageFilter, IO::allFilter };
							fileDialog.parentWindowHandle = Application::windowState.windowHandle;

							if (fileDialog.openFile() == IO::FileDialogResult::OK)
							{
								config.backgroundImage = fileDialog.outputFilename;
								isBackgroundChangePending = true;
							}
						}

						UI::addPercentSliderProperty(getString("background_brightnes"), config.pvBackgroundBrightness);
						ImGui::Separator();

						UI::addPercentSliderProperty(getString("stage_opacity"), config.pvStageOpacity);
						UI::addPercentSliderProperty(getString("stage_cover"), config.pvStageCover);
						UI::endPropertyColumns();
					}

					if (UI::collapsingHeader(getString("music_video"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						UI::beginPropertyColumns();
						UI::addCheckboxProperty(getString("music_video_span_full_width"), config.pvMusicVideoSpanFullWidth);
						UI::addCheckboxProperty(getString("music_video_line"), config.pvMusicVideoLine);
						UI::endPropertyColumns();
					}

					if (UI::collapsingHeader(getString("audio"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						UI::beginPropertyColumns();
						drawNotesSESelector();
						UI::endPropertyColumns();
					}
					
					if (UI::collapsingHeader(getString("visuals"), ImGuiTreeNodeFlags_DefaultOpen))
					{
						const std::vector<std::string>& noteSkinNames = noteSkins.getSkinNames();

						ImGui::Text(getString("notes_skin"));
						if (noteSkins.count() > 1)
						{
							float spacing = ImGui::GetContentRegionAvail().x * 0.5f;
							if (UI::radioButton(getString(noteSkinNames[0]), config.notesSkin == 0))
								config.notesSkin = 0;

							ImGui::SameLine(spacing);
							if (UI::radioButton(getString(noteSkinNames[1]), config.notesSkin == 1))
								config.notesSkin = 1;

							ImGui::Separator();
						}

						{
							float spacing = ImGui::GetContentRegionAvail().x * 0.5f;
							ImGui::Text(getString("notes_effect"));
							if (UI::radioButton(getString("effects_normal"), config.pvEffectsProfile == 0))
								setEffectsProfile(0);

							ImGui::SameLine(spacing);
							if (UI::radioButton(getString("effects_reduced"), config.pvEffectsProfile == 1))
								setEffectsProfile(1);

							ImGui::Separator();
						}

						UI::beginPropertyColumns();
						UI::addCheckboxProperty(getString("flicks_animation"), config.pvFlickAnimation);
						UI::addCheckboxProperty(getString("holds_animation"), config.pvHoldAnimation);
						UI::addCheckboxProperty(getString("simultaneous_lines"), config.pvSimultaneousLine);
						ImGui::Separator();

						float hold_alpha = config.pvHoldAlpha * 100.f;
						UI::addSliderProperty(getString("holds_alpha"), hold_alpha, 10, 100, "%g%%", 1.0f, 10.0f);
						config.pvHoldAlpha = hold_alpha / 100.f;

						float guide_alpha = config.pvGuideAlpha * 100.f;
						UI::addSliderProperty(getString("guides_alpha"), guide_alpha, 10, 100, "%g%%", 1.0f, 10.0f);
						config.pvGuideAlpha = guide_alpha / 100.f;
						
						UI::endPropertyColumns();
					}
					
					ImGui::EndChild();
					ImGui::EndTabItem();
				}

				if (UI::beginTabItem(IMGUI_TITLE("", "key_config")))
				{
					ImGui::BeginChild("##settings_tab_key_config", tabChildWindowSize, ImGuiChildFlags_Borders);
					updateKeyConfig(bindings, sizeof(bindings) / sizeof(MultiInputBinding*));
					
					ImGui::EndChild();
					ImGui::EndTabItem();
				}
			}

			ImGui::EndTabBar();
			ImGui::SetCursorPos(confirmBtnPos);
			if (UI::button("OK", ImVec2(100, UI::btnNormal.y - 5)))
				ImGui::CloseCurrentPopup();

			drawSkillCardBrowser();

			ImGui::EndPopup();
		}

		ImGui::PopStyleVar();
		return DialogResult::None;
	}
}
