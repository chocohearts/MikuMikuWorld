#include "Application.h"
#include "ApplicationConfiguration.h"
#include "ImGui/imgui_impl_glfw.h"
#include "ImGui/imgui_impl_opengl3.h"
#include "../Depends/glad/include/glad/glad.h"
#include "../Depends/GLFW/include/GLFW/glfw3.h"
#include "File.h"
#include "UI.h"
#include "Utilities.h"
#include "IconsFontAwesome5.h"
#include "Colors.h"
#include "ExportOverlay.h"
#include <algorithm>

namespace MikuMikuWorld
{
	constexpr const char* IMGUI_CONFIG_FILENAME = "imgui_config.ini";

	namespace
	{
		ImVec4 rgb(int r, int g, int b, float a = 1.0f)
		{
			return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
		}

		ImVec4 withAlpha(const ImVec4& color, float alpha)
		{
			return ImVec4(color.x, color.y, color.z, alpha);
		}

		ImVec4 mixColor(const ImVec4& a, const ImVec4& b, float t)
		{
			return ImVec4(
				a.x + (b.x - a.x) * t,
				a.y + (b.y - a.y) * t,
				a.z + (b.z - a.z) * t,
				a.w + (b.w - a.w) * t);
		}

		float luminance(const ImVec4& c)
		{
			return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
		}

		// Palette from Canvas Editor's SEKAI interface style.
		struct ThemePalette
		{
			ImVec4 accent{ 0.467f, 0.933f, 0.867f, 1.0f };
			ImVec4 accentDark{ 0.35f, 0.70f, 0.65f, 1.0f };
			ImVec4 accentLight{ 0.71f, 0.97f, 0.93f, 1.0f };
			ImVec4 onAccent{ 0.267f, 0.267f, 0.400f, 1.0f };
			ImVec4 base, panel, card, frame, border, line, text, textDim, pink;
		};

		ThemePalette palette;
	}

	ImGuiManager::ImGuiManager()
	{

	}

	Result ImGuiManager::initialize(GLFWwindow* window)
	{
		IMGUI_CHECKVERSION();
		ImGui::CreateContext();

		configFilename = Application::getUserDataDir() + IMGUI_CONFIG_FILENAME;

		ImGuiIO& io = ImGui::GetIO();
		// Do not enable ImGui multi-viewport. Floating panels must stay inside the main window.
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

		io.ConfigWindowsMoveFromTitleBarOnly = true;
		io.ConfigDebugHighlightIdConflicts = false;
		io.IniFilename = configFilename.c_str();

		if (!ImGui_ImplGlfw_InitForOpenGL(window, true))
			return Result(ResultStatus::Error, "Failed to initialize ImGui GLFW implementation.");

		if (!ImGui_ImplOpenGL3_Init("#version 150"))
			return Result(ResultStatus::Error, "Failed to initialize ImGui OpenGL implementation.");

		setBaseTheme(BaseTheme::DARK);

		return Result::Ok();
	}

	void ImGuiManager::setFontSize(float size)
	{
		fontSize = std::clamp(size, MIN_UI_FONT_SIZE, MAX_UI_FONT_SIZE);
		ImGuiStyle& style = ImGui::GetStyle();
		style.FontSizeBase = fontSize * (styleScale > 0.0f ? styleScale : 1.0f);
		// The style's FontSizeBase is restored from the font stack at frame end, so ask ImGui to apply the new size on the next frame.
		style._NextFrameFontSizeBase = style.FontSizeBase;
	}

