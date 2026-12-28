// The clip bot's server commands: moderation (,ban ,kick ,time ,role ,purge), set-up with a prompt (,autorole ,giveaway ,ticketsetup
// ,vcsetup), people's own voice channels (,vc), ,botmsg and ,serverstats. The rest is in bot_manage.h. Part of bot.cpp, inside its namespace: nothing else
// includes this. Who may use one is decided by the rights they have in that server (Where), never by being the bot's owner (,purge: either).
// Everything here works on Discord's side; what has to survive a restart is in bot.json next to the exe (Store).

constexpr unsigned long long kKick = 2, kBan = 4, kAdmin = 8, kChannels = 0x10, kServerRight = 0x20, kSee = 0x400, kWrite = 0x800, kMessages = 0x2000, kLinks = 0x4000, kFiles = 0x8000, kHistory = 0x10000,
                             kPingAll = 0x20000, kConnect = 0x100000, kRoles = 0x10000000, kTimeOut = 1ull << 40;
// What only mods may do. The rest: audit log, insights, voice (mute, deafen, move), nicknames, webhooks, emojis, events, threads.
constexpr unsigned long long kModRights = kKick | kBan | kAdmin | kChannels | kServerRight | kMessages | kPingAll | kRoles | kTimeOut | 0x80 | 0x80000 | 0x1C00000 | 0x8000000 | 0x60000000 | 1ull << 33 | 1ull << 34;
int64_t UnixNow() { return _time64(nullptr); }

// ---------------------------------------------------------------- JSON to send
std::string Ob(std::initializer_list<std::pair<const char*, std::string>> kv) {   // the values are JSON already; empty ones are left out
    std::string o;
    for (auto& x : kv) if (!x.second.empty()) o += (o.empty() ? "\"" : ",\"") + std::string(x.first) + "\":" + x.second;
    return "{" + o + "}";
}
std::string Ar(const std::vector<std::string>& v) { std::string o; for (auto& x : v) o += (o.empty() ? "" : ",") + x; return "[" + o + "]"; }
std::string Ids(const std::vector<std::string>& v) { std::string o; for (auto& x : v) o += (o.empty() ? "" : ",") + Js(x); return "[" + o + "]"; }
std::string Num64(unsigned long long n) { return "\"" + std::to_string(n) + "\""; }
std::vector<std::string> Strs(const J& a) { std::vector<std::string> v; for (auto& x : a.a) v.push_back(x.s); return v; }
bool Has(const std::vector<std::string>& v, const std::string& x) { return std::find(v.begin(), v.end(), x) != v.end(); }


// ---------------------------------------------------------------- what is remembered (bot.json)
struct Give { std::string guild, channel, host, dm; std::wstring prize; int winners = 1; int64_t ends = 0; std::vector<std::string> in; std::map<std::string, std::wstring> more; };   // more: see ,giveaway edit
struct Desk { std::string guild, category; std::vector<std::string> mods; std::vector<std::pair<std::wstring, std::wstring>> kinds; std::string channel; };   // a ticket panel; kinds: name, what it's for
struct Ticket { std::string guild, user, by; std::wstring kind; std::vector<std::string> mods; std::wstring about; };                                          // by: the mod who claimed it
struct Mute { std::string guild, user; int64_t end = 0, until = 0; };   // a time-out longer than Discord's 28 days. end 0: until a mod removes it; until: what Discord has now
struct Room { std::string guild, owner; };
struct Hub { std::string channel, category, panel; };   // panel: the text channel with the commands
using Kinds = std::vector<std::pair<std::wstring, std::wstring>>;   // ticket options: name, what it's for
struct GiveDraft { std::string channel, host, dm, role; std::wstring prize; int winners = 1; int64_t secs = 86400; std::wstring look; };   // host, dm: "" = not shown; secs: how long, or over kMoment: when it ends
struct DeskDraft { std::string channel; std::wstring title, text; std::vector<std::string> mods; Kinds kinds; };   // also ,reactionrole setup: its kinds are an emoji and the role it gives
struct Store {
    std::mutex m;
    std::wstring file;          // "": bot.json next to the exe
    bool loaded = false, known = false;   // known: the servers the bot may be in have been written down
    std::set<std::string> guilds;                  // the whitelist (Guard)
    std::map<std::string, std::string> autorole;   // server -> role
    std::map<std::string, std::map<std::string, std::wstring>> conf;   // server -> what it set up (bot_fields.h) and what goes with that: "case:000012", "sticky:<channel>"
    bool dirty = false;                            // conf has changes that can wait for the next Tick (levels)
    std::set<std::string> sticky_due;              // "server channel" whose sticky message has to move down. Not saved
    std::map<std::string, Hub> hubs;               // server -> "join to create"
    std::map<std::string, Room> rooms;             // voice channel -> whose it is
    std::map<std::string, Give> gives;             // message -> giveaway
    std::map<std::string, Desk> desks;             // message -> ticket panel
    std::map<std::string, Ticket> tickets;         // channel -> ticket
    std::vector<Mute> mutes;
    std::map<std::string, GiveDraft> give_drafts;  // message -> a set-up that's open. Not saved, like the next one: after a restart it's typed again
    std::map<std::string, DeskDraft> desk_drafts, react_drafts;
    std::map<std::string, Give> done_gives;        // giveaways that were drawn, for a reroll. Not saved either
    std::map<std::string, std::string> voice;      // "server user" -> the voice channel they're in. Not saved: Discord says so on every connection

    std::wstring File() const { return file.empty() ? ExeDir() + L"\\bot.json" : file; }
    void Load() {   // under m, like the rest
        if (loaded) return;
        loaded = true;
        J j = ParseJson(ReadAll(File()));
        known = j["guilds"].t == J::Arr;
        for (auto& x : j["guilds"].a) guilds.insert(x.s);
        for (auto& x : j["autorole"].o) autorole[x.first] = x.second.s;
        for (auto& x : j["conf"].o) for (auto& y : x.second.o) conf[x.first][y.first] = W(y.second.s);
        for (auto& x : j["hubs"].o) hubs[x.first] = {x.second["channel"].s, x.second["category"].s, x.second["panel"].s};
        for (auto& x : j["rooms"].o) rooms[x.first] = {x.second["guild"].s, x.second["owner"].s};
        for (auto& x : j["giveaways"].o) {
            const J& g = x.second;
            gives[x.first] = {g["guild"].s, g["channel"].s, g["host"].s, g["dm"].s, W(g["prize"].s), std::max(1, (int)g["winners"].n), (int64_t)g["ends"].n, Strs(g["in"]), {}};
            for (auto& y : g["more"].o) gives[x.first].more[y.first] = W(y.second.s);
        }
        for (auto& x : j["panels"].o) {
            Desk d{x.second["guild"].s, x.second["category"].s, Strs(x.second["mods"]), {}, x.second["channel"].s};
            for (auto& k : x.second["kinds"].a) d.kinds.push_back({W(k["name"].s), W(k["text"].s)});
            desks[x.first] = d;
        }
        for (auto& x : j["tickets"].o) tickets[x.first] = {x.second["guild"].s, x.second["user"].s, x.second["by"].s, W(x.second["kind"].s), Strs(x.second["mods"]), W(x.second["about"].s)};
        for (auto& x : j["timeouts"].a) mutes.push_back({x["guild"].s, x["user"].s, (int64_t)x["end"].n, (int64_t)x["until"].n});
    }
    void Save() {   // ponytail: the whole file each time. Fine for a few servers; a database when it grows past some MB
        dirty = false;
        auto map = [](auto& m, auto&& f) { std::string o; for (auto& x : m) o += (o.empty() ? "" : ",\n  ") + Js(x.first) + ":" + f(x.second); return "{" + o + "}"; };
        std::vector<std::string> mu;
        for (auto& x : mutes) mu.push_back(Ob({{"guild", Js(x.guild)}, {"user", Js(x.user)}, {"end", std::to_string(x.end)}, {"until", std::to_string(x.until)}}));
        std::string all = Ob({
            {"guilds", known ? Ids({guilds.begin(), guilds.end()}) : ""},
            {"autorole", map(autorole, [](auto& x) { return Js(x); })},
            {"conf", map(conf, [&](auto& x) { return map(x, [](auto& y) { return Jw(y); }); })},
            {"hubs", map(hubs, [](auto& x) { return Ob({{"channel", Js(x.channel)}, {"category", Js(x.category)}, {"panel", Js(x.panel)}}); })},
            {"rooms", map(rooms, [](auto& x) { return Ob({{"guild", Js(x.guild)}, {"owner", Js(x.owner)}}); })},
            {"giveaways", map(gives, [&](auto& x) { return Ob({{"guild", Js(x.guild)}, {"channel", Js(x.channel)}, {"host", Js(x.host)}, {"dm", Js(x.dm)}, {"prize", Jw(x.prize)},
                                                              {"winners", std::to_string(x.winners)}, {"ends", std::to_string(x.ends)}, {"in", Ids(x.in)}, {"more", x.more.empty() ? "" : map(x.more, [](auto& y) { return Jw(y); })}}); })},
            {"panels", map(desks, [](auto& x) { std::vector<std::string> k; for (auto& y : x.kinds) k.push_back(Ob({{"name", Jw(y.first)}, {"text", Jw(y.second)}}));
                                                return Ob({{"guild", Js(x.guild)}, {"category", Js(x.category)}, {"mods", Ids(x.mods)}, {"kinds", Ar(k)}, {"channel", x.channel.empty() ? "" : Js(x.channel)}}); })},
            {"tickets", map(tickets, [](auto& x) { return Ob({{"guild", Js(x.guild)}, {"user", Js(x.user)}, {"by", Js(x.by)}, {"kind", Jw(x.kind)}, {"mods", Ids(x.mods)}, {"about", Jw(x.about)}}); })},
            {"timeouts", Ar(mu)}});
        const std::wstring part = File() + L".part";   // whole or not at all
        if (!WriteAll(part, all) || !MoveFileExW(part.c_str(), File().c_str(), MOVEFILE_REPLACE_EXISTING)) Log("bot: couldn't save bot.json (%lu)", GetLastError());
    }
};
Store& Mem() { static Store* s = new Store; return *s; }   // never destroyed: bot threads are detached
struct Kept {   // Mem(), locked and loaded, for as long as this lives. Never across a call to Discord.
    std::lock_guard<std::mutex> l{Mem().m};
    Kept() { Mem().Load(); }
    Store* operator->() { return &Mem(); }
};

template <class T> void Draft(std::map<std::string, T> Store::* in, const std::string& id, const T& x) {   // the newest 50 stay
    if (id.empty()) return;
    Kept k; auto& m = Mem().*in; m[id] = x;
    if (m.size() > 50) m.erase(m.begin());
}
template <class T> bool Take(std::map<std::string, T> Store::* in, const std::string& id, T* x) {   // out of the list: two quick presses on Start start one
    Kept k; auto& m = Mem().*in; auto it = m.find(id);
    if (it == m.end()) return false;
    *x = it->second; m.erase(it); return true;
}

template <class F> void Go(Bot& b, F f) {   // on its own thread (in the self-test: right here)
#ifdef TD_SELFTEST
    if (b.fake) return f();
#endif
    (void)b;
    std::thread(f).detach();
}

// ---------------------------------------------------------------- who asks, and what they may do
struct Place { J g; bool ok = false, boss = false; int code = 0; std::string id, user; unsigned long long can = 0; int top = 0; };   // the server; boss: owns it; can: their rights; top: their highest role
int Top(const J& g, const std::vector<std::string>& roles) { int t = 0; for (auto& r : g["roles"].a) if (Has(roles, r["id"].s)) t = std::max(t, (int)r["position"].n); return t; }
const std::string& UserOf(const J& d) { const std::string &a = d["member"]["user"]["id"].s, &c = d["author"]["id"].s; return !a.empty() ? a : !c.empty() ? c : d["user"]["id"].s; }
unsigned long long Faked(const std::string& g, const std::vector<std::string>& roles);   // bot_setup.h: ,access fake
// Worked out from the server's roles every time. (A / command brings its own list, but that one has what a single channel allows mixed in.)
Place Where(Bot& b, const J& d) {
    Place p;
    std::string out;
    p.id = d["guild_id"].s; p.user = UserOf(d);
    if (p.id.empty() || p.user.empty() || (p.code = b.Rest("GET", "/guilds/" + p.id, "", &out)) != 200) return p;
    p.g = ParseJson(out); p.ok = true;
    p.boss = p.g["owner_id"].s == p.user;
    std::vector<std::string> mine = Strs(d["member"]["roles"]);
    p.top = Top(p.g, mine);
    for (auto& r : p.g["roles"].a) if (r["id"].s == p.id || Has(mine, r["id"].s)) p.can |= strtoull(r["permissions"].s.c_str(), nullptr, 10);
    if (p.boss || (p.can & kAdmin)) p.can = ~0ull; else p.can |= Faked(p.id, mine);
    return p;
}
std::wstring Why(const Bot& b, const J& d, int code) {   // Discord said no
    if (code == 403) return L"The bot isn't allowed to do that here.\n" + GiveRights(b, d) + L", drag its role above the others in Server Settings > Roles, then try again.";
    return code ? L"Discord refused that (it answered " + N(code) + L")." : L"Couldn't reach Discord. Try again in a moment.";
}

// ---------------------------------------------------------------- answers to a / command, a button, a menu or a prompt
void Back(Bot& b, const J& d, int type, const std::string& data = "") { b.Rest("POST", "/interactions/" + d["id"].s + "/" + d["token"].s + "/callback", Ob({{"type", std::to_string(type)}, {"data", data}})); }
void Hush(Bot& b, const J& d) { Back(b, d, 4, "{" + kPainting + ",\"flags\":64}"); }   // "paint is painting", and then Tell: only they see it
void Whisper(Bot& b, const J& d, const std::wstring& t, const std::string& rows = "[]") { Back(b, d, 4, Msg(Say(t).e) + ",\"components\":" + rows + ",\"flags\":64}"); }
void Whisper2(Bot& b, const J& d, const std::wstring& t) { b.Rest("POST", "/webhooks/" + b.app + "/" + d["token"].s, Msg(Say(t).e) + ",\"flags\":64}"); }   // after the first answer
void Swap(Bot& b, const J& d, const std::wstring& t) {   // the message whose button or menu was used becomes just this text
    if (!((int)d["message"]["flags"].n & 32768)) return Back(b, d, 7, Msg(Say(t).e) + ",\"components\":[]}");
    Panel p; p.parts = {t};
    Back(b, d, 7, Edited(PanelMsg(b, p)));
}
std::wstring Above(const J& m) { return W(m["components"].a.empty() || m["components"].a[0]["type"].n != 10 ? m["content"].s : m["components"].a[0]["content"].s); }   // the text over a panel (who it pinged), to keep it when the panel changes
std::wstring TitleOf(const J& m) {   // a panel's title, as it was given to PanelMsg
    std::wstring o;
    for (auto& c : m["components"].a) for (auto& x : c["components"].a) if (o.empty() && x["content"].s.rfind("## ", 0) == 0) {
        const std::wstring s = W(x["content"].s);
        for (size_t i = 3; i < s.size() && s[i] != L'\n'; i++) { if (s[i] == L'\\' && i + 1 < s.size()) i++; o += s[i]; }
    }
    return o;
}
std::string Row(const std::string& all) { return "{\"type\":1,\"components\":[" + all + "]}"; }
std::string Ask(const char* label, const char* about, const std::string& what) { return Ob({{"type", "18"}, {"label", Js(label)}, {"description", *about ? Js(about) : ""}, {"component", what}}); }   // one line of a prompt
std::string TextBox(const char* id, bool big, int max, bool must, const std::string& value = "", const char* hint = "") {
    return Ob({{"type", "4"}, {"custom_id", Js(id)}, {"style", big ? "2" : "1"}, {"max_length", std::to_string(max)}, {"required", must ? "true" : "false"}, {"value", value.empty() ? "" : Js(value)}, {"placeholder", *hint ? Js(hint) : ""}});
}
// The menus in a panel.
std::string Menu(int type, const char* id, const char* hint, int least, int most, const std::vector<std::string>& now) {   // 5 a person, 6 a role, 8 a channel. now: what is picked
    std::vector<std::string> v;
    for (auto& x : now) if (!x.empty()) v.push_back(Ob({{"id", Js(x)}, {"type", type == 5 ? "\"user\"" : type == 6 ? "\"role\"" : "\"channel\""}}));
    return Row(Ob({{"type", std::to_string(type)}, {"custom_id", Js(id)}, {"placeholder", Js(hint)}, {"min_values", std::to_string(least)}, {"max_values", std::to_string(most)}, {"channel_types", type == 8 ? "[0,5]" : ""}, {"default_values", v.empty() ? "" : Ar(v)}}));
}
struct Choice { std::wstring label, value, about; bool on; };
std::string Choose(const char* id, const std::vector<Choice>& all, int most = 1) {
    std::vector<std::string> o;
    for (auto& x : all) o.push_back(Ob({{"label", Jw(x.label)}, {"value", Jw(x.value)}, {"description", x.about.empty() ? "" : Jw(x.about.substr(0, 100))}, {"default", x.on ? "true" : ""}}));
    return Row(Ob({{"type", "3"}, {"custom_id", Js(id)}, {"min_values", "1"}, {"max_values", std::to_string(std::min<int>(most, (int)o.size()))}, {"options", Ar(o)}}));
}
// A set-up's setting as a small button: pressing it opens its menu under the buttons, pressing it again shuts it. (Discord draws every menu as wide as
// the panel and never two in a line; only buttons fit side by side.) set: "ga" or "tk"; open: whose menu is there now; missing: it still has to be picked.
std::string Opens(const std::string& set, const std::string& what, const char* label, const std::string& open, bool missing = false) {
    return Button(open == what || missing ? 1 : 2, label, set + " menu" + (open == what ? "" : " " + what));
}
std::string Ready(const char* label, const char* id, bool ok) { return Ob({{"type", "2"}, {"style", "3"}, {"label", Js(label)}, {"custom_id", Js(id)}, {"disabled", ok ? "" : "true"}}); }   // Start, once nothing is missing
void Gone(Bot& b, const J& d) { b.Rest("DELETE", "/webhooks/" + b.app + "/" + d["token"].s + "/messages/@original", ""); }   // the message whose button was pressed (after answering 6)
void Prompt(Bot& b, const J& d, const std::string& id, const char* title, const std::vector<std::string>& asks) { Back(b, d, 9, Ob({{"custom_id", Js(id)}, {"title", Js(title)}, {"components", Ar(asks)}})); }
const J& Filled(const J& d, const char* id) { for (auto& x : d["data"]["components"].a) if (x["component"]["custom_id"].s == id) return x["component"]; return J::None(); }
std::string First(const J& d) { const J& v = d["data"]["values"]; return v.a.empty() ? "" : v.a[0].s; }   // what was picked in a menu

