#include "palette.h"
#include "assets.h"

#include <algorithm>
#include <iostream>
#include <memory>
#include <unordered_map>

namespace
{
    // GLSL 1.10, the dialect of SFML's default context. `from` is row 0 and
    // `to` the row being drawn; an entry with alpha 0 is an empty cell.
    // Multiplying by gl_Color keeps sf::Sprite::setColor working.
    const char* const FRAGMENT_SHADER = R"(
uniform sampler2D texture;
uniform vec4 from[16];
uniform vec4 to[16];

void main()
{
    vec4 pixel = texture2D(texture, gl_TexCoord[0].xy);
    vec4 colour = pixel;
    if (pixel.a > 0.0)
    {
        for (int i = 0; i < 16; ++i)
        {
            if (from[i].a > 0.0 && all(lessThan(abs(pixel.rgb - from[i].rgb), vec3(0.5 / 255.0))))
            {
                if (to[i].a > 0.0)
                    colour = vec4(to[i].rgb, pixel.a);
                break;
            }
        }
    }
    gl_FragColor = colour * gl_Color;
}
)";

    // Loaded on first use; nullptr if this machine can't run shaders.
    sf::Shader* shader()
    {
        static std::unique_ptr<sf::Shader> instance;
        static bool tried = false;
        if (!tried)
        {
            tried = true;
            auto loaded = std::make_unique<sf::Shader>();
            if (!sf::Shader::isAvailable())
                std::cerr << "Palette: shaders aren't available, palettes are off\n";
            else if (!loaded->loadFromMemory(FRAGMENT_SHADER, sf::Shader::Type::Fragment))
                std::cerr << "Palette: the palette shader didn't compile, palettes are off\n";
            else
            {
                loaded->setUniform("texture", sf::Shader::CurrentTexture);
                instance = std::move(loaded);
            }
        }
        return instance.get();
    }
}

namespace
{
    std::unordered_map<std::string, std::unique_ptr<Palette>>& loadedPalettes()
    {
        static std::unordered_map<std::string, std::unique_ptr<Palette>> palettes;
        return palettes;
    }
}

void Palette::clear()
{
    loadedPalettes().clear();
}

const Palette& Palette::get(const std::string& res)
{
    auto& palettes = loadedPalettes();

    auto it = palettes.find(res);
    if (it != palettes.end())
        return *it->second;

    std::unique_ptr<Palette> palette;
    try
    {
        palette = std::make_unique<Palette>(sf::Image(GetAssetDirectory(res)));
    }
    catch (const std::exception& error)
    {
        std::cerr << "Palette: can't load " << res << " (" << error.what() << "), drawing without it\n";
        palette.reset(new Palette());
    }
    return *(palettes[res] = std::move(palette));
}

Palette::Palette(const sf::Image& image)
{
    const sf::Vector2u size = image.getSize();
    if (size.x > MAX_COLOURS || size.y > MAX_ROWS)
        std::cerr << "Palette: image is " << size.x << "x" << size.y << ", only the first " << MAX_COLOURS
                  << " colours and " << MAX_ROWS << " rows are used\n";

    const unsigned width = std::min(size.x, static_cast<unsigned>(MAX_COLOURS));
    const unsigned height = std::min(size.y, static_cast<unsigned>(MAX_ROWS));
    for (unsigned y = 0; y < height; ++y)
    {
        std::array<sf::Glsl::Vec4, MAX_COLOURS> row{};
        for (unsigned x = 0; x < width; ++x)
            row[x] = sf::Glsl::Vec4(image.getPixel({ x, y }));
        colours.push_back(row);
    }
}

void Palette::draw(sf::RenderTarget& target, const sf::Drawable& drawable, int row) const
{
    sf::Shader* paletteShader = row > 0 && row < rows() ? shader() : nullptr;
    if (!paletteShader)
    {
        target.draw(drawable);
        return;
    }

    // One shader serves every palette, so the rows go in right before the draw.
    paletteShader->setUniformArray("from", colours[0].data(), MAX_COLOURS);
    paletteShader->setUniformArray("to", colours[row].data(), MAX_COLOURS);
    target.draw(drawable, paletteShader);
}
