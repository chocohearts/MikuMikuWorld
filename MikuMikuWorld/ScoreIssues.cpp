#include "ScoreIssues.h"
#include "Constants.h"
#include "IO.h"
#include "Localization.h"
#include "Note.h"
#include "SusExporter.h"
#include "TimelineMode.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <unordered_set>
#include <utility>

namespace MikuMikuWorld
{
	namespace
	{
		template <typename... Args>
		std::string tr(const char* key, Args&&... args)
		{
			return IO::formatString(getString(key), std::forward<Args>(args)...);
		}

		int laneStartFor(const Note& note)
		{
			return static_cast<int>(std::floor(std::max(0.0f, note.lane) + LANE_EPSILON));
		}

		int laneEndFor(const Note& note)
		{
			const float end = std::max(0.0f, note.lane) + std::max(note.width, 1.0f);
			return static_cast<int>(std::ceil(end - LANE_EPSILON)) - 1;
		}

		class IssueList
		{
		public:
			std::vector<Issue> issues;

			void add(IssueSeverity severity, IssueCategory category, int tick,
				std::string title, std::string detail, int laneStart = -1, int laneEnd = -1, int noteId = ISSUE_NO_NOTE)
			{
				Issue issue;
				issue.severity = severity;
				issue.category = category;
				issue.tick = tick;
				issue.laneStart = laneStart;
				issue.laneEnd = laneEnd;
				issue.noteId = noteId;
				issue.title = std::move(title);
				issue.detail = std::move(detail);
				issues.push_back(std::move(issue));
			}

			void addForNote(IssueSeverity severity, IssueCategory category, const Note& note,
				std::string title, std::string detail)
			{
				add(severity, category, note.tick, std::move(title), std::move(detail), laneStartFor(note), laneEndFor(note), note.ID);
			}
		};

		bool isValidTimeSignature(const TimeSignature& ts)
		{
			if (ts.numerator < MIN_TIME_SIGNATURE || ts.numerator > MAX_TIME_SIGNATURE_NUMERATOR)
				return false;
			if (ts.denominator < 1 || ts.denominator > MAX_TIME_SIGNATURE_DENOMINATOR)
				return false;
			return (ts.denominator & (ts.denominator - 1)) == 0;
		}

		bool hasValidTimeSignatures(const Score& score)
		{
			if (score.timeSignatures.empty())
				return false;
			for (const auto& [measure, ts] : score.timeSignatures)
			{
				(void)measure;
				if (!isValidTimeSignature(ts))
					return false;
			}
			return true;
		}

		void checkStructures(const Score& score, IssueList& out)
		{
			if (score.notes.empty())
				out.add(IssueSeverity::Note, IssueCategory::Structure, ISSUE_NO_TICK,
					getString("issue_no_notes"), getString("issue_no_notes_detail"));

			if (score.timeSignatures.empty())
			{
				out.add(IssueSeverity::Error, IssueCategory::Events, ISSUE_NO_TICK,
					getString("issue_no_time_signature"), getString("issue_no_time_signature_detail"));
			}
			else if (score.timeSignatures.find(0) == score.timeSignatures.end())
			{
				out.add(IssueSeverity::Warning, IssueCategory::Events, 0,
					getString("issue_time_signature_missing_initial"), getString("issue_time_signature_missing_initial_detail"));
			}
		}

		void checkMetadata(const ScoreMetadata& metadata, IssueTargetFormat format, IssueList& out)
		{
			if (metadata.title.empty())
				out.add(IssueSeverity::Warning, IssueCategory::Metadata, ISSUE_NO_TICK,
					getString("issue_title_empty"), getString("issue_title_empty_detail"));

			if (metadata.musicFile.empty())
				out.add(IssueSeverity::Note, IssueCategory::Metadata, ISSUE_NO_TICK,
					getString("issue_music_file_empty"), getString("issue_music_file_empty_detail"));

			if (format == IssueTargetFormat::Json)
			{
				if (metadata.difficulty.empty())
					out.add(IssueSeverity::Warning, IssueCategory::Metadata, ISSUE_NO_TICK,
						getString("issue_difficulty_empty"), getString("issue_difficulty_empty_detail"));

				if (metadata.musicId == 0)
					out.add(IssueSeverity::Note, IssueCategory::Metadata, ISSUE_NO_TICK,
						getString("issue_music_id_empty"), getString("issue_music_id_empty_detail"));
			}
		}