	void ImGuiManager::setBaseTheme(BaseTheme theme)
	{
		ImGuiStyle* style = &ImGui::GetStyle();
		ThemePalette& p = palette;

		// Sizes and corners from Canvas Editor's SEKAI style.
		style->FontSizeBase = fontSize * (styleScale > 0.0f ? styleScale : 1.0f);
		style->WindowPadding = ImVec2(12, 10);
		style->FramePadding = ImVec2(10, 5);
		style->CellPadding = ImVec2(6, 4);
		style->ItemSpacing = ImVec2(8, 6);
		style->ItemInnerSpacing = ImVec2(6, 5);
		style->IndentSpacing = 18;
		style->ScrollbarSize = 12;
		style->GrabMinSize = 12;
		style->WindowRounding = 16;
		style->ChildRounding = 12;
		style->FrameRounding = 10;
		style->PopupRounding = 12;
		style->ScrollbarRounding = 8;
		style->GrabRounding = 10;
		style->TabRounding = 10;
		style->WindowBorderSize = 1;
		style->ChildBorderSize = 1;
		style->PopupBorderSize = 1;
		style->FrameBorderSize = 1;
		style->TabBorderSize = 0;
		style->TabBarBorderSize = 1;
		style->TabBarOverlineSize = 0;
		style->WindowTitleAlign = ImVec2(0.5f, 0.5f);
		style->WindowMenuButtonPosition = ImGuiDir_None;
		style->SeparatorTextBorderSize = 2;
		style->SeparatorTextPadding = ImVec2(14, 4);
		style->DockingSeparatorSize = 3;
		style->SelectableTextAlign = ImVec2(0.0f, 0.5f);

		p.pink = rgb(0xff, 0x66, 0x99);

		if (theme == BaseTheme::DARK)
		{
			p.base = rgb(0x26, 0x26, 0x3a);
			p.panel = rgb(0x2e, 0x2e, 0x46);
			p.card = rgb(0x3a, 0x3a, 0x56);
			p.frame = rgb(0x22, 0x22, 0x36);
			p.border = rgb(0x55, 0x55, 0x75);
			p.line = rgb(0x4a, 0x4a, 0x68);
			p.text = rgb(0xeb, 0xeb, 0xf2);
			p.textDim = rgb(0xa7, 0xa7, 0xbc);
			ImGui::StyleColorsDark(style);
		}
		else
		{
			// The light colours from the same style: #EBEBF2 bases, #BCBCD0 lines, #444466 text.
			p.base = rgb(0xeb, 0xeb, 0xf2);
			p.panel = rgb(0xf4, 0xf4, 0xf8);
			p.card = rgb(0xff, 0xff, 0xff);
			p.frame = rgb(0xff, 0xff, 0xff);
			p.border = rgb(0xbc, 0xbc, 0xd0);
			p.line = rgb(0xd8, 0xd8, 0xe4);
			p.text = rgb(0x44, 0x44, 0x66);
			p.textDim = rgb(0xa7, 0xa7, 0xbc);
			ImGui::StyleColorsLight(style);
		}

		ImVec4* c = style->Colors;
		const ImVec4 none(0, 0, 0, 0);
		c[ImGuiCol_Text] = p.text;
		c[ImGuiCol_TextDisabled] = p.textDim;
		c[ImGuiCol_WindowBg] = p.panel;
		c[ImGuiCol_ChildBg] = none;
		c[ImGuiCol_PopupBg] = p.card;
		c[ImGuiCol_Border] = p.border;
		c[ImGuiCol_BorderShadow] = none;
		c[ImGuiCol_FrameBg] = p.frame;
		c[ImGuiCol_TitleBg] = p.card;
		c[ImGuiCol_TitleBgActive] = p.card;
		c[ImGuiCol_TitleBgCollapsed] = p.base;
		c[ImGuiCol_MenuBarBg] = p.base;
		c[ImGuiCol_ScrollbarBg] = none;
		c[ImGuiCol_ScrollbarGrab] = withAlpha(p.border, 0.9f);
		c[ImGuiCol_Button] = p.card;
		c[ImGuiCol_Header] = mixColor(p.card, p.base, 0.35f);
		c[ImGuiCol_Separator] = p.line;
		c[ImGuiCol_Tab] = p.base;
		c[ImGuiCol_TabDimmed] = p.base;
		c[ImGuiCol_TabDimmedSelected] = p.card;
		c[ImGuiCol_TabDimmedSelectedOverline] = none;
		c[ImGuiCol_DockingEmptyBg] = p.base;
		c[ImGuiCol_TableHeaderBg] = mixColor(p.base, p.card, 0.4f);
		c[ImGuiCol_TableBorderStrong] = p.border;
		c[ImGuiCol_TableBorderLight] = p.line;
		c[ImGuiCol_TableRowBg] = none;
		c[ImGuiCol_TableRowBgAlt] = theme == BaseTheme::DARK ? ImVec4(1, 1, 1, 0.03f) : ImVec4(0.27f, 0.27f, 0.4f, 0.035f);
		c[ImGuiCol_TreeLines] = p.border;
		c[ImGuiCol_DragDropTarget] = p.pink;
		c[ImGuiCol_NavWindowingDimBg] = ImVec4(0, 0, 0.133f, 0.35f);
		c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0.133f, 0.5f);

