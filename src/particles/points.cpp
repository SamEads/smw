#include "points.h"

#include <array>
#include <cmath>
#include <string>

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/Sprite.hpp>

#include "game.h"
#include "room.h"
#include "sound.h"
#include "textures.h"

namespace
{
    // In front of everything in the level.
    constexpr int DEPTH = -150;
    // It goes up this far at a steady pixel a tick, eases to a stop, and
    // hangs there this long before it's gone.
    constexpr float RISE = 16.0f;
    constexpr float RISE_SPEED = 1.0f;
    constexpr float EASE = 0.1f;
    constexpr int HANG_FRAMES = 20;

    const char* const DIGITS = "sprites/points_digits_strip10.png";
    constexpr int DIGIT_WIDTH = 4;
    constexpr int DIGIT_HEIGHT = 7;
    const char* const LIVES = "sprites/points_1up_strip4.png";
    constexpr int LIVES_WIDTH = 18;
    constexpr int LIVES_HEIGHT = 8;

    // Where each digit's pixels start and how many columns they take: the
    // font is proportional (the 1 is narrower than the rest).
    struct Glyph
    {
        int left = 0;
        int width = DIGIT_WIDTH;
    };

    const std::array<Glyph, 10>& glyphs()
    {
        static std::array<Glyph, 10> measured;
        static bool done = false;
        if (done)
            return measured;
        done = true;

        const sf::Image image = Textures::get(DIGITS).copyToImage();
        if (image.getSize().x < 10u * DIGIT_WIDTH || image.getSize().y < static_cast<unsigned>(DIGIT_HEIGHT))
            return measured;
        for (int digit = 0; digit < 10; ++digit)
        {
            int first = DIGIT_WIDTH;
            int last = -1;
            for (int column = 0; column < DIGIT_WIDTH; ++column)
                for (int row = 0; row < DIGIT_HEIGHT; ++row)
                    if (image.getPixel({ static_cast<unsigned>(digit * DIGIT_WIDTH + column), static_cast<unsigned>(row) }).a > 0)
                    {
                        first = std::min(first, column);
                        last = std::max(last, column);
                    }
            if (last >= first)
                measured[digit] = { first, last - first + 1 };
        }
        return measured;
    }

    // Which frame of the lives sprite shows this many.
    int livesFrame(int lives)
    {
        return lives >= 5 ? 3 : lives >= 3 ? 2 : lives == 2 ? 1 : 0;
    }
}

Points::Points(Room* room, float x, float y, int value, int lives) : GameObject(room), value(value), lives(lives)
{
    this->x = xPrevious = x;
    this->y = yPrevious = y;
    startY = y;
    depth = DEPTH;
}

void Points::step()
{
    if (y >= startY - RISE)
        vspd = -RISE_SPEED;
    else if (vspd >= 0.0f)
    {
        vspd = 0.0f;
        if (++hangFrames >= HANG_FRAMES)
            room->queueFree(this);
    }
    else
        vspd += EASE;
    y += vspd;
}

void Points::draw(sf::RenderTarget& target, float interp)
{
    const float top = std::floor(y);
    if (lives > 0)
    {
        sf::Sprite sprite(Textures::get(LIVES));
        sprite.setTextureRect({ { livesFrame(lives) * LIVES_WIDTH, 0 }, { LIVES_WIDTH, LIVES_HEIGHT } });
        sprite.setPosition({ std::floor(x - LIVES_WIDTH / 2.0f), top });
        target.draw(sprite);
        return;
    }

    const std::string text = std::to_string(value);
    int width = 0;
    for (char character : text)
        width += glyphs()[character - '0'].width;

    sf::Sprite sprite(Textures::get(DIGITS));
    float left = std::floor(x - width / 2.0f);
    for (char character : text)
    {
        const int digit = character - '0';
        const Glyph& glyph = glyphs()[digit];
        sprite.setTextureRect({ { digit * DIGIT_WIDTH + glyph.left, 0 }, { glyph.width, DIGIT_HEIGHT } });
        sprite.setPosition({ left, top });
        target.draw(sprite);
        left += static_cast<float>(glyph.width);
    }
}

namespace
{
    // The middle of the top of `from`.
    sf::Vector2f topOf(const GameObject& from)
    {
        sf::FloatRect bounds;
        if (from.getWorldBounds(bounds))
            return { bounds.getCenter().x, bounds.position.y };
        return { from.x, from.y };
    }
}

void Points::award(Room* room, const GameObject& from, int value)
{
    if (value <= 0)
        return;
    if (room->game)
        room->game->dataFor(room->game->playerCharacter).score += value;
    const sf::Vector2f at = topOf(from);
    room->create<Points>(room, at.x, at.y, value);
}

void Points::extraLife(Room* room, const GameObject& from, int lives)
{
    Sound::play("sounds/1up.wav");
    if (room->game)
        room->game->dataFor(room->game->playerCharacter).lives += lives;
    const sf::Vector2f at = topOf(from);
    room->create<Points>(room, at.x, at.y, 0, lives);
}
