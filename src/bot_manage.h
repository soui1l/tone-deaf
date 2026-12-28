// The rest of the server commands, part 1: how commands are described and read, everything in bot_fields.h (Config), moderation, channels and roles.
// Part 2 is bot_setup.h, part 3 bot_social.h; the list of commands, what happens in a server and what the dashboard asks are in bot_table.h.
// A new command: its function and a line in kMore (bot_table.h). ,cmds and "how to type it" are made from that line's spec. It's typed only: see MoreSlash.

// ---------------------------------------------------------------- rights, by one letter
struct Right { char c; unsigned long long bit; const wchar_t* name; };
constexpr Right kRights[] = {{'_', 0, L""}, {'S', kServerRight, L"Manage Server"}, {'M', kMessages, L"Manage Messages"}, {'R', kRoles, L"Manage Roles"}, {'C', kChannels, L"Manage Channels"}, {'B', kBan, L"Ban Members"}, {'K', kKick, L"Kick Members"}, {'T', kTimeOut, L"Timeout Members"},
                             {'A', kAdmin, L"Administrator"}, {'N', 0x8000000, L"Manage Nicknames"}, {'E', 1ull << 30, L"Manage Expressions"}, {'V', 0x1000000, L"Move Members"}, {'W', 1ull << 29, L"Manage Webhooks"}, {'H', 1ull << 34, L"Manage Threads"}};
const Right& RightOf(char c) { for (auto& r : kRights) if (r.c == c) return r; return kRights[0]; }

// ---------------------------------------------------------------- specs: "warn's" is "user@ reason?", one with parts "*add=Make a role(name color?);filter list=..."
// A part with a space in it is one of a group. * before its name: what's meant when no part fits. name^S: it needs that right instead of the command's.
// After an argument: @ a person, & a role, ! either, # a channel, % a number, + a file, else text; ? it can be left out; {a,b} only these. | before it: typed with a | in front.
struct ArgSpec { std::string name; int type = 3; bool must = true, bar = false; std::vector<std::string> picks; };
struct SubSpec { std::string name, about; std::vector<ArgSpec> args; char right = 0; bool def = false; };   // name "": the command itself
struct Extra : ServerDo {
    const wchar_t *module, *what; const char* spec;
    Extra(const wchar_t* n, char r, void (*f)(Bot&, const J&, const BotCmd&, Place&), const wchar_t* m, const wchar_t* w, const char* s) : ServerDo{n, RightOf(r).name, RightOf(r).bit, f}, module(m), what(w), spec(s) {}
};
const Extra* More(const std::wstring& name);

std::vector<ArgSpec> ReadArgs(const std::string& s) {
    std::vector<ArgSpec> v;
    for (size_t a = 0; a < s.size();) {
        size_t e = std::min(s.find(' ', a), s.size()); std::string t = s.substr(a, e - a); a = e + 1;
        if (t.empty()) continue;
        ArgSpec x;
        if (t[0] == '|') { x.bar = true; t.erase(0, 1); }
        if (size_t p = t.find('{'); p != std::string::npos) {
            std::string all = t.substr(p + 1, t.size() - p - 2) + ","; t.resize(p);
            for (size_t i = 0, c; (c = all.find(',', i)) != std::string::npos; i = c + 1) x.picks.push_back(all.substr(i, c - i));
        }
        if (t.back() == '?') { x.must = false; t.pop_back(); }
        static const int types[] = {6, 8, 9, 7, 4, 11};
        if (size_t k = std::string("@&!#%+").find(t.back()); k != std::string::npos) { x.type = types[k]; t.pop_back(); }
        x.name = t; v.push_back(x);
    }
    return v;
}
std::vector<SubSpec> Read(const std::string& s) {
    std::vector<SubSpec> v;
    if (s.find('=') == std::string::npos) { v.push_back({"", "", ReadArgs(s)}); return v; }
    for (size_t a = 0; a < s.size();) {
        const size_t e = std::min(s.find(';', a), s.size()), eq = s.find('=', a); size_t open = s.find('(', eq); while (open < e && s[open - 1] == ' ') open = s.find('(', open + 1); const bool args = open < e;   // "(asks first)" after a space is text
        SubSpec x; x.name = s.substr(a, eq - a);
        if (x.name[0] == '*') { x.def = true; x.name.erase(0, 1); }
        if (const size_t r = x.name.find('^'); r != std::string::npos) { x.right = x.name[r + 1]; x.name.resize(r); }
        x.about = s.substr(eq + 1, (args ? open : e) - eq - 1);
        if (args) x.args = ReadArgs(s.substr(open + 1, e - open - 2));
        v.push_back(x); a = e + 1;
    }
    return v;
}
bool EndsOn(const std::wstring& part) { return part == L"on" || part.ends_with(L" on"); }
std::string SpecOf(const Extra& x) {   // its own, and a part for each setting it has in bot_fields.h
    std::string s = x.spec; const std::string right = x.need ? "" : "^S";
    for (auto& f : kFields) {
        const std::wstring cmd = f.cmd;
        if (cmd.rfind(std::wstring(x.name) + L" ", 0) != 0) continue;
        const std::wstring part = cmd.substr(wcslen(x.name) + 1); const std::string label = U8(f.label), sep = s.empty() ? "" : ";";
        if (EndsOn(part)) {
            const std::string base = U8(part.substr(0, part.size() - 2)); bool where = false;   // ",counting on #channel": there's a setting for the channel too
            for (auto& y : kFields) where = where || (y.kind == 'c' && std::wstring(y.cmd) == std::wstring(x.name) + L" " + W(base) + L"channel");
            s += sep + base + "on" + right + "=" + label + (where ? "(channel#?)" : "") + ";" + base + "off" + right + "=Turn it off"; continue;
        }
        s += sep + U8(part) + right + "=" + label + "(" + (f.kind == 'c' ? "channel#? off?{off}" : f.kind == 'r' ? "role&? off?{off}" : f.kind == 'n' ? "number%" : f.kind == 't' ? "state{on,off}" : f.kind == 'p' ? "what{" + U8(f.pick) + "}" : std::string("text?")) + ")";
    }
    return s;
}
const std::vector<SubSpec>& Subs(const Extra& x) {
    static std::mutex m; static std::map<std::wstring, std::vector<SubSpec>> all;
    std::lock_guard<std::mutex> l(m); auto [it, fresh] = all.try_emplace(x.name); if (fresh) it->second = Read(SpecOf(x)); return it->second;
}
std::wstring ArgText(const SubSpec& s) {   // "@user time [reason]", as ,cmds shows it
    std::wstring o;
    for (auto& a : s.args) {
        std::wstring n = W(a.name);
        if (!a.picks.empty()) { n.clear(); for (auto& x : a.picks) n += (n.empty() ? L"" : L"/") + W(x); }
        n = (a.type == 6 || a.type == 9 ? L"@" : a.type == 7 ? L"#" : L"") + n;
        o += (o.empty() ? L"" : L" ") + (a.bar ? std::wstring(L"| ") : L"") + (a.must ? n : L"[" + n + L"]");
    }
    return o;
}
std::wstring Usage(const std::wstring& name, const std::wstring& pre = L",", const std::string& only = "") {   // only: one part or one group
    std::wstring o, rest; const Extra& x = *More(name); const auto& subs = Subs(x); size_t left = 0;
    for (auto& s : subs) {
        if (!only.empty() && s.name != only && s.name.rfind(only + " ", 0) != 0) continue;
        const std::wstring args = ArgText(s), line = (o.empty() ? L"`" : L"\n`") + pre + name + (s.name.empty() ? L"" : L" " + W(s.name)) + (args.empty() ? L"" : L" " + args) + L"` " + (s.about.empty() ? std::wstring(x.what) : W(s.about));
        if (o.size() + line.size() <= 3400) { o += line; continue; }
        left++; const std::wstring see = L" `,cmds " + name + L" " + W(s.name.substr(0, s.name.find(' '))) + L"`"; if (rest.find(see) == std::wstring::npos) rest += see;
    }
    return left ? o + L"\nand " + N((double)left) + L" more:" + rest : o;
}
std::vector<std::string> Alike(const std::string& w) {   // other words people type for the same part
    static const std::vector<std::vector<std::string>> all = {{"remove", "delete", "del"}, {"on", "enable"}, {"off", "disable"}, {"config", "status", "settings", "menu"}, {"add", "create"}, {"color", "colour"}, {"view", "show"}, {"name", "rename"}, {"message", "text"}, {"list", "all", "menu"}};
    std::vector<std::string> v{w};
    for (auto& g : all) if (std::find(g.begin(), g.end(), w) != g.end()) for (auto& x : g) if (x != w) v.push_back(x);
    return v;
}
// Which part of a command a line starts with; the line keeps the rest. "?x": only the group x, "?": nothing typed, "??": no such part.
std::string Route(const Extra& x, std::wstring& line) {
    const auto& subs = Subs(x);
    if (subs[0].name.empty()) return "";
    std::wstring a = line; const std::string first = U8(Word(a)); std::wstring b = a; const std::string second = U8(Word(b));
    auto has = [&](const std::string& n) { return std::any_of(subs.begin(), subs.end(), [&](auto& s) { return s.name == n; }); };
    for (auto& f : Alike(first)) if (!second.empty()) for (auto& s : Alike(second)) { if (has(f + " " + s)) { line = b; return f + " " + s; } if (s == "toggle" && has(f + " on")) { line = L"toggle"; return f + " on"; } }
    for (auto& f : Alike(first)) if (has(f)) { line = a; return f; }
    if (first == "toggle" && has("on")) { line = a.empty() ? L"toggle" : a; return "on"; }
    for (auto& f : Alike(first)) for (auto& u : subs) if (!first.empty() && u.name.rfind(f + " ", 0) == 0) { line = a; if (!a.empty()) for (auto y : {"add", "set", "on"}) if (has(f + " " + y)) return f + " " + y; for (auto y : {"list", "config", "view"}) if (has(f + " " + y)) return f + " " + y; return "?" + f; }
    for (auto& u : subs) if (u.def) return u.name;
    return first.empty() ? "?" : "??";
}
// A / command's options as if they were typed: Discord sends them in the order someone filled them in, and only an ID for a person, role or channel.
std::wstring Ordered(const J& d, const Extra& x) {
    const J* in = &d["data"]["options"]; std::wstring o; std::string sub;
    for (int deep = 0; deep < 2 && !in->a.empty() && (in->a[0]["type"].n == 1 || in->a[0]["type"].n == 2); deep++) { sub += (sub.empty() ? "" : " ") + in->a[0]["name"].s; in = &in->a[0]["options"]; }
    if (sub.empty()) for (auto& s : Subs(x)) if (s.def) sub = s.name;   // "/giveaway"
    o = W(sub);
    for (auto& s : Subs(x)) if (s.name == sub) for (auto& a : s.args) for (auto& v : in->a) {
        if (v["name"].s != a.name || a.type == 11) continue;
        std::wstring t = OptText(v["value"]); const bool id = IsId(U8(t));
        if (id && a.type >= 6 && a.type <= 9) t = (a.type == 7 ? L"<#" : a.type == 8 || (a.type == 9 && d["data"]["resolved"]["roles"][U8(t).c_str()].t == J::Obj) ? L"<@&" : L"<@") + t + L">";
        o += (a.bar ? L" | " : L" ") + t;
    }
    return Trim(o);
}

