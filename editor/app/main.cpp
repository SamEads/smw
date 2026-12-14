// The level editor as an application: the web UI in editor/, served by a
// small local server built on the game's own code, in a window of its own.
//
//   smw_editor                  opens the editor in its own window
//   smw_editor --browser        serves it and opens it in the web browser
//   smw_editor --port 9000 --serve    only serves it, on that port
//
// It lives next to the game in build/bin and uses the same assets/ folder.
// The server only listens on 127.0.0.1.

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <httplib.h>
#include <json.hpp>

#ifdef _WIN32
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <SFML/Graphics.hpp>

#include "game.h"
#include "level.h"
#include "objects.h"
#include "palette.h"
#include "player.h"
#include "project.h"
#include "sprite.h"
#include "textures.h"

#ifdef SMW_EDITOR_CHROMIUM
#include "chromium.h"
#endif

#ifdef SMW_EDITOR_WINDOW
#include "webview/webview.h"
#endif

namespace fs = std::filesystem;
using nlohmann::json;

namespace
{
    // Everything is relative to the folder the application is in (build/bin),
    // which is made the working directory, as it is for the game.
    const fs::path EDITOR = "editor";
    const fs::path ASSETS = "assets";
    const fs::path LEVELS = ASSETS / "levels";
    const fs::path PROJECT = ASSETS / "project.json";
#ifdef _WIN32
    const fs::path GAME = "smw.exe";
#else
    const fs::path GAME = "smw";
#endif
    const std::regex LEVEL_NAME("^[A-Za-z0-9_\\-]+$");

    fs::path applicationFolder(const char* argv0)
    {
        std::error_code error;
#ifdef __linux__
        const fs::path self = fs::read_symlink("/proc/self/exe", error);
        if (!error)
            return self.parent_path();
#endif
        const fs::path given = fs::absolute(argv0, error);
        return error ? fs::current_path() : given.parent_path();
    }

    const char* contentType(const fs::path& path)
    {
        const std::string ext = path.extension().string();
        if (ext == ".html") return "text/html; charset=utf-8";
        if (ext == ".js") return "text/javascript; charset=utf-8";
        if (ext == ".css") return "text/css; charset=utf-8";
        if (ext == ".json") return "application/json";
        if (ext == ".png") return "image/png";
        if (ext == ".svg") return "image/svg+xml";
        if (ext == ".ogg") return "audio/ogg";
        if (ext == ".wav") return "audio/wav";
        return "application/octet-stream";
    }

    // base/relative, or nothing if that would be outside base.
    std::optional<fs::path> inside(const fs::path& base, const std::string& relative)
    {
        std::error_code error;
        const fs::path root = fs::weakly_canonical(base, error);
        const fs::path path = fs::weakly_canonical(base / fs::path(relative).relative_path(), error);
        if (error)
            return std::nullopt;
        const fs::path rest = path.lexically_relative(root);
        if (rest.empty() || *rest.begin() == "..")
            return std::nullopt;
        return path;
    }

    void sendJson(httplib::Response& response, const json& value, int status = 200)
    {
        response.status = status;
        response.set_header("Cache-Control", "no-store");
        response.set_content(value.dump(), "application/json");
    }

    void sendError(httplib::Response& response, int status, const std::string& message)
    {
        sendJson(response, { { "error", message } }, status);
    }

    void sendFile(httplib::Response& response, const std::optional<fs::path>& path)
    {
        std::ifstream input;
        if (path && fs::is_regular_file(*path))
            input.open(*path, std::ios::binary);
        if (!input.is_open())
            return sendError(response, 404, "not found");
        std::ostringstream data;
        data << input.rdbuf();
        response.set_header("Cache-Control", "no-store");
        response.set_content(data.str(), contentType(*path));
    }