		void checkNotes(const Score& score, IssueList& out, bool& hasNonDefaultSpeedRatio)
		{
			for (const auto& [id, note] : score.notes)
			{
				(void)id;
				const NoteType type = note.getType();

				if (note.tick < 0)
					out.addForNote(IssueSeverity::Error, IssueCategory::Notes, note,
						getString("issue_note_tick_negative"), getString("issue_note_tick_negative_detail"));

				if (note.lane < static_cast<float>(MIN_LANE) - LANE_EPSILON || note.lane > static_cast<float>(MAX_LANE) + LANE_EPSILON)
				{
					out.addForNote(IssueSeverity::Error, IssueCategory::Notes, note,
						tr("issue_note_lane_out_of_range", note.lane + 1.0f), getString("issue_note_lane_out_of_range_detail"));
				}
				else if (note.width < MIN_NOTE_WIDTH - LANE_EPSILON || note.width > MAX_NOTE_WIDTH + LANE_EPSILON)
				{
					out.addForNote(IssueSeverity::Error, IssueCategory::Notes, note,
						tr("issue_note_width_out_of_range", note.width), getString("issue_note_width_out_of_range_detail"));
				}
				else if (note.lane + note.width > static_cast<float>(NUM_LANES) + LANE_EPSILON)
				{
					out.addForNote(IssueSeverity::Error, IssueCategory::Notes, note,
						getString("issue_note_out_of_bounds"),
						tr("issue_note_out_of_bounds_detail", note.lane + 1.0f, note.lane + note.width));
				}

				if (type == NoteType::Tap || type == NoteType::Hold)
				{
					if (!std::isfinite(note.speedRatio) || note.speedRatio <= 0.0f)
					{
						out.addForNote(IssueSeverity::Error, IssueCategory::Notes, note,
							getString("issue_note_invalid_speed_ratio"), getString("issue_note_invalid_speed_ratio_detail"));
					}
					else if (std::abs(note.speedRatio - 1.0f) > 0.0001f)
					{
						hasNonDefaultSpeedRatio = true;
					}
				}
			}
		}

