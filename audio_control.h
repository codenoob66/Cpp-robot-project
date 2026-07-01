#ifndef AUDIO_CONTROL_H
#define AUDIO_CONTROL_H

enum AudioState {
    AUDIO_IDLE,
    AUDIO_HONK,
    AUDIO_SIREN,
    AUDIO_MELODY
};

void audio_setup();
void play_audio(AudioState state);
void stop_audio();

#endif // AUDIO_CONTROL_H