// ---------------------------------------------------------------- reading a command
std::wstring OptText(const J& v) { return v.t == J::Num ? N(v.n) : W(v.s); }
std::wstring Opt(const J& d, const char* name) { for (auto& o : d["data"]["options"].a) if (o["name"].s == name) return Trim(OptText(o["value"])); return L""; }
std::wstring LineOf(const J& d, const BotCmd& c, std::initializer_list<const char*> names) {   // a / command's options in this order, so both kinds are read the same way
    if (!Slash(d)) return c.arg;
    std::wstring o;
    for (auto n : names) o += L" " + Opt(d, n);
    return Trim(o);
}
bool IsId(const std::string& s) { return s.size() >= 17 && s.size() <= 20 && s.find_first_not_of("0123456789") == std::string::npos; }
std::wstring Word(std::wstring& s) {   // the first word, in small letters; s keeps the rest
    const size_t e = s.find_first_of(L" \n\t"); const std::wstring w = Low(s.substr(0, e)); s = e == std::wstring::npos ? L"" : Trim(s.substr(e)); return w;
}
std::string TakeId(std::wstring& s, bool role = false) {   // a mention or an ID at the start of s, which keeps the rest
    size_t i = 0;
    if (role ? s.rfind(L"<@&", 0) == 0 : s.rfind(L"<@", 0) == 0 && s.rfind(L"<@&", 0) != 0) i = role || s.rfind(L"<@!", 0) == 0 ? 3 : 2;
    size_t e = i;
    while (e < s.size() && s[e] >= L'0' && s[e] <= L'9') e++;
    if (e - i < 17 || e - i > 20 || (i ? e >= s.size() || s[e] != L'>' : e < s.size() && !iswspace(s[e]))) return "";
    std::string id = U8(s.substr(i, e - i));
    s = Trim(s.substr(e + (i ? 1 : 0)));
    return id;
}
// Who a command is about, at the start of s, which keeps the rest: a mention, an ID, or just their name (username, display name or nickname, also with
// spaces in it). The longest name that fits wins; a username, which only one person has, goes before the names people pick themselves. guess: the start
// of a name is enough too. keep: how many words after it aren't the name. "": nobody, and why is in no (empty when there's no name at all).
std::string TakeWho(Bot& b, const std::string& guild, std::wstring& s, bool guess, size_t keep, std::wstring* no) {
    std::string id = TakeId(s), out;
    if (!id.empty()) return id;
    const size_t from = s.rfind(L"@", 0) == 0;   // "@name" typed, not picked from Discord's list
    std::vector<size_t> ends;   // where each word ends
    for (size_t i = from + 1; i <= s.size(); i++) if ((i == s.size() || iswspace(s[i])) && !iswspace(s[i - 1])) ends.push_back(i);
    if (ends.size() <= keep || s[from] == L'<') return "";
    std::vector<J> all;
    if (b.Rest("GET", "/guilds/" + guild + "/members?limit=1000", "", &out) == 200) all = ParseJson(out).a;   // needs Server Members
    if ((all.empty() || all.size() == 1000) && b.Rest("GET", "/guilds/" + guild + "/members/search?limit=1000&query=" + Url(s.substr(from, ends[0] - from)), "", &out) == 200)   // or a big server: who starts with that
        for (auto& m : ParseJson(out).a) all.push_back(m);
    size_t best = 0, end = 0; std::map<std::string, std::wstring> fits;   // ID -> username
    for (auto& m : all) for (int kind = 0; kind < 3; kind++) {
        const J& u = m["user"]; const std::wstring name = Low(W(!kind ? u["username"].s : kind == 1 ? u["global_name"].s : m["nick"].s));
        for (size_t w = 0; w + keep < ends.size() && !name.empty(); w++) {
            const std::wstring t = Low(s.substr(from, ends[w] - from));
            const size_t good = name == t ? 1000 + w * 2 + !kind : guess && name.rfind(t, 0) == 0 ? 1 + w : 0;
            if (!good || good < best) continue;
            if (good > best) fits.clear();
            best = good; end = ends[w]; fits[u["id"].s] = W(u["username"].s);
        }
    }
    if (fits.size() == 1) { s = Trim(s.substr(end)); return fits.begin()->first; }
    if (fits.empty()) *no = std::wstring(L"Nobody here goes by that name. Type their ") + (guess ? L"" : L"whole ") + L"username or display name, or ping them.";
    else { for (auto& x : fits) if (no->size() < 1000) *no += (no->empty() ? L"More than one person fits that: `" : L", `") + x.second + L"`"; *no += L". Type one of these usernames."; }
    return "";
}
// "10m", "1h30m", "2 days", "10" (minutes) at the start of s, which keeps the rest: seconds. 0: it doesn't start with a time. -1: a number that isn't one.
double TakeTime(std::wstring& s) {
    size_t p = 0; double all = 0;
    while (p < s.size() && iswdigit(s[p])) {
        size_t e = p; while (e < s.size() && iswdigit(s[e])) e++;
        if (e - p > 6) return -1;
        double n = _wtoi(s.substr(p, e - p).c_str());
        size_t u = e; while (u < s.size() && s[u] == L' ') u++;
        size_t z = u; while (z < s.size() && iswalpha(s[z])) z++;
        std::wstring w = Low(s.substr(u, z - u));
        double k = 0;
        for (auto& x : {std::pair{L"s sec secs second seconds", 1.0}, std::pair{L"m min mins minute minutes", 60.0}, std::pair{L"h hr hrs hour hours", 3600.0}, std::pair{L"d day days", 86400.0}, std::pair{L"w week weeks", 604800.0}})
            if (!w.empty() && (L" " + std::wstring(x.first) + L" ").find(L" " + w + L" ") != std::wstring::npos) k = x.second;
        if (!k) {
            if (all && p && s[p - 1] == L' ') { while (p && s[p - 1] == L' ') p--; break; }   // "1h 2 a prize": the 2 isn't part of the time
            if (all || (u == e && z > u) || (e < s.size() && !iswspace(s[e]))) return -1;   // "10x", "1h5"
            all = n * 60; p = e; break;   // just a number: minutes
        }
        all += n * k; p = z;
        size_t q = p; while (q < s.size() && s[q] == L' ') q++;
        if (q < s.size() && iswdigit(s[q])) p = q;
    }
    if (p) s = Trim(s.substr(p));
    return p && !all ? -1 : all;
}
std::wstring Span(double secs) {   // 5400 -> "1 hour 30 minutes"
    std::wstring o; int64_t left = (int64_t)secs;
    for (auto& x : {std::pair{L" day", 86400}, std::pair{L" hour", 3600}, std::pair{L" minute", 60}, std::pair{L" second", 1}})
        if (int64_t n = left / x.second) { o += (o.empty() ? L"" : L" ") + std::to_wstring(n) + x.first + (n == 1 ? L"" : L"s"); left %= x.second; }
    return o;
}
std::string Iso(int64_t t) { tm g{}; _gmtime64_s(&g, &t); char b[32]; strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &g); return b; }
std::wstring At(const std::string& user) { return L"<@" + W(user) + L">"; }

// ---------------------------------------------------------------- what a server set up (bot_fields.h), its cases and its logs
std::wstring Conf(const std::string& g, const std::string& key) {
    { Kept k; auto s = k->conf.find(g); if (s != k->conf.end()) { auto v = s->second.find(key); if (v != s->second.end()) return v->second; } }
    for (auto& f : kFields) if (key == f.key) return f.def;
    return L"";
}
bool ConfOn(const std::string& g, const std::string& key) { return Conf(g, key) == L"1"; }
int ConfNum(const std::string& g, const std::string& key) { return _wtoi(Conf(g, key).c_str()); }
std::string ConfId(const std::string& g, const std::string& key) { return U8(Conf(g, key)); }
void SetConf(const std::string& g, const std::string& key, const std::wstring& v, bool later = false) {   // "": as if it was never set
    Kept k; if (v.empty()) k->conf[g].erase(key); else k->conf[g][key] = v;
    if (later) k->dirty = true; else k->Save();
}
std::vector<std::pair<std::string, std::wstring>> Under(const std::string& g, const std::string& start) {   // everything whose key starts like that, without the start
    std::vector<std::pair<std::string, std::wstring>> v;
    Kept k; auto& m = k->conf[g];
    for (auto it = m.lower_bound(start); it != m.end() && it->first.rfind(start, 0) == 0; ++it) v.push_back({it->first.substr(start.size()), it->second});
    return v;
}
void LogTo(Bot& b, const std::string& g, const char* what, const std::wstring& t, std::initializer_list<std::string> about = {}) {   // about: who and where, for ,logs ignore
    const std::string ch = ConfId(g, std::string("log.") + what); const std::wstring col = Conf(g, std::string("logcolor:") + what);
    if (ch.empty()) return;
    for (auto& x : about) if (!x.empty() && !Conf(g, "nolog:" + x).empty()) return;
    Embed e; e.desc = t; std::string em = EmbedJson(e); if (!col.empty()) em.insert(em.size() - 1, ",\"color\":" + U8(col));
    b.Rest("POST", "/channels/" + ch + "/messages", "{\"embeds\":[" + em + "],\"allowed_mentions\":{\"parse\":[]}}");
}
std::string Themed(const J& d, const std::wstring& t) {   // a short answer, the way ,customize theme wants it in this server
    const std::string& g = d["guild_id"].s; const std::wstring col = g.empty() ? L"" : Conf(g, "theme.color"), face = g.empty() ? L"" : Conf(g, "theme.emoji"); Embed e; e.desc = (face.empty() ? L"" : face + L" ") + t; std::string m = Msg(e);
    if (col.size() > 5) if (const size_t at = m.find("}],\"allowed_mentions\""); at != std::string::npos) m.insert(at, ",\"color\":" + std::to_string(wcstol(col.c_str() + (col[0] == L'#'), nullptr, 16)));
    return m;
}
std::wstring Because(const std::wstring& why);
std::string CaseKey(int n) { char k[16]; snprintf(k, sizeof k, "case:%06d", n); return k; }
// One more line in the server's history, and in its mod log. who: their member or user, for the name. Its number.
int AddCase(Bot& b, const J& d, const std::string& g, const std::wstring& what, const std::string& user, const J& who, const std::wstring& why) {
    const J& u = who["user"].t == J::Obj ? who["user"] : who; const std::string mod = UserOf(d); int n;
    {
        Kept k; auto& c = k->conf[g];
        c["cases"] = std::to_wstring(n = _wtoi(c["cases"].c_str()) + 1);
        c[CaseKey(n)] = W(Ob({{"what", Jw(what)}, {"user", Js(user)}, {"name", Js(u["username"].s)}, {"mod", Js(mod)}, {"why", Jw(why.substr(0, 500))}, {"at", std::to_string(UnixNow())}}));
        k->Save();
    }
    LogTo(b, g, "mod", L"**Case " + N(n) + L" \u00b7 " + what + L"**\n" + At(user) + (u["username"].s.empty() ? L"" : L" (" + Md(W(u["username"].s)) + L")") + L" by " + At(mod) + Because(why));
    return n;
}
// What the person and the channel are told, in the server's own words if it has any (,invoke): bot_manage.h
void DmThem(Bot& b, const J& d, Place& p, const wchar_t* what, const std::string& id, const J& m, const std::wstring& why, const std::wstring& ours, bool ban = false, const std::wstring& span = L"");
void SayDone(Bot& b, const J& d, Place& p, const wchar_t* what, const std::string& id, const J& m, const std::wstring& why, const std::wstring& ours, const std::wstring& span = L"");

// ---------------------------------------------------------------- moderation
// The person a command is about, if this one may do that to them: Discord checks only what the bot may do, so who outranks whom is checked here.
bool Target(Bot& b, const J& d, const Place& p, std::wstring& line, const wchar_t* usage, std::string* id, J* member) {
    std::string out;
    std::wstring no;
    *id = TakeWho(b, p.id, line, false, 0, &no);
    if (id->empty()) { Tell(b, d, no.empty() ? usage : no); return false; }
    if (*id == p.user || *id == b.id || *id == p.g["owner_id"].s) { Tell(b, d, *id == p.user ? L"That's you." : *id == b.id ? L"That's me." : L"That's the owner of this server."); return false; }
    int code = b.Rest("GET", "/guilds/" + p.id + "/members/" + *id, "", &out);
    if (code != 200 && code != 404) { Tell(b, d, Why(b, d, code)); return false; }
    if (code == 200) *member = ParseJson(out);
    if (!p.boss && code == 200 && Top(p.g, Strs((*member)["roles"])) >= p.top) { Tell(b, d, L"Their highest role is the same as yours or above it."); return false; }
    return true;
}
std::string Reason(const J& d, const std::wstring& why) {   // for the server's audit log, which would only show the bot
    const J& u = d["author"].t == J::Obj ? d["author"] : d["member"]["user"];
    return Url((W(u["username"].s) + (why.empty() ? L"" : L": " + why)).substr(0, 150));
}
std::wstring Because(const std::wstring& why) { return why.empty() ? L"." : L": " + Md(why.substr(0, 500)); }

void Ban(Bot& b, const J& d, const BotCmd& c, Place& p) {
    std::wstring line = LineOf(d, c, {"user", "reason"}); std::string id; J m;
    if (!Target(b, d, p, line, L"`,ban @someone reason` (the reason is optional)", &id, &m)) return;
    DmThem(b, d, p, L"ban", id, m, line, L"You were banned from", true);
    int code = b.Rest("PUT", "/guilds/" + p.id + "/bans/" + id, "{\"delete_message_seconds\":" + std::to_string(ConfNum(p.id, "ban.days") * 86400) + "}", nullptr, L"", "", Reason(d, line));
    if (code / 100 == 2) AddCase(b, d, p.id, L"Ban", id, m, line);
    if (code / 100 == 2) SayDone(b, d, p, L"ban", id, m, line, L"Banned " + At(id) + Because(line)); else Tell(b, d, Why(b, d, code));
}
void Kick(Bot& b, const J& d, const BotCmd& c, Place& p) {
    std::wstring line = LineOf(d, c, {"user", "reason"}); std::string id; J m;
    if (!Target(b, d, p, line, L"`,kick @someone reason` (the reason is optional)", &id, &m)) return;
    if (m.t != J::Obj) return Tell(b, d, L"They aren't in this server.");
    DmThem(b, d, p, L"kick", id, m, line, L"You were kicked from");
    int code = b.Rest("DELETE", "/guilds/" + p.id + "/members/" + id, "", nullptr, L"", "", Reason(d, line));
    if (code / 100 == 2) AddCase(b, d, p.id, L"Kick", id, m, line);
    if (code / 100 == 2) SayDone(b, d, p, L"kick", id, m, line, L"Kicked " + At(id) + Because(line)); else Tell(b, d, Why(b, d, code));
}

// ---------------------------------------------------------------- channels only some can see
struct Over { std::string id; int type = 0; unsigned long long allow = 0, deny = 0; };   // type: 0 a role (the server's ID: everyone), 1 a person
std::string Overs(const std::vector<Over>& v) { std::vector<std::string> o; for (auto& x : v) o.push_back(Ob({{"id", Js(x.id)}, {"type", std::to_string(x.type)}, {"allow", Num64(x.allow)}, {"deny", Num64(x.deny)}})); return Ar(o); }
std::vector<Over> ReadOvers(const J& ch) {
    std::vector<Over> v;
    for (auto& x : ch["permission_overwrites"].a) v.push_back({x["id"].s, (int)x["type"].n, strtoull(x["allow"].s.c_str(), nullptr, 10), strtoull(x["deny"].s.c_str(), nullptr, 10)});
    return v;
}
Over& OverFor(std::vector<Over>& v, const std::string& id, int type) { for (auto& x : v) if (x.id == id) return x; v.push_back({id, type}); return v.back(); }
void Let(std::vector<Over>& v, const std::string& user, unsigned long long bits) { Over& o = OverFor(v, user, 1); o.allow |= bits; o.deny &= ~bits; }