    // Writes a temporary file and renames it over the target, so the game's
    // hot reload never reads a half-written file.
    void writeAtomically(const fs::path& path, const std::string& text)
    {
        fs::create_directories(path.parent_path());
        const fs::path temporary = path.parent_path() / ("." + path.filename().string() + ".tmp");
        {
            std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
            output << text;
            if (!output.flush())
            {
                std::error_code ignored;
                fs::remove(temporary, ignored);
                throw std::runtime_error("can't write " + path.string());
            }
        }
        fs::rename(temporary, path);
    }

    std::vector<std::string> sortedNames(const fs::path& folder, const std::string& extension)
    {
        std::vector<std::string> names;
        std::error_code error;
        for (const auto& entry : fs::directory_iterator(folder, error))
            if (entry.is_regular_file() && entry.path().extension() == extension)
                names.push_back(entry.path().stem().string());
        std::sort(names.begin(), names.end());
        return names;
    }

    // The game's code is one thing at a time: everything that uses it holds this.
    std::mutex gameCode;

    // Loads the level the way the game would, and reports what it said:
    // { ran, ok, message }. Warnings the game prints come back in the message.
    json checkLevel(const fs::path& path)
    {
        std::lock_guard<std::mutex> lock(gameCode);
        std::ostringstream said;
        std::streambuf* const out = std::cout.rdbuf(said.rdbuf());
        std::streambuf* const err = std::cerr.rdbuf(said.rdbuf());
        bool ok = true;
        try
        {
            // (project.json may have just been saved too.)
            Project::reload();
            Game game;
            Level level(path, &game);
            said << "OK: " << path.generic_string() << "\n";
        }
        catch (const std::exception& error)
        {
            ok = false;
            said << error.what() << "\n";
        }
        std::cout.rdbuf(out);
        std::cerr.rdbuf(err);
        std::string message = said.str();
        while (!message.empty() && (message.back() == '\n' || message.back() == ' '))
            message.pop_back();
        return { { "ran", true }, { "ok", ok }, { "message", message } };
    }

    std::string base64(const std::vector<std::uint8_t>& bytes)
    {
        static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string text;
        text.reserve((bytes.size() + 2) / 3 * 4);
        for (size_t i = 0; i < bytes.size(); i += 3)
        {
            const std::uint32_t chunk = (bytes[i] << 16) | (i + 1 < bytes.size() ? bytes[i + 1] << 8 : 0) |
                (i + 2 < bytes.size() ? bytes[i + 2] : 0);
            text += digits[(chunk >> 18) & 63];
            text += digits[(chunk >> 12) & 63];
            text += i + 1 < bytes.size() ? digits[(chunk >> 6) & 63] : '=';
            text += i + 2 < bytes.size() ? digits[chunk & 63] : '=';
        }
        return text;
    }

    // The smallest box around everything drawn in an image; no size if nothing was.
    sf::IntRect drawnBox(const sf::Image& image)
    {
        const sf::Vector2i size(image.getSize());
        int left = size.x, top = size.y, right = -1, bottom = -1;
        for (int y = 0; y < size.y; ++y)
            for (int x = 0; x < size.x; ++x)
                if (image.getPixel({ static_cast<unsigned>(x), static_cast<unsigned>(y) }).a > 0)
                {
                    left = std::min(left, x);
                    top = std::min(top, y);
                    right = std::max(right, x);
                    bottom = std::max(bottom, y);
                }
        return right < left ? sf::IntRect() : sf::IntRect({ left, top }, { right - left + 1, bottom - top + 1 });
    }