// ---------------------------------------------------------------- reading what was typed
std::wstring AfterBar(std::wstring& s) {   // "a | b": b, and s is a
    const size_t bar = s.find(L'|'); if (bar == std::wstring::npos) return L"";
    const std::wstring r = Trim(s.substr(bar + 1)); s = Trim(s.substr(0, bar)); return r;
}
std::string TakeChan(std::wstring& s) {   // "<#123>" or an ID at the start of s, which keeps the rest
    if (s.rfind(L"<#", 0) != 0) return !s.empty() && iswdigit(s[0]) ? TakeId(s) : "";
    const size_t e = s.find(L'>'); const std::string id = e == std::wstring::npos ? "" : U8(s.substr(2, e - 2));
    if (!IsId(id)) return "";
    s = Trim(s.substr(e + 1)); return id;
}
std::string RoleAt(Bot& b, const Place& p, std::wstring& s, std::wstring* no, bool give = true) {   // the role at the start of s; s keeps what's after it (typed: after a |). give: one this person may hand out
    std::string id = TakeId(s, true);
    if (id.empty()) {
        std::wstring name = s, rest = AfterBar(name); s = rest;
        if (name.rfind(L"@", 0) == 0) name.erase(0, 1);
        if (name.empty()) return "";
        id = FindRole(p, name, no);
    } else if (!s.empty() && s[0] == L'|') s = Trim(s.substr(1));
    if (no->empty()) *no = give ? RoleNo(b, p, RoleById(p, id)) : RoleById(p, id).t == J::Obj ? L"" : L"There's no such role here.";
    return no->empty() ? id : "";
}
std::string Dump(const J& j) {   // JSON again, for messages the bot changes a part of
    std::string o;
    switch (j.t) {
        case J::Null: return "null"; case J::Bool: return j.b ? "true" : "false"; case J::Str: return Js(j.s);
        case J::Num: { char n[40]; snprintf(n, 40, j.n == std::floor(j.n) ? "%.0f" : "%.10g", j.n); return n; }
        case J::Arr: for (auto& x : j.a) o += (o.empty() ? "" : ",") + Dump(x); return "[" + o + "]";
        case J::Obj: for (auto& x : j.o) o += (o.empty() ? "" : ",") + Js(x.first) + ":" + Dump(x.second); return "{" + o + "}";
    }
    return "null";
}
std::vector<J> Members(Bot& b, const std::string& g, size_t most = 10000) {   // ponytail: the first 10000 people; more would take minutes
    std::vector<J> v; std::string after = "0", out;
    while (v.size() < most && !b.stop && b.Rest("GET", "/guilds/" + g + "/members?limit=500&after=" + after, "", &out) == 200) {
        const J m = ParseJson(out); v.insert(v.end(), m.a.begin(), m.a.end());
        if (m.a.size() < 500) break;
        after = m.a.back()["user"]["id"].s;
    }
    return v;
}
J Self(const Bot& b) { return ParseJson("{\"author\":{\"id\":" + Js(b.id) + ",\"username\":\"paint\"}}"); }   // who did it, when nobody asked
void Sure(Bot& b, const J& d, const std::wstring& t, const char* yes, const std::string& id) { Tell(b, d, t, Buttons(Button(4, yes, id))); }
std::wstring Lines(const std::vector<std::wstring>& v, size_t most = 30) { std::wstring o; size_t i = 0; for (; i < v.size() && i < most && o.size() + v[i].size() < 3700; i++) o += (i ? L"\n" : L"") + v[i]; return v.size() > i ? o + L"\nand " + N((double)(v.size() - i)) + L" more" : o; }
std::wstring Ago(int64_t t) { return L"<t:" + std::to_wstring(t) + L":R>"; }
int64_t MadeAt(const std::string& id) { return (int64_t)(((strtoull(id.c_str(), nullptr, 10) >> 22) + 1420070400000ull) / 1000); }
void Keep(const std::string& g, const std::string& start, size_t most) { auto v = Under(g, start); for (size_t i = 0; i + most < v.size(); i++) SetConf(g, start + v[i].first, L"", true); }   // only the newest (IDs grow)
std::vector<std::wstring> Split(const std::wstring& s, wchar_t by) { std::vector<std::wstring> v; for (size_t a = 0; a <= s.size();) { const size_t e = std::min(s.find(by, a), s.size()); if (auto t = Trim(s.substr(a, e - a)); !t.empty()) v.push_back(t); a = e + 1; } return v; }
std::wstring Join(const std::vector<std::wstring>& v, const wchar_t* by) { std::wstring o; for (auto& x : v) o += (o.empty() ? L"" : by) + x; return o; }
std::wstring TakeEmoji(std::wstring& s) { size_t e = s[0] == L'<' ? s.find(L'>') : s.find_first_of(L" \n|"); if (s[0] == L'<' && e != std::wstring::npos) e++; const std::wstring t = s.substr(0, e); s = e == std::wstring::npos ? L"" : Trim(s.substr(e)); return t; }   // the first one in s
std::string EmojiKey(std::wstring t) {   // what two spellings of one emoji have in common: a custom one's ID, else itself without "show it as a picture"
    if (t.empty()) return "";
    if (t[0] == L'<') { const size_t a = t.rfind(L':'), e = t.find(L'>'); const std::string id = a == std::wstring::npos || e == std::wstring::npos || e < a ? "" : U8(t.substr(a + 1, e - a - 1)); return IsId(id) ? id : ""; }
    std::erase(t, L'\uFE0F'); for (wchar_t c : t) if (c < 128 && !iswdigit(c) && c != L'#' && c != L'*') return ""; return t.size() > 16 ? "" : U8(t);
}
std::string EmojiKey(const J& e) { return e["id"].s.empty() ? EmojiKey(W(e["name"].s)) : e["id"].s; }
std::string EmojiPath(const std::wstring& t) {   // for .../reactions/<this>
    if (t[0] != L'<') return Url(t);
    const size_t a = t.find(L':'), z = t.rfind(L'>'); return a == std::wstring::npos || z == std::wstring::npos ? "" : Url(t.substr(a + 1, z - a - 1));
}
long Colour(const std::wstring& s) { wchar_t* e = nullptr; const size_t at = s.rfind(L"#", 0) == 0; const long v = s.size() == 6 + at ? wcstol(s.c_str() + at, &e, 16) : -1; return e && !*e ? v : -1L; }

// ---------------------------------------------------------------- one command being done: who, where, and what's left of the line
struct Ctx {
    Bot& b; const J& d; const BotCmd& c; Place& p; const std::string& g; std::string sub; std::wstring line, no;
    bool is(const char* s) const { return sub == s; }
    bool in(const char* s) const { return sub.rfind(std::string(s) + " ", 0) == 0; }   // a part of that group
    void say(const std::wstring& t) { Tell(b, d, t); }
    void bad() { Tell(b, d, no.empty() ? Usage(c.name, L",", sub) : no); }             // couldn't read it: why, or how to type it
    std::wstring word() { return Word(line); }
    std::string who(bool guess = false, size_t keep = 0) { return TakeWho(b, g, line, guess, keep, &no); }   // "": then bad()
    std::string role(bool give = true) { return RoleAt(b, p, line, &no, give); }
    std::string target(std::wstring* shown, bool chans = false) {   // a role, a person, or (chans) a channel
        const std::string id = one(shown, chans); if (id.empty() || !chans || (line.rfind(L"<#", 0) != 0 && line.rfind(L"<@", 0) != 0)) return id;
        no = L"One at a time: a person, a role or a channel."; return "";   // both filled in after a /: nothing is left out without a word
    }
    std::string one(std::wstring* shown, bool chans) {
        std::string id = line.rfind(L"<@&", 0) == 0 ? TakeId(line, true) : ""; *shown = L"<@&" + W(id) + L">";
        if (id.empty() && chans && !(id = TakeChan(line)).empty()) { *shown = L"<#" + W(id) + L">"; return id; }
        if (id.empty() && !(id = who()).empty()) *shown = At(id);
        if (id.empty() && !line.empty()) if (std::wstring n; !(id = FindRole(p, line, &n)).empty()) { *shown = L"<@&" + W(id) + L">"; line.clear(); no.clear(); }
        return id;
    }
    // The channel at the start of the line, or (here) the one this was typed in. Only one of this server: an ID could be from another one the bot is in.
    std::string chan(J* ch = nullptr, bool here = true) {
        std::string id = TakeChan(line), out; if (id.empty() && here) id = d["channel_id"].s;
        if (id.empty()) return "";
        const int code = b.Rest("GET", "/channels/" + id, "", &out); const J x = ParseJson(out);
        if (code == 200 && x["guild_id"].s == g) { if (ch) *ch = x; return id; }
        no = code == 200 || code == 404 ? L"That channel isn't in this server." : Why(b, d, code); return "";
    }
    int64_t number(int64_t lo, int64_t hi) { const std::wstring w = Word(line); const int64_t n = _wtoi64(w.c_str()); if (w.empty() || w.find_first_not_of(L"0123456789") != std::wstring::npos || n < lo || n > hi) { if (!w.empty()) no = L"That's a number from " + N((double)lo) + L" to " + N((double)hi) + L"."; return -1; } return n; }
    std::wstring conf(const std::string& k) const { return Conf(g, k); }
    void set(const std::string& k, const std::wstring& v, bool later = false) { SetConf(g, k, v, later); }
    std::vector<std::pair<std::string, std::wstring>> under(const std::string& k) const { return Under(g, k); }
    int rest(const char* method, const std::string& path, const std::string& body = "", std::string* out = nullptr) { return b.Rest(method, "/guilds/" + g + path, body, out, L"", "", Reason(d, L"")); }
    int chanrest(const char* method, const std::string& path, const std::string& body = "", std::string* out = nullptr) { return b.Rest(method, "/channels/" + path, body, out, L"", "", Reason(d, L"")); }
    void done(int code, const std::wstring& t) { say(code / 100 == 2 ? t : Why(b, d, code)); }
    bool may(char right) { const Right& r = RightOf(right); if ((p.can & r.bit) == r.bit) return true; say(L"You need the **" + std::wstring(r.name) + L"** right in this server for that."); return false; }
    // everything under a key, one line each
    template <class F> void list(const std::string& start, const wchar_t* none, F f) { std::vector<std::wstring> v; for (auto& x : under(start)) v.push_back(f(x.first, x.second)); say(v.empty() ? none : Lines(v, 60)); }
    void clear(const std::string& start, const wchar_t* t) { const auto v = under(start); for (auto& x : v) set(start + x.first, L"", true); { Kept k; k->Save(); } say(v.empty() ? L"There was nothing to remove." : std::wstring(t) + L" (" + N((double)v.size()) + L")"); }
    // a message: a link or ID, the one replied to, or (newest) the last one here. at: its channel, also only of this server
    std::string msg(std::string* at, bool newest = false) {
        std::wstring w = line; const std::wstring first = Word(w); std::string out; *at = d["channel_id"].s;
        const auto part = Split(first, L'/'); const std::string id = part.empty() ? "" : U8(part.back());
        if (IsId(id)) {
            line = w; if (line.rfind(L"|", 0) == 0) line = Trim(line.substr(1));
            if (const std::string ch = part.size() > 2 ? U8(part[part.size() - 2]) : ""; IsId(ch) && ch != *at) { if (b.Rest("GET", "/channels/" + ch, "", &out) != 200 || ParseJson(out)["guild_id"].s != g) { no = L"That message isn't in this server."; return ""; } *at = ch; }
            return id;
        }
        if (line.rfind(L"|", 0) == 0) line = Trim(line.substr(1));
        if (const std::string r = d["message_reference"]["message_id"].s; !r.empty()) return r;
        if (newest && b.Rest("GET", "/channels/" + *at + "/messages?limit=3", "", &out) == 200) for (auto& m : ParseJson(out).a) if (m["id"].s != d["id"].s && !((int)m["flags"].n & 64)) return m["id"].s;
        if (no.empty()) no = L"Which message? Reply to it, or give its link.\n" + Usage(c.name, L",", sub);
        return "";
    }
    std::string file() const { for (auto& a : d["attachments"].a) return a["url"].s; for (auto& a : d["data"]["resolved"]["attachments"].o) return a.second["url"].s; return ""; }
};
template <void (*F)(Ctx&)> void As(Bot& b, const J& d, const BotCmd& c, Place& p) { Ctx x{b, d, c, p, p.id, "", c.arg, L""}; x.sub = Route(*More(c.name), x.line); F(x); }

