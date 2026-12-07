#pragma once

#include <SFML/Graphics.hpp>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>

class Palette;

// A sprite is one or more animations, each stored as a horizontal strip PNG
// (GameMaker style). "_stripN" at the end of the file name gives the frame
// count: frames are equal-width, left to right. No suffix means one frame.
//
//   sprites/smoke_small_strip3.png      load("sprites/smoke_small")
//       a single-animation sprite.
//   sprites/mario_small/idle.png        load("sprites/mario_small")
//   sprites/mario_small/walk_strip2.png play("walk")
//       a folder: one animation per file, named after the file.
//
// Origins are set in code with setOrigin().
class Sprite
{
private:
	struct Animation
	{
		std::string texture; // asset path, for Textures::get
		int frameCount = 1;
		int frameWidth = 0;
		int frameHeight = 0;
	};

	struct Definition
	{
		std::unordered_map<std::string, Animation> animations;
		std::string defaultAnimation;
	};

	// Every sprite loaded so far, by path.
	static std::unordered_map<std::string, std::shared_ptr<const Definition>>& definitions();

	std::shared_ptr<const Definition> definition;
	std::unique_ptr<sf::Sprite> sprite;
	const Animation* current = nullptr;
	sf::Vector2f origin;

public:
	float frame = 0.0f;
	bool flipX = false;
	bool flipY = false;
	// Optional palette swap (see palette.h): the palette, and the row to draw
	// with. Row 0 draws the sprite as painted.
	const Palette* palette = nullptr;
	int paletteRow = 0;
	// Frame size of the current animation.
	float width = 0.0f, height = 0.0f;

public:
	// `path` is asset-relative and has no extension or strip suffix:
	// a folder of animation strips, or the base name of a single strip.
	void load(const std::filesystem::path& path);
	// Forgets which strips make up each sprite, so folders are read again
	// (the editor, when art changes on disk; see Textures::clear).
	static void forgetAll();
	void draw(sf::RenderTarget& target, float x, float y);
	// Switches animation; `frame` keeps counting. Unknown names are ignored.
	void play(const std::string& anim);
	void setOrigin(float x, float y);
	sf::Vector2f getOrigin() const { return origin; }
	// Whether play(anim) would find the animation.
	bool has(const std::string& anim) const;
	int getFrameCount();
};