		void checkHolds(const Score& score, IssueTargetFormat format, IssueList& out)
		{
			for (const auto& [holdId, hold] : score.holdNotes)
			{
				(void)holdId;
				const auto startIt = score.notes.find(hold.start.ID);
				const auto endIt = score.notes.find(hold.end);
				if (startIt == score.notes.end() || endIt == score.notes.end())
				{
					int tick = ISSUE_NO_TICK;
					int laneStart = -1;
					int laneEnd = -1;
					int noteId = ISSUE_NO_NOTE;

					const Note* existing = startIt != score.notes.end() ? &startIt->second :
						(endIt != score.notes.end() ? &endIt->second : nullptr);
					if (existing)
					{
						tick = existing->tick;
						laneStart = laneStartFor(*existing);
						laneEnd = laneEndFor(*existing);
						noteId = existing->ID;
					}

					out.add(IssueSeverity::Error, IssueCategory::Structure, tick,
						getString("issue_hold_missing_note"), getString("issue_hold_missing_note_detail"),
						laneStart, laneEnd, noteId);
					continue;
				}

				const Note& start = startIt->second;
				const Note& end = endIt->second;

				if (end.tick <= start.tick)
				{
					out.addForNote(IssueSeverity::Error, IssueCategory::Notes, end,
						getString("issue_hold_empty"), getString("issue_hold_empty_detail"));
				}

				int lastTick = start.tick;
				for (const HoldStep& step : hold.steps)
				{
					const auto stepIt = score.notes.find(step.ID);
					if (stepIt == score.notes.end())
					{
						out.addForNote(IssueSeverity::Error, IssueCategory::Structure, start,
							getString("issue_hold_step_missing"), getString("issue_hold_step_missing_detail"));
						continue;
					}

					const Note& stepNote = stepIt->second;
					if (stepNote.tick < start.tick || stepNote.tick > end.tick)
					{
						out.addForNote(IssueSeverity::Error, IssueCategory::Notes, stepNote,
							getString("issue_hold_step_outside"), getString("issue_hold_step_outside_detail"));
					}

					if (stepNote.tick <= lastTick)
					{
						out.addForNote(IssueSeverity::Warning, IssueCategory::Notes, stepNote,
							getString("issue_hold_duplicate_tick"), getString("issue_hold_duplicate_tick_detail"));
					}
					lastTick = std::max(lastTick, stepNote.tick);

					if (stepNote.critical != start.critical)
					{
						out.addForNote(IssueSeverity::Warning, IssueCategory::Notes, stepNote,
							getString("issue_hold_mixed_critical"), getString("issue_hold_mixed_critical_detail"));
					}
				}

				if (end.tick > start.tick && end.tick <= lastTick)
				{
					out.addForNote(IssueSeverity::Warning, IssueCategory::Notes, end,
						getString("issue_hold_duplicate_tick"), getString("issue_hold_duplicate_tick_detail"));
				}

				if (start.critical && !end.critical)
				{
					out.addForNote(IssueSeverity::Error, IssueCategory::Notes, end,
						getString("issue_hold_critical_end"), getString("issue_hold_critical_end_detail"));
				}
				else if (!start.critical && end.critical && !end.friction && !end.isFlick())
				{
					out.addForNote(IssueSeverity::Error, IssueCategory::Notes, end,
						getString("issue_hold_critical_release"), getString("issue_hold_critical_release_detail"));
				}

				if (start.isFlick())
				{
					if (format == IssueTargetFormat::Sus)
						out.addForNote(IssueSeverity::Warning, IssueCategory::Format, start,
							getString("issue_hold_start_flick_sus"), getString("issue_hold_start_flick_sus_detail"));
					else if (format == IssueTargetFormat::LevelData)
						out.addForNote(IssueSeverity::Error, IssueCategory::Format, start,
							getString("issue_hold_start_flick_leveldata"), getString("issue_hold_start_flick_leveldata_detail"));
				}

				if ((hold.startType == HoldNoteType::Guide) != (hold.endType == HoldNoteType::Guide))
				{
					out.addForNote(IssueSeverity::Warning, IssueCategory::Structure, start,
						getString("issue_hold_guide_mismatch"), getString("issue_hold_guide_mismatch_detail"));
				}
			}
		}

