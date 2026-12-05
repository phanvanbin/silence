# Discord Silence (Windows, GD 2.2091, Geode 6.1.0)

Once you reach the set percentage you stop hearing Discord, but others still hear your mic.

## Build locally
Requires Visual Studio (C++), CMake, Geode CLI and SDK 6.1.0.

    geode sdk update
    geode sdk install-binaries
    geode build

## Build on GitHub
Upload the project (including `.github`) to a repository, open the Actions tab,
then download the `discord-silence` artifact. Copy the `.geode` file into
`Geometry Dash\geode\mods`.

## Before building
Replace `yourname` in `mod.json` with your name (lowercase, no spaces).

## Pause menu button
The round headphones button is in the left column of the pause screen. Its dot is green
when mute is on for the level and red when it is off.

Press it to toggle mute and set the percentage. Both are remembered per level.
New levels start enabled at 50%. Turning off "Enable Mod" disables every level.

Editor levels are identified by name, so renaming one resets its settings.

## Level complete
Discord stays muted for 5 seconds after you complete a level, so you can hear the
completion sound. Restarting or quitting unmutes right away.

## Custom sounds
In the mod settings, pick your own `.wav` files for "Mute Sound" and "Unmute Sound".
MP3 is not supported; convert it to WAV first. Reset the setting to get the built-in sound.

## Quick test
1. Join a voice channel, set a low percentage (such as 5) and play a normal level.
2. At that point you hear the cue, Discord shows as muted in Volume Mixer, and friends still hear you.
3. Die, pause or quit: Discord is audible again.

## Notes
- Mutes only while you are in voice (detected by Discord using the microphone).
- Sound cues follow Geometry Dash's volume in Volume Mixer and play on the default device.
- Platformer levels are not supported.
- A Discord session you muted yourself is left alone.
- If Discord stays muted after a crash, reopen the game or unmute it in Volume Mixer.
