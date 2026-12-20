#include "raylib.h"
#include "gg.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

enum class GameState {
	MENU,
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

void DrawSettingsOverlay(
	bool& isSettingsOpen,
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
	if (handleEscape && IsKeyPressed(KEY_ESCAPE))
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

	int titleSize = static_cast<int>(panelH * 0.065f);
	if (titleSize < 18)
	{
		titleSize = 18;
	}
	const char* headerText = "Settings";
	int headerW = MeasureText(headerText, titleSize);
	DrawText(
		headerText,
		static_cast<int>(panelRect.x + (panelRect.width - headerW) * 0.5f),
		static_cast<int>(panelRect.y + panelH * 0.05f),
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
	if (UpdateAndDrawButton(closeSettingsButton, closeRect, dt, res, virtualMouse, true, true))
	{
		isSettingsOpen = false;
	}

	// 3 раздела-пустышки: Управление, Звук, Графика
	float tabW = panelW * 0.26f;
	float tabH = panelH * 0.09f;
	float tabSpacing = panelW * 0.035f;
	float totalTabsW = settingsTabButtons.size() * tabW + (settingsTabButtons.size() - 1) * tabSpacing;
	float tabsStartX = panelRect.x + (panelRect.width - totalTabsW) * 0.5f;
	float tabsStartY = panelRect.y + panelH * 0.18f;

	for (size_t i = 0; i < settingsTabButtons.size(); ++i)
	{
		Rectangle tabRect = {
			tabsStartX + i * (tabW + tabSpacing),
			tabsStartY,
			tabW,
			tabH
		};
		if (UpdateAndDrawButton(settingsTabButtons[i], tabRect, dt, res, virtualMouse, false, true))
		{
			TraceLog(LOG_INFO, "Settings category clicked: %s", settingsTabButtons[i].label.c_str());
		}
	}
}

void RunMenu(
	GameState& currentState,
	bool& exitGame,
	bool& isSettingsOpen,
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
					currentState = GameState::GAME;
				} else if (i == 1) {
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

void RunGame(
	GameState& currentState,
	bool& exitGame,
	bool& isSettingsOpen,
	const KeyBindings& keyBindings,
	const MenuResources& res,
	Vector2& virtualMouse,
	bool& isFullscreenMode,
	Rectangle& windowedBounds,
	FastRng& globalRng
)
{
	(void)globalRng;

	constexpr float TICK_DURATION = PLAYER_TICK_DT;
	uint64_t currentTick = 0;
	float tickAccumulator = 0.0f;

	int initW = GetScreenWidth();
	int initH = GetScreenHeight();
	Player player = InitPlayer({ initW * 0.5f, initH * 0.5f });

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
				isSettingsOpen = false;
			}
			else
			{
				isPaused = !isPaused;
			}
		}

		if (!isPaused)
		{
			tickAccumulator += dt;

			PlayerInputState inputState;
			inputState.moveUp = IsActionDown(keyBindings, GameAction::MOVE_UP);
			inputState.moveDown = IsActionDown(keyBindings, GameAction::MOVE_DOWN);
			inputState.moveLeft = IsActionDown(keyBindings, GameAction::MOVE_LEFT);
			inputState.moveRight = IsActionDown(keyBindings, GameAction::MOVE_RIGHT);

			while (tickAccumulator >= TICK_DURATION)
			{
				UpdatePlayerTick(player, inputState, virtualMouse, screenW, screenH);
				tickAccumulator -= TICK_DURATION;
				currentTick++;
			}
		}

		BeginDrawing();
		ClearBackground(Color{ 24, 28, 36, 255 });

		// Фоновая сетка игровой арены
		int gridStep = 64;
		Color arenaGridCol = { 255, 255, 255, 12 };
		for (int x = 0; x < screenW; x += gridStep)
		{
			DrawLine(x, 0, x, screenH, arenaGridCol);
		}
		for (int y = 0; y < screenH; y += gridStep)
		{
			DrawLine(0, y, screenW, y, arenaGridCol);
		}

		DrawPlayer(player);

		// Отладочный HUD (левый верхний угол)
		DrawFPS(14, 12);
		const char* debugHudText = TextFormat(
			"HP: %.2f / %.2f | Speed: %.1f | Tick: %llu",
			FixedToFloat(player.currentHp),
			FixedToFloat(player.currentStats.maxHp),
			FixedToFloat(player.currentStats.moveSpeed),
			static_cast<unsigned long long>(currentTick)
		);
		DrawText(debugHudText, 14, 36, 18, RAYWHITE);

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
						isSettingsOpen = true;
					}
					else if (i == 2)
					{
						isPaused = false;
						isSettingsOpen = false;
						currentState = GameState::MENU;
					}
				}
			}

			if (isSettingsOpen)
			{
				DrawSettingsOverlay(
					isSettingsOpen,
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

	KeyBindings keyBindings;
	GameState currentState = GameState::MENU;
	bool exitGame = false;
	bool isSettingsOpen = false;

	while (!WindowShouldClose() && !exitGame)
	{
		switch (currentState)
		{
			case GameState::MENU:
				RunMenu(currentState, exitGame, isSettingsOpen, menuRes, virtualMouse, isFullscreenMode, windowedBounds);
				break;
			case GameState::GAME:
				RunGame(currentState, exitGame, isSettingsOpen, keyBindings, menuRes, virtualMouse, isFullscreenMode, windowedBounds, globalRng);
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

	ShowCursor();
	CloseAudioDevice();
	CloseWindow();
	return 0;
}
