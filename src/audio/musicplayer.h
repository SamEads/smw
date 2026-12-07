#pragma once

#include <SFML/Audio/Music.hpp>

#include <memory>
#include <string>

class Sound;
struct MusicInfo;

// Plays the level's song. Each frame the game says which song should be on
// and whether time is running out; the player only acts on changes, so the
// same song keeps playing across hot reloads and respawns.
//
// Hurry-up: the song stops, the hurry-up jingle plays, then the song's hurry
// version starts (or the normal one, faster).
class MusicPlayer
{
public:
    enum class Phase
    {
        Silent,
        Normal,
        Jingle, // hurry-up jingle playing, hurry music next
        Hurry
    };

    // song: a name from project.json, or empty for silence.
    void update(const std::string& song, bool hurry);
    void stop();
    void setMuted(bool muted);

    Phase phase() const { return currentPhase; }
    const std::string& song() const { return currentSong; }

private:
    void start(bool hurry);

    sf::Music music;
    std::shared_ptr<Sound> jingle;
    std::string currentSong;
    Phase currentPhase = Phase::Silent;
    int jingleWait = 0;
    bool muted = false;
};
