#include "ScoreIssuesWindow.h"
#include "ScoreContext.h"
#include "ScoreEditorTimeline.h"
#include "UI.h"
#include "IO.h"
#include "Localization.h"
#include "ImGui/imgui_stdlib.h"
#include <algorithm>
#include <cctype>

namespace MikuMikuWorld
{
	namespace
	{
		// Severity colors from main.css: red (#ff2b2b), orange (#ffbb00) and blue (#00ccbb).
		constexpr ImVec4 issueErrorColor{ 1.00f, 0.169f, 0.169f, 1.0f };
		constexpr ImVec4 issueWarningColor{ 1.00f, 0.733f, 0.000f, 1.0f };
		constexpr ImVec4 issueNoteColor{ 0.000f, 0.800f, 0.733f, 1.0f };

		const char* severityIcon(IssueSeverity severity)
		{
			switch (severity)
			{
			case IssueSeverity::Error: return ICON_FA_TIMES_CIRCLE;
			case IssueSeverity::Warning: return ICON_FA_EXCLAMATION_TRIANGLE;
			default: return ICON_FA_INFO_CIRCLE;
			}
		}

		const ImVec4& severityColor(IssueSeverity severity)
		{
			switch (severity)
			{
			case IssueSeverity::Error: return issueErrorColor;
			case IssueSeverity::Warning: return issueWarningColor;
			default: return issueNoteColor;
			}
		}

		const char* severitySingularKey(IssueSeverity severity)
		{
			switch (severity)
			{
			case IssueSeverity::Error: return "issues_error";
			case IssueSeverity::Warning: return "issues_warning";
			default: return "issues_note";
			}
		}

		const char* categoryKey(IssueCategory category)
		{
			switch (category)
			{
			case IssueCategory::Structure: return "issues_category_structure";
			case IssueCategory::Metadata: return "issues_category_metadata";
			case IssueCategory::Events: return "issues_category_events";
			case IssueCategory::Notes: return "issues_category_notes";
			default: return "issues_category_format";
			}
		}

		const char* formatKey(IssueTargetFormat format)
		{
			switch (format)
			{
			case IssueTargetFormat::Sus: return "issues_format_sus";
			case IssueTargetFormat::LevelData: return "issues_format_leveldata";
			default: return "issues_format_json";
			}
		}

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

		std::string formatTrack(const Issue& issue)
		{
			if (!issue.hasTrack())
				return {};
			if (issue.laneEnd <= issue.laneStart)
				return std::to_string(issue.laneStart + 1);
			return IO::formatString("%d-%d", issue.laneStart + 1, issue.laneEnd + 1);
		}

		// Shorten text to fit maxWidth on one line. Never cuts a UTF-8 character in half.
		std::string ellipsizeText(const std::string& text, float maxWidth)
		{
			if (text.empty() || maxWidth <= 0.0f)
				return {};

			if (ImGui::CalcTextSize(text.c_str()).x <= maxWidth)
				return text;

			const char* ellipsis = "...";
			const float budget = maxWidth - ImGui::CalcTextSize(ellipsis).x;
			if (budget <= 0.0f)
				return {};

			size_t end = 0;
			while (end < text.size())
			{
				size_t next = end + 1;
				const unsigned char lead = static_cast<unsigned char>(text[end]);
				if ((lead & 0xE0) == 0xC0)
					next = end + 2;
				else if ((lead & 0xF0) == 0xE0)
					next = end + 3;
				else if ((lead & 0xF8) == 0xF0)
					next = end + 4;
				if (next > text.size())
					next = text.size();

				if (ImGui::CalcTextSize(text.c_str(), text.c_str() + next).x > budget)
					break;

				end = next;
			}

			if (end == 0)
				return ellipsis;

			std::string result = text.substr(0, end);
			result += ellipsis;
			return result;
		}

		void drawSeverityButtonStyle(bool active)
		{
			if (!active)
				return;

			const ImVec4* colors = ImGui::GetStyle().Colors;
			ImGui::PushStyleColor(ImGuiCol_Button, colors[ImGuiCol_CheckMark]);
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colors[ImGuiCol_CheckMark]);
		}

