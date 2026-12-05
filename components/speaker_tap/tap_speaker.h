#pragma once
#include "esphome/components/speaker/speaker.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/core/component.h"
#include <atomic>
#include <cstdint>

namespace esphome {
namespace speaker_tap {

// TapSpeaker: sits between a producer (voice_assistant, mixer, ...) and a real
// speaker (sink_). It computes an RMS envelope from incoming 16-bit PCM,
// publishes a 0..100% level at a fixed cadence and forwards all audio to sink_.
class TapSpeaker : public speaker::Speaker, public Component {
 public:
  void set_sink(speaker::Speaker *s) { sink_ = s; }
  void set_level_sensor(sensor::Sensor *s) { level_sensor_ = s; }
  void set_attack_ms(uint32_t v) { attack_ms_ = v; }
  void set_release_ms(uint32_t v) { release_ms_ = v; }
  void set_publish_interval(uint32_t ms) { publish_interval_ms_ = ms; }
  void set_gain(float g) { gain_ = g; }
  float get_gain() const { return gain_; }
  // Fallback only: the rate announced via set_audio_stream_info() wins.
  void set_sample_rate(uint32_t sr) { fallback_sample_rate_ = sr == 0 ? 16000 : sr; }

  void setup() override;
  void loop() override;
  float get_setup_priority() const override { return setup_priority::AFTER_CONNECTION; }

  // Pass-through Speaker API
  void start() override;
  void stop() override;
  void finish() override;
  void set_volume(float v) override;
  float get_volume() override { return sink_ ? sink_->get_volume() : this->volume_; }
  void set_mute_state(bool m) override;
  bool get_mute_state() override { return sink_ ? sink_->get_mute_state() : this->mute_state_; }
  void set_pause_state(bool p) override { if (sink_) sink_->set_pause_state(p); }
  bool get_pause_state() const override { return sink_ ? sink_->get_pause_state() : false; }
  bool has_buffered_data() const override { return sink_ ? sink_->has_buffered_data() : false; }

  size_t play(const uint8_t *data, size_t length) override;
#ifdef USE_ESP32
  size_t play(const uint8_t *data, size_t length, TickType_t ticks_to_wait) override;
#endif

 protected:
  void analyze_(const uint8_t *data, size_t length);
  void sync_state_();
  void sync_stream_info_();

  speaker::Speaker *sink_{nullptr};
  sensor::Sensor *level_sensor_{nullptr};

  // Envelope state & publish timing
  float env_{0.0f};
  uint32_t publish_interval_ms_{40};
  uint32_t attack_ms_{8};
  uint32_t release_ms_{120};
  float gain_{1.0f};
  uint32_t fallback_sample_rate_{16000};
  uint64_t frames_since_pub_{0};

  // play() runs in the producer's task (e.g. the mixer), so the level is only
  // handed over here and published from loop() on the main thread.
  std::atomic<float> pending_level_{-1.0f};  // < 0: nothing new
  std::atomic<uint32_t> last_audio_ms_{0};
  bool level_nonzero_{false};
};

}  // namespace speaker_tap
}  // namespace esphome
