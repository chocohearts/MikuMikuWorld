#include "Utilities.h"
#include "ImGui/imgui_stdlib.h"
#include "ImGui/imgui_internal.h"
#include "UI.h"
#include "Audio/AudioManager.h"
#include "Colors.h"
#include "ResourceManager.h"
#include "TimelineMode.h"
#include <string>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cfloat>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>

#include <Windows.h>
#include "dwmapi.h"
#endif

#undef min
#undef max

namespace MikuMikuWorld
{
	const ImVec2 UI::_btnNormal{ 24, 24 };
	const ImVec2 UI::_btnSmall{ 19, 19 };
	const ImVec2 UI::_toolbarBtnSize{ 22, 22 };
	const ImVec2 UI::_toolbarBtnImgSize{ 19, 19 };

	ImVec2 UI::btnNormal{ UI::_btnNormal };
	ImVec2 UI::btnSmall{ UI::_btnSmall };
	ImVec2 UI::toolbarBtnSize{ UI::_toolbarBtnSize };
	ImVec2 UI::toolbarBtnImgSize{ UI::_toolbarBtnImgSize };
	char UI::idStr[256];

	std::vector<ImVec4> UI::accentColors
	{
		ImVec4{ 0.10f, 0.10f, 0.10f, 1.00f }, // User
		ImVec4{ 0.467f, 0.933f, 0.867f, 1.00f }, // Default
		ImVec4{ 0.30f, 0.31f, 0.86f, 1.00f }, // Light Music
		ImVec4{ 0.40f, 0.69f, 0.15f, 1.00f }, // Idol
		ImVec4{ 0.76f, 0.05f, 0.32f, 1.00f }, // Street
		ImVec4{ 0.81f, 0.45f, 0.06f, 1.00f }, // Theme Park
		ImVec4{ 0.50f, 0.25f, 0.55f, 1.00f }, // School Refusal
	};

	namespace
	{
		// Draws a glyph so that its visible ink sits in the center of [a, b], not its advance box.
		void drawCenteredGlyph(ImDrawList* drawList, ImVec2 a, ImVec2 b, const char* glyph, ImU32 color)
		{
			if (!drawList || !glyph || !*glyph)
				return;

			const int vtxStart = drawList->VtxBuffer.Size;
			drawList->AddText(a, color, glyph);
			if (drawList->VtxBuffer.Size <= vtxStart)
				return;

			ImVec2 low(FLT_MAX, FLT_MAX);
			ImVec2 high(-FLT_MAX, -FLT_MAX);
			for (int i = vtxStart; i < drawList->VtxBuffer.Size; ++i)
			{
				const ImVec2 p = drawList->VtxBuffer[i].pos;
				low.x = std::min(low.x, p.x);
				low.y = std::min(low.y, p.y);
				high.x = std::max(high.x, p.x);
				high.y = std::max(high.y, p.y);
			}

			const float shiftX = std::floor((a.x + b.x) * 0.5f - (low.x + high.x) * 0.5f);
			const float shiftY = std::floor((a.y + b.y) * 0.5f - (low.y + high.y) * 0.5f);
			for (int i = vtxStart; i < drawList->VtxBuffer.Size; ++i)
			{
				drawList->VtxBuffer[i].pos.x += shiftX;
				drawList->VtxBuffer[i].pos.y += shiftY;
			}
		}

	}

	namespace
	{
		// UI touch ripple, based on the Project SEKAI UI touch effect (ScreenLayerTouchEffect / fx_Tap_single).
		// The source flipbook has 16 frames over 0.5 s: a dot appears, then two rings expand and fade.
		constexpr float touchRippleDuration = 0.5f;
		constexpr int touchRippleFrameCount = 16;
		constexpr int touchRippleMaxCount = 5;
		// The 256 px flipbook frame is drawn at 160 px, as in the source prefab.
		constexpr float touchRippleFrameScale = 160.0f / 256.0f;

		struct TouchRippleFrame
		{
			float dotRadius;
			float dotAlpha;
			float innerRadius;
			float innerThickness;
			float innerAlpha;
			float outerRadius;
			float outerThickness;
			float outerAlpha;
		};

		// Radii and thickness are in flipbook pixels, alpha is 0..1. Values measured from the flipbook frames.
		constexpr TouchRippleFrame touchRippleFrames[touchRippleFrameCount]
		{
			// dot radius, alpha, inner radius, thickness, alpha, outer radius, thickness, alpha
			{ 18.0f, 0.30f,  0.0f, 0.0f, 0.00f,   0.0f,  0.0f, 0.00f },
			{ 12.0f, 0.30f, 49.0f, 12.0f, 0.30f,   0.0f,  0.0f, 0.00f },
			{ 16.0f, 0.30f, 44.0f, 10.0f, 0.42f,  89.0f, 20.0f, 0.42f },
			{ 16.0f, 0.28f, 54.5f,  9.0f, 0.53f,  94.5f, 17.0f, 0.53f },
			{ 18.0f, 0.24f, 61.0f,  8.0f, 0.65f,  99.5f, 15.0f, 0.65f },
			{ 18.0f, 0.18f, 66.5f,  7.0f, 0.77f, 103.5f, 13.0f, 0.77f },
			{ 18.0f, 0.12f, 70.0f,  6.0f, 0.89f, 106.5f, 11.0f, 0.89f },
			{  0.0f, 0.00f, 73.5f,  5.0f, 1.00f, 108.5f,  9.0f, 1.00f },
			{  0.0f, 0.00f, 76.0f,  4.0f, 1.00f, 110.5f,  7.0f, 1.00f },
			{  0.0f, 0.00f, 78.0f,  2.0f, 0.98f, 112.0f,  6.0f, 1.00f },
			{  0.0f, 0.00f, 80.0f,  2.0f, 0.87f, 113.0f,  4.0f, 1.00f },
			{  0.0f, 0.00f, 81.5f,  1.0f, 0.65f, 114.5f,  3.0f, 0.96f },
			{  0.0f, 0.00f, 82.5f,  1.0f, 0.15f, 115.0f,  2.0f, 0.71f },
			{  0.0f, 0.00f, 83.0f,  1.0f, 0.15f, 115.5f,  1.0f, 0.31f },
			{  0.0f, 0.00f,  0.0f,  0.0f, 0.00f,   0.0f,  0.0f, 0.00f },
			{  0.0f, 0.00f,  0.0f,  0.0f, 0.00f,   0.0f,  0.0f, 0.00f },
		};

		struct ActiveTouchRipple
		{
			ImVec2 position{ 0.0f, 0.0f };
			float age = 0.0f;
			bool active = false;
		};

		ActiveTouchRipple activeTouchRipples[touchRippleMaxCount];

		TouchRippleFrame interpolateTouchRippleFrame(float frame)
		{
			const int indexA = std::clamp(static_cast<int>(frame), 0, touchRippleFrameCount - 1);
			const int indexB = std::min(indexA + 1, touchRippleFrameCount - 1);
			const float t = std::clamp(frame - static_cast<float>(indexA), 0.0f, 1.0f);
			const TouchRippleFrame& a = touchRippleFrames[indexA];
			const TouchRippleFrame& b = touchRippleFrames[indexB];

			auto lerp = [t](float from, float to) { return from + (to - from) * t; };
			TouchRippleFrame result;
			result.dotRadius = lerp(a.dotRadius, b.dotRadius);
			result.dotAlpha = lerp(a.dotAlpha, b.dotAlpha);
			result.innerRadius = lerp(a.innerRadius, b.innerRadius);
			result.innerThickness = lerp(a.innerThickness, b.innerThickness);
			result.innerAlpha = lerp(a.innerAlpha, b.innerAlpha);
			result.outerRadius = lerp(a.outerRadius, b.outerRadius);
			result.outerThickness = lerp(a.outerThickness, b.outerThickness);
			result.outerAlpha = lerp(a.outerAlpha, b.outerAlpha);
			return result;
		}
	}