    // A picture of an object as the game draws it (GameObject::drawInEditor),
    // for the editor to show where the object is placed:
    //
    //   { png: a data URL, origin: [x, y], body: [x, y, w, h] }
    //
    // `origin` is the pixel of the picture that sits at the object's x, y.
    // `body` is the box, relative to the object's x, y, that the object
    // itself covers: what the game draws, without anything only the editor
    // shows. { empty: true } if nothing is drawn (a pipe, a door).
    //
    // The object is made in a small empty level, drawn once and thrown away;
    // it never takes a step.
    json objectPreview(const json& object)
    {
        // Room around the object on every side; it's placed in the middle.
        constexpr int REACH = 96;
        const sf::Vector2f spot(REACH, REACH);

        std::lock_guard<std::mutex> lock(gameCode);
        Game game;
        Level level(json{ { "version", 1 }, { "size", { 16, 16 } },
            { "layers", { { { "name", "objects" }, { "objects", { { { "type", "player_start" }, { "x", 0 }, { "y", 0 } } } } } } } }, &game);
        json placed = object;
        placed["x"] = spot.x;
        placed["y"] = spot.y;
        GameObject* made = level.place(placed);
        if (!made && object.value("type", "") == "player_start")
        {
            // Not an object of its own: it's where the player stands.
            made = level.player;
            made->x = made->xPrevious = spot.x;
            made->y = made->yPrevious = spot.y;
        }
        if (!made)
            return { { "empty", true } };

        sf::RenderTexture target({ 2 * REACH, 2 * REACH });
        auto picture = [&](bool forEditor)
        {
            target.clear(sf::Color::Transparent);
            if (forEditor)
                made->drawInEditor(target);
            else
                made->draw(target, 1.0f);
            target.display();
            return target.getTexture().copyToImage();
        };
        const sf::Image shown = picture(true);
        const sf::IntRect whole = drawnBox(shown);
        if (whole.size.x <= 0)
            return { { "empty", true } };
        // What the game itself draws is the object's body; if that's nothing, all of it is.
        sf::IntRect body = drawnBox(picture(false));
        if (body.size.x <= 0)
            body = whole;

        sf::Image cropped(sf::Vector2u(whole.size), sf::Color::Transparent);
        if (!cropped.copy(shown, { 0, 0 }, whole))
            throw std::runtime_error("couldn't crop the preview");
        const auto png = cropped.saveToMemory("png");
        if (!png)
            throw std::runtime_error("couldn't encode the preview");
        return {
            { "png", "data:image/png;base64," + base64(*png) },
            { "origin", { REACH - whole.position.x, REACH - whole.position.y } },
            { "body", { body.position.x - REACH, body.position.y - REACH, body.size.x, body.size.y } },
        };
    }

    // Art changed on disk: read it again next time.
    void forgetArt()
    {
        std::lock_guard<std::mutex> lock(gameCode);
        Sprite::forgetAll();
        Palette::clear();
        Textures::clear();
    }

    // Starts the game on a level and leaves it running on its own.
    bool launchGame(const std::vector<std::string>& arguments)
    {
        std::vector<std::string> command = { fs::absolute(GAME).string() };
        command.insert(command.end(), arguments.begin(), arguments.end());
        std::vector<char*> argv;
        for (std::string& part : command)
            argv.push_back(part.data());
        argv.push_back(nullptr);
#ifdef _WIN32
        return _spawnv(_P_NOWAIT, argv[0], argv.data()) != -1;
#else
        // Forked twice, so the game isn't this process's child to wait for.
        const pid_t first = fork();
        if (first < 0)
            return false;
        if (first == 0)
        {
            setsid();
            if (fork() == 0)
            {
                execv(argv[0], argv.data());
                _exit(127);
            }
            _exit(0);
        }
        int status = 0;
        waitpid(first, &status, 0);
        return true;
#endif
    }

