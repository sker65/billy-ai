#include "tap_speaker.h"
#include "esphome/core/hal.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace esphome {
namespace speaker_tap {

// After this long without audio the level is forced back to 0.
static const uint32_t SILENCE_TIMEOUT_MS = 150;

// Exponential time-constant helper
static inline float exp_tc(float ms, float tc_ms) {
  if (tc_ms <= 1.0f) return 0.0f;
  return std::exp(-ms / tc_ms);
}

void TapSpeaker::setup() {
  if (sink_ == nullptr) return;
  // Producers such as the mixer track how much audio is still in flight via the
  // audio output callback; without forwarding it they think the pipeline is full
  // and stall.
  sink_->add_audio_output_callback([this](uint32_t new_frames, int64_t write_timestamp) {
    this->audio_output_callback_.call(new_frames, write_timestamp);
  });
}

void TapSpeaker::start() {
  if (sink_ == nullptr) return;
  // Producers announce the stream format on the speaker they write to (us);
  // the sink must play the same format.
  sink_->set_audio_stream_info(this->audio_stream_info_);
  sink_->start();
  this->sync_state_();
}

void TapSpeaker::stop() {
  if (sink_) sink_->stop();
  this->sync_state_();
}

void TapSpeaker::finish() {
  if (sink_) sink_->finish();
  this->sync_state_();
}

void TapSpeaker::set_volume(float v) {
  this->volume_ = v;
  if (sink_) sink_->set_volume(v);
}

void TapSpeaker::set_mute_state(bool m) {
  this->mute_state_ = m;
  if (sink_) sink_->set_mute_state(m);
}

void TapSpeaker::sync_state_() {
  if (sink_ == nullptr) {
    this->state_ = speaker::STATE_STOPPED;
  } else if (sink_->is_running()) {
    this->state_ = speaker::STATE_RUNNING;
  } else if (sink_->is_stopped()) {
    this->state_ = speaker::STATE_STOPPED;
  } else {
    // starting or stopping
    this->state_ = speaker::STATE_STARTING;
  }
}

void TapSpeaker::loop() {
  // Mirror the sink's state so callers polling is_running()/is_stopped() on the
  // tap (voice_assistant does) see the truth.
  this->sync_state_();

  const float level = this->pending_level_.exchange(-1.0f);
  if (level >= 0.0f && level_sensor_ != nullptr) {
    level_sensor_->publish_state(level);
    level_nonzero_ = true;
  }

  // Envelope state belongs to the producer task; only the published value is reset here.
  if (level_nonzero_ && (millis() - last_audio_ms_.load() > SILENCE_TIMEOUT_MS)) {
    level_nonzero_ = false;
    if (level_sensor_) level_sensor_->publish_state(0.0f);
  }
}

void TapSpeaker::analyze_(const uint8_t *data, size_t length) {
  // Assume signed 16-bit PCM (mono or stereo interleaved); compute RMS over the block.
  const size_t n_s16 = length / sizeof(int16_t);
  if (n_s16 == 0) return;
  const int16_t *s16 = reinterpret_cast<const int16_t *>(data);

  double sumsq = 0.0;
  for (size_t i = 0; i < n_s16; i++) {
    float v = float(s16[i]) / 32768.0f;
    sumsq += double(v) * double(v);
  }

  uint32_t sr = this->audio_stream_info_.get_sample_rate();
  if (sr == 0) sr = fallback_sample_rate_;
  const uint8_t channels = std::max<uint8_t>(1, this->audio_stream_info_.get_channels());
  const size_t frames = n_s16 / channels;
  const float block_ms = (1000.0f * float(frames)) / float(sr);

  const float rms = std::sqrt(sumsq / double(n_s16));  // 0..1

  // A new stream after a pause starts from silence.
  const uint32_t now = millis();
  if (now - last_audio_ms_.load() > SILENCE_TIMEOUT_MS) {
    env_ = 0.0f;
    frames_since_pub_ = 0;
  }
  last_audio_ms_.store(now);

  // Attack/release smoothing
  const float att = exp_tc(block_ms, float(attack_ms_));
  const float rel = exp_tc(block_ms, float(release_ms_));
  if (rms > env_) env_ = rms + (env_ - rms) * att;
  else            env_ = rms + (env_ - rms) * rel;

  // Publish every publish_interval_ms_ (via frame counting)
  frames_since_pub_ += frames;
  const uint64_t publish_every_frames = (uint64_t(sr) * uint64_t(publish_interval_ms_)) / 1000ULL;

  if (level_sensor_ && publish_every_frames > 0 && frames_since_pub_ >= publish_every_frames) {
    const float level = std::clamp(env_ * gain_, 0.0f, 1.0f);
    this->pending_level_.store(level * 100.0f);  // percent, published in loop()
    frames_since_pub_ = 0;
  }
}

void TapSpeaker::sync_stream_info_() {
  // Producers like the mixer only call set_audio_stream_info() on us and then
  // play() without start(); the sink auto-starts on play() with whatever format
  // it has. So hand our format over while the sink is not running yet.
  if (sink_ != nullptr && sink_->is_stopped() &&
      sink_->get_audio_stream_info() != this->audio_stream_info_) {
    sink_->set_audio_stream_info(this->audio_stream_info_);
  }
}

size_t TapSpeaker::play(const uint8_t *data, size_t length) {
  this->sync_stream_info_();
  // Only analyze what the sink actually accepted, so retried chunks are not counted twice.
  const size_t written = sink_ ? sink_->play(data, length) : length;
  this->analyze_(data, written);
  return written;
}

#ifdef USE_ESP32
size_t TapSpeaker::play(const uint8_t *data, size_t length, TickType_t ticks_to_wait) {
  this->sync_stream_info_();
  const size_t written = sink_ ? sink_->play(data, length, ticks_to_wait) : length;
  this->analyze_(data, written);
  return written;
}
#endif

}  // namespace speaker_tap
}  // namespace esphome