// ---------------------------------------------------------------- ,purge
// Discord deletes 100 messages at a time, all at once, but only ones younger than two weeks. Older ones go one by one, a second or two each.
struct Slowly { std::mutex m; std::set<std::string> in; };   // the channels where that is going on
Slowly& Old() { static Slowly* s = new Slowly; return *s; }
const wchar_t* const kPurgeKinds[] = {L"bots", L"humans", L"links", L"files", L"images", L"embeds", L"webhooks", L"stickers", L"mentions", L"activity", L"emoji", L"emotes", L"reactions"};
bool Purges(std::wstring line) {   // whether that can follow ,purge: tells ",p 50" and ",p bots" from ",p clutch"
    if (line.empty() || line.rfind(L"<@", 0) == 0 || BotPurgeCount(line)) return true;
    const std::wstring w = Word(line); auto is = [&](auto k) { return w == k; };
    return std::any_of(std::begin(kPurgeKinds), std::end(kPurgeKinds), is) || is(L"contains") || is(L"startswith") || is(L"endswith") || is(L"after") || is(L"upto") || is(L"before") || is(L"between");
}
void Purge(Bot& b, const J& d, const BotCmd& c, Place& p) {   // the newest messages above the command, and the command itself. ",purge bots 100": only those among the last 100
    const std::string channel = d["channel_id"].s, me = d["id"].s, path = "/channels/" + channel + "/messages";
    std::wstring line = c.arg, only, text; std::string who, from, until;   // from: start right above this message; until: stop there
    auto id_of = [](std::wstring w) { const std::string id = U8(w.substr(w.find_last_of(L'/') + 1)); return IsId(id) ? id : std::string(); };
    if (Slash(d)) { only = Opt(d, "only"); text = Low(Opt(d, "contains")); who = U8(Opt(d, "user")); line = Opt(d, "amount"); if (auto t = Low(Opt(d, "startswith")); !t.empty()) { only = L"startswith"; text = t; } if (auto t = Low(Opt(d, "endswith")); !t.empty()) { only = L"endswith"; text = t; } from = id_of(Opt(d, "before")); until = id_of(Opt(d, "after")); }
    else if (line.rfind(L"<@", 0) == 0) who = TakeId(line);
    else if (!line.empty() && iswalpha(line[0])) {
        only = Word(line);
        if (only == L"contains" || only == L"startswith" || only == L"endswith") { text = Low(line); if (only == L"contains") only.clear(); line = text.empty() ? L"0" : L""; }
        else if (only == L"after" || only == L"upto" || only == L"before" || only == L"between") {
            const std::string a = id_of(Word(line)), z = only == L"between" ? id_of(Word(line)) : ""; const bool good = !a.empty() && (only != L"between" || !z.empty());
            if (only == L"before") from = a; else until = a; if (only == L"between") { from = std::max(a, z); until = std::min(a, z); }
            if (only == L"upto") until = std::to_string(strtoull(a.c_str(), nullptr, 10) - 1);   // that one too
            only.clear(); if (!good) line = L"0";
        }
        else if (std::none_of(std::begin(kPurgeKinds), std::end(kPurgeKinds), [&](auto k) { return only == k; })) line = L"0";
        else if (only == L"mentions" && line.rfind(L"<@", 0) == 0) { text = Low(line.substr(0, line.find(L'>') + 1)); only.clear(); TakeId(line); }
    }
    auto wanted = [&](const J& m) {
        const std::string& t = m["content"].s; const std::wstring low = Low(W(t)); auto pic = [&] { for (auto& a : m["attachments"].a) if (a["content_type"].s.rfind("image/", 0) == 0) return true; return false; };
        if ((!who.empty() && m["author"]["id"].s != who) || (!text.empty() && (only == L"startswith" ? low.rfind(text, 0) != 0 : only == L"endswith" ? !low.ends_with(text) : low.find(text) == std::wstring::npos))) return false;
        const bool faces = std::any_of(low.begin(), low.end(), [](wchar_t c2) { return (c2 >= 0xD83C && c2 <= 0xD83E) || (c2 >= 0x2600 && c2 <= 0x27BF); }), own = t.find("<:") != std::string::npos || t.find("<a:") != std::string::npos;
        return only.empty() || only == L"startswith" || only == L"endswith" || (only == L"bots" ? m["author"]["bot"].b : only == L"humans" ? !m["author"]["bot"].b : only == L"links" ? t.find("http") != std::string::npos : only == L"files" ? !m["attachments"].a.empty() : only == L"images" ? pic() : only == L"webhooks" ? !m["webhook_id"].s.empty() :
               only == L"stickers" ? !m["sticker_items"].a.empty() : only == L"mentions" ? !m["mentions"].a.empty() || !m["mention_roles"].a.empty() : only == L"activity" ? m["activity"].t == J::Obj : only == L"emoji" ? faces || own : only == L"emotes" ? own : !m["embeds"].a.empty());
    };
    const int want = BotPurgeCount(line); int seen = 0; std::atomic<int> done{0};
    if (d["guild_id"].s.empty()) return Tell(b, d, L"This only works in a server. In DMs and group chats Discord doesn't let apps delete messages, not even yours.\n\nThe quickest way there: on a PC, hold **Shift**, point at one of your messages and click the red bin. It goes at once, without asking.");
    if (!want) return Tell(b, d, L"`,purge` deletes the last 500 messages here. `,purge 50` deletes the last 50 (500 at most).\n`,purge bots 100` deletes only the bots' among the last 100. That works with `bots` `humans` `links` `files` `images` `embeds` `webhooks` `stickers` `mentions` `activity` `emoji` `emotes` and `@someone`, and `reactions` takes only the reactions.\n`,purge contains word`, `startswith` and `endswith` look at the text. `,purge after link`, `before`, `upto` and `between link link` go by message links.");
    std::vector<std::future<void>> jobs;   // side by side: nothing waits for the last hundred to be gone
    auto job = [&](auto f) {
#ifdef TD_SELFTEST
        if (b.fake) return f();
#endif
        jobs.push_back(std::async(std::launch::async, f));
    };
    std::mutex om; std::vector<std::string> old; std::string before = from.empty() ? me : from, out; int cleared = 0; auto younger = [](const std::string& a, const std::string& z) { return a.size() != z.size() ? a.size() > z.size() : a > z; };
    if (!Slash(d)) job([&] { b.Patient("DELETE", path + "/" + me); });
    while (seen < want && !b.stop) {
        const int ask = std::min(100, want - seen); int got = 0;
        if (b.Rest("GET", path + "?limit=" + std::to_string(ask) + "&before=" + before, "", &out) != 200) break;
        std::vector<std::string> fresh, late;
        for (auto& m : ParseJson(out).a) { got++; before = m["id"].s; if (!until.empty() && !younger(before, until)) { got = 0; break; } if (only == L"reactions") { if (!m["reactions"].a.empty()) cleared += b.Patient("DELETE", path + "/" + before + "/reactions") == 204; } else if (wanted(m)) (BotBulkOk(before, me) ? fresh : late).push_back(before); }
        seen += got;
        if (fresh.size() == 1) late.insert(late.begin(), fresh[0]);   // together starts at two
        else if (fresh.size() > 1) job([&, fresh] {
            int code = b.Patient("POST", path + "/bulk-delete", "{\"messages\":" + Ids(fresh) + "}");
            if (code == 204) done += (int)fresh.size();
            else if (code != 403) { std::lock_guard<std::mutex> l(om); old.insert(old.end(), fresh.begin(), fresh.end()); }   // refused together: one by one
        });
        { std::lock_guard<std::mutex> l(om); old.insert(old.end(), late.begin(), late.end()); }
        if (got < ask) break;   // the top of the channel
    }
    for (auto& j : jobs) j.wait();
    if (only == L"reactions") { const std::wstring t = L"Took the reactions off " + N(cleared) + (cleared == 1 ? L" message." : L" messages."); if (Slash(d)) Tell(b, d, t); else Brief(b, d, t, 5000); return; }
    if (!old.empty()) {   // one by one: the first tells whether the bot may at all
        const int code = b.Patient("DELETE", path + "/" + old[0]);
        done += code == 204; old.erase(old.begin()); if (code == 403) old.clear();
    }
    auto say = [&](int n) { return L"Deleted " + N(n) + (n == 1 ? L" message." : L" messages."); };
    auto end = [&] { Log("bot: ,purge deleted %d messages", (int)done); if (Slash(d)) Tell(b, d, say(done)); else Brief(b, d, say(done), 5000); };
    if (old.empty() && !done) return Tell(b, d, L"Nothing deleted. Either there are no messages above, or the bot isn't in this server or lacks **Manage Messages** in this channel.\n" + GiveRights(b, d) + L", then try again.");
    if (old.empty()) return end();
    bool mine; { std::lock_guard<std::mutex> l(Old().m); mine = Old().in.insert(channel).second; }
    const std::wstring slow = (done ? say(done) + L" " : L"") + N((double)old.size()) + L" more are over two weeks old. Discord makes bots delete those one at a time, a second or two each" + (mine ? L", so they're going now." : L". They're already going.") +
                              L"\n\nIf the whole channel can go, this empties it at once:";
    const std::string button = Buttons(Button(4, "Empty this channel", "pg ask"));
    std::string note;
    if (Slash(d)) Tell(b, d, slow, button);
    else if (b.Rest("POST", path, Msg(Say(slow).e) + ",\"components\":" + button + "}", &out) == 200) note = ParseJson(out)["id"].s;
    if (!mine) { if (!note.empty()) { b.Wait(10000); b.Patient("DELETE", path + "/" + note); } return; }
    auto going = [&] { std::lock_guard<std::mutex> l(Old().m); return Old().in.count(channel) != 0; };   // not once the channel was emptied
    for (auto& id : old) { if (b.stop || !going()) break; int code = b.Patient("DELETE", path + "/" + id); done += code == 204; if (code == 403) break; }
    if (!going()) return;
    { std::lock_guard<std::mutex> l(Old().m); Old().in.erase(channel); }
    if (!note.empty()) b.Patient("DELETE", path + "/" + note);
    end();
}
// The whole channel at once: a new one just like it takes its place, and this one is deleted.
int Renewed(Bot& b, const std::string& g, const std::string& channel, std::string* fresh) {   // Discord's answer
    std::string out; int code = b.Rest("GET", "/channels/" + channel, "", &out);
    if (code != 200) return code;
    const J ch = ParseJson(out); if (ch["guild_id"].s != g) return 404;
    auto num = [&](const char* k) { return std::to_string((long long)ch[k].n); };
    code = b.Rest("POST", "/guilds/" + g + "/channels", Ob({{"name", Jw(W(ch["name"].s))}, {"type", num("type")}, {"topic", ch["topic"].s.empty() ? "" : Jw(W(ch["topic"].s))}, {"nsfw", ch["nsfw"].b ? "true" : ""}, {"rate_limit_per_user", num("rate_limit_per_user")},
                                                            {"parent_id", ch["parent_id"].s.empty() ? "" : Js(ch["parent_id"].s)}, {"position", num("position")}, {"permission_overwrites", Overs(ReadOvers(ch))}}), &out);
    if (code / 100 != 2) return code;
    *fresh = ParseJson(out)["id"].s;
    std::map<std::string, std::wstring> was; { Kept k; was = k->conf[g]; for (auto& x : was) { std::string key = x.first; std::wstring v = x.second; if (const size_t at = key.find(channel); at != std::string::npos) { key.replace(at, channel.size(), *fresh); k->conf[g].erase(x.first); } if (v == W(channel)) v = W(*fresh); if (key != x.first || v != x.second) k->conf[g][key] = v; } k->Save(); }
    code = b.Rest("DELETE", "/channels/" + channel, "");
    if (code / 100 != 2) { b.Rest("DELETE", "/channels/" + *fresh, ""); Kept k; k->conf[g] = was; k->Save(); }
    return code;
}
void Empty(Bot& b, const J& d, const Place& p) {
    const std::string channel = d["channel_id"].s; std::string out, fresh;
    bool kept; { Kept k; kept = k->tickets.count(channel) || std::any_of(k->hubs.begin(), k->hubs.end(), [&](auto& x) { return x.second.panel == channel; }); }
    if (kept) return Tell(b, d, L"Not here: this is a ticket, or the channel with the voice panel.");
    int code = b.Rest("GET", "/channels/" + channel, "", &out); const J ch = ParseJson(out);
    if (code != 200) return Tell(b, d, Why(b, d, code));
    if (ch["type"].n != 0 && ch["type"].n != 5) return Tell(b, d, L"This only works in a normal text channel.");
    code = Renewed(b, p.id, channel, &fresh);
    if (code / 100 != 2) return Tell(b, d, code == 400 ? L"Discord keeps this channel: it's the one for the rules or updates while Community is on." : Why(b, d, code));
    { std::lock_guard<std::mutex> l(Old().m); Old().in.erase(channel); }
    Log("bot: emptied a channel");
    b.Rest("POST", "/channels/" + fresh + "/messages", Oops(L"Emptied by " + At(p.user) + L"."));
}

// Discord's time-outs end after 28 days at most. A longer one, or one without an end, is given for 27 days and renewed (Renew).
constexpr int64_t kMuteMax = 27 * 86400;
int SetMute(Bot& b, const std::string& guild, const std::string& user, int64_t until, const std::string& why = "") {   // 0: take it off
    return b.Rest("PATCH", "/guilds/" + guild + "/members/" + user, "{\"communication_disabled_until\":" + (until ? Js(Iso(until)) : std::string("null")) + "}", nullptr, L"", "", why);
}
void Forget(const std::string& guild, const std::string& user) { Kept k; if (std::erase_if(k->mutes, [&](auto& x) { return x.guild == guild && x.user == user; })) k->Save(); }
void Time(Bot& b, const J& d, const BotCmd& c, Place& p) {
    const wchar_t* usage = L"`,time @someone 10m reason` times someone out: `30s`, `10m`, `2h`, `1d`, `1w`. Without a time it lasts until a mod removes it: `,time @someone off`, or Remove Timeout in Discord.";
    const bool own = Slash(d) && Opt(d, "user").size();   // /time itself; from /mute timeout it comes as if it was typed
    std::wstring line = own ? LineOf(d, c, {"user", "reason"}) : c.arg, when = Low(Opt(d, "time")); std::string id; J m;
    if (!Target(b, d, p, line, usage, &id, &m)) return;
    if (m.t != J::Obj) return Tell(b, d, L"They aren't in this server.");
    if (own ? when == L"off" : Low(line.substr(0, line.find(L' '))) == L"off") {
        if (!own) Word(line);
        int code = SetMute(b, p.id, id, 0, Reason(d, line));
        if (code / 100 != 2) return Tell(b, d, Why(b, d, code));
        Forget(p.id, id); DmThem(b, d, p, L"untimeout", id, m, line, L"Your time-out is over in");
        return SayDone(b, d, p, L"untimeout", id, m, line, L"The time-out of " + At(id) + L" is off.");
    }
    double secs = TakeTime(own ? when : line);
    if (secs < 0 || (own && !when.empty())) return Tell(b, d, usage);   // "ten minutes" must not become a time-out without an end
    int64_t now = UnixNow(), end = secs > 0 ? now + (int64_t)secs : 0, until = end && end - now <= kMuteMax ? end : now + kMuteMax;
    int code = SetMute(b, p.id, id, until, Reason(d, line));
    if (code / 100 != 2) return Tell(b, d, code == 403 && (Rights(b, d) & (kTimeOut | kAdmin)) ? L"Discord doesn't let the bot time them out: they're an administrator, or their role is above the bot's." : Why(b, d, code));
    Forget(p.id, id);
    if (until != end) { Kept k; k->mutes.push_back({p.id, id, end, until}); k->Save(); }
    AddCase(b, d, p.id, L"Time-out", id, m, line);
    DmThem(b, d, p, L"timeout", id, m, line, L"You were timed out in", false, end ? Span(secs) : L"");
    SayDone(b, d, p, L"timeout", id, m, line, L"Timed out " + At(id) + (end ? L" for " + Span(secs) : L" until a mod removes it") + Because(line), end ? Span(secs) : L"");
}
void Renew(Bot& b, int64_t now) {   // the time-outs that Discord would let end too soon
    std::vector<Mute> due;
    { Kept k; for (auto& x : k->mutes) if (x.until - now < kMuteMax - 7 * 86400) due.push_back(x); }
    for (auto& x : due) {
        std::string out;
        int code = b.Rest("GET", "/guilds/" + x.guild + "/members/" + x.user, "", &out);
        if (code != 200) continue;   // not there now, or no connection: looked at again next time
        bool off = ParseJson(out)["communication_disabled_until"].s.empty();
        int64_t until = x.end && x.end - now <= kMuteMax ? x.end : now + kMuteMax;
        if ((off && now < x.until) || (x.end && x.end <= now)) { Forget(x.guild, x.user); continue; }   // a mod took it off, or it's over
        if (SetMute(b, x.guild, x.user, until) / 100 != 2) continue;
        Kept k;
        for (auto& y : k->mutes) if (y.guild == x.guild && y.user == x.user) y.until = until;
        std::erase_if(k->mutes, [&](auto& y) { return y.end && y.until >= y.end; });   // Discord ends the rest itself
        k->Save();
    }
}

