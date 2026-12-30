#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::nba_games {

// One game as the app maps it (tessera-plugin.yaml, fetch "day"). Fixed fields: a night is one block of memory.
struct Game {
  uint32_t at = 0;                          // tip-off, seconds since 1970
  char home[6]{}, away[6]{};                // LAL
  char home_score[5]{}, away_score[5]{};
  char clock[8]{};                          // what is left of the quarter, 8:45
  char tv[64]{};                            // the channels in the US, "NBC, Spectrum Sports Net"
  uint8_t quarter = 0;
  bool live = false, half = false;
};

// The games of one night, by its date in the US.
struct Night {
  uint32_t day = 0;          // days since 1970
  uint32_t asked = 0;        // the question that is out, 0 for none
  uint32_t asked_at = 0;
  uint32_t due = 0;          // when to ask again
  bool heard = false, failed = false;
  tessera::List<Game> games;
};

constexpr int NIGHTS = 7;

// The plugin holds the schedule, so all its tiles on a screen share one set of questions.
class NbaGames : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void on_message(JsonObjectConst message) override;

  // A tile on the glass wants the first `nights` nights from `now` on: asks for what is missing or old, one at a time.
  void want(int nights, uint32_t now);
  // Night `i` from today, nullptr before the first want().
  const Night *night(int i) const { return i < static_cast<int>(nights_.size()) ? &nights_[i] : nullptr; }

 private:
  tessera::List<Night> nights_;
};

}  // namespace esphome::nba_games