		void popSeverityButtonStyle(bool active)
		{
			if (active)
				ImGui::PopStyleColor(2);
		}

		// Go to the issue position in the Notes Timeline and select its note, if it has one.
		void showIssueInTimeline(ScoreContext& context, ScoreEditorTimeline& timeline, const Issue& issue, bool& timelineFocusRequested)
		{
			if (!issue.hasTick())
				return;

			const int targetTick = std::max(0, issue.tick);
			context.currentTick = targetTick;
			if (issue.noteId != ISSUE_NO_NOTE && context.score.notes.find(issue.noteId) != context.score.notes.end())
			{
				context.selectedNotes.clear();
				context.selectedNotes.insert(issue.noteId);
			}
			timeline.scrollToTick(targetTick);
			ImGui::SetWindowFocus("###notes_timeline");
			timelineFocusRequested = true;
		}
	}

	void ScoreIssuesWindow::reset()
	{
		issues.clear();
		selectedIssue = -1;
		hasDetected = false;
		detectRequested = false;
		checkedSignature = 0;
		lastSeenSignature = 0;
		autoDetectTimer = 0.0f;
	}

	void ScoreIssuesWindow::detect(const ScoreContext& context)
	{
		const ScoreMetadata metadata = context.workingData.toScoreMetadata();
		checkedSignature = calculateIssuesSignature(context.score, metadata);
		lastSeenSignature = checkedSignature;
		hasDetected = true;

		const bool hadSelection = selectedIssue >= 0 && selectedIssue < static_cast<int>(issues.size());
		Issue previous;
		if (hadSelection)
			previous = issues[selectedIssue];

		issues = detectScoreIssues(context.score, metadata, format);
		selectedIssue = -1;

		if (hadSelection)
		{
			for (int i = 0; i < static_cast<int>(issues.size()); ++i)
			{
				const Issue& candidate = issues[i];
				if (candidate.severity == previous.severity &&
					candidate.category == previous.category &&
					candidate.tick == previous.tick &&
					candidate.laneStart == previous.laneStart &&
					candidate.laneEnd == previous.laneEnd &&
					candidate.title == previous.title)
				{
					selectedIssue = i;
					break;
				}
			}
		}
	}

	bool ScoreIssuesWindow::isIssueVisible(const Issue& issue) const
	{
		if (issue.severity == IssueSeverity::Error && !showErrors)
			return false;
		if (issue.severity == IssueSeverity::Warning && !showWarnings)
			return false;
		if (issue.severity == IssueSeverity::Note && !showNotes)
			return false;
		if (categoryFilter >= 0 && static_cast<int>(issue.category) != categoryFilter)
			return false;
		if (!categoryEnabled[static_cast<size_t>(issue.category)])
			return false;

		if (!search.empty())
		{
			const std::string needle = toLowerCopy(search);
			const std::string category = getString(categoryKey(issue.category));
			const std::string track = formatTrack(issue);
			const bool matches = containsCaseInsensitive(issue.title, needle) ||
				containsCaseInsensitive(issue.detail, needle) ||
				containsCaseInsensitive(category, needle) ||
				containsCaseInsensitive(track, needle);
			if (!matches)
				return false;
		}

		return true;
	}

	bool ScoreIssuesWindow::consumeTimelineFocusRequest()
	{
		const bool requested = timelineFocusRequested;
		timelineFocusRequested = false;
		return requested;
	}

	void ScoreIssuesWindow::update(ScoreContext& context, ScoreEditorTimeline& timeline, bool* p_open)
	{
		const ScoreMetadata metadata = context.workingData.toScoreMetadata();
		const uint64_t signature = calculateIssuesSignature(context.score, metadata);

		if (autoDetect)
		{
			if (signature != lastSeenSignature)
			{
				lastSeenSignature = signature;
				autoDetectTimer = 0.0f;
			}

			if (!hasDetected || signature != checkedSignature)
			{
				autoDetectTimer += ImGui::GetIO().DeltaTime;
				if (autoDetectTimer >= 0.25f)
					detectRequested = true;
			}
		}

		if (detectRequested)
		{
			detect(context);
			detectRequested = false;
			autoDetectTimer = 0.0f;
		}

		if (!ImGui::Begin(IMGUI_TITLE(ICON_FA_CLIPBOARD_LIST, "issues"), p_open, ImGuiWindowFlags_Static))
		{
			ImGui::End();
			return;
		}

		const ImGuiStyle& style = ImGui::GetStyle();
		const bool stale = hasDetected && signature != checkedSignature;

		int errorCount = 0;
		int warningCount = 0;
		int noteCount = 0;
		for (const Issue& issue : issues)
		{
			switch (issue.severity)
			{
			case IssueSeverity::Error: ++errorCount; break;
			case IssueSeverity::Warning: ++warningCount; break;
			default: ++noteCount; break;
			}
		}

		// Summary row: counts on the left, action buttons on the right.
		const std::string detectLabel = IO::concat(ICON_FA_SYNC_ALT, " ", getString("issues_detect"));
		const std::string autoLabel = IO::concat(ICON_FA_CHECK, " ", getString("issues_auto"));
		const float gearWidth = ImGui::GetFrameHeight();
		const float buttonsWidth =
			ImGui::CalcTextSize(detectLabel.c_str()).x + style.FramePadding.x * 2.0f +
			ImGui::CalcTextSize(autoLabel.c_str()).x + style.FramePadding.x * 2.0f +
			gearWidth + style.ItemSpacing.x * 2.0f;

		ImGui::AlignTextToFramePadding();
		ImGui::PushStyleColor(ImGuiCol_Text, issueErrorColor);
		ImGui::Text("%s %d %s", ICON_FA_TIMES_CIRCLE, errorCount, getString("issues_errors"));
		ImGui::PopStyleColor();

		ImGui::SameLine(0.0f, 12.0f);
		ImGui::PushStyleColor(ImGuiCol_Text, issueWarningColor);
		ImGui::Text("%s %d %s", ICON_FA_EXCLAMATION_TRIANGLE, warningCount, getString("issues_warnings"));
		ImGui::PopStyleColor();

		ImGui::SameLine(0.0f, 12.0f);
		ImGui::PushStyleColor(ImGuiCol_Text, issueNoteColor);
		ImGui::Text("%s %d %s", ICON_FA_INFO_CIRCLE, noteCount, getString("issues_notes"));
		ImGui::PopStyleColor();

		ImGui::SameLine(0.0f, 12.0f);
		ImGui::Text("%s %d", getString("issues_total"), static_cast<int>(issues.size()));

		if (stale)
		{
			ImGui::SameLine(0.0f, 12.0f);
			ImGui::PushStyleColor(ImGuiCol_Text, issueWarningColor);
			ImGui::TextUnformatted(getString("issues_out_of_date"));
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", getString("issues_out_of_date_tip"));
			ImGui::PopStyleColor();
		}

		const float buttonsX = ImGui::GetWindowWidth() - style.WindowPadding.x - buttonsWidth;
		const float currentEndX = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + style.ItemSpacing.x;
		ImGui::SameLine(std::max(currentEndX, buttonsX));

		if (UI::button(detectLabel.c_str()))
		{
			detectRequested = true;
			autoDetectTimer = 0.0f;
		}
		UI::tooltip(getString("issues_detect_tip"));
		ImGui::SameLine();

		drawSeverityButtonStyle(autoDetect);
		if (UI::button(autoLabel.c_str(), ImVec2(0, 0)))
		{
			autoDetect = !autoDetect;
			autoDetectTimer = 0.0f;
			if (autoDetect)
				detectRequested = true;
		}
		popSeverityButtonStyle(autoDetect);
		UI::tooltip(getString("issues_auto_tip"));
		ImGui::SameLine();

		if (UI::button(ICON_FA_COG, ImVec2(0, 0)))
			ImGui::OpenPopup("##issues_settings");
		UI::tooltip(getString("issues_settings_tip"));

		if (ImGui::BeginPopup("##issues_settings"))
		{
			ImGui::TextUnformatted(getString("issues_categories"));
			ImGui::Separator();
			for (int i = 0; i < static_cast<int>(IssueCategory::IssueCategoryCount); ++i)
			{
				ImGui::PushID(i);
				ImGui::MenuItem(getString(categoryKey(static_cast<IssueCategory>(i))), nullptr, &categoryEnabled[static_cast<size_t>(i)]);
				ImGui::PopID();
			}
			ImGui::EndPopup();
		}

		// Target file type
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(getString("issues_file_type"));
		UI::tooltip(getString("issues_file_type_tip"));
		ImGui::SameLine();

		for (int i = 0; i < static_cast<int>(IssueTargetFormat::IssueTargetFormatCount); ++i)
		{
			if (i > 0)
				ImGui::SameLine();

			const bool active = static_cast<int>(format) == i;
			drawSeverityButtonStyle(active);
			if (UI::button(getString(formatKey(static_cast<IssueTargetFormat>(i)))) && !active)
			{
				format = static_cast<IssueTargetFormat>(i);
				detectRequested = true;
				autoDetectTimer = 0.0f;
			}
			popSeverityButtonStyle(active);
		}

		// Severity filters and category filter
		const std::string errorsLabel = IO::concat(getString("issues_errors"), "##issues_errors");
		const std::string warningsLabel = IO::concat(getString("issues_warnings"), "##issues_warnings");
		const std::string notesLabel = IO::concat(getString("issues_notes"), "##issues_notes");

		ImGui::PushStyleColor(ImGuiCol_Text, issueErrorColor);
		ImGui::Checkbox(errorsLabel.c_str(), &showErrors);
		ImGui::PopStyleColor();
		ImGui::SameLine(0.0f, 10.0f);

		ImGui::PushStyleColor(ImGuiCol_Text, issueWarningColor);
		ImGui::Checkbox(warningsLabel.c_str(), &showWarnings);
		ImGui::PopStyleColor();
		ImGui::SameLine(0.0f, 10.0f);

		ImGui::PushStyleColor(ImGuiCol_Text, issueNoteColor);
		ImGui::Checkbox(notesLabel.c_str(), &showNotes);
		ImGui::PopStyleColor();
		ImGui::SameLine(0.0f, 10.0f);

		const char* categoryPreview = categoryFilter < 0 ?
			getString("issues_all_categories") :
			getString(categoryKey(static_cast<IssueCategory>(categoryFilter)));
		ImGui::SetNextItemWidth(std::max(110.0f, ImGui::GetContentRegionAvail().x));
		if (UI::beginCombo("##issues_category_filter", categoryPreview))
		{
			if (ImGui::Selectable(getString("issues_all_categories"), categoryFilter < 0))
				categoryFilter = -1;

			for (int i = 0; i < static_cast<int>(IssueCategory::IssueCategoryCount); ++i)
			{
				const bool selected = categoryFilter == i;
				if (ImGui::Selectable(getString(categoryKey(static_cast<IssueCategory>(i))), selected))
					categoryFilter = i;
				if (selected)
					ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}

		// Search field
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, style.ItemSpacing.y));
		ImGui::PushStyleColor(ImGuiCol_Button, style.Colors[ImGuiCol_FrameBg]);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, style.Colors[ImGuiCol_FrameBgHovered]);

		const float clearButtonWidth = std::max(UI::btnSmall.x, ImGui::GetFrameHeight());
		const std::string searchHint = IO::concat(ICON_FA_SEARCH, " ", getString("issues_search"));
		ImGui::SetNextItemWidth(std::max(60.0f, ImGui::GetContentRegionAvail().x - clearButtonWidth - 2.0f));
		ImGui::InputTextWithHint("##issues_search", searchHint.c_str(), &search);
		ImGui::SameLine();
		if (UI::button(ICON_FA_TIMES, ImVec2(clearButtonWidth, ImGui::GetFrameHeight())))
			search.clear();

		ImGui::PopStyleColor(2);
		ImGui::PopStyleVar();

		// Issue table
		const float detailHeight = std::clamp(ImGui::GetContentRegionAvail().y * 0.28f, ImGui::GetFrameHeight() * 3.0f, ImGui::GetFrameHeight() * 7.0f);
		const float tableHeight = std::max(ImGui::GetFrameHeight() * 2.0f, ImGui::GetContentRegionAvail().y - detailHeight - style.ItemSpacing.y);

		constexpr ImGuiTableFlags tableFlags =
			ImGuiTableFlags_BordersOuter |
			ImGuiTableFlags_BordersInnerV |
			ImGuiTableFlags_BordersInnerH |
			ImGuiTableFlags_ScrollY |
			ImGuiTableFlags_RowBg |
			ImGuiTableFlags_Resizable;

		if (ImGui::BeginTable("##issues_table", 6, tableFlags, ImVec2(0.0f, tableHeight)))
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("##issue_icon", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, ImGui::GetFontSize() + 12.0f);
			ImGui::TableSetupColumn(getString("issues_description"), ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupColumn(getString("issues_measure"), ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 3.0f);
			ImGui::TableSetupColumn(getString("issues_tick"), ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 3.0f);
			ImGui::TableSetupColumn(getString("issues_track"), ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 3.0f);
			ImGui::TableSetupColumn(getString("issues_category"), ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 4.5f);
			ImGui::TableHeadersRow();

			// Every issue row has two lines: the title and a short description preview.
			const float rowLineHeight = ImGui::GetTextLineHeight();
			const float rowContentHeight = rowLineHeight * 2.0f + style.ItemSpacing.y;
			const float rowHeight = rowContentHeight + style.CellPadding.y * 2.0f;

			int visibleCount = 0;
			for (int i = 0; i < static_cast<int>(issues.size()); ++i)
			{
				const Issue& issue = issues[i];
				if (!isIssueVisible(issue))
					continue;

				++visibleCount;
				ImGui::PushID(i);
				ImGui::TableNextRow(0, rowHeight);

				ImGui::TableSetColumnIndex(0);
				ImGui::PushStyleColor(ImGuiCol_Text, severityColor(issue.severity));
				ImGui::TextUnformatted(severityIcon(issue.severity));
				ImGui::PopStyleColor();

				ImGui::TableSetColumnIndex(1);
				ImGui::TextUnformatted(issue.title.c_str());
				ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[ImGuiCol_TextDisabled]);
				const std::string detailPreview = ellipsizeText(issue.detail, ImGui::GetContentRegionAvail().x);
				ImGui::TextUnformatted(detailPreview.c_str());
				ImGui::PopStyleColor();

				ImGui::TableSetColumnIndex(2);
				const int measure = issue.hasTick() ? getMeasureForTick(context.score, issue.tick) : -1;
				if (measure >= 0)
					ImGui::Text("%d", measure);
				else
					ImGui::TextUnformatted("-");

				ImGui::TableSetColumnIndex(3);
				if (issue.hasTick())
					ImGui::Text("%d", issue.tick);
				else
					ImGui::TextUnformatted("-");

				ImGui::TableSetColumnIndex(4);
				const std::string track = formatTrack(issue);
				ImGui::TextUnformatted(track.c_str());

				ImGui::TableSetColumnIndex(5);
				ImGui::TextUnformatted(getString(categoryKey(issue.category)));

				// Submit the selectable last from a fresh column so it covers the whole row box,
				// while the text above stays on the first line.
				ImGui::TableSetColumnIndex(0);
				if (ImGui::Selectable("##issue_row", selectedIssue == i,
					ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick,
					ImVec2(0.0f, rowContentHeight)))
				{
					selectedIssue = i;

					if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
						showIssueInTimeline(context, timeline, issue, timelineFocusRequested);
				}

				const bool rowHovered = ImGui::IsItemHovered();
				const bool rowHeld = ImGui::IsItemActive();
				if (selectedIssue == i || rowHovered || rowHeld)
				{
					const ImU32 rowBg = ImGui::GetColorU32((rowHeld && rowHovered) ? ImGuiCol_HeaderActive : rowHovered ? ImGuiCol_HeaderHovered : ImGuiCol_Header);
					ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, rowBg);
				}

				ImGui::PopID();
			}

			if (visibleCount == 0)
			{
				const char* emptyText = !hasDetected ? getString("issues_press_detect") :
					(issues.empty() ? getString("issues_none") : getString("issues_no_match"));

				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0);
				ImGui::AlignTextToFramePadding();
				ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[ImGuiCol_TextDisabled]);
				ImGui::TextUnformatted(emptyText);
				ImGui::PopStyleColor();
			}

			ImGui::EndTable();
		}

		// Detail panel for the selected issue
		if (ImGui::BeginChild("##issue_details", ImVec2(0.0f, detailHeight), ImGuiChildFlags_Borders))
		{
			if (selectedIssue >= 0 && selectedIssue < static_cast<int>(issues.size()))
			{
				const Issue& issue = issues[selectedIssue];

				// Title on the left, "Show in Timeline" button on the right of the same line.
				const std::string showLabel = IO::concat(ICON_FA_MUSIC, " ", getString("issues_show_in_timeline"));
				const float showButtonWidth = ImGui::CalcTextSize(showLabel.c_str()).x + style.FramePadding.x * 2.0f;
				const ImVec2 contentStart = ImGui::GetCursorPos();
				const float contentWidth = ImGui::GetContentRegionAvail().x;
				const float titleWidth = std::max(60.0f, contentWidth - showButtonWidth - style.ItemSpacing.x);

				ImGui::PushStyleColor(ImGuiCol_Text, severityColor(issue.severity));
				ImGui::PushTextWrapPos(contentStart.x + titleWidth);
				ImGui::Text("%s %s: %s", severityIcon(issue.severity), getString(severitySingularKey(issue.severity)), issue.title.c_str());
				ImGui::PopTextWrapPos();
				ImGui::PopStyleColor();
				const float afterTitleY = ImGui::GetCursorPosY();

				ImGui::SetCursorPos(ImVec2(contentStart.x + std::max(0.0f, contentWidth - showButtonWidth), contentStart.y));
				ImGui::BeginDisabled(!issue.hasTick());
				const bool showPressed = UI::button(showLabel.c_str());
				const bool showHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
				ImGui::EndDisabled();
				if (showPressed)
					showIssueInTimeline(context, timeline, issue, timelineFocusRequested);
				if (showHovered)
					ImGui::SetTooltip("%s", getString(issue.hasTick() ? "issues_show_in_timeline_tip" : "issues_show_in_timeline_no_tick_tip"));

				// Continue below the title or the button, whichever is lower.
				ImGui::SetCursorPos(ImVec2(contentStart.x, std::max(afterTitleY, ImGui::GetCursorPosY())));

				std::string meta = getString("issues_category");
				meta += ": ";
				meta += getString(categoryKey(issue.category));

				if (issue.hasTick())
				{
					const int measure = getMeasureForTick(context.score, issue.tick);
					meta += "  |  ";
					meta += getString("issues_measure");
					meta += ": ";
					meta += measure >= 0 ? std::to_string(measure) : std::string("-");
					meta += "  |  ";
					meta += getString("issues_tick");
					meta += ": ";
					meta += std::to_string(issue.tick);
				}
				else
				{
					meta += "  |  ";
					meta += getString("issues_tick");
					meta += ": -";
				}

				const std::string track = formatTrack(issue);
				if (!track.empty())
				{
					meta += "  |  ";
					meta += getString("issues_track");
					meta += ": ";
					meta += track;
				}

				ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[ImGuiCol_TextDisabled]);
				ImGui::PushTextWrapPos(0.0f);
				ImGui::TextUnformatted(meta.c_str());
				ImGui::PopTextWrapPos();
				ImGui::PopStyleColor();

				ImGui::PushTextWrapPos(0.0f);
				ImGui::TextUnformatted(issue.detail.c_str());
				ImGui::PopTextWrapPos();
			}
			else
			{
				ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[ImGuiCol_TextDisabled]);
				ImGui::PushTextWrapPos(0.0f);
				ImGui::TextUnformatted(getString("issues_select_hint"));
				ImGui::PopTextWrapPos();
				ImGui::PopStyleColor();
			}
		}
		ImGui::EndChild();

		ImGui::End();
	}
}