std::wstring RoleNo(Bot& b, const Place& p, const J& r) {   // why this person can't hand out this role with the bot, or ""
    if (r.t != J::Obj || r["id"].s == p.id) return L"There's no such role here.";
    if (r["managed"].b) return L"Discord manages that role itself (a bot's, or the boosters').";
    if (!(p.can & kRoles)) {   // ,role is for everyone, but nobody makes themselves a mod with it
        if (strtoull(r["permissions"].s.c_str(), nullptr, 10) & kModRights) return L"That role has mod rights: you need the **Manage Roles** right to give it.";
    } else if (!p.boss && (int)r["position"].n >= p.top) return L"That role is the same as your highest one or above it.";
    std::string out;
    if (b.Rest("GET", "/guilds/" + p.id + "/members/" + b.id, "", &out) == 200 && Top(p.g, Strs(ParseJson(out)["roles"])) <= (int)r["position"].n)
        return L"That role is above the bot's own. Drag the bot's role above it in Server Settings > Roles, then try again.";
    return L"";
}
const J& RoleById(const Place& p, const std::string& id) { for (auto& r : p.g["roles"].a) if (r["id"].s == id) return r; return J::None(); }
std::string FindRole(const Place& p, std::wstring name, std::wstring* no) {   // a mention, an ID or a name. "": none, or more than one fits (no says so)
    std::string id = TakeId(name, true);
    if (!id.empty()) return id;
    int best = 399; std::wstring same;   // by name: the one that fits best (BotScore), if that's only one. 400: every word is in it
    for (auto& r : p.g["roles"].a) {
        const std::wstring n = W(r["name"].s); const int fits = r["id"].s == p.id ? 0 : BotScore(n, name);
        if (fits > best) { best = fits; id = r["id"].s; same = L"**" + Md(n) + L"**"; } else if (fits == best) { id.clear(); same += L", **" + Md(n) + L"**"; }
    }
    if (id.empty() && !same.empty()) *no = L"More than one role fits that: " + same.substr(0, 1000) + L". Type more of its name.";
    return id;
}
void Role(Bot& b, const J& d, const BotCmd& c, Place& p) {
    std::wstring line = LineOf(d, c, {"user", "role"});
    std::wstring nobody; const std::string who = TakeWho(b, p.id, line, true, 1, &nobody);
    if (!nobody.empty()) return Tell(b, d, nobody);
    const std::wstring name = line.substr(line.rfind(L"@", 0) == 0);   // "@Member" typed, not picked from Discord's list
    if (who.empty() || name.empty()) return Tell(b, d, L"`,role name Member` gives someone a role: type their name and the role's, or the start of them. A ping works too.");
    std::wstring no; const std::string id = FindRole(p, name, &no);
    const J& r = RoleById(p, id);
    if (no.empty()) no = RoleNo(b, p, r);
    if (!no.empty()) return Tell(b, d, no);
    int code = b.Rest("PUT", "/guilds/" + p.id + "/members/" + who + "/roles/" + id, "", nullptr, L"", "", Reason(d, L""));
    Tell(b, d, code / 100 == 2 ? At(who) + L" now has **" + Md(W(r["name"].s)) + L"**." : code == 404 ? L"They aren't in this server." : Why(b, d, code));
}

// ---------------------------------------------------------------- ,autorole
void AutoRole(Bot& b, const J& d, const BotCmd&, Place& p) {
    std::string now;
    { Kept k; auto it = k->autorole.find(p.id); if (it != k->autorole.end()) now = it->second; }
    Panel q; q.title = L"Autorole";
    q.parts = {L"A role that everyone gets when they join.", L"`@` **Right now** " + (now.empty() ? std::wstring(L"`none`") : L"<@&" + W(now) + L">"),
               b.members ? L"" : L"It also needs **Server Members Intent**: Developer Portal > Bot. Then turn the bot off and on."};
    q.rows = Row(Ob({{"type", "6"}, {"custom_id", "\"ar set\""}, {"placeholder", "\"Pick a role\""}})) + (now.empty() ? "" : "," + Row(Button(2, "Turn it off", "ar off")));
    Show(b, d, PanelMsg(b, q));
}
void AutoRolePick(Bot& b, const J& d, Place& p, bool off) {
    std::string id = off || d["data"]["values"].a.empty() ? "" : d["data"]["values"].a[0].s;
    std::wstring no = off ? L"" : RoleNo(b, p, RoleById(p, id));
    if (!no.empty()) return Whisper(b, d, no);
    { Kept k; if (off) k->autorole.erase(p.id); else k->autorole[p.id] = id; k->Save(); }
    Swap(b, d, off ? L"New members get no role now." : L"New members now get <@&" + W(id) + L">. `,autorole` changes it.");
}

// ---------------------------------------------------------------- ,giveaway: a panel with menus, then it runs until it's drawn (Draw)
std::string GiveMsg(const Bot& b, const Give& g, const std::wstring* won = nullptr, const std::wstring& above = L"") {   // won: it's over, and who that was
    Panel p; p.title = g.prize; p.above = above; p.big = p.under = true;
    auto more = [&](const char* k) { auto it = g.more.find(k); return it == g.more.end() ? std::wstring() : it->second; }; auto roles = [&](const char* k) { std::wstring o, t = more(k); for (std::wstring w; !(w = Word(t)).empty();) o += L" <@&" + w + L">"; return o; };
    const std::wstring t = std::to_wstring(g.ends), n = N((double)g.in.size()); std::wstring need;
    if (!more("need").empty()) need += L"\n**You need:**" + roles("need"); if (!more("min").empty() || !more("max").empty()) need += L"\n**Level:** " + (more("min").empty() ? L"0" : more("min")) + (more("max").empty() ? L" and up" : L" to " + more("max")); if (!more("age").empty()) need += L"\n**Account:** " + more("age") + L" days old"; if (!more("stay").empty()) need += L"\n**In this server:** for " + more("stay") + L" days";
    p.parts = {(more("desc").empty() ? L"" : more("desc") + L"\n\n") + (won ? L"**Ended:** <t:" : L"**Ends:** <t:") + t + L":R> (<t:" + t + L":f>)\n**Winners:** " + (won ? *won : N(g.winners)) +
               (g.host.empty() ? L"" : L"\n**Hosted by:** " + At(g.host)) + (more("give").empty() ? L"" : L"\n**Winners also get:**" + roles("give")) + need + (won || g.dm.empty() ? L"" : L"\n**If you win:** DM " + At(g.dm))};
    p.image = U8(more("image")); p.thumb = U8(more("thumb")); if (!more("color").empty()) p.color = _wtoi(more("color").c_str());
    p.rows = Row(Ob({{"type", "2"}, {"style", won ? "2" : "1"}, {"label", Jw(won ? n + (g.in.size() == 1 ? L" entry" : L" entries") : L"Enter (" + n + L")")},   // who's in is counted here, not in the post
                     {"emoji", won ? "" : "{\"name\":" + Jw(L"\U0001F389") + "}"}, {"custom_id", "\"ga in\""}, {"disabled", won ? "true" : ""}}));
    return PanelMsg(b, p);
}
constexpr int64_t kMoment = 1000000000, kLongest = 90 * 86400;
int64_t GiveTime(std::wstring t) {   // "6h", "1d 12h", "30" (minutes): seconds. Discord's own <t:1766617980:R>, or just its number: that moment. 0: neither, or it's over
    const int64_t at = _wtoi64(t.c_str() + (t.rfind(L"<t:", 0) == 0 ? 3 : 0)), now = UnixNow();
    if (at > kMoment) return at > now ? std::min(at, now + kLongest) : 0;
    const double secs = TakeTime(t);
    return secs > 0 && t.empty() ? (int64_t)std::clamp(secs, 60.0, (double)kLongest) : 0;
}
std::string GivePanel(const Bot& b, const GiveDraft& x, const std::string& open = "") {   // open: the setting whose menu is there
    Panel p; p.title = L"Giveaway";
    auto shown = [](const std::string& who) { return who.empty() ? std::wstring(L"not shown") : At(who); };
    p.parts = {L"**Prize** " + (x.prize.empty() ? std::wstring(L"`not set yet`") : Md(x.prize)) + L"\n**Ends** " + (x.secs > kMoment ? L"<t:" + std::to_wstring(x.secs) + L":f>" : Span((double)x.secs) + L" after Start") + L" \u00b7 **Winners** " + N(x.winners) +
               L"\n**Channel** <#" + W(x.channel) + L"> \u00b7 **Pings** " + (x.role.empty() ? std::wstring(L"nobody") : L"<@&" + W(x.role) + L">") + L"\n**Hosted by** " + shown(x.host) + L" \u00b7 **If you win, DM** " + shown(x.dm)};
    p.rows = Row(Button(x.prize.empty() ? 1 : 2, "Prize, time and winners", "ga prize") + "," + Opens("ga", "channel", "Channel", open) + "," + Opens("ga", "role", "Ping", open)) + "," +
             Row(Opens("ga", "host", "Hosted by", open) + "," + Opens("ga", "dm", "If you win, DM", open) + "," + Ready("Start", "ga start", !x.prize.empty()) + "," + Button(4, "Cancel", "ga cancel"));
    const std::string menu = open == "channel" ? Menu(8, "ga set channel", "Where it goes", 1, 1, {x.channel}) : open == "host" ? Menu(5, "ga set host", "Not shown", 0, 1, {x.host}) :
                             open == "dm" ? Menu(5, "ga set dm", "Not shown", 0, 1, {x.dm}) : open == "role" ? Menu(6, "ga set role", "Nobody", 0, 1, {x.role}) : "";
    if (!menu.empty()) p.rows += "," + menu;
    p.foot = L"`?` Press a button to change it. Quicker: `,giveaway your prize`";
    return PanelMsg(b, p);
}
bool GiveStart(Bot& b, const J& d, const GiveDraft& x, const Place& p, std::wstring* said) {   // said: what to tell them
    Give g{p.id, x.channel, x.host, x.dm, x.prize, x.winners, std::max(x.secs > kMoment ? x.secs : 0, UnixNow() + (x.secs > kMoment ? 60 : x.secs)), {}, {}};
    if (const std::wstring look = x.look.empty() ? Conf(p.id, "give.look") : x.look; !look.empty()) g.more["desc"] = look;
    auto no = [&](const std::wstring& t) { *said = t; return false; };
    std::string out;
    if (b.Rest("GET", "/channels/" + g.channel, "", &out) != 200 || ParseJson(out)["guild_id"].s != p.id) return no(L"The bot can't see that channel. Let it in there, then try again.");
    const bool may = p.can & kPingAll, ping = !x.role.empty() && may;
    std::string msg = GiveMsg(b, g, nullptr, !ping ? L"" : x.role == p.id ? L"@everyone" : L"<@&" + W(x.role) + L">");
    const std::string none = "\"allowed_mentions\":{\"parse\":[]}";
    if (ping) msg.replace(msg.find(none), none.size(), x.role == p.id ? "\"allowed_mentions\":{\"parse\":[\"everyone\"]}" : "\"allowed_mentions\":{\"parse\":[],\"roles\":[" + Js(x.role) + "]}");
    int code = b.Rest("POST", "/channels/" + g.channel + "/messages", msg + "}", &out);
    if (code != 200) return no(Why(b, d, code));
    { Kept k; k->gives[ParseJson(out)["id"].s] = g; k->Save(); }
    *said = L"The giveaway is up in <#" + W(g.channel) + L">. To cancel it, delete its message." + (x.role.empty() || may ? L"" : L"\nIt pings nobody: you need the **Mention Everyone** right for that.");
    return true;
}
const wchar_t kRunOut[] = L"This set-up has run out. Type the command again for a new one.";
void GivePress(Bot& b, const J& d, const std::vector<std::string>& w, const Place& p) {   // w: ga, then prize, text, start, cancel, or menu / set and which one
    const std::string id = d["message"]["id"].s, &what = w[1]; GiveDraft x;
    if (!Take(&Store::give_drafts, id, &x)) return Whisper(b, d, kRunOut);
    if (what == "cancel") { Back(b, d, 6); return Gone(b, d); }
    if (what == "start" && !x.prize.empty()) {
        std::wstring said;
        Back(b, d, 6);
        if (GiveStart(b, d, x, p, &said)) Gone(b, d); else Draft(&Store::give_drafts, id, x);
        return Whisper2(b, d, said);
    }
    if (what == "menu") { Draft(&Store::give_drafts, id, x); return Back(b, d, 7, Edited(GivePanel(b, x, w.size() > 2 ? w[2] : ""))); }
    const std::string v = First(d), &menu = w.size() > 2 ? w[2] : what;
    std::wstring no;   // what couldn't be read: that stays as it was
    if (what == "text") {
        auto typed = [&](const char* box) { return Trim(W(Filled(d, box)["value"].s)); };
        x.prize = typed("prize");
        if (int64_t t = GiveTime(typed("time"))) x.secs = t; else no = L"That time doesn't work. Type how long it runs, like `30m`, `6h`, `1d 12h` or `2 weeks`.";
        if (int n = _wtoi(typed("winners").c_str()); n > 0) x.winners = std::min(n, 20); else no += (no.empty() ? L"" : L"\n") + std::wstring(L"The number of winners is 1 to 20.");
    }
    else if (menu == "channel" && !v.empty()) x.channel = v;
    else if (menu == "host") x.host = v;
    else if (menu == "dm") x.dm = v;
    else if (menu == "role") x.role = v;
    Draft(&Store::give_drafts, id, x);
    if (what == "prize")   // only a pop-up can take text
        return Prompt(b, d, "ga text", "Giveaway", {Ask("What are you giving away?", "", TextBox("prize", false, 200, true, U8(x.prize))),
                                                    Ask("Ends in", "Like 30m, 6h, 1d 12h or 2 weeks (90 days at most)", TextBox("time", false, 60, true, U8(x.secs > kMoment ? L"<t:" + std::to_wstring(x.secs) + L":f>" : Span((double)x.secs)))),
                                                    Ask("How many winners?", "1 to 20", TextBox("winners", false, 2, true, U8(N(x.winners))))});
    Back(b, d, 7, Edited(GivePanel(b, x)));
    if (!no.empty()) Whisper2(b, d, no);
}
int LevelOf(double xp);
int64_t MadeAt(const std::string& id);
std::wstring MayEnter(const J& d, const Give& g) {   // why someone can't, or ""
    const std::string me = UserOf(d); const auto mine = Strs(d["member"]["roles"]); auto num = [&](const char* k) { auto it = g.more.find(k); return it == g.more.end() ? 0 : _wtoi(it->second.c_str()); }; const int level = LevelOf(_wtof(Conf(g.guild, "xp:" + me).c_str())); const std::string joined = d["member"]["joined_at"].s.substr(0, 19);
    for (auto& x : Under(g.guild, "noenter:")) if (Has(mine, x.first)) return L"One of your roles can't enter giveaways here."; if (auto it = g.more.find("need"); it != g.more.end()) { std::wstring t = it->second; for (std::wstring w; !(w = Word(t)).empty();) if (!Has(mine, U8(w))) return L"You need <@&" + w + L"> for this one."; }
    if (num("min") && level < num("min")) return L"You need level " + N(num("min")) + L" for this one. You're at " + N(level) + L"."; if (num("max") && level > num("max")) return L"This one is for people up to level " + N(num("max")) + L"."; if (num("age") && UnixNow() - MadeAt(me) < num("age") * 86400ll) return L"Your account is too new for this one."; if (num("stay") && !joined.empty() && joined > Iso(UnixNow() - num("stay") * 86400ll).substr(0, 19)) return L"You haven't been here long enough for this one."; return L"";
}
void GiveEnter(Bot& b, const J& d) {
    Give g; bool in = false;
    { Kept k; if (auto it = k->gives.find(d["message"]["id"].s); it != k->gives.end()) { g = it->second; in = Has(g.in, UserOf(d)); } }
    if (!g.guild.empty() && !in) if (const std::wstring no = MayEnter(d, g); !no.empty()) return Whisper(b, d, no);   // leaving is always fine
    g = {}; in = false;
    {
        Kept k;
        auto it = k->gives.find(d["message"]["id"].s);
        if (it != k->gives.end()) {
            const std::string me = UserOf(d);
            in = !std::erase(it->second.in, me);
            if (in) it->second.in.push_back(me);
            g = it->second; k->Save();
        }
    }
    if (g.guild.empty()) return Whisper(b, d, L"This giveaway is over.");
    Back(b, d, 7, Edited(GiveMsg(b, g, nullptr, Above(d["message"]))));
    Whisper2(b, d, in ? L"You're in. Good luck! To leave, press it again." : L"You left the giveaway.");
}
void Draw(Bot& b, int64_t now) {   // the giveaways whose time is up
    std::vector<std::pair<std::string, Give>> due;
    { Kept k; for (auto& x : k->gives) if (x.second.ends <= now) due.push_back(x); }
    for (auto& [id, g] : due) {
        std::vector<std::string> left = g.in, won; std::string got;
        if (const auto times = Under(g.guild, "tickets-in:"); !times.empty()) for (auto& x : g.in) if (b.Rest("GET", "/guilds/" + g.guild + "/members/" + x, "", &got) == 200) { int most = 1; const auto mine = Strs(ParseJson(got)["roles"]); for (auto& y : times) if (Has(mine, y.first)) most = std::max(most, _wtoi(y.second.c_str())); left.insert(left.end(), (size_t)most - 1, x); }   // ,giveaway setmax
        std::random_device rnd;
        while (!left.empty() && (int)won.size() < g.winners) { size_t i = std::uniform_int_distribution<size_t>(0, left.size() - 1)(rnd); won.push_back(left[i]); std::erase(left, std::string(won.back())); }
        std::wstring who;
        for (auto& x : won) who += (who.empty() ? L"" : L", ") + At(x);
        const std::wstring nobody = L"nobody, no one entered";
        const std::string path = "/channels/" + g.channel + "/messages";
        int code = b.Rest("PATCH", path + "/" + id, Edited(GiveMsg(b, g, won.empty() ? &nobody : &who)));
        if (!code || code == 429 || code >= 500) continue;   // Discord isn't there: a few seconds later
        Draft(&Store::done_gives, id, g);
        { Kept k; k->gives.erase(id); k->Save(); }
        Log("bot: giveaway drawn: %d of %d", (int)won.size(), (int)g.in.size());
        if (code != 200 || won.empty()) continue;   // not there any more: it was cancelled
        const std::wstring own = Conf(g.guild, "give.win"), claim = Conf(g.guild, "give.claim"), award = g.more.count("award") ? g.more["award"] : L"", server = [&] { std::string o; return b.Rest("GET", "/guilds/" + g.guild, "", &o) == 200 ? Md(W(ParseJson(o)["name"].s)) : L"the server"; }();
        std::wstring say = own.empty() ? L"Congratulations {user}! You won **{prize}**." + (g.dm.empty() ? L"" : L" DM " + At(g.dm) + L" to get it.") : own;
        for (auto& x : {std::pair{L"{user}", who}, std::pair{L"{prize}", Md(g.prize)}, std::pair{L"{host}", g.host.empty() ? std::wstring(L"the host") : At(g.host)}, std::pair{L"{server}", server}}) for (size_t at; (at = say.find(x.first)) != std::wstring::npos;) say.replace(at, wcslen(x.first), x.second);
        if (!claim.empty()) { say += L"\nPress Claim within " + Span(_wtof(claim.c_str())) + L", or someone else is drawn."; std::wstring all = std::to_wstring(now + _wtoi64(claim.c_str())); for (auto& x : won) all += L" " + W(x); SetConf(g.guild, "claim:" + id, all); }
        b.Rest("POST", path, Ob({{"content", Jw(say.substr(0, 2000))}, {"allowed_mentions", "{\"parse\":[],\"users\":" + Ids(won) + "}"}, {"components", claim.empty() ? "" : Buttons(Button(3, "Claim", "gc in " + id))},
                                 {"message_reference", "{\"message_id\":" + Js(id) + ",\"fail_if_not_exists\":false}"}}));
        auto dm = [&](const std::string& u, const std::wstring& t) { std::string o; if (b.Rest("POST", "/users/@me/channels", Ob({{"recipient_id", Js(u)}}), &o) / 100 == 2) b.Rest("POST", "/channels/" + ParseJson(o)["id"].s + "/messages", Oops(t)); };
        for (auto& x : won) { std::wstring t = g.more.count("give") ? g.more["give"] : L""; for (std::wstring w; !(w = Word(t)).empty();) b.Rest("PUT", "/guilds/" + g.guild + "/members/" + x + "/roles/" + U8(w), ""); if (!award.empty() || ConfOn(g.guild, "give.dmwinners")) dm(x, L"You won **" + Md(g.prize) + L"** in **" + server + L"**." + (award.empty() ? L"" : L"\n" + award)); }
        if (!g.host.empty() && ConfOn(g.guild, "give.dmcreator")) dm(g.host, L"Your giveaway of **" + Md(g.prize) + L"** in **" + server + L"** is over. Winners: " + who);
    }
}

