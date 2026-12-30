#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::nba_games {

// One game as the app maps it (tessera-plugin.yaml, fetch "day"). Fixed fields: a night is one block of memory.
struct Game {
  char id[12]{};                            // ESPN's number of the game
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

// What the card shows of one team.
struct Side {
  char score[5]{}, record[8]{}, split[8]{};      // split: at home for the home team, on the road for the other
  char best[3][24]{}, value[3][8]{};             // points, rebounds, assists: who, and how many
  int16_t lines[8]{};                            // the points of each quarter
  uint8_t periods = 0;
};

// The game the card shows.
struct Details {
  Game game;                 // as the tile had it, then as the answers say
  uint32_t asked[2]{};       // the questions that are out: "game" and "teams"
  uint32_t asked_at = 0;
  bool heard[2]{}, failed = false, over = false;
  char arena[48]{}, city[24]{}, note[48]{};
  Side side[2];              // away, home
};

constexpr int NIGHTS = 7;

class GameCard;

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

  // The card of a game: which one, and what is known of it.
  void open(const Game &game, int tile);
  void want_details(uint32_t now);
  const Details &details() const { return details_; }

 private:
  friend class GameCard;
  bool hear_details(uint32_t re, JsonObjectConst message);

  Details details_;
  GameCard *card_ = nullptr;
  tessera::List<Night> nights_;
};

}  // namespace esphome::nba_games
