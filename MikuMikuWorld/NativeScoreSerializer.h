#pragma once

#include "ScoreSerializer.h"
#include "BinaryReader.h"
#include "BinaryWriter.h"

namespace MikuMikuWorld
{
	class NativeScoreSerializer : public ScoreSerializer
	{
	private:
		static void writeNote(const Note& note, IO::BinaryWriter* writer, bool floatLaneWidth);
		static void writeMetadata(const ScoreMetadata& metadata, IO::BinaryWriter* writer);
		static void writeScoreEvents(const Score& score, IO::BinaryWriter* writer);

	public:
		static const int SCORE_VERSION;
		void serialize(const Score& score, std::string filename) override;
		Score deserialize(std::string filename) override;
	};
}