	namespace
	{
		// Tap triangles and long-hold loop of the Project SEKAI UI touch effect.
		// fx_Tap_single: particle2 and particle2_1 (pastel triangles, tex_sekai_01_1), particle3 (additive triangle, tex_sekai_02_1).
		// fx_Tap_loop: particle2 and particle3 (orbiting triangles), PT_01 (white ring), PT_02 (additive glow), repeated while the pointer is held still.
		constexpr float touchHoldDelay = 0.4f;
		// Size factor for the whole touch effect (ripple, triangles and hold loop), to fit the app UI. 1.0 is the source prefab size.
		constexpr float touchParticleScale = 0.5f;

		// Lossy scale of the triangle emitters in the source prefab (157 * 157 * 0.00139 and 210 * 210 * 0.00139).
		constexpr float touchTapScale = 34.262f;
		constexpr float touchHoldScale = 61.299f;
		constexpr float touchTapSpawnRadius = 0.8f * touchTapScale * touchParticleScale;

		constexpr int touchTapTrianglePoolSize = 160;
		constexpr int touchHoldTrianglePoolSize = 48;
		constexpr int touchHoldFlarePoolSize = 8;
		constexpr int touchHoldRingPoolSize = 4;

		constexpr float touchHoldTriangleInterval = 1.0f / 6.0f;
		constexpr float touchHoldRingInterval = 1.4f;
		constexpr float touchHoldRingDuration = 0.45f;
		constexpr float touchHoldRingScale = 330.0f / 256.0f * touchParticleScale;
		constexpr float touchHoldFlareInterval = 0.25f;
		constexpr float touchHoldFlareDuration = 0.5f;
		// Visible glow radius of the 650 px flare quad (tex_tap_flare.png fades out at 72 of 128 px).
		constexpr float touchHoldFlareRadius = 183.0f * touchParticleScale;
		constexpr float touchHoldSpawnRadiusInner = 0.48f * 3.0f * touchHoldScale * touchParticleScale;
		constexpr float touchHoldSpawnRadiusOuter = 3.0f * touchHoldScale * touchParticleScale;

		struct TouchTriangleColor
		{
			ImVec4 fill;
			ImVec4 outline;
		};

		// Triangle fill and outline colors sampled from the 2x2 pastel atlas (tex_sekai_01_1 / tex_sekai_01_2).
		const TouchTriangleColor touchTriangleColors[4]
		{
			{ ImVec4(1.000f, 0.659f, 0.831f, 1.0f), ImVec4(1.000f, 0.784f, 0.784f, 1.0f) }, // pink
			{ ImVec4(1.000f, 1.000f, 0.667f, 1.0f), ImVec4(1.000f, 0.890f, 0.780f, 1.0f) }, // yellow
			{ ImVec4(0.573f, 0.984f, 0.937f, 1.0f), ImVec4(0.725f, 1.000f, 0.655f, 1.0f) }, // green
			{ ImVec4(0.651f, 0.843f, 1.000f, 1.0f), ImVec4(0.765f, 0.808f, 1.000f, 1.0f) }, // blue
		};
		constexpr float touchTapFillAlpha = 0.40f;
		constexpr float touchTapOutlineAlpha = 0.56f;
		constexpr float touchHoldFillAlpha = 0.61f;
		constexpr float touchHoldOutlineAlpha = 0.84f;

		struct TouchTapTriangle
		{
			ImVec2 origin{ 0.0f, 0.0f };
			float direction = 0.0f;
			float startDistance = 0.0f;
			float speed = 0.0f;
			float angle = 0.0f;
			float spin = 0.0f;
			float age = 0.0f;
			float lifetime = 0.0f;
			float size = 0.0f;
			int colorIndex = 0; // 0..3 pastel, -1 additive white
			bool active = false;
		};

		struct TouchHoldTriangle
		{
			ImVec2 origin{ 0.0f, 0.0f };
			float startAngle = 0.0f;
			float radius = 0.0f;
			float radiusSpeed = 0.0f;
			float orbitSpeed = 0.0f;
			float angle = 0.0f;
			float spin = 0.0f;
			float age = 0.0f;
			float lifetime = 0.0f;
			float size = 0.0f;
			int colorIndex = 0; // 0..3 pastel, -1 additive white
			bool active = false;
		};

		struct TouchHoldFlare
		{
			ImVec2 position{ 0.0f, 0.0f };
			float age = 0.0f;
			float lifetime = 0.0f;
			bool active = false;
		};

		struct TouchHoldRing
		{
			ImVec2 position{ 0.0f, 0.0f };
			float age = 0.0f;
			bool active = false;
		};

		struct TouchHoldRingFrame
		{
			float radius;
			float thickness;
			float alpha;
		};

		// Ring radius, thickness and alpha measured from the 4x4 flipbook tex_tap_texturesheet_1 (256 px tiles).
		constexpr TouchHoldRingFrame touchHoldRingFrames[16]
		{
			{ 62.0f, 8.0f, 0.501f }, { 74.0f, 12.5f, 0.502f }, { 85.5f, 15.0f, 0.503f }, { 90.0f, 14.0f, 0.502f },
			{ 93.5f, 13.0f, 0.502f }, { 96.5f, 11.0f, 0.502f }, { 99.5f, 9.0f, 0.505f }, { 102.0f, 8.0f, 0.502f },
			{ 104.5f, 7.0f, 0.502f }, { 107.0f, 6.0f, 0.505f }, { 109.0f, 4.0f, 0.505f }, { 110.5f, 3.0f, 0.489f },
			{ 112.0f, 2.0f, 0.484f }, { 113.0f, 2.0f, 0.281f }, { 114.5f, 1.5f, 0.124f }, { 115.0f, 1.0f, 0.076f },
		};

		TouchTapTriangle tapTriangles[touchTapTrianglePoolSize];
		TouchHoldTriangle holdTriangles[touchHoldTrianglePoolSize];
		TouchHoldFlare holdFlares[touchHoldFlarePoolSize];
		TouchHoldRing holdRings[touchHoldRingPoolSize];

		struct TouchHoldState
		{
			bool pressed = false;
			bool active = false;
			ImVec2 position{ 0.0f, 0.0f };
			ImVec2 lastMouse{ 0.0f, 0.0f };
			float stillTime = 0.0f;
			float ringTimer = 0.0f;
			float flareTimer = 0.0f;
			float triangleTimer = 0.0f;
		};

		TouchHoldState touchHold;

		float touchRandom(float low, float high)
		{
			const float unit = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
			return low + (high - low) * unit;
		}

		// Alpha ramp 0 -> 1 (inEnd) -> 1 -> 0 (outStart..1), matching the source Color over Lifetime keys.
		float touchFadeInOut(float t, float inEnd, float outStart)
		{
			if (t <= 0.0f || t >= 1.0f)
				return 0.0f;
			if (t < inEnd)
				return t / inEnd;
			if (t > outStart)
				return (1.0f - t) / (1.0f - outStart);
			return 1.0f;
		}

		// Size over Lifetime key curve (0 -> 0.848 at 19% -> 0.947 at 31% -> 1).
		float touchPopSize(float t)
		{
			if (t <= 0.0f)
				return 0.0f;
			if (t < 0.19f)
				return 0.848f * t / 0.19f;
			if (t < 0.31f)
				return 0.848f + (0.947f - 0.848f) * (t - 0.19f) / 0.12f;
			if (t < 1.0f)
				return 0.947f + (1.0f - 0.947f) * (t - 0.31f) / 0.69f;
			return 1.0f;
		}

		TouchHoldRingFrame interpolateTouchHoldRingFrame(float frame)
		{
			const int indexA = std::clamp(static_cast<int>(frame), 0, 15);
			const int indexB = std::min(indexA + 1, 15);
			const float t = std::clamp(frame - static_cast<float>(indexA), 0.0f, 1.0f);
			const TouchHoldRingFrame& a = touchHoldRingFrames[indexA];
			const TouchHoldRingFrame& b = touchHoldRingFrames[indexB];
			auto lerp = [t](float from, float to) { return from + (to - from) * t; };
			TouchHoldRingFrame result;
			result.radius = lerp(a.radius, b.radius);
			result.thickness = lerp(a.thickness, b.thickness);
			result.alpha = lerp(a.alpha, b.alpha);
			return result;
		}

