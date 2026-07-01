#include "audio_control.h"
#include "ESP_I2S.h"
#include <Arduino.h>

// Static local I2S instance
static I2SClass i2s;

// Volatile thread-safe communication flags
volatile AudioState current_audio_state = AUDIO_IDLE;
volatile bool stop_audio_flag = false;

// Audio parameters
const int SAMPLE_RATE = 16000; // 16kHz is efficient and plenty for synthesis

// Initialize I2S Interface
static bool init_i2s() {
    // Pin layout: BCLK = GPIO 1 (U0T), WS = GPIO 3 (U0R), DIN = GPIO 2 (IO2)
    i2s.setPins(1, 3, 2);
    
    // MAX98357A is mono, but standard I2S protocol often expects stereo layout.
    // Setting up stereo format ensures maximum compatibility with all DAC chips.
    if (!i2s.configureTX(SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
        Serial.println("I2S TX Configuration Failed!");
        return false;
    }
    
    if (!i2s.begin(I2S_MODE_STD)) {
        Serial.println("I2S Begin Failed!");
        return false;
    }
    
    return true;
}

// De-initialize I2S and restore standard Serial port mapping
static void deinit_i2s() {
    i2s.end();
    
    // Crucial: After I2S releases GPIO 1 (TX) and GPIO 3 (RX), we must re-initialize
    // the Serial hardware to restore print/debugging capability over those lines.
    Serial.begin(115200);
    delay(10);
    Serial.println("Serial connection restored successfully.");
}

// High-performance interruptible tone synthesizer
static void play_tone(float freq, int duration_ms) {
    if (stop_audio_flag) return;
    
    if (freq <= 0) {
        // Play silence (delay)
        int delay_steps = duration_ms / 10;
        for (int i = 0; i < delay_steps; i++) {
            if (stop_audio_flag) break;
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        return;
    }
    
    int num_frames = (SAMPLE_RATE * duration_ms) / 1000;
    
    // Use a small buffer to avoid stack overflows inside the FreeRTOS task
    // Since we are outputting stereo, each frame consists of 2 int16_t samples (Left and Right).
    const int BUFFER_FRAMES = 64; 
    int16_t buffer[BUFFER_FRAMES * 2]; // 128 samples total
    int buffer_index = 0;
    
    float phase = 0;
    float phase_step = (2.0 * PI * freq) / SAMPLE_RATE;
    int16_t amplitude = 4000; // Balanced output level to prevent distortion/clipping
    
    for (int i = 0; i < num_frames; i++) {
        if (stop_audio_flag) {
            break;
        }
        
        // Generate a clean square wave (louder and crisp for retro sound effects)
        int16_t sample = (phase < PI) ? amplitude : -amplitude;
        
        // Stereo channel copying
        buffer[buffer_index++] = sample; // Left
        buffer[buffer_index++] = sample; // Right
        
        phase += phase_step;
        if (phase >= 2.0 * PI) {
            phase -= 2.0 * PI;
        }
        
        // When buffer is full, write it to I2S (blocking call, naturally paces the loop)
        if (buffer_index >= BUFFER_FRAMES * 2) {
            i2s.write((uint8_t*)buffer, buffer_index * sizeof(int16_t));
            buffer_index = 0;
            
            // Periodically yield control to prevent starving the FreeRTOS watchdog
            vTaskDelay(pdMS_TO_TICKS(1));
        }
    }
    
    // Flush any remaining partial buffers
    if (buffer_index > 0 && !stop_audio_flag) {
        i2s.write((uint8_t*)buffer, buffer_index * sizeof(int16_t));
    }
}

// --- Synthesized Retro Sound Effects ---

// 1. Honk (Dual-tone quick robotic vehicle horn)
static void play_honk() {
    Serial.println("Synthesizing: HONK");
    for (int i = 0; i < 3; i++) {
        if (stop_audio_flag) break;
        play_tone(350, 70);
        play_tone(450, 70);
    }
}

// 2. Siren (Sweeping frequency retro-police siren)
static void play_siren() {
    Serial.println("Synthesizing: SIREN");
    for (int cycle = 0; cycle < 3; cycle++) {
        if (stop_audio_flag) break;
        
        // Pitch sweep UP
        for (float f = 600; f < 1200; f += 50) {
            play_tone(f, 20);
        }
        // Pitch sweep DOWN
        for (float f = 1200; f > 600; f -= 50) {
            play_tone(f, 20);
        }
    }
}

// 3. Melody (Quick 8-bit startup musical arpeggio)
static void play_melody() {
    Serial.println("Synthesizing: MELODY");
    // Notes: C5, E5, G5, C6, E6, G6, C7
    float scale[] = {523.25, 659.25, 783.99, 1046.50, 1318.51, 1567.98, 2093.00};
    int rhythm[] = {60, 60, 60, 60, 60, 60, 150};
    
    for (int i = 0; i < 7; i++) {
        if (stop_audio_flag) break;
        play_tone(scale[i], rhythm[i]);
        play_tone(0, 10); // short silence between notes
    }
}

// FreeRTOS background thread loop
static void audio_task_func(void *pvParameters) {
    while (true) {
        if (current_audio_state != AUDIO_IDLE) {
            AudioState state = current_audio_state;
            stop_audio_flag = false;
            
            if (init_i2s()) {
                switch (state) {
                    case AUDIO_HONK:
                        play_honk();
                        break;
                    case AUDIO_SIREN:
                        play_siren();
                        break;
                    case AUDIO_MELODY:
                        play_melody();
                        break;
                    default:
                        break;
                }
                deinit_i2s();
            }
            
            current_audio_state = AUDIO_IDLE;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

// --- Public API ---

void audio_setup() {
    // Pin audio task to Core 0 (leaving Core 1 free for critical Camera streaming + H-Bridge motor controls)
    xTaskCreatePinnedToCore(
        audio_task_func,
        "AudioTask",
        4096,
        NULL,
        1,  // Low priority to guarantee motor/Wi-Fi tasks never get starved
        NULL,
        0   // Core 0
    );
    Serial.println("Audio Synthesizer background task successfully spawned on Core 0.");
}

void play_audio(AudioState state) {
    stop_audio(); // Cleanly cut off any current playing audio
    delay(20);    // Give I2S task a brief moment to reset
    
    stop_audio_flag = false;
    current_audio_state = state;
}

void stop_audio() {
    stop_audio_flag = true;
    current_audio_state = AUDIO_IDLE;
}
