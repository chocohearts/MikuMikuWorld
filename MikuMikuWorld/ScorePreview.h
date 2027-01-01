#pragma once
#include "ScoreContext.h"
#include "ScoreEditorTimeline.h"
#include "Rendering/Framebuffer.h"
#include "Rendering/Renderer.h"
#include "Rendering/Camera.h"
#include "ExportOverlay.h"
#include "FeverOverlay.h"
#include <memory>
#include <string>

struct ImDrawList;
struct ImVec2;

namespace MikuMikuWorld
{
	class PreviewExporter;

	// Overlay timing and text used while the MP4 exporter renders a frame.
	struct ExportOverlayDrawState
	{
		double outputTimeSeconds{ 0.0 };
		double apStartSeconds{ 0.0 };
		float hudAlpha{ 1.0f };
		const ExportOverlay::IntroCardData* intro{ nullptr };
		bool showAllPerfect{ true };
		bool showWatermark{ false };
	};

	class ScorePreviewBackground
	{
		std::string backgroundFile;
		std::string jacketFile;
		Framebuffer frameBuffer;
		float brightness;
		bool init;
		
		struct DefaultJacket
		{
			static std::array<DirectX::XMFLOAT4, 4> getLeftUV();
			static std::array<DirectX::XMFLOAT4, 4> getRightUV();
			static std::array<DirectX::XMFLOAT4, 4> getLeftMirrorUV();
			static std::array<DirectX::XMFLOAT4, 4> getRightMirrorUV();
			static std::array<DirectX::XMFLOAT4, 4> getCenterUV();
			static std::array<DirectX::XMFLOAT4, 4> getMirrorCenterUV();
		};
		void updateDrawDefaultJacket(Renderer* renderer, const Jacket& jacket);
		public:
		ScorePreviewBackground();
		~ScorePreviewBackground();

		void setBrightness(float value);
		void update(Renderer* renderer, const Jacket& jacket);
		bool shouldUpdate(const Jacket& jacket) const;
		void draw(Renderer* renderer, float scrWidth, float scrHeight) const;		
	};

	class ScorePreviewWindow
	{
		enum class Mp4ExportState
		{
			None,
			Configuring,
			Exporting,
			Succeeded,
			Failed,
			Cancelled
		};

		Framebuffer previewBuffer;
		Framebuffer mp4PreviewBuffer;
		ScorePreviewBackground background;
		float scaledAspectRatio;
		Camera noteEffectsCamera;
		FeverOverlay feverOverlay;

		mutable bool fullWindow{};
		std::unique_ptr<PreviewExporter> exporter;
		Mp4ExportState mp4ExportState{ Mp4ExportState::None };
		int mp4ExportNextFrame{};
		int mp4ExportTotalFrames{};
		bool mp4ExportWarmedUp{};
		int mp4ExportSavedTick{};
		bool mp4ExportOpenDialog{ false };
		std::string mp4ExportFilename;
		std::string mp4ExportError;
		double mp4ExportLeadIn{};
		double mp4ExportApStart{};
		double mp4ExportTrimStart{};
		double mp4ExportTrimEnd{};
		double mp4ExportFullDuration{};
		double mp4ExportTrimDragOffset{};
		double mp4ExportPreviewTime{};
		int mp4ExportTrimDrag{};
		int mp4ExportWidth{ 1920 };
		int mp4ExportHeight{ 1080 };
		int mp4ExportFps{ 60 };
		bool mp4ExportIncludeIntro{ true };
		bool mp4ExportIncludeAllPerfect{ true };
		bool mp4ExportIncludeWatermark{ true };
		ExportOverlay::IntroCardData mp4ExportIntro{};

		const Texture& getNoteTexture();

		void drawNoteBase(Renderer* renderer, const Note& note, float left, float right, float y, float zScalar = 1);
		void drawTraceDiamond(Renderer* renderer, const Note& note, float left, float right, float y);
		void drawFlickArrow(Renderer* renderer, const Note& note, float y, double cur_time);

		void drawStageCoverMask(Renderer* renderer);
		void drawHudOverlay(const ScoreContext& context, ImDrawList* drawList, ImVec2 position, ImVec2 size,
			const ExportOverlayDrawState* overlay = nullptr);
		bool getFeverTimeRange(const ScoreContext& context, double& startSeconds, double& endSeconds) const;
		float getFeverGaugeProgress(const ScoreContext& context, double chartTimeSeconds) const;

		void updateHudControls(ScoreEditorTimeline& timeline, ScoreContext& context) const;
		void updateToolbar(ScoreEditorTimeline& timeline, ScoreContext& context);
		float getScrollbarWidth() const;
		void updateScrollbar(ScoreEditorTimeline& timeline, ScoreContext& context) const;

		void renderPreviewContent(ScoreContext& context, Renderer* renderer, float width, float height, bool includeHud,
			float playfieldVisibility = 1.0f, const ExportOverlayDrawState* overlay = nullptr, Framebuffer* targetBuffer = nullptr);
		void drawHudToBuffer(const ScoreContext& context, float width, float height, const ExportOverlayDrawState* overlay = nullptr);
		void updateMp4Export(ScoreContext& context, Renderer* renderer);
		bool startMp4Export(ScoreContext& context, const std::string& filename);
		bool chooseMp4ExportFilename(ScoreContext& context, std::string& filename);
		void finishMp4Export(ScoreContext& context);
		void closeMp4Export(ScoreContext& context);
	public:
		ScorePreviewWindow(); 
		~ScorePreviewWindow();
		void update(ScoreContext& context, Renderer* renderer);
		void updateHidden(ScoreContext& context, Renderer* renderer);
		void updateUI(ScoreEditorTimeline& timeline, ScoreContext& context);
		void updateMp4ExportDialog(ScoreContext& context, Renderer* renderer);
		void openMp4ExportDialog(ScoreContext& context, ScoreEditorTimeline& timeline);
		void cancelMp4Export();
		static bool isMp4ExportAvailable();
		bool isMp4Exporting() const { return mp4ExportState == Mp4ExportState::Exporting; }

		void drawNotes(const ScoreContext& context, Renderer* renderer);
		void drawLines(const ScoreContext& context, Renderer* renderer);
		void drawHoldTicks(const ScoreContext& context, Renderer* renderer);
		void drawHoldCurves(const ScoreContext& context, Renderer* renderer);
 		
		void drawStage(Renderer* renderer);
		void drawStageCover(Renderer* renderer);
		void drawStageCoverDecoration(Renderer* renderer);

		void setFullWindow(bool fullScreen);
		
		inline bool isFullWindow() const { return fullWindow; };

		void loadNoteEffects(Effect::EffectView& effectView);
	};
}