		void checkEvents(const Score& score, IssueList& out)
		{
			// BPM
			if (score.tempoChanges.empty())
			{
				out.add(IssueSeverity::Warning, IssueCategory::Events, ISSUE_NO_TICK,
					getString("issue_no_bpm"), getString("issue_no_bpm_detail"));
			}
			else
			{
				const Tempo* firstTempo = &score.tempoChanges.front();
				for (const Tempo& tempo : score.tempoChanges)
				{
					if (tempo.tick < firstTempo->tick)
						firstTempo = &tempo;
				}
				if (firstTempo->tick > 0)
				{
					out.add(IssueSeverity::Warning, IssueCategory::Events, firstTempo->tick,
						getString("issue_bpm_first"), getString("issue_bpm_first_detail"));
				}

				std::map<int, int> bpmPerTick;
				for (const Tempo& tempo : score.tempoChanges)
				{
					if (!std::isfinite(tempo.bpm) || tempo.bpm < MIN_BPM || tempo.bpm > MAX_BPM)
					{
						out.add(IssueSeverity::Error, IssueCategory::Events, tempo.tick,
							tr("issue_bpm_invalid", tempo.bpm),
							tr("issue_bpm_invalid_detail", (double)MIN_BPM, (double)MAX_BPM));
					}
					if (tempo.tick < 0)
					{
						out.add(IssueSeverity::Error, IssueCategory::Events, tempo.tick,
							getString("issue_bpm_negative_tick"), getString("issue_bpm_negative_tick_detail"));
					}
					if (++bpmPerTick[tempo.tick] == 2)
					{
						out.add(IssueSeverity::Warning, IssueCategory::Events, tempo.tick,
							getString("issue_event_duplicate"), getString("issue_event_duplicate_detail"));
					}
				}
			}

			// Time signatures
			for (const auto& [measure, ts] : score.timeSignatures)
			{
				(void)measure;
				if (!isValidTimeSignature(ts))
				{
					const int tick = hasValidTimeSignatures(score) ? measureToTicks(measure, TICKS_PER_BEAT, score.timeSignatures) : ISSUE_NO_TICK;
					out.add(IssueSeverity::Error, IssueCategory::Events, tick,
						tr("issue_time_signature_invalid", ts.numerator, ts.denominator),
						getString("issue_time_signature_invalid_detail"));
				}
			}

			// Hi-speed
			{
				std::map<int, int> changesPerTick;
				for (const HiSpeedChange& hiSpeed : score.hiSpeedChanges)
				{
					if (!std::isfinite(hiSpeed.speed) || hiSpeed.speed <= 0.0f)
					{
						out.add(IssueSeverity::Error, IssueCategory::Events, hiSpeed.tick,
							tr("issue_hispeed_invalid", hiSpeed.speed), getString("issue_hispeed_invalid_detail"));
					}
					if (hiSpeed.tick < 0)
					{
						out.add(IssueSeverity::Error, IssueCategory::Events, hiSpeed.tick,
							getString("issue_hispeed_negative_tick"), getString("issue_hispeed_negative_tick_detail"));
					}
					if (++changesPerTick[hiSpeed.tick] == 2)
					{
						out.add(IssueSeverity::Warning, IssueCategory::Events, hiSpeed.tick,
							getString("issue_event_duplicate"), getString("issue_event_duplicate_detail"));
					}
				}
			}

			// SE volume
			{
				std::map<int, int> changesPerTick;
				for (const SEVolumeChange& seVolume : score.seVolumeChanges)
				{
					if (!std::isfinite(seVolume.volume))
					{
						out.add(IssueSeverity::Error, IssueCategory::Events, seVolume.tick,
							tr("issue_sevolume_invalid", seVolume.volume), getString("issue_sevolume_invalid_detail"));
					}
					else if (seVolume.volume < 0.0f || seVolume.volume > 1.0f)
					{
						out.add(IssueSeverity::Warning, IssueCategory::Events, seVolume.tick,
							tr("issue_sevolume_out_of_range", seVolume.volume), getString("issue_sevolume_out_of_range_detail"));
					}
					if (seVolume.tick < 0)
					{
						out.add(IssueSeverity::Error, IssueCategory::Events, seVolume.tick,
							getString("issue_sevolume_negative_tick"), getString("issue_sevolume_negative_tick_detail"));
					}
					if (++changesPerTick[seVolume.tick] == 2)
					{
						out.add(IssueSeverity::Warning, IssueCategory::Events, seVolume.tick,
							getString("issue_event_duplicate"), getString("issue_event_duplicate_detail"));
					}
				}
			}

			// Judgement types
			{
				std::map<int, int> changesPerTick;
				for (const JudgeTypeChange& judgeType : score.judgeTypeChanges)
				{
					if (judgeType.judgeType < 0 || judgeType.judgeType >= judgeTypeCount)
					{
						out.add(IssueSeverity::Error, IssueCategory::Events, judgeType.tick,
							tr("issue_judge_invalid", judgeType.judgeType),
							tr("issue_judge_invalid_detail", judgeTypeCount - 1));
					}
					if (judgeType.tick < 0)
					{
						out.add(IssueSeverity::Error, IssueCategory::Events, judgeType.tick,
							getString("issue_judge_negative_tick"), getString("issue_judge_negative_tick_detail"));
					}
					if (++changesPerTick[judgeType.tick] == 2)
					{
						out.add(IssueSeverity::Warning, IssueCategory::Events, judgeType.tick,
							getString("issue_event_duplicate"), getString("issue_event_duplicate_detail"));
					}
				}
			}

			// Skill triggers
			{
				std::map<int, int> skillsPerTick;
				for (const SkillTrigger& skill : score.skills)
				{
					if (skill.tick < 0)
					{
						out.add(IssueSeverity::Error, IssueCategory::Events, skill.tick,
							getString("issue_skill_negative_tick"), getString("issue_skill_negative_tick_detail"));
					}
					if (++skillsPerTick[skill.tick] == 2)
					{
						out.add(IssueSeverity::Warning, IssueCategory::Events, skill.tick,
							getString("issue_skill_duplicate"), getString("issue_skill_duplicate_detail"));
					}
				}
			}

			// FEVER
			{
				const int startTick = score.fever.startTick;
				const int endTick = score.fever.endTick;
				const bool startSet = startTick != -1;
				const bool endSet = endTick != -1;

				if ((startSet && startTick < -1) || (endSet && endTick < -1))
				{
					out.add(IssueSeverity::Error, IssueCategory::Events, ISSUE_NO_TICK,
						getString("issue_fever_invalid_tick"), getString("issue_fever_invalid_tick_detail"));
				}
				else if (startSet && endSet && endTick <= startTick)
				{
					out.add(IssueSeverity::Error, IssueCategory::Events, std::max(0, endTick),
						getString("issue_fever_invalid"), getString("issue_fever_invalid_detail"));
				}
				else if (startSet != endSet)
				{
					out.add(IssueSeverity::Warning, IssueCategory::Events, std::max(0, startSet ? startTick : endTick),
						getString("issue_fever_incomplete"), getString("issue_fever_incomplete_detail"));
				}
			}
		}

