#include "NativeScoreSerializer.h"
#include "Constants.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace MikuMikuWorld
{
	using namespace IO;

	const int NativeScoreSerializer::SCORE_VERSION = 10;
	constexpr int FLOAT_LANE_SCORE_VERSION = 13;

	namespace
	{
		constexpr uint32_t NOTE_CRITICAL = 1u << 0;
		constexpr uint32_t NOTE_FRICTION = 1u << 1;
		constexpr uint32_t HOLD_START_HIDDEN = 1u << 0;
		constexpr uint32_t HOLD_END_HIDDEN = 1u << 1;
		constexpr uint32_t HOLD_GUIDE = 1u << 2;

		constexpr size_t MAX_STRING_LENGTH = 1 << 20;
		constexpr int MAX_TICK = 1000000000;
		constexpr int MAX_NOTES = 5000000;
		constexpr int MAX_HOLDS = 2000000;
		constexpr int MAX_STEPS = 1000000;
		constexpr int MAX_EVENT_COUNT = 5000000;

		// Reads primitive values from a fully loaded file buffer. All reads are
		// bounds checked so malformed or unknown files cannot trigger out of
		// bounds memory accesses.
		class ByteReader
		{
		private:
			const std::vector<uint8_t>& data;

		public:
			size_t pos{};

			explicit ByteReader(const std::vector<uint8_t>& bytes) : data(bytes) {}

			size_t size() const { return data.size(); }

			bool canRead(size_t count) const
			{
				return pos <= data.size() && count <= data.size() - pos;
			}

			bool seek(size_t newPos)
			{
				if (newPos > data.size())
					return false;

				pos = newPos;
				return true;
			}

			bool readBytes(uint8_t* out, size_t count)
			{
				if (!canRead(count))
					return false;

				if (count)
					std::memcpy(out, data.data() + pos, count);
				pos += count;
				return true;
			}

			bool readU32(uint32_t& value)
			{
				uint8_t raw[4]{};
				if (!readBytes(raw, 4))
					return false;

				value = static_cast<uint32_t>(raw[0]) |
					(static_cast<uint32_t>(raw[1]) << 8) |
					(static_cast<uint32_t>(raw[2]) << 16) |
					(static_cast<uint32_t>(raw[3]) << 24);
				return true;
			}

			bool readI32(int32_t& value)
			{
				uint32_t raw{};
				if (!readU32(raw))
					return false;

				value = static_cast<int32_t>(raw);
				return true;
			}

			bool readFloat(float& value)
			{
				uint32_t raw{};
				if (!readU32(raw))
					return false;

				std::memcpy(&value, &raw, sizeof(float));
				return true;
			}

			bool readString(std::string& value)
			{
				const size_t start = pos;
				while (pos < data.size())
				{
					const uint8_t c = data[pos++];
					if (c == 0)
					{
						value.assign(reinterpret_cast<const char*>(data.data() + start), pos - start - 1);
						return true;
					}

					if (pos - start > MAX_STRING_LENGTH)
						return false;
				}

				return false;
			}
		};

		// Different MikuMikuWorld forks reused the same version numbers for
		// different layouts. A layout describes how one candidate file should
		// be interpreted. Several candidates are tried and the one that fits the
		// section offsets and data ranges is used.
		struct Layout
		{
			int version{};
			bool hasOffsets{};
			bool withMV{};
			bool hasJacket{};
			bool hasCredits{};
			bool hasMusicId{};
			bool hasSubtitle{};
			bool hasVideo{};
			bool hasCollaborationLabel{};
			bool hasHiSpeed{};
			bool hasSeVolume{};
			bool hasJudgeType{};
			bool hasSkills{};
			bool hasCheer{};
			bool hasSpeedRatio{};
			bool floatLaneWidth{};
			bool hasHoldFlags{};
			int priority{};
		};

		struct FileHeader
		{
			int version{};
			bool hasOffsets{};
			uint32_t metadataAddress{};
			uint32_t eventsAddress{};
			uint32_t tapsAddress{};
			uint32_t holdsAddress{};
		};

		std::string joinCredits(const std::array<std::string, 4>& credits)
		{
			std::string result;
			std::vector<std::string> added;
			for (const std::string& credit : credits)
			{
				if (credit.empty())
					continue;

				if (std::find(added.begin(), added.end(), credit) != added.end())
					continue;

				if (!result.empty())
					result += " / ";

				result += credit;
				added.push_back(credit);
			}

			return result;
		}

		Layout makeLayout(int version, bool withMV)
		{
			Layout layout;
			layout.version = version;
			layout.hasOffsets = version > 2;
			layout.withMV = withMV;
			layout.hasJacket = version > 1;
			layout.hasHiSpeed = version > 2;
			layout.hasSkills = version > 1;
			layout.hasHoldFlags = version > 3;
			layout.hasVideo = version > 7;
			layout.hasCollaborationLabel = version >= 10;

			if (withMV)
			{
				layout.hasCredits = version > 5;
				layout.hasSubtitle = version > 6;
				layout.hasCheer = version > 4;
			}
			else
			{
				layout.hasMusicId = version > 4;
				layout.hasSeVolume = version > 6;
				layout.hasSpeedRatio = version > 5;
				layout.floatLaneWidth = version >= 13;
			}

			return layout;
		}

		std::vector<Layout> makeLayouts(int version)
		{
			std::vector<Layout> layouts;

			if (version <= 4)
			{
				Layout layout = makeLayout(version, false);
				if (version == 3)
				{
					// Some early v3 builds wrote hold flags and some did not.
					layout.hasHoldFlags = false;
					layout.priority = 100;
					layouts.push_back(layout);

					layout.hasHoldFlags = true;
					layout.priority = 95;
					layouts.push_back(layout);
				}
				else
				{
					layout.priority = 100;
					layouts.push_back(layout);
				}

				return layouts;
			}

			auto addLocal = [&](int priority, bool seVolume, bool speedRatio, bool floatLane, bool holdFlags = true, bool judgeType = false)
			{
				Layout layout = makeLayout(version, false);
				layout.hasSeVolume = seVolume;
				layout.hasSpeedRatio = speedRatio;
				layout.floatLaneWidth = floatLane;
				layout.hasHoldFlags = holdFlags;
				layout.hasJudgeType = judgeType;
				layout.priority = priority;
				layouts.push_back(layout);
			};

			const bool defaultSeVolume = version > 6;
			const bool defaultSpeedRatio = version > 5;
			const bool defaultFloatLane = version >= 13;
			const bool defaultJudgeType = version > 8;

			// Upstream / local fork lineage.
			addLocal(100, defaultSeVolume, defaultSpeedRatio, defaultFloatLane, true, defaultJudgeType);
			addLocal(90, defaultSeVolume, defaultSpeedRatio, !defaultFloatLane, true, defaultJudgeType);
			// Older files from forks that reused version numbers above 8 have no judgement type events.
			if (defaultJudgeType)
				addLocal(98, defaultSeVolume, defaultSpeedRatio, defaultFloatLane, true, false);
			addLocal(75, false, defaultSpeedRatio, defaultFloatLane);
			addLocal(70, false, defaultSpeedRatio, !defaultFloatLane);
			addLocal(65, defaultSeVolume, false, false);

			// MikuMikuWorld-with-MV fork lineage. Versions 5-8 overlap with
			// local fork version numbers but store credits, cheer triggers,
			// subtitles and MV data in different places.
			Layout mv = makeLayout(version, true);
			mv.priority = 85;
			layouts.push_back(mv);

			if (version >= 9)
			{
				Layout futureMV = makeLayout(version, true);
				futureMV.hasCredits = true;
				futureMV.hasSubtitle = true;
				futureMV.hasVideo = true;
				futureMV.hasCheer = true;
				futureMV.priority = 72;
				layouts.push_back(futureMV);
			}

			return layouts;
		}

		bool readHeader(ByteReader& reader, FileHeader& header)
		{
			std::string signature;
			if (!reader.readString(signature) || signature != "MMWS")
				return false;

			int32_t version{};
			if (!reader.readI32(version))
				return false;

			if (version < 0 || version > 1000)
				return false;

			header.version = version;
			if (version > 2)
			{
				uint32_t metadata{}, events{}, taps{}, holds{};
				if (!reader.readU32(metadata) || !reader.readU32(events) ||
					!reader.readU32(taps) || !reader.readU32(holds))
					return false;

				const size_t fileSize = reader.size();
				if (metadata < 25 || metadata > fileSize || events > fileSize ||
					taps > fileSize || holds > fileSize)
					return false;

				if (metadata > events || events > taps || taps > holds)
					return false;

				if (static_cast<size_t>(holds) + 4 > fileSize)
					return false;

				header.hasOffsets = true;
				header.metadataAddress = metadata;
				header.eventsAddress = events;
				header.tapsAddress = taps;
				header.holdsAddress = holds;
			}
			else
			{
				header.hasOffsets = false;
			}

			return true;
		}

		bool tryReadCreditsExtra(ByteReader reader, size_t endPos, std::string& artist)
		{
			if (reader.pos >= endPos)
				return false;

			std::array<std::string, 4> credits;
			for (std::string& credit : credits)
			{
				if (reader.pos >= endPos || !reader.readString(credit) || reader.pos > endPos)
					return false;
			}

			int32_t mode{};
			if (reader.pos >= endPos || !reader.readI32(mode) || reader.pos > endPos)
				return false;

			std::string videoFile;
			if (reader.pos >= endPos || !reader.readString(videoFile) || reader.pos > endPos)
				return false;

			float videoOffset{};
			if (reader.pos >= endPos || !reader.readFloat(videoOffset) || reader.pos > endPos)
				return false;

			int32_t tail{};
			if (reader.pos >= endPos || !reader.readI32(tail) || reader.pos > endPos)
				return false;

			if (reader.pos != endPos)
				return false;

			artist = joinCredits(credits);
			return !artist.empty();
		}

		void sanitizeLaneWidth(float& lane, float& width, bool& modified)
		{
			const float oldWidth = width;
			const float oldLane = lane;
			width = std::clamp(width, MIN_NOTE_WIDTH, MAX_NOTE_WIDTH);
			lane = std::clamp(lane, static_cast<float>(MIN_LANE), maxNoteLane(width));
			if (oldWidth != width || oldLane != lane)
				modified = true;
		}

		bool readNoteData(ByteReader& reader, const Layout& layout, Note& note, int& fixes)
		{
			int32_t tick{};
			if (!reader.readI32(tick) || tick < 0 || tick > MAX_TICK)
				return false;
			note.tick = tick;

			float lane{};
			float width{};
			if (layout.floatLaneWidth)
			{
				float laneFloat{}, widthFloat{};
				if (!reader.readFloat(laneFloat) || !reader.readFloat(widthFloat))
					return false;

				if (!std::isfinite(laneFloat) || !std::isfinite(widthFloat))
					return false;

				if (laneFloat < -2.0f || laneFloat > 16.0f || widthFloat < 0.0f || widthFloat > 20.0f)
					return false;

				lane = normalizeLaneValue(laneFloat);
				width = normalizeLaneValue(widthFloat);
			}
			else
			{
				int32_t laneInt{}, widthInt{};
				if (!reader.readI32(laneInt) || !reader.readI32(widthInt))
					return false;

				if (laneInt < -2 || laneInt > 16 || widthInt < 0 || widthInt > 16)
					return false;

				lane = static_cast<float>(laneInt);
				width = static_cast<float>(widthInt);
			}

			bool modified = false;
			sanitizeLaneWidth(lane, width, modified);
			if (modified)
				++fixes;
			note.lane = lane;
			note.width = width;

			if (!note.hasEase())
			{
				int32_t flick{};
				if (!reader.readI32(flick))
					return false;

				if (flick < 0 || flick >= static_cast<int>(FlickType::FlickTypeCount))
				{
					note.flick = FlickType::Default;
					++fixes;
				}
				else
				{
					note.flick = static_cast<FlickType>(flick);
				}
			}

			uint32_t flags{};
			if (!reader.readU32(flags))
				return false;

			note.critical = (flags & NOTE_CRITICAL) != 0;
			note.friction = (flags & NOTE_FRICTION) != 0;

			if (layout.hasSpeedRatio)
			{
				float speedRatio{};
				if (!reader.readFloat(speedRatio))
					return false;

				if (!std::isfinite(speedRatio) || speedRatio <= 0.0f)
				{
					speedRatio = 1.0f;
					++fixes;
				}
				note.speedRatio = speedRatio;
			}
			else
			{
				note.speedRatio = 1.0f;
			}

			return true;
		}

		EaseType readEase(ByteReader& reader, int& fixes, bool& ok)
		{
			int32_t value{};
			if (!reader.readI32(value) || value < 0 || value > 8)
			{
				ok = false;
				return EaseType::Linear;
			}

			ok = true;
			if (value >= static_cast<int>(EaseType::EaseTypeCount))
			{
				++fixes;
				return EaseType::Linear;
			}

			return static_cast<EaseType>(value);
		}

		bool tryParse(const std::vector<uint8_t>& bytes, const FileHeader& header, const Layout& layout, Score& result, int& quality)
		{
			ByteReader reader(bytes);
			Score score;
			int fixes = 0;
			int noteId = nextID;
			int skillId = nextSkillID;

			// metadata
			const size_t metadataStart = layout.hasOffsets ? header.metadataAddress : 9;
			if (!reader.seek(metadataStart))
				return false;

			ScoreMetadata metadata;
			if (layout.hasCredits)
			{
				std::array<std::string, 4> credits;
				if (!reader.readString(metadata.title) || !reader.readString(metadata.author))
					return false;
				for (std::string& credit : credits)
				{
					if (!reader.readString(credit))
						return false;
				}
			}
			else
			{
				std::string ignoredArtist;
				if (!reader.readString(metadata.title) || !reader.readString(metadata.author) ||
					!reader.readString(ignoredArtist))
					return false;
			}

			if (!reader.readString(metadata.musicFile) || !reader.readFloat(metadata.musicOffset))
				return false;
			if (!std::isfinite(metadata.musicOffset))
				return false;

			if (layout.hasJacket && !reader.readString(metadata.jacketFile))
				return false;

			if (layout.hasMusicId)
			{
				int32_t musicId{};
				if (!reader.readI32(musicId))
					return false;
				metadata.musicId = musicId;
			}

			if (layout.hasSubtitle)
			{
				std::string subtitleFile;
				if (!reader.readString(subtitleFile))
					return false;
			}

			if (layout.hasVideo)
			{
				if (!reader.readString(metadata.musicVideoFile) || !reader.readFloat(metadata.musicVideoOffset) ||
					!std::isfinite(metadata.musicVideoOffset))
					return false;
			}

			// Optional song credits, difficulty, vocal and collaboration label stored after the MV data, up to the events section.
			if (layout.hasOffsets && reader.pos < header.eventsAddress)
			{
				const size_t creditsStart = reader.pos;
				auto readCredits = [&](bool withVocal, bool withCollaborationLabel) -> bool
				{
					std::string composer, arranger, lyricist, difficulty, vocal, collaborationLabel;
					if (!reader.readString(composer) || !reader.readString(arranger) || !reader.readString(lyricist) ||
						!reader.readString(difficulty))
						return false;
					if (withVocal && !reader.readString(vocal))
						return false;
					if (withCollaborationLabel && !reader.readString(collaborationLabel))
						return false;
					if (reader.pos != header.eventsAddress)
						return false;

					metadata.composer = std::move(composer);
					metadata.arranger = std::move(arranger);
					metadata.lyricist = std::move(lyricist);
					metadata.difficulty = normalizeDifficulty(difficulty);
					if (withVocal)
						metadata.vocal = std::move(vocal);
					if (withCollaborationLabel)
						metadata.collaborationLabel = std::move(collaborationLabel);
					return true;
				};

				bool creditsRead = false;
				if (layout.hasCollaborationLabel)
					creditsRead = readCredits(true, true);
				if (!creditsRead)
				{
					reader.seek(creditsStart);
					creditsRead = readCredits(true, false);
				}
				if (!creditsRead)
				{
					reader.seek(creditsStart);
					creditsRead = readCredits(false, false);
				}
				if (!creditsRead)
				{
					reader.seek(creditsStart);
					std::string composer, arranger, lyricist;
					if (reader.readString(composer) && reader.readString(arranger) && reader.readString(lyricist) &&
						reader.pos == header.eventsAddress)
					{
						metadata.composer = std::move(composer);
						metadata.arranger = std::move(arranger);
						metadata.lyricist = std::move(lyricist);
					}
					else
					{
						reader.seek(creditsStart);
					}
				}
			}

			if (layout.hasOffsets && reader.pos > header.eventsAddress)
				return false;

			size_t metadataTrailing = 0;
			bool creditsExtra = false;
			if (layout.hasOffsets)
			{
				metadataTrailing = header.eventsAddress - reader.pos;
				if (!layout.withMV && layout.hasMusicId && metadataTrailing > 0)
				{
					std::string ignoredArtist;
					if (tryReadCreditsExtra(reader, header.eventsAddress, ignoredArtist))
						creditsExtra = true;
				}
			}

			// events
			const size_t eventsStart = layout.hasOffsets ? header.eventsAddress : reader.pos;
			if (!reader.seek(eventsStart))
				return false;

			int32_t timeSignatureCount{};
			if (!reader.readI32(timeSignatureCount) || timeSignatureCount < 0 ||
				timeSignatureCount > MAX_EVENT_COUNT || !reader.canRead(static_cast<size_t>(timeSignatureCount) * 12))
				return false;

			if (timeSignatureCount)
				score.timeSignatures.clear();

			for (int32_t i = 0; i < timeSignatureCount; ++i)
			{
				int32_t measure{}, numerator{}, denominator{};
				if (!reader.readI32(measure) || !reader.readI32(numerator) || !reader.readI32(denominator))
					return false;

				if (measure < 0 || measure > MAX_TICK || numerator < 1 || numerator > 64 ||
					denominator < 1 || denominator > 64)
					return false;

				score.timeSignatures[measure] = { measure, numerator, denominator };
			}

			int32_t tempoCount{};
			if (!reader.readI32(tempoCount) || tempoCount < 0 || tempoCount > MAX_EVENT_COUNT ||
				!reader.canRead(static_cast<size_t>(tempoCount) * 8))
				return false;

			if (tempoCount)
				score.tempoChanges.clear();

			for (int32_t i = 0; i < tempoCount; ++i)
			{
				int32_t tick{};
				float bpm{};
				if (!reader.readI32(tick) || !reader.readFloat(bpm))
					return false;

				if (tick < 0 || tick > MAX_TICK || !std::isfinite(bpm) || bpm <= 0.0f || bpm > 1000000.0f)
					return false;

				score.tempoChanges.push_back({ tick, bpm });
			}

			if (tempoCount > 0)
			{
				std::stable_sort(score.tempoChanges.begin(), score.tempoChanges.end(),
					[](const Tempo& lhs, const Tempo& rhs) { return lhs.tick < rhs.tick; });
			}

			if (layout.hasHiSpeed)
			{
				int32_t hiSpeedCount{};
				if (!reader.readI32(hiSpeedCount) || hiSpeedCount < 0 || hiSpeedCount > MAX_EVENT_COUNT ||
					!reader.canRead(static_cast<size_t>(hiSpeedCount) * 8))
					return false;

				for (int32_t i = 0; i < hiSpeedCount; ++i)
				{
					int32_t tick{};
					float speed{};
					if (!reader.readI32(tick) || !reader.readFloat(speed))
						return false;

					if (tick < 0 || tick > MAX_TICK || !std::isfinite(speed))
						return false;

					score.hiSpeedChanges.push_back({ tick, speed });
				}

				std::stable_sort(score.hiSpeedChanges.begin(), score.hiSpeedChanges.end(),
					[](const HiSpeedChange& lhs, const HiSpeedChange& rhs) { return lhs.tick < rhs.tick; });
			}

			if (layout.hasSeVolume)
			{
				int32_t seVolumeCount{};
				if (!reader.readI32(seVolumeCount) || seVolumeCount < 0 || seVolumeCount > MAX_EVENT_COUNT ||
					!reader.canRead(static_cast<size_t>(seVolumeCount) * 8))
					return false;

				for (int32_t i = 0; i < seVolumeCount; ++i)
				{
					int32_t tick{};
					float volume{};
					if (!reader.readI32(tick) || !reader.readFloat(volume))
						return false;

					if (tick < 0 || tick > MAX_TICK || !std::isfinite(volume))
						return false;

					score.seVolumeChanges.push_back({ tick, volume });
				}

				std::stable_sort(score.seVolumeChanges.begin(), score.seVolumeChanges.end(),
					[](const SEVolumeChange& lhs, const SEVolumeChange& rhs) { return lhs.tick < rhs.tick; });
			}

			if (layout.hasSkills)
			{
				int32_t skillCount{};
				if (!reader.readI32(skillCount) || skillCount < 0 || skillCount > MAX_EVENT_COUNT ||
					!reader.canRead(static_cast<size_t>(skillCount) * 4 + 8))
					return false;

				for (int32_t i = 0; i < skillCount; ++i)
				{
					int32_t tick{};
					if (!reader.readI32(tick) || tick < 0 || tick > MAX_TICK)
						return false;

					score.skills.push_back({ skillId++, tick });
				}

				int32_t feverStart{}, feverEnd{};
				if (!reader.readI32(feverStart) || !reader.readI32(feverEnd))
					return false;

				if (feverStart < -1 || feverStart > MAX_TICK || feverEnd < -1 || feverEnd > MAX_TICK)
					return false;

				score.fever.startTick = feverStart;
				score.fever.endTick = feverEnd;
			}

			if (layout.hasCheer)
			{
				int32_t cheerCount{};
				if (!reader.readI32(cheerCount) || cheerCount < 0 || cheerCount > MAX_EVENT_COUNT ||
					!reader.canRead(static_cast<size_t>(cheerCount) * 4))
					return false;

				for (int32_t i = 0; i < cheerCount; ++i)
				{
					int32_t tick{};
					if (!reader.readI32(tick) || tick < 0 || tick > MAX_TICK)
						return false;
				}
			}

			if (layout.hasJudgeType)
			{
				int32_t judgeChangeCount{};
				if (!reader.readI32(judgeChangeCount) || judgeChangeCount < 0 || judgeChangeCount > MAX_EVENT_COUNT ||
					!reader.canRead(static_cast<size_t>(judgeChangeCount) * 8))
					return false;

				for (int32_t i = 0; i < judgeChangeCount; ++i)
				{
					int32_t tick{};
					int32_t judgeType{};
					if (!reader.readI32(tick) || !reader.readI32(judgeType))
						return false;

					if (tick < 0 || tick > MAX_TICK || judgeType < 0 || judgeType > 5)
						return false;

					score.judgeTypeChanges.push_back({ tick, judgeType });
				}

				std::stable_sort(score.judgeTypeChanges.begin(), score.judgeTypeChanges.end(),
					[](const JudgeTypeChange& lhs, const JudgeTypeChange& rhs) { return lhs.tick < rhs.tick; });
			}

			if (layout.hasOffsets && reader.pos != header.tapsAddress)
				return false;

			const size_t eventsEnd = reader.pos;

			// taps
			const size_t tapsStart = layout.hasOffsets ? header.tapsAddress : eventsEnd;
			if (!reader.seek(tapsStart))
				return false;

			int32_t tapCount{};
			const size_t noteSize = 20 + (layout.hasSpeedRatio ? 4 : 0);
			if (!reader.readI32(tapCount) || tapCount < 0 || tapCount > MAX_NOTES ||
				!reader.canRead(static_cast<size_t>(tapCount) * noteSize))
				return false;

			if (layout.hasOffsets &&
				reader.pos + static_cast<size_t>(tapCount) * noteSize != header.holdsAddress)
				return false;

			for (int32_t i = 0; i < tapCount; ++i)
			{
				Note note(NoteType::Tap);
				if (!readNoteData(reader, layout, note, fixes))
					return false;

				note.ID = noteId++;
				score.notes[note.ID] = note;
			}

			const size_t holdsStart = layout.hasOffsets ? header.holdsAddress : reader.pos;

			// holds
			if (!reader.seek(holdsStart))
				return false;

			int32_t holdCount{};
			if (!reader.readI32(holdCount) || holdCount < 0 || holdCount > MAX_HOLDS)
				return false;

			const size_t speedBytes = layout.hasSpeedRatio ? 4 : 0;
			const size_t holdMinSize = (layout.hasHoldFlags ? 4 : 0) + (16 + speedBytes) + 4 + 4 + (20 + speedBytes);
			if (!reader.canRead(static_cast<size_t>(holdCount) * holdMinSize))
				return false;

			for (int32_t i = 0; i < holdCount; ++i)
			{
				HoldNote hold;

				uint32_t holdFlags{};
				if (layout.hasHoldFlags && !reader.readU32(holdFlags))
					return false;

				if (holdFlags & HOLD_START_HIDDEN)
					hold.startType = HoldNoteType::Hidden;
				if (holdFlags & HOLD_END_HIDDEN)
					hold.endType = HoldNoteType::Hidden;
				if (holdFlags & HOLD_GUIDE)
					hold.startType = hold.endType = HoldNoteType::Guide;

				Note start(NoteType::Hold);
				if (!readNoteData(reader, layout, start, fixes))
					return false;

				start.ID = noteId++;

				bool easeOk = false;
				const EaseType startEase = readEase(reader, fixes, easeOk);
				if (!easeOk)
					return false;

				hold.start.type = HoldStepType::Normal;
				hold.start.ease = startEase;
				hold.start.ID = start.ID;
				score.notes[start.ID] = start;

				int32_t stepCount{};
				const size_t midSize = 16 + speedBytes;
				if (!reader.readI32(stepCount) || stepCount < 0 || stepCount > MAX_STEPS ||
					!reader.canRead(static_cast<size_t>(stepCount) * (midSize + 8)))
					return false;

				hold.steps.reserve(stepCount);
				for (int32_t stepIndex = 0; stepIndex < stepCount; ++stepIndex)
				{
					Note mid(NoteType::HoldMid);
					if (!readNoteData(reader, layout, mid, fixes))
						return false;

					mid.ID = noteId++;
					mid.parentID = start.ID;
					score.notes[mid.ID] = mid;

					int32_t stepType{};
					if (!reader.readI32(stepType) || stepType < 0 || stepType > 8)
						return false;

					bool stepEaseOk = false;
					const EaseType stepEase = readEase(reader, fixes, stepEaseOk);
					if (!stepEaseOk)
						return false;

					HoldStep step{};
					if (stepType >= static_cast<int>(HoldStepType::HoldStepTypeCount))
					{
						step.type = HoldStepType::Normal;
						++fixes;
					}
					else
					{
						step.type = static_cast<HoldStepType>(stepType);
					}

					step.ease = stepEase;
					step.ID = mid.ID;
					hold.steps.push_back(step);
				}

				Note end(NoteType::HoldEnd);
				if (!readNoteData(reader, layout, end, fixes))
					return false;

				end.ID = noteId++;
				end.parentID = start.ID;
				score.notes[end.ID] = end;
				hold.end = end.ID;
				score.holdNotes[start.ID] = hold;
			}

			size_t trailingBytes = 0;
			if (layout.hasOffsets)
			{
				if (reader.pos > bytes.size())
					return false;
				trailingBytes = bytes.size() - reader.pos;
			}
			else if (reader.pos != bytes.size())
			{
				return false;
			}

			score.metadata = std::move(metadata);
			quality = layout.priority;
			if (layout.hasOffsets)
			{
				if (metadataTrailing == 0)
					quality += 30;
				else if (creditsExtra)
					quality += 15;
				else if (metadataTrailing <= 64)
					quality += 5;
			}

			if (trailingBytes == 0)
				quality += 50;
			else
				quality -= static_cast<int>(std::min<size_t>(trailingBytes, 1000));

			quality -= fixes;

			result = std::move(score);
			nextID = noteId;
			nextSkillID = skillId;
			return true;
		}
	}

	void NativeScoreSerializer::writeNote(const Note& note, IO::BinaryWriter* writer, bool floatLaneWidth)
	{
		writer->writeInt32(note.tick);
		if (floatLaneWidth)
		{
			writer->writeSingle(note.lane);
			writer->writeSingle(note.width);
		}
		else
		{
			writer->writeInt32(static_cast<int>(std::lround(note.lane)));
			writer->writeInt32(static_cast<int>(std::lround(note.width)));
		}

		if (!note.hasEase())
			writer->writeInt32((int)note.flick);

		unsigned int flags{};
		if (note.critical) flags |= NOTE_CRITICAL;
		if (note.friction) flags |= NOTE_FRICTION;
		writer->writeInt32(flags);
		writer->writeSingle(note.speedRatio);
	}

	void NativeScoreSerializer::writeMetadata(const ScoreMetadata& metadata, IO::BinaryWriter* writer)
	{
		writer->writeString(metadata.title);
		writer->writeString(metadata.author);
		// The artist field was removed from the metadata. Keep the empty slot so the file layout stays the same.
		writer->writeString(std::string());
		writer->writeString(metadata.musicFile);
		writer->writeSingle(metadata.musicOffset);
		writer->writeString(metadata.jacketFile);
		writer->writeInt32(metadata.musicId);
		writer->writeString(metadata.musicVideoFile);
		writer->writeSingle(metadata.musicVideoOffset);
		writer->writeString(metadata.composer);
		writer->writeString(metadata.arranger);
		writer->writeString(metadata.lyricist);
		writer->writeString(metadata.difficulty);
		writer->writeString(metadata.vocal);
		writer->writeString(metadata.collaborationLabel);
	}

	void NativeScoreSerializer::writeScoreEvents(const Score& score, IO::BinaryWriter* writer)
	{
		writer->writeInt32(score.timeSignatures.size());
		for (const auto& [_, timeSignature] : score.timeSignatures)
		{
			writer->writeInt32(timeSignature.measure);
			writer->writeInt32(timeSignature.numerator);
			writer->writeInt32(timeSignature.denominator);
		}

		writer->writeInt32(score.tempoChanges.size());
		for (const auto& tempo : score.tempoChanges)
		{
			writer->writeInt32(tempo.tick);
			writer->writeSingle(tempo.bpm);
		}

		writer->writeInt32(score.hiSpeedChanges.size());
		for (const auto& hiSpeed : score.hiSpeedChanges)
		{
			writer->writeInt32(hiSpeed.tick);
			writer->writeSingle(hiSpeed.speed);
		}

		writer->writeInt32(score.seVolumeChanges.size());
		for (const auto& seVolume : score.seVolumeChanges)
		{
			writer->writeInt32(seVolume.tick);
			writer->writeSingle(seVolume.volume);
		}

		writer->writeInt32(score.skills.size());
		for (const auto& skill : score.skills)
			writer->writeInt32(skill.tick);

		writer->writeInt32(score.fever.startTick);
		writer->writeInt32(score.fever.endTick);

		writer->writeInt32(score.judgeTypeChanges.size());
		for (const auto& judgeType : score.judgeTypeChanges)
		{
			writer->writeInt32(judgeType.tick);
			writer->writeInt32(judgeType.judgeType);
		}
	}

	void NativeScoreSerializer::serialize(const Score& score, std::string filename)
	{
		BinaryWriter writer(filename);
		if (!writer.isStreamValid())
			return;

		bool useFloatLaneWidth = false;
		for (const auto& [_, note] : score.notes)
		{
			if (!isWholeLaneValue(note.lane) || !isWholeLaneValue(note.width))
			{
				useFloatLaneWidth = true;
				break;
			}
		}

		// signature
		writer.writeString("MMWS");

		// verison
		writer.writeInt32(useFloatLaneWidth ? FLOAT_LANE_SCORE_VERSION : SCORE_VERSION);

		// offsets address in order: metadata -> events -> taps -> holds
		uint32_t offsetsAddress = writer.getStreamPosition();
		writer.writeNull(sizeof(uint32_t) * 4);

		uint32_t metadataAddress = writer.getStreamPosition();
		writeMetadata(score.metadata, &writer);

		uint32_t eventsAddress = writer.getStreamPosition();
		writeScoreEvents(score, &writer);

		uint32_t tapsAddress = writer.getStreamPosition();
		writer.writeNull(sizeof(uint32_t));

		int noteCount = 0;
		for (const auto& [id, note] : score.notes)
		{
			if (note.getType() != NoteType::Tap)
				continue;

			writeNote(note, &writer, useFloatLaneWidth);
			++noteCount;
		}

		uint32_t holdsAddress = writer.getStreamPosition();

		// write taps count
		writer.seek(tapsAddress);
		writer.writeInt32(noteCount);
		writer.seek(holdsAddress);

		writer.writeInt32(score.holdNotes.size());
		for (const auto& [id, hold] : score.holdNotes)
		{
			unsigned int flags{};
			if (hold.startType == HoldNoteType::Guide) flags |= HOLD_GUIDE;
			if (hold.startType == HoldNoteType::Hidden) flags |= HOLD_START_HIDDEN;
			if (hold.endType == HoldNoteType::Hidden) flags |= HOLD_END_HIDDEN;
			writer.writeInt32(flags);

			// note data
			const Note& start = score.notes.at(hold.start.ID);
			writeNote(start, &writer, useFloatLaneWidth);
			writer.writeInt32((int)hold.start.ease);

			// steps
			int stepCount = hold.steps.size();
			writer.writeInt32(stepCount);
			for (const auto& step : hold.steps)
			{
				const auto it = score.notes.find(step.ID);
				if (it == score.notes.end())
					continue;

				const Note& mid = it->second;
				writeNote(mid, &writer, useFloatLaneWidth);
				writer.writeInt32((int)step.type);
				writer.writeInt32((int)step.ease);
			}

			// end
			const Note& end = score.notes.at(hold.end);
			writeNote(end, &writer, useFloatLaneWidth);
		}

		// write offset addresses
		writer.seek(offsetsAddress);
		writer.writeInt32(metadataAddress);
		writer.writeInt32(eventsAddress);
		writer.writeInt32(tapsAddress);
		writer.writeInt32(holdsAddress);

		writer.flush();
		writer.close();
	}

	Score NativeScoreSerializer::deserialize(std::string filename)
	{
		Score score;

		IO::File file(filename, IO::FileMode::ReadBinary);
		std::vector<uint8_t> bytes = file.readAllBytes();
		if (bytes.empty())
			return score;

		ByteReader reader(bytes);
		FileHeader header;
		if (!readHeader(reader, header))
		{
			// Distinguish a wrong signature/file from an unsupported version.
			ByteReader sigReader(bytes);
			std::string signature;
			if (!sigReader.readString(signature) || signature != "MMWS")
				throw std::runtime_error("Not a MMWS file.");

			throw std::runtime_error("Unsupported or damaged MMWS score file.");
		}

		const std::vector<Layout> layouts = makeLayouts(header.version);
		Score bestScore;
		int bestQuality = std::numeric_limits<int>::min();
		int bestNextID = nextID;
		int bestNextSkillID = nextSkillID;
		bool found = false;

		// Failed candidates must not advance the global ID counters.
		const int savedNextID = nextID;
		const int savedNextSkillID = nextSkillID;

		for (const Layout& layout : layouts)
		{
			nextID = savedNextID;
			nextSkillID = savedNextSkillID;

			Score candidate;
			int quality = 0;
			if (tryParse(bytes, header, layout, candidate, quality) && quality > bestQuality)
			{
				bestScore = std::move(candidate);
				bestQuality = quality;
				bestNextID = nextID;
				bestNextSkillID = nextSkillID;
				found = true;
			}
		}

		if (!found)
		{
			nextID = savedNextID;
			nextSkillID = savedNextSkillID;
			throw std::runtime_error("Unsupported or damaged MMWS score file (version " + std::to_string(header.version) + ").");
		}

		nextID = bestNextID;
		nextSkillID = bestNextSkillID;
		return bestScore;
	}
}
