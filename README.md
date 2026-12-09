# 🎤 billy-ai

![Image of Billy AI - A DIY Billy Bass made by Cian911](./images/billy.JPG)

`billy-ai` is an [ESPHome](https://esphome.io) **external component** that lets you _tap into_ an I²S speaker stream and measure real-time audio levels.  
This is especially useful for animatronics (like a Billy Bass 🐟) where you want to synchronize a motorized mouth or body part with the audio being played.

You can checkout the full step-by-step video on how to build this yourself here: [https://youtu.be/favga4OUhY8?si=XOFuUd9nN_tYkci1](https://youtu.be/favga4OUhY8?si=XOFuUd9nN_tYkci1)

---

## ✨ Features

- Taps into the existing ESPHome `speaker` pipeline.
- Extracts RMS (root mean square) audio energy from I²S audio output.
- Publishes a smoothed percentage level (`0–100%`) to a sensor.
- Configurable **gain**, **attack/release smoothing**, **publish interval**, and **sample rate**.
- Works alongside your existing `i2s_audio` speaker setup.

---

## 📦 Installation

Add `billy-ai` as an external component in your ESPHome YAML:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/Cian911/billy-ai
      ref: main
    components: [speaker_tap]
```

---

## ⚡ Usage Example

Here’s a minimal setup that plays audio via I²S and taps the stream to measure its level (assuming you are using an ESP32-S3):

```yaml
speaker:
  - platform: i2s_audio
    id: spk_hw
    dac_type: external
    i2s_audio_id: i2s_out
    i2s_dout_pin: GPIO11

  - platform: speaker_tap
    id: spk_tap
    sink: spk_hw
    gain: 6.0
    attack_ms: 8
    release_ms: 120
    publish_interval: 80ms
    sample_rate: 22050 # must match your audio pipeline
    level:
      id: audio_level
      name: "Audio Level"
```

---

## 🐟 Animatronic Mouth Example

Here’s how you might drive a servo or motor to move in sync with the audio:

```yaml
  - platform: speaker_tap
    ...
    level:
      id: audio_level
      name: "Audio Level"
      on_value:
        then:
          - lambda: |-
              static float ema = 0.0f;
              const float alpha = 0.25f;        // smoothing factor
              float v = x;                      // x = % level
              ema = (1.0f - alpha) * ema + alpha * v;

              const float OPEN_TH   = 6.0f;     // open threshold
              const float CLOSE_TH  = 6.0f;     // close threshold
              const uint32_t REFRESH_MS = 140;  // nudge while loud
              const uint32_t MIN_GAP_MS = 40;   // debounce
              const uint32_t FAILSAFE_MS = 900; // failsafe auto-close

              static bool open = false;
              static uint32_t last_ms = 0;
              uint32_t now = millis();

              if (!open) {
                if (ema > OPEN_TH && (now - last_ms > MIN_GAP_MS)) {
                  id(mouth_open_pulse).execute();
                  open = true;
                  last_ms = now;
                }
              } else {
                if (ema > OPEN_TH) {
                  if (now - last_ms > REFRESH_MS) {
                    id(mouth_open_keep).execute();
                    last_ms = now;
                  }
                } else if (ema < CLOSE_TH) {
                  id(mouth_close_pulse).execute();
                  open = false;
                  last_ms = now;
                }
                if (open && (now - last_ms > FAILSAFE_MS)) {
                  id(mouth_close_pulse).execute();
                  open = false;
                  last_ms = now;
                }
              }
```

---

## 🐟 Full config: ESP32-S3 Super Mini + TB6612FNG (Home Assistant voice assistant)

Demo: a voice turn with the "Hey Billy" wake word and a Billy character from
[Mira Assist](https://mira-assist.com): [https://youtu.be/P1ErQ0gyCtU](https://youtu.be/P1ErQ0gyCtU)

Demo: Billy sings "Don't Worry, Be Happy", streamed from Music Assistant as a
Sendspin player: [https://youtu.be/iYI7jjgefbA](https://youtu.be/iYI7jjgefbA)

[`billy_ai_esp32_s3_l9110s.yaml`](./billy_ai_esp32_s3_l9110s.yaml) (motor driver: TB6612FNG) is a complete,
tunable configuration for an ESP32-S3 Super Mini (4 MB flash, 2 MB PSRAM; the
media player needs the PSRAM), tested on hardware with ESPHome 2026.10:

- Appears in Home Assistant as a regular Assist satellite; pick any pipeline
  (e.g. local Wyoming faster-whisper / piper / openWakeWord with `hey_billy.tflite`).
- Media player built like the one in the Home Assistant Voice PE firmware: HA
  announcements (`assist_satellite.announce`) and `start_conversation` work, and
  Music Assistant finds Billy as a Sendspin player automatically. Music is ducked
  while Billy listens, talks or plays an announcement, and the mouth moves to
  everything that plays. Volume is the media player's volume.
- All motor timings, powers, thresholds and level target are `number`/`select`
  entities (persisted), also available in the local web UI (`http://billy.local/`).
- The mouth follows the audio level; an automatic adjustment scales quiet and
  loud titles (and speech) to the same average ("Maul Zielpegel"), and the mouth
  stays open while the adjusted level is above the threshold.
- Body moves: after an answer the tail sometimes flaps (chance adjustable); when
  music starts the head comes forward, again every 30 s (adjustable), and now and
  then the tail flaps on a loud beat.
- After an answer ending in a question Billy listens once more without wake word;
  if nothing is recognized it goes back to wake word listening.
- Diagnostic microphone level sensors (peak/RMS) help to spot a noisy microphone.
- Action button (the original Billy button on GPIO7): short press = talk without
  wake word / cancel, double press = wake word off/on (LED dim red while off),
  long press = event only. All presses also show up as the event entity "Taste"
  in HA for your own automations.
- Test buttons for sound (three beeps, the mouth should move along), listening once
  without wake word (same as a short press on the action button), mouth, head and tail.
- Manual motor sliders (-100..100 %, back to 0 after 5 s) to check each motor
  in both directions.
- Head holding power and a max hold time protect the motor and the driver
  when the head stalls against its end stop.
- Copy `secrets.yaml.example` to `secrets.yaml` and fill it in.

### Wiring

![Wiring ESP32-S3 Super Mini](./schematics/esp32-s3-supermini-wiring.svg)

[`schematics/esp32-s3-supermini-wiring.svg`](./schematics/esp32-s3-supermini-wiring.svg)
shows a crossing-free placement of ESP32, amp and mic. The other diagrams in
`schematics/` are for the original DevKitC-1 + L298N build and do not match this config.

| Module | Module pin | ESP32-S3 Super Mini |
|---|---|---|
| INMP441 (mic) | VDD | 3V3 |
| | GND | GND |
| | L/R | GND (left channel) |
| | WS | GPIO10 |
| | SCK | GPIO9 |
| | SD | GPIO8 |
| MAX98357A (amp) | VIN | 5V |
| | GND | GND |
| | LRC | GPIO11 |
| | BCLK | GPIO12 |
| | DIN | GPIO13 |
| | SD, GAIN | not connected (mono mix, 9 dB) |
| | OUT+ / OUT- | Billy speaker |
| TB6612FNG (motors) | PWMA | GPIO43 / TX (held high) |
| | AIN2 | GPIO44 / RX (mouth) |
| | AIN1 | GPIO1 (mouth) |
| | STBY | GPIO2 (high once the firmware runs) |
| | BIN1 | GPIO3 (body) |
| | BIN2 | GPIO4 (body) |
| | PWMB | GPIO5 (held high) |
| | GND (input side) | not to GPIO6, which it faces; GND by wire to ESP32 GND |
| | VM | 5V motor supply |
| | VCC | 3V3 (logic supply) |
| | GND | motor supply GND and ESP32 GND |
| | AO1 / AO2 | mouth motor |
| | BO1 / BO2 | body motor: forward = head, reverse = tail |
| Button (original Billy) | one side | GPIO7 (internal pull-up) |
| | other side | GND |
| Status LED | onboard RGB | GPIO48 |

If the mouth opens instead of closing (or head and tail are swapped), swap the two
motor wires on the driver output. A separate supply for the motors plus a
100 µF electrolytic and a 100 nF ceramic capacitor at the driver VM reduces noise
in the speaker.

---

## ⚙️ Configuration Options

| Option             | Type   | Default | Description                                         |
| ------------------ | ------ | ------- | --------------------------------------------------- |
| `sink`             | ID     | –       | The actual speaker component to tap.                |
| `gain`             | float  | `1.0`   | Amplifies or attenuates the detected level.         |
| `attack_ms`        | int    | `8`     | Attack smoothing time (ms).                         |
| `release_ms`       | int    | `120`   | Release smoothing time (ms).                        |
| `publish_interval` | time   | `40ms`  | How often to publish the level sensor.              |
| `sample_rate`      | int    | –       | Fallback only; the stream format announced by the producer (e.g. voice_assistant) is used when known. |
| `level`            | sensor | –       | Sensor where the audio level (0–100%) is published. |