		void checkSusFormat(const Score& score, IssueList& out)
		{
			// The SUS exporter gives each overlapping slide or guide its own channel and has 36 channels.
			struct SlideInterval
			{
				int start{};
				int end{};
				const Note* note{};
			};
			struct ChannelRange
			{
				int start{};
				int end{};
			};

			auto checkChannels = [&out](std::vector<SlideInterval>& intervals)
			{
				std::stable_sort(intervals.begin(), intervals.end(),
					[](const SlideInterval& a, const SlideInterval& b) { return a.start < b.start; });

				std::array<ChannelRange, 36> channels{};
				for (const SlideInterval& interval : intervals)
				{
					int freeChannel = -1;
					for (int i = 0; i < static_cast<int>(channels.size()); ++i)
					{
						const ChannelRange& range = channels[i];
						if ((range.start == 0 && range.end == 0) || interval.end < range.start || interval.start > range.end)
						{
							freeChannel = i;
							break;
						}
					}

					if (freeChannel == -1)
					{
						if (interval.note)
						{
							out.addForNote(IssueSeverity::Error, IssueCategory::Format, *interval.note,
								getString("issue_sus_slide_overflow"),
								tr("issue_sus_slide_overflow_detail", interval.start));
						}
						break;
					}

					channels[freeChannel] = { interval.start, interval.end };
				}
			};

			std::vector<SlideInterval> slides;
			std::vector<SlideInterval> guides;
			for (const auto& [holdId, hold] : score.holdNotes)
			{
				(void)holdId;
				const auto startIt = score.notes.find(hold.start.ID);
				const auto endIt = score.notes.find(hold.end);
				if (startIt == score.notes.end() || endIt == score.notes.end())
					continue;

				SlideInterval interval{ startIt->second.tick, endIt->second.tick, &startIt->second };
				if (hold.isGuide())
					guides.push_back(interval);
				else
					slides.push_back(interval);

				auto checkEase = [&out, &score](const HoldStep& step, const Note& note)
				{
					if (step.ease == EaseType::Linear || step.ease == EaseType::EaseIn || step.ease == EaseType::EaseOut)
						return;

					out.addForNote(IssueSeverity::Warning, IssueCategory::Format, note,
						getString("issue_sus_ease_not_exported"), getString("issue_sus_ease_not_exported_detail"));
				};

				checkEase(hold.start, startIt->second);
				for (const HoldStep& step : hold.steps)
				{
					if (step.type == HoldStepType::Skip)
						continue;

					const auto stepIt = score.notes.find(step.ID);
					if (stepIt != score.notes.end())
						checkEase(step, stepIt->second);
				}
			}
			checkChannels(slides);
			checkChannels(guides);

			// SUS identifies each unique BPM value with a two digit base 36 identifier.
			std::map<float, int> uniqueBpms;
			for (const Tempo& tempo : score.tempoChanges)
				uniqueBpms[tempo.bpm]++;

			if (uniqueBpms.size() >= MAX_BPM_IDENTIFIERS)
			{
				out.add(IssueSeverity::Error, IssueCategory::Format, ISSUE_NO_TICK,
					getString("issue_sus_too_many_bpms"),
					tr("issue_sus_too_many_bpms_detail", static_cast<int>(MAX_BPM_IDENTIFIERS - 1), static_cast<int>(uniqueBpms.size())));
			}

			if (!score.judgeTypeChanges.empty())
			{
				out.add(IssueSeverity::Warning, IssueCategory::Format, ISSUE_NO_TICK,
					getString("issue_sus_judge_not_exported"), getString("issue_sus_judge_not_exported_detail"));
			}
		}

