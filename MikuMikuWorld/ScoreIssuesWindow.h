#pragma once
#include "ScoreIssues.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace MikuMikuWorld
{
	class ScoreContext;
	class ScoreEditorTimeline;

	class ScoreIssuesWindow
	{
	private:
		IssueTargetFormat format{ IssueTargetFormat::Sus };
		bool autoDetect{ true };
		bool detectRequested{ false };
		bool hasDetected{ false };
		uint64_t checkedSignature{};
		uint64_t lastSeenSignature{};
		float autoDetectTimer{ 0.0f };

		bool showErrors{ true };
		bool showWarnings{ true };
		bool showNotes{ true };
		int categoryFilter{ -1 };
		std::array<bool, static_cast<size_t>(IssueCategory::IssueCategoryCount)> categoryEnabled{ true, true, true, true, true };

		std::string search;
		std::vector<Issue> issues;
		int selectedIssue{ -1 };

		void detect(const ScoreContext& context);
		bool isIssueVisible(const Issue& issue) const;

	public:
		void update(ScoreContext& context, ScoreEditorTimeline& timeline);
		void reset();
	};
}
