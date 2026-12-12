# Jukebox StartPos Sync (iOS)

A Geode mod for Geometry Dash iOS 2.2091 that keeps Jukebox NONG songs aligned to a StartPos position.

## Features

- Syncs music when playing or switching StartPos positions.
- Retries the initial seek for several frames to accommodate iOS FMOD stream loading.
- Optionally corrects continuous audio drift.
- Includes a manual song offset setting for tracks with intro silence.

## Build

Push the repository to GitHub and run the **Build iOS Geode Mod** Actions workflow. Download the `jukebox-startpos-sync-ios` artifact and install the resulting `.geode` file in Geode.