// ---------------------------------------------------------------- ,ticketsetup: a panel with up to five buttons; each opens a channel for that person and the mods
const Kinds kDeskKinds = {{L"Support", L"Questions and help"}, {L"Report", L"Report a member or a problem"}, {L"Appeal", L"Appeal a ban or a time-out"}, {L"Purchase", L"Buying something, or a payment"}, {L"Partnership", L"Work together with this server"},
                          {L"Application", L"Apply for the team"}, {L"Bug", L"Something doesn't work"}, {L"Other", L"Anything else"}};
Kinds DeskAll(const Kinds& now) {   // what the options menu offers: what they typed themselves, then ours
    Kinds all = now;
    for (auto& x : kDeskKinds) if (std::none_of(all.begin(), all.end(), [&](auto& y) { return y.first == x.first; })) all.push_back(x);
    return all;
}
std::string DeskPanel(const Bot& b, const DeskDraft& x, const std::string& open = "") {
    std::wstring mods, names;
    for (auto& r : x.mods) mods += (mods.empty() ? L"<@&" : L" <@&") + W(r) + L">";
    for (auto& k : x.kinds) names += (names.empty() ? L"" : L", ") + Md(k.first);
    std::vector<Choice> kinds;
    for (auto& k : DeskAll(x.kinds)) kinds.push_back({k.first, k.first, k.second, std::any_of(x.kinds.begin(), x.kinds.end(), [&](auto& y) { return y.first == k.first; })});
    Panel p; p.title = L"Tickets";
    p.parts = {L"**Title** " + Md(x.title) + L"\n**Message** " + (x.text.empty() ? std::wstring(L"`none`") : x.text) + L"\n**Channel** <#" + W(x.channel) + L"> \u00b7 **Mod roles** " + (mods.empty() ? L"`none yet`" : mods) + L" \u00b7 **Options** " + names};
    p.rows = Row(Opens("tk", "channel", "Channel", open) + "," + Opens("tk", "mods", "Mod roles", open, x.mods.empty()) + "," + Opens("tk", "kinds", "Options", open) + "," + Button(2, "Write my own", "tk write")) + "," +
             Row(Ready("Post it", "tk post", !x.mods.empty()) + "," + Button(4, "Cancel", "tk cancel"));
    const std::string menu = open == "channel" ? Menu(8, "tk set channel", "Where the ticket panel goes", 1, 1, {x.channel}) : open == "mods" ? Menu(6, "tk set mods", "Pick up to 5 roles", 1, 5, x.mods) : open == "kinds" ? Choose("tk set kinds", kinds, 5) : "";
    if (!menu.empty()) p.rows += "," + menu;
    p.foot = L"`?` Mod roles see every ticket, and can claim and close them. Each option becomes a button that opens a channel only that person and the mods see.";
    return PanelMsg(b, p);
}
bool DeskMake(Bot& b, const J& d, const DeskDraft& x, const Place& p, std::wstring* said) {   // said: what to tell them
    Desk k{p.id, "", x.mods, x.kinds};
    const std::string& channel = x.channel;
    std::string out;
    auto no = [&](const std::wstring& t) { *said = t; return false; };
    if (b.Rest("GET", "/channels/" + channel, "", &out) != 200 || ParseJson(out)["guild_id"].s != p.id) return no(L"The bot can't see that channel. Let it in there, then try again.");
    std::string old;
    { Kept m; for (auto& x : m->desks) if (x.second.guild == p.id) old = x.second.category; }
    bool made = false;
    if (!old.empty() && b.Rest("GET", "/channels/" + old, "", &out) == 200) k.category = old;   // a second panel: the same place for its tickets
    else {
        std::vector<Over> v{{p.id, 0, 0, kSee}, {b.id, 1, kSee, 0}};
        int code = b.Rest("POST", "/guilds/" + p.id + "/channels", Ob({{"name", "\"tickets\""}, {"type", "4"}, {"permission_overwrites", Overs(v)}}), &out);
        if (code / 100 != 2) return no(Why(b, d, code));
        k.category = ParseJson(out)["id"].s; made = true;
    }
    Panel q; q.title = x.title; q.foot = W(p.g["name"].s);
    std::wstring what; std::string buttons;
    for (size_t i = 0; i < k.kinds.size(); i++) {
        if (!k.kinds[i].second.empty()) what += (what.empty() ? L"**" : L"\n\n**") + Md(k.kinds[i].first) + L"**\n" + k.kinds[i].second;
        buttons += (i ? "," : "") + Ob({{"type", "2"}, {"style", "2"}, {"label", Jw(k.kinds[i].first)}, {"custom_id", Js("tk open " + std::to_string(i))}});
    }
    q.parts = {x.text, what}; q.rows = Row(buttons);
    int code = b.Rest("POST", "/channels/" + channel + "/messages", PanelMsg(b, q) + "}", &out);
    if (code != 200) { if (made) b.Rest("DELETE", "/channels/" + k.category, ""); return no(Why(b, d, code)); }
    k.channel = channel; { Kept m; m->desks[ParseJson(out)["id"].s] = k; m->Save(); }
    *said = L"The ticket panel is up in <#" + W(channel) + L">. Tickets open under **tickets**; only the person who opened one and the mods see it.";
    return true;
}
void DeskPress(Bot& b, const J& d, const std::vector<std::string>& w, const Place& p) {   // w: tk, then write, text, post, cancel, or menu / set and which one
    const std::string id = d["message"]["id"].s, &what = w[1]; DeskDraft x;
    if (!Take(&Store::desk_drafts, id, &x)) return Whisper(b, d, kRunOut);
    if (what == "cancel") { Back(b, d, 6); return Gone(b, d); }
    if (what == "post" && !x.mods.empty()) {
        std::wstring said;
        Back(b, d, 6);
        if (DeskMake(b, d, x, p, &said)) Gone(b, d); else Draft(&Store::desk_drafts, id, x);
        return Whisper2(b, d, said);
    }
    if (what == "menu") { Draft(&Store::desk_drafts, id, x); return Back(b, d, 7, Edited(DeskPanel(b, x, w.size() > 2 ? w[2] : ""))); }
    const std::string& menu = w.size() > 2 ? w[2] : what;
    bool wrong = false;
    if (what == "text") {
        std::wstring all = W(Filled(d, "kinds")["value"].s) + L"\n"; Kinds v;
        for (size_t a = 0, e; (e = all.find(L'\n', a)) != std::wstring::npos; a = e + 1) {
            std::wstring line = all.substr(a, e - a); size_t bar = line.find(L'|');
            std::wstring name = Trim(line.substr(0, bar)).substr(0, 80), text = bar == std::wstring::npos ? L"" : Trim(line.substr(bar + 1));
            if (!name.empty() && std::none_of(v.begin(), v.end(), [&](auto& y) { return y.first == name; })) v.push_back({name, text.substr(0, 300)});
        }
        wrong = v.empty() || v.size() > 5;
        if (!wrong) x.kinds = v;
        x.title = Trim(W(Filled(d, "title")["value"].s)); x.text = Trim(W(Filled(d, "text")["value"].s));
        if (x.title.empty()) x.title = L"Tickets";
    } else if (menu == "channel" && !First(d).empty()) x.channel = First(d);
    else if (menu == "mods") x.mods = Strs(d["data"]["values"]);
    else if (menu == "kinds") {
        const Kinds all = DeskAll(x.kinds); Kinds v;
        for (auto& s : Strs(d["data"]["values"])) for (auto& k : all) if (U8(k.first) == s && v.size() < 5) v.push_back(k);
        if (!v.empty()) x.kinds = v;
    }
    Draft(&Store::desk_drafts, id, x);
    if (what == "write") {   // only a pop-up can take text
        std::wstring kinds; for (auto& k : x.kinds) kinds += (kinds.empty() ? L"" : L"\n") + k.first + (k.second.empty() ? L"" : L" | " + k.second);
        return Prompt(b, d, "tk text", "Tickets", {Ask("Title", "", TextBox("title", false, 200, true, U8(x.title))), Ask("Message", "Shown above the options. Can be empty", TextBox("text", true, 2000, false, U8(x.text))),
                                                   Ask("Ticket options, one per line (up to 5)", "Name | what it's for. The | and the description are optional", TextBox("kinds", true, 1500, true, U8(kinds.substr(0, 1500))))});
    }
    Back(b, d, 7, Edited(DeskPanel(b, x)));
    if (wrong) Whisper2(b, d, L"Type 1 to 5 ticket options, each on its own line. The options from before are still there.");
}
std::string TicketMsg(const Bot& b, const Ticket& t, const std::wstring& above) {
    Panel p; p.title = t.kind; p.above = above;
    p.parts = {t.about, L"Opened by " + At(t.user) + L". Describe what you need; a mod will answer here.", t.by.empty() ? L"" : L"**Claimed by** " + At(t.by)};
    p.rows = Row((t.by.empty() ? Button(3, "Claim", "tk claim") : Ob({{"type", "2"}, {"style", "3"}, {"label", "\"Claimed\""}, {"custom_id", "\"tk claim\""}, {"disabled", "true"}})) + "," + Button(4, "Close", "tk close"));
    return PanelMsg(b, p);
}
std::wstring MakeTicket(Bot& b, const J& d, const std::string& panel, const Desk& k, size_t kind, const std::string& user, const std::wstring& more, std::string* made) {   // "" or why not. more: why, or what they answered first
    static std::mutex one; std::lock_guard<std::mutex> l(one);   // two quick presses: the second one finds the first one's ticket
    std::string open, out; int mine = 0; const std::string g = d["guild_id"].s; const J own = ParseJson(U8(Conf(g, "tko:" + panel + ":" + std::to_string(kind)))); const int most = std::max(1, ConfNum(g, "tickets.max"));   // own: what this option has for itself (,ticket option)
    if (kind >= k.kinds.size()) return L"This panel doesn't work any more. A mod can make a new one with `,ticket setup`.";
    Ticket t; t.guild = g; t.user = user; t.kind = k.kinds[kind].first; t.about = k.kinds[kind].second; t.mods = own["roles"].a.empty() ? k.mods : Strs(own["roles"]);
    if (!Conf(g, "tkban:" + user).empty()) return L"You can't open tickets here."; for (auto& r : Strs(d["member"]["roles"])) if (user == UserOf(d) && !Conf(g, "tkban:" + r).empty()) return L"You can't open tickets here.";
    { Kept m; for (auto& x : m->tickets) if (x.second.guild == g && x.second.user == user && m->conf[g].count("tk:" + x.first + ":shut") == 0) { mine++; if (x.second.kind == t.kind) open = x.first; } }
    if (!open.empty()) { if (b.Rest("GET", "/channels/" + open, "", &out) != 404) { if (mine >= most) return L"You already have a ticket for this: <#" + W(open) + L">"; } else { Kept m; m->tickets.erase(open); m->Save(); mine--; } }   // deleted by hand while the bot was off
    const unsigned long long use = kSee | kWrite | kHistory | kFiles | kLinks;
    std::vector<Over> v{{g, 0, 0, kSee}, {user, 1, use, 0}, {b.id, 1, use, 0}};
    for (auto& r : t.mods) v.push_back({r, 0, use, 0});
    for (auto& x : Under(g, "tktrain:")) v.push_back({x.first, x.second.rfind(L"<@&", 0) == 0 ? 0 : 1, kSee | kHistory, kWrite});
    const J& u = d["member"]["user"].t == J::Obj ? d["member"]["user"] : d["author"]; std::string nm = u["username"].s; if (user != UserOf(d) && b.Rest("GET", "/users/" + user, "", &out) == 200) nm = ParseJson(out)["username"].s;
    std::wstring name = (Low(t.kind) + L"-" + W(nm)).substr(0, 90);
    for (auto& ch : name) if (iswspace(ch)) ch = L'-';
    auto make = [&](const std::string& in) { return b.Rest("POST", "/guilds/" + g + "/channels", Ob({{"name", Jw(name)}, {"type", "0"}, {"parent_id", in}, {"permission_overwrites", Overs(v)}}), &out); };
    int code = make(Js(own["cat"].s.empty() ? k.category : own["cat"].s));
    if (code == 400) code = make("");   // the category is gone, or has its 50 channels
    if (code / 100 != 2) return code == 403 ? L"The bot isn't allowed to make channels here. Tell a mod." : Why(b, d, code);
    const std::string id = ParseJson(out)["id"].s; *made = id;
    { Kept m; m->tickets[id] = t; m->Save(); }
    SetConf(g, "tk:" + id + ":last", std::to_wstring(UnixNow())); if (own["leave"].b) SetConf(g, "tk:" + id + ":leave", L"1");
    std::string hello = "<@" + user + ">";
    for (auto& r : t.mods) hello += " <@&" + r + ">";
    Ticket shown = t; if (!more.empty()) shown.about = (t.about.empty() ? L"" : t.about + L"\n\n") + more.substr(0, 3000);
    std::string msg = TicketMsg(b, shown, W(hello));
    const std::string none = "\"allowed_mentions\":{\"parse\":[]}";
    msg.replace(msg.find(none), none.size(), "\"allowed_mentions\":{\"parse\":[],\"users\":[" + Js(user) + "],\"roles\":" + Ids(t.mods) + "}");
    b.Rest("POST", "/channels/" + id + "/messages", msg + "}");
    for (auto& x : Under(g, "tka:")) if (const J j = ParseJson(U8(x.second)); !j["off"].b && j["when"].s == "open") b.Rest("POST", "/channels/" + id + "/messages", Oops(W(j["do"].s)));   // ,ticket automation
    return L"";
}
void TicketOpen(Bot& b, const J& d, size_t kind, const std::string& panel, bool asked) {   // asked: the form is filled in
    const std::string g = d["guild_id"].s; Desk k; std::string made; std::wstring more;
    { Kept m; auto it = m->desks.find(panel); if (it != m->desks.end() && it->second.guild == g) k = it->second; }
    if (const J form = ParseJson(U8(Conf(g, "tf:" + ParseJson(U8(Conf(g, "tko:" + panel + ":" + std::to_string(kind))))["form"].s))); !form["fields"].a.empty()) {
        std::vector<std::string> v; int n = 0;
        for (auto& f : form["fields"].a) { const std::string q = "q" + std::to_string(++n); if (asked) more += (more.empty() ? L"**" : L"\n**") + Md(W(f["label"].s)) + L"**\n" + Md(W(Filled(d, q.c_str())["value"].s)); else v.push_back(Ask(f["label"].s.c_str(), "", TextBox(q.c_str(), f["long"].b, 1000, true))); }
        if (!asked) return Prompt(b, d, "tk form " + std::to_string(kind) + " " + panel, form["title"].s.c_str(), v);
    }
    Hush(b, d);
    const std::wstring no = MakeTicket(b, d, panel, k, kind, UserOf(d), more, &made);
    Tell(b, d, no.empty() ? L"Your ticket: <#" + W(made) + L">" : no);
}
bool FindTicket(Bot& b, const J& d, Ticket* t) {
    { Kept m; auto it = m->tickets.find(d["channel_id"].s); if (it != m->tickets.end()) { *t = it->second; return true; } }
    Whisper(b, d, L"This isn't an open ticket.");
    return false;
}
bool IsMod(Bot& b, const J& d, const Ticket& t) {
    auto mine = Strs(d["member"]["roles"]);
    return std::any_of(t.mods.begin(), t.mods.end(), [&](auto& r) { return Has(mine, r); }) || (Where(b, d).can & kChannels);
}
void TicketClaim(Bot& b, const J& d) {
    Ticket t;
    if (!FindTicket(b, d, &t)) return;
    if (!IsMod(b, d, t)) return Whisper(b, d, L"Only mods can claim a ticket.");
    { Kept m; auto& x = m->tickets[d["channel_id"].s]; if (x.by.empty()) { x = t; x.by = UserOf(d); m->Save(); } t = x; }   // two at once: the first one has it
    Back(b, d, 7, Edited(TicketMsg(b, t, Above(d["message"]))));
}
void Transcript(Bot& b, const std::string& channel, const std::string& to, const std::wstring& about);   // bot_social.h, like these
void EndTicket(Bot& b, const std::string& g, const std::string& ch, const Ticket& t, const std::string& by);
void DropTicket(Bot& b, const std::string& g, const std::string& ch);
int ShutTicket(Bot& b, const std::string& g, const std::string& ch, const Ticket& t, bool shut);
void TicketClose(Bot& b, const J& d, const std::string& what) {   // close: asks; yes: does it; done, stay: the person's answer to ,ticket requestclose; gone: also one that is kept
    Ticket t; const std::string ch = d["channel_id"].s, me = UserOf(d);
    if (!FindTicket(b, d, &t)) return;
    const bool keep = ConfOn(t.guild, "tickets.keep") && what != "gone", mod = IsMod(b, d, t);
    if ((me != t.user && !mod) || (what == "gone" && !mod)) return Whisper(b, d, L"Only the person who opened this ticket and the mods can close it.");
    if (what == "close") return Whisper(b, d, keep ? L"Close this ticket? " + At(t.user) + L" can't see it any more, and mods can reopen it." : std::wstring(L"Close this ticket? The channel is deleted with everything in it."), Buttons(Button(4, keep ? "Close" : "Close and delete", "tk yes")));
    if (what == "stay") { SetConf(t.guild, "tk:" + ch + ":until", L""); return Swap(b, d, L"The ticket stays open."); }
    Swap(b, d, keep ? L"Closing this ticket..." : L"Deleting this ticket...");
    const bool was = !Conf(t.guild, "tk:" + ch + ":shut").empty(); if (!was) EndTicket(b, t.guild, ch, t, me);
    if (!keep) return DropTicket(b, t.guild, ch);
    const int code = ShutTicket(b, t.guild, ch, t, true); Tell(b, d, code / 100 == 2 ? L"Closed by " + At(me) + L". `,ticket reopen` opens it again, `,ticket delete` deletes it." : Why(b, d, code));
}