// ---------------------------------------------------------------- what a text turns into: {user} and the like, and embeds
// "{embed}$v{title: Hi}$v{description: ...}$v{color: #ff8800}": parts are author, title, url, description, color, thumbnail, image, footer, field (name && text && inline), button (name && link), content, timestamp
std::string Body(const std::wstring& text, const std::string& ping, std::wstring* no = nullptr) {   // a whole message, without its closing brace
    const std::string pings = ",\"allowed_mentions\":{\"parse\":[]" + (ping.empty() ? "" : ",\"users\":[" + Js(ping) + "]") + "}";
    if (text.rfind(L"{\"", 0) == 0) {   // JSON as Discord takes it: only what a message is made of
        const J j = ParseJson(U8(text)); std::string o;
        for (const char* k : {"content", "embeds", "components", "flags"}) if (j[k].t != J::Null) o += (o.empty() ? "\"" : ",\"") + std::string(k) + "\":" + (std::string(k) == "flags" ? std::to_string((int)j[k].n & (32768 | 4)) : Dump(j[k]));
        if (o.empty() && no) *no = L"That JSON has no content, embeds or components in it.";
        return "{" + o + pings;
    }
    if (text.rfind(L"{embed}", 0) != 0) return "{\"content\":" + Jw(text.substr(0, 2000)) + pings;
    std::map<std::string, std::string> e; std::vector<std::string> fields, buttons; std::string content;
    size_t a = 7;
    while ((a = text.find(L"$v{", a)) != std::wstring::npos) {
        size_t z = a + 3; for (int deep = 1; z < text.size(); z++) { if (text[z] == L'{') deep++; if (text[z] == L'}' && !--deep) break; }
        const std::wstring part = text.substr(a + 3, z - a - 3); a = z;
        const size_t c = part.find(L':'); const std::string k = U8(Low(Trim(part.substr(0, c)))); const std::wstring v = c == std::wstring::npos ? L"" : Trim(part.substr(c + 1));
        std::vector<std::wstring> and_; for (size_t i = 0; i <= v.size();) { const size_t n = std::min(v.find(L"&&", i), v.size()); and_.push_back(Trim(v.substr(i, n - i))); i = n + 2; }
        const bool link = v.rfind(L"https://", 0) == 0;
        if (k == "title") e[k] = Jw(v.substr(0, 256)); else if (k == "description") e[k] = Jw(v.substr(0, 4000)); else if (k == "url" && link) e[k] = Jw(v);
        else if (k == "color" && Colour(v) >= 0) e[k] = std::to_string(Colour(v)); else if (k == "content" || k == "message") content = Jw(v.substr(0, 2000)); else if (k == "timestamp") e[k] = Js(Iso(UnixNow()));
        else if ((k == "image" || k == "thumbnail") && link) e[k] = "{\"url\":" + Jw(v) + "}";
        else if (k == "footer" || k == "author") { const bool pic = and_.size() > 1 && and_[1].rfind(L"https://", 0) == 0; if (!and_[0].empty()) e[k] = "{\"" + std::string(k == "footer" ? "text" : "name") + "\":" + Jw(and_[0].substr(0, 256)) + (pic ? ",\"icon_url\":" + Jw(and_[1]) : "") + "}"; }
        else if (k == "field" && and_.size() > 1 && fields.size() < 25) fields.push_back("{\"name\":" + Jw(and_[0].substr(0, 256)) + ",\"value\":" + Jw(and_[1].substr(0, 1024)) + (and_.size() > 2 ? ",\"inline\":true}" : "}"));
        else if (k == "button" && and_.size() > 1 && and_[1].rfind(L"https://", 0) == 0 && buttons.size() < 5) buttons.push_back("{\"type\":2,\"style\":5,\"label\":" + Jw(and_[0].substr(0, 80)) + ",\"url\":" + Jw(and_[1]) + "}");
        else if (no) *no = L"This part can't be read: `" + part.substr(0, 60) + L"`";
    }
    std::string em; for (auto& x : e) em += (em.empty() ? "" : ",") + Js(x.first) + ":" + x.second;
    if (!fields.empty()) em += (em.empty() ? "" : ",") + std::string("\"fields\":") + Ar(fields);
    if (em.empty() && content.empty()) { if (no && no->empty()) *no = L"That embed is empty."; em = "\"description\":\"\\u200b\""; }
    return "{\"content\":" + (content.empty() ? "\"\"" : content) + (em.empty() ? "" : ",\"embeds\":[{" + em + "}]") + (buttons.empty() ? "" : ",\"components\":[" + Row(Ar(buttons).substr(1, Ar(buttons).size() - 2)) + "]") + pings;
}
using Vars = std::vector<std::pair<const wchar_t*, std::wstring>>;
const wchar_t kVars[] = L"`{user}` a ping \u00b7 `{name}` their name \u00b7 `{username}` \u00b7 `{id}` \u00b7 `{avatar}` a link \u00b7 `{made}` when their account was made\n`{server}` \u00b7 `{count}` members \u00b7 `{icon}` a link \u00b7 `{boosts}` \u00b7 `\\n` a new line\n\nAn embed: `{embed}$v{title: Hi}$v{description: Welcome, {user}}$v{color: #ff8800}`. Also `author` `url` `thumbnail` `image` `footer` `timestamp` `content`, `field: name && text && inline` and `button: name && link`.";
std::wstring Words(Bot& b, const std::string& g, const std::wstring& t, const J& u, const Vars& more = {}) {   // {user} and the like, filled in. In one pass: a name with {server} in it stays as it is
    std::string out; J s;
    for (const wchar_t* k : {L"{server}", L"{count}", L"{icon}", L"{boosts}"}) if (s.t == J::Null && t.find(k) != std::wstring::npos && b.Rest("GET", "/guilds/" + g + "?with_counts=true", "", &out) == 200) s = ParseJson(out);
    const bool code = t.rfind(L"{\"", 0) == 0;   // in JSON a name's quotes would end the text
    Vars all = {{L"{user}", At(u["id"].s)}, {L"{name}", Md(W(u["global_name"].s.empty() ? u["username"].s : u["global_name"].s))}, {L"{username}", Md(W(u["username"].s))}, {L"{id}", W(u["id"].s)}, {L"{made}", Ago(MadeAt(u["id"].s))},
                {L"{avatar}", u["avatar"].s.empty() ? L"https://cdn.discordapp.com/embed/avatars/0.png" : L"https://cdn.discordapp.com/avatars/" + W(u["id"].s + "/" + u["avatar"].s) + L".png?size=512"},
                {L"{server}", Md(W(s["name"].s))}, {L"{count}", N(s["approximate_member_count"].n)}, {L"{boosts}", N(s["premium_subscription_count"].n)}, {L"{icon}", s["icon"].s.empty() ? L"" : L"https://cdn.discordapp.com/icons/" + W(g + "/" + s["icon"].s) + L".png?size=512"}};
    all.insert(all.end(), more.begin(), more.end()); if (!code) all.push_back({L"\\n", L"\n"});
    std::wstring o;
    for (size_t i = 0; i < t.size();) {
        bool hit = false;
        for (auto& x : all) if (const size_t n = wcslen(x.first); !hit && t.compare(i, n, x.first) == 0) { const std::string q = Jw(x.second); o += code ? W(q.substr(1, q.size() - 2)) : x.second; i += n; hit = true; }
        if (!hit) o += t[i++];
    }
    return o;
}
int Speak(Bot& b, const std::string& channel, const std::wstring& t, const std::string& ping, std::string* out = nullptr) { return b.Rest("POST", "/channels/" + channel + "/messages", Body(t, ping) + "}", out); }   // as the bot. ping: the one person it may ping
int SpeakTo(Bot& b, const std::string& user, const std::wstring& t, const std::string& extra = "") {   // a DM
    std::string out; const int code = b.Rest("POST", "/users/@me/channels", Ob({{"recipient_id", Js(user)}}), &out);
    return code / 100 != 2 ? code : b.Rest("POST", "/channels/" + ParseJson(out)["id"].s + "/messages", Body(t, "") + extra + "}");
}

// ---------------------------------------------------------------- settings: one function for everything in bot_fields.h
// Links, invites, words, pings and spam are Discord's own AutoMod rules: they also work while this PC is off, and nothing is seen before it's gone.
std::wstring SyncFilters(Bot& b, const J& d, const std::string& g) {   // makes the rules match the settings. "" or what went wrong
    std::string out; const std::string path = "/guilds/" + g + "/auto-moderation/rules", log = ConfId(g, "log.mod");
    int code = b.Rest("GET", path, "", &out); std::wstring bad;
    if (code != 200) return Why(b, d, code);
    const J have = ParseJson(out); std::vector<std::string> words, regex, fine, sites;
    for (auto& w : Split(Conf(g, "filter.words"), L',')) if (words.size() < 1000) words.push_back(U8(w.substr(0, 60)));
    for (auto& x : Under(g, "regex:")) if (regex.size() < 10) regex.push_back(x.first);
    for (auto& x : Under(g, "fine:")) if (fine.size() < 100) fine.push_back(x.first);
    for (auto& x : Under(g, "site:")) if (sites.size() < 100) sites.push_back("*" + x.first + "*");
    const int pings = ConfNum(g, "filter.mentions");
    const std::string allow = fine.empty() ? "" : ",\"allow_list\":" + Ids(fine), allowed = sites.empty() ? "" : ",\"allow_list\":" + Ids(sites);
    const struct { const char *name, *kind; int type; std::string with; } want[] = {
        {"paint: links", "links", 1, ConfOn(g, "filter.links") ? "{\"regex_patterns\":[" + Js("https?://\\S+") + "]" + allowed + "}" : ""},
        {"paint: invites", "invites", 1, ConfOn(g, "filter.invites") ? "{\"regex_patterns\":[" + Js("discord(app)?\\.(gg|com/invite)/\\S+") + "]}" : ""},
        {"paint: words", "words", 1, words.empty() && regex.empty() ? "" : "{" + (words.empty() ? "" : "\"keyword_filter\":" + Ids(words)) + (regex.empty() ? "" : (words.empty() ? "" : ",") + std::string("\"regex_patterns\":") + Ids(regex)) + allow + "}"},
        {"paint: pings", "massmention", 5, pings ? "{\"mention_total_limit\":" + std::to_string(pings) + "}" : ""},
        {"paint: spam", "spam", 3, ConfOn(g, "filter.spam") ? "{}" : ""}};
    for (auto& w : want) {
        std::string id; for (auto& x : have.a) if (x["name"].s == w.name) id = x["id"].s;
        if (w.with.empty() && id.empty()) continue;
        std::vector<std::string> roles; if (const std::string r = ConfId(g, "filter.exempt"); !r.empty()) roles.push_back(r);
        for (auto kind : {"all:", w.kind}) for (auto& x : Under(g, std::string("free:") + kind + (kind == w.kind ? ":" : ""))) if (roles.size() < 20 && !Has(roles, x.first)) roles.push_back(x.first);
        const std::string body = Ob({{"name", Js(w.name)}, {"event_type", "1"}, {"trigger_type", id.empty() ? std::to_string(w.type) : ""}, {"trigger_metadata", w.with}, {"enabled", "true"}, {"exempt_roles", Ids(roles)},
                                     {"actions", "[{\"type\":1}" + (log.empty() ? "" : ",{\"type\":2,\"metadata\":{\"channel_id\":" + Js(log) + "}}") + "]"}});
        code = w.with.empty() ? b.Rest("DELETE", path + "/" + id, "") : id.empty() ? b.Rest("POST", path, body) : b.Rest("PATCH", path + "/" + id, body);
        if (code / 100 != 2) bad = code == 400 ? L"Discord didn't take that filter. This server may already have as many AutoMod rules of that kind as it allows (Server Settings > AutoMod)." : Why(b, d, code);
    }
    return bad;
}
std::wstring Shown(const BotField& f, const std::wstring& v) { return v.empty() || (f.kind == 't' && v != L"1") || (f.kind == 'n' && v == L"0") ? L"off" : f.kind == 't' ? L"on" : f.kind == 'c' ? L"<#" + v + L">" : f.kind == 'r' ? L"<@&" + v + L">" : f.kind == 's' ? L"`" + v.substr(0, 200) + L"`" : v; }
std::wstring FieldNow(const std::string& g, const BotField& f) { if (strcmp(f.key, "autorole")) return Conf(g, f.key); Kept k; auto it = k->autorole.find(g); return it == k->autorole.end() ? L"" : W(it->second); }
const BotField* FieldOf(const std::string& key) { for (auto& f : kFields) if (key == f.key) return &f; return nullptr; }
std::wstring SetField(Bot& b, const J& d, const Place& p, const BotField& f, std::wstring v) {   // "" = done, else why not. For the commands and the dashboard
    const std::wstring low = Low(v = Trim(v)); const std::string key = f.key; const bool off = low.empty() || low == L"off" || low == L"none" || low == L"reset";
    const std::wstring was = Conf(p.id, key);
    if (f.kind == 't') {
        if (low == L"toggle") v = was == L"1" ? L"0" : L"1";
        else if (!off && low != L"on" && low != L"1" && low != L"0" && low != L"yes" && low != L"no") return L"That's `on` or `off`.";
        else v = off || low == L"0" || low == L"no" ? L"0" : L"1";
    } else if (f.kind == 'n') {
        const int n = off ? f.lo : _wtoi(v.c_str());
        if ((!off && v.find_first_not_of(L"0123456789") != std::wstring::npos) || v.size() > 6 || n < f.lo || n > f.hi || (off && f.lo)) return L"That's a number from " + N(f.lo) + L" to " + N(f.hi) + L".";
        v = N(n);
    } else if (off && key.rfind("antinuke.", 0) == 0) v = L"off";
    else if (off) v.clear();
    else if (f.kind == 'c') {
        std::string out; const std::string id = TakeChan(v);
        if (id.empty() || b.Rest("GET", "/channels/" + id, "", &out) != 200 || ParseJson(out)["guild_id"].s != p.id) return L"That isn't a channel of this server the bot can see. Pick one with `#`.";
        v = W(id);
    } else if (f.kind == 'r') {
        std::wstring no; const std::string id = FindRole(p, v.substr(v[0] == L'@'), &no); const J& r = RoleById(p, id);
        if (no.empty() && r.t != J::Obj) no = L"There's no such role here.";
        if (no.empty() && key != "filter.exempt" && key != "bump.role" && key != "vm.role" && key != "lock.role") no = RoleNo(b, p, r);   // one the bot hands out
        if (no.empty() && (key == "vc.role" || key == "vm.join" || key == "birthday.role") && strtoull(r["permissions"].s.c_str(), nullptr, 10) & kModRights) no = L"That role has mod rights, so nobody should get it by themselves.";
        if (!no.empty()) return no;
        v = W(id);
    } else if (f.kind == 'p') { const auto all = Split(f.pick, L','); if (std::find(all.begin(), all.end(), low) == all.end()) return L"That's one of `" + std::wstring(f.pick) + L"`."; v = low; }
    else if ((int)v.size() > f.hi) return L"That's too long: " + N(f.hi) + L" characters at most.";
    else if (key == "prefix" && (v.find_first_of(L" /@#<") != std::wstring::npos)) return L"A prefix has no spaces, and none of `/ @ # <`.";
    else if (key == "confess.color" && Colour(v) < 0) return L"A colour looks like `#ff8800`.";
    else if (v.rfind(L"{embed}", 0) == 0 || v.rfind(L"{\"", 0) == 0) { std::wstring no; Body(v, "", &no); if (!no.empty()) return no; }
    else if (key.rfind("antinuke.", 0) == 0) { std::wstring t = low; const std::wstring n = Word(t); if ((n != L"on" && (_wtoi(n.c_str()) < 1 || _wtoi(n.c_str()) > 50)) || (!t.empty() && t != L"strip" && t != L"kick" && t != L"ban")) return L"That's `on`, `off`, or a number and what happens, like `5 ban`."; v = low; }
    if (key == "autorole") { Kept k; if (v.empty()) k->autorole.erase(p.id); else k->autorole[p.id] = U8(v); k->Save(); return L""; }
    SetConf(p.id, key, v);
    if (key == "filter.invites" || key == "filter.links" || key == "filter.spam" || key == "filter.words" || key == "filter.mentions" || key == "filter.exempt")
        if (const std::wstring no = SyncFilters(b, d, p.id); !no.empty()) { if (key != "filter.exempt") SetConf(p.id, key, was); return no; }
    if (key == "log.mod") SyncFilters(b, d, p.id);   // its alerts go there
    return L"";
}
std::wstring Settings(const std::string& g, const std::wstring& name, const std::wstring& group = L"") {   // how everything of one command is set now
    std::wstring list; const std::wstring start = name + L" " + (group.empty() ? L"" : group + L" ");
    for (auto& f : kFields) if (std::wstring(f.cmd).rfind(start, 0) == 0) list += L"**" + std::wstring(f.label) + L":** " + Shown(f, FieldNow(g, f)) + L"\n";
    return list;
}
bool TrySet(Ctx& x) {   // the part is a setting: does it. False: it isn't one
    const std::wstring path = x.c.name + L" " + W(x.sub); const bool off = x.sub == "off" || x.sub.ends_with(" off");
    const std::wstring on = off ? path.substr(0, path.size() - 3) + L"on" : path;
    for (auto& f : kFields) {
        if (f.cmd != path && !(off && f.cmd == on)) continue;
        if (x.c.name == L"antinuke" && !x.p.boss && x.conf("admin:" + x.p.user).empty()) { x.say(L"Only the owner of this server and the antinuke admins can change that."); return true; }
        std::wstring v = off ? L"off" : x.line, more;
        if (!off && EndsOn(path)) {   // ",counting on #channel 5": the settings beside it
            { std::wstring t = v; const std::wstring w = Word(t); if (w == L"toggle" || w == L"off" || w == L"on" || w == L"0" || w == L"1") { v = w; more = t; } else { more = v; v = L"on"; } }
            const std::wstring base = on.substr(0, on.size() - 2);
            for (auto& y : kFields) { if (more.empty() || (y.kind != 'c' && y.kind != 'n') || (std::wstring(y.cmd) != base + L"channel" && std::wstring(y.cmd) != base + L"seconds")) continue; std::wstring rest = more; const std::wstring w = Word(rest); if (const std::wstring no = SetField(x.b, x.d, x.p, y, w); !no.empty()) { x.say(no); return true; } more = rest; }
        } else if (v.empty() && !Slash(x.d) && f.kind != 's') { x.say(L"**" + std::wstring(f.label) + L":** " + Shown(f, FieldNow(x.g, f)) + L"\n" + Usage(x.c.name, L",", x.sub)); return true; }
        else if (v.empty() && f.kind == 's') { x.say(L"**" + std::wstring(f.label) + L":** " + Shown(f, FieldNow(x.g, f)) + L"\n" + f.about + L"\n`off` clears it."); return true; }
        const std::wstring no = SetField(x.b, x.d, x.p, f, v);
        x.say(no.empty() ? L"**" + std::wstring(f.label) + L":** " + Shown(f, FieldNow(x.g, f)) : no);
        return true;
    }
    return false;
}
void Config(Ctx& x) {   // a command that is only settings
    if (TrySet(x)) return;
    if (x.is("variables")) return x.say(kVars);
    if (x.is("reset")) {   // back to how it is before anyone sets it
        for (auto& f : kFields) if (std::wstring(f.cmd).rfind(x.c.name + L" ", 0) == 0) x.set(f.key, L"", true);
        { Kept k; k->Save(); } return x.say(L"Everything of `," + x.c.name + L"` is as it was at the start.");
    }
    x.say(Settings(x.g, x.c.name) + L"\n" + Usage(x.c.name));
}

