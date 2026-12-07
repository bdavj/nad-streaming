#include "display.h"

#include "amp_protocol.h"

std::string quality_text(sendspin::SendspinCodecFormat codec, uint32_t rate, uint8_t bits) {
  const char* name = "?";
  switch (codec) {
    case sendspin::SendspinCodecFormat::FLAC: name = "FLAC"; break;
    case sendspin::SendspinCodecFormat::OPUS: name = "OPUS"; break;
    case sendspin::SendspinCodecFormat::PCM: name = "PCM"; break;
    default: break;
  }
  std::string khz = std::to_string(rate / 1000);
  if (const uint32_t frac = (rate % 1000) / 100; rate % 1000 != 0) khz += "." + std::to_string(frac);
  return std::string(name) + " " + std::to_string(bits) + "/" + khz;
}

Display::Display(AmpPort& amp, size_t max_field_bytes) : amp_(amp), max_(max_field_bytes) {}

void Display::send_field(Field& f, const char* key) {
  if (!f.cur) return;
  amp_.send(key, *f.cur);
  f.sent = f.cur;
}

void Display::set(Field& f, const char* key, std::string v) {
  f.cur = std::move(v);
  if (enabled_ && f.cur != f.sent) send_field(f, key);
}

void Display::set_enabled(bool on) {
  if (on == enabled_) return;
  enabled_ = on;
  if (on) refresh();
}

void Display::set_track(const TrackInfo& t) {
  set(title_, "UI.Title", sanitize_text(t.title, max_));
  set(artist_, "UI.Artist", sanitize_text(t.artist, max_));
  set(album_, "UI.Album", sanitize_text(t.album, max_));
  set(total_, "UI.TotalTime", t.duration_ms && *t.duration_ms > 0 ? std::to_string(*t.duration_ms / 1000) : "-1");
}

void Display::set_playing(bool playing) { set(state_, "UI.PlayState", playing ? "Play" : "Pause"); }

void Display::set_progress_ms(uint32_t ms) { set(time_, "UI.PlayTime", std::to_string(ms / 1000)); }

void Display::set_quality(std::string text) { set(quality_, "UI.Quality", sanitize_text(text, max_)); }

void Display::clear() {
  set(title_, "UI.Title", "");
  set(artist_, "UI.Artist", "");
  set(album_, "UI.Album", "");
  set(total_, "UI.TotalTime", "-1");
  set(time_, "UI.PlayTime", "0");
}

void Display::refresh() {
  if (!enabled_) return;
  send_field(title_, "UI.Title");
  send_field(artist_, "UI.Artist");
  send_field(album_, "UI.Album");
  send_field(total_, "UI.TotalTime");
  send_field(state_, "UI.PlayState");
  send_field(time_, "UI.PlayTime");
  send_field(quality_, "UI.Quality");
}
