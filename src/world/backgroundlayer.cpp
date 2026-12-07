#include <cmath>
#include "backgroundlayer.h"
#include "textures.h"
#include "../core/mathhelper.h"
#include "room.h"

BackgroundLayer::BackgroundLayer(Room *room, const std::filesystem::path& imgPath) : GameObject(room)
{
    sf::Texture& texture = Textures::get(imgPath);
    sprite = std::make_unique<sf::Sprite>(texture);
}

void BackgroundLayer::draw(sf::RenderTarget &target, float interp)
{
    const auto textureSize = sprite->getTexture().getSize();
    const float width = static_cast<float>(textureSize.x);
    const float height = static_cast<float>(textureSize.y);
    const float camX = room->getRenderCamera(interp).x;
    const sf::View& view = target.getView();
    const float viewLeft = view.getCenter().x - view.getSize().x / 2.f;
    const float viewTop = view.getCenter().y - view.getSize().y / 2.f;
    const float viewRight = viewLeft + view.getSize().x;
    const float viewBottom = viewTop + view.getSize().y;
    const float distanceFromBottom = static_cast<float>(room->height) - viewBottom;

    // Where one copy of the image sits; repeats step from it by whole images.
    float x = offsetX + camX * parallaxX;
    float y = static_cast<float>(room->height) - height + offsetY - distanceFromBottom * parallaxY;
    if (repeatX)
        x += std::floorf((viewLeft - x) / width) * width;
    if (repeatY)
        y += std::floorf((viewTop - y) / height) * height;
    const float startX = std::floorf(x);
    const float startY = std::floorf(y);

    for (float drawY = startY; drawY < viewBottom; drawY += height)
    {
        for (float drawX = startX; drawX < viewRight; drawX += width)
        {
            sprite->setPosition({ drawX, drawY });
            target.draw(*sprite);
            if (!repeatX)
                break;
        }
        if (!repeatY)
            break;
    }
}