// ---------------------------------------------------------------- what can happen to someone: filters, bait channels and the like all come here
int Act(Bot& b, const std::string& g, const std::string& user, const J& who, const std::wstring& what, const std::wstring& why) {   // by the bot itself. Discord's answer
    const std::string member = "/guilds/" + g + "/members/" + user, ban = "/guilds/" + g + "/bans/" + user, log = Url(why.substr(0, 100)); int code = 204; std::string out;
    if (what == L"delete" || what.empty()) return 204;
    if (what == L"timeout") code = SetMute(b, g, user, UnixNow() + 3600, log);
    else if (what == L"kick") code = b.Rest("DELETE", member, "", nullptr, L"", "", log);
    else if (what == L"ban") code = b.Rest("PUT", ban, "{}", nullptr, L"", "", log);
    else if (what == L"softban") { code = b.Rest("PUT", ban, "{\"delete_message_seconds\":86400}", nullptr, L"", "", log); if (code / 100 == 2) b.Rest("DELETE", ban, ""); }
    else if (what == L"jail" || what == L"mute") { const std::string role = ConfId(g, what == L"jail" ? "jail.role" : "mute.role"); code = role.empty() ? 404 : b.Rest("PUT", member + "/roles/" + role, "", nullptr, L"", "", log); if (what == L"jail" && code / 100 == 2) SetConf(g, "jail:" + user, L"="); }
    if (code / 100 == 2) AddCase(b, Self(b), g, what == L"timeout" ? L"Time-out" : what == L"softban" ? L"Softban" : what == L"warn" ? L"Warning" : what == L"jail" ? L"Jail" : what == L"mute" ? L"Mute" : what == L"ban" ? L"Ban" : L"Kick", user, who, why);
    return code;
}

