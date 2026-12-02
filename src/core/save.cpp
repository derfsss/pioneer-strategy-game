#include "core/save.hpp"

#include <sstream>

namespace pio {

namespace {
constexpr const char* kMagic = "PIONEER-SAVE";
constexpr int kVersion = 5; // 2 added the AI level, 3 the hand limit, 4 the board set-up, 5 play styles
} // namespace

std::string saveGame(const Game& g) {
    std::ostringstream o;
    o << kMagic << ' ' << kVersion << '\n';
    o << "seed " << g.seed << '\n';
    o << "rules " << g.rules.vpToWin << ' ' << (g.rules.combinedTradeBuild ? 1 : 0) << ' ' << g.rules.handLimit << ' ' << g.rules.boardSetup
      << ' ' << g.rules.presetMap << ' ' << (g.rules.beginnerStart ? 1 : 0) << ' '
      << (g.rules.aiStyles ? 1 : 0) << '\n';
    o << "players " << g.players.size() << '\n';
    for (const Player& p : g.players) o << (p.ai ? 1 : 0) << ' ' << p.aiLevel << ' ' << p.name << '\n';
    o << "actions " << g.history.size() << '\n';
    for (const Action& a : g.history) {
        o << int(a.type) << ' ' << a.player << ' ' << a.a << ' ' << a.b;
        for (int v : a.h1) o << ' ' << v;
        for (int v : a.h2) o << ' ' << v;
        o << '\n';
    }
    return o.str();
}

bool loadGame(const std::string& text, Game& out, std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    std::istringstream in(text);
    std::string word;
    int version = 0;
    if (!(in >> word >> version) || word != kMagic) return fail("not a save file");
    if (version < 1 || version > kVersion) return fail("unsupported save version");
    std::uint64_t seed = 0;
    if (!(in >> word >> seed) || word != "seed") return fail("missing seed");
    RuleSet rules;
    int combined = 1;
    if (!(in >> word >> rules.vpToWin >> combined) || word != "rules") return fail("missing rules");
    rules.combinedTradeBuild = combined != 0;
    if (version >= 3 && !(in >> rules.handLimit)) return fail("missing hand limit");
    rules.boardSetup = 0; // before version 4: the original set-up
    if (version >= 4) {
        int beginner = 0;
        if (!(in >> rules.boardSetup >> rules.presetMap >> beginner)) return fail("missing board set-up");
        rules.beginnerStart = beginner != 0;
    }
    int styles = 0; // before version 5: no play styles
    if (version >= 5 && !(in >> styles)) return fail("missing play styles");
    rules.aiStyles = styles != 0;
    size_t n = 0;
    if (!(in >> word >> n) || word != "players" || n < 2 || n > static_cast<size_t>(kMaxPlayers))
        return fail("bad player list");
    std::vector<PlayerSetup> ps;
    for (size_t i = 0; i < n; ++i) {
        PlayerSetup s;
        int ai = 0;
        if (!(in >> ai)) return fail("bad player");
        if (version >= 2 && !(in >> s.aiLevel)) return fail("bad player");
        std::getline(in, s.name);
        if (!s.name.empty() && s.name[0] == ' ') s.name.erase(0, 1);
        s.ai = ai != 0;
        ps.push_back(s);
    }
    size_t count = 0;
    if (!(in >> word >> count) || word != "actions") return fail("missing actions");
    Game g = newGame(ps, seed, rules);
    for (size_t i = 0; i < count; ++i) {
        Action a;
        int type = 0;
        if (!(in >> type >> a.player >> a.a >> a.b)) return fail("truncated action list");
        for (int& v : a.h1) in >> v;
        for (int& v : a.h2) in >> v;
        if (!in) return fail("truncated action list");
        if (type < 0 || type > int(Act::EndTurn)) return fail("bad action");
        a.type = static_cast<Act>(type);
        if (!apply(g, a)) return fail("save does not replay (illegal action)");
    }
    // The events are kept: the game screen shows them as the log (without replaying sounds).
    out = std::move(g);
    return true;
}

} // namespace pio
