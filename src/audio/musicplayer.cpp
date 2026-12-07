#include "musicplayer.h"

#include <algorithm>
#include <iostream>

#include "assets.h"
#include "project.h"
#include "sound.h"

namespace
{
    constexpr const char* HURRY_JINGLE = "sounds/hurry-up.wav";
    // Without a hurry file the normal song plays this much faster (and higher).
    constexpr float HURRY_SPEED = 1.25f;
    // Muted, there is no jingle to wait for; hold for roughly its length anyway
    // so the phases run the same.
    constexpr int MUTED_JINGLE_FRAMES = 120;
}

void MusicPlayer::update(const std::string& song, bool hurry)
{
    if (song != currentSong)
    {
        currentSong = song;
        Sound::stop(jingle);
        jingle.reset();
        start(hurry);
        return;
    }
    if (currentSong.empty())
        return;

    if (hurry && currentPhase == Phase::Normal)
    {
        music.stop();
        currentPhase = Phase::Jingle;
        jingle = muted ? nullptr : Sound::play(HURRY_JINGLE);
        jingleWait = MUTED_JINGLE_FRAMES;
    }
    else if (currentPhase == Phase::Jingle)
    {
        const bool jingleDone = jingle ? !Sound::isPlaying(jingle) : --jingleWait <= 0;
        if (jingleDone)
        {
            jingle.reset();
            start(true);
        }
    }
    else if (!hurry && (currentPhase == Phase::Hurry || currentPhase == Phase::Jingle))
    {
        // More time again (the limit was edited): back to the normal song.
        start(false);
    }
}

void MusicPlayer::stop()
{
    music.stop();
    Sound::stop(jingle);
    jingle.reset();
    currentSong.clear();
    currentPhase = Phase::Silent;
}

void MusicPlayer::setMuted(bool value)
{
    muted = value;
    if (muted)
        music.stop();
    else if (currentPhase == Phase::Normal || currentPhase == Phase::Hurry)
        start(currentPhase == Phase::Hurry);
}

void MusicPlayer::start(bool hurry)
{
    music.stop();
    const MusicInfo* info = currentSong.empty() ? nullptr : Project::get().song(currentSong);
    if (!info)
    {
        currentPhase = Phase::Silent;
        return;
    }
    currentPhase = hurry ? Phase::Hurry : Phase::Normal;
    if (muted)
        return;

    const bool hasHurryFile = !info->hurry.file.empty();
    const MusicInfo::Part& part = hurry && hasHurryFile ? info->hurry : info->normal;
    if (!music.openFromFile(GetAssetDirectory(part.file)))
    {
        std::cerr << "Music: can't open " << part.file << "\n";
        return;
    }
    const float duration = music.getDuration().asSeconds();
    const float loopEnd = part.loopEnd > 0 ? std::min(part.loopEnd, duration) : duration;
    if (part.loopStart > 0 || loopEnd < duration)
        music.setLoopPoints({ sf::seconds(part.loopStart), sf::seconds(loopEnd - part.loopStart) });
    music.setLooping(true);
    music.setVolume(info->volume * 100.0f);
    music.setPitch(info->pitch * (hurry && !hasHurryFile ? HURRY_SPEED : 1.0f));
    music.play();
}