// ---------------------------------------------------------------- bans that end, bans that stay, warnings and cases
bool Aim(Ctx& x, std::string* id, J* m, bool here = false) {   // the person a command is about, if this one may do that to them (Target). here: they have to be in the server
    if (!Target(x.b, x.d, x.p, x.line, Usage(x.c.name, L",", x.sub).c_str(), id, m)) return false;
    if (here && m->t != J::Obj) { x.say(L"They aren't in this server."); return false; }
    return true;
}
std::wstring Told(const std::string& g, const std::wstring& what, const char* where) { return Conf(g, "say:" + U8(what) + ":" + where); }   // ,invoke: a server's own words for it
Vars CaseVars(const std::string& mod, const std::wstring& why, const std::wstring& time = L"") { return {{L"{moderator}", At(mod)}, {L"{reason}", why.empty() ? L"no reason" : Md(why)}, {L"{duration}", time.empty() ? L"for good" : time}}; }
// Says that it's done: ,invoke's own message in the channel, or ours. Before that, Warned tells the person.
void Punished(Ctx& x, const std::wstring& what, const std::string& id, const J& m, const std::wstring& why, const std::wstring& ours, const std::wstring& time = L"") {
    const std::wstring own = Told(x.g, what, "message"); J u = m["user"]; if (u.t != J::Obj) u = ParseJson("{\"id\":" + Js(id) + "}");
    std::string ch = ConfId(x.g, "saych:" + U8(what)); if (ch.empty()) ch = x.d["channel_id"].s;
    if (own.empty()) return x.say(ours);
    Speak(x.b, ch, Words(x.b, x.g, own, u, CaseVars(x.p.user, why, time)), ""); if (Slash(x.d)) x.say(ours);
}
void Warned(Ctx& x, const std::wstring& what, const std::string& id, const J& m, const std::wstring& why, const std::wstring& ours, const std::wstring& time = L"", bool ban = false) {
    const std::wstring own = Told(x.g, what, "dm"); J u = m["user"]; if (u.t != J::Obj) u = ParseJson("{\"id\":" + Js(id) + "}");
    const std::string appeal = ban && ConfOn(x.g, "appeal") && !Conf(x.g, "appeal.channel").empty() ? ",\"components\":" + Buttons(Button(2, "Appeal", "ap ask " + x.g)) : "";
    if (own.empty() && appeal.empty() && !ConfOn(x.g, "punish.dm")) return;   // with appeals on, a ban always says so: the button is in that DM
    SpeakTo(x.b, id, own.empty() ? ours + L" **" + Md(W(x.p.g["name"].s)) + L"**" + Because(why) : Words(x.b, x.g, own, u, CaseVars(x.p.user, why, time)), appeal);
}
void DmThem(Bot& b, const J& d, Place& p, const wchar_t* what, const std::string& id, const J& m, const std::wstring& why, const std::wstring& ours, bool ban, const std::wstring& span) { const BotCmd c{what, L""}; Ctx x{b, d, c, p, p.id, "", L"", L""}; Warned(x, what, id, m, why, ours, span, ban); }
void SayDone(Bot& b, const J& d, Place& p, const wchar_t* what, const std::string& id, const J& m, const std::wstring& why, const std::wstring& ours, const std::wstring& span) { const BotCmd c{what, L""}; Ctx x{b, d, c, p, p.id, "", L"", L""}; Punished(x, what, id, m, why, ours, span); }
void Bans(Ctx& x) {
    const std::string& g = x.g; std::string id, out; J m;
    if (TrySet(x)) return;
    if (x.is("hardlist")) return x.list("hard:", L"Nobody is hardbanned.", [](auto& k, auto& v) { return At(k) + L", by " + At(U8(v)); });
    if (x.is("templist")) return x.list("ban:", L"No ban ends by itself.", [](auto& k, auto& v) { return At(k) + L" until " + Ago(_wtoi64(v.c_str())); });
    if (x.is("all")) return Sure(x.b, x.d, L"This unbans **everyone** who is banned here.", "Yes, unban everyone", "mg unban");
    if (x.is("cancel")) { const bool on = !x.conf("unbanning").empty(); x.set("unbanning", L""); return x.say(on ? L"Stopped." : L"Nobody is being unbanned."); }
    if (x.is("recent")) {
        std::vector<std::wstring> v; auto all = x.under("case:");
        for (size_t i = all.size(); i-- && v.size() < 20;) if (const J j = ParseJson(U8(all[i].second)); W(j["what"].s).find(L"an") == 1 && j["what"].s[0] == 'B') v.push_back(At(j["user"].s) + L" (" + Md(W(j["name"].s)) + L") " + Ago((int64_t)j["at"].n) + L" by " + At(j["mod"].s) + Because(W(j["why"].s)));
        return x.say(v.empty() ? L"No bans by the bot yet." : Lines(v));
    }
    if (x.is("new")) {   // the newest members: asks first
        const int64_t n = x.number(1, 100); if (n < 0) return x.bad();
        std::vector<std::string> v; for (auto& q : Members(x.b, g)) if (!q["user"]["bot"].b) v.push_back(q["joined_at"].s);
        std::sort(v.rbegin(), v.rend()); if (v.empty()) return x.say(L"This needs **Server Members Intent** (Developer Portal > Bot).");
        const std::string since = v[std::min<size_t>((size_t)n, v.size()) - 1].substr(0, 19); tm t{}; sscanf_s(since.c_str(), "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec); t.tm_year -= 1900; t.tm_mon--;
        return Sure(x.b, x.d, L"Ban the **" + N((double)std::min<size_t>((size_t)n, v.size())) + L"** newest members, who joined since " + Ago(_mkgmtime64(&t)) + L"?", "Yes, ban them", "mg raid " + std::to_string(_mkgmtime64(&t)) + " ban");
    }
    if (!Aim(x, &id, &m)) return;
    const bool soft = x.is("soft"), temp = x.is("temp"); const std::string path = "/bans/" + id; const double secs = temp ? TakeTime(x.line) : 0;
    if (temp && secs <= 0) return x.bad();
    const std::wstring name = soft ? L"softban" : temp ? L"tempban" : L"hardban", span = temp ? Span(secs) : L"", why = x.line;
    Warned(x, name, id, m, why, soft ? L"You were kicked from" : temp ? L"You were banned for " + span + L" from" : L"You were banned from", span, !soft);
    int code = x.b.Rest("PUT", "/guilds/" + g + path, soft ? "{\"delete_message_seconds\":86400}" : "{\"delete_message_seconds\":" + std::to_string(ConfNum(g, "ban.days") * 86400) + "}", nullptr, L"", "", Reason(x.d, why));
    if (code / 100 != 2) return x.say(Why(x.b, x.d, code));
    if (soft) code = x.rest("DELETE", path);
    if (temp) x.set("ban:" + id, std::to_wstring(UnixNow() + (int64_t)secs));
    if (!soft && !temp) x.set("hard:" + id, W(x.p.user));
    AddCase(x.b, x.d, g, soft ? L"Softban" : temp ? L"Ban for " + span : L"Hardban", id, m, why);
    Punished(x, name, id, m, why, soft && code / 100 != 2 ? L"Banned " + At(id) + L", but they couldn't be unbanned: " + Why(x.b, x.d, code)
             : (soft ? L"Kicked " + At(id) + L" and deleted their last day of messages" : temp ? L"Banned " + At(id) + L" for " + span : L"Banned " + At(id) + L" for good: only `,unban` lets them back in") + Because(why), span);
}
void Unban(Ctx& x) {
    std::string out, id = TakeId(x.line); J who;
    if (id.empty() && x.line.empty()) return x.bad();
    if (id.empty() && Low(x.line) == L"all") return Sure(x.b, x.d, L"This unbans **everyone** who is banned here.", "Yes, unban everyone", "mg unban");
    if (id.empty()) {
        std::wstring name = x.word(); if (name[0] == L'@') name.erase(0, 1);   // usernames have no spaces; the rest is why
        if (const int code = x.rest("GET", "/bans?limit=1000", "", &out); code != 200) return x.say(Why(x.b, x.d, code));
        for (auto& y : ParseJson(out).a) if (Low(W(y["user"]["username"].s)) == name) { id = y["user"]["id"].s; who = y["user"]; }
        if (id.empty()) return x.say(L"Nobody with that username is banned here. Their ID works too.");
    }
    x.set("ban:" + id, L""); x.set("hard:" + id, L"");
    const int code = x.b.Rest("DELETE", "/guilds/" + x.g + "/bans/" + id, "", nullptr, L"", "", Reason(x.d, x.line));
    if (code / 100 != 2) return x.say(code == 404 ? L"They aren't banned here." : Why(x.b, x.d, code));
    AddCase(x.b, x.d, x.g, L"Unban", id, who, x.line); Punished(x, L"unban", id, who, x.line, L"Unbanned " + At(id) + Because(x.line));
}
std::wstring CaseLine(const std::string& n, const J& x, bool who) {
    return L"`" + N(atoi(n.c_str())) + L"` **" + W(x["what"].s) + L"** " + (who ? At(x["user"].s) + L" " : L"") + Ago(x["at"].s.empty() ? (int64_t)x["at"].n : _atoi64(x["at"].s.c_str())) + L" by " + At(x["mod"].s) + Because(W(x["why"].s));
}
std::vector<std::wstring> CasesOf(const std::string& g, const std::string& user, bool warns, const char* whose = "user") {   // newest first. whose: "mod": the ones they made
    std::vector<std::wstring> v; auto all = Under(g, "case:");
    for (size_t i = all.size(); i--;) if (const J x = ParseJson(U8(all[i].second)); x[whose].s == user && (!warns || x["what"].s == "Warning")) v.push_back(CaseLine(all[i].first, x, *whose == 'm'));
    return v;
}
void Warn(Ctx& x) {
    std::string id; J m; if (!Aim(x, &id, &m)) return;
    const std::wstring why = x.line; Warned(x, L"warn", id, m, why, L"You were warned in");
    const int n = AddCase(x.b, x.d, x.g, L"Warning", id, m, why), now = (int)CasesOf(x.g, id, true).size(), most = ConfNum(x.g, "warn.limit");
    std::wstring more;
    if (most && now % most == 0 && m.t == J::Obj && SetMute(x.b, x.g, id, UnixNow() + 86400, Reason(x.d, L"too many warnings")) / 100 == 2) { AddCase(x.b, Self(x.b), x.g, L"Time-out", id, m, N(now) + L" warnings"); more = L" That makes " + N(now) + L", so they're timed out for a day."; }
    Punished(x, L"warn", id, m, why, L"Warned " + At(id) + L" (case " + N(n) + L", " + N(now) + (now == 1 ? L" warning" : L" warnings") + L")" + Because(why) + more);
}
void SetCase(const std::string& g, const std::string& key, const J& j, const std::string& what, const std::string& value) {   // one thing in a case
    std::string o; bool had = false; for (auto& kv : j.o) { const bool it = kv.first == what; had |= it; o += (o.empty() ? "" : ",") + Js(kv.first) + ":" + (it ? value : Dump(kv.second)); }
    SetConf(g, key, W("{" + o + (had ? "" : "," + Js(what) + ":" + value) + "}"));
}
void Case(Ctx& x) {
    if (x.is("history") || x.is("warnings") || x.is("by") || x.is("clear") || x.is("stats") || x.is("notes list") || x.is("notes clear") || x.is("notes add")) {
        std::string id; J m;
        if (x.is("notes add")) { if (!Aim(x, &id, &m)) return; if (x.line.empty()) return x.bad(); const int n = AddCase(x.b, x.d, x.g, L"Note", id, m, x.line); return x.say(L"Noted about " + At(id) + L" (case " + N(n) + L"). `,notes` shows it."); }
        if ((id = x.who(true)).empty()) return x.bad();
        if (x.is("history") || x.is("warnings") || x.is("by")) { const auto v = CasesOf(x.g, id, x.is("warnings"), x.is("by") ? "mod" : "user"); return x.say(v.empty() ? At(id) + (x.is("warnings") ? L" has no warnings." : x.is("by") ? L" made no cases." : L" has a clean history.") : At(id) + L"\n" + Lines(v, 25)); }
        std::map<std::wstring, int> by; std::vector<std::wstring> notes; int n = 0; const bool wipe = x.is("clear") || x.is("notes clear");
        for (auto& y : x.under("case:")) {
            const J j = ParseJson(U8(y.second)); const bool note = j["what"].s == "Note";
            if (wipe && j["user"].s == id && (x.is("clear") || note)) { x.set("case:" + y.first, L"", true); n++; }
            if (x.is("notes list") && j["user"].s == id && note) notes.push_back(CaseLine(y.first, j, false));
            if (x.is("stats") && j["mod"].s == id) { by[W(j["what"].s).substr(0, 7) == L"Ban for" ? L"Ban" : W(j["what"].s)]++; n++; }
        }
        if (wipe) { Kept k; k->Save(); }
        std::wstring t; for (auto& y : by) t += L"\n**" + y.first + L"** " + N(y.second);
        return x.say(x.is("notes list") ? notes.empty() ? L"There are no notes about " + At(id) + L"." : Lines(notes) : wipe ? L"Removed " + N(n) + (x.is("clear") ? L" cases of " : L" notes about ") + At(id) + L"." : At(id) + L" made " + N(n) + L" cases." + t);
    }
    const int64_t n = x.number(1, 999999); if (n < 0) return x.bad();
    const std::string key = CaseKey((int)n); const J j = ParseJson(U8(x.conf(key))); if (j.t != J::Obj) return x.say(L"There's no case with that number.");
    if (x.is("remove") || x.is("notes remove")) { if (x.is("notes remove") && j["what"].s != "Note") return x.say(L"That's a case, not a note. `,case remove " + N((double)n) + L"` removes it."); x.set(key, L""); return x.say(L"Removed case " + N((double)n) + L"."); }
    if (x.is("reason")) { if (x.line.empty()) return x.bad(); SetCase(x.g, key, j, "why", Jw(x.line.substr(0, 500))); }
    std::vector<std::string> proof; for (auto& y : j["proof"].a) proof.push_back(Js(y.s));
    if (x.in("proof")) {
        std::string add = x.file(); if (add.empty() && x.line.rfind(L"https://", 0) == 0) add = U8(x.word().substr(0, 400));
        if (x.is("proof add")) { if (add.empty() && !x.line.empty()) add = U8(x.line.substr(0, 400)); if (add.empty()) return x.bad(); if (proof.size() > 9) return x.say(L"10 for one case at most."); proof.push_back(Js(add)); }
        if (x.is("proof set")) { if (x.line.empty() && add.empty()) return x.bad(); proof.clear(); if (!add.empty()) proof.push_back(Js(add)); if (!x.line.empty()) proof.push_back(Jw(x.line.substr(0, 400))); }
        if (x.is("proof remove")) { const int64_t i = x.number(1, 10); if (i > (int64_t)proof.size()) return x.say(L"There's no proof with that number."); if (i < 0) proof.clear(); else proof.erase(proof.begin() + i - 1); }
        if (!x.is("proof list")) SetCase(x.g, key, j, "proof", Ar(proof));
    }
    const J now = ParseJson(U8(x.conf(key))); std::wstring t = CaseLine(key.substr(5), now, true); int i = 0; for (auto& y : now["proof"].a) t += L"\n" + N(++i) + L". " + W(y.s);
    x.say(t + (x.in("proof") && !i ? L"\nNo proof yet." : L""));
}

// ---------------------------------------------------------------- names, jail, mutes, snipe
void Nick(Ctx& x) {   // set once; force keeps it (MoreEvents)
    if (x.is("list")) return x.list("nick:", L"Nobody's nickname is kept.", [](auto& k, auto& v) { return At(k) + L" **" + Md(v) + L"**"; });
    std::string id; J m; if (!Aim(x, &id, &m, true)) return;
    std::wstring name = Low(x.line) == L"off" || x.is("unforce") ? L"" : x.line.substr(0, 32); const bool force = x.is("force");
    if (force && name.empty() && Low(x.line) != L"off") return x.bad();
    if (force || name.empty()) x.set("nick:" + id, name);
    const int code = x.rest("PATCH", "/members/" + id, "{\"nick\":" + (name.empty() ? "null" : Jw(name)) + "}");
    x.done(code, name.empty() ? At(id) + L" has their own name again." : At(id) + L" is called **" + Md(name) + L"** now" + (force ? L", and it stays that way. `,forcenick @user off` ends it." : L"."));
}
// A role that takes something away, made the first time it's needed and set in every channel.
std::string BadRole(Ctx& x, const char* key, const char* name, unsigned long long deny) {
    std::string id = ConfId(x.g, key), out;
    if (RoleById(x.p, id).t == J::Obj) return id;
    const int code = x.rest("POST", "/roles", "{\"name\":\"" + std::string(name) + "\",\"permissions\":\"0\"}", &out);
    if (code / 100 != 2) { x.no = Why(x.b, x.d, code); return ""; }
    id = ParseJson(out)["id"].s; x.rest("GET", "/channels", "", &out);
    for (auto& ch : ParseJson(out).a) x.b.Patient("PUT", "/channels/" + ch["id"].s + "/permissions/" + id, "{\"type\":0,\"allow\":\"0\",\"deny\":" + Num64(deny) + "}");
    x.set(key, W(id)); return id;
}
constexpr unsigned long long kReact = 0x40, kSpeakUp = 0x200000, kOutside = 0x40000, kInThreads = 1ull << 38;
const struct { const char *sub, *key, *name; unsigned long long deny; const wchar_t *what, *verb; } kMutes[] = {
    {"", "mute.role", "muted", kWrite | kReact | kSpeakUp | kInThreads, L"mute", L"can't write or talk"}, {"image ", "mute.image", "no pictures", kFiles | kLinks, L"imute", L"can't send pictures and links"}, {"reaction ", "mute.react", "no reactions", kReact | kOutside, L"rmute", L"can't react"}};
std::string JailRole(Ctx& x) {   // the role that sees only #jail. The first time it makes both
    const bool fresh = RoleById(x.p, ConfId(x.g, "jail.role")).t != J::Obj; const std::string id = BadRole(x, "jail.role", "jailed", kSee); std::string out;
    if (id.empty() || (!fresh && !x.conf("jail.channel").empty())) return id;
    std::vector<Over> v{{x.g, 0, 0, kSee}, {id, 0, kSee | kWrite | kHistory, 0}, {x.b.id, 1, kSee | kWrite, 0}};
    if (x.rest("POST", "/channels", Ob({{"name", "\"jail\""}, {"type", "0"}, {"permission_overwrites", Overs(v)}}), &out) / 100 == 2) x.set("jail.channel", W(ParseJson(out)["id"].s));
    return id;
}
void Jail(Ctx& x) {
    if (x.is("list")) return x.list("jail:", L"Nobody is in jail.", [](auto& k, auto&) { return At(k); });
    std::string id, out; J m; const bool leave = x.is("remove"); if (!Aim(x, &id, &m, true)) return;
    const double secs = leave ? 0 : TakeTime(x.line); if (secs < 0) return x.bad();
    const std::wstring was = x.conf("jail:" + id), why = x.line, span = secs > 0 ? Span(secs) : L"";
    if (was.empty() == leave) return x.say(leave ? L"They aren't in jail." : L"They're in jail already.");
    const std::string role = leave ? "" : JailRole(x); if (!x.no.empty()) return x.bad();
    std::vector<std::string> keep, had; const bool take = ConfOn(x.g, "jail.roles");   // keep: roles Discord manages, which can't be taken
    for (auto& r : Strs(m["roles"])) { const J& y = RoleById(x.p, r); if (y["managed"].b || (!take && r != ConfId(x.g, "jail.role"))) keep.push_back(r); else if (r != ConfId(x.g, "jail.role")) had.push_back(r); }
    if (leave) { for (auto& r : Split(was.substr(1), L',')) if (RoleById(x.p, U8(r)).t == J::Obj && !Has(keep, U8(r))) keep.push_back(U8(r)); } else keep.push_back(role);
    const int code = x.b.Rest("PATCH", "/guilds/" + x.g + "/members/" + id, "{\"roles\":" + Ids(keep) + "}", nullptr, L"", "", Reason(x.d, why));
    if (code / 100 != 2) return x.say(Why(x.b, x.d, code));
    std::wstring roles = L"="; for (auto& r : had) roles += W(r) + L",";   // "=": in jail, also without a role
    x.set("jail:" + id, leave ? L"" : roles); x.set("free@" + id, secs > 0 ? std::to_wstring(UnixNow() + (int64_t)secs) : L"");
    AddCase(x.b, x.d, x.g, leave ? L"Unjail" : secs > 0 ? L"Jail for " + span : L"Jail", id, m, why); Warned(x, leave ? L"unjail" : L"jail", id, m, why, leave ? L"You're out of jail in" : L"You were jailed in", span);
    const std::string cell = ConfId(x.g, "jail.channel");
    if (const std::wstring t = x.conf("jail.text"); !leave && !t.empty() && !cell.empty()) Speak(x.b, cell, Words(x.b, x.g, t, m["user"], CaseVars(x.p.user, why, span)), id);
    Punished(x, leave ? L"unjail" : L"jail", id, m, why, leave ? At(id) + L" is out of jail and has their roles back." : At(id) + L" is in jail" + (secs > 0 ? L" for " + span : L"") + (cell.empty() ? L"" : L": they only see <#" + W(cell) + L">") + Because(why), span);
}
void FreeFromJail(Bot& b, const std::string& g, const std::string& id) {   // the time is up
    std::string out; const std::wstring was = Conf(g, "jail:" + id); const std::string jail = ConfId(g, "jail.role"), path = "/guilds/" + g + "/members/" + id; SetConf(g, "free@" + id, L""); SetConf(g, "jail:" + id, L"");
    if (was.empty() || b.Rest("GET", path, "", &out) != 200) return;
    const J m = ParseJson(out); std::vector<std::string> keep; for (auto& r : Strs(m["roles"])) if (r != jail) keep.push_back(r); for (auto& r : Split(was.substr(1), L',')) if (!Has(keep, U8(r))) keep.push_back(U8(r));
    if (b.Rest("PATCH", path, "{\"roles\":" + Ids(keep) + "}") / 100 == 2) AddCase(b, Self(b), g, L"Unjail", id, m, L"the time is up");
}
void Mute(Ctx& x) {
    if (x.is("setup")) { std::wstring t; for (auto& k : kMutes) { const std::string id = BadRole(x, k.key, k.name, k.deny); if (id.empty()) return x.bad(); t += L"\n<@&" + W(id) + L"> " + k.verb; } return x.say(L"The roles are ready in every channel:" + t); }
    if (x.is("timeouts")) {
        std::vector<std::wstring> v; const std::string now = Iso(UnixNow());
        for (auto& m : Members(x.b, x.g)) if (const std::string& t = m["communication_disabled_until"].s; !t.empty() && t.substr(0, 19) > now.substr(0, 19)) v.push_back(At(m["user"]["id"].s) + L" until " + W(t.substr(0, 16)) + L" UTC");
        return x.say(v.empty() ? L"Nobody is timed out." : Lines(v));
    }
    if (x.is("timeout") || x.is("untimeout")) return Time(x.b, x.d, {L"time", x.is("timeout") ? x.line : [&] { std::wstring rest = x.line; const std::string id = TakeWho(x.b, x.g, rest, false, 0, &x.no); return id.empty() ? L"" : At(id) + L" off " + rest; }()}, x.p);
    const auto& k = kMutes[x.in("image") ? 1 : x.in("reaction") ? 2 : 0]; const std::string what = x.sub.substr(strlen(k.sub));
    if (what == "list") { std::vector<std::wstring> v; const std::string id = ConfId(x.g, k.key); if (!id.empty()) for (auto& m : Members(x.b, x.g)) if (Has(Strs(m["roles"]), id)) v.push_back(At(m["user"]["id"].s)); return x.say(v.empty() ? L"Nobody." : Lines(v)); }
    std::string id; J m; if (!Aim(x, &id, &m, true)) return;
    const bool off = what == "remove"; const double secs = off ? 0 : TakeTime(x.line); if (secs < 0) return x.bad();
    const std::string role = BadRole(x, k.key, k.name, k.deny), at = "temp:" + id + ":" + role; if (role.empty()) return x.bad();
    const std::wstring why = x.line, span = secs > 0 ? Span(secs) : L"", name = off ? (*k.sub == 'i' ? L"iunmute" : *k.sub == 'r' ? L"runmute" : L"unmute") : k.what;
    const int code = x.b.Rest(off ? "DELETE" : "PUT", "/guilds/" + x.g + "/members/" + id + "/roles/" + role, "", nullptr, L"", "", Reason(x.d, why));
    if (code / 100 != 2) return x.say(Why(x.b, x.d, code));
    x.set(at, secs > 0 ? std::to_wstring(UnixNow() + (int64_t)secs) : L"");
    AddCase(x.b, x.d, x.g, off ? L"Unmute" : L"Mute", id, m, why); if (!*k.sub) Warned(x, name, id, m, why, off ? L"You were unmuted in" : L"You were muted in", span);
    Punished(x, name, id, m, why, off ? At(id) + L" can again." : At(id) + L" " + k.verb + (secs > 0 ? L" for " + span : L"") + Because(why), span);
}
std::string VoiceOf(const std::string& g, const std::string& user) { Kept k; auto it = k->voice.find(g + " " + user); return it == k->voice.end() ? "" : it->second; }
struct Said { std::string guild, channel, id, user; std::wstring text, was, pic; int64_t gone = 0, edited = 0; };   // was: before it was edited; pic: its first file
struct Unreacted { std::string guild, channel, id, user; std::wstring emoji; int64_t at = 0; };
struct Heard { std::mutex m; std::deque<Said> all; std::deque<Unreacted> gone; };   // the newest messages and taken-back reactions, only in memory: for ,snipe and the message log
Heard& Ears() { static Heard* h = new Heard; return *h; }
void Snipe(Ctx& x) {
    if (x.is("clear")) { std::lock_guard<std::mutex> l(Ears().m); std::erase_if(Ears().all, [&](auto& s) { return s.guild == x.g; }); std::erase_if(Ears().gone, [&](auto& s) { return s.guild == x.g; }); return x.say(L"Forgotten."); }
    if (!ConfOn(x.g, "snipe")) return x.say(L"Snipe is off here. `,settings snipe on` turns it on.");
    std::string at; const std::string here = x.d["channel_id"].s;
    if (x.is("history")) {
        const std::string id = x.msg(&at); if (id.empty()) return x.bad();
        std::vector<std::wstring> v; { std::lock_guard<std::mutex> l(Ears().m); for (auto& r : Ears().gone) if (r.id == id) v.push_back(r.emoji + L" by " + At(r.user) + L", taken back " + Ago(r.at)); }
        return x.say(v.empty() ? L"No reaction was taken back there since the bot started." : Lines(v));
    }
    int64_t n = x.line.empty() ? 1 : x.number(1, 100); if (n < 0) return x.bad();
    auto safe = [&](const std::string& u) { return !Conf("users", "nosnipe:" + u).empty(); };
    std::wstring t;
    if (x.is("reaction")) { std::lock_guard<std::mutex> l(Ears().m); for (size_t i = Ears().gone.size(); i-- && n;) if (auto& r = Ears().gone[i]; r.channel == here && !--n) t = At(r.user) + L" took back " + r.emoji + L" " + Ago(r.at) + L" from [this message](https://discord.com/channels/" + W(x.g + "/" + r.channel + "/" + r.id) + L")"; return x.say(t.empty() ? L"Nobody took back a reaction here lately." : t); }
    const bool edit = x.is("edited"); std::vector<Said> v; { std::lock_guard<std::mutex> l(Ears().m); for (auto& s : Ears().all) if (s.channel == here && (edit ? s.edited : s.gone)) v.push_back(s); }
    std::erase_if(v, [&](auto& s) { const std::wstring low = Low(s.text + s.was); const std::wstring no = Conf(x.g, "snipe.hide"); return safe(s.user) || (no.find(L"links") != std::wstring::npos && low.find(L"http") != std::wstring::npos) || (no.find(L"invites") != std::wstring::npos && low.find(L"discord.gg") != std::wstring::npos) || (no.find(L"images") != std::wstring::npos && !s.pic.empty()); });
    std::reverse(v.begin(), v.end()); std::stable_sort(v.begin(), v.end(), [&](auto& a, auto& c) { return edit ? a.edited > c.edited : a.gone > c.gone; });
    if ((size_t)n > v.size()) return x.say(edit ? L"Nothing was edited here lately." : L"Nothing was deleted here lately.");
    const Said& s = v[(size_t)n - 1];
    x.say(At(s.user) + L" " + Ago(edit ? s.edited : s.gone) + L" (" + N((double)n) + L" of " + N((double)v.size()) + L")" + (edit ? L"\n**Before**\n" + s.was.substr(0, 1700) + L"\n**After**\n" : L"\n") + s.text.substr(0, 1700) + (s.pic.empty() ? s.text.empty() ? L"(no text)" : L"" : L"\n" + s.pic));
}

// ---------------------------------------------------------------- channels
// Takes a right away in one channel, from everyone or one role or person, or gives it back the way it was. 304: it already is that way.
int Shut(Ctx& x, const J& ch, const std::string& what, unsigned long long bits, bool shut, const std::string& whom = "", int kind = 0) {
    std::vector<Over> v = ReadOvers(ch); const std::string id = whom.empty() ? x.g : whom, key = what + ":" + ch["id"].s + (whom.empty() ? "" : ":" + whom);
    Let(v, x.b.id, kSee | kWrite);
    Over& o = OverFor(v, id, kind);
    if (shut == ((o.deny & bits) == bits)) return 304;
    const unsigned long long had = o.allow & bits;
    if (shut) { o.deny |= bits; o.allow &= ~bits; } else { o.deny &= ~bits; o.allow |= wcstoull(x.conf(key).c_str(), nullptr, 10) & bits; }
    const int code = x.chanrest("PATCH", ch["id"].s, "{\"permission_overwrites\":" + Overs(v) + "}");
    if (code / 100 == 2) x.set(key, shut ? std::to_wstring(had) : L"");
    return code;
}
void Lock(Ctx& x) {
    if (x.is("clear")) { x.set("lock.role", L""); return x.say(L"`,lock` shuts out everyone again."); }
    if (TrySet(x)) return;
    if (x.is("ignore list")) return x.list("nolock:", L"`,lock all` locks every channel.", [](auto& k, auto&) { return L"<#" + W(k) + L">"; });
    std::string out; J ch; const std::string role = ConfId(x.g, "lock.role");
    if (x.in("ignore")) { const std::string id = x.chan(nullptr, false); if (id.empty()) return x.bad(); x.set("nolock:" + id, x.is("ignore add") ? L"1" : L""); return x.say(L"<#" + W(id) + (x.is("ignore add") ? L"> stays as it is when everything is locked." : L"> is locked with the rest again.")); }
    const bool shut = x.is("channel") || x.is("all"); const std::string whom = role.empty() ? "" : role;
    if (x.is("all") || x.is("unlockall")) {   // unlocking: only what was locked with this, so channels that are always read-only stay that way
        if (x.rest("GET", "/channels", "", &out) != 200) return x.say(L"Couldn't get the channels. Try again.");
        int done = 0, code = 0;
        for (auto& y : ParseJson(out).a) {
            const std::string id = y["id"].s; if ((y["type"].n != 0 && y["type"].n != 5) || !x.conf("nolock:" + id).empty() || (!shut && x.conf("lock:" + id + (whom.empty() ? "" : ":" + whom)).empty())) continue;
            if (const int r = Shut(x, y, "lock", kWrite, shut, whom); r / 100 == 2) done++; else if (r != 304) code = r;
        }
        return x.say((shut ? L"Locked " : L"Unlocked ") + N(done) + (done == 1 ? L" channel" : L" channels") + (x.line.empty() || Low(x.line) == L"all" ? L"." : Because(x.line)) + (code ? L"\nNot all of them: " + Why(x.b, x.d, code) : L""));
    }
    const std::string id = x.chan(&ch); if (id.empty()) return x.bad();
    if (ch["type"].n >= 10 && ch["type"].n <= 12) return x.say(L"That's a thread: `,thread lock` works there.");
    const int code = Shut(x, ch, "lock", kWrite, shut, whom); const std::wstring it = L"<#" + W(id) + L">";
    x.say(code == 304 ? it + L" already is that way." : code / 100 != 2 ? Why(x.b, x.d, code) : it + (shut ? L" is locked: only roles that may write there by name still can" + Because(x.line) : L" is open again" + Because(x.line)));
}
void SendText(Bot& b, const std::string& channel, const std::string& file, const std::string& text, const std::wstring& say, const char* type = "text/plain; charset=utf-8") {   // a file
    const std::string edge = std::string("--") + kBoundary + "\r\nContent-Disposition: form-data; name=\"";
    b.Rest("POST", "/channels/" + channel + "/messages", edge + "payload_json\"\r\nContent-Type: application/json\r\n\r\n" + Ob({{"content", Jw(say)}, {"allowed_mentions", "{\"parse\":[]}"}, {"attachments", "[{\"id\":0,\"filename\":" + Js(file) + "}]"}}) + "\r\n" +
           edge + "files[0]\"; filename=" + Js(file) + "\r\nContent-Type: " + type + "\r\n\r\n" + text + "\r\n--" + kBoundary + "--\r\n");
}
int ArchivePins(Bot& b, const std::string& g, const std::string& ch, std::wstring* no) {   // the pins of a channel, copied to the archive channel. How many
    const std::string to = ConfId(g, "pins.channel"); std::string out; int n = 0;
    if (to.empty()) { *no = L"Pick a channel for them first: `,pins channel #channel`"; return 0; }
    if (const int code = b.Rest("GET", "/channels/" + ch + "/messages/pins?limit=50", "", &out); code != 200) { *no = L"Discord didn't show the pins (it answered " + N(code) + L")."; return 0; }
    const J pins = ParseJson(out)["items"];
    for (size_t i = pins.a.size(); i--;) {
        const J& m = pins.a[i]["message"]; Embed e; e.author = W(m["author"]["username"].s); e.desc = W(m["content"].s).substr(0, 3800) + L"\n\n[Go to the message](https://discord.com/channels/" + W(g + "/" + ch + "/" + m["id"].s) + L") in <#" + W(ch) + L">";
        std::wstring files; for (auto& a : m["attachments"].a) { if (e.image.empty() && a["content_type"].s.rfind("image/", 0) == 0) e.image = W(a["url"].s); else files += L"\n" + W(a["url"].s); } e.desc += files.substr(0, 200);
        if (b.Rest("POST", "/channels/" + to + "/messages", "{\"embeds\":[" + EmbedJson(e) + "],\"allowed_mentions\":{\"parse\":[]}}") != 200) break;
        n++; if (ConfOn(g, "pins.unpin")) b.Rest("DELETE", "/channels/" + ch + "/messages/pins/" + m["id"].s, "");
    }
    return n;
}
void Channel(Ctx& x) {
    const std::string here = x.d["channel_id"].s; std::string out, id; J ch; const std::string& s = x.sub;
    if (x.in("pins")) {
        if (s == "pins archive") { const int n = ArchivePins(x.b, x.g, here, &x.no); return x.no.empty() ? x.say(n ? L"Archived " + N(n) + L" pins in <#" + x.conf("pins.channel") + L">." : L"There are no pins here.") : x.bad(); }
        if (s == "pins reset") { for (auto k : {"pins", "pins.channel", "pins.unpin"}) x.set(k, L""); return x.say(L"The pin archive is off, as at the start."); }
        if (s == "pins config") return x.say(Settings(x.g, L"channel", L"pins") + L"\n" + Usage(L"channel", L",", "pins"));
        TrySet(x); return;
    }
    if (s == "firstmessage") {
        if ((id = x.chan(&ch)).empty()) return x.bad();
        const int code = x.chanrest("GET", id + "/messages?after=0&limit=1", "", &out); const J m = ParseJson(out);
        return x.say(code != 200 ? Why(x.b, x.d, code) : m.a.empty() ? L"That channel is empty." : L"[The first message in <#" + W(id) + L">](https://discord.com/channels/" + W(x.g + "/" + id + "/" + m.a[0]["id"].s) + L"), by " + At(m.a[0]["author"]["id"].s) + L" " + Ago(MadeAt(m.a[0]["id"].s)));
    }
    if (s == "pin" || s == "unpin") {
        std::string at; if ((id = x.msg(&at, true)).empty()) return x.bad();
        return x.done(x.chanrest(s == "pin" ? "PUT" : "DELETE", at + "/messages/pins/" + id), s == "pin" ? L"Pinned." : L"Unpinned.");
    }
    if (s == "topic") return x.done(x.chanrest("PATCH", here, "{\"topic\":" + (x.line.empty() || Low(x.line) == L"off" ? "null" : Jw(x.line.substr(0, 1024))) + "}"), L"The topic is set.");
    if (s == "slowmode") {
        std::wstring w = x.line; const std::string first = TakeChan(w); std::wstring t = first.empty() ? x.line : w; double secs = 0;   // "10s #channel" or "#channel 10s"
        std::wstring n = t.substr(0, t.find(L' ')); if (Low(n) == L"off") Word(t); else if (Low(n) == L"on" || n.empty()) { Word(t); if (w.empty() || first.empty()) if (const std::string c2 = TakeChan(t); !c2.empty()) { x.line = L"<#" + W(c2) + L">"; secs = t.empty() ? 5 : TakeTime(t); if (secs <= 0) return x.bad(); if ((id = x.chan(&ch)).empty()) return x.bad(); return x.done(x.chanrest("PATCH", id, "{\"rate_limit_per_user\":" + std::to_string((int)std::min(secs, 21600.0)) + "}"), L"One message per " + Span(secs) + L" in <#" + W(id) + L">."); } secs = t.empty() ? 5 : TakeTime(t); } else { if (n.find_first_not_of(L"0123456789") == std::wstring::npos) t.insert(n.size(), L"s"); secs = TakeTime(t); if (!secs) secs = -1; }   // a bare number: seconds, as Discord shows it
        if (secs < 0 || secs > 21600) { x.no = Usage(x.c.name, L",", s) + L" (6 hours at most)"; return x.bad(); }
        x.line = first.empty() ? t : L"<#" + W(first) + L">"; if ((id = x.chan(&ch)).empty()) return x.bad();
        return x.done(x.chanrest("PATCH", id, "{\"rate_limit_per_user\":" + std::to_string((int)secs) + "}"), secs ? L"One message per " + Span(secs) + L" in <#" + W(id) + L">." : L"Slowmode is off in <#" + W(id) + L">.");
    }
    if (s == "drag" || s == "moveall") {
        std::vector<std::string> who; const std::string mine = VoiceOf(x.g, x.p.user); std::string to; int n = 0, code = 0;
        if (s == "moveall") { if ((to = x.chan(nullptr, false)).empty()) return x.bad(); if (mine.empty()) return x.say(L"Join the voice channel that has to move first."); Kept k; for (auto& v : k->voice) if (v.second == mine && v.first.rfind(x.g + " ", 0) == 0) who.push_back(v.first.substr(x.g.size() + 1)); }
        else {
            for (std::string u; who.size() < 20 && (who.empty() || x.line.rfind(L"<@", 0) == 0) && !(u = x.who(false, x.line.find(L"<#") != std::wstring::npos && x.line.rfind(L"<@", 0) != 0)).empty();) who.push_back(u);
            if (who.empty()) return x.bad();
            to = x.line.empty() ? mine : x.chan(nullptr, false); if (to.empty()) { x.no = L"Join a voice channel, or say which one: `,drag @user #channel`"; return x.bad(); }
            std::erase_if(who, [&](auto& u) { return VoiceOf(x.g, u).empty(); }); if (who.empty()) return x.say(L"They aren't in a voice channel.");
        }
        for (auto& u : who) n += (code = x.rest("PATCH", "/members/" + u, "{\"channel_id\":" + Js(to) + "}")) / 100 == 2;
        return x.say(n ? L"Moved " + (who.size() == 1 ? At(who[0]) : N(n) + L" people") + L" to <#" + W(to) + L">." : Why(x.b, x.d, code));
    }
    if (s == "naughty") {
        if ((id = x.chan(&ch)).empty()) return x.bad(); if (ch["nsfw"].b) return x.say(L"It's age-restricted already.");
        const int code = x.chanrest("PATCH", id, "{\"nsfw\":true}"); x.done(code, L"<#" + W(id) + L"> is age-restricted for 30 seconds.");
        if (code / 100 == 2) { x.b.Wait(30000); x.chanrest("PATCH", id, "{\"nsfw\":false}"); } return;
    }
    if (s == "info") {
        if ((id = x.chan(&ch)).empty()) return x.bad(); const wchar_t* types[] = {L"text", L"DM", L"voice", L"group", L"category", L"announcement"}; const int t = (int)ch["type"].n;
        return x.say(L"**" + Md(W(ch["name"].s)) + L"** <#" + W(id) + L">\n**ID** `" + W(id) + L"`\n**Kind** " + (t < 6 ? types[t] : t >= 10 && t <= 12 ? L"thread" : t == 13 ? L"stage" : t == 15 ? L"forum" : L"other") + L"\n**Made** " + Ago(MadeAt(id)) + (ch["parent_id"].s.empty() ? L"" : L"\n**In** <#" + W(ch["parent_id"].s) + L">") + (ch["topic"].s.empty() ? L"" : L"\n**Topic** " + W(ch["topic"].s).substr(0, 800)) +
                     (ch["rate_limit_per_user"].n ? L"\n**Slowmode** " + Span(ch["rate_limit_per_user"].n) : L"") + (ch["user_limit"].n ? L"\n**Fits** " + N(ch["user_limit"].n) : L"") + (ch["nsfw"].b ? L"\nAge-restricted" : L"") + L"\n**Own rights** " + N((double)ch["permission_overwrites"].a.size()));
    }
    if (s == "copyperms") {
        const std::string from = x.chan(&ch, false); if (from.empty()) return x.bad(); const std::string to = x.chan(nullptr, false); if (to.empty()) return x.bad();
        return x.done(x.chanrest("PATCH", to, "{\"permission_overwrites\":" + Overs(ReadOvers(ch)) + "}"), L"<#" + W(to) + L"> has the same rights as <#" + W(from) + L"> now.");
    }
    if (x.in("thread")) {
        if (s == "thread watchlist") return x.list("watch:", L"No thread is watched.", [](auto& k, auto&) { return L"<#" + W(k) + L">"; });
        const bool person = s == "thread add" || s == "thread remove"; const std::string who = person ? x.who() : ""; if (person && who.empty()) return x.bad();
        if ((id = x.chan(&ch)).empty()) return x.bad(); if (ch["type"].n < 10 || ch["type"].n > 12) return x.say(L"Type this in the thread it's about.\n" + Usage(x.c.name, L",", "thread"));
        int code = 0;
        if (person) code = x.chanrest(s == "thread add" ? "PUT" : "DELETE", id + "/thread-members/" + who);
        else if (s == "thread lock" || s == "thread unlock") code = x.chanrest("PATCH", id, s == "thread lock" ? "{\"locked\":true}" : "{\"locked\":false,\"archived\":false}");
        else if (s == "thread watch") { const bool on = x.conf("watch:" + id).empty(); x.set("watch:" + id, on ? L"1" : L""); return x.say(on ? L"This thread stays open: whenever Discord archives it, the bot opens it again." : L"This thread isn't watched any more."); }
        else { if (x.line.empty()) return x.bad(); code = x.chanrest("PATCH", id, "{\"name\":" + Jw(x.line.substr(0, 100)) + "}"); }
        return x.done(code, L"Done.");
    }
    // hide, unhide, files, talk: for everyone, or for a role or person that's named
    int kind = 0; std::string whom; bool shut = s == "hide"; const std::string what = s == "files" ? "files" : s == "talk" ? "talk" : "hide";
    if (s == "files") { const std::wstring w = x.word(); if (w != L"on" && w != L"off") return x.bad(); shut = w == L"off"; }
    id = TakeChan(x.line);
    if (x.line.rfind(L"<@", 0) == 0 || (s == "talk" && !x.line.empty())) { std::wstring shown; whom = x.target(&shown); if (whom.empty()) return x.bad(); kind = shown.rfind(L"<@&", 0) == 0 ? 0 : 1; }
    if (id.empty()) id = TakeChan(x.line); if (s == "talk" && whom.empty()) return x.bad();
    x.line = id.empty() ? L"" : L"<#" + W(id) + L">"; if ((id = x.chan(&ch)).empty()) return x.bad(); if (ch["type"].n >= 10 && ch["type"].n <= 12) return x.say(L"That doesn't work in a thread.");
    const std::wstring it = L"<#" + W(id) + L">", forwho = whom.empty() ? L"" : L" for " + (kind ? At(whom) : L"<@&" + W(whom) + L">");
    if (what == "talk") { std::vector<Over> v = ReadOvers(ch); Over& o = OverFor(v, whom, kind); const bool may = !(o.allow & kWrite); if (may) { o.allow |= kWrite; o.deny &= ~kWrite; } else { o.deny |= kWrite; o.allow &= ~kWrite; } return x.done(x.chanrest("PATCH", id, "{\"permission_overwrites\":" + Overs(v) + "}"), (kind ? At(whom) : L"<@&" + W(whom) + L">") + (may ? L" can write in " : L" can't write in ") + it + L" now."); }
    const int code = Shut(x, ch, what, what == "files" ? kFiles | kLinks : kSee, shut, whom, kind);
    x.say(code == 304 ? it + L" already is that way." : code / 100 != 2 ? Why(x.b, x.d, code) : what == "files" ? (shut ? L"No more files and link previews in " : L"Files and link previews work again in ") + it + L"." : it + (shut ? L" is hidden" : L" can be seen again") + forwho + L".");
}
void Nuke(Ctx& x) {
    if (TrySet(x)) return;
    if (x.is("now")) return Sure(x.b, x.d, L"This puts a fresh copy of this channel in its place (same name, spot and rights) and deletes this one with **every** message, pin and thread in it. Links to it stop working. It can't be undone.", "Yes, empty it", "pg yes");
    auto shown = [](auto& k, std::wstring v) { const int64_t every = _wtoi64(Word(v).c_str()), next = _wtoi64(Word(v).c_str()); return L"<#" + W(k) + L"> every " + Span((double)every) + L", next " + Ago(next) + (v.empty() ? L"" : L": " + v.substr(0, 200)); };
    if (x.is("list")) return x.list("nuke:", L"No channel is emptied by itself.", shown);
    std::string id = TakeChan(x.line); double secs = x.is("add") ? TakeTime(x.line) : 0; if (id.empty()) id = TakeChan(x.line);   // "#channel 1d" or "1d #channel"
    const std::wstring rest = x.line; x.line = id.empty() ? L"" : L"<#" + W(id) + L">"; if ((id = x.chan()).empty()) return x.bad(); const std::wstring now = x.conf("nuke:" + id);
    if (x.is("view")) return x.say(now.empty() ? L"That channel isn't emptied by itself." : shown(id, now));
    if (x.is("remove")) { x.set("nuke:" + id, L""); return x.say(now.empty() ? L"That channel wasn't emptied by itself." : L"<#" + W(id) + L"> isn't emptied by itself any more."); }
    if (secs < 600) { x.no = secs > 0 ? L"Every 10 minutes is the most often." : L""; return x.bad(); }
    x.set("nuke:" + id, N(secs) + L" " + std::to_wstring(UnixNow() + (int64_t)secs) + L" " + rest.substr(0, 1500));
    x.say(L"<#" + W(id) + L"> is emptied every " + Span(secs) + L", with **every** message in it. `,nuke remove` ends it.");
}

// ---------------------------------------------------------------- roles
struct Many { std::mutex m; std::set<std::string> on; };   // servers where a role is being given to many people
Many& Going() { static Many* s = new Many; return *s; }
std::string Picture(Bot& b, const std::string& from, size_t most, std::wstring* no);   // bot_setup.h
void Bulk(Ctx& x, const std::string& id, bool take, const std::function<bool(const J&)>& whom, const std::wstring& name) {   // one by one, as fast as Discord lets it
    { std::lock_guard<std::mutex> l(Going().m); if (!Going().on.insert(x.g).second) return x.say(L"That's already going on here. `,role cancel` stops it."); }
    auto on = [&] { std::lock_guard<std::mutex> l(Going().m); return Going().on.count(x.g) != 0; };
    int n = 0, code = 0;
    for (auto& m : Members(x.b, x.g)) {
        if (x.b.stop || !on()) break;
        if (Has(Strs(m["roles"]), id) != take || !whom(m)) continue;
        if ((code = x.b.Patient(take ? "DELETE" : "PUT", "/guilds/" + x.g + "/members/" + m["user"]["id"].s + "/roles/" + id)) / 100 == 2) n++; else if (code == 403) break;
    }
    { std::lock_guard<std::mutex> l(Going().m); Going().on.erase(x.g); }
    x.say(n || code != 403 ? (take ? L"Took " : L"Gave ") + name + (take ? L" from " : L" to ") + N(n) + (n == 1 ? L" person." : L" people.") : Why(x.b, x.d, code));
}
void Roles(Ctx& x) {
    const std::string s = x.in("all") ? x.sub.substr(4) : x.sub; std::string id, who, out;   // all humans, all clear...
    if (s == "cancel") { std::lock_guard<std::mutex> l(Going().m); return x.say(Going().on.erase(x.g) ? L"Stopped." : L"Nothing is going on."); }
    if (s == "list") { std::vector<std::pair<int, std::wstring>> v; for (auto& r : x.p.g["roles"].a) if (r["id"].s != x.g) v.push_back({(int)r["position"].n, L"<@&" + W(r["id"].s) + L">"}); std::sort(v.rbegin(), v.rend()); std::wstring t; for (auto& r : v) if (t.size() < 3600) t += (t.empty() ? L"" : L" ") + r.second; return x.say(N((double)v.size()) + L" roles\n" + t); }
    if (!x.may(s == "has" || s == "info" ? '_' : 'R')) return;
    if (s == "create") {   // "Red #ff0000", or a colour first
        long col = -1; const size_t sp = x.line.rfind(L' '), sp1 = x.line.find(L' ');
        if (sp != std::wstring::npos && x.line[sp + 1] == L'#' && (col = Colour(x.line.substr(sp + 1))) >= 0) x.line = Trim(x.line.substr(0, sp)); else if (sp1 != std::wstring::npos && x.line[0] == L'#' && (col = Colour(x.line.substr(0, sp1))) >= 0) x.line = Trim(x.line.substr(sp1));
        if (x.line.empty()) return x.bad();
        return x.done(x.rest("POST", "/roles", Ob({{"name", Jw(x.line.substr(0, 100))}, {"color", std::to_string(std::max(0L, col))}, {"permissions", "\"0\""}})), L"Made the role **" + Md(x.line.substr(0, 100)) + L"**. It has no rights yet.");
    }
    if (s == "strip") {   // every role with mod rights, and the staff roles, at once
        J m; if (!Aim(x, &id, &m, true)) return; int n = 0, code = 204;
        for (auto& r : Strs(m["roles"])) if (const J& y = RoleById(x.p, r); !y["managed"].b && ((strtoull(y["permissions"].s.c_str(), nullptr, 10) & kModRights) || !x.conf("staff:" + r).empty())) { const int k = x.rest("DELETE", "/members/" + id + "/roles/" + r); if (k / 100 == 2) n++; else code = k; }
        return x.done(code, L"Took " + N(n) + (n == 1 ? L" role" : L" roles") + L" with mod rights from " + At(id) + L".");
    }
    if (s == "restore") {   // what they had when they left
        if ((id = x.who()).empty()) return x.bad(); const auto had = Split(x.conf("left:" + id), L','); int n = 0, code = 204;
        for (auto& r : had) if (const J& y = RoleById(x.p, U8(r)); y.t == J::Obj && RoleNo(x.b, x.p, y).empty()) { const int k = x.rest("PUT", "/members/" + id + "/roles/" + U8(r)); if (k / 100 == 2) n++; else code = k; }
        return had.empty() ? x.say(L"The bot doesn't know which roles they had. It remembers them when someone leaves.") : x.done(n ? 204 : code, L"Gave back " + N(n) + L" of " + N((double)had.size()) + L" roles to " + At(id) + L".");
    }
    if (s == "topcolor") {
        const long col = Colour(x.word()); std::string best; int top = -1; if (col < 0) return x.bad();
        for (auto& r : Strs(x.d["member"]["roles"])) if (const J& y = RoleById(x.p, r); (int)y["position"].n > top && !y["managed"].b) { top = (int)y["position"].n; best = r; }
        return best.empty() ? x.say(L"You have no role to colour.") : x.done(x.rest("PATCH", "/roles/" + best, "{\"color\":" + std::to_string(col) + "}"), L"<@&" + W(best) + L"> has its new colour.");
    }
    if (s == "take" || s == "give") { if ((who = TakeWho(x.b, x.g, x.line, true, 1, &x.no)).empty()) return x.bad(); }
    if ((s == "color" || s == "gradient") && x.line.rfind(L"#", 0) == 0) {   // the colour first, as others have it
        std::wstring a = x.word(), b2 = s == "gradient" && x.line.rfind(L"#", 0) == 0 ? x.word() : L""; x.line = (x.line.rfind(L"<@&", 0) == 0 ? x.line + L" " : x.line + L" | ") + a + (b2.empty() ? L"" : L" | " + b2); }
    std::string icon = s == "icon" ? x.file() : ""; std::wstring face; if (s == "icon" && x.line.rfind(L"http", 0) == 0) icon = U8(x.word());
    if ((id = x.role(s != "has" && s != "info")).empty()) return x.bad();
    const J& r = RoleById(x.p, id); const std::wstring name = L"**" + Md(W(r["name"].s)) + L"**"; const std::string at = "/roles/" + id;
    if (s == "take") return x.done(x.rest("DELETE", "/members/" + who + at), At(who) + L" no longer has " + name + L".");
    if (s == "give") return x.done(x.rest("PUT", "/members/" + who + at), At(who) + L" now has " + name + L".");
    if (s == "delete") return Sure(x.b, x.d, L"Delete the role " + name + L"? Everyone who has it loses it. It can't be undone.", "Yes, delete it", "mg role " + id);
    if (s == "rename") return x.line.empty() ? x.bad() : x.done(x.rest("PATCH", at, "{\"name\":" + Jw(x.line.substr(0, 100)) + "}"), name + L" is called **" + Md(x.line.substr(0, 100)) + L"** now.");
    if (s == "color" || s == "gradient") {
        std::wstring two = AfterBar(x.line); const long a = Colour(x.line), c = Colour(two); if (a < 0 || (s == "gradient" && c < 0)) { x.no = L"A colour looks like `#ff8800`.\n" + Usage(x.c.name, L",", s); return x.bad(); }
        const int code = x.rest("PATCH", at, s == "color" ? "{\"color\":" + std::to_string(a) + "}" : "{\"colors\":{\"primary_color\":" + std::to_string(a) + ",\"secondary_color\":" + std::to_string(c) + "}}");
        return x.say(code / 100 == 2 ? name + L" has its new colour." : code == 400 && s == "gradient" ? L"Discord didn't take it. Gradients need enough boosts (Enhanced Role Styles)." : Why(x.b, x.d, code));
    }
    if (s == "icon") {
        face = x.line; std::string pic; if (!face.empty() && face[0] == L'<') { icon = "https://cdn.discordapp.com/emojis/" + EmojiKey(face) + ".png"; face.clear(); }
        if (Low(face) == L"off") return x.done(x.rest("PATCH", at, "{\"icon\":null,\"unicode_emoji\":null}"), name + L" has no icon any more.");
        if (face.empty() || !icon.empty()) { pic = Picture(x.b, icon, 256 << 10, &x.no); if (pic.empty()) return x.bad(); }
        const int code = x.rest("PATCH", at, pic.empty() ? "{\"unicode_emoji\":" + Jw(face) + "}" : "{\"icon\":" + Js(pic) + "}");
        return x.say(code / 100 == 2 ? name + L" has its icon." : code == 400 || code == 403 ? L"Discord didn't take it. Role icons need boost level 2." : Why(x.b, x.d, code));
    }
    if (s == "unset") { const std::wstring w = Low(x.line); if (w != L"icon" && w != L"color" && !w.empty()) return x.bad(); return x.done(x.rest("PATCH", at, w == L"color" ? "{\"color\":0}" : "{\"icon\":null,\"unicode_emoji\":null}"), name + (w == L"color" ? L" has no colour any more." : L" has no icon any more.")); }
    if (s == "hoist") return x.done(x.rest("PATCH", at, r["hoist"].b ? "{\"hoist\":false}" : "{\"hoist\":true}"), name + (r["hoist"].b ? L" isn't shown apart any more." : L" is shown apart in the member list."));
    if (s == "mention") return x.done(x.rest("PATCH", at, r["mentionable"].b ? "{\"mentionable\":false}" : "{\"mentionable\":true}"), name + (r["mentionable"].b ? L" can't be pinged by everyone any more." : L" can be pinged by everyone."));
    if (s == "has") { std::vector<std::wstring> v; for (auto& m : Members(x.b, x.g)) if (Has(Strs(m["roles"]), id)) v.push_back(At(m["user"]["id"].s) + L" " + Md(W(m["user"]["username"].s))); return x.say(name + L": " + N((double)v.size()) + L"\n" + Lines(v, 60)); }
    if (s == "info") {
        const unsigned long long can = strtoull(r["permissions"].s.c_str(), nullptr, 10); wchar_t hex[8]; swprintf(hex, 8, L"#%06X", (unsigned)r["color"].n);
        return x.say(name + L"\n**ID** `" + W(id) + L"` \u00b7 **Colour** `" + hex + L"` \u00b7 **Made** " + Ago(MadeAt(id)) + L"\n**Shown apart** " + (r["hoist"].b ? L"yes" : L"no") + L" \u00b7 **Everyone can ping it** " + (r["mentionable"].b ? L"yes" : L"no") + L" \u00b7 **Mod rights** " + (can & kAdmin ? L"administrator" : can & kModRights ? L"yes" : L"no"));
    }
    auto bot = [](const J& m) { return m["user"]["bot"].b; };
    if (s == "everyone") return Bulk(x, id, false, [](const J&) { return true; }, name); if (s == "clear") return Bulk(x, id, true, [](const J&) { return true; }, name);
    if (s == "humans" || s == "nohumans") return Bulk(x, id, s == "nohumans", [&](const J& m) { return !bot(m); }, name);
    if (s == "bots" || s == "nobots") return Bulk(x, id, s == "nobots", bot, name);
    const std::string two = x.role(); if (two.empty()) return x.bad();   // hasadd, hasremove: whoever has the first gets or loses the second
    Bulk(x, two, s == "hasremove", [&](const J& m) { return Has(Strs(m["roles"]), id); }, L"**" + Md(W(RoleById(x.p, two)["name"].s)) + L"**");
}
void TempRole(Ctx& x) {   // ,temprole ends by itself; ,stickyrole comes back when they rejoin
    const bool temp = x.c.name == L"temprole"; const std::string start = temp ? "temp:" : "keep:";
    if (x.is("list")) return x.list(start, temp ? L"Nobody has a role for a while." : L"Nobody has a sticky role.", [&](auto& k, auto& v) { const size_t s = k.find(':'); return At(k.substr(0, s)) + L" <@&" + W(k.substr(s + 1)) + L">" + (temp ? L" until " + Ago(_wtoi64(v.c_str())) : L""); });
    const std::string who = TakeWho(x.b, x.g, x.line, true, x.is("add") && temp ? 2 : 1, &x.no); const double secs = temp && x.is("add") ? TakeTime(x.line) : 0;
    if (who.empty() || (temp && x.is("add") && secs <= 0)) return x.bad();
    const std::string id = x.role(), at = who + ":" + id; if (id.empty()) return x.bad();
    if (x.is("remove")) { const bool had = !x.conf(start + at).empty(); x.set(start + at, L""); if (temp) x.rest("DELETE", "/members/" + who + "/roles/" + id); return x.say(!had ? L"They don't have that one." : temp ? L"Took it from " + At(who) + L"." : L"That role isn't given back to " + At(who) + L" any more."); }
    const int code = x.rest("PUT", "/members/" + who + "/roles/" + id); if (code / 100 != 2) return x.say(Why(x.b, x.d, code));
    x.set(start + at, temp ? std::to_wstring(UnixNow() + (int64_t)secs) : L"1");
    x.say(At(who) + L" has <@&" + W(id) + L"> " + (temp ? L"for " + Span(secs) + L"." : L"and gets it again whenever they rejoin."));
}
void AutoRoles(Ctx& x) {
    if (x.is("menu")) return AutoRole(x.b, x.d, x.c, x.p);
    if (x.is("reset")) { { Kept k; k->autorole.erase(x.g); } return x.clear("arole:", L"New members get no role now."); }
    if (x.is("list")) { std::vector<std::wstring> v; { Kept k; if (auto it = k->autorole.find(x.g); it != k->autorole.end()) v.push_back(L"<@&" + W(it->second) + L"> everyone"); } for (auto& y : x.under("arole:")) v.push_back(L"<@&" + W(y.first) + L"> " + y.second); return x.say(v.empty() ? L"New members get no role." : Lines(v)); }
    std::wstring whom = L"everyone"; if (const size_t sp = x.line.rfind(L' '); sp != std::wstring::npos) if (const std::wstring w = Low(x.line.substr(sp + 1)); w == L"humans" || w == L"bots" || w == L"everyone") { whom = w; x.line = Trim(x.line.substr(0, sp)); }
    std::wstring done; int n = 0;
    do {   // several at once, with pings
        const std::string id = x.role(); if (id.empty()) return x.bad(); const bool add = x.is("add");
        x.set("arole:" + id, add ? whom : L""); if (!add) { Kept k; if (auto it = k->autorole.find(x.g); it != k->autorole.end() && it->second == id) { k->autorole.erase(it); k->Save(); } } done += (n++ ? L" " : L"") + (L"<@&" + W(id) + L">");
    } while (!x.line.empty() && n < 10);
    x.say(x.is("add") ? L"New " + (whom == L"bots" ? std::wstring(L"bots") : L"members") + L" get " + done + L"." : L"New members don't get " + done + L" any more.");
}