// ---------------------------------------------------------------- ,vcsetup and ,vc: join "join to create" and get a voice channel of your own
const wchar_t kVcTitle[] = L"Your voice channel";
std::string VcPanel(const Bot& b, const std::string& hub) {
    Panel p; p.title = kVcTitle; p.pic = true;
    p.parts = {L"Join <#" + W(hub) + L"> to make your own channel, then type these here.",
               L"`,vc lock` only permitted people can join\n`,vc unlock` everyone can join again\n`,vc hide` only permitted people see it\n`,vc reveal` everyone sees it again",
               L"`,vc limit 5` how many people fit (0: no limit)\n`,vc rename name` give it another name\n`,vc permit @someone` let someone in, `,vc reject @someone` keep them out\n`,vc transfer @someone` give it to someone who is in it",
               L"`,vc claim` take it over when its owner has left\n`,vc info` owner, people, limit\n`,vc delete` delete it"};
    p.foot = L"`?` What you type here is deleted at once, the answer after a few seconds";
    return PanelMsg(b, p);
}
// Brings a panel that is already there up to date, and lets people type in its channel. Its channel, or "" when there is none.
std::string VcRefresh(Bot& b, const std::string& guild) {
    std::string out; Hub hub;
    { Kept k; auto it = k->hubs.find(guild); if (it == k->hubs.end()) return ""; hub = it->second; }
    if (b.Rest("GET", "/guilds/" + guild + "/channels", "", &out) != 200) return "";
    const J all = ParseJson(out);
    for (auto& ch : all.a) {
        const std::string id = ch["id"].s, path = "/channels/" + id;
        if (ch["type"].n != 0 || (hub.panel.empty() ? ch["parent_id"].s != hub.category : id != hub.panel) || b.Rest("GET", path + "/messages?limit=50", "", &out) != 200) continue;
        const J msgs = ParseJson(out);
        for (auto& m : msgs.a) {
            if (m["author"]["id"].s != b.id || (TitleOf(m) != kVcTitle && (m["embeds"].a.empty() || W(m["embeds"].a[0]["title"].s) != kVcTitle))) continue;   // an embed: from 0.3.14
            int code = b.Rest("PATCH", path + "/messages/" + m["id"].s, Edited(VcPanel(b, hub.channel)));
            std::vector<Over> v = ReadOvers(ch); Over& all_of_them = OverFor(v, guild, 0);
            int open = 200;
            if (all_of_them.deny & kWrite) { all_of_them.deny &= ~kWrite; open = b.Rest("PATCH", path, "{\"permission_overwrites\":" + Overs(v) + "}"); }
            Log("bot: the voice panel is up to date: %d, open for typing: %d", code, open);
            if (code != 200 || open != 200) return "";
            Kept k; k->hubs[guild].panel = id; k->Save();
            return id;
        }
    }
    return "";
}
// The panel's channel is only for ,vc: anything else goes, unless the writer may delete messages there themselves. True: this one is dealt with.
bool AtPanel(const J& d) { Kept k; auto h = k->hubs.find(d["guild_id"].s); return h != k->hubs.end() && !h->second.panel.empty() && h->second.panel == d["channel_id"].s; }
bool Tidy(Bot& b, const J& d) {
    if (!AtPanel(d)) return false;
    Place p = Where(b, d);
    if (!p.ok || (p.can & kMessages)) return false;
    b.Rest("DELETE", "/channels/" + d["channel_id"].s + "/messages/" + d["id"].s, "");
    return true;
}
void VcSetup(Bot& b, const J& d, const BotCmd&, Place& p) {
    std::string out, hub;
    { Kept k; auto it = k->hubs.find(p.id); if (it != k->hubs.end()) hub = it->second.channel; }
    if (!hub.empty() && b.Rest("GET", "/channels/" + hub, "", &out) == 200) {
        const std::string panel = VcRefresh(b, p.id);
        return Tell(b, d, L"It's already set up: join <#" + W(hub) + L">. " + (panel.empty() ? L"" : L"The panel in <#" + W(panel) + L"> is up to date. ") + L"To start over, delete that channel first.");
    }
    std::vector<std::string> made; int code = 0;
    auto make = [&](const char* name, int type, const std::vector<Over>& v) {   // "" when Discord refuses
        code = b.Rest("POST", "/guilds/" + p.id + "/channels", Ob({{"name", Js(name)}, {"type", std::to_string(type)}, {"parent_id", made.empty() ? "" : Js(made[0])}, {"permission_overwrites", Overs(v)}}), &out);
        if (code / 100 == 2) made.push_back(ParseJson(out)["id"].s);
        return code / 100 == 2;
    };
    bool ok = make("voice", 4, {}) && make("interface", 0, {{b.id, 1, kSee | kWrite | kLinks, 0}}) && make("join to create", 2, {{b.id, 1, kSee | kConnect, 0}});
    if (ok) ok = (code = b.Rest("POST", "/channels/" + made[1] + "/messages", VcPanel(b, made[2]) + "}")) == 200;
    if (!ok) { for (size_t i = made.size(); i--;) b.Rest("DELETE", "/channels/" + made[i], ""); return Tell(b, d, Why(b, d, code)); }
    { Kept k; k->hubs[p.id] = {made[2], made[0], made[1]}; k->Save(); }
    Tell(b, d, L"Done. Whoever joins <#" + W(made[2]) + L"> gets their own voice channel, and manages it in <#" + W(made[1]) + L">. It's deleted when everyone has left.");
}
size_t InRoom(const std::string& room) { Kept k; return std::count_if(k->voice.begin(), k->voice.end(), [&](auto& x) { return x.second == room; }); }
void DropRoom(Bot& b, const std::string& room) {   // the last one left
    { Kept k; if (std::any_of(k->voice.begin(), k->voice.end(), [&](auto& x) { return x.second == room; }) || !k->rooms.erase(room)) return; k->Save(); }
    b.Rest("DELETE", "/channels/" + room, "");
}
void NewRoom(Bot& b, const J& d) {   // someone joined "join to create"
    const std::string &guild = d["guild_id"].s, &user = d["user_id"].s;
    const std::string put = "/guilds/" + guild + "/members/" + user;
    std::string out, mine; Hub hub;
    { Kept k; hub = k->hubs[guild]; for (auto& x : k->rooms) if (x.second.guild == guild && x.second.owner == user) mine = x.first; }
    auto move = [&](const std::string& to) { return b.Rest("PATCH", put, "{\"channel_id\":" + Js(to) + "}") / 100 == 2; };
    if (!mine.empty() && move(mine)) return;   // they have one already
    if (b.Rest("GET", "/channels/" + hub.channel, "", &out) != 200) return;
    J h = ParseJson(out);
    std::vector<Over> v = ReadOvers(h);   // whoever can't get into "join to create" can't get in here either
    for (auto& x : v) { x.allow &= kSee | kConnect; x.deny &= kSee | kConnect; }
    Let(v, user, kSee | kConnect); Let(v, b.id, kSee | kConnect);
    const J &m = d["member"], &u = m["user"];
    std::wstring name = W(!m["nick"].s.empty() ? m["nick"].s : !u["global_name"].s.empty() ? u["global_name"].s : u["username"].s).substr(0, 80);
    int code = b.Rest("POST", "/guilds/" + guild + "/channels", Ob({{"name", Jw([&] { std::wstring t = Conf(guild, "vm.name"); if (const size_t at = t.find(L"{name}"); at != std::wstring::npos) t.replace(at, 6, name); return t.substr(0, 100); }())}, {"type", "2"}, {"parent_id", !Conf(guild, "vm.category").empty() ? Js(ConfId(guild, "vm.category")) : h["parent_id"].s.empty() ? "" : Js(h["parent_id"].s)}, {"bitrate", ConfNum(guild, "vm.bitrate") >= 8 ? std::to_string(ConfNum(guild, "vm.bitrate") * 1000) : ""}, {"rtc_region", Conf(guild, "vm.region").empty() ? "" : Js(ConfId(guild, "vm.region"))}, {"permission_overwrites", Overs(v)}}), &out);
    if (code / 100 != 2) { Log("bot: no voice channel for someone who joined: %d", code); return; }
    const std::string id = ParseJson(out)["id"].s;
    { Kept k; k->rooms[id] = {guild, user}; k->Save(); }
    if (ConfOn(guild, "vm.interface")) b.Rest("POST", "/channels/" + id + "/messages", VcPanel(b, hub.channel) + "}");
    if (!move(id)) { { Kept k; k->rooms.erase(id); k->Save(); } b.Rest("DELETE", "/channels/" + id, ""); }   // they left again
}
// ,vc <what> [name or person], /vc, and the panel's buttons
std::wstring VcDo(Bot& b, const J& d, std::wstring arg) {
    const std::string guild = d["guild_id"].s, user = UserOf(d);
    size_t sp = arg.find_first_of(L" \n");
    const std::wstring what = Low(arg.substr(0, sp)); arg = sp == std::wstring::npos ? L"" : Trim(arg.substr(sp + 1));
    std::string id, out; Room r; Hub hub; bool owner_here = false;
    {
        Kept k;
        auto at = k->voice.find(guild + " " + user);
        if (at != k->voice.end() && k->rooms.count(at->second)) id = at->second;
        else for (auto& x : k->rooms) if (x.second.guild == guild && x.second.owner == user) id = x.first;   // their own, from outside
        if (!id.empty()) { r = k->rooms[id]; auto o = k->voice.find(guild + " " + r.owner); owner_here = o != k->voice.end() && o->second == id; }
        auto h = k->hubs.find(guild); if (h != k->hubs.end()) hub = h->second;
    }
    if (hub.channel.empty()) return L"Voice channels aren't set up here. Someone with **Manage Channels** can do that with `,vcsetup`.";
    if (id.empty()) return L"Join <#" + W(hub.channel) + L"> first: that makes your own channel.";
    if (what.empty()) return L"`,vc lock` `unlock` `hide` `reveal` `claim` `limit 5` `info` `delete` `rename name` `permit @someone` `reject @someone` `bitrate 64` `transfer @someone`";
    if (what != L"claim" && what != L"info" && r.owner != user) return L"Only " + At(r.owner) + L" can do that: it's their channel." + (owner_here ? L"" : L" They left, so you can take it over with `,vc claim`.");
    if (b.Rest("GET", "/channels/" + id, "", &out) != 200) return L"That channel is gone.";
    const J ch = ParseJson(out);
    std::vector<Over> v = ReadOvers(ch);
    auto patch = [&](const std::string& body, const std::wstring& done) {
        int code = b.Rest("PATCH", "/channels/" + id, body);
        return code / 100 == 2 ? done : code == 429 ? L"Discord allows two renames in 10 minutes. Try again later." : Why(b, d, code);
    };
    auto save = [&](const std::wstring& done) { return patch("{\"permission_overwrites\":" + Overs(v) + "}", done); };
    auto own = [&](const std::string& who) { Kept k; k->rooms[id].owner = who; k->Save(); };
    if (what == L"lock" || what == L"unlock" || what == L"hide" || what == L"reveal") {
        const unsigned long long bit = what == L"lock" || what == L"unlock" ? kConnect : kSee;
        std::vector<Over> was;   // opening it again: to whoever can use "join to create"
        if (what == L"unlock" || what == L"reveal") { if (b.Rest("GET", "/channels/" + hub.channel, "", &out) != 200) return L"\"join to create\" is gone. Run `,vcsetup` again."; was = ReadOvers(ParseJson(out)); }
        bool shut = what == L"lock" || what == L"hide";
        const std::string whose = ConfId(guild, "vm.role"); OverFor(v, whose.empty() ? guild : whose, 0);   // ,vc default role
        for (auto& o : v) if (o.type == 0) {   // everyone, and any role that was let in by name
            Over h; for (auto& x : was) if (x.id == o.id) h = x;
            o.allow = (o.allow & ~bit) | (shut ? 0 : h.allow & bit);
            o.deny = (o.deny & ~bit) | (shut ? bit : h.deny & bit);
        }
        Let(v, user, kSee | kConnect); Let(v, b.id, kSee | kConnect);
        if (const std::string cat = ConfId(guild, "vm.private"); !cat.empty() && (what == L"lock" || what == L"unlock")) b.Rest("PATCH", "/channels/" + id, "{\"parent_id\":" + (shut ? Js(cat) : ConfId(guild, "vm.category").empty() ? Js(hub.category) : Js(ConfId(guild, "vm.category"))) + "}");
        return save(what == L"lock" ? L"Locked. Whoever is in here can stay; to let someone else in: `,vc permit @someone`" : what == L"unlock" ? L"Unlocked." : what == L"hide" ? L"Hidden from everyone who isn't permitted." : L"Everyone can see it again.");
    }
    if (what == L"claim") {
        if (r.owner == user) return L"It's already yours.";
        if (owner_here) return At(r.owner) + L" is still here, so it stays theirs.";
        Let(v, user, kSee | kConnect);
        std::wstring good = L"This channel is yours now.", t = save(good);
        if (t == good) own(user);
        return t;
    }
    if (what == L"permit" || what == L"transfer") {
        if (what == L"permit" && arg.rfind(L"<@&", 0) == 0) { const std::string r = TakeId(arg, true); Over& o = OverFor(v, r, 0); o.allow |= kSee | kConnect; o.deny &= ~(kSee | kConnect); return save(L"<@&" + W(r) + L"> can join now."); }
        std::wstring no; const std::string who = TakeWho(b, guild, arg, false, 0, &no);
        if (who.empty()) return no.empty() ? L"`,vc " + what + L" name`" : no;
        if (what == L"transfer") { Kept k; auto at = k->voice.find(guild + " " + who); if (at == k->voice.end() || at->second != id) return L"They have to be in the channel."; }
        Let(v, who, kSee | kConnect);
        std::wstring good = what == L"permit" ? At(who) + L" can join now." : L"This channel is " + At(who) + L"'s now.", t = save(good);
        if (what == L"transfer" && t == good) own(who);
        return t;
    }
    if (what == L"reject") {
        if (arg.rfind(L"<@&", 0) == 0) { const std::string r = TakeId(arg, true); Over& o = OverFor(v, r, 0); o.deny |= kConnect; o.allow &= ~kConnect; return save(L"<@&" + W(r) + L"> can't join any more."); }
        std::wstring no; const std::string who = TakeWho(b, guild, arg, false, 0, &no);
        if (who.empty() || who == user || who == b.id) return no.empty() ? L"`,vc reject name`" : no;
        Over& o = OverFor(v, who, 1); o.deny |= kConnect; o.allow &= ~(kSee | kConnect);
        const std::wstring good = At(who) + L" can't join any more.", t = save(good);
        bool in; { Kept k; auto at = k->voice.find(guild + " " + who); in = at != k->voice.end() && at->second == id; }
        if (t == good && in) b.Rest("PATCH", "/guilds/" + guild + "/members/" + who, "{\"channel_id\":null}");
        return t;
    }
    if (what == L"status") { const int code = b.Rest("PUT", "/channels/" + id + "/voice-status", "{\"status\":" + (arg.empty() || Low(arg) == L"off" ? "null" : Jw(arg.substr(0, 500))) + "}"); return code / 100 == 2 ? L"The status is set." : Why(b, d, code); }
    if (what == L"music") { const bool on = Low(arg) != L"off"; Over& o = OverFor(v, guild, 0); if (on) { o.deny |= 0x200000; o.allow &= ~0x200000ull; } else o.deny &= ~0x200000ull; Let(v, user, 0x200000); return save(on ? L"Only you can talk here now: it's for listening." : L"Everyone can talk again."); }
    if (what == L"role") {   // whoever is in it has that role, until they leave
        if (arg.empty() || Low(arg) == L"off") { SetConf(guild, "vrole@" + id, L""); return L"No role for being in here."; }
        const Place p = Where(b, d); std::wstring no; const std::string r = FindRole(p, arg, &no); if (no.empty()) no = RoleNo(b, p, RoleById(p, r)); if (!no.empty()) return no; if (strtoull(RoleById(p, r)["permissions"].s.c_str(), nullptr, 10) & kModRights) return L"That role has mod rights.";
        SetConf(guild, "vrole@" + id, W(r)); std::vector<std::string> in; { Kept k; for (auto& x : k->voice) if (x.second == id) in.push_back(x.first.substr(guild.size() + 1)); } for (auto& x : in) b.Rest("PUT", "/guilds/" + guild + "/members/" + x + "/roles/" + r, ""); return L"Whoever is in here has <@&" + W(r) + L"> until they leave.";
    }
    if (what == L"bitrate") { const int n = _wtoi(arg.c_str()); return n < 8 || n > 96 ? L"`,vc bitrate 64` (8 to 96)" : patch("{\"bitrate\":" + std::to_string(n * 1000) + "}", L"Bitrate: " + N(n) + L" kbps."); }
    if (what == L"rename") return arg.empty() ? L"`,vc rename new name`" : patch("{\"name\":" + Jw(arg.substr(0, 100)) + "}", L"Renamed to **" + Md(arg.substr(0, 100)) + L"**.");
    if (what == L"more" || what == L"less" || what == L"limit") {
        int n = (int)ch["user_limit"].n;
        if (what == L"limit" && (arg.empty() || arg.size() > 2 || !std::all_of(arg.begin(), arg.end(), [](wchar_t x) { return x >= L'0' && x <= L'9'; }))) return L"`,vc limit 5` (0: no limit, 99 at most)";
        n = what == L"limit" ? _wtoi(arg.c_str()) : std::clamp(n + (what == L"more" ? 1 : -1), 0, 99);
        return patch("{\"user_limit\":" + std::to_string(n) + "}", n ? L"User limit: " + N(n) + L"." : L"No user limit.");
    }
    if (what == L"info") {
        unsigned long long no = 0; for (auto& x : v) if (x.id == guild) no = x.deny;
        return L"**" + Md(W(ch["name"].s)) + L"**\nOwner: " + At(r.owner) + L"\nPeople: " + N((double)InRoom(id)) + (ch["user_limit"].n ? L" of " + N(ch["user_limit"].n) : L"") + L"\n" + (no & kConnect ? L"Locked" : L"Open") + (no & kSee ? L", hidden" : L"");
    }
    if (what == L"delete") {
        int code = b.Rest("DELETE", "/channels/" + id, "");
        if (code / 100 != 2 && code != 404) return Why(b, d, code);
        Kept k; k->rooms.erase(id); k->Save();
        return L"Deleted your channel.";
    }
    return L"`,vc lock` `unlock` `hide` `reveal` `claim` `limit 5` `info` `delete` `rename name` `permit @someone` `reject @someone` `bitrate 64` `transfer @someone`";
}

