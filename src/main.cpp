#include <SFML/Graphics.hpp>
#include <cmath>

#include "level.h"
#include "player.h"
#include "project.h"
#include "filewatcher.h"
#include "enums.h"
#include "assets.h"
#include "keys.h"
#include "font.h"
#include "game.h"
#include "core/mathhelper.h"
#include "render/textures.h"
#include "sound.h"
#include <iostream>
#include <memory>
#include <optional>
#include <string>

namespace
{
	// "test" or "test.json" -> assets/levels/test.json; anything with a slash is a path.
	std::filesystem::path levelArgument(const std::string& argument)
	{
		std::filesystem::path path(argument);
		if (argument.find('/') != std::string::npos || argument.find('\\') != std::string::npos)
			return path;
		if (path.extension() != ".json")
			path += ".json";
		return GetAssetDirectory("levels") / path;
	}
}

// Usage: smw [level] [--at X Y] [--mute] [--check]
//   level      a level name (assets/levels/<name>.json) or a path; default "test"
//   --at X Y   start the player at (X, Y) instead of the level's player_start
//   --mute     no music or sound
//   --check    load the level, print any problem, exit 0 if it loaded (no window)
int main(int argc, char** argv)
{
	std::filesystem::path levelPath = GetAssetDirectory("levels/test.json");
	std::optional<sf::Vector2f> startAt;
	bool checkOnly = false;
	bool mute = false;
	for (int i = 1; i < argc; ++i)
	{
		const std::string argument = argv[i];
		if (argument == "--check")
			checkOnly = true;
		else if (argument == "--mute")
			mute = true;
		else if (argument == "--at" && i + 2 < argc)
		{
			startAt = sf::Vector2f(std::stof(argv[i + 1]), std::stof(argv[i + 2]));
			i += 2;
		}
		else if (argument.rfind("-", 0) == 0)
		{
			std::cerr << "usage: smw [level] [--at X Y] [--mute] [--check]\n";
			return argument == "-h" || argument == "--help" ? 0 : 2;
		}
		else
			levelPath = levelArgument(argument);
	}

	if (checkOnly)
	{
		try
		{
			Game game;
			Level level(levelPath, &game);
			std::cout << "OK: " << levelPath.string() << "\n";
			return 0;
		}
		catch (const std::exception& error)
		{
			std::cerr << error.what() << "\n";
			return 1;
		}
	}

	Game game;
	game.timer.setTickRate(60);
	std::unique_ptr<Level> level;
	try
	{
		level = std::make_unique<Level>(levelPath, &game);
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << "\n";
		return 1;
	}

	// bool _soundInitResult = sf::PlaybackDevice::setDeviceToDefault();
	sf::RenderWindow window(sf::VideoMode({ 256 * 4, 224 * 4 }), "SUPER FUCKING MARIO WORLD!!!!!!!!!!!!! TRANSGENDER");
	window.setVerticalSyncEnabled(true);

	sf::RenderTexture t({ GAME_WIDTH, GAME_HEIGHT });

	if (startAt)
	{
		level->player->x = level->player->xPrevious = startAt->x;
		level->player->y = level->player->yPrevious = startAt->y;
	}

	// Hot reload: saving the level (or project.json) swaps in the new level
	// with the player and camera where they were. A file that fails to load
	// leaves the current level running.
	FileWatcher watcher;
	watcher.watch(levelPath);
	watcher.watch(GetAssetDirectory("project.json"));

	Font::SMALL.initialize("sprites/hud/small_font.png", 8, 8,
	{
		{ 'A', 0 },  { 'B',  1 }, { 'C',  2 },
		{ 'D', 3 },  { 'E',  4 }, { 'F',  5 },
		{ 'G', 6 },  { 'H',  7 }, { 'I',  8 },
		{ 'J', 9 },  { 'K', 10 }, { 'L', 11 },
		{ 'M', 12 }, { 'N', 13 }, { 'O', 14 },
		{ 'P', 15 }, { 'Q', 16 }, { 'R', 17 },
		{ 'S', 18 }, { 'T', 19 }, { 'U', 20 },
		{ 'V', 21 }, { 'W', 22 }, { 'X', 23 },
		{ 'Y', 24 }, { 'Z', 25 }, { '0', 26 },
		{ '1', 27 }, { '2', 28 }, { '3', 29 },
		{ '4', 30 }, { '5', 31 }, { '6', 32 },
		{ '7', 33 }, { '8', 34 }, { '9', 35 },
		{ '.', 36 }, { ',', 37 }, { '-', 38 },
		{ '!', 39 }, { '=', 40 }, { ':', 41 },
		{ '\'', 42 },{ '\"',43 },{ 'x', 44 },
	});
	Font::POINTS.initialize("sprites/hud/points_font.png", 8, 16,
	{
		{ '0', 0 }, { '1', 1 }, { '2', 2 },
		{ '3', 3 }, { '4', 4 }, { '5', 5 },
		{ '6', 6 }, { '7', 7 }, { '8', 8 },
		{ '9', 9 },
	});

	Sound::setMuted(mute);
	game.music.setMuted(mute);
	while (window.isOpen())
	{
		while (const std::optional event = window.pollEvent())
		{
			if (event->is<sf::Event::Closed>())
				window.close();
		}

		if (watcher.changed())
		{
			try
			{
				Project::reload();
				auto reloaded = std::make_unique<Level>(levelPath, &game);
				reloaded->carryOverFrom(*level);
				level = std::move(reloaded);
				std::cout << "Reloaded " << levelPath.string() << "\n";
			}
			catch (const std::exception& error)
			{
				std::cerr << "Reload failed, keeping the current level: " << error.what() << "\n";
			}
		}

		game.timer.update();
        
        const int ticks = game.timer.getTickCount();
		for (int i = 0; i < ticks; ++i)
		{
			Keys::update(window.hasFocus());
			level->step();
			// Through a pipe or door into another area: from here on that's
			// the level that plays, and reloads when its file is saved.
			if (Level::followWarp(level))
			{
				levelPath = level->path;
				watcher.watch(levelPath);
			}
			game.music.update(level->music, level->hurried());
		}

        float interp = game.timer.getAlpha();

		t.clear();
		level->draw(t, interp);
		t.display();

		const auto windowSize = window.getSize();
        sf::View view(sf::FloatRect{ { 0, 0 }, { (float)windowSize.x, (float)windowSize.y } });
        view.setCenter({ windowSize.x / 2.0f, windowSize.y / 2.0f });
        window.setView(view);

		window.clear();
		sf::Sprite bg(Textures::get("bg/map.png"));
		sf::Sprite ss(t.getTexture());
		auto rtSize = t.getSize();
		float gameScaleX = windowSize.x / (float)GAME_WIDTH;
		float gameScaleY = windowSize.y / (float)GAME_HEIGHT;
		float gameScaleMin = std::min(gameScaleX, gameScaleY);
		float flooredGameScaleMin = std::floorf(gameScaleMin);
		if (flooredGameScaleMin != 0.0f)
			gameScaleMin = flooredGameScaleMin;
		float myRelationX =  rtSize.x / (float)GAME_WIDTH;
		float myRelationY = rtSize.y / (float)GAME_HEIGHT;
		bg.setScale({ gameScaleMin, gameScaleMin });
		auto bgSize = bg.getTexture().getSize();
		float repeatX = MathHelper::max(1.0f, std::ceilf(windowSize.x / (gameScaleMin * (float)bgSize.x)));
		float repeatY = MathHelper::max(1.0f, std::ceilf(windowSize.y / (gameScaleMin * (float)bgSize.y)));
		for (int i = 0; i < repeatX; ++i)
		{
			for (int j = 0; j < repeatY; ++j)
			{
				bg.setPosition({ i * bgSize.x * gameScaleMin, j * bgSize.y * gameScaleMin });
				window.draw(bg);
			}
		}
		ss.setScale({ gameScaleMin / myRelationX, gameScaleMin / myRelationY });
		ss.setOrigin({ (float)rtSize.x / 2.0f, (float)rtSize.y / 2.0f });
		ss.setPosition({ std::floorf(windowSize.x / 2.0f), std::floorf(windowSize.y / 2.0f) });
		float borderSize = std::floorf(gameScaleMin) * 2.0f;
		sf::RectangleShape rs({ rtSize.x * ss.getScale().x + borderSize, rtSize.y * ss.getScale().y + borderSize });
		rs.setFillColor({ sf::Color::Black });
		rs.setPosition({ ss.getPosition().x - rs.getSize().x / 2.0f, ss.getPosition().y - rs.getSize().y / 2.0f });
		sf::Color downColor(168, 152, 120);
		float dropShadowSize = std::floorf(gameScaleMin) * 8.0f;
		for (int i = 0; i < 3; ++i)
		{
			float dropShadowInner = std::floorf(gameScaleMin) * i * 2.0f;
			sf::RectangleShape dropShadow({ rtSize.x * ss.getScale().x - dropShadowInner, rtSize.y * ss.getScale().y - dropShadowInner });
			dropShadow.setFillColor({ downColor });
			dropShadow.setPosition({ ss.getPosition().x - dropShadow.getSize().x / 2.0f + dropShadowSize, ss.getPosition().y - dropShadow.getSize().y / 2.0f + dropShadowSize });
			window.draw(dropShadow);
			downColor.r -= 24;
			downColor.g -= 24;
			downColor.b -= 24;
		}
		window.draw(rs);
		window.draw(ss);
		window.display();
	}
}