		this->theme = theme;
		applyAccentColor(config.accentColor);
	}

	void ImGuiManager::shutdown()
	{
		ImGui_ImplOpenGL3_Shutdown();
		ImGui_ImplGlfw_Shutdown();
		ImGui::DestroyContext();
	}

	void ImGuiManager::begin()
	{
		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();

		float dpiScale = ImGui::GetMainViewport()->DpiScale;
		if (dpiScale != styleScale)
		{
			ImGui::GetStyle().ScaleAllSizes(dpiScale / styleScale);
			styleScale = dpiScale;
		}
	}

	void ImGuiManager::draw(GLFWwindow* window)
	{
		ImGui::Render();
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

		if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
		{
			GLFWwindow* backupCurrentContext = glfwGetCurrentContext();
			ImGui::UpdatePlatformWindows();
			ImGui::RenderPlatformWindowsDefault();
			glfwMakeContextCurrent(window);
		}
	}

	void ImGuiManager::loadFont(const std::string& filename, float size)
	{
		if (!IO::File::exists(filename))
			return;

		ImGui::GetIO().Fonts->AddFontFromFileTTF(filename.c_str(), size, nullptr);
	}

	void ImGuiManager::loadIconFont(const std::string& filename, int start, int end, float size)
	{
		if (!IO::File::exists(filename))
			return;

		static ImFontConfig fontConfig{};
		fontConfig.MergeMode = true;
		fontConfig.GlyphMinAdvanceX = 13.0f;
		fontConfig.PixelSnapH = false;
		static const ImWchar iconRanges[] = { (ImWchar)start, (ImWchar)end, 0 };
		ImGui::GetIO().Fonts->AddFontFromFileTTF(filename.c_str(), size, &fontConfig, iconRanges);
	}

	void ImGuiManager::buildFonts(float dpiScale)
	{
		// clear existing fonts on rebuild
		ImGuiIO& io = ImGui::GetIO();
		if (!io.Fonts->Fonts.empty())
			io.Fonts->Clear();

		io.FontDefault = nullptr;

		// UI font size from the app config (scales with DPI). Fonts keep their relative icon size.
		ImGuiStyle& style = ImGui::GetStyle();
		style.FontSizeBase = fontSize * dpiScale;
		style._NextFrameFontSizeBase = style.FontSizeBase;

		// FOT-RodinNTLGPro-DB as body font, with Noto Sans CJK as glyph fallback.
		const float fontSize = 16.0f * dpiScale;
		const std::string rodinFont = Application::getAppDir() + "res/fonts/FOT-RodinNTLGPro-DB.ttf";
		const std::string notoFont = Application::getAppDir() + "res/fonts/NotoSansCJK-Regular.ttc";

		if (IO::File::exists(rodinFont))
		{
			io.Fonts->AddFontFromFileTTF(rodinFont.c_str(), fontSize, nullptr);

			if (IO::File::exists(notoFont))
			{
				static ImFontConfig fallbackConfig{};
				fallbackConfig.MergeMode = true;
				io.Fonts->AddFontFromFileTTF(notoFont.c_str(), fontSize, &fallbackConfig);
			}
		}
		else
		{
			loadFont(notoFont, fontSize);
		}

		loadIconFont(Application::getAppDir() + "res/fonts/fa-solid-900.ttf", ICON_MIN_FA, ICON_MAX_FA, 12 * dpiScale);
		ExportOverlay::loadFonts(io.Fonts);
	}

	void ImGuiManager::initializeLayout()
	{
		ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar |
			ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
			ImGuiWindowFlags_NoBackground;

		ImGuiViewport* viewport = ImGui::GetMainViewport();
		ImVec2 viewportOffset{ 0, UI::toolbarBtnSize.y + ImGui::GetStyle().WindowPadding.y + 5 };
		ImGui::SetNextWindowPos(viewport->WorkPos + viewportOffset);
		ImGui::SetNextWindowSize(viewport->WorkSize - viewportOffset);
		ImGui::SetNextWindowViewport(viewport->ID);

		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
		ImGui::Begin("InvisibleWindow", nullptr, windowFlags); // This is basically the background window that contains all the dockable windows
		ImGui::PopStyleVar(3);

		std::string dockStrId{ "InvisibleWindowDockSpace" };

		ImGuiID dockSpaceId = ImGui::GetID(dockStrId.c_str());
		if (!ImGui::DockBuilderGetNode(dockSpaceId))
		{
			ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
			ImGui::DockBuilderSetNodeSize(dockSpaceId, viewport->WorkSize - viewportOffset);

			ImGuiID dockMainId = dockSpaceId;
			ImGuiID midRightId = ImGui::DockBuilderSplitNode(dockMainId, ImGuiDir_Right, 0.25f, nullptr, &dockMainId);
			ImGuiID bottomRightId = ImGui::DockBuilderSplitNode(midRightId, ImGuiDir_Down, 0.3f, nullptr, &midRightId);

			ImGui::DockBuilderDockWindow("###notes_timeline", dockMainId);
			ImGui::DockBuilderDockWindow("###score_preview", dockMainId);
			ImGui::DockBuilderDockWindow("###pjsk_moe", dockMainId);
			ImGui::DockBuilderDockWindow("###chart_properties", midRightId);
			ImGui::DockBuilderDockWindow("###options", bottomRightId);
			ImGui::DockBuilderDockWindow("###presets", bottomRightId);
			ImGui::DockBuilderDockWindow("###issues", bottomRightId);

			ImGui::DockBuilderFinish(dockMainId);
		}

		ImGui::DockSpace(dockSpaceId, ImVec2(), ImGuiDockNodeFlags_PassthruCentralNode);
		ImGui::End();
	}

	void ImGuiManager::applyAccentColor(int colIndex)
	{
		colIndex = std::clamp(colIndex, 0, static_cast<int>(UI::accentColors.size()) - 1);

		ThemePalette& p = palette;
		p.accent = withAlpha(UI::accentColors[colIndex], 1.0f);
		p.accentDark = mixColor(p.accent, ImVec4(0, 0, 0, 1), 0.25f);
		p.accentLight = mixColor(p.accent, ImVec4(1, 1, 1, 1), 0.45f);
		p.onAccent = luminance(p.accent) > 0.55f ? rgb(0x44, 0x44, 0x66) : ImVec4(1, 1, 1, 1);

		ImVec4* c = ImGui::GetStyle().Colors;
		c[ImGuiCol_FrameBgHovered] = mixColor(p.frame, p.accent, 0.06f);
		c[ImGuiCol_FrameBgActive] = mixColor(p.frame, p.accent, 0.12f);
		c[ImGuiCol_ScrollbarGrabHovered] = withAlpha(p.accent, 0.75f);
		c[ImGuiCol_ScrollbarGrabActive] = p.accent;
		c[ImGuiCol_CheckMark] = p.accent;
		c[ImGuiCol_SliderGrab] = p.accent;
		c[ImGuiCol_SliderGrabActive] = p.accentDark;
		c[ImGuiCol_ButtonHovered] = mixColor(p.card, p.accent, 0.10f);
		c[ImGuiCol_ButtonActive] = mixColor(p.card, p.accent, 0.28f);
		c[ImGuiCol_HeaderHovered] = mixColor(p.card, p.accent, 0.14f);
		c[ImGuiCol_HeaderActive] = mixColor(p.card, p.accent, 0.26f);
		c[ImGuiCol_SeparatorHovered] = withAlpha(p.accent, 0.7f);
		c[ImGuiCol_SeparatorActive] = p.accent;
		c[ImGuiCol_ResizeGrip] = withAlpha(p.accent, 0.15f);
		c[ImGuiCol_ResizeGripHovered] = withAlpha(p.accent, 0.5f);
		c[ImGuiCol_ResizeGripActive] = withAlpha(p.accent, 0.85f);
		c[ImGuiCol_InputTextCursor] = p.accentDark;
		c[ImGuiCol_TabHovered] = mixColor(p.card, p.accent, 0.12f);
		// The active tab uses the hover color, a little brighter.
		c[ImGuiCol_TabSelected] = mixColor(p.card, p.accent, 0.20f);
		c[ImGuiCol_TabSelectedOverline] = p.accent;
		c[ImGuiCol_DockingPreview] = withAlpha(p.accent, 0.45f);
		c[ImGuiCol_PlotLines] = p.accent;
		c[ImGuiCol_PlotLinesHovered] = p.pink;
		c[ImGuiCol_PlotHistogram] = p.accent;
		c[ImGuiCol_PlotHistogramHovered] = p.pink;
		c[ImGuiCol_TextLink] = p.accentDark;
		c[ImGuiCol_TextSelectedBg] = withAlpha(p.accent, 0.35f);
		c[ImGuiCol_NavCursor] = p.accent;
		c[ImGuiCol_NavWindowingHighlight] = withAlpha(p.accent, 0.7f);

		accentColor = colIndex;
	}
}
