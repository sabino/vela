---
name: vela-voice
description: Use when an iPad owner wants to speak to Codex, hear spoken replies, dictate a message or diagnose microphone, ALSA playback, sign-in or voice availability in Vela.
---

# Voice on Vela

Open Codex → Voice. Start live voice connects an experimental Codex realtime session. Audio goes to OpenAI. Mute closes capture while keeping playback. End voice, Home, locking or covering Codex stops it. Let the user start the microphone. Never trigger recording by command or simulate input.

For a short message use Dictate, then Transcribe. The owner can edit the text before Send or discard the clip. Avoid secrets and long spoken commands. In conversation give short spoken replies, state important changes clearly and distinguish a proposal from a completed action. Describe a pending system command and wait for the on-screen choice. Perform app launches last because leaving Codex stops audio.

For a fault, check Account → Check sign-in. Inspect the ALSA card list and available capture devices with cat /proc/asound/cards and arecord -l through an authorized device request. The P105 capture PCM is plughw:iPadMiniMic,0. Playback uses default. Live PCM uses mono S16_LE at 24000 Hz. Dictation uses 16000 Hz. Check the microphone-capable kernel before attributing a capture error to the account. A device list cannot establish audible playback or successful transcription. Never print authentication files or share a recording for troubleshooting.