		void spawnTapTriangle(ImVec2 origin, int colorIndex, float minSize, float maxSize, float minLifetime, float maxLifetime)
		{
			for (TouchTapTriangle& particle : tapTriangles)
			{
				if (particle.active)
					continue;

				particle.origin = origin;
				particle.direction = touchRandom(0.0f, 2.0f * IM_PI);
				particle.startDistance = touchTapSpawnRadius;
				particle.speed = touchRandom(35.0f, 100.0f) * touchParticleScale;
				particle.angle = touchRandom(-IM_PI, IM_PI);
				particle.spin = 0.2618f + touchRandom(0.436f, 0.785f);
				particle.age = 0.0f;
				particle.lifetime = touchRandom(minLifetime, maxLifetime);
				particle.size = touchRandom(minSize, maxSize) * touchParticleScale;
				particle.colorIndex = colorIndex;
				particle.active = true;
				return;
			}
		}

		// Burst of fx_Tap_single: 8 pastel (particle2), 7 smaller pastel (particle2_1) and 5 additive white (particle3).
		void spawnTapTriangles(ImVec2 origin)
		{
			for (int i = 0; i < 8; ++i)
				spawnTapTriangle(origin, std::rand() % 4, 0.70f * touchTapScale, 1.0f * touchTapScale, 0.1f, 0.7f);
			for (int i = 0; i < 7; ++i)
				spawnTapTriangle(origin, std::rand() % 4, 0.236f * touchTapScale, 1.0f * touchTapScale, 0.2f, 0.7f);
			for (int i = 0; i < 5; ++i)
				spawnTapTriangle(origin, -1, 0.081f * touchTapScale, 1.0f * touchTapScale, 0.3f, 0.7f);
		}

		void spawnHoldTriangle(ImVec2 origin, int colorIndex)
		{
			for (TouchHoldTriangle& particle : holdTriangles)
			{
				if (particle.active)
					continue;

				particle.origin = origin;
				particle.startAngle = touchRandom(0.0f, 2.0f * IM_PI);
				particle.radius = touchRandom(touchHoldSpawnRadiusInner, touchHoldSpawnRadiusOuter);
				particle.radiusSpeed = touchRandom(0.0f, 0.45f) * touchParticleScale;
				particle.orbitSpeed = touchRandom(-0.48f, -0.14f);
				particle.angle = touchRandom(-IM_PI, IM_PI);
				particle.spin = 0.2618f;
				particle.age = 0.0f;
				particle.lifetime = touchRandom(0.3f, 1.5f);
				particle.size = (colorIndex >= 0 ? touchRandom(0.05f, 0.1f) : touchRandom(0.2f, 0.7f)) * touchHoldScale * touchParticleScale;
				particle.colorIndex = colorIndex;
				particle.active = true;
				return;
			}
		}

		void spawnHoldFlare(ImVec2 position)
		{
			for (TouchHoldFlare& flare : holdFlares)
			{
				if (flare.active)
					continue;

				flare.position = position;
				flare.age = 0.0f;
				flare.lifetime = touchHoldFlareDuration;
				flare.active = true;
				return;
			}
		}

		void spawnHoldRing(ImVec2 position)
		{
			for (TouchHoldRing& ring : holdRings)
			{
				if (ring.active)
					continue;

				ring.position = position;
				ring.age = 0.0f;
				ring.active = true;
				return;
			}
		}

		void setTouchAdditiveBlend(const ImDrawList*, const ImDrawCmd*)
		{
			glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE);
		}

		void drawTouchTriangleShape(ImDrawList* drawList, ImVec2 center, float size, float angle, ImU32 fillColor, ImU32 outlineColor, float outlineThickness)
		{
			const float c = std::cos(angle);
			const float s = std::sin(angle);
			const ImVec2 local[3]
			{
				ImVec2(0.0f, -0.457f),
				ImVec2(-0.49f, 0.418f),
				ImVec2(0.49f, 0.418f),
			};
			ImVec2 point[3];
			for (int i = 0; i < 3; ++i)
			{
				const float x = local[i].x * size;
				const float y = local[i].y * size;
				point[i] = ImVec2(center.x + x * c - y * s, center.y + x * s + y * c);
			}
			drawList->AddTriangleFilled(point[0], point[1], point[2], fillColor);
			if ((outlineColor & IM_COL32_A_MASK) != 0 && outlineThickness > 0.0f)
				drawList->AddTriangle(point[0], point[1], point[2], outlineColor, outlineThickness);
		}

		// Additive white triangle (particle3): color runs from (0.39, 0.42, 0.52) to (0.14, 0.18, 0.3), alpha peaks at 0.5.
		ImU32 touchWhiteTriangleColor(float t, float inEnd, float outStart)
		{
			const float alpha = 0.5f * touchFadeInOut(t, inEnd, outStart);
			const float clamped = std::clamp(t, 0.0f, 1.0f);
			return ImGui::GetColorU32(ImVec4(0.39f - 0.25f * clamped, 0.42f - 0.24f * clamped, 0.52f - 0.22f * clamped, alpha));
		}

