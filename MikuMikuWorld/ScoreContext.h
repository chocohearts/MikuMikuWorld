#pragma once
#include "Score.h"
#include "ScoreStats.h"
#include "HistoryManager.h"
#include "Audio/AudioManager.h"
#include "Audio/Waveform.h"
#include "JsonIO.h"
#include "Jacket.h"
#include "MusicVideo.h"
#include "Constants.h"
#include "TimelineMode.h"
#include "PreviewData.h"
#include <unordered_set>

namespace MikuMikuWorld
{
	struct EditArgs
	{
		int noteWidth{ 3 };
		FlickType flickType{ FlickType::Default };
		HoldStepType stepType{ HoldStepType::Normal };
		EaseType easeType{ EaseType::Linear };

		float bpm{ 160.0f };
		int timeSignatureNumerator{ 4 };
		int timeSignatureDenominator{ 4 };
		float hiSpeed{ 1.0f };
		float seVolume{ 1.0f };
		int judgeType{ 0 };
	};

	class EditorScoreData
	{
	public:
		std::string title{};
		std::string designer{};
		std::string composer{};
		std::string arranger{};
		std::string lyricist{};
		std::string vocal{};
		std::string collaborationLabel{};
		std::string difficulty{};
		std::string filename{};
		std::string musicFilename{};
		float musicOffset{};
		int musicId{};
		Jacket jacket{};
		MusicVideo musicVideo{};
		float musicVideoOffset{};

		EditorScoreData() {}
		EditorScoreData(const ScoreMetadata& metadata, const std::string& filename) :
			title{ metadata.title }, designer{ metadata.author },
			composer{ metadata.composer }, arranger{ metadata.arranger }, lyricist{ metadata.lyricist },
			vocal{ metadata.vocal }, collaborationLabel{ metadata.collaborationLabel }, difficulty{ metadata.difficulty },
			musicFilename{ metadata.musicFile }, musicOffset{ metadata.musicOffset }, musicId{ metadata.musicId }
		{
			this->filename = filename;
			jacket.load(metadata.jacketFile);
			musicVideo.load(metadata.musicVideoFile);
			musicVideoOffset = metadata.musicVideoOffset;
		}

		ScoreMetadata toScoreMetadata() const
		{
			return { title, designer, composer, arranger, lyricist, vocal, collaborationLabel, difficulty, musicFilename, jacket.getFilename(), musicOffset, musicId, musicVideo.getFilename(), musicVideoOffset };
		}
	};

	struct PasteData
	{
		std::map<int, Note> notes;
		std::map<int, HoldNote> holds;
		bool pasting{ false };
		int minTick{};
		int offsetTicks{};
		int offsetLane{};
		int midLane{};
		int minLaneOffset{};
		int maxLaneOffset{};
	};

	class ScoreContext
	{
	public:
		Score score;
		EditorScoreData workingData;
		ScoreStats scoreStats;
		HistoryManager history;
		Audio::AudioManager audio;
		PasteData pasteData{};
		std::unordered_set<int> selectedNotes;
		Engine::DrawData scorePreviewDrawData;
		Audio::WaveformMipChain waveformL, waveformR;

		int currentTick{};
		bool upToDate{ true };

		std::unordered_set<int> getHoldsFromSelection() const
		{
			std::unordered_set<int> holds;
			for (int id : selectedNotes)
			{
				const Note& note = score.notes.at(id);
				if (note.getType() == NoteType::Hold)
					holds.insert(note.ID);
				else if (note.getType() == NoteType::HoldMid || note.getType() == NoteType::HoldEnd)
					holds.insert(note.parentID);
			}

			return holds;
		}

		double getTimeAtCurrentTick() const
		{
			return accumulateDuration(currentTick, TICKS_PER_BEAT, score.tempoChanges);
		}

		int minTickFromSelection() const;
		float getEffectiveSpeedRatio(const Note& note) const;
		std::unordered_set<int> getSpeedRatioTargetsFromSelection() const;
		bool selectionHasEditableSpeedRatio() const;
		bool selectionHasMixedSpeedRatios() const;
		bool selectionHasEase() const;
		bool selectionHasStep() const;
		bool selectionHasAnyStep() const;
		bool selectionHasFlickable() const;
		bool selectionCanConnect() const;
		bool selectionCanChangeHoldType() const;
		inline bool isNoteSelected(const Note& note) { return selectedNotes.find(note.ID) != selectedNotes.end(); }
		inline void selectAll()
		{
			selectedNotes.clear();
			for (auto& it : score.notes) selectedNotes.insert(it.first);
			if (!selectedNotes.empty())
				Audio::requestUISound(Audio::UISound::NoteChoice);
		}
		inline void clearSelection() { selectedNotes.clear(); }

		void setStep(HoldStepType step);
		void setFlick(FlickType flick);
		void setEase(EaseType ease);
		void setHoldType(HoldNoteType hold);
		void setSpeedRatio(float speedRatio);
		void toggleCriticals();
		void toggleFriction();

		void deleteSelection();
		void flipSelection();
		void cutSelection();
		void copySelection();
		void paste(bool flip);
		void doPasteData(const nlohmann::json& data, bool flip);
		void cancelPaste();
		void confirmPaste();
		void shrinkSelection(Direction direction);

		void connectHoldsInSelection();
		void splitHoldInSelection();

		void undo();
		void redo();
		void pushHistory(std::string description, const Score& prev, const Score& current);
	};
}
