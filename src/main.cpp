#include "raylib.h"
#include "gg.hpp"
#include "mob.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <string>
#include <thread>
#include <vector>

enum class GameState {
	MENU,
	CHARACTER_SELECT,
	GAME,
	CREDITS,
	SHOP,
	EXTRA
};

enum class GameAction {
	MOVE_UP,
	MOVE_DOWN,
	MOVE_LEFT,
	MOVE_RIGHT,
	INTERACT,
	DASH
};

struct KeyBindings {
	int moveUp = KEY_W;
	int moveDown = KEY_S;
	int moveLeft = KEY_A;
	int moveRight = KEY_D;
	int interact = KEY_E;
	int dash = KEY_SPACE;
	std::array<int, 10> activeSlots = {
		KEY_ONE,
		KEY_TWO,
		KEY_THREE,
		KEY_FOUR,
		KEY_FIVE,
		KEY_SIX,
		KEY_SEVEN,
		KEY_EIGHT,
		KEY_NINE,
		KEY_ZERO
	};
};

int GetBoundKey(const KeyBindings& bindings, GameAction action) {
	switch (action) {
		case GameAction::MOVE_UP:    return bindings.moveUp;
		case GameAction::MOVE_DOWN:  return bindings.moveDown;
		case GameAction::MOVE_LEFT:  return bindings.moveLeft;
		case GameAction::MOVE_RIGHT: return bindings.moveRight;
		case GameAction::INTERACT:   return bindings.interact;
		case GameAction::DASH:       return bindings.dash;
	}
	return KEY_NULL;
}

bool IsActionDown(const KeyBindings& bindings, GameAction action) {
	int key = GetBoundKey(bindings, action);
	return (key != KEY_NULL) && IsKeyDown(key);
}

bool IsActionPressed(const KeyBindings& bindings, GameAction action) {
	int key = GetBoundKey(bindings, action);
	return (key != KEY_NULL) && IsKeyPressed(key);
}

struct MenuResources {
	Texture2D bgTexture{};
	bool hasBg = false;
	Sound clickSound{};
	bool hasClickSound = false;
	Texture2D cursorTexture{};
	bool hasCursorTexture = false;
};

struct UIButton {
	std::string label;
	std::string texturePath;
	Texture2D texture{};
	bool hasTexture = false;
	float scale = 1.0f;
	float velocity = 0.0f;
	bool isHovered = false;
};

void ToggleWindowModeF11(bool& isFullscreenMode, Rectangle& windowedBounds) {
	if (!isFullscreenMode) {
		windowedBounds = {
			static_cast<float>(GetWindowPosition().x),
			static_cast<float>(GetWindowPosition().y),
			static_cast<float>(GetScreenWidth()),
			static_cast<float>(GetScreenHeight())
		};
		int monitor = GetCurrentMonitor();
		int monitorWidth = GetMonitorWidth(monitor);
		int monitorHeight = GetMonitorHeight(monitor);
		SetWindowState(FLAG_WINDOW_UNDECORATED);
		SetWindowPosition(0, 0);
		SetWindowSize(monitorWidth, monitorHeight);
		isFullscreenMode = true;
	} else {
		ClearWindowState(FLAG_WINDOW_UNDECORATED);
		SetWindowSize(static_cast<int>(windowedBounds.width), static_cast<int>(windowedBounds.height));
		SetWindowPosition(static_cast<int>(windowedBounds.x), static_cast<int>(windowedBounds.y));
		isFullscreenMode = false;
	}
}

void HandleGlobalWindowInput(bool& isFullscreenMode, Rectangle& windowedBounds) {
	if (IsKeyPressed(KEY_F11)) {
		ToggleWindowModeF11(isFullscreenMode, windowedBounds);
	}
}

UIButton CreateUIButton(const std::string& label, const std::string& texturePath) {
	UIButton btn;
	btn.label = label;
	btn.texturePath = texturePath;
	if (!texturePath.empty() && FileExists(texturePath.c_str())) {
		btn.texture = LoadTexture(texturePath.c_str());
		btn.hasTexture = (btn.texture.id > 0);
	}
	return btn;
}

void UnloadUIButton(UIButton& btn) {
	if (btn.hasTexture) {
		UnloadTexture(btn.texture);
		btn.hasTexture = false;
	}
}

bool UpdateAndDrawButton(UIButton& btn, Rectangle baseRect, float dt, const MenuResources& res, Vector2 cursorPos, bool isExitIcon = false, bool interactable = true) {
	btn.isHovered = interactable && CheckCollisionPointRec(cursorPos, baseRect);
	bool clicked = false;

	if (btn.isHovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
		clicked = true;
		btn.scale = 0.84f;
		btn.velocity = -2.5f;
		if (res.hasClickSound) {
			PlaySound(res.clickSound);
		}
	}

	// Затухающая пружина (желейный эффект возврата масштаба к 1.0f)
	const float stiffness = 260.0f;
	const float damping = 12.0f;
	float force = (1.0f - btn.scale) * stiffness;
	btn.velocity = (btn.velocity + force * dt) * std::exp(-damping * dt);
	btn.scale += btn.velocity * dt;

	if (std::abs(1.0f - btn.scale) < 0.001f && std::abs(btn.velocity) < 0.001f) {
		btn.scale = 1.0f;
		btn.velocity = 0.0f;
	}

	float scaledW = baseRect.width * btn.scale;
	float scaledH = baseRect.height * btn.scale;
	Rectangle drawRect = {
		baseRect.x + (baseRect.width - scaledW) * 0.5f,
		baseRect.y + (baseRect.height - scaledH) * 0.5f,
		scaledW,
		scaledH
	};

	Color tint = btn.isHovered ? Color{ 195, 195, 205, 255 } : WHITE;

	if (btn.hasTexture) {
		Rectangle src = { 0.0f, 0.0f, static_cast<float>(btn.texture.width), static_cast<float>(btn.texture.height) };
		DrawTexturePro(btn.texture, src, drawRect, { 0.0f, 0.0f }, 0.0f, tint);
	} else {
		Color fillCol = isExitIcon
			? (btn.isHovered ? Color{ 150, 45, 50, 240 } : Color{ 195, 60, 65, 240 })
			: (btn.isHovered ? Color{ 42, 48, 62, 235 } : Color{ 62, 70, 90, 235 });
		Color borderCol = btn.isHovered ? Color{ 140, 175, 230, 255 } : Color{ 105, 120, 150, 255 };

		DrawRectangleRounded(drawRect, 0.22f, 8, fillCol);
		DrawRectangleRoundedLinesEx(drawRect, 0.22f, 8, 2.0f, borderCol);

		if (isExitIcon) {
			float pad = drawRect.width * 0.28f;
			Vector2 p1 = { drawRect.x + pad, drawRect.y + pad };
			Vector2 p2 = { drawRect.x + drawRect.width - pad, drawRect.y + drawRect.height - pad };
			Vector2 p3 = { drawRect.x + drawRect.width - pad, drawRect.y + pad };
			Vector2 p4 = { drawRect.x + pad, drawRect.y + drawRect.height - pad };
			DrawLineEx(p1, p2, 3.5f * btn.scale, RAYWHITE);
			DrawLineEx(p3, p4, 3.5f * btn.scale, RAYWHITE);
		} else if (!btn.label.empty()) {
			int fontSize = static_cast<int>(drawRect.height * 0.36f);
			if (fontSize < 12) {
				fontSize = 12;
			}
			int textW = MeasureText(btn.label.c_str(), fontSize);
			while (textW > static_cast<int>(drawRect.width * 0.86f) && fontSize > 10) {
				fontSize--;
				textW = MeasureText(btn.label.c_str(), fontSize);
			}
			int textX = static_cast<int>(drawRect.x + (drawRect.width - textW) * 0.5f);
			int textY = static_cast<int>(drawRect.y + (drawRect.height - fontSize) * 0.5f);
			DrawText(btn.label.c_str(), textX, textY, fontSize, RAYWHITE);
		}
	}

	return clicked;
}

void DrawMenuBackground(const MenuResources& res, int screenW, int screenH) {
	if (res.hasBg) {
		Rectangle src = { 0.0f, 0.0f, static_cast<float>(res.bgTexture.width), static_cast<float>(res.bgTexture.height) };
		Rectangle dst = { 0.0f, 0.0f, static_cast<float>(screenW), static_cast<float>(screenH) };
		DrawTexturePro(res.bgTexture, src, dst, { 0.0f, 0.0f }, 0.0f, WHITE);
	} else {
		DrawRectangleGradientV(0, 0, screenW, screenH, Color{ 18, 22, 33, 255 }, Color{ 32, 40, 58, 255 });
		int step = (screenW > 0) ? (screenW / 24) : 50;
		if (step < 24) {
			step = 24;
		}
		Color gridCol = { 255, 255, 255, 14 };
		for (int x = 0; x < screenW; x += step) {
			DrawLine(x, 0, x, screenH, gridCol);
		}
		for (int y = 0; y < screenH; y += step) {
			DrawLine(0, y, screenW, y, gridCol);
		}
	}
}
struct DeadzoneCamera {
	Camera2D camera{};
	float deadzoneRatioX = 0.25f;
	float deadzoneRatioY = 0.25f;
};

void InitDeadzoneCamera(DeadzoneCamera& dzCam, Vector2 initialTarget, int screenW, int screenH) {
	dzCam.camera.target = initialTarget;
	dzCam.camera.offset = { (float)screenW * 0.5f, (float)screenH * 0.5f };
	dzCam.camera.rotation = 0.0f;
	dzCam.camera.zoom = 1.0f;
}

void UpdateDeadzoneCamera(DeadzoneCamera& dzCam, Vector2 playerPos, int screenW, int screenH) {
	dzCam.camera.offset = { (float)screenW * 0.5f, (float)screenH * 0.5f };

	float halfDeadW = ((float)screenW * dzCam.deadzoneRatioX * 0.5f) / dzCam.camera.zoom;
	float halfDeadH = ((float)screenH * dzCam.deadzoneRatioY * 0.5f) / dzCam.camera.zoom;

	float dx = playerPos.x - dzCam.camera.target.x;
	float dy = playerPos.y - dzCam.camera.target.y;

	if (dx > halfDeadW) {
		dzCam.camera.target.x += (dx - halfDeadW);
	} else if (dx < -halfDeadW) {
		dzCam.camera.target.x += (dx + halfDeadW);
	}

	if (dy > halfDeadH) {
		dzCam.camera.target.y += (dy - halfDeadH);
	} else if (dy < -halfDeadH) {
		dzCam.camera.target.y += (dy + halfDeadH);
	}
}