		// Soft additive glow of tex_tap_flare.png. Alpha by radius follows the texture profile.
		void drawTouchGlow(ImDrawList* drawList, ImVec2 center, float radius, float alpha)
		{
			if (radius <= 0.0f || alpha <= 0.0f)
				return;

			static constexpr float stops[][2]
			{
				{ 0.000f, 1.00f }, { 0.167f, 1.00f }, { 0.333f, 0.96f }, { 0.500f, 0.77f },
				{ 0.667f, 0.44f }, { 0.833f, 0.16f }, { 0.944f, 0.03f }, { 1.000f, 0.00f },
			};
			auto profile = [](float u)
			{
				if (u <= 0.0f)
					return 1.0f;
				if (u >= 1.0f)
					return 0.0f;
				for (size_t i = 1; i < sizeof(stops) / sizeof(stops[0]); ++i)
				{
					if (u <= stops[i][0])
					{
						const float span = stops[i][0] - stops[i - 1][0];
						const float k = span > 0.0f ? (u - stops[i - 1][0]) / span : 0.0f;
						return stops[i - 1][1] + (stops[i][1] - stops[i - 1][1]) * k;
					}
				}
				return 0.0f;
			};

			// Additive stack of discs: cumulative alpha at radius u * radius is alpha * profile(u).
			constexpr int steps = 12;
			for (int i = 1; i <= steps; ++i)
			{
				const float uInner = static_cast<float>(i - 1) / static_cast<float>(steps);
				const float uOuter = static_cast<float>(i) / static_cast<float>(steps);
				const float stepAlpha = alpha * (profile(uInner) - profile(uOuter));
				if (stepAlpha <= 0.0f)
					continue;
				drawList->AddCircleFilled(center, radius * uOuter, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, stepAlpha)), 48);
			}
		}
	}

	const char* UI::labelID(const char* label)
	{
		strcpy(idStr, "##");
		strcpy(idStr + 2, label);
		return idStr;
	}

	void UI::updateTouchRipple(bool spawn)
	{
		const ImGuiIO& io = ImGui::GetIO();
		const float deltaTime = std::clamp(io.DeltaTime, 0.0f, 0.1f);

		ActiveTouchRipple* oldest = nullptr;
		for (ActiveTouchRipple& ripple : activeTouchRipples)
		{
			if (!ripple.active)
				continue;

			ripple.age += deltaTime;
			if (ripple.age >= touchRippleDuration)
			{
				ripple.active = false;
				continue;
			}

			if (!oldest || ripple.age > oldest->age)
				oldest = &ripple;
		}

		for (TouchTapTriangle& particle : tapTriangles)
		{
			if (!particle.active)
				continue;
			particle.age += deltaTime;
			if (particle.age >= particle.lifetime)
				particle.active = false;
		}

		for (TouchHoldTriangle& particle : holdTriangles)
		{
			if (!particle.active)
				continue;
			particle.age += deltaTime;
			if (particle.age >= particle.lifetime)
				particle.active = false;
		}

		for (TouchHoldFlare& flare : holdFlares)
		{
			if (!flare.active)
				continue;
			flare.age += deltaTime;
			if (flare.age >= flare.lifetime)
				flare.active = false;
		}

		for (TouchHoldRing& ring : holdRings)
		{
			if (!ring.active)
				continue;
			ring.age += deltaTime;
			if (ring.age >= touchHoldRingDuration)
				ring.active = false;
		}

		if (!spawn)
		{
			touchHold.pressed = false;
			touchHold.active = false;
			return;
		}

		const ImVec2 mousePos = io.MousePos;
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMousePosValid())
		{
			ActiveTouchRipple* slot = nullptr;
			for (ActiveTouchRipple& ripple : activeTouchRipples)
			{
				if (!ripple.active)
				{
					slot = &ripple;
					break;
				}
			}

			if (!slot)
				slot = oldest ? oldest : &activeTouchRipples[0];

			slot->position = mousePos;
			slot->age = 0.0f;
			slot->active = true;

			spawnTapTriangles(mousePos);

			// Start counting the long hold from this press.
			touchHold.pressed = true;
			touchHold.active = false;
			touchHold.position = mousePos;
			touchHold.lastMouse = mousePos;
			touchHold.stillTime = 0.0f;
			touchHold.ringTimer = 0.0f;
			touchHold.flareTimer = 0.0f;
			touchHold.triangleTimer = 0.0f;
			return;
		}

		if (!touchHold.pressed)
			return;

		if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::IsMousePosValid())
		{
			// Same rule as ScreenLayerTouchEffect: any pointer movement cancels the long hold.
			const bool moved = mousePos.x != touchHold.lastMouse.x || mousePos.y != touchHold.lastMouse.y;
			if (!moved)
				touchHold.stillTime = std::min(touchHold.stillTime + deltaTime, touchHoldDelay);

			const bool wantHold = !moved && touchHold.stillTime >= touchHoldDelay;
			if (wantHold && !touchHold.active)
			{
				touchHold.active = true;
				touchHold.position = mousePos;
				touchHold.ringTimer = 0.0f;
				touchHold.flareTimer = 0.0f;
				touchHold.triangleTimer = 0.0f;
			}
			else if (!wantHold)
			{
				touchHold.active = false;
			}

			if (touchHold.active)
			{
				touchHold.ringTimer -= deltaTime;
				if (touchHold.ringTimer <= 0.0f)
				{
					touchHold.ringTimer += touchHoldRingInterval;
					spawnHoldRing(touchHold.position);
				}

				touchHold.flareTimer -= deltaTime;
				if (touchHold.flareTimer <= 0.0f)
				{
					touchHold.flareTimer += touchHoldFlareInterval;
					spawnHoldFlare(touchHold.position);
				}

				touchHold.triangleTimer -= deltaTime;
				if (touchHold.triangleTimer <= 0.0f)
				{
					touchHold.triangleTimer += touchHoldTriangleInterval;
					spawnHoldTriangle(touchHold.position, std::rand() % 4);
					spawnHoldTriangle(touchHold.position, -1);
				}
			}

			touchHold.lastMouse = mousePos;
			return;
		}

		touchHold.pressed = false;
		touchHold.active = false;
	}

	void UI::drawTouchRipple()
	{
		ImDrawList* drawList = ImGui::GetForegroundDrawList();
		if (!drawList)
			return;

		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const float dpiScale = viewport && viewport->DpiScale > 0.0f ? viewport->DpiScale : 1.0f;
		const float scale = touchRippleFrameScale * touchParticleScale * dpiScale;
		// The source ripple uses the SEKAI mint accent, so follow the current accent color.
		const ImVec4 accent = ImGui::GetStyle().Colors[ImGuiCol_CheckMark];
		auto color = [&accent](float alpha)
		{
			return ImGui::GetColorU32(ImVec4(accent.x, accent.y, accent.z, accent.w * alpha));
		};
		auto white = [](float alpha)
		{
			return ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, alpha));
		};

		// Long-hold pastel triangles orbit and fade around the held point (fx_Tap_loop / particle2).
		for (const TouchHoldTriangle& particle : holdTriangles)
		{
			if (!particle.active || particle.colorIndex < 0)
				continue;

			const float t = std::clamp(particle.age / particle.lifetime, 0.0f, 1.0f);
			const float alpha = touchFadeInOut(t, 0.34f, 0.60f);
			if (alpha <= 0.0f)
				continue;

			const float radialAngle = particle.startAngle + particle.orbitSpeed * particle.age;
			const float radius = (particle.radius + particle.radiusSpeed * particle.age) * dpiScale;
			const ImVec2 center(particle.origin.x + std::cos(radialAngle) * radius, particle.origin.y + std::sin(radialAngle) * radius);
			const float size = particle.size * dpiScale;
			const TouchTriangleColor& triangleColor = touchTriangleColors[particle.colorIndex];
			const ImU32 fill = ImGui::GetColorU32(ImVec4(triangleColor.fill.x, triangleColor.fill.y, triangleColor.fill.z, touchHoldFillAlpha * alpha));
			const ImU32 outline = ImGui::GetColorU32(ImVec4(triangleColor.outline.x, triangleColor.outline.y, triangleColor.outline.z, touchHoldOutlineAlpha * alpha));
			drawTouchTriangleShape(drawList, center, size, particle.angle + particle.spin * particle.age, fill, outline, std::max(size * 0.06f, 1.0f));
		}

		// Long-hold white ring (fx_Tap_loop / PT_01), one pulse at start and then every 1.4 s.
		for (const TouchHoldRing& ring : holdRings)
		{
			if (!ring.active)
				continue;

			const float progress = std::clamp(ring.age / touchHoldRingDuration, 0.0f, 1.0f);
			const TouchHoldRingFrame frame = interpolateTouchHoldRingFrame(progress * 16.0f);
			if (frame.alpha <= 0.0f || frame.radius <= 0.0f)
				continue;

			drawList->AddCircle(ring.position, frame.radius * touchHoldRingScale * dpiScale, white(frame.alpha), 0, std::max(frame.thickness * touchHoldRingScale * dpiScale, 0.5f));
		}

		// Tap ripple (fx_Tap_single / PT_01).
		for (const ActiveTouchRipple& ripple : activeTouchRipples)
		{
			if (!ripple.active)
				continue;

			const float progress = std::clamp(ripple.age / touchRippleDuration, 0.0f, 1.0f);
			const TouchRippleFrame frame = interpolateTouchRippleFrame(progress * static_cast<float>(touchRippleFrameCount));

			if (frame.outerAlpha > 0.0f && frame.outerRadius > 0.0f)
				drawList->AddCircle(ripple.position, frame.outerRadius * scale, color(frame.outerAlpha), 0, std::max(frame.outerThickness * scale, 0.5f));

			if (frame.innerAlpha > 0.0f && frame.innerRadius > 0.0f)
				drawList->AddCircle(ripple.position, frame.innerRadius * scale, color(frame.innerAlpha), 0, std::max(frame.innerThickness * scale, 0.5f));

			if (frame.dotAlpha > 0.0f && frame.dotRadius > 0.0f)
				drawList->AddCircleFilled(ripple.position, frame.dotRadius * scale, color(frame.dotAlpha));
		}

		// Tap pastel triangles (fx_Tap_single / particle2 and particle2_1).
		for (const TouchTapTriangle& particle : tapTriangles)
		{
			if (!particle.active || particle.colorIndex < 0)
				continue;

			const float t = std::clamp(particle.age / particle.lifetime, 0.0f, 1.0f);
			const float alpha = touchFadeInOut(t, 0.05f, 0.70f);
			if (alpha <= 0.0f)
				continue;

			const float distance = (particle.startDistance + particle.speed * particle.age) * dpiScale;
			const ImVec2 center(particle.origin.x + std::cos(particle.direction) * distance, particle.origin.y + std::sin(particle.direction) * distance);
			const float size = particle.size * touchPopSize(t) * dpiScale;
			const TouchTriangleColor& triangleColor = touchTriangleColors[particle.colorIndex];
			const ImU32 fill = ImGui::GetColorU32(ImVec4(triangleColor.fill.x, triangleColor.fill.y, triangleColor.fill.z, touchTapFillAlpha * alpha));
			const ImU32 outline = ImGui::GetColorU32(ImVec4(triangleColor.outline.x, triangleColor.outline.y, triangleColor.outline.z, touchTapOutlineAlpha * alpha));
			drawTouchTriangleShape(drawList, center, size, particle.angle + particle.spin * particle.age, fill, outline, std::max(size * 0.045f, 1.0f));
		}

		// Additive pass: flare glow pulses and white additive triangles (fx_Tap_loop / PT_02 and particle3).
		drawList->AddCallback(setTouchAdditiveBlend, nullptr);

		for (const TouchHoldFlare& flare : holdFlares)
		{
			if (!flare.active)
				continue;

			const float t = std::clamp(flare.age / flare.lifetime, 0.0f, 1.0f);
			const float alpha = 0.24f * touchFadeInOut(t, 0.5f, 0.5f);
			if (alpha <= 0.0f)
				continue;

			const float growth = 0.72f + 0.28f * t;
			drawTouchGlow(drawList, flare.position, touchHoldFlareRadius * growth * dpiScale, alpha);
		}

		for (const TouchTapTriangle& particle : tapTriangles)
		{
			if (!particle.active || particle.colorIndex >= 0)
				continue;

			const float t = std::clamp(particle.age / particle.lifetime, 0.0f, 1.0f);
			const ImU32 col = touchWhiteTriangleColor(t, 0.25f, 0.70f);
			if ((col & IM_COL32_A_MASK) == 0)
				continue;

			const float distance = (particle.startDistance + particle.speed * particle.age) * dpiScale;
			const ImVec2 center(particle.origin.x + std::cos(particle.direction) * distance, particle.origin.y + std::sin(particle.direction) * distance);
			drawTouchTriangleShape(drawList, center, particle.size * dpiScale, particle.angle + particle.spin * particle.age, col, 0, 0.0f);
		}

		for (const TouchHoldTriangle& particle : holdTriangles)
		{
			if (!particle.active || particle.colorIndex >= 0)
				continue;

			const float t = std::clamp(particle.age / particle.lifetime, 0.0f, 1.0f);
			const ImU32 col = touchWhiteTriangleColor(t, 0.25f, 0.70f);
			if ((col & IM_COL32_A_MASK) == 0)
				continue;

			const float radialAngle = particle.startAngle + particle.orbitSpeed * particle.age;
			const float radius = (particle.radius + particle.radiusSpeed * particle.age) * dpiScale;
			const ImVec2 center(particle.origin.x + std::cos(radialAngle) * radius, particle.origin.y + std::sin(radialAngle) * radius);
			drawTouchTriangleShape(drawList, center, particle.size * dpiScale, particle.angle + particle.spin * particle.age, col, 0, 0.0f);
		}

		drawList->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
	}

	void UI::updateUISounds()
	{
		static std::vector<ImGuiID> previousModalIds;

		ImGuiContext* ctx = ImGui::GetCurrentContext();
		std::vector<ImGuiID> currentModalIds;
		if (ctx)
		{
			for (int i = 0; i < ctx->OpenPopupStack.Size; ++i)
			{
				const ImGuiPopupData& popup = ctx->OpenPopupStack[i];
				if (popup.Window && (popup.Window->Flags & ImGuiWindowFlags_Modal) != 0)
					currentModalIds.push_back(popup.PopupId);
			}
		}

		for (const ImGuiID id : currentModalIds)
		{
			if (std::find(previousModalIds.begin(), previousModalIds.end(), id) == previousModalIds.end())
				Audio::requestUISound(Audio::UISound::Open);
		}

		for (const ImGuiID id : previousModalIds)
		{
			if (std::find(currentModalIds.begin(), currentModalIds.end(), id) == currentModalIds.end())
				Audio::requestUISound(Audio::UISound::Close);
		}

		// A tab in a dock node queues its selection when it is clicked. The next frame reads and clears this value.
		if (ctx)
		{
			for (int i = 0; i < ctx->DockContext.Nodes.Data.Size; ++i)
			{
				const ImGuiDockNode* node = static_cast<const ImGuiDockNode*>(ctx->DockContext.Nodes.Data[i].val_p);
				if (node && node->TabBar && node->TabBar->NextSelectedTabId != 0)
				{
					Audio::requestUISound(Audio::UISound::Select);
					break;
				}
			}
		}

		previousModalIds = std::move(currentModalIds);
		Audio::flushUISounds();
	}

	bool UI::button(const char* label, ImVec2 size)
	{
		const bool pressed = ImGui::Button(label, size); // default SEKAI card button from the theme
		if (pressed)
			Audio::requestUISound(Audio::UISound::Select);
		return pressed;
	}

	bool UI::beginCombo(const char* label, const char* preview)
	{
		const ImGuiID popupId = ImHashStr("##ComboPopup", 0, ImGui::GetID(label));
		const bool wasOpen = ImGui::IsPopupOpen(popupId, ImGuiPopupFlags_None);
		const bool open = ImGui::BeginCombo(label, preview);
		if (!wasOpen && ImGui::IsPopupOpen(popupId, ImGuiPopupFlags_None))
			Audio::requestUISound(Audio::UISound::Select);
		return open;
	}

	bool UI::combo(const char* label, int* current_item, const char* const items[], int items_count, int height_in_items)
	{
		const ImGuiID popupId = ImHashStr("##ComboPopup", 0, ImGui::GetID(label));
		const bool wasOpen = ImGui::IsPopupOpen(popupId, ImGuiPopupFlags_None);
		const bool changed = ImGui::Combo(label, current_item, items, items_count, height_in_items);
		if (changed || (!wasOpen && ImGui::IsPopupOpen(popupId, ImGuiPopupFlags_None)))
			Audio::requestUISound(Audio::UISound::Select);
		return changed;
	}

	bool UI::menuItem(const char* label, const char* shortcut, bool selected, bool enabled)
	{
		const bool pressed = ImGui::MenuItem(label, shortcut, selected, enabled);
		if (pressed)
			Audio::requestUISound(Audio::UISound::Select);
		return pressed;
	}

	bool UI::menuItem(const char* label, const char* shortcut, bool* p_selected, bool enabled)
	{
		const bool pressed = ImGui::MenuItem(label, shortcut, p_selected, enabled);
		if (pressed)
			Audio::requestUISound(Audio::UISound::Select);
		return pressed;
	}

	bool UI::selectable(const char* label, bool selected, ImGuiSelectableFlags flags, const ImVec2& size)
	{
		const bool pressed = ImGui::Selectable(label, selected, flags, size);
		if (pressed)
			Audio::requestUISound(Audio::UISound::Select);
		return pressed;
	}

	bool UI::selectable(const char* label, bool* p_selected, ImGuiSelectableFlags flags, const ImVec2& size)
	{
		const bool pressed = ImGui::Selectable(label, p_selected, flags, size);
		if (pressed)
			Audio::requestUISound(Audio::UISound::Select);
		return pressed;
	}

	bool UI::checkbox(const char* label, bool* v)
	{
		const bool pressed = ImGui::Checkbox(label, v);
		if (pressed)
			Audio::requestUISound(Audio::UISound::Select);
		return pressed;
	}

	bool UI::radioButton(const char* label, bool active)
	{
		const bool pressed = ImGui::RadioButton(label, active);
		if (pressed)
			Audio::requestUISound(Audio::UISound::Select);
		return pressed;
	}

	bool UI::collapsingHeader(const char* label, ImGuiTreeNodeFlags flags)
	{
		const bool open = ImGui::CollapsingHeader(label, flags);
		if (ImGui::IsItemToggledOpen())
			Audio::requestUISound(Audio::UISound::Select);
		return open;
	}

	bool UI::treeNodeEx(const char* label, ImGuiTreeNodeFlags flags)
	{
		const bool open = ImGui::TreeNodeEx(label, flags);
		if (ImGui::IsItemToggledOpen())
			Audio::requestUISound(Audio::UISound::Select);
		return open;
	}

	bool UI::beginMenu(const char* label, bool enabled)
	{
		const bool open = ImGui::BeginMenu(label, enabled);
		if (ImGui::IsItemClicked(0))
			Audio::requestUISound(Audio::UISound::Select);
		return open;
	}

	bool UI::beginTabItem(const char* label, bool* p_open, ImGuiTabItemFlags flags)
	{
		const bool open = ImGui::BeginTabItem(label, p_open, flags);
		if (ImGui::IsItemActivated())
			Audio::requestUISound(Audio::UISound::Select);
		return open;
	}

	bool UI::iconButton(const char* icon, ImVec2 size, bool repeat, bool enabled)
	{
		ImGui::BeginDisabled(!enabled);
		const ImU32 iconColor = ImGui::GetColorU32(ImGuiCol_Text);
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

		ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, repeat);
		const bool pressed = ImGui::ButtonEx(icon, size);
		const bool activated = ImGui::IsItemActivated();
		ImGui::PopItemFlag();

		ImGui::PopStyleColor(2);
		drawCenteredGlyph(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), icon, iconColor);
		ImGui::EndDisabled();

		// A held repeat button plays the sound once, on press.
		if (pressed && (!repeat || activated))
			Audio::requestUISound(Audio::UISound::Select);

		return pressed;
	}

	bool UI::transparentButton(const char* txt, ImVec2 size, bool repeat, bool enabled)
	{
		ImGui::BeginDisabled(!enabled);
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

		ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, repeat);
		bool pressed = ImGui::ButtonEx(txt, size);
		const bool activated = ImGui::IsItemActivated();
		ImGui::PopItemFlag();

		ImGui::PopStyleColor();
		ImGui::EndDisabled();

		if (pressed && (!repeat || activated))
			Audio::requestUISound(Audio::UISound::Select);

		return pressed;
	}

	bool UI::transparentButton2(const char* txt, ImVec2 pos, ImVec2 size)
	{
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.6f, 0.6f, 0.6f, 0.4f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.3f, 0.3f, 0.3f, 0.4f));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);

		ImGui::SetCursorScreenPos(pos);
		bool pressed = ImGui::Button(labelID(txt), size);
		if (pressed)
			Audio::requestUISound(Audio::UISound::Select);

		ImGui::PopStyleColor(3);
		ImGui::PopStyleVar();
		return pressed;
	}

	bool UI::coloredButton(const char* txt, ImVec2 pos, ImVec2 size, ImU32 col, bool enabled)
	{
		ImVec4 col4 = ImGui::ColorConvertU32ToFloat4(col);
		ImVec4 colh = generateHighlightColor(col4);
		ImGui::PushStyleColor(ImGuiCol_Button, col4);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colh);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, colh);
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.267f, 0.267f, 0.400f, 1.0));
		ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1.0f);
		ImGui::BeginDisabled(!enabled);

		ImGui::SetCursorScreenPos(pos);
		ImVec2 sz = size;
		if (sz.x <= 0)
			sz.x = std::max(ImGui::CalcTextSize(txt).x + 5.0f, 30.0f);

		if (sz.y <= 0)
			sz.y = ImGui::GetFrameHeightWithSpacing();

		sz += ImGui::GetStyle().FramePadding;

		bool pressed = ImGui::Button(txt, sz);
		if (pressed)
			Audio::requestUISound(Audio::UISound::Select);

		ImGui::EndDisabled();
		ImGui::PopStyleColor(4);
		ImGui::PopStyleVar();
		return pressed;
	}

	bool UI::isAnyPopupOpen()
	{
		return ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
	}

	void UI::beginPropertyColumns()
	{
		ImGui::Columns(2);
	}

	void UI::endPropertyColumns()
	{
		ImGui::Columns(1);
	}

	void UI::propertyLabel(const char* label)
	{
		ImGui::Text(label);
		ImGui::NextColumn();
		ImGui::SetNextItemWidth(-1);
	}

	void UI::addStringProperty(const char* label, std::string& val)
	{
		propertyLabel(label);

		ImGui::InputText(labelID(label), &val);
		ImGui::NextColumn();
	}

	void UI::addSelectStringProperty(const char* label, std::string& val, const char* const* items, int count)
	{
		propertyLabel(label);

		std::string id("##");
		id.append(label);

		const char* curr = val.empty() ? getString("none") : val.c_str();
		if (UI::beginCombo(id.c_str(), curr))
		{
			for (int i = 0; i < count; ++i)
			{
				const bool selected = val == items[i];
				if (UI::selectable(items[i], selected))
					val = items[i];

				if (selected)
					ImGui::SetItemDefaultFocus();
			}

			ImGui::EndCombo();
		}

		ImGui::NextColumn();
	}

	void UI::addIntProperty(const char* label, int& val, int lowerBound, int higherBound)
	{
		addIntProperty(label, val, "%d", lowerBound, higherBound);
	}

	namespace
	{
		constexpr float floatPropertyStep = 0.1f;
		constexpr float floatPropertyFastStep = 1.0f;
		constexpr int intPropertyFastStep = 10;

		float applyFloatStep(float value, float delta)
		{
			const double scaled = (static_cast<double>(value) + static_cast<double>(delta)) * 1000000.0;
			return static_cast<float>(std::round(scaled) / 1000000.0);
		}

		float getStepDelta(float step, float fastStep)
		{
			return ImGui::GetIO().KeyCtrl ? fastStep : step;
		}

		float getStepperButtonSize()
		{
			return ImGui::GetFrameHeight();
		}

		float getStepperInputWidth(float buttonSize)
		{
			const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
			return std::max(ImGui::CalcItemWidth() - ((buttonSize + spacing) * 2.0f), 1.0f);
		}

		bool stepperButton(const char* icon, float buttonSize)
		{
			const bool pressed = UI::iconButton(icon, ImVec2{ buttonSize, buttonSize }, true);
			if (pressed)
				ImGui::MarkItemEdited(ImGui::GetItemID());

			return pressed;
		}

		bool stepNumericString(std::string& val, float delta)
		{
			char* end = nullptr;
			const float value = std::strtof(val.c_str(), &end);
			if (end == val.c_str() || *end != '\0' || !std::isfinite(value))
				return false;

			val = IO::formatFixedFloatTrimmed(applyFloatStep(value, delta));
			return true;
		}

		bool floatPropertyStepper(const char* label, float& val, const char* format)
		{
			const float buttonSize = getStepperButtonSize();
			const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
			const float inputWidth = getStepperInputWidth(buttonSize);
			bool changed = false;

			ImGui::PushID(label);
			ImGui::BeginGroup();

			if (stepperButton(ICON_FA_MINUS, buttonSize))
			{
				val = applyFloatStep(val, -getStepDelta(floatPropertyStep, floatPropertyFastStep));
				changed = true;
			}

			ImGui::SameLine(0.0f, spacing);
			ImGui::SetNextItemWidth(inputWidth);
			changed |= ImGui::InputFloat("##value", &val, 0.0f, 0.0f, format);

			ImGui::SameLine(0.0f, spacing);
			if (stepperButton(ICON_FA_PLUS, buttonSize))
			{
				val = applyFloatStep(val, getStepDelta(floatPropertyStep, floatPropertyFastStep));
				changed = true;
			}

			ImGui::EndGroup();
			ImGui::PopID();

			return changed;
		}

		bool intPropertyStepper(const char* label, int& val, const char* format)
		{
			const float buttonSize = getStepperButtonSize();
			const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
			const float inputWidth = getStepperInputWidth(buttonSize);
			const int fastStep = ImGui::GetIO().KeyCtrl ? intPropertyFastStep : 1;
			bool changed = false;

			ImGui::PushID(label);
			ImGui::BeginGroup();

			if (stepperButton(ICON_FA_MINUS, buttonSize))
			{
				val -= fastStep;
				changed = true;
			}

			ImGui::SameLine(0.0f, spacing);
			ImGui::SetNextItemWidth(inputWidth);
			changed |= ImGui::InputScalar("##value", ImGuiDataType_S32, &val, NULL, NULL, format);

			ImGui::SameLine(0.0f, spacing);
			if (stepperButton(ICON_FA_PLUS, buttonSize))
			{
				val += fastStep;
				changed = true;
			}

			ImGui::EndGroup();
			ImGui::PopID();

			return changed;
		}

		bool intRangeStepper(const char* label, int& val, int min, int max, const char* format)
		{
			const float buttonSize = getStepperButtonSize();
			const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
			const float inputWidth = getStepperInputWidth(buttonSize);
			const int fastStep = ImGui::GetIO().KeyCtrl ? intPropertyFastStep : 1;
			bool changed = false;

			ImGui::PushID(label);
			ImGui::BeginGroup();

			if (stepperButton(ICON_FA_MINUS, buttonSize))
			{
				val = std::max(val - fastStep, min);
				changed = true;
			}

			ImGui::SameLine(0.0f, spacing);
			ImGui::SetNextItemWidth(inputWidth);
			changed |= ImGui::InputScalar("##value", ImGuiDataType_S32, &val, NULL, NULL, format);
			val = std::clamp(val, min, max);

			ImGui::SameLine(0.0f, spacing);
			if (stepperButton(ICON_FA_PLUS, buttonSize))
			{
				val = std::min(val + fastStep, max);
				changed = true;
			}

			ImGui::EndGroup();
			ImGui::PopID();

			return changed;
		}

		bool floatRangeStepper(const char* label, float& val, float min, float max, float step, float fastStep, const char* format)
		{
			const float buttonSize = getStepperButtonSize();
			const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
			const float inputWidth = getStepperInputWidth(buttonSize);
			bool changed = false;

			ImGui::PushID(label);
			ImGui::BeginGroup();

			if (stepperButton(ICON_FA_MINUS, buttonSize))
			{
				val = std::clamp(applyFloatStep(val, -getStepDelta(step, fastStep)), min, max);
				changed = true;
			}

			ImGui::SameLine(0.0f, spacing);
			ImGui::SetNextItemWidth(inputWidth);
			changed |= ImGui::InputFloat("##value", &val, 0.0f, 0.0f, format);
			val = std::clamp(val, min, max);

			ImGui::SameLine(0.0f, spacing);
			if (stepperButton(ICON_FA_PLUS, buttonSize))
			{
				val = std::clamp(applyFloatStep(val, getStepDelta(step, fastStep)), min, max);
				changed = true;
			}

			ImGui::EndGroup();
			ImGui::PopID();

			return changed;
		}

		bool numericStringPropertyStepper(const char* label, std::string& val)
		{
			const float buttonSize = getStepperButtonSize();
			const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
			const float inputWidth = getStepperInputWidth(buttonSize);
			const float delta = getStepDelta(floatPropertyStep, floatPropertyFastStep);
			bool changed = false;

			ImGui::PushID(label);
			ImGui::BeginGroup();

			if (stepperButton(ICON_FA_MINUS, buttonSize))
				changed |= stepNumericString(val, -delta);

			ImGui::SameLine(0.0f, spacing);
			ImGui::SetNextItemWidth(inputWidth);
			changed |= ImGui::InputText("##value", &val, ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_CharsScientific | ImGuiInputTextFlags_CharsNoBlank);

			ImGui::SameLine(0.0f, spacing);
			if (stepperButton(ICON_FA_PLUS, buttonSize))
				changed |= stepNumericString(val, delta);

			ImGui::EndGroup();
			ImGui::PopID();

			return changed;
		}
	}

	void UI::addIntProperty(const char* label, int& val, const char* format, int lowerBound, int higherBound)
	{
		propertyLabel(label);

		intPropertyStepper(label, val, format);
		if (lowerBound != higherBound)
			val = std::clamp(val, lowerBound, higherBound);
		ImGui::NextColumn();
	}

	void UI::addFloatProperty(const char* label, float& val, const char* format)
	{
		propertyLabel(label);

		floatPropertyStepper(label, val, format);
		ImGui::NextColumn();
	}

	void UI::addNumericStringProperty(const char* label, std::string& val, bool button)
	{
		propertyLabel(label);

		numericStringPropertyStepper(label, val);
		ImGui::NextColumn();
	}

	void UI::addDragFloatProperty(const char* label, float& val, const char* format)
	{
		propertyLabel(label);

		floatPropertyStepper(label, val, format);
		ImGui::NextColumn();
	}

	void UI::addSliderProperty(const char* label, int& val, int min, int max, const char* format)
	{
		propertyLabel(label);

		intRangeStepper(label, val, min, max, format);
		ImGui::NextColumn();
	}

	void UI::addSliderProperty(const char* label, float& val, float min, float max, const char* format, float step, float fastStep)
	{
		propertyLabel(label);

		floatRangeStepper(label, val, min, max, step, fastStep, format);
		ImGui::NextColumn();
	}

	void UI::addPercentSliderProperty(const char* label, float& val)
	{
		propertyLabel(label);

		float scaled = val * 100.0f;
		floatRangeStepper(label, scaled, 0.0f, 100.0f, 1.0f, 10.0f, "%g%%");
		ImGui::NextColumn();

		val = scaled / 100.0f;
	}

	int UI::addFileProperty(const char* label, std::string& val)
	{
		propertyLabel(label);

		int result = 0;

		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - UI::btnSmall.x - ImGui::GetStyle().ItemSpacing.x);
		if (ImGui::InputTextWithHint(labelID(label), "n/a", &val, ImGuiInputTextFlags_EnterReturnsTrue))
			result = 1;
		ImGui::SameLine();

		ImGui::PushID(label);
		if (UI::button("...", UI::btnSmall))
			result = 2;

		ImGui::PopID();
		ImGui::NextColumn();

		return result;
	}

	bool UI::addFractionProperty(const char* label, int& numerator, int& denominator)
	{
		propertyLabel(label);

		const char* id = labelID(label);
		std::string idNumerator{ id };
		std::string idDenominator{ id };
		idNumerator.append("_numerator");
		idDenominator.append("_denominator");

		float controlWidth = (ImGui::GetContentRegionAvail().x / 2.0f) - (ImGui::CalcTextSize("/").x);
		bool edit = false;

		ImGui::SetNextItemWidth(controlWidth);
		ImGui::InputInt(idNumerator.c_str(), &numerator, 0, 0);

		edit |= ImGui::IsItemDeactivatedAfterEdit();

		ImGui::SameLine();
		ImGui::Text("/");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(controlWidth);
		ImGui::InputInt(idDenominator.c_str(), &denominator, 0, 0);

		edit |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::NextColumn();

		return edit;
	}

	void UI::addCheckboxProperty(const char* label, bool& val)
	{
		propertyLabel(label);

		UI::checkbox(labelID(label), &val);
		ImGui::NextColumn();
	}

	void UI::addMultilineString(const char* label, std::string& val)
	{
		propertyLabel(label);

		ImGui::InputTextMultiline(labelID(label), &val, ImVec2(-1, 50));
		ImGui::NextColumn();
	}

	void UI::tooltip(const char* label)
	{
		if (ImGui::IsItemHovered() && GImGui->HoveredIdTimer > 0.5f)
		{
			float txtWidth = ImGui::CalcTextSize(label).x + (ImGui::GetStyle().WindowPadding.x * 2);
			ImGui::SetNextWindowSize(ImVec2(std::min(txtWidth, 250.0f), -1));
			ImGui::BeginTooltipEx(ImGuiTooltipFlags_OverridePrevious, ImGuiWindowFlags_NoResize);
			ImGui::TextWrapped(label);
			ImGui::EndTooltip();
		}
	}

	bool UI::divisionSelect(const char* label, int& value, const int* items, size_t count)
	{
		const char* id = labelID(label);
		ImGui::PushID(id);

		bool act = false;
		ImGui::SetNextItemWidth(100);
		if (ImGui::InputScalar("##custom_input", ImGuiDataType_S32, (void*)(&value),
			0, 0, IO::concat("%d", getString("division_suffix")).c_str()))
		{
			value = std::clamp(value, 4, 1920);
			act = true;
		}

		// enable right-click
		const bool popupWasOpen = ImGui::IsPopupOpen("combobox");
		ImGui::OpenPopupOnItemClick("combobox");
		if (!popupWasOpen && ImGui::IsPopupOpen("combobox"))
			Audio::requestUISound(Audio::UISound::Select);
		ImVec2 pos = ImGui::GetItemRectMin();
		ImVec2 size = ImGui::GetItemRectSize();

		ImGui::SameLine(0, 0);
		if (ImGui::ArrowButton("##open_combo", ImGuiDir_Down))
		{
			ImGui::OpenPopup("combobox");
			Audio::requestUISound(Audio::UISound::Select);
		}

		// enable right-click
		const bool popupWasOpenAfterArrow = ImGui::IsPopupOpen("combobox");
		ImGui::OpenPopupOnItemClick("combobox");
		if (!popupWasOpenAfterArrow && ImGui::IsPopupOpen("combobox"))
			Audio::requestUISound(Audio::UISound::Select);

		size.x += ImGui::GetItemRectSize().x;
		size.y += size.y * 6;
		pos.y -= size.y;
		ImGui::SetNextWindowPos(pos);
		ImGui::SetNextWindowSize(size);
		if (ImGui::BeginPopup("combobox", ImGuiWindowFlags_NoMove))
		{
			for (int i = 0; i < count; ++i)
			{
				if (UI::selectable(Utilities::getDivisionString(items[i]).c_str(), value == items[i]))
				{
					value = items[i];
					act = true;
				}
			}

			ImGui::EndPopup();
		}

		ImGui::PopID();
		return act;
	}

	bool UI::zoomControl(const char* label, float& value, float min, float max, float width)
	{
		ImGui::PushButtonRepeat(true);

		bool act = false;
		if (UI::iconButton(ICON_FA_SEARCH_MINUS, UI::btnSmall, true, value > min))
		{
			value -= 0.25f;
			act = true;
		}

		ImGui::SameLine();
		ImGui::SetNextItemWidth(width);

		if (ImGui::SliderFloat(labelID(label), &value, min, max, "%.2fx"))
		{
			Audio::requestUISound(Audio::UISound::Slide);
			act = true;
		}
		ImGui::SameLine();

		if (UI::iconButton(ICON_FA_SEARCH_PLUS, UI::btnSmall, true, value < max))
		{
			value += 0.25f;
			act = true;
		}
		ImGui::PopButtonRepeat();

		return act;
	}

	bool UI::timeSignatureSelect(int& numerator, int& denominator)
	{
		propertyLabel(getString("time_signature"));

		float controlWidth = (ImGui::GetContentRegionAvail().x / 2.0f) - (ImGui::CalcTextSize("/").x);
		bool edit = false;

		ImGui::SetNextItemWidth(controlWidth);
		if (UI::beginCombo("##ts_num", std::to_string(numerator).c_str()))
		{
			for (int i = 1; i <= 32; ++i)
			{
				if (UI::selectable(std::to_string(i).c_str()))
				{
					edit = numerator != i;
					numerator = i;
				}
			}

			ImGui::EndCombo();
		}

		ImGui::SameLine(0, 0);
		ImGui::Text("/");
		ImGui::SameLine(0, 0);
		ImGui::SetNextItemWidth(controlWidth);

		if (UI::beginCombo("##ts_denom", std::to_string(denominator).c_str()))
		{
			for (int i = 0; i < sizeof(timeSignatureDenominators) / sizeof(int); ++i)
			{
				if (UI::selectable(std::to_string(timeSignatureDenominators[i]).c_str()))
				{
					edit = denominator != timeSignatureDenominators[i];
					denominator = timeSignatureDenominators[i];
				}
			}

			ImGui::EndCombo();
		}

		ImGui::NextColumn();
		return edit;
	}

	void UI::setWindowTitle(std::string title)
	{
		GLFWwindow* window = glfwGetCurrentContext();
		if (!window)
			return;

		glfwSetWindowTitle(window, IO::formatString("%s - %s", APP_NAME, title.c_str()).c_str());
	}

	bool UI::isSystemDarkMode()
	{
#ifdef _WIN32
		char buffer[4];
		DWORD size = static_cast<DWORD>(sizeof(char) * 4);

		auto result = RegGetValueW(
			HKEY_CURRENT_USER,
			L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
			L"AppsUseLightTheme",
			RRF_RT_REG_DWORD,
			nullptr,
			buffer,
			&size
		);

		if (result != ERROR_SUCCESS)
			return false; // Default to light mode

		int i = int(buffer[3] << 24 | buffer[2] << 16 | buffer[1] << 8 | buffer[0]);
		return i == 0;
#else
		return false;
#endif
	}

	void UI::setDarkMode(bool enabled)
	{
#ifdef _WIN32
		GLFWwindow* window = glfwGetCurrentContext();
		if (!window)
			return;

		HWND hwnd = glfwGetWin32Window(window);
		BOOL isDarkMode = enabled;
		::DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &isDarkMode, sizeof(isDarkMode));