// ---------------------------------------------------------------- ,botmsg
void BotMsg(Bot& b, const J& d, const BotCmd& c, Place& p) {   // what was typed, as the bot, with up to three pictures
    std::wstring text = Slash(d) ? Opt(d, "message") : c.arg;
    bool frame = false;   // ",botmsg embed text", or embed picked in /botmsg
    for (auto& o : d["data"]["options"].a) if (o["name"].s == "embed") frame = o["value"].b;
    if (!Slash(d) && Low(text.substr(0, 5)) == L"embed" && (text.size() == 5 || iswspace(text[5]))) { frame = true; text = Trim(text.substr(5)); }
    std::vector<const J*> pics;
    for (auto& a : d["attachments"].a) pics.push_back(&a);
    for (auto& a : d["data"]["resolved"]["attachments"].o) pics.push_back(&a.second);
    if (text.empty() && pics.empty()) return Tell(b, d, L"`,botmsg your message` sends it as the bot. `,botmsg embed your message` puts it in a frame. Attach up to 3 pictures if you like.");
    if (const size_t most = frame ? 4000 : 2000; text.size() > most) return Tell(b, d, L"That's too long: " + N((double)most) + L" characters at most.");
    if (pics.size() > 3) return Tell(b, d, L"3 pictures at most.");
    double size = 0;
    for (auto x : pics) { size += (*x)["size"].n; if ((*x)["content_type"].s.rfind("image/", 0) != 0 || !OnDiscord((*x)["url"].s)) return Tell(b, d, L"Only pictures can go with it."); }
    if (size > 24e6) return Tell(b, d, L"Those pictures are too big together (24 MB at most).");
    const std::string edge = std::string("--") + kBoundary + "\r\nContent-Disposition: form-data; name=\"";
    std::string files, list, shown;
    for (size_t i = 0; i < pics.size(); i++) {
        std::string bytes, n = std::to_string(i), url = (*pics[i])["url"].s, ext = url.substr(0, url.find('?'));
        ext = ext.substr(ext.find_last_of("./") + 1);
        if (ext.empty() || ext.size() > 5 || !std::all_of(ext.begin(), ext.end(), [](unsigned char x) { return isalnum(x) != 0; })) ext = "png";
        if (b.Web(url, &bytes) != 200) return Tell(b, d, L"Couldn't get the pictures from Discord. Try again.");
        list += (i ? "," : "") + Ob({{"id", n}, {"filename", Js("picture" + n + "." + ext)}});
        shown += (i ? "," : "") + Ob({{"description", i || text.empty() ? "" : Jw(text)}, {"url", "\"https://discord.com\""}, {"image", "{\"url\":\"attachment://picture" + n + "." + ext + "\"}"}});   // one address: Discord shows them as one frame
        files += "\r\n" + edge + "files[" + n + "]\"; filename=\"picture" + n + "." + ext + "\"\r\nContent-Type: application/octet-stream\r\n\r\n" + bytes;
    }
    // pings: none for a typed one, as their own message already pinged. From /botmsg: people always; roles and everyone only for someone who may ping them
    std::string msg = Ob({{"content", text.empty() || frame ? "" : Jw(text)}, {"embeds", !frame ? "" : "[" + (pics.empty() ? Ob({{"description", Jw(text)}}) : shown) + "]"}, {"attachments", pics.empty() ? "" : "[" + list + "]"}, {"allowed_mentions", !Slash(d) ? "{\"parse\":[]}" : p.can & kPingAll ? "{\"parse\":[\"users\",\"roles\",\"everyone\"]}" : "{\"parse\":[\"users\"]}"}});
    if (!pics.empty()) msg = edge + "payload_json\"\r\nContent-Type: application/json\r\n\r\n" + msg + files + "\r\n--" + kBoundary + "--\r\n";
    const std::string path = "/channels/" + d["channel_id"].s + "/messages";
    int code = b.Rest("POST", path, msg);
    if (code != 200) return Tell(b, d, code == 413 ? L"Those pictures are too big for this server." : Why(b, d, code));
    if (Slash(d)) Tell(b, d, L"Sent."); else b.Rest("DELETE", path + "/" + d["id"].s, "");   // only the bot's message stays
}

// ---------------------------------------------------------------- ,serverstats
Reply Stats(Bot& b, const J& d) {
    const std::string id = d["guild_id"].s; std::string out;
    if (id.empty()) return Say(L"This only works in a server.");
    if (int code = b.Rest("GET", "/guilds/" + id + "?with_counts=true", "", &out); code != 200) return Say(Why(b, d, code));
    const J g = ParseJson(out);
    J ch, th; bool chs = b.Rest("GET", "/guilds/" + id + "/channels", "", &out) == 200;
    if (chs) ch = ParseJson(out);
    if (b.Rest("GET", "/guilds/" + id + "/threads/active", "", &out) == 200) th = ParseJson(out);
    double all = g["approximate_member_count"].n, bots = 0, seen = 0;
    std::string after = "0";
    for (int page = 0; b.members && page < 10 && !b.stop; page++) {   // ponytail: counts bots among the first 5000 members; more would take many calls
        if (b.Rest("GET", "/guilds/" + id + "/members?limit=500&after=" + after, "", &out) != 200) break;
        const J m = ParseJson(out);
        for (auto& x : m.a) { bots += x["user"]["bot"].b; after = x["user"]["id"].s; seen++; }
        if (m.a.size() < 500) break;
    }
    auto count = [&](std::initializer_list<int> t) { return std::count_if(ch.a.begin(), ch.a.end(), [&](auto& x) { return std::find(t.begin(), t.end(), (int)x["type"].n) != t.end(); }); };
    auto line = [](std::wstring& o, const std::wstring& t) { if (!t.empty()) o += (o.empty() ? L"" : L"\n") + t; };
    auto chan = [&](const char* k) { return g[k].s.empty() ? std::wstring(L"none") : L"<#" + W(g[k].s) + L">"; };
    Reply r = Say(W(g["description"].s)); r.priv = false;
    Embed& e = r.e;
    e.title = W(g["name"].s);
    auto cdn = [&](const char* what, const char* key) { const std::string& h = g[key].s; return h.empty() ? std::wstring() : L"https://cdn.discordapp.com/" + W(what) + L"/" + W(id) + L"/" + W(h) + (h.rfind("a_", 0) == 0 ? L".gif" : L".png") + L"?size=512"; };
    e.thumb = cdn("icons", "icon"); e.image = cdn("banners", "banner");
    double made = (double)((strtoull(id.c_str(), nullptr, 10) >> 22) + 1420070400000ull) / 1000;
    e.fields.push_back({L"Owner", At(g["owner_id"].s)});
    e.fields.push_back({L"Created", L"<t:" + N(made) + L":D>\n<t:" + N(made) + L":R>"});
    std::wstring who = N(all) + L" in all\n" + N(g["approximate_presence_count"].n) + L" online";
    if (seen >= all && seen) who += L"\n" + N(all - bots) + L" people, " + N(bots) + L" bots";
    e.fields.push_back({L"Members", who});
    std::wstring c;
    for (auto& x : {std::pair{L" text", count({0})}, std::pair{L" voice", count({2})}, std::pair{L" announcement", count({5})}, std::pair{L" forum", count({15, 16})}, std::pair{L" stage", count({13})}, std::pair{L" categories", count({4})}, std::pair{L" active threads", (ptrdiff_t)th["threads"].a.size()}})
        if (x.second) line(c, N((double)x.second) + x.first);
    if (chs) e.fields.push_back({L"Channels", N((double)ch.a.size()) + L" in all\n" + c});
    size_t moving = std::count_if(g["emojis"].a.begin(), g["emojis"].a.end(), [](auto& x) { return x["animated"].b; });
    e.fields.push_back({L"Roles", N((double)std::max<size_t>(g["roles"].a.size(), 1) - 1)});
    e.fields.push_back({L"Emojis and stickers", N((double)(g["emojis"].a.size() - moving)) + L" emojis\n" + N((double)moving) + L" animated\n" + N((double)g["stickers"].a.size()) + L" stickers"});
    e.fields.push_back({L"Boosts", N(g["premium_subscription_count"].n) + L" boosts\nLevel " + N(g["premium_tier"].n)});
    const wchar_t *levels[] = {L"none", L"low", L"medium", L"high", L"highest"}, *filter[] = {L"off", L"members without a role", L"everyone"};
    e.fields.push_back({L"Safety", L"Verification: " + std::wstring(levels[std::clamp((int)g["verification_level"].n, 0, 4)]) + L"\nMedia filter: " + filter[std::clamp((int)g["explicit_content_filter"].n, 0, 2)] + L"\n2FA for mods: " + (g["mfa_level"].n ? L"on" : L"off")});
    e.fields.push_back({L"Channels with a job", L"Rules: " + chan("rules_channel_id") + L"\nWelcome: " + chan("system_channel_id") + L"\nAFK: " + chan("afk_channel_id")});
    std::wstring f;
    for (auto& x : g["features"].a) for (auto& y : {std::pair{"COMMUNITY", L"Community"}, std::pair{"DISCOVERABLE", L"In Server Discovery"}, std::pair{"PARTNERED", L"Partnered"}, std::pair{"VERIFIED", L"Verified"}, std::pair{"WELCOME_SCREEN_ENABLED", L"Welcome screen"}, std::pair{"MEMBER_VERIFICATION_GATE_ENABLED", L"Rules screening"}, std::pair{"AUTO_MODERATION", L"AutoMod"}})
        if (x.s == y.first) line(f, y.second);
    if (!g["vanity_url_code"].s.empty()) line(f, L"discord.gg/" + W(g["vanity_url_code"].s));
    if (!f.empty()) e.fields.push_back({L"Features", f});
    e.footer = L"Server ID " + W(id) + L" \u00b7 " + W(g["preferred_locale"].s);
    return r;
}

// ---------------------------------------------------------------- the commands, and what someone needs to use them
struct ServerDo { const wchar_t *name, *right; unsigned long long need; void (*run)(Bot&, const J&, const BotCmd&, Place&); };
void VcTyped(Bot& b, const J& d, const BotCmd& c, Place&) {   // typed: the command goes at once, the answer a little later
    if (!Slash(d)) b.Rest("DELETE", "/channels/" + d["channel_id"].s + "/messages/" + d["id"].s, "");
    const std::wstring t = VcDo(b, d, c.arg);
    if (Slash(d)) Tell(b, d, t); else Brief(b, d, t, 8000);
}
void Giveaway(Bot& b, const J& d, const BotCmd& c, Place&) {   // ",giveaway a prize", or just a number: how many winners
    GiveDraft x; x.channel = d["channel_id"].s;
    if (!Slash(d) && !c.arg.empty() && c.arg.size() < 3 && std::all_of(c.arg.begin(), c.arg.end(), iswdigit)) x.winners = std::clamp(_wtoi(c.arg.c_str()), 1, 20); else x.prize = c.arg.substr(0, 200);
    Draft(&Store::give_drafts, Show(b, d, GivePanel(b, x)), x);
}
void TicketSetup(Bot& b, const J& d, const BotCmd&, Place&) {
    DeskDraft x; x.channel = d["channel_id"].s; x.title = L"Help & Support"; x.text = L"Need assistance or have an issue to report? Our staff team is here to help."; x.kinds = {kDeskKinds[0], kDeskKinds[1]};
    Draft(&Store::desk_drafts, Show(b, d, DeskPanel(b, x)), x);
}
const ServerDo kServer[] = {
    {L"ban", L"Ban Members", kBan, Ban}, {L"kick", L"Kick Members", kKick, Kick}, {L"time", L"Timeout Members", kTimeOut, Time}, {L"role", L"", 0, Role}, {L"purge", L"Manage Messages", kMessages, Purge}, {L"autorole", L"Manage Roles", kRoles, AutoRole},
    {L"giveaway", L"Manage Server", kServerRight, Giveaway}, {L"ticketsetup", L"Manage Server", kServerRight, TicketSetup}, {L"botmsg", L"Manage Server", kServerRight, BotMsg}, {L"vcsetup", L"Manage Channels", kChannels, VcSetup}, {L"vc", L"", 0, VcTyped}};
#include "bot_manage.h"
#include "bot_setup.h"
#include "bot_social.h"
#include "bot_table.h"
const ServerDo* InServer(const std::wstring& name) { if (const ServerDo* x = More(name)) return x; for (auto& x : kServer) if (name == x.name) return &x; return nullptr; }
std::string SubOf(const BotCmd& c) { const Extra* x = More(c.name); std::wstring line = c.arg; return x ? Route(*x, line) : ""; }