void OpenTelegramChannel(const char* domain, const char* webFallback) {
	std::string tgUri = std::string("tg://resolve?domain=") + domain;
	OpenURL(tgUri.c_str());
	if (webFallback != nullptr && webFallback[0] != '\0') {
		OpenURL(webFallback);
	}
}

void UpdateVirtualCursor(Vector2& virtualMouse, int screenW, int screenH) {
	if (!IsCursorHidden()) {
		HideCursor();
	}
	Vector2 delta = GetMouseDelta();
	virtualMouse.x = std::clamp(virtualMouse.x + delta.x, 0.0f, static_cast<float>(screenW));
	virtualMouse.y = std::clamp(virtualMouse.y + delta.y, 0.0f, static_cast<float>(screenH));

	if (IsWindowFocused()) {
		SetMousePosition(screenW / 2, screenH / 2);
	}
}

void DrawCustomCursor(Vector2 pos, const MenuResources& res) {
	if (res.hasCursorTexture) {
		float w = static_cast<float>(res.cursorTexture.width);
		float h = static_cast<float>(res.cursorTexture.height);
		Rectangle src = { 0.0f, 0.0f, w, h };
		Rectangle dst = { pos.x - w * 0.5f, pos.y - h * 0.5f, w, h };
		DrawTexturePro(res.cursorTexture, src, dst, { 0.0f, 0.0f }, 0.0f, WHITE);
	} else {
		const float outerRadius = 11.0f;
		const float armOffset = 5.0f;
		const float armLen = 15.0f;

		DrawRing(pos, outerRadius - 2.0f, outerRadius, 0.0f, 360.0f, 24, Color{ 120, 210, 255, 230 });
		DrawLineEx({ pos.x - armLen, pos.y }, { pos.x - armOffset, pos.y }, 2.0f, RAYWHITE);
		DrawLineEx({ pos.x + armOffset, pos.y }, { pos.x + armLen, pos.y }, 2.0f, RAYWHITE);
		DrawLineEx({ pos.x, pos.y - armLen }, { pos.x, pos.y - armOffset }, 2.0f, RAYWHITE);
		DrawLineEx({ pos.x, pos.y + armOffset }, { pos.x, pos.y + armLen }, 2.0f, RAYWHITE);
		DrawCircleV(pos, 2.5f, Color{ 255, 95, 110, 255 });
	}
}

struct SettingsOverlayState {
	int activeTab = 0;               // 0 = Controls, 1 = Audio, 2 = Graphics
	int rebindingActionIndex = -1;   // -1 = нет захвата, 0..15 = индекс бинда
	float controlsScrollY = 0.0f;
};

const char* GetKeyDisplayName(int keyCode) {
	switch (keyCode) {
		case KEY_NULL:          return "NONE";
		case KEY_SPACE:         return "SPACE";
		case KEY_ESCAPE:        return "ESC";
		case KEY_ENTER:         return "ENTER";
		case KEY_TAB:           return "TAB";
		case KEY_BACKSPACE:     return "BACKSPACE";
		case KEY_INSERT:        return "INS";
		case KEY_DELETE:        return "DEL";
		case KEY_RIGHT:         return "RIGHT";
		case KEY_LEFT:          return "LEFT";
		case KEY_DOWN:          return "DOWN";
		case KEY_UP:            return "UP";
		case KEY_LEFT_SHIFT:    return "LSHIFT";
		case KEY_RIGHT_SHIFT:   return "RSHIFT";
		case KEY_LEFT_CONTROL:  return "LCTRL";
		case KEY_RIGHT_CONTROL: return "RCTRL";
		case KEY_LEFT_ALT:      return "LALT";
		case KEY_RIGHT_ALT:     return "RALT";
		case KEY_F1:            return "F1";
		case KEY_F2:            return "F2";
		case KEY_F3:            return "F3";
		case KEY_F4:            return "F4";
		case KEY_F5:            return "F5";
		case KEY_F6:            return "F6";
		case KEY_F7:            return "F7";
		case KEY_F8:            return "F8";
		case KEY_F9:            return "F9";
		case KEY_F10:           return "F10";
		case KEY_F11:           return "F11";
		case KEY_F12:           return "F12";
		default:
			break;
	}
	if (keyCode >= KEY_ZERO && keyCode <= KEY_NINE) {
		return TextFormat("%d", keyCode - KEY_ZERO);
	}
	if (keyCode >= KEY_A && keyCode <= KEY_Z) {
		return TextFormat("%c", 'A' + (keyCode - KEY_A));
	}
	return TextFormat("KEY %d", keyCode);
}

int* GetKeyBindingPtrByIndex(KeyBindings& bindings, int index) {
	switch (index) {
		case 0: return &bindings.moveUp;
		case 1: return &bindings.moveDown;
		case 2: return &bindings.moveLeft;
		case 3: return &bindings.moveRight;
		case 4: return &bindings.interact;
		case 5: return &bindings.dash;
		default:
			if (index >= 6 && index < 16) {
				return &bindings.activeSlots[index - 6];
			}
			break;
	}
	return nullptr;
}

const char* GetKeyBindingLabelByIndex(int index) {
	switch (index) {
		case 0:  return "Move Up";
		case 1:  return "Move Down";
		case 2:  return "Move Left";
		case 3:  return "Move Right";
		case 4:  return "Interact";
		case 5:  return "Dash";
		case 6:  return "Active 1";
		case 7:  return "Active 2";
		case 8:  return "Active 3";
		case 9:  return "Active 4";
		case 10: return "Active 5";
		case 11: return "Active 6";
		case 12: return "Active 7";
		case 13: return "Active 8";
		case 14: return "Active 9";
		case 15: return "Active 10";
		default: return "Unknown";
	}
}

