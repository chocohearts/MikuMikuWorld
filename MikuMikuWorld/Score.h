#pragma once
#include "Note.h"
#include "Tempo.h"
#include <string>
#include <map>
#include <vector>

namespace MikuMikuWorld
{
	extern int nextSkillID;

	struct SkillTrigger
	{
		int ID;
		int tick;
	};

	struct Fever
	{
		int startTick;
		int endTick;
	};

	struct HiSpeedChange
	{
		int tick;
		float speed;
	};

	struct SEVolumeChange
	{
		int tick;
		float volume;
	};

	struct JudgeTypeChange
	{
		int tick;
		int judgeType;
	};

	struct ScoreMetadata
	{
		std::string title;
		std::string artist;
		std::string author;
		std::string composer;
		std::string arranger;
		std::string lyricist;
		std::string vocal;
		std::string collaborationLabel;
		std::string difficulty;
		std::string musicFile;
		std::string jacketFile;
		float musicOffset;
		int musicId{};
		std::string musicVideoFile;
		float musicVideoOffset{};
	};

	constexpr const char* difficultyNames[]
	{
		"EASY",
		"NORMAL",
		"HARD",
		"EXPERT",
		"MASTER",
		"APPEND"
	};

	std::string normalizeDifficulty(const std::string& value);

	struct Score
	{
		ScoreMetadata metadata;
		std::map<int, Note> notes;
		std::map<int, HoldNote> holdNotes;
		std::vector<Tempo> tempoChanges;
		std::map<int, TimeSignature> timeSignatures;
		std::vector<HiSpeedChange> hiSpeedChanges;
		std::vector<SEVolumeChange> seVolumeChanges;
		std::vector<JudgeTypeChange> judgeTypeChanges;
		std::vector<SkillTrigger> skills;
		Fever fever;

		Score();
	};
}