#endif
	}

	void UI::updateBtnSizesDpiScaling(float scale)
	{
		btnNormal = _btnNormal * scale;
		btnSmall = _btnSmall * scale;
		toolbarBtnSize = _toolbarBtnSize * scale;
		toolbarBtnImgSize = _toolbarBtnImgSize * scale;
	}

	bool UI::toolbarButton(const char* icon, const char* label, const char* shortcut, bool enabled, bool selected)
	{
		ImGui::BeginDisabled(!enabled);
		if (selected)
		{
			// Selected tools use the mint accent button, with text that reads on it.
			const ImVec4 accent = ImGui::GetStyle().Colors[ImGuiCol_CheckMark];
			const float lum = 0.2126f * accent.x + 0.7152f * accent.y + 0.0722f * accent.z;
			const ImVec4 text = lum > 0.55f ? ImVec4(0.267f, 0.267f, 0.400f, 1.0f) : ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
			ImGui::PushStyleColor(ImGuiCol_Button, accent);
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accent);
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, accent);
			ImGui::PushStyleColor(ImGuiCol_Text, text);
		}

		const ImU32 iconColor = ImGui::GetColorU32(ImGuiCol_Text);
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
		bool activated = ImGui::Button(icon, UI::toolbarBtnSize);
		ImGui::PopStyleColor();
		if (activated)
			Audio::requestUISound(Audio::UISound::Select);
		drawCenteredGlyph(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), icon, iconColor);

		std::string tooltipLabel = label;
		if (shortcut && strlen(shortcut))
			tooltipLabel.append(" (").append(shortcut).append(")");

		if (tooltipLabel.size())
			tooltip(tooltipLabel.c_str());

		if (selected)
			ImGui::PopStyleColor(4);

		ImGui::EndDisabled();
		ImGui::SameLine();

		return activated;
	}

	bool UI::toolbarImageButton(const char* img, int sprIndex, const char* label, const char* shortcut, bool enabled, bool selected)
	{
		std::string lblId{};
		lblId.append("##").append(img).append(label);

		int texIndex = ResourceManager::getTexture(img);
		if (texIndex == -1)
		{
			// fallback to regular toolbar button
			return toolbarButton(img, label, shortcut, enabled, selected);
		}

		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{ 2, 2 });
		ImGui::BeginDisabled(!enabled);

		if (selected)
		{
			const ImVec4 accent = ImGui::GetStyle().Colors[ImGuiCol_CheckMark];
			ImGui::PushStyleColor(ImGuiCol_Button, accent);
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accent);
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, accent);
		}

		const Texture& tex = ResourceManager::textures[texIndex];
		const Sprite& spr = tex.sprites[sprIndex];
		const ImVec2 uv0{ spr.getX1() / tex.getWidth(), spr.getY1() / tex.getHeight() };
		const ImVec2 uv1{ spr.getX2() / tex.getWidth(), spr.getY2() / tex.getHeight() };

		bool activated = ImGui::ImageButton(lblId.c_str(), (ImTextureID)(size_t)tex.getID(), UI::toolbarBtnImgSize, uv0, uv1);
		if (activated)
			Audio::requestUISound(Audio::UISound::Select);

		std::string tooltipLabel = label;
		if (shortcut && strlen(shortcut))
			tooltipLabel.append(" (").append(shortcut).append(")");

		if (tooltipLabel.size())
			tooltip(tooltipLabel.c_str());

		if (selected)
			ImGui::PopStyleColor(3);

		ImGui::EndDisabled();
		ImGui::PopStyleVar();
		ImGui::SameLine();

		return activated;
	}

	bool UI::toolbarImageButton(const char* img, const char* label, const char* shortcut, bool enabled, bool selected)
	{
		return toolbarImageButton(img, 0, label, shortcut, enabled, selected);
	}

	void UI::toolbarSeparator()
	{
		ImGui::SameLine();
		ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
		ImGui::SameLine();
	}
}
