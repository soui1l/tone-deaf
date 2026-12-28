// Archived 2026-12-24: ,ow / /ow is off, and nothing here is built. To bring it back, uncomment "#define OVERWATCH" in bot.cpp:
// the OW(...) parts there put it back into the / menu, ,cmds and the short names. Included by bot.cpp, inside its namespace.
// ---------------------------------------------------------------- Overwatch (OverFast: Blizzard's public career pages, no key)
// Those pages have no match history, and nothing public ties a Steam account to a BattleTag: a Steam name is looked for
// among the Battle.net names, and only shown when exactly one player has it.
const std::string kOw = "https://overfast-api.tekrop.fr";
std::wstring OwRank(const J& r, int* order = nullptr) {   // {"division":"silver","tier":4} -> "Silver 4"; order: higher = better
    static const char* div[] = {"bronze", "silver", "gold", "platinum", "emerald", "diamond", "master", "grandmaster", "ultimate"};
    std::string d = r["division"].s;
    if (d.empty()) return L"";
    if (order) for (int i = 0; i < 9; i++) if (d == div[i]) *order = i * 5 + 6 - (int)r["tier"].n;
    if (d == "ultimate") d = "champion";   // its name in the game
    d[0] = (char)toupper((unsigned char)d[0]);
    return W(d) + L" " + N(r["tier"].n);
}

