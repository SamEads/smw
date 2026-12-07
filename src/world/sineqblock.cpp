#include "sineqblock.h"

#include <cmath>

#include <SFML/Graphics/CircleShape.hpp>

namespace
{
    constexpr float ORBIT_RADIUS = 32.0f;
    constexpr float ANGULAR_SPEED = 0.02f; // radians per frame
}

SineQBlock::SineQBlock(Room* room, float x, float y) : QBlock(room, x, y),
    originX(x), originY(y)
{
}

void SineQBlock::drawInEditor(sf::RenderTarget& target)
{
    // (The block's middle goes round a point one radius above where it starts.)
    sf::CircleShape orbit(ORBIT_RADIUS, 48);
    orbit.setOrigin({ ORBIT_RADIUS, ORBIT_RADIUS });
    orbit.setPosition({ originX + width / 2.0f, originY - ORBIT_RADIUS + height / 2.0f });
    orbit.setFillColor(sf::Color::Transparent);
    orbit.setOutlineThickness(1.0f);
    orbit.setOutlineColor(sf::Color(255, 255, 255, 150));
    target.draw(orbit);
    draw(target, 1.0f);
}

void SineQBlock::postStep()
{
    angle += ANGULAR_SPEED;

    moveTo(originX + std::sin(angle) * ORBIT_RADIUS,
        originY + std::cos(angle) * ORBIT_RADIUS - ORBIT_RADIUS);

    QBlock::step();
}
