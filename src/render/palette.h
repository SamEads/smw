#pragma once

#include <SFML/Graphics.hpp>

#include <array>
#include <string>
#include <vector>

// Palette swaps, SNES style: one sprite, drawn in different colours.
//
// A palette image has one palette per row and one colour per column (up to 16
// of each):
//
//   sprites/palettes/mario_small.png
//       row 0     Mario's colours, exactly as painted in his strips
//       row 1     fire
//       rows 2-9  star
//
// Drawing with row N swaps every pixel whose colour is in row 0 for the colour
// in the same column of row N. Colours that aren't in row 0 are left alone, and
// so are columns left transparent in row N. Row 0 draws the sprite as painted.
class Palette
{
public:
    static constexpr int MAX_COLOURS = 16;
    static constexpr int MAX_ROWS = 16;

    // Cached, like Textures::get. `res` is asset-relative. A missing or bad
    // file is reported once and gives a palette with only row 0 (no swaps).
    static const Palette& get(const std::string& res);
    // Forgets every palette, so changed files are read again (the editor,
    // when art changes on disk; see Textures::clear).
    static void clear();

    explicit Palette(const sf::Image& image);

    int rows() const { return static_cast<int>(colours.size()); }

    // Draws `drawable` with row `row`. Row 0, a row the palette doesn't have,
    // or no shader support: draws it unchanged.
    void draw(sf::RenderTarget& target, const sf::Drawable& drawable, int row) const;

private:
    Palette() = default;

    // colours[row][column]; alpha 0 marks an empty cell.
    std::vector<std::array<sf::Glsl::Vec4, MAX_COLOURS>> colours;
};