// ",ow name#1234": ranks, win rate, KDA and most played heroes. ",ow comp name#1234": the same for competitive only.
// ",ow heroes name#1234": the ten most played heroes. All as a picture saved to png (runs in the --card helper).
Reply Overwatch(Bot& b, const std::wstring& arg, bool slash, const std::wstring& png) {
    std::wstring who, view, tag;
    if (!BotOwId(arg, &who, &view))
        return Say(slash ? L"Type a BattleTag like `Name#1234`, a Steam name or a Steam profile link." : L"Type a BattleTag, Steam name or Steam profile link: `,ow Name#1234`, `,ow comp Name#1234` or `,ow heroes Name#1234`");
    auto digits = [](const std::wstring& s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](wchar_t ch) { return ch >= L'0' && ch <= L'9'; }); };
    auto failed = [](int code) { return Say(code == 429 || code == 503 ? L"Too many Overwatch lookups right now. Try again in a minute." : Failed(L"the Overwatch stats service", code)); };
    std::string out, id;
    int code = 0;
    size_t h = who.rfind(L'#');
    if (h != std::wstring::npos && h > 0 && digits(who.substr(h + 1))) {
        tag = who.substr(h); who = Trim(who.substr(0, h));
        id = Url(who) + "-" + U8(tag.substr(1));
    } else {
        bool number = digits(who);   // never a BattleTag: those start with a letter
        if (number || who.rfind(L"id/", 0) == 0) {   // a Steam ID or link: Steam's own page tells the name
            b.Web("https://steamcommunity.com/" + (number ? "profiles/" + std::to_string(_wcstoui64(who.c_str(), nullptr, 10) + 76561197960265728ull) : "id/" + Url(who.substr(3))) + "?xml=1", &out);
            const std::string mark = "<steamID><![CDATA[";
            size_t p = out.find(mark), e = p == std::string::npos ? p : out.find("]]>", p);
            if (e == std::string::npos) return Say(L"Couldn't find that Steam profile. A BattleTag always works: `Name#1234`");
            who = Trim(W(out.substr(p + mark.size(), e - p - mark.size())));
        }
        if ((code = b.Web(kOw + "/players?limit=1&name=" + Url(who), &out)) != 200) return failed(code);
        J found = ParseJson(out);
        int n = (int)found["total"].n;
        if (n != 1 || found["results"].a.empty())
            return Say((n ? N(n) + L" Overwatch players are called **" + Md(who) + L"**." : L"No public Overwatch profile is called **" + Md(who) + L"** (capital letters count, and private ones can't be found by name).") +
                       L" Overwatch doesn't show which Steam account a player uses, so type the BattleTag: `Name#1234`");
        id = found["results"].a[0]["blizzard_id"].s;
    }
    code = b.Web(kOw + "/players/" + id + "/summary", &out);
    const std::wstring open = L"Blizzard only shares ranks and stats from public profiles. If it's yours: in Overwatch, set Options > Social > Career Profile Visibility to Public.";
    if (code == 404 || code == 422) {   // private. Blizzard answers the same for a BattleTag nobody has
        J err = ParseJson(out);
        double next = (err["error"].t == J::Obj ? err["error"] : err)["next_check_at"].n;   // OverFast keeps a "not found" until then
        Reply r = Say(L"**Private profile**\n" + open + L"\n\nAlready public? Check the BattleTag (capital letters count)." + (next > 0 ? L" Just changed it? It's looked up again <t:" + N(next) + L":R>." : L""));
        r.e.title = Md(who + tag);
        return r;
    }
    if (code != 200) return failed(code);
    J sum = ParseJson(out), st;
    if ((code = b.Web(kOw + "/players/" + id + "/stats/summary" + (view == L"comp" ? "?gamemode=competitive" : ""), &out)) != 200) return failed(code);
    st = ParseJson(out);
    const J &g = st["general"], &avg = g["average"], &tot = g["total"], &pc = sum["competitive"]["pc"], &ranks = pc.t == J::Obj ? pc : sum["competitive"]["console"];
    Sheet s;
    s.name = W(sum["username"].s); s.tag = tag; s.banner = sum["namecard"].s;
    std::wstring best;
    int top = 0;
    for (const char* q : {"tank", "damage", "support", "open"}) {
        int order = 0;
        std::wstring rk = OwRank(ranks[q], &order);
        if (order > top) { top = order; best = rk; s.rank = ranks[q]["rank_icon"].s; }
    }
    auto role = [&](const char* q) { std::wstring rk = OwRank(ranks[q]); return rk.empty() ? std::wstring(L"Unranked") : rk; };
    Reply r;
    r.e.title = Md(s.name + tag);
    r.e.url = L"https://overwatch.blizzard.com/en-us/career/" + W(id) + L"/";
    r.e.thumb = W(sum["avatar"].s);
    if (tag.empty()) r.e.footer = L"Found by name. Not the right player? Use the BattleTag.";
    std::wstring rank = best.empty() ? L"Unranked" : best;
    if (g["games_played"].n < 1) {
        r.e.desc = view == L"comp" ? L"Rank **" + rank + L"**\nNo competitive matches to show." : L"**Private profile, or no matches yet**\n" + open;
        return r;
    }
    J heroes = ParseJson(Cached(b, kOw + "/heroes"));
    std::vector<Tally> played;
    for (auto& [key, x] : st["heroes"].o) {
        if (x["games_played"].n < 1) continue;
        const J &t = x["total"], *info = &J::None();
        for (auto& p : heroes.a) if (p["key"].s == key) info = &p;
        played.push_back({W((*info)["name"].s.empty() ? key : (*info)["name"].s), (*info)["portrait"].s, (int)x["games_played"].n, (int)x["games_won"].n, (int)x["games_lost"].n,
                          t["eliminations"].n, t["deaths"].n, t["assists"].n, t["damage"].n, x["time_played"].n / 600});
    }
    double n = g["games_played"].n;
    std::wstring wl = N(g["games_won"].n) + L"W " + N(g["games_lost"].n) + L"L";
    s.line = rank;
    s.line2 = std::wstring(view == L"comp" ? L"Competitive" : L"Quick Play and Competitive") + L" \u00b7 " + N(n) + L" matches \u00b7 " + N(g["time_played"].n / 3600) + L" hours";
    if (view != L"heroes")
        s.tiles = {{L"Tank", role("tank"), L""}, {L"Damage", role("damage"), L""}, {L"Support", role("support"), L""}, {L"Win rate", Pct(g["games_won"].n, n), wl},
                   {L"KDA", F(g["kda"].n, 2), F(tot["eliminations"].n / n, 1) + L" / " + F(tot["deaths"].n / n, 1) + L" / " + F(tot["assists"].n / n, 1) + L" a match"},
                   {L"Eliminations", F(avg["eliminations"].n, 1), L"every 10 minutes"}, {L"Damage done", Souls(avg["damage"].n), L"every 10 minutes"}, {L"Healing", Souls(avg["healing"].n), L"every 10 minutes"}};
    Most(s, played, L"Damage/10 min", view == L"heroes" ? 10 : 3);
    r.e.desc = L"[See the full profile on Blizzard's site](" + r.e.url + L")";
    if (DrawSheet(b, s, png)) { r.e.image = L"attachment://card.png"; r.e.thumb.clear(); } else r.e.desc = Plain(s) + r.e.desc;
    return r;
}
