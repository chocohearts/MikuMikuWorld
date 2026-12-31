#pragma once
#include "Score.h"
#include <cstdint>
#include <string>
#include <vector>

namespace MikuMikuWorld
{
	enum class IssueSeverity : uint8_t
	{
		Error,
		Warning,
		Note
	};

	enum class IssueCategory : uint8_t
	{
		Structure,
		Metadata,
		Events,
		Notes,
		Format,
		IssueCategoryCount
	};

	enum class IssueTargetFormat : uint8_t
	{
		Sus,
		LevelData,
		Json,
		IssueTargetFormatCount
	};

	constexpr int ISSUE_NO_TICK = INT32_MIN;
	constexpr int ISSUE_NO_NOTE = -1;

	struct Issue
	{
		IssueSeverity severity{ IssueSeverity::Note };
		IssueCategory category{ IssueCategory::Structure };

		// Timeline location. ISSUE_NO_TICK means the issue is not tied to a tick.
		int tick{ ISSUE_NO_TICK };

		// Playfield lanes covered by the issue (0-based, inclusive). Negative when there is no track.
		int laneStart{ -1 };
		int laneEnd{ -1 };

		// Note ID to select when the issue is clicked. ISSUE_NO_NOTE when not tied to a note.
		int noteId{ ISSUE_NO_NOTE };

		std::string title;
		std::string detail;

		inline bool hasTick() const { return tick != ISSUE_NO_TICK; }
		inline bool hasTrack() const { return laneStart >= 0 && laneEnd >= laneStart; }
	};

	// Checks a chart the way it is exported to the given target format.
	std::vector<Issue> detectScoreIssues(const Score& score, const ScoreMetadata& metadata, IssueTargetFormat format);

	// Cheap hash of every chart field used by the checks. Used to know when to check again.
	uint64_t calculateIssuesSignature(const Score& score, const ScoreMetadata& metadata);

	// Measure that contains the tick, or -1 when the time signatures are missing or invalid.
	int getMeasureForTick(const Score& score, int tick);
}