    void addRoutes(httplib::Server& server)
    {
        using Request = httplib::Request;
        using Response = httplib::Response;

        // Only the editor's own page may talk to the server: the Host must be
        // this machine (no DNS rebinding), and anything that writes must carry
        // a header a form on another site can't send.
        server.set_pre_routing_handler([](const Request& request, Response& response)
        {
            std::string host = request.get_header_value("Host");
            host = host.substr(0, host.find(':'));
            if (host != "127.0.0.1" && host != "localhost")
            {
                sendError(response, 403, "bad host");
                return httplib::Server::HandlerResponse::Handled;
            }
            if (request.method != "GET" && request.get_header_value("X-Editor") != "1")
            {
                sendError(response, 403, "missing X-Editor header");
                return httplib::Server::HandlerResponse::Handled;
            }
            return httplib::Server::HandlerResponse::Unhandled;
        });
        server.set_exception_handler([](const Request&, Response& response, std::exception_ptr problem)
        {
            try
            {
                std::rethrow_exception(problem);
            }
            catch (const std::exception& error)
            {
                sendError(response, 500, error.what());
            }
        });

        server.Get("/api/levels", [](const Request&, Response& response)
        {
            sendJson(response, { { "levels", sortedNames(LEVELS, ".json") }, { "gameBuilt", fs::exists(GAME) } });
        });

        server.Get("/api/tilesets", [](const Request&, Response& response)
        {
            json tilesets = json::object();
            std::error_code error;
            for (const auto& entry : fs::directory_iterator(ASSETS / "tilesets", error))
                if (entry.is_directory())
                    tilesets[entry.path().filename().string()] = sortedNames(entry.path(), ".png");
            sendJson(response, { { "tilesets", tilesets } });
        });

        // Files under assets/<dir> with an extension, as asset-relative paths.
        server.Get("/api/files", [](const Request& request, Response& response)
        {
            const auto folder = inside(ASSETS, request.get_param_value("dir"));
            const std::string extension = "." + (request.has_param("ext") ? request.get_param_value("ext") : std::string("png"));
            std::vector<std::string> files;
            std::error_code error;
            if (folder && fs::is_directory(*folder))
            {
                const fs::path root = fs::weakly_canonical(ASSETS);
                for (const auto& entry : fs::recursive_directory_iterator(*folder, error))
                    if (entry.is_regular_file() && entry.path().extension() == extension)
                        files.push_back(entry.path().lexically_relative(root).generic_string());
            }
            std::sort(files.begin(), files.end());
            sendJson(response, { { "files", files } });
        });

        // The kinds of object a level can place and their fields, straight from
        // the game's table (world/objects.cpp).
        server.Get("/api/objects", [](const Request&, Response& response)
        {
            sendJson(response, { { "objects", Objects::describe() } });
        });

        // ?object=<the object's JSON>: how the game draws it (see objectPreview).
        server.Get("/api/preview", [](const Request& request, Response& response)
        {
            const json object = json::parse(request.get_param_value("object"), nullptr, false);
            if (!object.is_object() || !object.value("type", json()).is_string())
                return sendError(response, 400, "object: not an object with a type");
            try
            {
                sendJson(response, objectPreview(object));
            }
            catch (const std::exception& error)
            {
                // (A field value its type doesn't offer, say.)
                sendError(response, 400, error.what());
            }
        });

        server.Post("/api/refresh", [](const Request&, Response& response)
        {
            forgetArt();
            sendJson(response, { { "refreshed", true } });
        });

        server.Put("/api/project", [](const Request& request, Response& response)
        {
            if (!json::accept(request.body))
                return sendError(response, 400, "not JSON");
            writeAtomically(PROJECT, request.body);
            sendJson(response, { { "saved", "project.json" } });
        });

        server.Put(R"(/api/levels/(.+))", [](const Request& request, Response& response)
        {
            const std::string name = request.matches[1];
            if (!std::regex_match(name, LEVEL_NAME))
                return sendError(response, 400, "level names are letters, digits, - and _");
            if (!json::accept(request.body))
                return sendError(response, 400, "not JSON");
            const fs::path target = LEVELS / (name + ".json");
            writeAtomically(target, request.body);
            sendJson(response, { { "saved", "levels/" + name + ".json" }, { "check", checkLevel(target) } });
        });

        server.Post("/api/play", [](const Request& request, Response& response)
        {
            const json body = json::parse(request.body.empty() ? "{}" : request.body, nullptr, false);
            if (!body.is_object())
                return sendError(response, 400, "not JSON");
            const std::string name = body.value("level", "");
            const fs::path level = LEVELS / (name + ".json");
            if (!std::regex_match(name, LEVEL_NAME) || !fs::exists(level))
                return sendError(response, 400, "no level '" + name + "'");
            if (!fs::exists(GAME))
                return sendError(response, 409, "the game isn't built (" + GAME.string() + " isn't next to the editor)");
            std::vector<std::string> arguments = { level.generic_string() };
            if (body.contains("x") && body.contains("y") && body["x"].is_number() && body["y"].is_number())
            {
                arguments.push_back("--at");
                arguments.push_back(std::to_string(body["x"].get<double>()));
                arguments.push_back(std::to_string(body["y"].get<double>()));
            }
            if (!launchGame(arguments))
                return sendError(response, 500, "couldn't start the game");
            sendJson(response, { { "launched", true } });
        });

        server.Get(R"(/assets/(.*))", [](const Request& request, Response& response)
        {
            sendFile(response, inside(ASSETS, request.matches[1]));
        });

        // The editor itself: its page, scripts and styles, and nothing else from that folder.
        server.Get(R"(/(.*))", [](const Request& request, Response& response)
        {
            std::string relative = request.matches[1];
            if (relative.empty())
                relative = "index.html";
            const std::string extension = fs::path(relative).extension().string();
            if (extension != ".html" && extension != ".js" && extension != ".css" && extension != ".png" && extension != ".svg")
                return sendError(response, 404, "not found");
            sendFile(response, inside(EDITOR, relative));
        });
    }