		// LevelData and .json support overlaps with any kind of note, so they have no overlap check.
		// SUS does not support overlapping notes. In SUS, a note can overlap only the start or end of a guide.
		void checkNoteOverlaps(const Score& score, IssueTargetFormat format, IssueList& out)
		{
			if (format != IssueTargetFormat::Sus)
				return;

			std::unordered_set<int> guideEndpoints;
			for (const auto& [holdId, hold] : score.holdNotes)
			{
				(void)holdId;
				if (!hold.isGuide())
					continue;

				guideEndpoints.insert(hold.start.ID);
				guideEndpoints.insert(hold.end);
			}

			std::map<int, std::vector<const Note*>> notesByTick;
			for (const auto& [id, note] : score.notes)
			{
				(void)id;
				notesByTick[note.tick].push_back(&note);
			}

			for (const auto& [tick, notes] : notesByTick)
			{
				if (notes.size() < 2)
					continue;

				for (size_t i = 1; i < notes.size(); ++i)
				{
					const Note& current = *notes[i];
					const float currentStart = current.lane;
					const float currentEnd = current.lane + std::max(current.width, 1.0f);

					for (size_t j = 0; j < i; ++j)
					{
						const Note& other = *notes[j];
						const float otherStart = other.lane;
						const float otherEnd = other.lane + std::max(other.width, 1.0f);
						if (currentStart >= otherEnd - LANE_EPSILON || otherStart >= currentEnd - LANE_EPSILON)
							continue;

						// A note may overlap the start or end of a guide.
						if (guideEndpoints.count(current.ID) != 0 || guideEndpoints.count(other.ID) != 0)
							continue;

						const float overlapStartF = std::max(currentStart, otherStart);
						const float overlapEndF = std::min(currentEnd, otherEnd);
						const int overlapStart = static_cast<int>(std::floor(std::max(0.0f, overlapStartF) + LANE_EPSILON));
						const int overlapEnd = static_cast<int>(std::ceil(std::max(0.0f, overlapEndF) - LANE_EPSILON)) - 1;
						if (overlapEnd < overlapStart)
							continue;

						out.add(IssueSeverity::Error, IssueCategory::Format, tick,
							tr("issue_notes_overlap", tick, overlapStart + 1, overlapEnd + 1),
							tr("issue_notes_overlap_detail", tick, overlapStart + 1, overlapEnd + 1),
							overlapStart, overlapEnd, current.ID);
						break;
					}
				}
			}
		}

		void checkJsonFormat(const Score& score, IssueList& out)
		{
			if (!score.skills.empty())
			{
				out.add(IssueSeverity::Warning, IssueCategory::Format, ISSUE_NO_TICK,
					getString("issue_json_skill_not_exported"), getString("issue_json_skill_not_exported_detail"));
			}

			if (score.fever.startTick != -1 || score.fever.endTick != -1)
			{
				out.add(IssueSeverity::Warning, IssueCategory::Format, ISSUE_NO_TICK,
					getString("issue_json_fever_not_exported"), getString("issue_json_fever_not_exported_detail"));
			}

			for (const auto& [holdId, hold] : score.holdNotes)
			{
				(void)holdId;
				auto checkEase = [&out, &score](const HoldStep& step)
				{
					if (step.ease == EaseType::Linear || step.ease == EaseType::EaseIn || step.ease == EaseType::EaseOut)
						return;

					const auto noteIt = score.notes.find(step.ID);
					if (noteIt == score.notes.end())
						return;

					out.addForNote(IssueSeverity::Warning, IssueCategory::Format, noteIt->second,
						getString("issue_json_ease_not_exported"), getString("issue_json_ease_not_exported_detail"));
				};

				checkEase(hold.start);
			for (const HoldStep& step : hold.steps)
			{
				if (step.type != HoldStepType::Skip)
					checkEase(step);
			}
		}
		}

