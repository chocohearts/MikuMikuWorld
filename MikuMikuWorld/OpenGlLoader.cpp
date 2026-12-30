#define STB_IMAGE_IMPLEMENTATION
#ifdef _WIN32
#define STBI_WINDOWS_UTF8
#endif

#include "Application.h"
#include "ApplicationConfiguration.h"
#include "UI.h"
#include "stb_image.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif

namespace MikuMikuWorld
{
	void frameBufferResizeCallback(GLFWwindow* window, int width, int height)
	{
		glViewport(0, 0, width, height);
	}

	void windowSizeCallback(GLFWwindow* window, int width, int height)
	{
		if (!Application::windowState.maximized && !Application::windowState.fullScreen)
		{
			Application::windowState.size.x = width;
			Application::windowState.size.y = height;
		}
	}

	void windowPositionCallback(GLFWwindow* window, int x, int y)
	{
		if (!Application::windowState.maximized && !Application::windowState.fullScreen)
		{
			Application::windowState.position.x = x;
			Application::windowState.position.y = y;
		}
	}

	void windowCloseCallback(GLFWwindow* window)
	{
		glfwSetWindowShouldClose(window, 0);
		Application::windowState.closing = true;
	}

	void windowMaximizeCallback(GLFWwindow* window, int _maximized)
	{
		Application::windowState.maximized = _maximized;
	}

	Result Application::initOpenGL()
	{
		// GLFW initializion
		const char* glfwErrorDescription = NULL;
		int possibleError = GLFW_NO_ERROR;

		glfwInit();
#ifndef __EMSCRIPTEN__
		possibleError = glfwGetError(&glfwErrorDescription);
		if (possibleError != GLFW_NO_ERROR)
		{
			glfwTerminate();
			return Result(ResultStatus::Error, "Failed to initialize GLFW.\n" + std::string(glfwErrorDescription));
		}
#endif

		glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
		glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
		glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
		glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
		glfwWindowHint(GLFW_AUTO_ICONIFY, GLFW_FALSE);

		int width{ static_cast<int>(config.windowSize.x) }, height{ static_cast<int>(config.windowSize.y) };

		if (config.fullScreen)
		{
			GLFWmonitor* mainMonitor = glfwGetPrimaryMonitor();
			const GLFWvidmode* mode = glfwGetVideoMode(mainMonitor);

			width = mode->width, height = mode->height;
			window = glfwCreateWindow(width, height, APP_NAME, mainMonitor, NULL);
		}
		else
		{
			window = glfwCreateWindow(width, height, APP_NAME, NULL, NULL);
		}

#ifdef __EMSCRIPTEN__
		// Emscripten's GLFW has no glfwGetError.
		if (!window)
		{
			glfwTerminate();
			return Result(ResultStatus::Error, "Failed to create GLFW Window.");
		}
#else
		possibleError = glfwGetError(&glfwErrorDescription);
		if (possibleError != GLFW_NO_ERROR)
		{
			glfwTerminate();
			return Result(ResultStatus::Error, "Failed to create GLFW Window.\n" + std::string(glfwErrorDescription));
		}
#endif

		glfwSetWindowPos(window, config.windowPos.x, config.windowPos.y);
		
		glfwMakeContextCurrent(window);
		glfwSetWindowTitle(window, APP_NAME " - Untitled");
		glfwSetWindowPosCallback(window, windowPositionCallback);
		glfwSetWindowSizeCallback(window, windowSizeCallback);
		glfwSetFramebufferSizeCallback(window, frameBufferResizeCallback);
		glfwSetWindowCloseCallback(window, windowCloseCallback);
		glfwSetWindowMaximizeCallback(window, windowMaximizeCallback);
#ifndef _WIN32
		glfwSetWindowUserPointer(window, this);
		glfwSetDropCallback(window, [](GLFWwindow* window, int count, const char** paths)
		{
			auto* app = static_cast<Application*>(glfwGetWindowUserPointer(window));
			if (!app)
				return;

			for (int i = 0; i < count; ++i)
				app->appendOpenFile(paths[i]);
		});
#endif

#ifdef __EMSCRIPTEN__
		// The browser page owns the size: fit the canvas and the GLFW window to it, and follow resizes.
		const int pageWidth = EM_ASM_INT({ return document.getElementById('canvas').clientWidth; });
		const int pageHeight = EM_ASM_INT({ return document.getElementById('canvas').clientHeight; });
		if (pageWidth > 0 && pageHeight > 0)
			glfwSetWindowSize(window, pageWidth, pageHeight);

		emscripten_set_resize_callback(
			EMSCRIPTEN_EVENT_TARGET_WINDOW, this, 0,
			[](int, const EmscriptenUiEvent*, void* userData) -> EM_BOOL
			{
				Application* app = static_cast<Application*>(userData);
				if (app->getGlfwWindow())
				{
					const int w = EM_ASM_INT({ return document.getElementById('canvas').clientWidth; });
					const int h = EM_ASM_INT({ return document.getElementById('canvas').clientHeight; });
					if (w > 0 && h > 0)
						glfwSetWindowSize(app->getGlfwWindow(), w, h);
				}
				return EM_TRUE;
			});
#endif

		UI::setDarkMode(UI::isSystemDarkMode());

		std::string iconFilename = appDir + "res/mmw_icon.png";
		if (IO::File::exists(iconFilename))
		{
			GLFWimage images[1]{};
			images[0].pixels = stbi_load(iconFilename.c_str(), &images[0].width, &images[0].height, 0, 4); //rgba channels 
			glfwSetWindowIcon(window, 1, images);
			stbi_image_free(images[0].pixels);
		}

		// GLAD initializtion
#ifndef __EMSCRIPTEN__
		if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
		{
			glfwTerminate();
			return Result(ResultStatus::Error, "Failed to fetch OpenGL proc address.");
		}
#endif

		glfwSwapInterval(config.vsync);
		if (config.maximized && !config.fullScreen)
			glfwMaximizeWindow(window);

#ifndef __EMSCRIPTEN__
		glLineWidth(1.0f);
		glPointSize(1.0f);
		glEnablei(GL_BLEND, 0);
#else
		// WebGL 2 has no glPointSize and only has glEnablei in GLES 3.2.
		glLineWidth(1.0f);
		glEnable(GL_BLEND);
#endif
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
		glViewport(0, 0, width, height);

		return Result::Ok();
	}
}