    void openInBrowser(const std::string& url)
    {
#ifdef _WIN32
        const std::string command = "start \"\" \"" + url + "\"";
#elif defined(__APPLE__)
        const std::string command = "open '" + url + "'";
#else
        const std::string command = "xdg-open '" + url + "' >/dev/null 2>&1 &";
#endif
        if (std::system(command.c_str()) != 0)
            std::cout << "Open " << url << " in a browser.\n";
    }

#ifdef SMW_EDITOR_WINDOW
    // Closing a window can't ask "leave without saving?" the way closing a
    // browser tab does, so the page keeps the application told whether there
    // are unsaved changes; with some, closing asks the page to put the
    // question itself (window.editorConfirmClose, in js/main.js).
    struct CloseGuard
    {
        webview::webview* window = nullptr;
        std::atomic<bool> unsaved{ false };

        // Whether the window may close now.
        bool allow()
        {
            if (!unsaved)
                return true;
            window->eval("window.editorConfirmClose && window.editorConfirmClose()");
            return false;
        }
    };

    int runWindow(const std::string& url)
    {
        try
        {
            webview::webview window(false, nullptr);
            CloseGuard guard;
            guard.window = &window;
            window.set_title("Level editor");
            window.set_size(1440, 900, WEBVIEW_HINT_NONE);
            window.bind("editorAppSetDirty", [&guard](const std::string& arguments) -> std::string
            {
                guard.unsaved = arguments.find("true") != std::string::npos;
                return "null";
            });
            window.bind("editorAppClose", [&window](const std::string&) -> std::string
            {
                window.terminate();
                return "null";
            });
#if defined(WEBVIEW_GTK)
#if WEBKIT_CHECK_VERSION(2, 42, 0)
            // Let requestAnimationFrame follow the monitor on high-refresh displays.
            auto* settings = webkit_web_view_get_settings(WEBKIT_WEB_VIEW(window.widget().value()));
            g_autoptr(WebKitFeatureList) features = webkit_settings_get_all_features();
            for (gsize i = 0; i < webkit_feature_list_get_length(features); ++i)
            {
                auto* feature = webkit_feature_list_get(features, i);
                if (g_str_equal(webkit_feature_get_identifier(feature), "PreferPageRenderingUpdatesNear60FPS"))
                {
                    webkit_settings_set_feature_enabled(settings, feature, FALSE);
                    break;
                }
            }
#endif
            GtkWidget* const native = static_cast<GtkWidget*>(window.window().value());
#if GTK_MAJOR_VERSION >= 4
            g_signal_connect(native, "close-request",
                G_CALLBACK(+[](GtkWindow*, gpointer data) -> gboolean { return !static_cast<CloseGuard*>(data)->allow(); }), &guard);
#else
            g_signal_connect(native, "delete-event",
                G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer data) -> gboolean { return !static_cast<CloseGuard*>(data)->allow(); }), &guard);
#endif
#endif
            window.navigate(url);
            window.run();
            return 0;
        }
        catch (const std::exception& error)
        {
            std::cerr << "Couldn't open a window (" << error.what() << "); using the browser instead.\n";
            return -1;
        }
    }
