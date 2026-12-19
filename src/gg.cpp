#include "gg.hpp"
#include <cmath>

namespace {
    Vector2 NormalizeSafe(Vector2 v, Vector2 fallback = { 0.0f, 0.0f }) {
        const float lenSq = v.x * v.x + v.y * v.y;
        if (lenSq <= 1e-8f) {
            return fallback;
        }
        const float invLen = 1.0f / std::sqrt(lenSq);
        return { v.x * invLen, v.y * invLen };
    }

    float ClampFloat(float value, float minVal, float maxVal) {
        if (maxVal < minVal) {
            return (minVal + maxVal) * 0.5f;
        }
        if (value < minVal) {
            return minVal;
        }
        if (value > maxVal) {
            return maxVal;
        }
        return value;
    }
}

Player InitPlayer(Vector2 startPos) {
    Player player{};
    player.position = startPos;
    player.size = 50.0f;
    player.speed = 300.0f;
    player.lookDir = { 1.0f, 0.0f };

    const char* bodyPath = "assets/player/body.png";
    if (FileExists(bodyPath)) {
        player.bodyTexture = LoadTexture(bodyPath);
        player.hasBodyTexture = (player.bodyTexture.id > 0);
    }

    const char* eyePath = "assets/player/eye.png";
    if (FileExists(eyePath)) {
        player.eyeTexture = LoadTexture(eyePath);
        player.hasEyeTexture = (player.eyeTexture.id > 0);
    }

    return player;
}

void UnloadPlayer(Player& player) {
    if (player.hasBodyTexture) {
        UnloadTexture(player.bodyTexture);
        player.bodyTexture = { 0 };
        player.hasBodyTexture = false;
    }

    if (player.hasEyeTexture) {
        UnloadTexture(player.eyeTexture);
        player.eyeTexture = { 0 };
        player.hasEyeTexture = false;
    }
}

void UpdatePlayer(Player& player, const PlayerInputState& input, Vector2 virtualCursorPos, float dt, int screenWidth, int screenHeight) {
    // 1. Расчёт вектора движения без привязки к конкретным клавишам
    Vector2 moveDir = { 0.0f, 0.0f };
    if (input.moveUp) {
        moveDir.y -= 1.0f;
    }
    if (input.moveDown) {
        moveDir.y += 1.0f;
    }
    if (input.moveLeft) {
        moveDir.x -= 1.0f;
    }
    if (input.moveRight) {
        moveDir.x += 1.0f;
    }

    moveDir = NormalizeSafe(moveDir, { 0.0f, 0.0f });

    player.position.x += moveDir.x * player.speed * dt;
    player.position.y += moveDir.y * player.speed * dt;

    // 2. Ограничение границами экрана (с учётом половины размера квадрата)
    const float halfSize = player.size * 0.5f;
    player.position.x = ClampFloat(player.position.x, halfSize, static_cast<float>(screenWidth) - halfSize);
    player.position.y = ClampFloat(player.position.y, halfSize, static_cast<float>(screenHeight) - halfSize);

    // 3. Расчёт нормализованного вектора взгляда на виртуальный курсор
    const Vector2 toCursor = {
        virtualCursorPos.x - player.position.x,
        virtualCursorPos.y - player.position.y
    };
    player.lookDir = NormalizeSafe(toCursor, player.lookDir);
}

void DrawPlayer(const Player& player) {
    const float halfSize = player.size * 0.5f;
    const Rectangle destRect = {
        player.position.x,
        player.position.y,
        player.size,
        player.size
    };
    const Vector2 origin = { halfSize, halfSize };

    // Отрисовка тела персонажа (текстура или программная заглушка)
    if (player.hasBodyTexture) {
        const Rectangle srcRect = {
            0.0f,
            0.0f,
            static_cast<float>(player.bodyTexture.width),
            static_cast<float>(player.bodyTexture.height)
        };
        DrawTexturePro(player.bodyTexture, srcRect, destRect, origin, 0.0f, WHITE);
    } else {
        DrawRectanglePro(destRect, origin, 0.0f, SKYBLUE);
        const Rectangle outlineRect = {
            player.position.x - halfSize,
            player.position.y - halfSize,
            player.size,
            player.size
        };
        DrawRectangleLinesEx(outlineRect, 2.0f, DARKBLUE);
    }

    // Расчёт позиции индикатора взгляда внутри квадрата
    const float eyeRadius = player.size * 0.14f;
    const float eyeOffset = halfSize - eyeRadius - 4.0f;
    const Vector2 eyeCenter = {
        player.position.x + player.lookDir.x * eyeOffset,
        player.position.y + player.lookDir.y * eyeOffset
    };

    // Отрисовка индикатора взгляда (текстура или кружок-заглушка)
    if (player.hasEyeTexture) {
        const float eyeDiameter = eyeRadius * 2.0f;
        const Rectangle eyeSrc = {
            0.0f,
            0.0f,
            static_cast<float>(player.eyeTexture.width),
            static_cast<float>(player.eyeTexture.height)
        };
        const Rectangle eyeDest = {
            eyeCenter.x,
            eyeCenter.y,
            eyeDiameter,
            eyeDiameter
        };
        const Vector2 eyeOrigin = { eyeRadius, eyeRadius };
        const float angleDeg = std::atan2(player.lookDir.y, player.lookDir.x) * RAD2DEG;
        DrawTexturePro(player.eyeTexture, eyeSrc, eyeDest, eyeOrigin, angleDeg, WHITE);
    } else {
        DrawCircleV(eyeCenter, eyeRadius, YELLOW);
        DrawCircleLines(static_cast<int>(eyeCenter.x), static_cast<int>(eyeCenter.y), eyeRadius, BLACK);
    }
}