void DrawSettingsOverlay(
	bool& isSettingsOpen,
	SettingsOverlayState& settingsState,
	KeyBindings& keyBindings,
	std::vector<UIButton>& settingsTabButtons,
	UIButton& closeSettingsButton,
	float dt,
	const MenuResources& res,
	Vector2 virtualMouse,
	int screenW,
	int screenH,
	bool handleEscape = true
)
{
	// Обработка захвата клавиши при активном переназначении
	if (settingsState.rebindingActionIndex >= 0)
	{
		if (IsKeyPressed(KEY_ESCAPE))
		{
			settingsState.rebindingActionIndex = -1;
			return;
		}
		int pressedKey = GetKeyPressed();
		if (pressedKey != KEY_NULL && pressedKey != KEY_ESCAPE)
		{
			int* targetKeyPtr = GetKeyBindingPtrByIndex(keyBindings, settingsState.rebindingActionIndex);
			if (targetKeyPtr != nullptr)
			{
				*targetKeyPtr = pressedKey;
			}
			settingsState.rebindingActionIndex = -1;
		}
	}
	else if (handleEscape && IsKeyPressed(KEY_ESCAPE))
	{
		isSettingsOpen = false;
		return;
	}

	// Затемнение всего фона под оверлеем
	DrawRectangle(0, 0, screenW, screenH, Color{ 8, 10, 16, 175 });

	float panelW = screenW * 0.78f;
	float panelH = screenH * 0.78f;
	Rectangle panelRect = {
		(screenW - panelW) * 0.5f,
		(screenH - panelH) * 0.5f,
		panelW,
		panelH
	};

	DrawRectangleRounded(panelRect, 0.04f, 12, Color{ 24, 29, 42, 242 });
	DrawRectangleRoundedLinesEx(panelRect, 0.04f, 12, 2.5f, Color{ 110, 135, 180, 255 });

	int titleSize = (int)(panelH * 0.065f);
	if (titleSize < 18)
	{
		titleSize = 18;
	}
	const char* headerText = "Settings";
	int headerW = MeasureText(headerText, titleSize);
	DrawText(
		headerText,
		(int)(panelRect.x + (panelRect.width - headerW) * 0.5f),
		(int)(panelRect.y + panelH * 0.045f),
		titleSize,
		RAYWHITE
	);

	// Кнопка закрытия (крестик) в правом верхнем углу панели настроек
	float closeSize = panelH * 0.075f;
	if (closeSize < 34.0f)
	{
		closeSize = 34.0f;
	}
	float panelPad = panelW * 0.03f;
	Rectangle closeRect = {
		panelRect.x + panelRect.width - panelPad - closeSize,
		panelRect.y + panelPad,
		closeSize,
		closeSize
	};
	bool uiInteractable = (settingsState.rebindingActionIndex < 0);
	if (UpdateAndDrawButton(closeSettingsButton, closeRect, dt, res, virtualMouse, true, uiInteractable))
	{
		settingsState.rebindingActionIndex = -1;
		isSettingsOpen = false;
	}

	// 3 вкладки: Controls, Audio, Graphics
	float tabW = panelW * 0.26f;
	float tabH = panelH * 0.085f;
	float tabSpacing = panelW * 0.035f;
	float totalTabsW = settingsTabButtons.size() * tabW + (settingsTabButtons.size() - 1) * tabSpacing;
	float tabsStartX = panelRect.x + (panelRect.width - totalTabsW) * 0.5f;
	float tabsStartY = panelRect.y + panelH * 0.16f;

	for (size_t i = 0; i < settingsTabButtons.size(); ++i)
	{
		Rectangle tabRect = {
			tabsStartX + i * (tabW + tabSpacing),
			tabsStartY,
			tabW,
			tabH
		};
		if (UpdateAndDrawButton(settingsTabButtons[i], tabRect, dt, res, virtualMouse, false, uiInteractable))
		{
			settingsState.activeTab = (int)i;
			settingsState.rebindingActionIndex = -1;
		}
		if (settingsState.activeTab == (int)i)
		{
			DrawRectangleRoundedLinesEx(tabRect, 0.22f, 8, 2.5f, GOLD);
		}
	}

	Rectangle contentRect = {
		panelRect.x + panelPad,
		tabsStartY + tabH + panelH * 0.035f,
		panelRect.width - panelPad * 2.0f,
		panelRect.y + panelRect.height - panelPad - (tabsStartY + tabH + panelH * 0.035f)
	};
	DrawRectangleRounded(contentRect, 0.03f, 8, Color{ 17, 21, 31, 210 });
	DrawRectangleRoundedLinesEx(contentRect, 0.03f, 8, 1.5f, Color{ 70, 85, 115, 220 });

	if (settingsState.activeTab == 0)
	{
		constexpr int TOTAL_BINDS = 16;
		float rowH = contentRect.height * 0.115f;
		if (rowH < 34.0f)
		{
			rowH = 34.0f;
		}
		float rowGap = 6.0f;
		float listPad = 14.0f;
		float totalContentH = TOTAL_BINDS * (rowH + rowGap) - rowGap + listPad * 2.0f;
		float maxScroll = std::max(0.0f, totalContentH - contentRect.height);

		if (CheckCollisionPointRec(virtualMouse, contentRect) && uiInteractable)
		{
			float wheel = GetMouseWheelMove();
			if (wheel != 0.0f)
			{
				settingsState.controlsScrollY = std::clamp(settingsState.controlsScrollY - wheel * 36.0f, 0.0f, maxScroll);
			}
		}

		BeginScissorMode(
			(int)contentRect.x,
			(int)contentRect.y,
			(int)contentRect.width,
			(int)contentRect.height
		);

		int labelFontSize = (int)(rowH * 0.48f);
		if (labelFontSize < 14)
		{
			labelFontSize = 14;
		}
		float keyBtnW = contentRect.width * 0.30f;
		float keyBtnH = rowH * 0.84f;

		for (int idx = 0; idx < TOTAL_BINDS; ++idx)
		{
			float rowY = contentRect.y + listPad + idx * (rowH + rowGap) - settingsState.controlsScrollY;
			if (rowY + rowH < contentRect.y || rowY > contentRect.y + contentRect.height)
			{
				continue;
			}

			Rectangle rowRect = {
				contentRect.x + listPad,
				rowY,
				contentRect.width - listPad * 2.0f - 10.0f,
				rowH
			};
			Color rowBg = (idx % 2 == 0) ? Color{ 28, 34, 48, 180 } : Color{ 23, 28, 40, 180 };
			DrawRectangleRounded(rowRect, 0.18f, 6, rowBg);

			const char* actionName = GetKeyBindingLabelByIndex(idx);
			DrawText(
				actionName,
				(int)(rowRect.x + 14.0f),
				(int)(rowRect.y + (rowRect.height - labelFontSize) * 0.5f),
				labelFontSize,
				RAYWHITE
			);

			Rectangle keyBtnRect = {
				rowRect.x + rowRect.width - keyBtnW - 8.0f,
				rowRect.y + (rowRect.height - keyBtnH) * 0.5f,
				keyBtnW,
				keyBtnH
			};

			bool isRebindingThis = (settingsState.rebindingActionIndex == idx);
			bool isBtnHovered = uiInteractable && CheckCollisionPointRec(virtualMouse, keyBtnRect) && CheckCollisionPointRec(virtualMouse, contentRect);

			Color btnFill = isRebindingThis
				? Color{ 165, 115, 30, 245 }
				: (isBtnHovered ? Color{ 56, 72, 102, 240 } : Color{ 42, 52, 74, 235 });
			Color btnBorder = isRebindingThis ? GOLD : (isBtnHovered ? SKYBLUE : Color{ 95, 115, 150, 255 });

			DrawRectangleRounded(keyBtnRect, 0.22f, 6, btnFill);
			DrawRectangleRoundedLinesEx(keyBtnRect, 0.22f, 6, 1.5f, btnBorder);

			int* keyPtr = GetKeyBindingPtrByIndex(keyBindings, idx);
			const char* btnText = isRebindingThis ? "[Press Key...]" : GetKeyDisplayName(keyPtr != nullptr ? *keyPtr : KEY_NULL);
			int btnFontSize = (int)(keyBtnH * 0.50f);
			if (btnFontSize < 13)
			{
				btnFontSize = 13;
			}
			int btnTextW = MeasureText(btnText, btnFontSize);
			DrawText(
				btnText,
				(int)(keyBtnRect.x + (keyBtnRect.width - btnTextW) * 0.5f),
				(int)(keyBtnRect.y + (keyBtnRect.height - btnFontSize) * 0.5f),
				btnFontSize,
				isRebindingThis ? GOLD : RAYWHITE
			);

			if (isBtnHovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
			{
				if (res.hasClickSound)
				{
					PlaySound(res.clickSound);
				}
				settingsState.rebindingActionIndex = idx;
			}
		}

		EndScissorMode();

		if (maxScroll > 0.0f)
		{
			float trackH = contentRect.height - 16.0f;
			float thumbH = std::max(28.0f, trackH * (contentRect.height / totalContentH));
			float thumbY = contentRect.y + 8.0f + (trackH - thumbH) * (settingsState.controlsScrollY / maxScroll);
			DrawRectangleRounded(
				{ contentRect.x + contentRect.width - 9.0f, thumbY, 5.0f, thumbH },
				0.5f,
				4,
				Color{ 130, 155, 200, 190 }
			);
		}
	}
	else if (settingsState.activeTab == 1)
	{
		const char* txt = "Audio settings (placeholder)";
		int sz = 22;
DrawText(txt, (int)(contentRect.x + (contentRect.width - MeasureText(txt, sz)) * 0.5f), (int)(contentRect.y + contentRect.height * 0.45f), sz, LIGHTGRAY);
}
else
{
const char* txt = "Graphics settings (placeholder)";
int sz = 22;
DrawText(txt, (int)(contentRect.x + (contentRect.width - MeasureText(txt, sz)) * 0.5f), (int)(contentRect.y + contentRect.height * 0.45f), sz, LIGHTGRAY);
}
}
void RunMenu(
	GameState& currentState,
	bool& exitGame,
	bool& isSettingsOpen,
	SettingsOverlayState& settingsState,
	KeyBindings& keyBindings,
	const GameConfigDatabase& configDb,
	int& selectedCharacterIndex,
	const MenuResources& res,
	Vector2& virtualMouse,
	bool& isFullscreenMode,
	Rectangle& windowedBounds
)
{
	std::vector<UIButton> mainButtons;
	mainButtons.push_back(CreateUIButton("Start", "assets/menu/btn_start.png"));
	mainButtons.push_back(CreateUIButton("Settings", "assets/menu/btn_settings.png"));
	mainButtons.push_back(CreateUIButton("Credits", "assets/menu/btn_credits.png"));
	mainButtons.push_back(CreateUIButton("Shop", "assets/menu/btn_shop.png"));
	mainButtons.push_back(CreateUIButton("Extra", "assets/menu/btn_extra.png"));

	UIButton exitButton = CreateUIButton("", "assets/menu/btn_exit.png");

	// Верхняя строка: Автор 2 (GitHub, ТГК, Запасная)
	UIButton author2Buttons[3] = {
		CreateUIButton("GH", "assets/menu/author2_gh.png"),
		CreateUIButton("TG", "assets/menu/author2_tg.png"),
		CreateUIButton("?", "assets/menu/author2_extra.png")
	};

	// Нижняя строка: Автор 1 (GitHub, ТГК, Запасная)
	UIButton author1Buttons[3] = {
		CreateUIButton("GH", "assets/menu/author1_gh.png"),
		CreateUIButton("TG", "assets/menu/author1_tg.png"),
		CreateUIButton("?", "assets/menu/author1_extra.png")
	};

	// Кнопки оверлея настроек
	std::vector<UIButton> settingsTabButtons;
	settingsTabButtons.push_back(CreateUIButton("Controls", "assets/menu/btn_settings_controls.png"));
	settingsTabButtons.push_back(CreateUIButton("Audio", "assets/menu/btn_settings_audio.png"));
	settingsTabButtons.push_back(CreateUIButton("Graphics", "assets/menu/btn_settings_graphics.png"));
	UIButton closeSettingsButton = CreateUIButton("", "assets/menu/btn_close.png");

	while (!WindowShouldClose() && !exitGame && currentState == GameState::MENU) {
		HandleGlobalWindowInput(isFullscreenMode, windowedBounds);

		float dt = GetFrameTime();
		if (dt > 0.05f) {
			dt = 0.05f;
		}

		int screenW = GetScreenWidth();
		int screenH = GetScreenHeight();
		UpdateVirtualCursor(virtualMouse, screenW, screenH);

		float margin = screenW * 0.025f;

		// Отзеркаленный основной столбец кнопок (ближе к левому краю экрана)
		float mainBtnW = screenW * 0.22f;
		float mainBtnH = screenH * 0.082f;
		float mainSpacing = screenH * 0.022f;
		float totalMainH = mainButtons.size() * mainBtnH + (mainButtons.size() - 1) * mainSpacing;
		float mainStartX = margin * 1.5f;
		float mainStartY = (screenH - totalMainH) * 0.46f;

		// Кнопка выхода в левом нижнем углу
		float sqSize = screenH * 0.068f;
		if (sqSize < 38.0f) {
			sqSize = 38.0f;
		}
		Rectangle exitRect = {
			margin,
			screenH - margin - sqSize,
			sqSize,
			sqSize
		};

		// Блок ссылок авторов в правом нижнем углу (2 строки по 3 квадрата)
		float socialSpacing = sqSize * 0.22f;
		float socialRowWidth = 3.0f * sqSize + 2.0f * socialSpacing;
		float socialStartX = screenW - margin - socialRowWidth;
		float bottomRowY = screenH - margin - sqSize;
		float topRowY = bottomRowY - socialSpacing - sqSize;

		bool bgInteractable = !isSettingsOpen;

		BeginDrawing();
		ClearBackground(BLACK);

		DrawMenuBackground(res, screenW, screenH);

		for (size_t i = 0; i < mainButtons.size(); ++i) {
			Rectangle btnRect = {
				mainStartX,
				mainStartY + i * (mainBtnH + mainSpacing),
				mainBtnW,
				mainBtnH
			};
			if (UpdateAndDrawButton(mainButtons[i], btnRect, dt, res, virtualMouse, false, bgInteractable)) {
				TraceLog(LOG_INFO, "Menu button clicked: %s", mainButtons[i].label.c_str());
				if (i == 0) {
					if (!configDb.characters.empty()) {
						currentState = GameState::CHARACTER_SELECT;
					} else {
						selectedCharacterIndex = -1;
						currentState = GameState::GAME;
					}
				} else if (i == 1) {
					settingsState.rebindingActionIndex = -1;
					isSettingsOpen = true;
				} else if (i == 2) {
					currentState = GameState::CREDITS;
				} else if (i == 3) {
					currentState = GameState::SHOP;
				} else if (i == 4) {
					currentState = GameState::EXTRA;
				}
			}
		}

		if (UpdateAndDrawButton(exitButton, exitRect, dt, res, virtualMouse, true, bgInteractable)) {
			exitGame = true;
		}

		// Верхняя строка: Автор 2 (заглушки)
		for (int col = 0; col < 3; ++col) {
			Rectangle r = {
				socialStartX + col * (sqSize + socialSpacing),
				topRowY,
				sqSize,
				sqSize
			};
			if (UpdateAndDrawButton(author2Buttons[col], r, dt, res, virtualMouse, false, bgInteractable)) {
				TraceLog(LOG_INFO, "Author 2 link clicked: slot %d", col + 1);
			}
		}

		// Нижняя строка: Автор 1 (актуальные ссылки)
		for (int col = 0; col < 3; ++col) {
			Rectangle r = {
				socialStartX + col * (sqSize + socialSpacing),
				bottomRowY,
				sqSize,
				sqSize
			};
			if (UpdateAndDrawButton(author1Buttons[col], r, dt, res, virtualMouse, false, bgInteractable)) {
				if (col == 0) {
					OpenURL("https://github.com");
				} else if (col == 1) {
					OpenTelegramChannel("lagawka", "https://t.me");
				} else {
					TraceLog(LOG_INFO, "Author 1 spare button clicked");
				}
			}
		}

		if (isSettingsOpen) {
			DrawSettingsOverlay(
				isSettingsOpen,
				settingsState,
				keyBindings,
				settingsTabButtons,
				closeSettingsButton,
				dt,
				res,
				virtualMouse,
				screenW,
				screenH,
				true
			);
		}

		DrawCustomCursor(virtualMouse, res);

		EndDrawing();
	}

	for (auto& btn : mainButtons)
    {
        UnloadUIButton(btn);
    }
    UnloadUIButton(exitButton);
    for (int i = 0; i < 3; ++i)
    {
        UnloadUIButton(author2Buttons[i]);
        UnloadUIButton(author1Buttons[i]);
    }
    for (auto& btn : settingsTabButtons)
    {
        UnloadUIButton(btn);
    }
    UnloadUIButton(closeSettingsButton);
}

void RunCharacterSelect(
	GameState& currentState,
	bool& exitGame,
	const GameConfigDatabase& configDb,
	int& selectedCharacterIndex,
	const MenuResources& res,
	Vector2& virtualMouse,
	bool& isFullscreenMode,
	Rectangle& windowedBounds
)
{
	if (configDb.characters.empty())
	{
		selectedCharacterIndex = -1;
		currentState = GameState::GAME;
		return;
	}

	if (selectedCharacterIndex < 0 || selectedCharacterIndex >= (int)configDb.characters.size())
	{
		selectedCharacterIndex = 0;
	}

	UIButton backButton = CreateUIButton("Back", "assets/menu/btn_back.png");
	UIButton startRunButton = CreateUIButton("Start", "assets/menu/btn_start_run.png");

	float listScrollY = 0.0f;

	while (!WindowShouldClose() && !exitGame && currentState == GameState::CHARACTER_SELECT)
	{
		HandleGlobalWindowInput(isFullscreenMode, windowedBounds);

		float dt = GetFrameTime();
		if (dt > 0.05f)
		{
			dt = 0.05f;
		}

		int screenW = GetScreenWidth();
		int screenH = GetScreenHeight();
		UpdateVirtualCursor(virtualMouse, screenW, screenH);

		if (IsKeyPressed(KEY_ESCAPE))
		{
			currentState = GameState::MENU;
		}

		float margin = screenW * 0.03f;
		float headerH = screenH * 0.10f;
		float bottomBarH = screenH * 0.12f;
		float bodyTop = headerH + margin * 0.5f;
		float bodyH = screenH - bodyTop - bottomBarH - margin;

		Rectangle leftPanel = {
			margin,
			bodyTop,
			screenW * 0.44f,
			bodyH
		};
		Rectangle rightPanel = {
			leftPanel.x + leftPanel.width + margin,
			bodyTop,
			screenW - (leftPanel.x + leftPanel.width + margin * 2.0f),
			bodyH
		};

		// Прокрутка списка персонажей колесом мыши
		float cardH = 88.0f;
		float cardGap = 12.0f;
		float listPad = 14.0f;
		int charCount = (int)configDb.characters.size();
		float totalListH = charCount * (cardH + cardGap) - cardGap + listPad * 2.0f;
		float maxScroll = std::max(0.0f, totalListH - leftPanel.height);

		if (CheckCollisionPointRec(virtualMouse, leftPanel))
		{
			float wheel = GetMouseWheelMove();
			if (wheel != 0.0f)
			{
				listScrollY = std::clamp(listScrollY - wheel * 42.0f, 0.0f, maxScroll);
			}
		}

		BeginDrawing();
		ClearBackground(BLACK);
		DrawMenuBackground(res, screenW, screenH);
		DrawRectangle(0, 0, screenW, screenH, Color{ 10, 14, 22, 140 });

		const char* titleText = "SELECT CHARACTER";
		int titleFontSize = (int)(screenH * 0.048f);
		if (titleFontSize < 22)
		{
			titleFontSize = 22;
		}
		int titleW = MeasureText(titleText, titleFontSize);
		DrawText(titleText, (screenW - titleW) / 2, (int)(headerH * 0.35f), titleFontSize, RAYWHITE);

		// Левая панель: список персонажей
		DrawRectangleRounded(leftPanel, 0.03f, 10, Color{ 20, 25, 36, 232 });
		DrawRectangleRoundedLinesEx(leftPanel, 0.03f, 10, 2.0f, Color{ 95, 118, 160, 255 });

		BeginScissorMode((int)leftPanel.x, (int)leftPanel.y, (int)leftPanel.width, (int)leftPanel.height);

		for (int i = 0; i < charCount; ++i)
		{
			const CharacterDef& ch = configDb.characters[i];
			float cy = leftPanel.y + listPad + i * (cardH + cardGap) - listScrollY;
			if (cy + cardH < leftPanel.y || cy > leftPanel.y + leftPanel.height)
			{
				continue;
			}

			Rectangle cardRect = {
				leftPanel.x + listPad,
				cy,
				leftPanel.width - listPad * 2.0f - (maxScroll > 0.0f ? 10.0f : 0.0f),
				cardH
			};

			bool isSelected = (selectedCharacterIndex == i);
			bool isHovered = CheckCollisionPointRec(virtualMouse, cardRect) && CheckCollisionPointRec(virtualMouse, leftPanel);

			Color cardFill = isSelected
				? Color{ 48, 66, 98, 245 }
				: (isHovered ? Color{ 36, 44, 62, 235 } : Color{ 28, 34, 48, 225 });
			Color cardBorder = isSelected ? GOLD : (isHovered ? SKYBLUE : Color{ 80, 96, 130, 220 });

			DrawRectangleRounded(cardRect, 0.16f, 8, cardFill);
			DrawRectangleRoundedLinesEx(cardRect, 0.16f, 8, isSelected ? 2.5f : 1.5f, cardBorder);

			// Портрет или заглушка
			float iconSize = cardH - 16.0f;
			Rectangle portraitRect = { cardRect.x + 8.0f, cardRect.y + 8.0f, iconSize, iconSize };
			if (ch.hasPortrait && ch.portrait.id > 0)
			{
				Rectangle src = { 0.0f, 0.0f, (float)ch.portrait.width, (float)ch.portrait.height };
				DrawTexturePro(ch.portrait, src, portraitRect, { 0.0f, 0.0f }, 0.0f, WHITE);
			}
			else
			{
DrawRectangleRounded(portraitRect, 0.18f, 6, Color{ 55, 72, 105, 255 });
DrawRectangleRoundedLinesEx(portraitRect, 0.18f, 6, 1.5f, Color{ 130, 160, 210, 255 });
const char* initial = ch.name.empty() ? "?" : TextFormat("%c", ch.name[0]);
int initSz = (int)(iconSize * 0.5f);
DrawText(
initial,
(int)(portraitRect.x + (iconSize - MeasureText(initial, initSz)) * 0.5f),
(int)(portraitRect.y + (iconSize - initSz) * 0.5f),
initSz,
RAYWHITE
);
}
int nameFontSize = 22;
DrawText(
ch.name.c_str(),
(int)(portraitRect.x + iconSize + 14.0f),
(int)(cardRect.y + 14.0f),
nameFontSize,
isSelected ? GOLD : RAYWHITE
);
const char* subInfo = TextFormat(
"HP: %.1f | Speed: %.0f | Slots: %d",
FixedToFloat(ch.baseStats.maxHp),
FixedToFloat(ch.baseStats.moveSpeed),
ch.maxActiveSlots
);
DrawText(
subInfo,
(int)(portraitRect.x + iconSize + 14.0f),
(int)(cardRect.y + 46.0f),
16,
LIGHTGRAY
);
if (isHovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
{
if (res.hasClickSound)
{
PlaySound(res.clickSound);
}
selectedCharacterIndex = i;
}
}
EndScissorMode();
// Правая панель: описание и подробные характеристики выбранного персонажа
DrawRectangleRounded(rightPanel, 0.03f, 10, Color{ 20, 25, 36, 232 });
DrawRectangleRoundedLinesEx(rightPanel, 0.03f, 10, 2.0f, Color{ 95, 118, 160, 255 });
bool hasValidSelection = (selectedCharacterIndex >= 0 && selectedCharacterIndex < charCount);
if (hasValidSelection)
{
const CharacterDef& sel = configDb.characters[selectedCharacterIndex];
float pad = 22.0f;
float bigPortraitSize = 110.0f;
Rectangle bigPortRect = { rightPanel.x + pad, rightPanel.y + pad, bigPortraitSize, bigPortraitSize };
if (sel.hasPortrait && sel.portrait.id > 0)
{
Rectangle src = { 0.0f, 0.0f, (float)sel.portrait.width, (float)sel.portrait.height };
DrawTexturePro(sel.portrait, src, bigPortRect, { 0.0f, 0.0f }, 0.0f, WHITE);
}
else
{
DrawRectangleRounded(bigPortRect, 0.16f, 8, Color{ 55, 72, 105, 255 });
DrawRectangleRoundedLinesEx(bigPortRect, 0.16f, 8, 2.0f, GOLD);
const char* initial = sel.name.empty() ? "?" : TextFormat("%c", sel.name[0]);
int initSz = 52;
DrawText(
initial,
(int)(bigPortRect.x + (bigPortraitSize - MeasureText(initial, initSz)) * 0.5f),
(int)(bigPortRect.y + (bigPortraitSize - initSz) * 0.5f),
initSz,
RAYWHITE
);
}
DrawText(
sel.name.c_str(),
(int)(bigPortRect.x + bigPortraitSize + 18.0f),
(int)(rightPanel.y + pad + 8.0f),
28,
GOLD
);
const char* descText = sel.description.empty() ? "No description." : sel.description.c_str();
DrawText(
descText,
(int)(bigPortRect.x + bigPortraitSize + 18.0f),
(int)(rightPanel.y + pad + 46.0f),
17,
Color{ 205, 215, 230, 255 }
);
float statsY = bigPortRect.y + bigPortraitSize + 24.0f;
DrawLine(
(int)(rightPanel.x + pad),
(int)statsY,
(int)(rightPanel.x + rightPanel.width - pad),
(int)statsY,
Color{ 80, 95, 125, 200 }
);
statsY += 16.0f;
int statFont = 18;
int statStep = 28;
DrawText(TextFormat("Max HP: %.2f (Spawn: %.2f)", FixedToFloat(sel.baseStats.maxHp), FixedToFloat(sel.baseStats.spawnHp)), (int)(rightPanel.x + pad), (int)statsY, statFont, RAYWHITE);
statsY += statStep;
DrawText(TextFormat("Move Speed: %.1f", FixedToFloat(sel.baseStats.moveSpeed)), (int)(rightPanel.x + pad), (int)statsY, statFont, RAYWHITE);
statsY += statStep;
DrawText(TextFormat("Damage Mult: x%.2f", FixedToFloat(sel.baseStats.damageMult)), (int)(rightPanel.x + pad), (int)statsY, statFont, RAYWHITE);
statsY += statStep;
DrawText(TextFormat("Fire Rate Div: x%.2f", FixedToFloat(sel.baseStats.fireRateDiv)), (int)(rightPanel.x + pad), (int)statsY, statFont, RAYWHITE);
statsY += statStep;
DrawText(TextFormat("Proj Speed / Size / Range: x%.2f / x%.2f / x%.2f", FixedToFloat(sel.baseStats.projSpeedMult), FixedToFloat(sel.baseStats.projSizeMult), FixedToFloat(sel.baseStats.rangeMult)), (int)(rightPanel.x + pad), (int)statsY, statFont, RAYWHITE);
statsY += statStep;
DrawText(TextFormat("Luck: %.2f | Crit: %.1f%% (x%.2f)", FixedToFloat(sel.baseStats.luck), (float)sel.baseStats.critChance / 10000000.0f, FixedToFloat(sel.baseStats.critMult)), (int)(rightPanel.x + pad), (int)statsY, statFont, RAYWHITE);
statsY += statStep;
DrawText(TextFormat("Active Slots: %d | Starting Items: %d", sel.maxActiveSlots, (int)sel.startingItems.size()), (int)(rightPanel.x + pad), (int)statsY, statFont, Color{ 140, 225, 175, 255 });
}
// Нижние кнопки: Назад и Начать
float btnW = screenW * 0.20f;
float btnH = screenH * 0.075f;
float btnY = screenH - margin - btnH;
Rectangle backRect = { margin, btnY, btnW, btnH };
if (UpdateAndDrawButton(backButton, backRect, dt, res, virtualMouse, false, true))
{
currentState = GameState::MENU;
}
Rectangle startRect = { screenW - margin - btnW, btnY, btnW, btnH };
if (UpdateAndDrawButton(startRunButton, startRect, dt, res, virtualMouse, false, hasValidSelection))
{
if (hasValidSelection)
{
currentState = GameState::GAME;
}
}
DrawCustomCursor(virtualMouse, res);
EndDrawing();
}
UnloadUIButton(backButton);
UnloadUIButton(startRunButton);
}
void DrawPlayerItemsSidebar(
const Player& player,
const GameConfigDatabase& db,
Vector2 virtualMouse,
int screenW,
int screenH
)
{
if (player.passiveItems.empty())
{
return;
}
const int cols = 4;
const float iconSize = 40.0f;
const float gap = 6.0f;
const float panelPad = 8.0f;
int itemCount = (int)player.passiveItems.size();
int rows = (itemCount + cols - 1) / cols;
float panelW = cols * iconSize + (cols - 1) * gap + panelPad * 2.0f;
float panelH = rows * iconSize + (rows - 1) * gap + panelPad * 2.0f;
float maxPanelH = (float)screenH * 0.72f;
if (panelH > maxPanelH)
{
panelH = maxPanelH;
}
float panelX = (float)screenW - panelW - 14.0f;
float panelY = 14.0f;
Rectangle sidebarRect = { panelX, panelY, panelW, panelH };
DrawRectangleRounded(sidebarRect, 0.08f, 8, Color{ 16, 20, 30, 195 });
DrawRectangleRoundedLinesEx(sidebarRect, 0.08f, 8, 1.5f, Color{ 85, 105, 145, 220 });
const ItemDef* hoveredItem = nullptr;
int hoveredStackCount = 1;
Rectangle hoveredRect{};
for (int idx = 0; idx < itemCount; ++idx)
{
int col = idx % cols;
int row = idx / cols;
float ix = panelX + panelPad + col * (iconSize + gap);
float iy = panelY + panelPad + row * (iconSize + gap);
if (iy + iconSize > panelY + panelH)
{
break;
}
Rectangle iconRect = { ix, iy, iconSize, iconSize };
const PassiveItemStack& stack = player.passiveItems[idx];
auto it = db.items.find(stack.itemId);
const ItemDef* def = (it != db.items.end()) ? &it->second : nullptr;
Color tierBorder = Color{ 110, 130, 165, 255 };
Color fallbackFill = Color{ 52, 68, 96, 235 };
if (def != nullptr)
{
if (def->tier >= 7)
{
tierBorder = GOLD;
fallbackFill = Color{ 95, 75, 35, 235 };
}
else if (def->tier >= 4)
{
tierBorder = SKYBLUE;
fallbackFill = Color{ 42, 72, 105, 235 };
}
}
DrawRectangleRounded(iconRect, 0.18f, 6, fallbackFill);
if (def != nullptr && def->hasTexture && def->texture.id > 0)
{
Rectangle src = { 0.0f, 0.0f, (float)def->texture.width, (float)def->texture.height };
DrawTexturePro(def->texture, src, iconRect, { 0.0f, 0.0f }, 0.0f, WHITE);
}
else
{
const char* idTxt = TextFormat("#%d", stack.itemId);
int idSz = 12;
DrawText(
idTxt,
(int)(ix + (iconSize - MeasureText(idTxt, idSz)) * 0.5f),
(int)(iy + (iconSize - idSz) * 0.5f),
idSz,
RAYWHITE
);
}
DrawRectangleRoundedLinesEx(iconRect, 0.18f, 6, 1.5f, tierBorder);
if (stack.stackCount > 1)
{
const char* stackTxt = TextFormat("x%d", stack.stackCount);
int stSz = 12;
int stW = MeasureText(stackTxt, stSz);
DrawRectangle((int)(ix + iconSize - stW - 4.0f), (int)(iy + iconSize - stSz - 2.0f), stW + 3, stSz + 2, Color{ 10, 12, 18, 220 });
DrawText(stackTxt, (int)(ix + iconSize - stW - 2.0f), (int)(iy + iconSize - stSz - 1.0f), stSz, GOLD);
}
if (CheckCollisionPointRec(virtualMouse, iconRect))
{
hoveredItem = def;
hoveredStackCount = stack.stackCount;
hoveredRect = iconRect;
}
}
if (hoveredItem != nullptr)
{
const char* titleLine = (hoveredStackCount > 1)
? TextFormat("%s (x%d)", hoveredItem->name.c_str(), hoveredStackCount)
: hoveredItem->name.c_str();
const char* tierLine = TextFormat("Tier %d", hoveredItem->tier);
const char* descLine = hoveredItem->description.empty() ? "No description" : hoveredItem->description.c_str();
int titleSz = 16;
int tierSz = 13;
int descSz = 14;
int maxW = std::max({ MeasureText(titleLine, titleSz), MeasureText(tierLine, tierSz), MeasureText(descLine, descSz), 140 });
int tipW = maxW + 18;
int tipH = 64;
int tipX = (int)(hoveredRect.x - tipW - 10.0f);
if (tipX < 10)
{
tipX = 10;
}
int tipY = (int)hoveredRect.y;
if (tipY + tipH > screenH - 10)
{
tipY = screenH - tipH - 10;
}
DrawRectangleRounded({ (float)tipX, (float)tipY, (float)tipW, (float)tipH }, 0.14f, 6, Color{ 14, 18, 28, 242 });
DrawRectangleRoundedLinesEx({ (float)tipX, (float)tipY, (float)tipW, (float)tipH }, 0.14f, 6, 1.5f, GOLD);
DrawText(titleLine, tipX + 9, tipY + 6, titleSz, GOLD);
DrawText(tierLine, tipX + 9, tipY + 25, tierSz, SKYBLUE);
DrawText(descLine, tipX + 9, tipY + 42, descSz, RAYWHITE);
}
}

void RunGame(
	GameState& currentState,
	bool& exitGame,
	bool& isSettingsOpen,
	SettingsOverlayState& settingsState,
	KeyBindings& keyBindings,
	const MenuResources& res,
	Vector2& virtualMouse,
	bool& isFullscreenMode,
	Rectangle& windowedBounds,
	FastRng& globalRng,
	GameConfigDatabase& configDb,
	int selectedCharacterIndex
)
{
	constexpr float TICK_DURATION = PLAYER_TICK_DT;
	uint64_t currentTick = 0;
	float tickAccumulator = 0.0f;

	const unsigned int workerThreadsCount = std::max(1u, std::thread::hardware_concurrency());

	MobSystem::InitMobSystem();
	MobSystem::LoadEntitiesConfig("config/entities.txt");
	MobSystem::LoadBlocksConfig("config/blocks.txt");
	MobSystem::LoadBiomesConfig("config/biomes.txt");

	int initW = GetScreenWidth();
	int initH = GetScreenHeight();
	Vector2 startPos = { initW * 0.5f, initH * 0.5f };
	Player player = (selectedCharacterIndex >= 0 && selectedCharacterIndex < (int)configDb.characters.size())
		? InitPlayerFromCharacter(configDb.characters[selectedCharacterIndex], configDb, startPos)
		: InitPlayer(startPos);
	DeadzoneCamera deadzoneCam;
	InitDeadzoneCamera(deadzoneCam, player.position, initW, initH);

	TriggerContext triggerCtx{};
	triggerCtx.player = &player;
	triggerCtx.db = &configDb;
	triggerCtx.rng = &globalRng;
	triggerCtx.onSpawnBlock = [](int blockId, Vector2 worldPos, int32_t lookAngle) {
		(void)lookAngle;
		MobSystem::SpawnBlockAtWorldPos(blockId, worldPos);
	};
	triggerCtx.onSpawnEntity = [](int entityId, int32_t count, Vector2 pos, int32_t angle) {
		for (int32_t i = 0; i != count && count > 0; ++i)
		{
			MobSystem::SpawnEntity(entityId, pos, angle, nullptr);
		}
	};
	triggerCtx.checkEntityAlive = [](int entityId) {
		const auto& entities = MobSystem::GetLiveEntities();
		for (const auto& ent : entities)
		{
			if (ent.alive && (ent.uid == entityId || ent.template_id == entityId))
			{
				return true;
			}
		}
		return false;
	};
	triggerCtx.countEnemiesInRadius = [](Vector2 center, float radius) {
		int count = 0;
		float rSq = radius * radius;
		const auto& entities = MobSystem::GetLiveEntities();
		for (const auto& ent : entities)
		{
			if (!ent.alive)
			{
				continue;
			}
			float dx = ent.position.x - center.x;
			float dy = ent.position.y - center.y;
			if (!((dx * dx + dy * dy) > rSq))
			{
				count++;
			}
		}
		return count;
	};

	std::vector<MobSystem::PlayerHitEvent> playerHitsBuffer;
	std::vector<MobSystem::WorldPickup> collectedPickupsBuffer;

	bool isPaused = false;
	isSettingsOpen = false;

	std::vector<UIButton> pauseButtons;
	pauseButtons.push_back(CreateUIButton("Resume", "assets/menu/btn_resume.png"));
	pauseButtons.push_back(CreateUIButton("Settings", "assets/menu/btn_settings.png"));
	pauseButtons.push_back(CreateUIButton("Exit", "assets/menu/btn_exit_menu.png"));

	std::vector<UIButton> settingsTabButtons;
	settingsTabButtons.push_back(CreateUIButton("Controls", "assets/menu/btn_settings_controls.png"));
	settingsTabButtons.push_back(CreateUIButton("Audio", "assets/menu/btn_settings_audio.png"));
	settingsTabButtons.push_back(CreateUIButton("Graphics", "assets/menu/btn_settings_graphics.png"));
	UIButton closeSettingsButton = CreateUIButton("", "assets/menu/btn_close.png");

	while (!WindowShouldClose() && !exitGame && currentState == GameState::GAME)
	{
		HandleGlobalWindowInput(isFullscreenMode, windowedBounds);

		float rawDt = GetFrameTime();
		float dt = std::min(rawDt, 0.25f);

		int screenW = GetScreenWidth();
		int screenH = GetScreenHeight();
		UpdateVirtualCursor(virtualMouse, screenW, screenH);

		if (IsKeyPressed(KEY_ESCAPE))
		{
			if (isSettingsOpen)
			{
				if (settingsState.rebindingActionIndex >= 0)
				{
					settingsState.rebindingActionIndex = -1;
				}
				else
				{
					isSettingsOpen = false;
				}
			}
			else
			{
				isPaused = !isPaused;
			}
		}

		// Тестовые горячие клавиши (F2 — спавн врага/пикапа, F3 — выдача тестового предмета/активки)
		if (!isPaused && IsKeyPressed(KEY_F2))
		{
			Vector2 spawnPos = {
				player.position.x + static_cast<float>(GetRandomValue(-220, 220)),
				player.position.y + static_cast<float>(GetRandomValue(-160, 160))
			};
			int spawnedUid = MobSystem::SpawnEntity(1, spawnPos, 0, nullptr);
			int pickupIdToSpawn = configDb.pickups.empty() ? 1 : configDb.pickups.begin()->first;
			MobSystem::SpawnWorldPickup(pickupIdToSpawn, { spawnPos.x + 28.0f, spawnPos.y }, 1, GOLD);
			TraceLog(LOG_INFO, "TEST F2: Spawned entity uid=%d and pickup id=%d", spawnedUid, pickupIdToSpawn);
		}

		if (!isPaused && IsKeyPressed(KEY_F3))
		{
			if (!configDb.items.empty())
			{
				bool gaveAny = false;
				for (const auto& kv : configDb.items)
				{
					if (kv.second.isActive && GiveItemToPlayer(player, configDb, kv.first, 1))
					{
						TraceLog(LOG_INFO, "TEST F3: Gave active item id=%d (%s)", kv.first, kv.second.name.c_str());
						gaveAny = true;
						break;
					}
				}
				if (!gaveAny)
				{
					int firstItemId = configDb.items.begin()->first;
					GiveItemToPlayer(player, configDb, firstItemId, 1);
					TraceLog(LOG_INFO, "TEST F3: Gave item id=%d", firstItemId);
				}
			}
			else
			{
				ModifyPlayerResource(player, RES_CURRENCY_START, 10);
				TraceLog(LOG_INFO, "TEST F3: config/items.txt empty, added +10 test currency (ID %d)", RES_CURRENCY_START);
			}
		}

		// Использование слотов активок (0..9) по забинденным клавишам
		if (!isPaused)
		{
			for (size_t slotIdx = 0; slotIdx < keyBindings.activeSlots.size(); ++slotIdx)
			{
				int boundKey = keyBindings.activeSlots[slotIdx];
				if (boundKey != KEY_NULL && IsKeyPressed(boundKey))
				{
					UseActiveItem(player, static_cast<int>(slotIdx), triggerCtx);
				}
			}
		}

		MobSystem::EntityWorldContext worldCtx{};
		worldCtx.player_pos = player.position;
		worldCtx.player_radius = player.size * 0.5f;
		worldCtx.player_alive = (player.currentHp > 0);
		worldCtx.player_luck = player.currentStats.luck;
		worldCtx.camera = deadzoneCam.camera;
		worldCtx.screen_width = screenW;
		worldCtx.screen_height = screenH;
		worldCtx.on_entity_tick_triggers = [&](int entityUid, int templateId, int buildIndex, Vector2 pos, int32_t lookAngle, bool isOffscreen) {
			(void)entityUid;
			(void)pos;
			(void)lookAngle;
			const MobSystem::EntityTemplate* tmpl = MobSystem::GetEntityTemplate(templateId);
			if (tmpl != nullptr && buildIndex >= 0 && buildIndex < static_cast<int>(tmpl->item_builds.size()))
			{
				TriggerContext mobTrigCtx = triggerCtx;
				mobTrigCtx.activeEvent = TriggerCondition::PASSIVE;
				mobTrigCtx.isOffscreen = isOffscreen;
				for (int itemOrTrigId : tmpl->item_builds[buildIndex])
				{
					ExecuteTrigger(itemOrTrigId, mobTrigCtx, 1, 0);
				}
			}
		};
		worldCtx.on_entity_death_triggers = [&](int entityUid, int templateId, int buildIndex, Vector2 pos, int32_t lookAngle) {
			(void)entityUid;
			(void)pos;
			(void)lookAngle;
			const MobSystem::EntityTemplate* tmpl = MobSystem::GetEntityTemplate(templateId);
			if (tmpl != nullptr && buildIndex >= 0 && buildIndex < static_cast<int>(tmpl->item_builds.size()))
			{
				TriggerContext mobTrigCtx = triggerCtx;
				mobTrigCtx.activeEvent = TriggerCondition::ON_ENTITY_ALIVE;
				for (int itemOrTrigId : tmpl->item_builds[buildIndex])
				{
					ExecuteTrigger(itemOrTrigId, mobTrigCtx, 1, 0);
				}
			}
		};
		worldCtx.on_roll_drop = [&](int dropId, Vector2 pos, int32_t luck) {
			std::vector<DropResult> drops = RollDropTable(dropId, configDb, globalRng, luck);
			for (size_t i = 0; i < drops.size(); ++i)
			{
				Vector2 dropPos = { pos.x + static_cast<float>(i * 14), pos.y };
				MobSystem::SpawnWorldPickup(drops[i].targetId, dropPos, static_cast<int>(drops[i].amount), GOLD);
			}
		};
		worldCtx.get_pickup_name = [&](int pickupId) {
			auto it = configDb.pickups.find(pickupId);
			if (it != configDb.pickups.end() && !it->second.displayName.empty())
			{
				return it->second.displayName;
			}
			auto itemIt = configDb.items.find(pickupId);
			if (itemIt != configDb.items.end() && !itemIt->second.name.empty())
			{
				return itemIt->second.name;
			}
			return std::string("Pickup #") + std::to_string(pickupId);
		};

		if (!isPaused)
		{
			tickAccumulator += dt;

			PlayerInputState inputState;
			inputState.moveUp = IsActionDown(keyBindings, GameAction::MOVE_UP);
			inputState.moveDown = IsActionDown(keyBindings, GameAction::MOVE_DOWN);
			inputState.moveLeft = IsActionDown(keyBindings, GameAction::MOVE_LEFT);
			inputState.moveRight = IsActionDown(keyBindings, GameAction::MOVE_RIGHT);
			inputState.attackHold = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
			inputState.attackReleased = IsMouseButtonReleased(MOUSE_BUTTON_LEFT);

			while (tickAccumulator >= TICK_DURATION)
			{
				Vector2 worldCursorPos = GetScreenToWorld2D(virtualMouse, deadzoneCam.camera);
				triggerCtx.activeEvent = TriggerCondition::PASSIVE;
				triggerCtx.isOffscreen = false;
				UpdatePlayerTick(player, inputState, worldCursorPos, screenW, screenH, &triggerCtx);

				UpdateDeadzoneCamera(deadzoneCam, player.position, screenW, screenH);
				worldCtx.camera = deadzoneCam.camera;
				worldCtx.player_pos = player.position;
				worldCtx.player_alive = (player.currentHp > 0);
				worldCtx.player_luck = player.currentStats.luck;

				playerHitsBuffer.clear();
				MobSystem::ResolvePlayerBlockCollisions(player.position, player.size * 0.5f, worldCtx, playerHitsBuffer);
				UpdateDeadzoneCamera(deadzoneCam, player.position, screenW, screenH);
				worldCtx.camera = deadzoneCam.camera;
				worldCtx.player_pos = player.position;

				MobSystem::UpdateEntitiesTick(worldCtx, playerHitsBuffer);

				for (const auto& hit : playerHitsBuffer)
				{
					ModifyPlayerResource(player, RES_CURRENT_HP, -hit.raw_damage);
					TriggerContext hurtCtx = triggerCtx;
					hurtCtx.activeEvent = TriggerCondition::ON_HURT_GREATER;
					hurtCtx.eventValue = hit.raw_damage;
					hurtCtx.eventEntityId = hit.source_template_id;
					for (const auto& passive : player.passiveItems)
					{
						auto itemIt = configDb.items.find(passive.itemId);
						if (itemIt != configDb.items.end())
						{
							for (int trigId : itemIt->second.triggers)
							{
								ExecuteTrigger(trigId, hurtCtx, passive.stackCount, 0);
							}
						}
					}
				}

				// Подбор лута с полу при контакте с игроком
				collectedPickupsBuffer.clear();
				if (MobSystem::CollectPickupsInRadius(player.position, player.size * 0.65f, collectedPickupsBuffer) > 0)
				{
					for (const auto& picked : collectedPickupsBuffer)
					{
						auto pDefIt = configDb.pickups.find(picked.pickup_id);
						if (pDefIt != configDb.pickups.end())
						{
							const PickupDef& pDef = pDefIt->second;
							int64_t finalAmount = (picked.count > 0) ? (pDef.defaultAmount * picked.count) : pDef.defaultAmount;
							if (pDef.targetType == DropTargetType::ITEM)
							{
								GiveItemToPlayer(player, configDb, pDef.targetId, static_cast<int32_t>(finalAmount));
							}
							else
							{
								ModifyPlayerResource(player, pDef.targetId, finalAmount);
							}
						}
						else
						{
							ModifyPlayerResource(player, RES_CURRENCY_START, picked.count);
}
}
}
tickAccumulator -= TICK_DURATION;
currentTick++;
}
}
// Подсчёт чанков по 3 зонам LOD для отладочного HUD
int activeChunksCount = 0;
int bufferChunksCount = 0;
int frozenChunksCount = 0;
{
std::vector<int64_t> seenChunks;
const auto& liveEntities = MobSystem::GetLiveEntities();
seenChunks.reserve(liveEntities.size());
			UpdateDeadzoneCamera(deadzoneCam, player.position, screenW, screenH);
			worldCtx.camera = deadzoneCam.camera;

			Vector2 camCenter = {
				deadzoneCam.camera.target.x + (screenW * 0.5f - deadzoneCam.camera.offset.x) / deadzoneCam.camera.zoom,
				deadzoneCam.camera.target.y + (screenH * 0.5f - deadzoneCam.camera.offset.y) / deadzoneCam.camera.zoom
			};
			float activeHalfW = (screenW * 0.5f) / deadzoneCam.camera.zoom + MobSystem::CHUNK_SIZE * 1.5f;
			float activeHalfH = (screenH * 0.5f) / deadzoneCam.camera.zoom + MobSystem::CHUNK_SIZE * 1.5f;
			float bufferHalfW = (screenW * 1.0f) / deadzoneCam.camera.zoom + MobSystem::CHUNK_SIZE * 2.0f;
			float bufferHalfH = (screenH * 1.0f) / deadzoneCam.camera.zoom + MobSystem::CHUNK_SIZE * 2.0f;

for (const auto& ent : liveEntities)
{
if (!ent.alive)
{
continue;
}
if (std::find(seenChunks.begin(), seenChunks.end(), ent.chunk_key) != seenChunks.end())
{
continue;
}
seenChunks.push_back(ent.chunk_key);
float dx = std::abs(ent.position.x - camCenter.x);
float dy = std::abs(ent.position.y - camCenter.y);
if (dx <= activeHalfW && dy <= activeHalfH)
{
activeChunksCount++;
}
else if (dx <= bufferHalfW && dy <= bufferHalfH)
{
bufferChunksCount++;
}
else
{
frozenChunksCount++;
}
}
}
		const MobSystem::BiomeDef* currentBiome = MobSystem::GetBiomeAtWorldPos(player.position);
		const char* biomeName = (currentBiome != nullptr) ? currentBiome->name.c_str() : "Default";
		Color bgClearColor = (currentBiome != nullptr) ? currentBiome->ground_color : Color{ 24, 28, 36, 255 };

		BeginDrawing();
		ClearBackground(bgClearColor);

		BeginMode2D(deadzoneCam.camera);

		// Бесконечная мировая сетка в видимой области камеры
		int gridStep = (int)MobSystem::GRID_CELL_SIZE;
		Vector2 topLeftWorld = GetScreenToWorld2D({ 0.0f, 0.0f }, deadzoneCam.camera);
		Vector2 bottomRightWorld = GetScreenToWorld2D({ (float)screenW, (float)screenH }, deadzoneCam.camera);
		int startGridX = ((int)std::floor(topLeftWorld.x / (float)gridStep) - 1) * gridStep;
		int endGridX = ((int)std::ceil(bottomRightWorld.x / (float)gridStep) + 1) * gridStep;
		int startGridY = ((int)std::floor(topLeftWorld.y / (float)gridStep) - 1) * gridStep;
		int endGridY = ((int)std::ceil(bottomRightWorld.y / (float)gridStep) + 1) * gridStep;

		Color arenaGridCol = { 255, 255, 255, 14 };
		for (int x = startGridX; x <= endGridX; x += gridStep)
		{
			DrawLine(x, startGridY, x, endGridY, arenaGridCol);
		}
		for (int y = startGridY; y <= endGridY; y += gridStep)
		{
			DrawLine(startGridX, y, endGridX, y, arenaGridCol);
		}

		// Отрисовка мира: блоки, видимые чанки сущностей, лежащий лут и игрок
		MobSystem::DrawWorldBlocks(worldCtx);
		MobSystem::DrawEntitiesAndPickups(worldCtx);
		DrawPlayer(player);

		EndMode2D();

		// Всплывающее название лута при наведении виртуального курсора (экранные координаты)
		std::string hoveredPickupName;
		Vector2 hoveredPickupWorldPos{};
		if (MobSystem::GetHoveredPickupTooltip(virtualMouse, worldCtx, hoveredPickupName, hoveredPickupWorldPos))
		{
			Vector2 tipScreenPos = GetWorldToScreen2D(hoveredPickupWorldPos, deadzoneCam.camera);
			int tipFontSize = 16;
			int tipTextW = MeasureText(hoveredPickupName.c_str(), tipFontSize);
			int boxX = (int)(tipScreenPos.x - tipTextW * 0.5f - 6.0f);
			int boxY = (int)(tipScreenPos.y - 34.0f);
			DrawRectangle(boxX, boxY, tipTextW + 12, tipFontSize + 8, Color{ 15, 18, 26, 220 });
			DrawRectangleLines(boxX, boxY, tipTextW + 12, tipFontSize + 8, GOLD);
			DrawText(hoveredPickupName.c_str(), boxX + 6, boxY + 4, tipFontSize, GOLD);
		}

		// Отладочный HUD (левый верхний угол, вне BeginMode2D)
		DrawFPS(14, 12);
		const char* hudLine1 = TextFormat(
			"HP: %.2f / %.2f | Speed: %.1f | Tick: %llu | Threads: %u",
			FixedToFloat(player.currentHp),
			FixedToFloat(player.currentStats.maxHp),
			FixedToFloat(player.currentStats.moveSpeed),
			(unsigned long long)currentTick,
			workerThreadsCount
		);
		DrawText(hudLine1, 14, 34, 17, RAYWHITE);
		const char* hudLine2 = TextFormat(
			"Chunks [Active: %d | Buffer: %d | Frozen: %d] | Entities: %d | Pickups: %d",
			activeChunksCount,
			bufferChunksCount,
			frozenChunksCount,
			(int)MobSystem::GetLiveEntities().size(),
			(int)MobSystem::GetWorldPickups().size()
		);
		DrawText(hudLine2, 14, 54, 16, Color{ 170, 215, 255, 255 });
		const char* hudLine3 = TextFormat(
			"Pos: (%.1f, %.1f) | Biome: %s",
			player.position.x,
			player.position.y,
			biomeName
		);
		DrawText(hudLine3, 14, 74, 16, Color{ 145, 235, 175, 255 });
		// Строка валют (ID >= RES_CURRENCY_START)
		std::string currencyStr = "Currencies: ";
		if (player.currencies.empty())
		{
			currencyStr += "none";
		}
		else
		{
			bool firstCur = true;
			for (const auto& curKv : player.currencies)
			{
				if (!firstCur)
				{
					currencyStr += ", ";
				}
				currencyStr += "#" + std::to_string(curKv.first) + "=" + std::to_string(curKv.second);
				firstCur = false;
			}
		}
		DrawText(currencyStr.c_str(), 14, 94, 16, GOLD);
		// Слоты активок (0..9) с таймером КД
		int slotBoxSize = 44;
		int slotGap = 6;
		int slotsStartX = 14;
		int slotsStartY = screenH - slotBoxSize - 14;
		for (int s = 0; s < player.maxActiveSlots && s < 10; ++s)
		{
			int bx = slotsStartX + s * (slotBoxSize + slotGap);
			Rectangle sRect = {
				(float)bx,
				(float)slotsStartY,
				(float)slotBoxSize,
				(float)slotBoxSize
			};
			bool hasItem = (s < (int)player.activeItems.size() && player.activeItems[s].itemId != 0);
			int32_t cdTicks = hasItem ? player.activeItems[s].cooldownRemainingTicks : 0;
			Color bgCol = hasItem ? Color{ 42, 54, 76, 230 } : Color{ 26, 30, 40, 200 };
			Color borderCol = (hasItem && cdTicks == 0) ? Color{ 110, 210, 140, 255 } : Color{ 95, 110, 135, 255 };
			DrawRectangleRec(sRect, bgCol);
			DrawRectangleLinesEx(sRect, 1.5f, borderCol);
			int keyNum = (s + 1) % 10;
			DrawText(TextFormat("%d", keyNum), bx + 4, slotsStartY + 3, 12, LIGHTGRAY);
			if (hasItem)
			{
				DrawText(TextFormat("ID:%d", player.activeItems[s].itemId), bx + 4, slotsStartY + 17, 11, RAYWHITE);
				if (cdTicks > 0)
				{
					float cdSec = (float)cdTicks * TICK_DURATION;
					DrawText(TextFormat("%.1fs", cdSec), bx + 4, slotsStartY + 30, 11, Color{ 255, 130, 130, 255 });
				}
				else
				{
					DrawText("RDY", bx + 4, slotsStartY + 30, 11, Color{ 120, 240, 150, 255 });
				}
			}
		}
		DrawText("[F2] Spawn Mob/Loot  [F3] Give Item  [1-0] Active Slots", 14, slotsStartY - 20, 14, Color{ 165, 175, 195, 220 });

		// Боковая панель полученных пассивных предметов (справа у края экрана)
		DrawPlayerItemsSidebar(player, configDb, virtualMouse, screenW, screenH);

		if (isPaused)
		{
			DrawRectangle(0, 0, screenW, screenH, Color{ 8, 10, 16, 165 });

			int pauseTitleSize = screenH / 16;
			if (pauseTitleSize < 22)
			{
				pauseTitleSize = 22;
			}
			const char* pauseTitle = "PAUSED";
			int pauseTitleW = MeasureText(pauseTitle, pauseTitleSize);

			float btnW = screenW * 0.24f;
			float btnH = screenH * 0.082f;
			float btnSpacing = screenH * 0.024f;
			float totalPauseH = pauseButtons.size() * btnH + (pauseButtons.size() - 1) * btnSpacing;
			float startX = (screenW - btnW) * 0.5f;
			float startY = (screenH - totalPauseH) * 0.54f;

			DrawText(
				pauseTitle,
				(screenW - pauseTitleW) / 2,
				static_cast<int>(startY - pauseTitleSize * 1.6f),
				pauseTitleSize,
				RAYWHITE
			);

			bool pauseInteractable = !isSettingsOpen;
			for (size_t i = 0; i < pauseButtons.size(); ++i)
			{
				Rectangle btnRect = {
					startX,
					startY + i * (btnH + btnSpacing),
					btnW,
					btnH
				};
				if (UpdateAndDrawButton(pauseButtons[i], btnRect, dt, res, virtualMouse, false, pauseInteractable))
				{
					if (i == 0)
					{
						isPaused = false;
					}
					else if (i == 1)
					{
						settingsState.rebindingActionIndex = -1;
						isSettingsOpen = true;
					}
					else if (i == 2)
					{
						isPaused = false;
						isSettingsOpen = false;
						settingsState.rebindingActionIndex = -1;
						currentState = GameState::MENU;
					}
				}
			}

			if (isSettingsOpen)
			{
				DrawSettingsOverlay(
					isSettingsOpen,
					settingsState,
					keyBindings,
					settingsTabButtons,
					closeSettingsButton,
					dt,
					res,
					virtualMouse,
					screenW,
					screenH,
					false
				);
			}
		}

		DrawCustomCursor(virtualMouse, res);

		EndDrawing();
	}

	for (auto& btn : pauseButtons)
	{
		UnloadUIButton(btn);
	}
	for (auto& btn : settingsTabButtons)
	{
		UnloadUIButton(btn);
	}
	UnloadUIButton(closeSettingsButton);

	UnloadPlayer(player);
	MobSystem::ClearAllBlocks();
	MobSystem::ClearAllEntities();
	MobSystem::UnloadBiomesResources();
	MobSystem::UnloadBlocksResources();
	MobSystem::UnloadEntitiesResources();
	MobSystem::ShutdownMobSystem();
}

void RunPlaceholderState(GameState& currentState, bool& exitGame, GameState activeState, const char* title, const MenuResources& res, Vector2& virtualMouse, bool& isFullscreenMode, Rectangle& windowedBounds)
{
	while (!WindowShouldClose() && !exitGame && currentState == activeState)
	{
		HandleGlobalWindowInput(isFullscreenMode, windowedBounds);
		if (IsKeyPressed(KEY_ESCAPE))
		{
			currentState = GameState::MENU;
		}
		int screenW = GetScreenWidth();
		int screenH = GetScreenHeight();
		UpdateVirtualCursor(virtualMouse, screenW, screenH);

		BeginDrawing();
		ClearBackground(Color{ 22, 26, 36, 255 });
		int titleSize = screenH / 16;
		int hintSize = screenH / 32;
		int titleW = MeasureText(title, titleSize);
		const char* hint = "Press ESC to return to Menu";
		int hintW = MeasureText(hint, hintSize);
		DrawText(title, (screenW - titleW) / 2, screenH / 2 - titleSize, titleSize, RAYWHITE);
		DrawText(hint, (screenW - hintW) / 2, screenH / 2 + hintSize, hintSize, LIGHTGRAY);

		DrawCustomCursor(virtualMouse, res);

		EndDrawing();
	}
}

int main()
{
	SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_UNDECORATED);
	InitWindow(1280, 720, "Game");
	SetWindowMinSize(800, 600);
	SetExitKey(KEY_NULL);
	SetTargetFPS(60);

	int monitor = GetCurrentMonitor();
	int monitorW = GetMonitorWidth(monitor);
	int monitorH = GetMonitorHeight(monitor);
	SetWindowPosition(0, 0);
	SetWindowSize(monitorW, monitorH);

	bool isFullscreenMode = true;
	Rectangle windowedBounds = { 100.0f, 100.0f, 1280.0f, 720.0f };

	InitAudioDevice();
	HideCursor();

	Vector2 virtualMouse = {
		static_cast<float>(GetScreenWidth()) * 0.5f,
		static_cast<float>(GetScreenHeight()) * 0.5f
	};

	MenuResources menuRes;
	if (FileExists("assets/menu/bg.png"))
	{
		menuRes.bgTexture = LoadTexture("assets/menu/bg.png");
		menuRes.hasBg = (menuRes.bgTexture.id > 0);
	}
	if (FileExists("assets/menu/click.wav"))
	{
		menuRes.clickSound = LoadSound("assets/menu/click.wav");
		menuRes.hasClickSound = (menuRes.clickSound.frameCount > 0);
	}
	else if (FileExists("assets/menu/click.ogg"))
	{
		menuRes.clickSound = LoadSound("assets/menu/click.ogg");
		menuRes.hasClickSound = (menuRes.clickSound.frameCount > 0);
	}
	if (FileExists("assets/ui/cursor.png"))
	{
		menuRes.cursorTexture = LoadTexture("assets/ui/cursor.png");
		menuRes.hasCursorTexture = (menuRes.cursorTexture.id > 0);
	}

	FastRng globalRng;
	uint32_t initialSeed = static_cast<uint32_t>(std::time(nullptr)) ^ static_cast<uint32_t>(GetRandomValue(1, 2147483646));
	if (initialSeed == 0u)
	{
		initialSeed = 0x9E3779B9u;
	}
	globalRng.state = initialSeed;

	GameConfigDatabase configDb;
	if (!DirectoryExists("config"))
	{
		TraceLog(LOG_WARNING, "Config directory 'config/' not found. Running with empty defaults.");
	}
	else
	{
		LoadAllPlayerConfigs(configDb, "config");
	}

	KeyBindings keyBindings;
	SettingsOverlayState settingsState;
	GameState currentState = GameState::MENU;
	bool exitGame = false;
	bool isSettingsOpen = false;
	int selectedCharacterIndex = 0;

	while (!WindowShouldClose() && !exitGame)
	{
		switch (currentState)
		{
			case GameState::MENU:
				RunMenu(currentState, exitGame, isSettingsOpen, settingsState, keyBindings, configDb, selectedCharacterIndex, menuRes, virtualMouse, isFullscreenMode, windowedBounds);
				break;
			case GameState::CHARACTER_SELECT:
				RunCharacterSelect(currentState, exitGame, configDb, selectedCharacterIndex, menuRes, virtualMouse, isFullscreenMode, windowedBounds);
				break;
			case GameState::GAME:
				RunGame(currentState, exitGame, isSettingsOpen, settingsState, keyBindings, menuRes, virtualMouse, isFullscreenMode, windowedBounds, globalRng, configDb, selectedCharacterIndex);
				break;
			case GameState::CREDITS:
				RunPlaceholderState(currentState, exitGame, GameState::CREDITS, "CREDITS (PLACEHOLDER)", menuRes, virtualMouse, isFullscreenMode, windowedBounds);
				break;
			case GameState::SHOP:
				RunPlaceholderState(currentState, exitGame, GameState::SHOP, "SHOP (PLACEHOLDER)", menuRes, virtualMouse, isFullscreenMode, windowedBounds);
				break;
			case GameState::EXTRA:
				RunPlaceholderState(currentState, exitGame, GameState::EXTRA, "EXTRA (PLACEHOLDER)", menuRes, virtualMouse, isFullscreenMode, windowedBounds);
				break;
		}
	}

	if (menuRes.hasBg)
	{
		UnloadTexture(menuRes.bgTexture);
	}
	if (menuRes.hasClickSound)
	{
		UnloadSound(menuRes.clickSound);
	}
	if (menuRes.hasCursorTexture)
	{
		UnloadTexture(menuRes.cursorTexture);
	}

	UnloadAllPlayerConfigs(configDb);

	ShowCursor();
	CloseAudioDevice();
	CloseWindow();
	return 0;
}
