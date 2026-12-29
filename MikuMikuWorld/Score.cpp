#include "Score.h"
#include <algorithm>
#include <cctype>

namespace MikuMikuWorld
{
	std::string normalizeDifficulty(const std::string& value)
	{
		std::string upper = value;
		std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return (char)std::toupper(c); });
		for (const char* name : difficultyNames)
		{
			if (upper == name)
				return name;
		}

		return value;
	}

	Score::Score()
	{
		metadata.title = "";
		metadata.author = "";
		metadata.artist = "";
		metadata.composer = "";
		metadata.arranger = "";
		metadata.lyricist = "";
		metadata.vocal = "";
		metadata.collaborationLabel = "";
		metadata.difficulty = "";
		metadata.musicOffset = 0;
		metadata.musicId = 0;

		tempoChanges.push_back(Tempo());
		timeSignatures[0] = { 0, 4, 4 };

		fever.startTick = fever.endTick = -1;
	}
}