#endif
}

int main(int argc, char** argv)
{
    int port = 0;
    bool browser = false, serveOnly = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string argument = argv[i];
        if (argument == "--port" && i + 1 < argc)
            port = std::atoi(argv[++i]);
        else if (argument == "--browser")
            browser = true;
        else if (argument == "--serve")
            serveOnly = true;
        else
        {
            std::cerr << "usage: smw_editor [--browser | --serve] [--port N]\n";
            return argument == "-h" || argument == "--help" ? 0 : 2;
        }
    }

    std::error_code error;
    fs::current_path(applicationFolder(argv[0]), error);
    if (!fs::exists(EDITOR / "index.html") || !fs::exists(PROJECT))
    {
        std::cerr << "smw_editor: no editor/ and assets/ next to it (" << fs::current_path().string() << ")\n";
        return 1;
    }

    // One editor per port: a second one must fail to take the same port (the
    // library's default lets them share it), and then takes another. A server
    // that failed to bind can't be used again, hence a fresh one per try.
    auto listenOn = [](int wanted, int& got)
    {
        auto server = std::make_unique<httplib::Server>();
        addRoutes(*server);
        server->set_socket_options([](socket_t sock)
        {
#ifdef _WIN32
            const char yes = 1;
            setsockopt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, &yes, sizeof(yes));
#else
            const int yes = 1;
            setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
#endif
        });
        got = wanted > 0 ? (server->bind_to_port("127.0.0.1", wanted) ? wanted : -1) : server->bind_to_any_port("127.0.0.1");
        if (got <= 0)
            server.reset();
        return server;
    };
    // The port asked for; or the usual one, or any free one if that's taken.
    constexpr int USUAL_PORT = 8765;
    const int asked = port;
    std::unique_ptr<httplib::Server> listening = listenOn(asked > 0 ? asked : USUAL_PORT, port);
    if (!listening && asked <= 0)
        listening = listenOn(0, port);
    if (!listening)
    {
        std::cerr << "smw_editor: can't listen on 127.0.0.1:" << (asked > 0 ? asked : USUAL_PORT) << "\n";
        return 1;
    }
    httplib::Server& server = *listening;
    std::thread serving([&server] { server.listen_after_bind(); });
    const std::string url = "http://127.0.0.1:" + std::to_string(port) + "/";
    std::cout << "Level editor at " << url << std::endl;

    int result = -1;
    if (!browser && !serveOnly)
    {
#ifdef SMW_EDITOR_CHROMIUM
        result = runChromiumWindow(url, port, asked > 0 || port == USUAL_PORT);
#endif
#ifdef SMW_EDITOR_WINDOW
        if (result < 0)
            result = runWindow(url);
#endif
    }
    if (result < 0)
    {
        // No window: serve until stopped (Ctrl+C).
        if (!serveOnly)
            openInBrowser(url);
        serving.join();
        return 0;
    }
    server.stop();
    serving.join();
    return result;
}
