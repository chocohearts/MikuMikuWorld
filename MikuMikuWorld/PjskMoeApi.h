#pragma once
#include "Score.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace MikuMikuWorld::PjskMoe
{
	/*
		Data and assets come from the public Moesekai (pjsk.moe) APIs:
		- https://metadata.pjsk.moe/{server}/master/*.json (master data)
		- https://storage.pjsk.moe/sekai-{server}-assets/... (charts, music, jackets, 2DMV)
		Moesekai asks for a "Moesekai (pjsk.moe)" credit wherever these services are used.
	*/

	inline constexpr int SERVER_COUNT = 5;
	extern const char* const SERVERS[SERVER_COUNT];
	extern const char* const SERVER_LABELS[SERVER_COUNT];

	struct MusicInfo
	{
		int id{};
		std::string title;
		std::string composer;
		std::string lyricist;
		std::string arranger;
		// Collaboration ribbon label from the master musicCollaborations data. Empty when the song is not a collaboration.
		std::string collaborationLabel;
		std::string assetbundleName;
		float fillerSec{};
		std::vector<std::string> categories;

		bool hasCategory(const char* name) const;
		bool has2DMV() const { return hasCategory("mv_2d"); }
		bool hasOriginalMV() const { return hasCategory("original"); }
		// Songs with a 2DMV or an original MV have a 2D video that can be downloaded and played.
		bool hasMusicVideo() const { return has2DMV() || hasOriginalMV(); }
		std::string getArtist() const;
	};

	struct VocalInfo
	{
		int id{};
		int musicId{};
		int seq{};
		std::string musicVocalType;
		std::string caption;
		std::string assetbundleName;
		std::vector<std::string> singers;

		// Singer names joined for display. Empty for instrumental versions.
		std::string getSingerText() const;
		// Caption plus singers, for selection lists.
		std::string getLabel() const;
		// Who sings this version. Falls back to the caption when no singer is known.
		std::string getVocalMetadata() const;
	};

	struct DifficultyInfo
	{
		int musicId{};
		std::string musicDifficulty;
		int playLevel{};
		int totalNoteCount{};
	};

	struct ServerData
	{
		std::vector<MusicInfo> musics;
		std::vector<VocalInfo> vocals;
		std::vector<DifficultyInfo> difficulties;
	};

	struct ImportProgress
	{
		// 0 = chart, 1 = music, 2 = jacket, 3 = 2DMV, 4 = loading chart, 5 = done
		std::atomic<int> stage{ 0 };
		std::atomic<uint64_t> downloaded{ 0 };
		std::atomic<uint64_t> total{ 0 };
		std::atomic<bool> cancel{ false };
	};

	struct ImportRequest
	{
		std::string server;
		MusicInfo music;
		VocalInfo vocal;
		bool hasVocal{ false };
		std::string difficulty;
		std::string outputDir;
	};

	struct ImportResult
	{
		Score score;
		bool ok{ false };
		bool hasVideo{ false };
		std::string label;
		std::string error;
		std::vector<std::string> warnings;
	};

	bool loadServerData(const std::string& server, ServerData& out, std::string& error);

	const MusicInfo* findMusic(const ServerData& data, int musicId);
	std::vector<const DifficultyInfo*> getDifficulties(const ServerData& data, int musicId);
	std::vector<const VocalInfo*> getVocals(const ServerData& data, int musicId);
	const VocalInfo* findVocal(const ServerData& data, int vocalId);
	const VocalInfo* getPrimaryVocal(const ServerData& data, int musicId);

	// Downloads the chart, music, jacket and 2D video (2DMV or original MV, if the song has one), then parses the chart.
	// The music offset is the negative of the song's delay (fillerSec) so the leading filler is skipped.
	// The video has the same leading filler and shares the music offset, so its own offset is 0.
	ImportResult importChart(const ImportRequest& request, const std::shared_ptr<ImportProgress>& progress);

	// Lists the PNG card thumbnails in the storage folder thumbnail/chara, sorted by file name.
	// These are the same thumbnails shown by the pjsk.moe asset viewer.
	bool loadCardThumbnails(const std::string& server, std::vector<std::string>& out, std::string& error);
	// Downloads one card thumbnail from thumbnail/chara into destPath. Existing files are reused.
	bool downloadCardThumbnail(const std::string& server, const std::string& fileName, const std::string& destPath, std::string& error);
}
