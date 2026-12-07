#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "sprite.h"
#include "assets.h"
#include "palette.h"
#include "textures.h"

namespace
{
    // "walk_strip2" -> ("walk", 2); "idle" -> ("idle", 1).
    std::pair<std::string, int> parseStripName(const std::string& stem)
    {
        const std::string marker = "_strip";
        size_t at = stem.rfind(marker);
        if (at != std::string::npos && at + marker.size() < stem.size())
        {
            std::string digits = stem.substr(at + marker.size());
            if (std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; }))
                return { stem.substr(0, at), std::max(1, std::stoi(digits)) };
        }
        return { stem, 1 };
    }
}

std::unordered_map<std::string, std::shared_ptr<const Sprite::Definition>>& Sprite::definitions()
{
    static std::unordered_map<std::string, std::shared_ptr<const Definition>> loaded;
    return loaded;
}

void Sprite::forgetAll()
{
    definitions().clear();
}

void Sprite::load(const std::filesystem::path& path)
{
    auto& definitions = Sprite::definitions();

    const std::string key = path.lexically_normal().generic_string();
    auto found = definitions.find(key);
    if (found == definitions.end())
    {
        auto parsed = std::make_shared<Definition>();
        // Asset-relative paths of the strips that make up this sprite.
        std::vector<std::filesystem::path> strips;

        const std::filesystem::path onDisk = GetAssetDirectory(path);
        if (std::filesystem::is_directory(onDisk))
        {
            for (const auto& entry : std::filesystem::directory_iterator(onDisk))
            {
                if (entry.is_regular_file() && entry.path().extension() == ".png")
                    strips.push_back(path / entry.path().filename());
            }
        }
        else
        {
            const std::string base = path.filename().generic_string();
            for (const auto& entry : std::filesystem::directory_iterator(onDisk.parent_path()))
            {
                if (!entry.is_regular_file() || entry.path().extension() != ".png")
                    continue;
                if (parseStripName(entry.path().stem().generic_string()).first == base)
                    strips.push_back(path.parent_path() / entry.path().filename());
            }
            if (strips.size() > 1)
                throw std::runtime_error("Sprite '" + key + "': more than one strip named '" + base + "'");
        }

        if (strips.empty())
            throw std::runtime_error("Sprite '" + key + "': no PNG strips found");

        std::sort(strips.begin(), strips.end());
        bool folder = std::filesystem::is_directory(onDisk);
        for (const auto& strip : strips)
        {
            auto [name, frameCount] = parseStripName(strip.stem().generic_string());
            Animation animation;
            animation.texture = strip.generic_string();
            animation.frameCount = frameCount;

            sf::Vector2u size = Textures::get(animation.texture).getSize();
            if (size.x % frameCount != 0)
                std::cerr << "Sprite: " << animation.texture << " is " << size.x << "px wide, which doesn't split into "
                          << frameCount << " equal frames\n";
            animation.frameWidth = static_cast<int>(size.x) / frameCount;
            animation.frameHeight = static_cast<int>(size.y);

            std::string animationName = folder ? name : "";
            if (parsed->animations.count(animationName))
                throw std::runtime_error("Sprite '" + key + "': two strips for animation '" + animationName + "'");
            if (parsed->animations.empty())
                parsed->defaultAnimation = animationName;
            parsed->animations.emplace(animationName, animation);
        }

        found = definitions.emplace(key, std::move(parsed)).first;
    }

    definition = found->second;
    current = &definition->animations.at(definition->defaultAnimation);
    sprite = std::make_unique<sf::Sprite>(Textures::get(current->texture));
    frame = 0.0f;
    width = static_cast<float>(current->frameWidth);
    height = static_cast<float>(current->frameHeight);
}

void Sprite::draw(sf::RenderTarget& target, float x, float y)
{
    if (!sprite || !current) return;

    int index = static_cast<int>(std::fmod(frame, static_cast<float>(current->frameCount)));
    sprite->setTexture(Textures::get(current->texture));
    sprite->setTextureRect({ { index * current->frameWidth, 0 }, { current->frameWidth, current->frameHeight } });
    sprite->setPosition({ x, y });
    sprite->setOrigin(origin);
    sprite->setScale({ (flipX) ? -1.0f : 1.0f, (flipY) ? -1.0f : 1.0f });
    if (palette)
        palette->draw(target, *sprite, paletteRow);
    else
        target.draw(*sprite);
}

void Sprite::play(const std::string& anim)
{
    if (!definition) return;

    auto found = definition->animations.find(anim);
    if (found == definition->animations.end())
    {
        static std::unordered_set<std::string> warned;
        if (warned.insert(anim).second)
            std::cerr << "Sprite: no animation '" << anim << "'\n";
        return;
    }
    current = &found->second;
    width = static_cast<float>(current->frameWidth);
    height = static_cast<float>(current->frameHeight);
}

bool Sprite::has(const std::string& anim) const
{
    return definition && definition->animations.count(anim) > 0;
}

void Sprite::setOrigin(float x, float y)
{
    origin.x = x;
    origin.y = y;
}

int Sprite::getFrameCount()
{
    return current ? current->frameCount : 0;
}
