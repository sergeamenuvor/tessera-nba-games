#include "nba_games.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

namespace esphome::nba_games {

using tessera::Font;
namespace ui = tessera::ui;

static constexpr uint32_t DAY = 86400;
// A night belongs to the day it starts on in the US. Nine hours behind UTC that day ends at 4 or 5 in the morning in
// New York, after the last game on the west coast.
static constexpr uint32_t US_NIGHT = 9 * 3600;
static constexpr uint32_t MINUTE = 60, PATIENCE = 20;
static constexpr uint32_t LONGEST = 4 * 3600;   // a game still "to come" this long after its start is not coming

static uint32_t us_day(uint32_t epoch) { return (epoch - US_NIGHT) / DAY; }

template<size_t N> static void keep(char (&out)[N], JsonVariantConst value) { snprintf(out, N, "%s", value | ""); }

// The teams' names as people say them. They are not in the answer the app sends: a full night would not fit in one
// message beside the channels.
static const char *team_name(const char *team) {
  static constexpr const char *NAMES[][2] = {
      {"ATL", "Hawks"}, {"BOS", "Celtics"}, {"BKN", "Nets"}, {"CHA", "Hornets"}, {"CHI", "Bulls"}, {"CLE", "Cavaliers"},
      {"DAL", "Mavericks"}, {"DEN", "Nuggets"}, {"DET", "Pistons"}, {"GS", "Warriors"}, {"HOU", "Rockets"},
      {"IND", "Pacers"}, {"LAC", "Clippers"}, {"LAL", "Lakers"}, {"MEM", "Grizzlies"}, {"MIA", "Heat"}, {"MIL", "Bucks"},
      {"MIN", "Timberwolves"}, {"NO", "Pelicans"}, {"NY", "Knicks"}, {"OKC", "Thunder"}, {"ORL", "Magic"},
      {"PHI", "76ers"}, {"PHX", "Suns"}, {"POR", "Trail Blazers"}, {"SAC", "Kings"}, {"SA", "Spurs"}, {"TOR", "Raptors"},
      {"UTAH", "Jazz"}, {"WSH", "Wizards"}};
  for (const auto &n : NAMES)
    if (!strcmp(n[0], team)) return n[1];
  return team;
}

// ---- The schedule ----

void NbaGames::want(int count, uint32_t now) {
  if (!now) return;
  count = std::min(count, NIGHTS);
  const uint32_t today = us_day(now);
  // Nights that are over go; what is known of the others stays.
  while (!nights_.empty() && nights_.front().day != today) nights_.erase(nights_.begin());
  while (static_cast<int>(nights_.size()) < count) {
    Night n;
    n.day = today + nights_.size();
    nights_.push_back(std::move(n));
  }
  for (auto &n : nights_) {
    if (!n.asked) continue;
    if (now < n.asked_at + PATIENCE) return;   // one question at a time
    n.asked = 0;
    n.failed = true;
    n.due = now + MINUTE;
  }
  for (int i = 0; i < count; ++i) {
    Night &n = nights_[i];
    bool playing = false;
    for (const auto &g : n.games) playing |= g.live || g.at <= now;
    // While a game is on, every minute; else what the last answer said.
    if (now < n.due && !(playing && now >= n.asked_at + MINUTE)) continue;
    const time_t noon = static_cast<time_t>(n.day) * DAY + DAY / 2;
    struct tm t {};
    gmtime_r(&noon, &t);
    char date[16];
    strftime(date, sizeof date, "%Y%m%d", &t);
    JsonDocument request;
    request["ask"] = "fetch:day";
    request["data"]["day"] = date;
    n.asked = tessera::send(this, request.as<JsonObjectConst>());
    n.asked_at = now;
    if (!n.asked) n.due = now + 5;   // the app is not there yet
    return;
  }
}

void NbaGames::on_message(JsonObjectConst message) {
  const uint32_t re = message["re"] | 0u;
  if (!re) return;
  for (auto &n : nights_) {
    if (n.asked != re) continue;
    n.asked = 0;
    n.failed = !(message["ok"] | false);
    n.due = n.asked_at + (n.failed ? MINUTE : n.day == nights_.front().day ? 15 * MINUTE : 60 * MINUTE);
    if (!n.failed) {
      n.heard = true;
      n.games.clear();
      for (JsonObjectConst item : message["result"]["items"].as<JsonArrayConst>()) {
        Game g;
        g.at = item["at"] | 0u;
        if (!g.at || us_day(g.at) != n.day) continue;
        const bool a_home = !strcmp(item["side"] | "home", "home");
        const char *h = a_home ? "a" : "b", *w = a_home ? "b" : "a";
        const char *hs = a_home ? "as" : "bs", *ws = a_home ? "bs" : "as";
        keep(g.home, item[h]), keep(g.away, item[w]);
        keep(g.home_score, item[hs]), keep(g.away_score, item[ws]);
        keep(g.clock, item["c"]);
        g.quarter = item["q"] | 0;
        g.live = !strcmp(item["state"] | "", "in");
        g.half = g.quarter == 2 && !strcmp(g.clock, "0.0");
        for (const char *key : {"t", "u", "v"}) {
          const char *channel = item[key] | "";
          if (!*channel || !strcmp(channel, "ERADM") || strstr(channel, "Radio")) continue;   // ESPN's radio
          if (!strcmp(channel, "NBA League Pass")) channel += 4;
          const size_t used = strlen(g.tv);
          if (used + strlen(channel) + 3 > sizeof g.tv) break;
          snprintf(g.tv + used, sizeof g.tv - used, "%s%s", used ? ", " : "", channel);
        }
        n.games.push_back(g);
      }
    }
    tessera::refresh();
    return;
  }
}

// ---- The tile ----

// The logo of a team, in the look the screen has. A plain address on ESPN's own picture host.
static std::string logo(const char *team) {
  std::string name;
  for (const char *c = team; *c; ++c) name += static_cast<char>(*c >= 'A' && *c <= 'Z' ? *c + 32 : *c);
  return std::string("https://a.espncdn.com/i/teamlogos/nba/") + (theme::dark ? "500-dark/" : "500/") + name + ".png";
}

// The next game as a scoreboard: the two logos with the tip-off or the score between them. On a taller tile the games
// after it follow under it, on a wide one beside it. A screen that shows no pictures has the team's letters on a badge
// where the logo would be, and so has a logo that did not come yet.
class GamesTile : public tessera::Tile {
 public:
  explicit GamesTile(NbaGames *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    width_ = c.width;
    height_ = c.height;
    for (JsonVariantConst pick : c.options["teams"].as<JsonArrayConst>()) {
      const char *team = pick["value"] | "";
      if (*team && teams_n_ < 8) snprintf(teams_[teams_n_++], sizeof teams_[0], "%s", team);
    }
    pictures_ = ui::pictures();
    title_h_ = ui::line_height(Font::TITLE);
    body_h_ = ui::line_height(Font::BODY);
    gap_ = ui::px(ui::large() ? 8 : 4);
    small_ = c.columns < 2;

    // Where the scoreboard ends and the list starts.
    hero_w_ = width_;
    hero_h_ = height_;
    int list_x = 0, list_y = 0, list_h = 0;
    const int row = title_h_ + (small_ ? 2 : 1) * body_h_ + gap_;
    if (c.columns >= 3 && c.rows >= 2 && width_ * 10 >= height_ * 14) {
      hero_w_ = width_ * 42 / 100;
      list_x = hero_w_ + 4 * gap_;
      list_h = height_;
    } else if (c.rows >= 2) {
      const int least = body_h_ + ui::line_height(Font::DIGITS) + title_h_;
      hero_h_ = std::min(std::max(least, height_ * 38 / 100), ui::mm(32));
      if (small_) hero_h_ = std::max(hero_h_, width_ * 60 / 100);
      list_y = hero_h_ + 2 * gap_;
      list_h = height_ - list_y;
      if (list_h < row) {
        list_h = 0;
        hero_h_ = height_;
      }
    }

    make(hero_[0], c.parent, Font::TITLE);
    make(hero_[1], c.parent, Font::TITLE);
    for (int i = 0; i < 2; ++i) {
      name_[i] = label(c.parent, Font::TITLE, theme::INK, LV_TEXT_ALIGN_CENTER);
      number_[i] = label(c.parent, Font::DIGITS, theme::INK, i ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_RIGHT);
      dot_[i] = ui::block(c.parent, theme::INK);
      lv_obj_set_style_radius(dot_[i], ui::px(2), 0);
    }
    top_ = label(c.parent, Font::BODY, theme::MUTED, LV_TEXT_ALIGN_CENTER);
    tv_ = label(c.parent, Font::BODY, theme::MUTED, LV_TEXT_ALIGN_CENTER);
    note_ = ui::text(c.parent, Font::BODY, theme::MUTED);
    lv_obj_set_style_text_align(note_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_size(note_, width_, std::min(height_, 2 * body_h_));
    lv_obj_set_pos(note_, 0, std::max(0, (height_ - 2 * body_h_) / 2));
    if (!list_h) return;

    // The list: rows with logos as long as there are places for them, then rows of one line.
    list_w_ = width_ - list_x;
    int y = list_y;
    const int with_logos = std::min(LOGO_ROWS, list_h / row);
    const int plain_h = title_h_ + gap_;
    int plain = std::min(PLAIN_ROWS, (list_h - with_logos * row - gap_) / plain_h);
    if (small_ || with_logos < LOGO_ROWS) plain = 0;
    plain = std::max(0, plain);
    // What is left over opens the rows a little.
    const int left = list_h - with_logos * row - plain * plain_h;
    const int air = std::min(left / std::max(1, with_logos), row / 2);
    for (int i = 0; i < with_logos + plain; ++i) {
      Row r;
      r.full = i < with_logos;
      r.x = list_x;
      r.y = y;
      r.h = r.full ? row + air : plain_h;
      y += r.h;
      r.line = ui::block(c.parent, theme::LINE);
      lv_obj_set_style_radius(r.line, 0, 0);
      const bool first = !i && list_x;   // beside the scoreboard nothing stands above the first row
      lv_obj_set_size(r.line, list_w_, first || (!r.full && i > with_logos) ? 0 : std::max(1, ui::px(1)));
      lv_obj_set_pos(r.line, r.x, r.y);
      if (r.full) {
        make(r.mark[0], c.parent, Font::BODY);
        make(r.mark[1], c.parent, Font::BODY);
      }
      r.teams = label(c.parent, r.full ? Font::TITLE : Font::BODY, theme::INK, LV_TEXT_ALIGN_LEFT);
      r.time = label(c.parent, r.full ? Font::TITLE : Font::BODY, theme::INK, LV_TEXT_ALIGN_RIGHT);
      if (small_) r.tv = label(c.parent, Font::BODY, theme::MUTED, LV_TEXT_ALIGN_CENTER);
      r.day = label(c.parent, Font::BODY, theme::MUTED, r.full ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_RIGHT);
      rows_.push_back(r);
    }
  }

  void on_state(JsonObjectConst) override {}

  void on_tick(uint32_t now) override {
    // As many nights as it takes to fill the tile, and no more: the next is asked once the ones before it are known.
    const size_t room = 1 + rows_.size();
    next_.clear();
    int nights = 1;
    bool heard = true, failed = false;
    for (int i = 0; i < NIGHTS && now; ++i) {
      nights = i + 1;
      const Night *n = plugin_->night(i);
      if (!n || !n->heard || n->day != us_day(now) + i) {
        heard = false;
        failed = n && n->failed;
        break;
      }
      for (const auto &g : n->games)
        if (next_.size() < room && mine(g) && (g.live || g.at + LONGEST > now)) next_.push_back(g);
      if (next_.size() >= room) break;
    }
    plugin_->want(nights, now);
    const char *why = !next_.empty() ? nullptr : failed ? "failed" : !heard || !now ? "waiting" : "none";
    ui::set_text(note_, why ? plugin_->text(why) : "");
    paint_hero(why ? nullptr : &next_[0]);
    for (size_t i = 0; i < rows_.size(); ++i) paint_row(rows_[i], i + 1 < next_.size() ? &next_[i + 1] : nullptr);
  }

  void on_theme() override {
    ui::set_color(note_, theme::MUTED);
    ui::set_color(tv_, theme::MUTED);
    for (auto &m : hero_) recolor(m);
    for (auto &n : name_) ui::set_color(n, theme::INK);
    for (auto &r : rows_) {
      ui::set_color(r.time, theme::INK);
      if (r.tv) ui::set_color(r.tv, theme::MUTED);
      lv_obj_set_style_bg_color(r.line, ui::color(theme::LINE), 0);
      if (r.full) recolor(r.mark[0]), recolor(r.mark[1]);
      ui::set_color(r.day, theme::MUTED);
      ui::set_color(r.teams, theme::INK);
    }
    // The texts and the logos of the other look.
    on_tick(tessera::epoch());
  }

  void on_picture(lv_obj_t *place, tessera::PictureState state) override {
    auto heard = [&](Mark &m) {
      if (m.place != place) return;
      m.shown = state == tessera::PictureState::SHOWN;
      see(m);
    };
    for (auto &m : hero_) heard(m);
    for (auto &r : rows_)
      if (r.full) heard(r.mark[0]), heard(r.mark[1]);
  }

 private:
  static constexpr int LOGO_ROWS = 3;    // with the scoreboard the eight places for pictures a tile has
  static constexpr int PLAIN_ROWS = 8;

  // A team's logo, and the badge with its letters that stands there without one.
  struct Mark {
    lv_obj_t *badge{}, *letters{}, *place{};
    bool on = false, shown = false;
  };
  struct Row {
    lv_obj_t *line{}, *teams{}, *time{}, *day{}, *tv{};
    Mark mark[2];
    int x = 0, y = 0, h = 0;
    bool full = false;
  };

  static lv_obj_t *label(lv_obj_t *parent, Font face, theme::Role role, lv_text_align_t align) {
    lv_obj_t *l = ui::label(parent, face, role);
    lv_obj_set_style_text_align(l, align, 0);
    return l;
  }

  static void put(lv_obj_t *o, int x, int y, int w, int h) {
    lv_obj_set_size(o, std::max(0, w), std::max(0, h));
    lv_obj_set_pos(o, x, y);
  }

  void make(Mark &m, lv_obj_t *parent, Font face) {
    m.badge = ui::block(parent, theme::TRACK);
    m.letters = label(m.badge, face, theme::INK, LV_TEXT_ALIGN_CENTER);
    if (!pictures_) return;
    m.place = ui::picture(parent, tessera::Placeholder::NONE);
    lv_obj_set_style_radius(m.place, 0, 0);
  }

  static void see(Mark &m) { lv_obj_set_style_opa(m.badge, m.on && !m.shown ? LV_OPA_COVER : LV_OPA_TRANSP, 0); }

  static void recolor(Mark &m) {
    lv_obj_set_style_bg_color(m.badge, ui::color(theme::TRACK), 0);
    ui::set_color(m.letters, theme::INK);
  }

  // `team` "" for nothing there. `w` x `h`: a logo's square; a badge is as wide as its letters need.
  void show(Mark &m, const char *team, int x, int y, int w, int h) {
    m.on = *team;
    if (m.on) {
      const int badge_h = std::min(h, ui::line_height(Font::TITLE) + gap_);
      put(m.badge, x, y + (h - badge_h) / 2, w, badge_h);
      put(m.letters, 0, 0, w, ui::line_height(Font::BODY));
      ui::set_font(m.letters, Font::BODY);
      lv_obj_center(m.letters);
      ui::set_text(m.letters, team);
      if (m.place) put(m.place, x + (w - h) / 2, y, h, h);
    }
    if (m.place) ui::set_picture(m.place, m.on ? logo(team) : std::string(), tessera::Fit::CONTAIN);
    see(m);
  }

  bool mine(const Game &g) const {
    for (int i = 0; i < teams_n_; ++i)
      if (!strcmp(teams_[i], g.home) || !strcmp(teams_[i], g.away)) return true;
    return !teams_n_;
  }

  std::string day(const Game &g) const {
    const int32_t days = tessera::days_from_today(g.at);
    return days <= 0 ? plugin_->text("today") : days == 1 ? tessera::days_text(1) : tessera::date_text(g.at);
  }

  // As many of its channels as `room` pixels hold, the national one first; "" when not even that one fits.
  static std::string channels(const Game &g, int room) {
    std::string tv = g.tv;
    while (!tv.empty() && ui::text_width(tv, Font::BODY) + ui::px(4) > room) {
      const size_t comma = tv.rfind(", ");
      tv.resize(comma == std::string::npos ? 0 : comma);
    }
    return tv;
  }
  // The day with the channels behind it, on one line.
  static std::string with_channels(const std::string &when, const Game &g, int room) {
    const std::string tv = channels(g, room - ui::text_width(when + " \u00b7 ", Font::BODY));
    return tv.empty() ? when : when + " \u00b7 " + tv;
  }

  // How far a live game is: "Q3 8:45", "Half", "OT 2:10".
  std::string progress(const Game &g) const {
    if (g.half) return plugin_->text("half");
    if (!g.quarter) return plugin_->text("live");
    const std::string part = g.quarter > 4 ? plugin_->text("overtime") : tessera::format(plugin_->text("quarter"), g.quarter);
    return part + " " + g.clock;
  }

  // The tip-off or the score, in two halves around a colon or a dash of our own: the largest digits have neither.
  void paint_numbers(const std::string &a, const std::string &b, bool live, int x, int y, int w, int h) {
    Font face = Font::TITLE;
    // By its shape, not its digits, so the size does not jump as the score goes up.
    const std::string wide = live ? "000" : "00";
    int sep = 0, half = 0;
    for (Font f : {Font::DIGITS, Font::VALUE, Font::HEADLINE, Font::TITLE}) {
      face = f;
      sep = std::max(ui::px(8), ui::line_height(f) * (live ? 45 : 30) / 100);
      half = ui::text_width(wide, f) + 2;
      if (2 * half + sep <= w && ui::line_height(f) <= h) break;
    }
    const int lh = ui::line_height(face), top = y + (h - lh) / 2, mid = x + w / 2;
    const int lead = live ? atoi(a.c_str()) - atoi(b.c_str()) : 0;
    const std::string *text[] = {&a, &b};
    for (int i = 0; i < 2; ++i) {
      ui::set_font(number_[i], face);
      put(number_[i], i ? mid + sep / 2 : mid - sep / 2 - half, top, half, lh);
      ui::set_text(number_[i], *text[i]);
      // Who is behind is quieter.
      ui::set_color(number_[i], (i ? lead > 0 : lead < 0) ? theme::MUTED : theme::INK);
      const int d = std::max(2, lh / 11);
      if (live) put(dot_[i], mid - lh / 8, top + lh / 2 - d / 2, i ? 0 : lh / 4, d);
      else put(dot_[i], mid - d / 2, top + lh * (i ? 64 : 40) / 100 - d / 2, d, d);
      lv_obj_set_style_bg_color(dot_[i], ui::color(live ? theme::MUTED : theme::INK), 0);
    }
  }

  void paint_hero(const Game *g) {
    if (!g) {
      show(hero_[0], "", 0, 0, 0, 0);
      show(hero_[1], "", 0, 0, 0, 0);
      for (int i = 0; i < 2; ++i) {
        ui::set_text(name_[i], "");
        ui::set_text(number_[i], "");
        put(dot_[i], 0, 0, 0, 0);
      }
      ui::set_text(top_, "");
      ui::set_text(tv_, "");
      return;
    }
    std::string a = g->away_score, b = g->home_score, when = g->live ? progress(*g) : day(*g);
    if (!g->live) {
      // "02:30", or "8:30 PM" whose last part goes beside the day.
      const std::string time = tessera::clock_text(g->at);
      const size_t colon = time.find(':');
      a = colon == std::string::npos ? time : time.substr(0, colon);
      b = colon == std::string::npos ? "" : time.substr(colon + 1, 2);
      if (colon != std::string::npos && time.size() > colon + 3) when = time.substr(colon + 3) + ", " + when;
      if (when[0] == ' ') when.erase(0, 1);
    }
    ui::set_text(top_, when);
    ui::set_tone(top_, g->live ? tessera::Tone::ALERT : tessera::Tone::NORMAL, theme::MUTED);
    const char *team[] = {g->away, g->home}, *name[] = {team_name(g->away), team_name(g->home)};

    if (small_) {
      // One column: the logos at the sides, the number under them, the day at the foot.
      int num_h = title_h_;
      const int need = pictures_ ? hero_h_ * 40 / 100 : title_h_;   // what the logos keep
      for (Font f : {Font::VALUE, Font::HEADLINE})
        if (hero_h_ - body_h_ - ui::line_height(f) + ui::px(4) >= need) {
          num_h = ui::line_height(f);
          break;
        }
      const int most = std::max(title_h_, hero_h_ - num_h - body_h_);
      const int side = std::min(most, width_ * 38 / 100);
      const int w = pictures_ ? side : std::max(side, ui::text_width("UTAH", Font::BODY) + 2 * gap_);
      const int all = side + num_h + body_h_, y = std::max(0, (hero_h_ - all) / 2);
      const int inset = std::max(0, (width_ / 2 - w) / 2);
      show(hero_[0], team[0], inset, y, w, side);
      show(hero_[1], team[1], width_ - inset - w, y, w, side);
      ui::set_text(name_[0], "");
      ui::set_text(name_[1], "");
      paint_numbers(a, b, g->live, 0, y + side, width_, num_h);
      put(top_, 0, y + side + num_h, width_, body_h_);
      ui::set_text(top_, with_channels(when, *g, width_));
      ui::set_text(tv_, "");
      return;
    }
    // Wide: a column per team at the sides, the number in the middle with the day over it.
    const bool named = hero_h_ >= 2 * title_h_ + gap_ && pictures_;
    const int col = hero_w_ * (hero_w_ < width_ ? 30 : 28) / 100;
    const int side = std::min({hero_h_ - (named ? title_h_ + gap_ / 2 : 0), col, ui::mm(26)});
    const int block = side + (named ? title_h_ + gap_ / 2 : 0), y = std::max(0, (hero_h_ - block) / 2);
    for (int i = 0; i < 2; ++i) {
      const int x = i ? hero_w_ - col : 0;
      if (pictures_) {
        show(hero_[i], team[i], x + (col - side) / 2, y, side, side);
        ui::set_text(name_[i], !named ? "" : ui::text_width(name[i], Font::TITLE) <= col ? name[i] : team[i]);
        put(name_[i], x, y + side + gap_ / 2, col, title_h_);
      } else {   // letters say who plays: the badge, and the name under it where it fits
        const int badge = title_h_ + gap_, both = badge + (hero_h_ >= badge + body_h_ ? body_h_ : 0);
        const int w = ui::text_width("UTAH", Font::BODY) + 3 * gap_, by = (hero_h_ - both) / 2;
        show(hero_[i], team[i], x + (col - w) / 2, by, w, badge);
        ui::set_font(name_[i], Font::BODY);
        ui::set_text(name_[i], both > badge ? name[i] : "");
        put(name_[i], x, by + badge, col, body_h_);
      }
    }
    const int mid = hero_w_ - 2 * col, digits = ui::line_height(Font::DIGITS);
    // The channels under the number, or behind the day where the tile is too low for a line of their own.
    const bool own = *g->tv && hero_h_ >= 2 * body_h_ + ui::line_height(Font::VALUE);
    const int num_h = std::min(digits, hero_h_ - (own ? 2 : 1) * body_h_), all = (own ? 2 : 1) * body_h_ + num_h;
    const int top = std::max(0, (hero_h_ - all) / 2);
    put(top_, col, top, mid, body_h_);
    if (!own) ui::set_text(top_, with_channels(when, *g, mid));
    ui::set_text(tv_, own ? channels(*g, mid) : std::string());
    put(tv_, col, own ? top + body_h_ + num_h : top, mid, body_h_);
    paint_numbers(a, b, g->live, col, top + body_h_, mid, num_h);
  }

  void paint_row(Row &r, const Game *g) {
    lv_obj_set_style_opa(r.line, g ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    if (!g) {
      if (r.full) show(r.mark[0], "", 0, 0, 0, 0), show(r.mark[1], "", 0, 0, 0, 0);
      ui::set_text(r.teams, "");
      ui::set_text(r.time, "");
      ui::set_text(r.day, "");
      if (r.tv) ui::set_text(r.tv, "");
      return;
    }
    const Font face = r.full ? Font::TITLE : Font::BODY;
    const int lh = ui::line_height(face);
    const std::string time = g->live ? std::string(g->away_score) + " - " + g->home_score : tessera::clock_text(g->at);
    const std::string when = g->live ? progress(*g) : day(*g);
    const std::string brief = std::string(g->away) + " @ " + g->home;
    const std::string names = std::string(team_name(g->away)) + " @ " + team_name(g->home);
    ui::set_text(r.time, time);
    ui::set_text(r.day, when);
    ui::set_tone(r.day, g->live ? tessera::Tone::ALERT : tessera::Tone::NORMAL, theme::MUTED);
    const int time_w = ui::text_width(time, face) + 2;
    if (!r.full) {
      // One line: who, and at the right the day and the time.
      const int y = r.y + (r.h - lh) / 2;
      const int slot = std::max(time_w, ui::text_width("00:00", face) + 2);
      const int free = list_w_ - slot - 5 * gap_;
      // The channel stands before the day, so the days stay under each other.
      const std::string tv = channels(*g, free - ui::text_width(brief + when + " \u00b7 ", Font::BODY));
      const std::string right = tv.empty() ? when : tv + " \u00b7 " + when;
      const int day_w = ui::text_width(right, Font::BODY) + 2, room = list_w_ - slot - day_w - 3 * gap_;
      ui::set_text(r.day, right);
      put(r.time, r.x + list_w_ - slot, y, slot, lh);
      put(r.day, r.x + list_w_ - slot - 2 * gap_ - day_w, y, day_w, lh);
      ui::set_text(r.teams, ui::text_width(names, face) <= room ? names : brief);
      put(r.teams, r.x, y, room, lh);
      return;
    }
    if (small_) {
      // Narrow: logo, time, logo.
      const int side = std::min(r.h - 2 * gap_, list_w_ * 23 / 100), y = r.y + (r.h - side) / 2;
      const int w = pictures_ ? side : std::max(side, ui::text_width("UTAH", Font::BODY) + gap_);
      show(r.mark[0], g->away, r.x, y, w, side);
      show(r.mark[1], g->home, r.x + list_w_ - w, y, w, side);
      const int room = list_w_ - 2 * w - gap_;
      const std::string tv = channels(*g, room);
      const int ty = r.y + (r.h - lh - (tv.empty() ? 1 : 2) * body_h_) / 2;
      ui::set_text(r.tv, tv);
      put(r.tv, r.x + w + gap_ / 2, ty + lh + body_h_, room, body_h_);
      ui::set_text(r.teams, "");
      put(r.time, r.x + w + (room + gap_ - time_w) / 2, ty, time_w, lh);
      const int day_w = std::min(room, ui::text_width(when, Font::BODY) + 2);
      put(r.day, r.x + w + (room + gap_ - day_w) / 2, ty + lh, day_w, body_h_);
      return;
    }
    // The two logos, who plays with the day under it, and the time at the right.
    const int side = std::min(r.h - 2 * gap_, ui::mm(11)), y = r.y + (r.h - side) / 2;
    const int w = pictures_ ? side : ui::text_width("UTAH", Font::BODY) + gap_;
    show(r.mark[0], g->away, r.x, y, w, side);
    show(r.mark[1], g->home, r.x + w + gap_ / 2, y, w, side);
    const int x = r.x + 2 * w + gap_ / 2 + 2 * gap_, room = r.x + list_w_ - time_w - gap_ - x;
    const int ty = r.y + (r.h - lh - body_h_) / 2;
    const std::string shorter = pictures_ ? brief : std::string(team_name(g->home));
    ui::set_text(r.teams, ui::text_width(names, face) <= room ? names : shorter);
    put(r.teams, x, ty, room, lh);
    ui::set_text(r.day, with_channels(when, *g, room));
    put(r.day, x, ty + lh, room, body_h_);
    put(r.time, r.x + list_w_ - time_w, r.y + (r.h - lh) / 2, time_w, lh);
  }

  NbaGames *plugin_;
  int width_ = 0, height_ = 0, hero_w_ = 0, hero_h_ = 0, list_w_ = 0, title_h_ = 0, body_h_ = 0, gap_ = 0, teams_n_ = 0;
  bool pictures_ = false, small_ = false;
  char teams_[8][6]{};
  Mark hero_[2];
  lv_obj_t *name_[2]{}, *number_[2]{}, *dot_[2]{}, *top_{}, *tv_{}, *note_{};
  tessera::List<Row> rows_;
  tessera::List<Game> next_;
};

void NbaGames::setup() {
  add_tile("games", [this]() { return new GamesTile(this); });
}

}  // namespace esphome::nba_games
