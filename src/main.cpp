#include <Geode/Geode.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <Geode/binding/StartPosObject.hpp>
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
    };

    int computeExpectedMusicMS() {
        double songOffset = m_levelSettings
            ? static_cast<double>(m_levelSettings->m_songOffset)
            : 0.0;
        double elapsed = std::max(
            0.0,
            m_gameState.m_levelTime - m_fields->m_initialLevelTime
        );
        double expectedSec =
            m_fields->m_startPosTimeSec + elapsed + songOffset;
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

        m_fields->m_startPosTimeSec = static_cast<double>(this->timeForPos(
            m_startPosObject->getPosition(),
            0,
            0,
            true,
            0
        ));
        m_fields->m_initialLevelTime = m_gameState.m_levelTime;
        m_fields->m_hasStartPosAnchor = true;
        m_fields->m_spawnSyncRetries = 8;
        m_fields->m_lastResyncAt = -1.0;
    }

    void applyMusicSync(int targetMs) {
        auto* audio = FMODAudioEngine::sharedEngine();
        if (!audio) return;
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
        int diffMs = std::abs(actualMs - expectedMs);

        if (m_fields->m_spawnSyncRetries > 0) {
            --m_fields->m_spawnSyncRetries;
            if (diffMs > 20) {
                applyMusicSync(expectedMs);
            }
            return;
        }

        if (!Mod::get()->getSettingValue<bool>("continuous-sync")) return;

        int thresholdMs = static_cast<int>(
            Mod::get()->getSettingValue<int64_t>("drift-threshold-ms")
        );
        if (
            diffMs > thresholdMs
            && (m_gameState.m_levelTime - m_fields->m_lastResyncAt) > 0.25
        ) {
            m_fields->m_lastResyncAt = m_gameState.m_levelTime;
            applyMusicSync(expectedMs);
        }
    }
};
