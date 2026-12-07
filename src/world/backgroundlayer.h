#pragma once

#include "gameobject.h"
#include "assets.h"
#include <SFML/Graphics/Sprite.hpp>

// An image layer: a picture drawn at a depth, scrolling with parallax and
// optionally repeating. Behind the level (backgrounds) or in front of the
// player (foreground scenery) depending on its depth.
class BackgroundLayer : public GameObject
{
public:
    BackgroundLayer(Room* room, const std::filesystem::path& imgPath);

public:
    void draw(sf::RenderTarget& target, float interp) override;

public:
    // How much the image lags the camera: 0 = scrolls with the level,
    // 1 = fixed on screen, negative = faster than the level (foreground).
    float parallaxX = 0.0f;
    float parallaxY = 0.0f;
    bool repeatX = true;
    bool repeatY = false;
    // Pixels from the default placement: the image's bottom-left at the
    // level's bottom-left when the camera is there.
    float offsetX = 0.0f;
    float offsetY = 0.0f;

private:
    std::unique_ptr<sf::Sprite> sprite;
};
