#include <Geode/Geode.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <Geode/binding/StartPosObject.hpp>
#include <Geode/loader/Log.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

class $modify(JukeboxSyncPlayLayer, PlayLayer) {
    struct Fields {
        double m_startPosTimeSec = 0.0;
        double m_initialLevelTime = 0.0;
        bool m_hasStartPosAnchor = false;
        int m_spawnSyncRetries = 0;
        double m_lastResyncAt = -1.0;
        int m_observedOffsetMs = 0;
        bool m_observedOffsetValid = false;
        int m_offsetEstimateFrames = 0;
    };

    double startPosSongOffset() {
        if (!m_levelSettings || !m_startPosObject) return 0.0;
        auto* startPos = static_cast<StartPosObject*>(m_startPosObject);
        if (!startPos->m_startSettings) return 0.0;

        double levelOffset = m_levelSettings
            ? static_cast<double>(m_levelSettings->m_songOffset)
            : 0.0;
        double startPosOffset =
            static_cast<double>(startPos->m_startSettings->m_songOffset);

        if (std::abs(startPosOffset - levelOffset) < 0.001) {
            return 0.0;
        }
        return startPosOffset;
    }

    int computeExpectedMusicMS() {
        if (!m_fields->m_hasStartPosAnchor) return 0;

        double levelOffset = m_levelSettings
            ? static_cast<double>(m_levelSettings->m_songOffset)
            : 0.0;
        double elapsed = std::max(
            0.0,
            m_gameState.m_levelTime - m_fields->m_initialLevelTime
        );
        double expectedSec =
            m_fields->m_startPosTimeSec
            + elapsed
            + levelOffset
            + startPosSongOffset();
        int manualOffsetMs = static_cast<int>(
            Mod::get()->getSettingValue<int64_t>("sync-offset-ms")
        );
        int expectedMs =
            static_cast<int>(std::llround(expectedSec * 1000.0))
            + manualOffsetMs;
        return std::max(0, expectedMs);
    }

    void captureStartPosAnchor() {
        if (!m_startPosObject) {
            m_fields->m_hasStartPosAnchor = false;
            m_fields->m_spawnSyncRetries = 0;
            return;
        }

        auto* startPos = static_cast<StartPosObject*>(m_startPosObject);
        if (!startPos->m_startSettings) {
            geode::log::warn("Jukebox Sync: StartPos has no StartPosSettings");
            m_fields->m_hasStartPosAnchor = false;
            m_fields->m_spawnSyncRetries = 0;
            return;
        }

        m_fields->m_startPosTimeSec = static_cast<double>(this->timeForPos(
            startPos->getPosition(),
            startPos->m_startSettings->m_targetOrder,
            startPos->m_startSettings->m_targetChannel,
            true,
            startPos->m_uniqueID
        ));
        m_fields->m_initialLevelTime = m_gameState.m_levelTime;
        m_fields->m_hasStartPosAnchor = true;
        m_fields->m_spawnSyncRetries = 12;
        m_fields->m_lastResyncAt = -1.0;
        m_fields->m_observedOffsetMs = 0;
        m_fields->m_observedOffsetValid = false;
        m_fields->m_offsetEstimateFrames = 0;

        geode::log::info(
            "Jukebox Sync: captured StartPos anchor {:.3f}s, levelTime {:.3f}s",
            m_fields->m_startPosTimeSec,
            m_fields->m_initialLevelTime
        );
    }

    void applyMusicSync(int targetMs) {
        auto* audio = FMODAudioEngine::sharedEngine();
        if (!audio) {
            geode::log::warn("Jukebox Sync: FMODAudioEngine is unavailable");
            return;
        }
        geode::log::info(
            "Jukebox Sync: seeking NONG-compatible music to {}ms",
            targetMs
        );
        audio->setMusicTimeMS(
            static_cast<unsigned int>(std::max(0, targetMs)),
            true,
            0
        );
    }

    void startMusic() {
        PlayLayer::startMusic();

        if (!Mod::get()->getSettingValue<bool>("enabled")) return;
        if (!m_startPosObject) return;

        captureStartPosAnchor();
        applyMusicSync(computeExpectedMusicMS());
    }

    void resetLevel() {
        PlayLayer::resetLevel();

        if (!Mod::get()->getSettingValue<bool>("enabled")) return;
        captureStartPosAnchor();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        if (!Mod::get()->getSettingValue<bool>("enabled")) return;

        if (!m_startPosObject || !m_fields->m_hasStartPosAnchor) return;
        if (m_isPaused) return;

        auto* audio = FMODAudioEngine::sharedEngine();
        if (!audio) return;

        int expectedMs = computeExpectedMusicMS();
        int actualMs = static_cast<int>(audio->getMusicTimeMS(0));

        if (m_fields->m_spawnSyncRetries > 0) {
            --m_fields->m_spawnSyncRetries;
            applyMusicSync(expectedMs);

            if (!m_fields->m_observedOffsetValid &&
                ++m_fields->m_offsetEstimateFrames >= 3) {
                int estimated = actualMs - expectedMs;
                if (std::abs(estimated) <= 10000) {
                    m_fields->m_observedOffsetMs = estimated;
                    m_fields->m_observedOffsetValid = true;
                    geode::log::info(
                        "Jukebox Sync: observed Jukebox/audio offset {}ms",
                        estimated
                    );
                }
            }
            return;
        }

        if (!Mod::get()->getSettingValue<bool>("continuous-sync")) return;

        int thresholdMs = static_cast<int>(
            Mod::get()->getSettingValue<int64_t>("drift-threshold-ms")
        );
        int offsetExpectedMs =
            expectedMs + m_fields->m_observedOffsetMs;
        int diffMs = std::abs(actualMs - offsetExpectedMs);
        if (
            diffMs > thresholdMs
            && (m_gameState.m_levelTime - m_fields->m_lastResyncAt) > 0.25
        ) {
            m_fields->m_lastResyncAt = m_gameState.m_levelTime;
            applyMusicSync(expectedMs);
        }
    }
};