		void checkFractionalLanes(const Score& score, IssueList& out)
		{
			for (const auto& [id, note] : score.notes)
			{
				(void)id;
				if (!isWholeLaneValue(note.lane) || !isWholeLaneValue(note.width))
				{
					out.add(IssueSeverity::Warning, IssueCategory::Format, ISSUE_NO_TICK,
						getString("issue_decimal_lane_not_exported"), getString("issue_decimal_lane_not_exported_detail"));
					return;
				}
			}
		}

		void checkLevelDataFormat(const Score& score, bool hasNonDefaultSpeedRatio, IssueList& out)
		{
			if (hasNonDefaultSpeedRatio)
			{
				out.add(IssueSeverity::Warning, IssueCategory::Format, ISSUE_NO_TICK,
					getString("issue_leveldata_speed_ratio"), getString("issue_leveldata_speed_ratio_detail"));
			}

			bool customTimeSignature = score.timeSignatures.size() > 1;
			if (!customTimeSignature)
			{
				for (const auto& [measure, ts] : score.timeSignatures)
				{
					if (measure != 0 || ts.measure != 0 || ts.numerator != 4 || ts.denominator != 4)
					{
						customTimeSignature = true;
						break;
					}
				}
			}
			if (customTimeSignature)
			{
				out.add(IssueSeverity::Note, IssueCategory::Format, ISSUE_NO_TICK,
					getString("issue_leveldata_time_signature"), getString("issue_leveldata_time_signature_detail"));
			}

			if (!score.seVolumeChanges.empty())
			{
				out.add(IssueSeverity::Warning, IssueCategory::Format, ISSUE_NO_TICK,
					getString("issue_leveldata_se_volume"), getString("issue_leveldata_se_volume_detail"));
			}

			if (!score.judgeTypeChanges.empty())
			{
				out.add(IssueSeverity::Warning, IssueCategory::Format, ISSUE_NO_TICK,
					getString("issue_leveldata_judge"), getString("issue_leveldata_judge_detail"));
			}

			if (!score.skills.empty())
			{
				out.add(IssueSeverity::Warning, IssueCategory::Format, ISSUE_NO_TICK,
					getString("issue_leveldata_skill"), getString("issue_leveldata_skill_detail"));
			}

			if (score.fever.startTick != -1 || score.fever.endTick != -1)
			{
				out.add(IssueSeverity::Warning, IssueCategory::Format, ISSUE_NO_TICK,
					getString("issue_leveldata_fever"), getString("issue_leveldata_fever_detail"));
			}
		}

		inline void hashCombine(uint64_t& hash, const void* data, size_t size)
		{
			const uint8_t* bytes = static_cast<const uint8_t*>(data);
			for (size_t i = 0; i < size; ++i)
			{
				hash ^= bytes[i];
				hash *= 1099511628211ull;
			}
		}

		template <typename T>
		inline void hashValue(uint64_t& hash, const T& value)
		{
			hashCombine(hash, &value, sizeof(value));
		}

		inline void hashString(uint64_t& hash, const std::string& value)
		{
			const size_t size = value.size();
			hashValue(hash, size);
			if (size > 0)
				hashCombine(hash, value.data(), size);
		}

		inline void hashFloat(uint64_t& hash, float value)
		{
			uint32_t bits = 0;
			std::memcpy(&bits, &value, sizeof(bits));
			hashValue(hash, bits);
		}
	}