std::wstring NotYou(Bot& b, const J& d, const Place& p, const ServerDo& s) {   // why this person can't use it here, or ""
    if (s.run == Purge && (d["guild_id"].s.empty() || b.Owner(p.user))) return L"";   // it says itself why it can't in a DM; the bot's owner may anywhere
    if (d["guild_id"].s.empty()) return L"This only works in a server.";
    if (!p.ok) return p.code == 403 || p.code == 404 ? L"The bot isn't in this server yet.\n" + GiveRights(b, d) + L", then try again." : Why(b, d, p.code);
    return (p.can & s.need) == s.need ? L"" : L"You need the **" + std::wstring(s.right) + L"** right in this server for that.";
}
void RunServer(Bot& b, const J& d, const BotCmd& typed, const ServerDo& s) {   // typed, or a / command
    BotCmd c = typed; const Extra* x = More(c.name); std::wstring line = c.arg; std::string sub = x ? Route(*x, line) : ""; ServerDo need = s;
    if (Slash(d)) Hush(b, d);
    Place p = Where(b, d);
    auto right = [&] { need = s; if (x) for (auto& y : Subs(*x)) if (y.name == sub && y.right) { need.need = RightOf(y.right).bit; need.right = RightOf(y.right).name; } return NotYou(b, d, p, need); };
    std::wstring no = right();
    if (x && !no.empty() && p.ok && !Slash(d)) for (auto& y : Subs(*x)) if (y.def && sub != y.name && sub[0] != '?') { const std::string was = sub; sub = y.name; if (right().empty()) { no.clear(); line = typed.arg; } else sub = was; }   // ",suggest reset the map" from someone who can't reset one: that's their suggestion
    if (!no.empty()) return Tell(b, d, no);
    if (c.name == L"vc" && !Slash(d) && !sub.empty() && sub[0] == '?') return VcTyped(b, d, c, p);   // goes again after a few seconds, like all of ,vc
    if (x && !sub.empty() && sub[0] == '?') {   // no part of it was typed: how it's set now, and what there is
        const std::wstring all = sub == "?" ? Settings(p.id, c.name) : L"";
        return Tell(b, d, (all.empty() || all.size() > 1800 ? L"" : all + L"\n") + Usage(c.name, L",", sub.size() > 1 && sub != "??" ? sub.substr(1) : ""));
    }
    if (x) c.arg = Trim(W(sub) + L" " + line);
    std::map<std::string, std::wstring> was; { Kept k; was = k->conf[p.id]; }
    s.run(b, d, c, p);
    if (x) Changed(b, d, p.id, was, c.name + (sub.empty() ? L"" : L" " + W(sub)));   // ,settings auditlog
}
bool Press(Bot& b, const J& d) {   // a button, a menu or a filled-in prompt. False: not one of these
    std::vector<std::string> w;
    std::string id = d["data"]["custom_id"].s + " ";
    for (size_t a = 0, e; (e = id.find(' ', a)) != std::string::npos; a = e + 1) w.push_back(id.substr(a, e - a));
    if (w.size() < 2) return false;
    const std::string &k = w[0], &what = w[1];
    if (k == "vc") { Hush(b, d); Tell(b, d, VcDo(b, d, W(what))); return true; }
    if (k == "ga" && what == "in") { GiveEnter(b, d); return true; }
    if (k == "tk" && what == "open" && w.size() > 2) { TicketOpen(b, d, (size_t)atoi(w[2].c_str()), d["message"]["id"].s, false); return true; }
    if (k == "tk" && what == "form" && w.size() > 3) { TicketOpen(b, d, (size_t)atoi(w[2].c_str()), w[3], true); return true; }
    if (k == "tk" && what == "claim") { TicketClaim(b, d); return true; }
    if (k == "tk" && (what == "close" || what == "yes" || what == "done" || what == "stay" || what == "gone")) { TicketClose(b, d, what); return true; }
    if (k == "mg" || k == "rr" || k == "rm" || k == "sg" || k == "cf" || k == "pn" || k == "gc" || k == "ap" || k == "rs") { MorePress(b, d, w); return true; }
    if (k == "pg") {   // under ,purge: the whole channel
        Place p = Where(b, d);
        if (!p.ok || !(p.can & kChannels)) Whisper(b, d, p.ok ? L"You need the **Manage Channels** right in this server for that." : Why(b, d, p.code));
        else if (what == "ask") Whisper(b, d, L"This puts a fresh copy of this channel in its place (same name, spot and rights) and deletes this one with **every** message, pin and thread in it. Links to it stop working. It can't be undone.", Buttons(Button(4, "Yes, empty it", "pg yes")));
        else if (what == "yes") { Swap(b, d, L"Emptying..."); Empty(b, d, p); }
        return true;
    }
    const std::wstring set = k == "ga" ? L"giveaway" : k == "tk" ? L"ticketsetup" : k == "ar" ? L"autorole" : L""; const ServerDo* s = nullptr;
    for (auto& x : kServer) if (set == x.name) s = &x;
    if (!s) return false;
    Place p = Where(b, d);   // set-up: the same right as for the command, whoever presses
    std::wstring no = NotYou(b, d, p, *s);
    if (!no.empty()) { Whisper(b, d, no); return true; }
    if (k == "ar") AutoRolePick(b, d, p, what == "off"); else if (k == "ga") GivePress(b, d, w, p); else DeskPress(b, d, w, p);
    return true;
}

// ---------------------------------------------------------------- what happens in the servers (from the gateway)
// The bot stays only in servers on the whitelist (Store::guilds) and leaves any other at once. What the user adds it to, or owns, goes on the list by itself.
void Guard(Bot& b, const std::string& guild, const std::string& owner) {
    for (int i = 0; i < 30 && !b.stop; i++) { { std::lock_guard<std::mutex> l(b.m); if (!b.owner.empty()) break; } b.Wait(1000); }
    { std::lock_guard<std::mutex> l(b.m); if (b.owner.empty() || b.stop) return; }   // it isn't known yet who the user is: asked again on the next connection
    bool mine = b.Allowed(owner), sure = true;
    for (int i = 0; i < 3 && !mine; i++) {   // the log can be a moment behind
        std::string out, by;
        b.Wait(2000);
        int code = b.Rest("GET", "/guilds/" + guild + "/audit-logs?action_type=28&limit=50", "", &out);   // 28: a bot was added
        sure = code == 200 || code == 403;
        const J log = ParseJson(out);
        for (auto& e : log["audit_log_entries"].a) if (by.empty() && e["target_id"].s == b.id) by = e["user_id"].s;   // newest first
        mine = b.Allowed(by);
        if (!by.empty() || code == 403) break;
    }
    if (b.stop || (!mine && !sure)) return;
    { Kept k; if (mine && k->guilds.insert(guild).second) k->Save(); if (k->guilds.count(guild)) return; }   // or it was whitelisted just now
    Log("bot: left server %s, which isn't whitelisted: %d", guild.c_str(), b.Rest("DELETE", "/users/@me/guilds/" + guild, ""));
}
// ",whitelist" or "/whitelist list": the list. ",whitelist add <server ID or invite>": anyone may add the bot there. ",whitelist remove <...>": not any more, and it leaves.
void Whitelist(Bot& b, const J& d, const BotCmd& c) {   // only for the user (ForUser)
    std::wstring line = c.arg, rest = line; const std::wstring w = Word(rest); const bool off = w == L"remove" || w == L"delete"; if (off || w == L"add") line = rest;
    std::string out, id = U8(line); std::map<std::string, std::wstring> in; std::wstring name;   // in: where the bot is now
    const bool read = b.Rest("GET", "/users/@me/guilds?limit=200", "", &out) == 200; if (read) for (auto& x : ParseJson(out).a) in[x["id"].s] = W(x["name"].s);
    const std::wstring how = L"`,whitelist add` or `,whitelist remove`, then a server's ID or an invite to it.";
    if (line.empty() || w == L"list") {
        std::vector<std::wstring> v; { Kept k; for (auto& x : k->guilds) v.push_back(in.count(x) ? L"**" + Md(in[x]) + L"** `" + W(x) + L"`" : L"`" + W(x) + L"`" + (read ? L" (the bot isn't in it)" : L"")); }
        return Tell(b, d, (v.empty() ? L"No server is whitelisted." : L"The bot stays in these servers and leaves any other:\n" + Lines(v)) + L"\n" + how);
    }
    if (!IsId(id)) {   // an invite: only Discord's own links, so a stray word is never looked up
        const bool link = id.find("discord.gg/") != std::string::npos || id.find("discord.com/invite/") != std::string::npos; id = id.substr(0, id.find_first_of("? ")); id = id.substr(id.rfind('/') + 1);
        if (!link || id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") != std::string::npos || b.Rest("GET", "/invites/" + id, "", &out) != 200) return Tell(b, d, L"Which server? " + how);
        const J g = ParseJson(out)["guild"]; id = g["id"].s; name = W(g["name"].s); if (!IsId(id)) return Tell(b, d, L"That invite isn't to a server.");
    }
    if (name.empty() && in.count(id)) name = in[id];
    const std::wstring who = name.empty() ? L"`" + W(id) + L"`" : L"**" + Md(name) + L"**"; bool was; { Kept k; was = k->guilds.count(id); if (off ? k->guilds.erase(id) != 0 : k->guilds.insert(id).second) k->Save(); }
    if (off) {
        Tell(b, d, !was && !in.count(id) ? who + L" wasn't whitelisted." : who + L" isn't whitelisted any more" + (in.count(id) ? L", so the bot leaves it now." : L"."));
        if (in.count(id)) Log("bot: left server %s, taken off the whitelist: %d", id.c_str(), b.Rest("DELETE", "/users/@me/guilds/" + id, "")); return;
    }
    if (in.count(id)) return Tell(b, d, who + L" is whitelisted. The bot is in it already.");
    const bool open = b.Rest("GET", "/applications/@me", "", &out) != 200 || ParseJson(out)["bot_public"].t != J::Bool || ParseJson(out)["bot_public"].b;
    Tell(b, d, who + L" is whitelisted: the bot stays there, whoever adds it.\n[Add it to that server](https://discord.com/oauth2/authorize?client_id=" + W(b.app) + L"&integration_type=0&scope=bot+applications.commands&permissions=" + std::to_wstring(kBotRights) + L"&guild_id=" + W(id) + L")" +
               (open ? L"" : L"\nOnly you can add it for now: **Public Bot** is off in the Developer Portal (Bot page)."));
}
void OnEvent(std::shared_ptr<Bot> b, const std::string& t, const J& d) {   // in the order they happen: anything that takes time goes to a thread
    MoreEvents(b, t, d);
    if (t == "READY") {
        Kept k;
        k->voice.clear();
        if (!k->known) { k->known = true; for (auto& x : d["guilds"].a) k->guilds.insert(x["id"].s); k->Save(); }   // where it already was stays
    } else if (t == "GUILD_CREATE") {   // one we're in (after every connection), or a new one
        const std::string id = d["id"].s, owner = d["owner_id"].s;
        std::vector<std::string> empty; bool fresh, changed = false;
        {
            Kept k;
            fresh = !k->guilds.count(id);
            std::erase_if(k->voice, [&](auto& x) { return x.first.rfind(id + " ", 0) == 0; });
            for (auto& v : d["voice_states"].a) k->voice[id + " " + v["user_id"].s] = v["channel_id"].s;
            for (auto it = k->rooms.begin(); it != k->rooms.end();) {
                bool there = it->second.guild != id || std::any_of(d["channels"].a.begin(), d["channels"].a.end(), [&](auto& c) { return c["id"].s == it->first; });
                if (there && it->second.guild == id && std::none_of(k->voice.begin(), k->voice.end(), [&](auto& v) { return v.second == it->first; })) empty.push_back(it->first);   // everyone left while the bot was off
                if (there) ++it; else { it = k->rooms.erase(it); changed = true; }
            }
            if (changed) k->Save();
        }
        for (auto& x : d["presences"].a) Hear(*b, x);
        bool old; { Kept k; auto h = k->hubs.find(id); old = h != k->hubs.end() && h->second.panel.empty(); }
        if (old) Go(*b, [b, id] { VcRefresh(*b, id); });   // a voice panel from before 0.3.16
        const std::string name = Safe(*b, &Bot::name);
        for (auto& r : d["roles"].a) if (r["tags"]["bot_id"].s == b->id && !name.empty() && r["name"].s != name)   // named after the app when it was added
            Go(*b, [b, path = "/guilds/" + id + "/roles/" + r["id"].s, name] { Log("bot: its role is called %s now: %d", name.c_str(), b->Rest("PATCH", path, "{\"name\":" + Js(name) + "}")); });
        for (auto& r : empty) Go(*b, [b, r] { DropRoom(*b, r); });
        if (fresh) Go(*b, [b, id, owner] { Guard(*b, id, owner); });
    } else if (t == "PRESENCE_UPDATE") Hear(*b, d);
    else if (t == "GUILD_DELETE") {
        // removed from a server: it stays whitelisted, until ,whitelist remove
    } else if (t == "VOICE_STATE_UPDATE") {
        const std::string key = d["guild_id"].s + " " + d["user_id"].s, now = d["channel_id"].s;
        std::string old; bool drop, make;
        {
            Kept k;
            auto it = k->voice.find(key);
            if (it != k->voice.end()) old = it->second;
            if (now.empty()) k->voice.erase(key); else k->voice[key] = now;
            drop = old != now && k->rooms.count(old) && std::none_of(k->voice.begin(), k->voice.end(), [&](auto& x) { return x.second == old; });
            auto h = k->hubs.find(d["guild_id"].s);
            make = old != now && !now.empty() && h != k->hubs.end() && h->second.channel == now;
        }
        if (drop) Go(*b, [b, old] { DropRoom(*b, old); });
        if (make) Go(*b, [b, d] { NewRoom(*b, d); });
    } else if (t == "GUILD_MEMBER_ADD") {
        std::string role;
        { Kept k; auto it = k->autorole.find(d["guild_id"].s); if (it != k->autorole.end()) role = it->second; }
        if (!role.empty() && !d["user"]["bot"].b) Go(*b, [b, d, role] { b->Rest("PUT", "/guilds/" + d["guild_id"].s + "/members/" + d["user"]["id"].s + "/roles/" + role, ""); });
    } else if (t == "GUILD_MEMBER_UPDATE") {
        const J& until = d["communication_disabled_until"];
        if (&until != &J::None() && until.s.empty()) Forget(d["guild_id"].s, d["user"]["id"].s);   // a mod removed the time-out
    } else if (t == "CHANNEL_DELETE") {
        Kept k;
        if (k->rooms.erase(d["id"].s) + k->tickets.erase(d["id"].s)) k->Save();
    }
}
void Tick(Bot& b, int64_t now) {   // every few seconds
    static std::atomic<int64_t> next{0};
    Draw(b, now);
    MoreTick(b, now);
    if (now >= next) { next = now + 3600; Renew(b, now); }
}

std::string ServerSlash() {   // the / commands for servers only. Discord hides each from people without the right for it; NotYou checks it again
    auto opt = [](int type, const char* n, const char* d, bool must, const char* more = "") { return "{\"type\":" + std::to_string(type) + ",\"name\":\"" + n + "\",\"description\":\"" + d + "\",\"required\":" + (must ? "true" : "false") + more + "}"; };
    auto cmd = [](const wchar_t* n, const char* d, const std::string& o = "") {
        const ServerDo* s = InServer(n); const unsigned long long need = std::wstring(n) == L"remove" ? kAdmin : s ? s->need : 0;
        return ",{\"type\":1,\"name\":" + Jw(n) + ",\"description\":\"" + d + "\",\"integration_types\":[0],\"contexts\":[0]" + (need ? ",\"default_member_permissions\":" + Num64(need) : "") + ",\"options\":[" + o + "]}";
    };
    const std::string who = opt(6, "user", "Who", true), why = "," + opt(3, "reason", "Why (shows in the audit log)", false, ",\"max_length\":400");
    std::string pics;
    for (const char* n : {"image1", "image2", "image3"}) pics += "," + opt(11, n, "A picture to send with it", false);
    return cmd(L"ban", "Ban someone", who + why) + cmd(L"kick", "Kick someone", who + why) +
           cmd(L"time", "Time someone out", who + "," + opt(3, "time", "10m, 2h, 1d, 1w, or off. Empty: until a mod removes it", false) + why) +
           cmd(L"role", "Give someone a role", who + "," + opt(8, "role", "Which role", true)) +
           cmd(L"purge", "Delete the last messages in this channel", opt(4, "amount", "How many, 1 to 500 (empty: 500)", false, ",\"min_value\":1,\"max_value\":500") + "," + opt(3, "only", "Only messages from or with these", false, ",\"choices\":[{\"name\":\"bots\",\"value\":\"bots\"},{\"name\":\"people\",\"value\":\"humans\"},{\"name\":\"links\",\"value\":\"links\"},{\"name\":\"files\",\"value\":\"files\"},{\"name\":\"images\",\"value\":\"images\"},{\"name\":\"embeds\",\"value\":\"embeds\"},{\"name\":\"webhooks\",\"value\":\"webhooks\"},{\"name\":\"stickers\",\"value\":\"stickers\"},{\"name\":\"mentions\",\"value\":\"mentions\"},{\"name\":\"activity\",\"value\":\"activity\"},{\"name\":\"emoji\",\"value\":\"emoji\"},{\"name\":\"emotes\",\"value\":\"emotes\"},{\"name\":\"reactions (only those)\",\"value\":\"reactions\"}]") + "," + opt(6, "user", "Only messages of this person", false) + "," + opt(3, "contains", "Only messages with this in them", false, ",\"max_length\":100") + "," + opt(3, "startswith", "Only messages that start with this", false) + "," + opt(3, "endswith", "Only messages that end with this", false) + "," + opt(3, "before", "Only messages before this one (a link)", false) + "," + opt(3, "after", "Only messages after this one (a link)", false)) +
           cmd(L"botmsg", "Send a message as the bot", opt(3, "message", "What it says", false, ",\"max_length\":4000") + "," + opt(5, "embed", "Put it in a frame", false) + pics) +
           cmd(L"serverstats", "Everything about this server") +
           cmd(L"remove", "Delete every channel and role in your server (bot owner only)", opt(3, "confirm", "Type yes to really do it. Leave it empty to see what would be deleted", false)) +
           cmd(L"ticketsetup", "Set up a ticket system with up to 5 options") + cmd(L"vcsetup", "Set up voice channels that people make themselves") + MoreSlash();
}
