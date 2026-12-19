#pragma once

#include "raylib.h"

struct PlayerInputState {
    bool moveUp = false;
    bool moveDown = false;
    bool moveLeft = false;
    bool moveRight = false;
};

struct Player {
    Vector2 position = { 0.0f, 0.0f }; // Центр квадрата персонажа
    float size = 50.0f;                // Длина стороны квадрата
    float speed = 300.0f;              // Скорость перемещения (пикселей/сек)
    Vector2 lookDir = { 1.0f, 0.0f };  // Нормализованный вектор взгляда на курсор

    Texture2D bodyTexture = { 0 };
    Texture2D eyeTexture = { 0 };
    bool hasBodyTexture = false;
    bool hasEyeTexture = false;
};

// Инициализация персонажа и загрузка текстур (или активация заглушек)
Player InitPlayer(Vector2 startPos);

// Выгрузка загруженных текстур персонажа
void UnloadPlayer(Player& player);

// Обновление позиции, ограничение границами экрана и расчёт направления на курсор
void UpdatePlayer(Player& player, const PlayerInputState& input, Vector2 virtualCursorPos, float dt, int screenWidth, int screenHeight);

// Отрисовка персонажа и индикатора направления взгляда
void DrawPlayer(const Player& player);