	std::vector<Issue> detectScoreIssues(const Score& score, const ScoreMetadata& metadata, IssueTargetFormat format)
	{
		IssueList out;
		bool hasNonDefaultSpeedRatio = false;

		checkStructures(score, out);
		checkMetadata(metadata, format, out);
		checkNotes(score, out, hasNonDefaultSpeedRatio);
		checkHolds(score, format, out);
		checkEvents(score, out);
		checkNoteOverlaps(score, format, out);

		switch (format)
		{
		case IssueTargetFormat::Sus:
			checkSusFormat(score, out);
			checkFractionalLanes(score, out);
			break;
		case IssueTargetFormat::LevelData:
			checkLevelDataFormat(score, hasNonDefaultSpeedRatio, out);
			break;
		case IssueTargetFormat::Json:
			checkJsonFormat(score, out);
			checkFractionalLanes(score, out);
			break;
		default:
			break;
		}

		std::stable_sort(out.issues.begin(), out.issues.end(), [](const Issue& a, const Issue& b)
		{
			if (a.severity != b.severity)
				return static_cast<int>(a.severity) < static_cast<int>(b.severity);

			const int tickA = a.hasTick() ? a.tick : std::numeric_limits<int>::max();
			const int tickB = b.hasTick() ? b.tick : std::numeric_limits<int>::max();
			if (tickA != tickB)
				return tickA < tickB;

			if (a.category != b.category)
				return static_cast<int>(a.category) < static_cast<int>(b.category);

			return false;
		});

		return std::move(out.issues);
	}

	uint64_t calculateIssuesSignature(const Score& score, const ScoreMetadata& metadata)
	{
		uint64_t hash = 1469598103934665603ull;

		hashString(hash, metadata.title);
		hashString(hash, metadata.author);
		hashString(hash, metadata.difficulty);
		hashString(hash, metadata.musicFile);
		hashValue(hash, metadata.musicId);

		hashValue(hash, score.notes.size());
		for (const auto& [id, note] : score.notes)
		{
			const uint8_t type = static_cast<uint8_t>(note.getType());
			const uint8_t flick = static_cast<uint8_t>(note.flick);
			hashValue(hash, id);
			hashValue(hash, type);
			hashValue(hash, note.parentID);
			hashValue(hash, note.tick);
			hashFloat(hash, note.lane);
			hashFloat(hash, note.width);
			hashFloat(hash, note.speedRatio);
			hashValue(hash, note.critical);
			hashValue(hash, note.friction);
			hashValue(hash, flick);
		}

		hashValue(hash, score.holdNotes.size());
		for (const auto& [id, hold] : score.holdNotes)
		{
			hashValue(hash, id);
			hashValue(hash, hold.start.ID);
			hashValue(hash, hold.start.type);
			hashValue(hash, hold.start.ease);
			hashValue(hash, hold.end);
			hashValue(hash, hold.startType);
			hashValue(hash, hold.endType);
			hashValue(hash, hold.steps.size());
			for (const HoldStep& step : hold.steps)
			{
				hashValue(hash, step.ID);
				hashValue(hash, step.type);
				hashValue(hash, step.ease);
			}
		}

		hashValue(hash, score.tempoChanges.size());
		for (const Tempo& tempo : score.tempoChanges)
		{
			hashValue(hash, tempo.tick);
			hashFloat(hash, tempo.bpm);
		}

		hashValue(hash, score.timeSignatures.size());
		for (const auto& [measure, signature] : score.timeSignatures)
		{
			hashValue(hash, measure);
			hashValue(hash, signature.measure);
			hashValue(hash, signature.numerator);
			hashValue(hash, signature.denominator);
		}

		hashValue(hash, score.hiSpeedChanges.size());
		for (const HiSpeedChange& hiSpeed : score.hiSpeedChanges)
		{
			hashValue(hash, hiSpeed.tick);
			hashFloat(hash, hiSpeed.speed);
		}

		hashValue(hash, score.seVolumeChanges.size());
		for (const SEVolumeChange& seVolume : score.seVolumeChanges)
		{
			hashValue(hash, seVolume.tick);
			hashFloat(hash, seVolume.volume);
		}

		hashValue(hash, score.judgeTypeChanges.size());
		for (const JudgeTypeChange& judgeType : score.judgeTypeChanges)
		{
			hashValue(hash, judgeType.tick);
			hashValue(hash, judgeType.judgeType);
		}

		hashValue(hash, score.skills.size());
		for (const SkillTrigger& skill : score.skills)
			hashValue(hash, skill.tick);

		hashValue(hash, score.fever.startTick);
		hashValue(hash, score.fever.endTick);

		return hash;
	}

	int getMeasureForTick(const Score& score, int tick)
	{
		if (tick < 0 || !hasValidTimeSignatures(score))
			return -1;
		return accumulateMeasures(tick, TICKS_PER_BEAT, score.timeSignatures);
	}
}
