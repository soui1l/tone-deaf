// The rest of the server commands, part 2: what a server sets up. Part of bot_server.h, after bot_manage.h.

// ---------------------------------------------------------------- who is here, as far as the bot has seen: for what Discord doesn't say when something changes (which roles someone had when they left)
struct Person { std::string roles, user, nick, shown; bool boosts = false; };
struct Crowd { std::mutex m; std::map<std::string, Person> all; };   // "server user"
Crowd& People() { static Crowd* c = new Crowd; return *c; }
Person Seen1(const std::string& g, const J& m, const J& user) {   // notes how someone is now; gives how they were
    const std::string key = g + " " + user["id"].s; Person now; for (auto& r : Strs(m["roles"])) now.roles += r + ",";
    now.user = user["username"].s; now.nick = m["nick"].s; now.shown = user["global_name"].s; now.boosts = !m["premium_since"].s.empty();
    std::lock_guard<std::mutex> l(People().m); Person& p = People().all[key]; const Person was = p; p = now; return was;
}
bool SafeRole(Ctx& x, const std::string& id) {   // one that people may get by themselves
    if (!(strtoull(RoleById(x.p, id)["permissions"].s.c_str(), nullptr, 10) & kModRights)) return true;
    x.say(L"<@&" + W(id) + L"> has mod rights, so nobody should get it by themselves."); return false;
}
const J& Asker(const J& d) { return d["author"].t == J::Obj ? d["author"] : d["member"]["user"]; }

// ---------------------------------------------------------------- ,welcome ,goodbye ,boosts: one main channel and message, and more channels with their own
int Greet(Bot& b, const std::string& g, const std::string& what, const J& u, const Vars& more = {}) {   // how many were sent; below 0: Discord said no
    if (what != "boosts" && !ConfOn(g, what)) return 0;
    const std::string ch = ConfId(g, what + ".channel"); int n = 0, bad = 0;
    std::vector<std::pair<std::string, std::wstring>> all; if (!ch.empty()) all.push_back({ch, Conf(g, what + ".text")}); for (auto& x : Under(g, what + ":")) all.push_back({x.first, x.second == L"-" ? Conf(g, what + ".text") : x.second});
    const int secs = what == "boosts" ? 0 : ConfNum(g, what + ".delete");
    for (auto& [to, text] : all) {
        std::string out; const int code = Speak(b, to, Words(b, g, text, u, more), u["id"].s, &out); if (code == 200) n++; else bad = code;
        if (code == 200 && secs) SetConf(g, "gone:" + to + ":" + ParseJson(out)["id"].s, std::to_wstring(UnixNow() + secs), true);
    }
    return n ? n : -bad;
}
void Welcome(Ctx& x) {
    const std::string what = U8(x.c.name);
    if (x.in("dm") || x.in("ping")) {
        if (x.is("dm test")) return x.done(SpeakTo(x.b, x.p.user, Words(x.b, x.g, x.conf("joindm.text"), Asker(x.d))), L"Look at your DMs.");
        if (x.is("dm reset")) { x.set("joindm", L""); x.set("joindm.text", L""); return x.say(L"New members get no DM, and its text is the first one again."); }
        if (x.is("dm config") || x.is("ping config")) return x.say(Settings(x.g, x.c.name, x.is("dm config") ? L"dm" : L"ping") + L"\n" + Usage(x.c.name, L",", x.is("dm config") ? "dm" : "ping"));
        TrySet(x); return;
    }
    if (x.is("test")) {
        const int n = Greet(x.b, x.g, what, Asker(x.d));
        return x.say(n > 0 ? L"Sent it to " + N(n) + (n == 1 ? L" channel" : L" channels") + L", as if it was about you." : n ? Why(x.b, x.d, -n) : L"Pick its channel first: `," + x.c.name + L" channel #channel`");
    }
    if (x.is("list")) { std::vector<std::wstring> v; if (const std::wstring c = x.conf(what + ".channel"); !c.empty()) v.push_back(L"<#" + c + L"> `" + x.conf(what + ".text").substr(0, 150) + L"`"); for (auto& y : x.under(what + ":")) v.push_back(L"<#" + W(y.first) + L"> `" + (y.second == L"-" ? L"the main message" : y.second.substr(0, 150)) + L"`"); return x.say(v.empty() ? L"No channel yet.\n" + Usage(x.c.name) : Lines(v)); }
    if (x.is("add") || x.is("remove") || x.is("view")) {
        std::string id = x.chan(nullptr, false); const std::string main = ConfId(x.g, what + ".channel"); if (id.empty() && !x.no.empty()) return x.bad();
        if (x.is("view")) { if (id.empty()) id = main; const std::wstring t = id == main ? x.conf(what + ".text") : x.conf(what + ":" + id); return x.say(id.empty() || t.empty() ? L"Nothing is sent there." : L"<#" + W(id) + L">\n```\n" + (t == L"-" ? x.conf(what + ".text") : t).substr(0, 1800) + L"\n```"); }
        if (x.is("remove")) { if (id.empty() || id == main) x.set(what + ".channel", L""); if (!id.empty()) x.set(what + ":" + id, L""); return x.say(L"Nothing is sent " + (id.empty() ? L"" : L"to <#" + W(id) + L"> ") + L"any more."); }
        if (id.empty()) return x.bad(); std::wstring no; if (!x.line.empty()) { Body(x.line, "", &no); if (!no.empty()) return x.say(no); }
        if (main.empty() || main == id) { x.set(what + ".channel", W(id)); if (!x.line.empty()) x.set(what + ".text", x.line.substr(0, 1500)); } else x.set(what + ":" + id, x.line.empty() ? L"-" : x.line.substr(0, 1500));
        return x.say(L"<#" + W(id) + L"> gets it from now on. `," + x.c.name + L" test` shows how it looks.");
    }
    if (x.is("reset")) for (auto& y : x.under(what + ":")) x.set(what + ":" + y.first, L"", true);
    Config(x);
}

// ---------------------------------------------------------------- ,logs
const char* kLogKinds[] = {"mod", "messages", "members", "channels", "roles", "voice", "names"};
void Logs(Ctx& x) {
    if (x.is("add") || x.is("remove")) {
        std::string id = x.chan(nullptr, false); if (id.empty() && !x.no.empty()) return x.bad(); const std::wstring kinds = Low(x.line); std::wstring done;
        if (id.empty()) id = x.d["channel_id"].s;
        for (auto k : kLogKinds) {
            const bool named = kinds.empty() || kinds.find(L"all") != std::wstring::npos || kinds.find(W(k)) != std::wstring::npos || kinds.find(W(std::string(k).substr(0, strlen(k) - 1))) != std::wstring::npos; const std::string key = std::string("log.") + k;
            if (!named || (x.is("remove") && ConfId(x.g, key) != id)) continue;
            x.set(key, x.is("add") ? W(id) : L""); done += (done.empty() ? L"" : L", ") + W(k);
        }
        if (x.is("add")) SyncFilters(x.b, x.d, x.g);
        return x.say(done.empty() ? L"There's nothing like that to log. It's one of: mod, messages, members, channels, roles, voice, names, all." : L"<#" + W(id) + (x.is("add") ? L"> gets: " : L"> no longer gets: ") + done);
    }
    if (x.is("ignore") || x.is("unignore")) { std::wstring shown; const std::string id = x.target(&shown, true); if (id.empty()) return x.bad(); const bool on = x.is("ignore") && x.conf("nolog:" + id).empty(); x.set("nolog:" + id, on ? shown : L""); return x.say(shown + (on ? L" isn't logged any more." : L" is logged again.")); }
    if (x.is("ignored")) return x.list("nolog:", L"Everyone and every channel is logged.", [](auto&, auto& v) { return v; });
    if (x.is("color")) { const std::wstring kind = x.word(); const long c = Low(x.line) == L"off" ? -2 : Colour(x.line); if (c == -1 || std::none_of(std::begin(kLogKinds), std::end(kLogKinds), [&](auto k) { return W(k) == kind; })) return x.bad(); x.set("logcolor:" + U8(kind), c < 0 ? L"" : N(c)); return x.say(L"The colour of the " + kind + L" log is set."); }
    if (x.is("colors")) return x.list("logcolor:", L"No log has a colour of its own.", [](auto& k, auto& v) { wchar_t h[8]; swprintf(h, 8, L"#%06X", (unsigned)_wtoi(v.c_str())); return W(k) + L" `" + h + L"`"; });
    if (x.is("forum")) {   // each kind in a post of its own
        J ch; const std::string id = x.chan(&ch, false); if (id.empty()) return x.bad(); if (ch["type"].n != 15) return x.say(L"That's not a forum channel.");
        int n = 0, code = 0; std::string out;
        for (auto k : kLogKinds) if ((code = x.chanrest("POST", id + "/threads", "{\"name\":\"" + std::string(k) + "\",\"auto_archive_duration\":10080,\"message\":{\"content\":\"The " + std::string(k) + " log\"}}", &out)) / 100 == 2) { const std::string post = ParseJson(out)["id"].s; x.set(std::string("log.") + k, W(post)); x.set(std::string("logpost:") + k, W(post)); n++; }
        return n ? x.say(L"Made " + N(n) + L" posts in <#" + W(id) + L">, one for each kind of event.") : x.say(Why(x.b, x.d, code));
    }
    if (x.is("message")) { const std::wstring kind = x.word(); const std::string post = ConfId(x.g, "logpost:" + U8(kind)); if (post.empty() || x.line.empty()) { x.no = L"That's for logs in a forum (`,logs forum #forum`): the kind, then the text of its first message."; return x.bad(); } return x.done(x.chanrest("PATCH", post + "/messages/" + post, Body(x.line, "") + "}"), L"Changed."); }
    Config(x);
}

// ---------------------------------------------------------------- ,settings, ,config, and who changed what
bool Audited(const std::string& key) {   // settings, not things that count or run by themselves
    if (FieldOf(key)) return true;
    for (auto s : {"auto:", "alias:", "sticky:", "timer:", "img:", "count:", "lvl:", "keep:", "trust:", "admin:", "ignore:", "only:", "deny:", "off:", "arole:", "welcome:", "goodbye:", "boosts:", "board:", "react:", "prev:", "reactch:", "say:", "custom:", "fake:", "staff:", "regex:", "site:", "fine:", "free:", "bait:", "athread:", "pub:", "vrole:", "brole:", "award:", "pchan:", "pman:"}) if (key.rfind(s, 0) == 0) return true;
    return false;
}
void Changed(Bot& b, const J& d, const std::string& g, const std::map<std::string, std::wstring>& was, const std::wstring& cmd) {   // after a command: what it changed goes into the list
    std::map<std::string, std::wstring> now; { Kept k; now = k->conf[g]; } std::vector<std::string> keys; const std::string who = UserOf(d);
    for (auto& x : now) if (auto it = was.find(x.first); (it == was.end() || it->second != x.second) && Audited(x.first)) keys.push_back(x.first);
    for (auto& x : was) if (!now.count(x.first) && Audited(x.first)) keys.push_back(x.first);
    if (keys.empty()) return;
    int n; { Kept k; auto& c = k->conf[g]; n = _wtoi(c["changes"].c_str()); for (auto& key : keys) { char at[16]; snprintf(at, 16, "chg:%06d", ++n); auto w = was.find(key); auto i = now.find(key); c[at] = W(Ob({{"who", Js(who)}, {"key", Js(key)}, {"was", Jw(w == was.end() ? L"" : w->second)}, {"now", Jw(i == now.end() ? L"" : i->second)}, {"cmd", Jw(cmd)}, {"at", std::to_string(UnixNow())}})); } c["changes"] = std::to_wstring(n); k->Save(); }
    Keep(g, "chg:", 500);
    std::string out; if (ConfOn(g, "audit.alerts") && std::any_of(keys.begin(), keys.end(), [](auto& k) { return k.rfind("antinuke", 0) == 0 || k.rfind("raid.", 0) == 0 || k.rfind("filter.", 0) == 0 || k.rfind("fake:", 0) == 0 || k.rfind("trust:", 0) == 0; }) && b.Rest("GET", "/guilds/" + g, "", &out) == 200)
        if (const J s = ParseJson(out); s["owner_id"].s != who) SpeakTo(b, s["owner_id"].s, At(who) + L" changed a protection setting in **" + Md(W(s["name"].s)) + L"** with `," + cmd + L"`. `,settings auditlog view` there shows it.");
}
std::wstring ChangeLine(const std::string& n, const J& j) { const BotField* f = FieldOf(j["key"].s); return L"`" + N(atoi(n.c_str())) + L"` " + At(j["who"].s) + L" " + Ago((int64_t)j["at"].n) + L" **" + (f ? std::wstring(f->label) : W(j["key"].s)) + L"**: " + (j["was"].s.empty() ? std::wstring(L"not set") : W(j["was"].s).substr(0, 60)) + L" \u2192 " + (j["now"].s.empty() ? std::wstring(L"not set") : W(j["now"].s).substr(0, 60)); }
void SettingsCmd(Ctx& x) {
    const std::string& s = x.sub;
    if (s == "resetcases") return x.clear("case:", L"Every case is gone.");
    if (s == "reset") return Sure(x.b, x.d, L"This puts **every** setting of this server back to how it was at the start: welcome, logs, filters, levels, everything. Cases, XP and tickets stay.", "Yes, reset it all", "mg reset");
    if (s == "setup") {
        std::string out; if (JailRole(x).empty()) return x.bad(); for (auto& k : kMutes) if (BadRole(x, k.key, k.name, k.deny).empty()) return x.bad();
        if (x.conf("log.mod").empty()) { std::vector<Over> v{{x.g, 0, 0, kSee}, {x.b.id, 1, kSee | kWrite, 0}}; if (x.rest("POST", "/channels", Ob({{"name", "\"mod-log\""}, {"type", "0"}, {"permission_overwrites", Overs(v)}}), &out) / 100 == 2) x.set("log.mod", W(ParseJson(out)["id"].s)); }
        return x.say(L"Ready: <#" + x.conf("jail.channel") + L"> for `,jail`, <#" + x.conf("log.mod") + L"> for the mod log, and the roles for `,mute`, `,imute` and `,rmute`.");
    }
    if (x.in("staff") || x.in("award")) {
        const std::string start = x.in("staff") ? "staff:" : "award:"; if (s.ends_with("list")) return x.list(start, L"None yet.", [](auto& k, auto&) { return L"<@&" + W(k) + L">"; });
        const std::string id = x.role(false); if (id.empty()) return x.bad(); const bool add = s.ends_with("add"); if (add && x.in("award") && !SafeRole(x, id)) return;
        x.set(start + id, add ? L"1" : L""); return x.say(L"<@&" + W(id) + L">" + (x.in("staff") ? add ? L" is staff now: filters leave them alone, and `,stripstaff` takes it." : L" isn't staff any more." : add ? L" goes to everyone who boosts." : L" isn't given for boosting any more."));
    }
    if (x.in("auditlog")) {
        if (s == "auditlog alerts") { const bool on = Low(x.line) == L"on" || (x.line.empty() && !ConfOn(x.g, "audit.alerts")); if (!x.p.boss) return x.say(L"Only the owner of this server can change that."); x.set("audit.alerts", on ? L"1" : L""); return x.say(on ? L"The owner gets a DM when someone else changes a protection setting." : L"No more DMs about changes."); }
        if (s == "auditlog entry") { const int64_t n = x.number(1, 999999); if (n < 0) return x.bad(); char k[16]; snprintf(k, 16, "chg:%06d", (int)n); const J j = ParseJson(U8(x.conf(k))); return x.say(j.t != J::Obj ? L"There's no entry with that number." : ChangeLine(k + 4, j) + L"\nWith `," + W(j["cmd"].s) + L"`\n**Before** " + W(j["was"].s).substr(0, 1500) + L"\n**After** " + W(j["now"].s).substr(0, 1500)); }
        const std::string who = x.line.rfind(L"<@", 0) == 0 || s == "auditlog revert" ? x.who() : ""; if (who.empty() && s == "auditlog revert") return x.bad();
        auto all = x.under("chg:"); std::vector<std::wstring> v; int n = 0;
        if (s == "auditlog revert") {
            if (!x.p.boss) return x.say(L"Only the owner of this server can undo changes."); const int64_t hours = x.line.empty() ? 24 : x.number(1, 720); if (hours < 0) return x.bad();
            for (size_t i = all.size(); i--;) if (const J j = ParseJson(U8(all[i].second)); j["who"].s == who && UnixNow() - (int64_t)j["at"].n < hours * 3600) { if (j["key"].s == "autorole") { Kept k; if (j["was"].s.empty()) k->autorole.erase(x.g); else k->autorole[x.g] = j["was"].s; } else x.set(j["key"].s, W(j["was"].s), true); x.set("chg:" + all[i].first, L"", true); n++; }
            SyncFilters(x.b, x.d, x.g); { Kept k; k->Save(); } return x.say(n ? L"Undid " + N(n) + L" changes by " + At(who) + L" from the last " + N((double)hours) + L" hours." : L"They changed nothing in that time.");
        }
        for (size_t i = all.size(); i-- && v.size() < 20;) if (const J j = ParseJson(U8(all[i].second)); who.empty() || j["who"].s == who) v.push_back(ChangeLine(all[i].first, j));
        return x.say(v.empty() ? L"Nothing was changed yet." : Lines(v));
    }
    if (s == "me" || s == "privacy") {   // what the bot keeps about whoever asks
        const std::string& u = x.p.user; int n = 0; std::vector<std::pair<std::string, std::string>> mine;
        { Kept k; for (auto& srv : k->conf) for (auto& kv : srv.second) if (kv.first.find(u) != std::string::npos) { n++; if (srv.first == x.g || srv.first == "users") mine.push_back({srv.first, kv.first}); } }
        if (s == "me") return x.say(L"**Your prefix** " + (Conf("users", "prefix:" + u).empty() ? std::wstring(L"`,`") : L"`" + Conf("users", "prefix:" + u) + L"`") + L" (`,prefix self !`)\n**Snipe** " + (Conf("users", "nosnipe:" + u).empty() ? L"can show your deleted messages" : L"leaves your messages alone") + L" (`,snipeprotect`)\n**Level messages** " + (x.conf("quiet:" + u).empty() ? L"on" : L"off") + L" (`,levels messages off`)\n**On the leaderboard** " + (x.conf("hidden:" + u).empty() ? L"yes" : L"no") + L" (`,levels hide`)");
        if (Low(x.line) == L"delete") { static const char* yours[] = {"xp:", "vxp:", "wxp:", "mxp:", "seen:", "names:", "streak:", "cnt:", "jar:", "bday:", "afk:", "hl:", "card:", "prefix:", "nosnipe:", "quiet:", "hidden:"}; int gone = 0; for (auto& [srv, key] : mine) for (auto y : yours) if (key.rfind(y, 0) == 0) { SetConf(srv, key, L"", true); gone++; break; } { Kept k; k->Save(); } return x.say(L"Deleted " + N(gone) + L" things about you here: XP, streak, birthday, names and your own settings. Cases stay: those belong to the server."); }
        return x.say(L"The bot keeps **" + N(n) + L"** entries with your ID, all on its owner's PC: XP, streaks, birthday, names, cases, roles to give back, invites. The newest messages are only in memory, for `,snipe`.\n`,settings privacy delete` deletes yours in this server, except cases.");
    }
    if (s == "snipeprotect") { const std::string k = "nosnipe:" + x.p.user; const bool on = Low(x.line) == L"on" || (x.line.empty() && Conf("users", k).empty()); SetConf("users", k, on ? L"1" : L""); return x.say(on ? L"`,snipe` doesn't show your messages any more, in any server." : L"`,snipe` can show your messages again."); }
    if (s == "filtersnipe") { const std::wstring what = Low(x.line); if (what != L"links" && what != L"invites" && what != L"images") return x.bad(); std::wstring now = x.conf("snipe.hide"); const size_t at = now.find(what); if (at == std::wstring::npos) now += what + L" "; else now.erase(at, what.size() + 1); x.set("snipe.hide", now); return x.say(at == std::wstring::npos ? L"`,snipe` leaves out messages with " + what + L"." : L"`,snipe` shows messages with " + what + L" again."); }
    if (TrySet(x)) return;
    std::wstring t; for (auto& f : kFields) if (const std::wstring v = FieldNow(x.g, f); v != f.def && !v.empty() && t.size() < 2600) t += L"**" + std::wstring(f.label) + L":** " + Shown(f, v).substr(0, 80) + L"\n";
    x.say((t.empty() ? L"Everything is as it was at the start.\n" : t) + L"\n`,config welcome` shows one part. The dashboard on the bot's PC has all of it.");
}
void RunServer(Bot& b, const J& d, const BotCmd& c, const ServerDo& s);
std::wstring Canon(const std::wstring& t);
std::wstring Feature(const std::wstring& t) {   // "server welcome", "voicemaster": the command it's about, or ""
    std::wstring w = Low(t); if (const size_t s = w.rfind(L' '); s != std::wstring::npos) w = w.substr(s + 1);
    static const std::pair<const wchar_t*, const wchar_t*> also[] = {{L"pingonjoin", L"welcome"}, {L"joindm", L"welcome"}, {L"leave", L"goodbye"}, {L"boost", L"boosts"}, {L"confess", L"confessions"}, {L"rep", L"vanity"}, {L"autoreact", L"reaction"}, {L"sticky", L"stickymessage"}, {L"quote", L"settings"}, {L"vcrole", L"settings"}, {L"staff", L"settings"}, {L"antiselfreact", L"reaction"}, {L"fakepermissions", L"access"}, {L"disable", L"access"}, {L"restrict", L"access"}, {L"auditlog", L"settings"},
        {L"modlog", L"logs"}, {L"logging", L"logs"}, {L"muteroles", L"mute"}, {L"warn", L"settings"}, {L"jail", L"settings"}, {L"leveling", L"levels"}, {L"live", L"levels"}, {L"imageonly", L"imgonly"}, {L"pagination", L"embed"}, {L"schedule", L"timer"}, {L"timers", L"timer"}, {L"counters", L"counter"}, {L"tickets", L"ticket"}, {L"voicemaster", L"vc"}, {L"tracking", L"logs"}, {L"lockdown", L"lockdown"}, {L"autopfp", L"timer"}, {L"custom", L"alias"}};
    for (auto& x : also) if (w == x.first) return x.second;
    std::wstring line = Canon(w); w = Word(line); return More(w) ? w : L"";
}
void ConfigCmd(Ctx& x) {
    const std::wstring f = Feature(x.line); const Extra* e = f.empty() ? nullptr : More(f);
    if (!x.line.empty() && !e) return x.say(L"There's nothing to set up called `" + Md(x.line.substr(0, 60)) + L"`.");
    if (e && f != L"config") { if (!x.may('S')) return; const std::wstring t = Settings(x.g, f); return x.say(L"**," + f + L"**\n" + t + L"\n" + Usage(f)); }
    auto step = [&](bool done, const wchar_t* what, const wchar_t* how) { return (done ? L"\u2705 " : L"\u2b1c ") + std::wstring(what) + L" `" + how + L"`"; };
    x.say(Lines({L"**Setting the bot up here**", step(!x.conf("log.mod").empty(), L"A mod log, the jail and the mute roles:", L",settings setup"), step(!x.conf("welcome.channel").empty(), L"Greet new members:", L",welcome add #channel"), step(!FieldNow(x.g, kFields[0]).empty() || !x.under("arole:").empty(), L"A role for everyone who joins:", L",autorole"), step(ConfOn(x.g, "filter.invites") || !x.conf("filter.words").empty(), L"Filters:", L",filter invites on"),
                 step(ConfOn(x.g, "antinuke"), L"Antinuke:", L",antinuke on"), step([&] { Kept k; return std::any_of(k->desks.begin(), k->desks.end(), [&](auto& y) { return y.second.guild == x.g; }); }(), L"Tickets:", L",ticket setup"), step([&] { Kept k; return k->hubs.count(x.g) != 0; }(), L"Voice channels people make themselves:", L",vc setup"), step(ConfOn(x.g, "levels"), L"Levels:", L",levels on"), L"", L"`,config welcome` shows how one part is set. `,cmds` shows every command."}));
}
void Prefix(Ctx& x) {
    const std::string mine = "prefix:" + x.p.user; auto good = [&](const std::wstring& v) { return !v.empty() && v.size() < 6 && v.find_first_of(L" /@#<") == std::wstring::npos; };
    if (x.is("self") || x.is("selfremove")) { if (x.is("self") && !good(x.line)) { x.no = L"A prefix has 1 to 5 characters, no spaces, and none of `/ @ # <`."; return x.bad(); } SetConf("users", mine, x.is("self") ? x.line : L""); return x.say(x.is("self") ? L"`" + x.line + L"` works for you now, in every server with this bot. The comma still does too." : L"You have no prefix of your own any more."); }
    if (x.is("remove") || (x.is("view") && !x.line.empty()) || x.is("set")) { if (!x.may('S')) return; if (!x.is("remove") && x.line.empty()) return x.bad(); const std::wstring no = SetField(x.b, x.d, x.p, *FieldOf("prefix"), x.is("remove") ? L"off" : x.line); return x.say(!no.empty() ? no : x.is("remove") ? L"Only the comma works here now." : L"`" + x.line + L"` works here now, next to the comma."); }
    const std::wstring a = x.conf("prefix"), c = Conf("users", mine); x.say(L"Commands start with `,`" + (a.empty() ? L"" : L" or `" + a + L"`") + L" here." + (c.empty() ? L"" : L" For you `" + c + L"` works too."));
}

// ---------------------------------------------------------------- ,autoresponder ,alias ,custom
std::string FindAuto(Ctx& x, const std::wstring& word) { const std::string k = U8(Low(Trim(word))); return x.conf("auto:" + k).empty() ? "" : k; }
void AutoResponder(Ctx& x) {
    const std::string& s = x.sub;
    if (s == "list") return x.list("auto:", L"There are no answers yet.", [](auto& k, auto& v) { return L"`" + W(k) + L"` " + v.substr(0, 100); });
    if (s == "variables") return x.say(kVars);
    if (s == "reset") { for (auto k : {"autoonly:", "autogive:", "autotake:"}) for (auto& y : x.under(k)) x.set(k + y.first, L"", true); return x.clear("auto:", L"No more answers."); }
    if (s == "match") { std::vector<std::wstring> v; const std::wstring low = L" " + Low(x.line) + L" "; for (auto& y : x.under("auto:")) if (low.find(W(y.first)) != std::wstring::npos) v.push_back(L"`" + W(y.first) + L"` " + y.second.substr(0, 100)); return x.say(v.empty() ? L"Nothing answers that." : Lines(v)); }
    if (s == "add" || s == "update" || s == "remove" || s == "raw") {
        std::wstring to = AfterBar(x.line); if (to.empty() && s != "remove" && s != "raw") if (const size_t c = x.line.find(L','); c != std::wstring::npos) { to = Trim(x.line.substr(c + 1)); x.line = Trim(x.line.substr(0, c)); }   // "word, answer", as others have it
        const std::string k = U8(Low(x.line)); const bool had = !x.conf("auto:" + k).empty(); if (k.empty() || ((s == "add" || s == "update") && to.empty())) return x.bad();
        if ((s == "update" || s == "remove" || s == "raw") && !had) return x.say(L"There's no answer to `" + W(k) + L"`.");
        if (s == "raw") return x.say(L"```\n" + x.conf("auto:" + k).substr(0, 1900) + L"\n```");
        if (s == "add" && (k.size() > 100 || x.under("auto:").size() >= 100)) return x.say(L"100 of them at most, each up to 100 characters.");
        std::wstring no; if (s != "remove") Body(to, "", &no); if (!no.empty()) return x.say(no);
        x.set("auto:" + k, s == "remove" ? L"" : to.substr(0, 1500)); if (s == "remove") for (auto y : {"autoonly:", "autogive:", "autotake:"}) x.set(y + k, L"");
        return x.say(s == "remove" ? L"Removed." : L"Whoever says `" + W(k) + L"` gets that answer.");
    }
    // which roles or channels it's for, and roles it gives or takes: "@role | word"
    if (s == "role list" || s == "exclusivelist" || s == "restrict reset") {
        const std::string k = FindAuto(x, x.line); if (k.empty()) return x.say(L"There's no answer to `" + Md(x.line) + L"`."); if (s == "restrict reset") { x.set("autoonly:" + k, L""); return x.say(L"Everyone gets that answer again."); }
        return x.say(s == "role list" ? L"**Gives** " + (x.conf("autogive:" + k).empty() ? L"nothing" : x.conf("autogive:" + k)) + L"\n**Takes** " + (x.conf("autotake:" + k).empty() ? L"nothing" : x.conf("autotake:" + k)) : x.conf("autoonly:" + k).empty() ? L"It's for everyone, everywhere." : L"Only " + x.conf("autoonly:" + k));
    }
    std::wstring shown; const std::string id = x.target(&shown, true); if (id.empty()) return x.bad(); if (x.line.rfind(L"|", 0) == 0) x.line = Trim(x.line.substr(1));
    const std::string k = FindAuto(x, x.line); if (k.empty()) return x.say(L"There's no answer to `" + Md(x.line) + L"`.");
    const bool role = x.in("role"); if (role) { const std::wstring no = RoleNo(x.b, x.p, RoleById(x.p, id)); if (!no.empty()) return x.say(no); if (!SafeRole(x, id)) return; }
    const std::string key = (s == "role add" ? "autogive:" : s == "role remove" ? "autotake:" : "autoonly:") + k; std::wstring now = x.conf(key); const size_t at = now.find(shown); const bool drop = at != std::wstring::npos && s != "restrict add";
    if (drop) now.erase(at, shown.size() + 1); else if (at == std::wstring::npos && s != "restrict remove") now += shown + L" ";
    x.set(key, now); x.say(L"`" + W(k) + L"`: " + (role ? s == "role add" ? L"gives " : L"takes " : L"only ") + (now.empty() ? role ? L"nothing" : L"nobody special: it's for everyone" : now));
}
void Aliases(Ctx& x) {
    const std::string& s = x.sub; const bool custom = x.c.name == L"custom"; const std::string start = custom ? "custom:" : "alias:";
    if (s == "list") return x.list(start, L"There are none yet.", [&](auto& k, auto& v) { return L"`," + W(k) + L"` " + (custom ? v.substr(0, 100) : L"does `," + v + L"`"); });
    if (s == "reset") return x.clear(start, custom ? L"No more commands of your own." : L"No more aliases.");
    std::wstring word = x.word(); if (word.rfind(L",", 0) == 0) word.erase(0, 1); const std::string key = start + U8(word); if (word.empty()) return x.bad();
    if (s == "removeall") { std::wstring to = Canon(word + (x.line.empty() ? L"" : L" " + x.line)); int n = 0; for (auto& y : x.under(start)) if (y.second.rfind(to, 0) == 0 || y.second.rfind(word, 0) == 0) { x.set(start + y.first, L""); n++; } return x.say(L"Removed " + N(n) + L" aliases."); }
    if (s == "add") {
        std::wstring to = x.line; if (to.rfind(L"|", 0) == 0) to = Trim(to.substr(1)); if (to.rfind(L",", 0) == 0) to = Trim(to.substr(1)); BotCmd t; if (to.empty()) return x.bad();
        if (word.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz") != std::wstring::npos || word.size() < 2 || word.size() > 20 || BotParse(L"," + word, &t)) return x.say(L"That's a word of 2 to 20 letters that isn't a command yet.");
        if (!custom && !BotParse(L"," + to, &t)) return x.say(L"There's no such command: `" + Md(to.substr(0, 60)) + L"`"); std::wstring no; if (custom) Body(to, "", &no); if (!no.empty()) return x.say(no);
        if (x.under(start).size() >= 200) return x.say(L"200 of them at most."); x.set(key, to.substr(0, 1900)); return x.say(custom ? L"`," + word + L"` says that now." : L"`," + word + L"` does `," + Md(to) + L"` now.");
    }
    const std::wstring now = x.conf(key); if (now.empty()) return x.say(L"There's no `," + Md(word) + L"`.");
    if (s == "remove") { x.set(key, L""); return x.say(L"Removed."); }
    if (s == "rename") { const std::wstring to = Low(x.line); BotCmd t; if (to.size() < 2 || to.size() > 20 || to.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz") != std::wstring::npos || BotParse(L"," + to, &t)) return x.bad(); x.set(key, L""); x.set(start + U8(to), now); return x.say(L"It's `," + to + L"` now."); }
    if (s == "test") return x.done(Speak(x.b, x.d["channel_id"].s, Words(x.b, x.g, now, Asker(x.d)), ""), L"That's how it looks.");
    x.say(L"`," + word + L"`\n```\n" + now + L"\n```");
}

// ---------------------------------------------------------------- things that sit in a channel, or run by themselves
void Sticky(Ctx& x) {   // ,stickymessage stays at the bottom. ,imgonly: a channel for pictures
    const bool img = x.c.name == L"imgonly"; const std::string start = img ? "img:" : "sticky:", &s = x.sub;
    if (s == "list") return x.list(start, img ? L"No channel is only for pictures." : L"No channel has a sticky message.", [&](auto& k, auto& v) { return L"<#" + W(k) + L">" + (img ? L"" : L" " + v.substr(0, 100)); });
    const std::string ch = x.chan(); if (ch.empty()) return x.bad(); const bool off = s == "remove" || s == "off";
    if (s == "view") return x.say(x.conf(start + ch).empty() ? L"There's none there." : L"```\n" + x.conf(start + ch) + L"\n```");
    if (!img && !off) { if (x.line.empty()) return x.bad(); std::wstring no; Body(x.line, "", &no); if (!no.empty()) return x.say(no); }
    x.set(start + ch, off ? L"" : img ? L"1" : x.line.substr(0, 1900));
    if (!img) { if (const std::string old = ConfId(x.g, "stuck:" + ch); !old.empty()) x.b.Rest("DELETE", "/channels/" + ch + "/messages/" + old, ""); x.set("stuck:" + ch, L""); if (!off) { Kept k; k->sticky_due.insert(x.g + " " + ch); } }
    x.say(off ? L"It's off in <#" + W(ch) + L">." : img ? L"Only pictures, videos and links in <#" + W(ch) + L"> now. Mods can still write." : L"It appears in <#" + W(ch) + L"> in a few seconds, and stays under the newest message.");
}
void Timer(Ctx& x) {   // the same message again and again; one per channel
    if (TrySet(x)) return;
    auto shown = [](auto& k, std::wstring v) { const int64_t every = _wtoi64(Word(v).c_str()); Word(v); return L"<#" + W(k) + L"> every " + Span((double)every) + L": " + v.substr(0, 150); };
    if (x.is("list")) return x.list("timer:", L"There are no timers.", shown);
    const std::string ch = x.chan(); if (ch.empty()) return x.bad(); const std::wstring now = x.conf("timer:" + ch);
    if (x.is("view")) return x.say(now.empty() ? L"There's no timer in <#" + W(ch) + L">." : shown(ch, now));
    if (x.is("remove")) { x.set("timer:" + ch, L""); return x.say(L"No timer in <#" + W(ch) + L"> any more."); }
    const double secs = TakeTime(x.line); if (secs <= 0 || x.line.empty()) return x.bad(); if (secs < 300) return x.say(L"Every 5 minutes is the most often."); std::wstring no; Body(x.line, "", &no); if (!no.empty()) return x.say(no);
    x.set("timer:" + ch, N(secs) + L" " + std::to_wstring(UnixNow() + (int64_t)secs) + L" " + x.line.substr(0, 1900)); x.say(L"<#" + W(ch) + L"> gets that every " + Span(secs) + L". `,timer remove` ends it.");
}
std::wstring Counted(Bot& b, const std::string& g, const std::wstring& what) {   // "Members: 12", or "" when Discord doesn't answer
    std::string out; if (b.Rest("GET", "/guilds/" + g + "?with_counts=true", "", &out) != 200) return L"";
    const J s = ParseJson(out); double n = s["approximate_member_count"].n; const std::wstring kind = Low(what);
    if (kind == L"humans" || kind == L"bots") { double bots = 0; for (auto& m : Members(b, g)) bots += m["user"]["bot"].b; return kind == L"bots" ? L"Bots: " + N(bots) : L"People: " + N(n - bots); }
    if (kind == L"channels" || kind == L"text" || kind == L"voicechannels") { if (b.Rest("GET", "/guilds/" + g + "/channels", "", &out) != 200) return L""; int c = 0; for (auto& y : ParseJson(out).a) c += kind == L"text" ? y["type"].n == 0 : kind == L"voicechannels" ? y["type"].n == 2 : y["type"].n != 4; return (kind == L"text" ? L"Text channels: " : kind == L"voicechannels" ? L"Voice channels: " : L"Channels: ") + N(c); }
    if (kind == L"voice") { Kept k; return L"In voice: " + N((double)std::count_if(k->voice.begin(), k->voice.end(), [&](auto& v) { return v.first.rfind(g + " ", 0) == 0; })); }
    return kind == L"online" ? L"Online: " + N(s["approximate_presence_count"].n) : kind == L"boosts" ? L"Boosts: " + N(s["premium_subscription_count"].n) : kind == L"boostlevel" ? L"Boost level: " + N(s["premium_tier"].n) : kind == L"roles" ? L"Roles: " + N((double)s["roles"].a.size() - 1) : kind == L"emojis" ? L"Emojis: " + N((double)s["emojis"].a.size()) : kind == L"stickers" ? L"Stickers: " + N((double)s["stickers"].a.size()) : L"Members: " + N(n);
}
const wchar_t kCounts[] = L"members,humans,bots,online,voice,boosts,boostlevel,channels,text,voicechannels,roles,emojis,stickers";
void Counter(Ctx& x) {   // a channel nobody can use, with a number as its name
    if (x.is("list")) return x.list("count:", L"There are no counters.", [](auto& k, auto& v) { return L"<#" + W(k) + L"> " + v; });
    if (x.is("options")) return x.say(L"`" + std::wstring(kCounts) + L"`");
    std::string id = TakeChan(x.line), out; std::wstring kind = x.word(); if (kind == L"boosters") kind = L"boosts"; if (id.empty()) id = TakeChan(x.line);
    if (x.is("remove")) { if (id.empty() || x.conf("count:" + id).empty()) return x.say(L"That isn't a counter. `,counter list` shows them."); x.set("count:" + id, L""); const bool own = !x.conf("countown:" + id).empty(); x.set("countown:" + id, L""); return own ? x.done(x.chanrest("DELETE", id), L"Removed.") : x.say(L"It doesn't count any more. The channel stays, because the bot didn't make it."); }   // someone's own channel can have messages in it
    const auto all = Split(kCounts, L','); if (std::find(all.begin(), all.end(), kind) == all.end()) return x.bad();
    if (x.is("set")) { x.line = L"<#" + W(id) + L">"; if ((id = x.chan(nullptr, false)).empty()) return x.bad(); x.set("count:" + id, kind); return x.done(x.chanrest("PATCH", id, "{\"name\":" + Jw(Counted(x.b, x.g, kind)) + "}"), L"<#" + W(id) + L"> counts it from now on, every 10 minutes."); }
    const std::wstring type = Low(x.line); std::vector<Over> v{{x.g, 0, 0, type == L"text" ? kWrite : kConnect}, {x.b.id, 1, kSee | kConnect | kChannels, 0}};
    const int code = x.rest("POST", "/channels", Ob({{"name", Jw(Counted(x.b, x.g, kind))}, {"type", type == L"text" ? "0" : type == L"category" ? "4" : "2"}, {"position", "0"}, {"permission_overwrites", Overs(v)}}), &out); if (code / 100 != 2) return x.say(Why(x.b, x.d, code));
    id = ParseJson(out)["id"].s; x.set("count:" + id, kind); x.set("countown:" + id, L"1"); x.say(L"<#" + W(id) + L"> counts it from now on, every 10 minutes.");
}
void AutoThread(Ctx& x) {   // ,autothread: a thread under each new message. ,publisher: announcements go out by themselves
    const bool pub = x.c.name == L"publisher"; const std::string start = pub ? "pub:" : "athread:"; J ch;
    if (x.is("list")) return x.list(start, L"No channel does that.", [&](auto& k, auto& v) { return L"<#" + W(k) + L">" + (pub ? L"" : L" " + v + L", named `" + (x.conf("athreadn:" + k).empty() ? L"the message" : x.conf("athreadn:" + k)) + L"`"); });
    if (x.is("reset")) return x.clear(start, L"No more threads by themselves.");
    const std::string id = x.chan(&ch, false); if (id.empty()) return x.bad(); const std::wstring it = L"<#" + W(id) + L">";
    if (x.is("remove")) { x.set(start + id, L""); x.set("athreadn:" + id, L""); x.set("athreada:" + id, L""); return x.say(L"It's off in " + it + L"."); }
    if (pub) { if (ch["type"].n != 5) return x.say(L"That works only in an announcement channel."); x.set("pub:" + id, L"1"); return x.say(L"Whatever is posted in " + it + L" goes to the servers that follow it, by itself."); }
    if (x.is("add")) { const std::wstring mode = Low(x.line); if (!mode.empty() && mode != L"all" && mode != L"media" && mode != L"text") return x.bad(); x.set("athread:" + id, mode.empty() ? L"all" : mode); return x.say(L"Each new message in " + it + L" gets a thread."); }
    if (x.conf("athread:" + id).empty()) return x.say(L"Turn it on there first: `,autothread add #channel`");
    if (x.is("name")) { x.set("athreadn:" + id, x.line.substr(0, 90)); return x.say(x.line.empty() ? L"Threads are named after the message again." : L"Threads are named `" + x.line.substr(0, 90) + L"`. `{name}` is who wrote."); }
    const double secs = TakeTime(x.line); const int mins = secs == 3600 ? 60 : secs == 86400 ? 1440 : secs == 259200 ? 4320 : secs == 604800 ? 10080 : 0; if (!mins) { x.no = L"That's `1h`, `1d`, `3d` or `1w`."; return x.bad(); }
    x.set("athreada:" + id, N(mins)); x.say(L"Quiet threads in " + it + L" close after " + Span(secs) + L".");
}

// ---------------------------------------------------------------- ,reaction: reactions by themselves
void Reactions(Ctx& x) {
    const std::string& s = x.sub; const bool prev = x.in("previous"); const std::string start = prev ? "prev:" : "react:", what = prev ? s.substr(9) : s;
    if (s == "apply") {
        std::string at; const std::string id = x.msg(&at); if (id.empty()) return x.bad(); int n = 0, code = 400;
        while (!x.line.empty() && n < 20) { const std::wstring e = TakeEmoji(x.line); if (EmojiKey(e).empty()) break; if ((code = x.chanrest("PUT", at + "/messages/" + id + "/reactions/" + EmojiPath(e) + "/@me")) / 100 != 2) break; n++; }
        return x.say(n ? L"Added " + N(n) + (n == 1 ? L" reaction." : L" reactions.") : code == 400 ? L"Which emojis? Only ones from servers the bot is in work.\n" + Usage(x.c.name, L",", s) : Why(x.b, x.d, code));
    }
    if (x.in("messages")) {
        if (s == "messages list") return x.list("reactch:", L"No channel gets reactions by itself.", [](auto& k, auto& v) { return L"<#" + W(k) + L"> " + v; });
        const std::string id = x.chan(nullptr, false); if (id.empty()) return x.bad(); std::wstring all; for (int i = 0; i < 3 && !x.line.empty(); i++) { const std::wstring e = TakeEmoji(x.line); if (EmojiKey(e).empty()) return x.bad(); all += e + L" "; }
        if (s == "messages set" && all.empty()) return x.bad(); x.set("reactch:" + id, s == "messages set" ? all : L""); return x.say(all.empty() || s != "messages set" ? L"<#" + W(id) + L"> gets no reactions any more." : L"Every message in <#" + W(id) + L"> gets " + all);
    }
    if (x.in("noself")) {
        const std::string k = s.substr(7);
        if (k == "toggle" || k == "bypass") { const std::string key = "noself." + k; const bool on = Low(x.line) == L"on" || (x.line.empty() && !ConfOn(x.g, key)); x.set(key, on ? L"1" : L""); return x.say(k == "toggle" ? on ? L"Nobody can react to their own messages with the watched emojis now." : L"Reacting to yourself is fine again." : on ? L"Staff may react to themselves." : L"Staff may not react to themselves either."); }
        if (k == "exemptlist") return x.list("noselfok:", L"Nobody is exempt.", [](auto&, auto& v) { return v; }); if (k == "emojis") return x.list("noselfe:", L"Every emoji is watched.", [](auto&, auto& v) { return v; });
        if (k == "exempt") { std::wstring shown; const std::string id = x.target(&shown, true); if (id.empty()) return x.bad(); const bool on = x.conf("noselfok:" + id).empty(); x.set("noselfok:" + id, on ? shown : L""); return x.say(shown + (on ? L" is exempt." : L" isn't exempt any more.")); }
        if (k == "emoji") { const std::wstring e = TakeEmoji(x.line); const std::string key = EmojiKey(e); if (key.empty()) return x.bad(); const bool on = x.conf("noselfe:" + key).empty(); x.set("noselfe:" + key, on ? e : L""); return x.say(e + (on ? L" is watched." : L" isn't watched any more.")); }
        if (k == "punishment") { const std::wstring w = Low(x.line); if (w != L"delete" && w != L"warn" && w != L"timeout" && w != L"kick" && w != L"ban" && w != L"jail") return x.bad(); x.set("noself.do", w); return x.say(L"Whoever does it: " + w + L". The reaction is always taken back."); }
        return x.say(L"**On** " + std::wstring(ConfOn(x.g, "noself.toggle") ? L"yes" : L"no") + L"\n**Staff may** " + (ConfOn(x.g, "noself.bypass") ? L"yes" : L"no") + L"\n**What happens** " + (x.conf("noself.do").empty() ? L"the reaction is taken back" : x.conf("noself.do")) + L"\n" + Usage(x.c.name, L",", "noself"));
    }
    if (what == "list") return x.list(start, L"There are none yet.", [](auto& k, auto& v) { return L"`" + W(k) + L"` " + v; });
    if (what == "clear") return x.clear(start, L"No more reactions to words.");
    std::wstring e, word;
    if (what == "add" || what == "remove") {   // "emoji word" or "word emoji"
        if (x.line.empty()) return x.bad(); const std::wstring first = x.line.substr(0, x.line.find_first_of(L" \n")); const size_t sp = x.line.find_last_of(L' ');
        if (!EmojiKey(first).empty()) { e = TakeEmoji(x.line); word = x.line; } else if (sp != std::wstring::npos && !EmojiKey(x.line.substr(sp + 1)).empty()) { e = x.line.substr(sp + 1); word = Trim(x.line.substr(0, sp)); if (!word.empty() && word.back() == L'|') word = Trim(word.substr(0, word.size() - 1)); } else word = x.line;
    } else word = x.line;
    const std::string k = U8(Low(word)); std::wstring now = x.conf(start + k); if (k.empty() || (what == "add" && e.empty())) return x.bad(); if (what != "add" && now.empty()) return x.say(L"Nothing reacts to `" + Md(word) + L"`.");
    if (what == "owner") return x.say(L"`" + W(k) + L"` was made by " + At(ConfId(x.g, (prev ? "prevby:" : "reactby:") + k)) + L".");
    if (what == "removeall" || (what == "remove" && e.empty())) { x.set(start + k, L""); return x.say(L"Nothing reacts to `" + W(k) + L"` any more."); }
    const size_t at = now.find(e); if (what == "add") { if (at == std::wstring::npos) { if (Split(now, L' ').size() > 9) return x.say(L"10 for one word at most."); now += e + L" "; } x.set((prev ? "prevby:" : "reactby:") + k, W(x.p.user)); } else if (at != std::wstring::npos) now.erase(at, e.size() + 1);
    x.set(start + k, now); x.say(what == "add" ? (prev ? L"Whoever says `" + W(k) + L"` puts " + e + L" on the message before." : L"Whoever says `" + W(k) + L"` gets " + e) : L"Removed.");
}

// ---------------------------------------------------------------- ,starboard, ,clownboard: messages with enough of one reaction, in a channel. board:<emoji> = {ch, need, show, ...}
std::string BoardSet(const std::string& g, const std::string& key, const char* what, const std::string& value) {   // value: JSON
    const J j = ParseJson(U8(Conf(g, "board:" + key))); std::map<std::string, std::string> v; for (auto& kv : j.o) v[kv.first] = Dump(kv.second); v[what] = value;
    std::string o; for (auto& kv : v) o += (o.empty() ? "" : ",") + Js(kv.first) + ":" + kv.second; SetConf(g, "board:" + key, W("{" + o + "}")); return key;
}
std::wstring BoardLine(const J& j) { return W(j["show"].s) + L" <#" + W(j["ch"].s) + L"> from **" + N(j["need"].n) + L"**" + (j["off"].b ? L" \u00b7 locked" : L"") + (j["self"].b ? L" \u00b7 own ones count" : L"") + (j["nojump"].b ? L" \u00b7 no link" : L"") + (j["nofiles"].b ? L" \u00b7 no pictures" : L"") + (j["time"].b ? L" \u00b7 with the time" : L""); }
void Board(Ctx& x) {
    const bool clown = x.in("clown"); const std::string s = clown ? x.sub.substr(6) : x.sub, main = clown ? "boardmain:clown" : "boardmain:star";
    std::wstring face = x.conf(main); if (face.empty()) face = clown ? L"\U0001F921" : L"\u2b50"; std::string key = EmojiKey(face);
    if (s == "variables") return x.say(L"In `,starboard message`: `{emoji}` `{number}` `{channel}` `{user}` `{link}`"); if (s == "list" || s == "config") return x.list("board:", L"There's no board yet. `,starboard set #channel` makes one.", [](auto&, auto& v) { return BoardLine(ParseJson(U8(v))); });
    if (s == "ignored") return x.list("nostar:", L"Nobody is ignored.", [](auto&, auto& v) { return v; });
    if (s == "ignore" || s == "unignore") { std::wstring shown; const std::string id = x.target(&shown, true); if (id.empty()) return x.bad(); const bool on = s == "ignore" && x.conf("nostar:" + id).empty(); x.set("nostar:" + id, on ? shown : L""); return x.say(shown + (on ? L" isn't shown on boards any more." : L" is shown again.")); }
    if (s == "message") { const std::wstring w = Low(x.line); if (w.empty() || w == L"view") return x.say(L"`" + (x.conf("board.text").empty() ? L"{emoji} **{number}** {channel}" : x.conf("board.text")) + L"`"); x.set("board.text", w == L"reset" ? L"" : x.line.substr(0, 500)); return x.say(L"The text over each board message is set."); }
    std::string ch = TakeChan(x.line); std::wstring rest, first = x.line.substr(0, x.line.find(L' ')); if (s != "emoji" && !EmojiKey(first).empty() && (first.find_first_not_of(L"0123456789") != std::wstring::npos)) { face = TakeEmoji(x.line); key = EmojiKey(face); }
    if (ch.empty()) ch = TakeChan(x.line); rest = x.line; if (!ch.empty()) { x.line = L"<#" + W(ch) + L">"; if ((ch = x.chan(nullptr, false)).empty()) return x.bad(); } const std::wstring now = x.conf("board:" + key);
    if (s == "set" || s == "add" || s == "move") {
        if (ch.empty() || (s == "add" && face.empty())) return x.bad(); const int need = std::clamp(_wtoi(rest.c_str()), 0, 100); if (s == "move" && now.empty()) return x.say(L"There's no board for " + face + L".");
        BoardSet(x.g, key, "ch", Js(ch)); BoardSet(x.g, key, "show", Jw(face)); if (need || now.empty()) BoardSet(x.g, key, "need", std::to_string(need ? need : 3)); return x.say(BoardLine(ParseJson(U8(x.conf("board:" + key)))));
    }
    if (s == "emoji") { const std::wstring e = TakeEmoji(x.line); if (EmojiKey(e).empty()) return x.bad(); x.set(main, e); if (!now.empty()) { x.set("board:" + key, L""); x.set("board:" + EmojiKey(e), now); BoardSet(x.g, EmojiKey(e), "show", Jw(e)); } return x.say(e + L" is the reaction for it now."); }
    if (now.empty()) return x.say(L"There's no board for " + face + L" yet. `,starboard " + (clown ? L"clown " : L"") + L"set #channel` makes one.");
    if (s == "remove" || s == "reset") { x.set("board:" + key, L""); return x.say(L"The board for " + face + L" is gone. What's in its channel stays."); }
    if (s == "lock" || s == "unlock") { BoardSet(x.g, key, "off", s == "lock" ? "true" : "false"); return x.say(s == "lock" ? L"Nothing new goes on the board." : L"The board is open again."); }
    if (s == "threshold") { const int n = _wtoi(rest.c_str()); if (n < 1 || n > 100) return x.bad(); BoardSet(x.g, key, "need", std::to_string(n)); return x.say(L"It takes " + N(n) + L" " + face + L" now."); }
    if (s == "color") { const long c = Colour(Trim(rest)); if (c < 0) { x.no = L"A colour looks like `#ff8800`."; return x.bad(); } BoardSet(x.g, key, "color", std::to_string(c)); return x.say(L"The colour is set."); }
    const char* k = s == "selfstar" ? "self" : s == "jumpurl" ? "nojump" : s == "timestamp" ? "time" : "nofiles"; const J j = ParseJson(U8(now)); const bool flip = s == "jumpurl" || s == "attachments"; const std::wstring w = Low(Trim(rest)); const bool was = j[k].b != flip, on = w == L"on" ? true : w == L"off" ? false : !was;
    BoardSet(x.g, key, k, (on != flip) ? "true" : "false"); x.say(BoardLine(ParseJson(U8(x.conf("board:" + key)))));
}
void Star(Bot& b, const J& d) {   // someone reacted, or took it back
    const std::string &g = d["guild_id"].s, &ch = d["channel_id"].s, &id = d["message_id"].s, key = EmojiKey(d["emoji"]); std::string out; const J x = ParseJson(U8(Conf(g, "board:" + key))); const std::string board = x["ch"].s;
    if (board.empty() || ch == board || x["off"].b || !Conf(g, "nostar:" + ch).empty() || b.Rest("GET", "/channels/" + ch + "/messages/" + id, "", &out) != 200) return;
    const J m = ParseJson(out); int n = 0; for (auto& r : m["reactions"].a) if (EmojiKey(r["emoji"]) == key) n = (int)r["count"].n;
    const std::string author = m["author"]["id"].s, old = ConfId(g, "star:" + id + key); if (!Conf(g, "nostar:" + author).empty()) return;
    if (!x["self"].b && n && b.Rest("GET", "/channels/" + ch + "/messages/" + id + "/reactions/" + EmojiPath(W(x["show"].s)) + "?limit=100", "", &out) == 200) for (auto& u : ParseJson(out).a) if (u["id"].s == author) n--;
    if (old.empty()) {
        if (n < (int)x["need"].n || b.Rest("GET", "/channels/" + ch, "", &out) != 200) return;
        for (auto& o : ReadOvers(ParseJson(out))) if (o.id == g && o.deny & kSee) return;   // a channel not everyone sees stays that way
    }
    const std::wstring link = L"https://discord.com/channels/" + W(g + "/" + ch + "/" + id); Embed e; e.author = W(m["author"]["username"].s); e.desc = W(m["content"].s) + (x["nojump"].b ? L"" : L"\n\n[Go to the message](" + link + L")"); if (!x["nofiles"].b) for (auto& a : m["attachments"].a) if (e.image.empty() && a["content_type"].s.rfind("image/", 0) == 0) e.image = W(a["url"].s);
    std::string em = EmbedJson(e); if (em == "{}") em = "{\"description\":\"\\u200b\"}"; em.insert(em.size() - 1, (x["color"].t == J::Num ? ",\"color\":" + std::to_string((int)x["color"].n) : "") + (x["time"].b ? ",\"timestamp\":" + Js(Iso(MadeAt(id))) : ""));
    std::wstring head = Conf(g, "board.text"); if (head.empty()) head = L"{emoji} **{number}** {channel}"; head = Words(b, g, head, m["author"], {{L"{emoji}", W(x["show"].s)}, {L"{number}", N(n)}, {L"{channel}", L"<#" + W(ch) + L">"}, {L"{link}", link}});
    const std::string body = "{\"content\":" + Jw(head) + ",\"embeds\":[" + em + "],\"allowed_mentions\":{\"parse\":[]}}", at = "star:" + id + key;
    if (!old.empty()) { b.Rest("PATCH", "/channels/" + board + "/messages/" + old, body); return; }
    SetConf(g, at, L"0");   // two at once: the second finds this one
    SetConf(g, at, b.Rest("POST", "/channels/" + board + "/messages", body, &out) == 200 ? W(ParseJson(out)["id"].s) : L""); Keep(g, "star:", 300);
}

// ---------------------------------------------------------------- roles people pick: buttons, a menu, reactions
int Rework(Bot& b, const std::string& ch, const std::string& id, const std::function<bool(J&)>& f, std::wstring* no) {   // changes the buttons under one of the bot's own messages. f: gets its rows, false: leave it
    std::string out; const int code = b.Rest("GET", "/channels/" + ch + "/messages/" + id, "", &out); if (code != 200) { *no = L"That message isn't there."; return code; }
    J m = ParseJson(out), rows; rows.t = J::Arr; if (m["author"]["id"].s != b.id) { *no = L"Discord lets the bot put buttons only under its own messages. `,embed post` or `,botmsg` makes one."; return 0; }
    for (auto& c : m["components"].a) rows.a.push_back(c); if (!f(rows)) return 0;
    return b.Rest("PATCH", "/channels/" + ch + "/messages/" + id, "{\"components\":" + Dump(rows) + "}");
}
J Obj(std::initializer_list<std::pair<const char*, std::string>> kv) { return ParseJson(Ob(kv)); }
void RolePanel(Ctx& x) {   // ,buttonrole and its menus
    const std::string& s = x.sub; std::string at, id; const bool menu = x.in("dropdown");
    if (s == "list" || s == "dropdown list") return x.list(menu ? "rmenu:" : "rbtn:", L"There are none yet.", [&](auto& k, auto& v) { return L"https://discord.com/channels/" + W(x.g) + L"/" + v + L"/" + W(k); });
    if (s == "reset") { std::wstring no; for (auto& y : x.under("rbtn:")) Rework(x.b, U8(y.second), y.first, [](J& r) { for (auto& row : r.a) std::erase_if(row.a, [](auto&) { return false; }); std::erase_if(r.a, [](const J& row) { return std::any_of(row["components"].a.begin(), row["components"].a.end(), [](auto& c) { return c["custom_id"].s.rfind("rr ", 0) == 0; }); }); return true; }, &no); return x.clear("rbtn:", L"The role buttons are gone."); }
    if (s == "panel" || s == "dropdown create") {   // a new message with a button, or one menu, for each role
        std::wstring title = x.line; std::vector<std::wstring> names; std::wstring rest = AfterBar(title); std::replace(rest.begin(), rest.end(), L'|', L','); names = Split(rest, L',');
        if (title.empty() || names.empty() || names.size() > 20) return x.say(L"`," + x.c.name + (menu ? L" dropdown create" : L"") + L" Pick your colours | Red | Blue | Green` posts a panel for those roles (20 at most).");
        std::vector<std::string> ids; std::string rows, row; int n = 0;
        for (auto& nm : names) { x.line = nm; const std::string r = x.role(); if (r.empty()) return x.say(Md(nm) + L": " + (x.no.empty() ? L"there's no such role here." : x.no)); if (!SafeRole(x, r)) return; if (!Has(ids, r)) ids.push_back(r); }
        if (menu) { std::vector<std::string> o; for (auto& r : ids) o.push_back(Ob({{"label", Jw(W(RoleById(x.p, r)["name"].s).substr(0, 100))}, {"value", Js(r)}})); rows = Row(Ob({{"type", "3"}, {"custom_id", "\"rm pick\""}, {"placeholder", "\"Pick your roles\""}, {"min_values", "0"}, {"max_values", std::to_string(o.size())}, {"options", Ar(o)}})); }
        else { for (auto& r : ids) { row += (row.empty() ? "" : ",") + Ob({{"type", "2"}, {"style", "2"}, {"label", Jw(W(RoleById(x.p, r)["name"].s).substr(0, 80))}, {"custom_id", Js("rr " + r)}}); if (++n % 5 == 0) { rows += (rows.empty() ? "" : ",") + Row(row); row.clear(); } } if (!row.empty()) rows += (rows.empty() ? "" : ",") + Row(row); }
        Panel q; q.title = title; q.parts = {menu ? L"Pick the roles you want. Leave one out to lose it." : L"Press a button to get the role. Press it again to lose it."}; q.rows = rows; q.under = true; std::string out;
        const int code = x.b.Rest("POST", "/channels/" + x.d["channel_id"].s + "/messages", PanelMsg(x.b, q) + "}", &out); if (code != 200) return x.say(Why(x.b, x.d, code));
        x.set((menu ? "rmenu:" : "rbtn:") + ParseJson(out)["id"].s, W(x.d["channel_id"].s)); if (Slash(x.d)) x.say(L"It's up."); else x.chanrest("DELETE", x.d["channel_id"].s + "/messages/" + x.d["id"].s); return;
    }
    if ((id = x.msg(&at)).empty()) return x.bad(); int code;
    if (s == "removeall") { code = Rework(x.b, at, id, [](J& r) { std::erase_if(r.a, [](const J& row) { return row["type"].n == 1 && std::any_of(row["components"].a.begin(), row["components"].a.end(), [](auto& c) { return c["custom_id"].s.rfind("rr ", 0) == 0; }); }); return true; }, &x.no); if (code == 200) x.set("rbtn:" + id, L""); return x.no.empty() ? x.done(code, L"The role buttons under that message are gone.") : x.bad(); }
    if (s == "remove") {
        const int64_t n = x.number(1, 25); if (n < 0) return x.bad(); bool hit = false;
        code = Rework(x.b, at, id, [&](J& r) { int64_t i = 0; for (auto& row : r.a) for (auto& kv : row.o) if (kv.first == "components") for (size_t c = 0; c < kv.second.a.size(); c++) if (kv.second.a[c]["custom_id"].s.rfind("rr ", 0) == 0 && ++i == n) { kv.second.a.erase(kv.second.a.begin() + c); hit = true; break; } std::erase_if(r.a, [](const J& row) { return row["type"].n == 1 && row["components"].a.empty(); }); return hit; }, &x.no);
        return !x.no.empty() ? x.bad() : hit ? x.done(code, L"That button is gone.") : x.say(L"There's no role button with that number.");
    }
    const std::string r = x.role(s != "dropdown remove"); if (r.empty()) return x.bad(); if (s != "dropdown remove" && !SafeRole(x, r)) return;
    if (menu) {
        code = Rework(x.b, at, id, [&](J& rows) { for (auto& row : rows.a) for (auto& kv : row.o) if (kv.first == "components") for (auto& c : kv.second.a) if (c["custom_id"].s == "rm pick") for (auto& o : c.o) if (o.first == "options") {
            std::erase_if(o.second.a, [&](const J& y) { return y["value"].s == r; }); if (s == "dropdown add" && o.second.a.size() < 25) o.second.a.push_back(Obj({{"label", Jw(W(RoleById(x.p, r)["name"].s).substr(0, 100))}, {"value", Js(r)}})); if (o.second.a.empty()) return false; const double n = (double)o.second.a.size(); for (auto& q : c.o) if (q.first == "max_values") q.second.n = n; return true; } return false; }, &x.no);
        return !x.no.empty() ? x.bad() : code ? x.done(code, s == "dropdown add" ? L"It's in the menu." : L"It's out of the menu.") : x.say(L"That message has no role menu, or this was its last role. Delete the message to remove it.");
    }
    std::wstring style = L"grey", label, face; if (x.line.rfind(L"|", 0) == 0) x.line = Trim(x.line.substr(1));   // "blue 😀 A label", all optional
    for (int i = 0; i < 2 && !x.line.empty(); i++) { const std::wstring w = Low(x.line.substr(0, x.line.find(L' '))); if (w == L"blue" || w == L"blurple" || w == L"green" || w == L"red" || w == L"grey" || w == L"gray") { style = w; x.word(); } else if (!EmojiKey(w).empty()) face = TakeEmoji(x.line); }
    label = x.line.empty() && face.empty() ? W(RoleById(x.p, r)["name"].s) : x.line; const std::string em = face.empty() ? "" : face[0] == L'<' ? "{\"id\":" + Js(EmojiKey(face)) + "}" : "{\"name\":" + Jw(face) + "}";
    code = Rework(x.b, at, id, [&](J& rows) { const J button = Obj({{"type", "2"}, {"style", style[0] == L'b' ? "1" : style == L"green" ? "3" : style == L"red" ? "4" : "2"}, {"label", label.empty() ? "" : Jw(label.substr(0, 80))}, {"emoji", em}, {"custom_id", Js("rr " + r)}});
        if (Dump(rows).find("\"rr " + r + "\"") != std::string::npos) { x.no = L"That role has a button under that message already."; return false; }
        for (auto& row : rows.a) if (row["type"].n == 1 && row["components"].a.size() < 5 && !row["components"].a.empty() && row["components"].a[0]["type"].n == 2) { for (auto& kv : row.o) if (kv.first == "components") kv.second.a.push_back(button); return true; }
        if (rows.a.size() >= 5) { x.no = L"There's no room for more buttons under that message."; return false; } rows.a.push_back(ParseJson(Row(Dump(button)))); return true; }, &x.no);
    if (!x.no.empty()) return x.bad(); if (code == 200) x.set("rbtn:" + id, W(at)); x.say(code == 200 ? L"The button is there." : code == 400 ? L"Discord didn't take it. Does that role have a button there already?" : Why(x.b, x.d, code));
}
const wchar_t* const kDigits[] = {L"1\uFE0F\u20E3", L"2\uFE0F\u20E3", L"3\uFE0F\u20E3", L"4\uFE0F\u20E3", L"5\uFE0F\u20E3", L"6\uFE0F\u20E3", L"7\uFE0F\u20E3", L"8\uFE0F\u20E3", L"9\uFE0F\u20E3", L"\U0001F51F"};   // what a role gets until someone types another emoji for it
std::wstring ReactLines(const Kinds& all) { std::wstring o; for (auto& k : all) o += (o.empty() ? L"" : L"\n") + k.first + L" <@&" + k.second + L">"; return o; }
std::string ReactPanel(const Bot& b, const DeskDraft& x, const std::string& open = "") {   // ,reactionrole setup
    std::vector<std::string> ids; for (auto& k : x.kinds) ids.push_back(U8(k.second));
    Panel p; p.title = L"Reaction roles";
    p.parts = {L"**Title** " + Md(x.title) + L"\n**Message** " + (x.text.empty() ? std::wstring(L"`none`") : x.text) + L"\n**Channel** <#" + W(x.channel) + L">", L"**Roles** " + (ids.empty() ? std::wstring(L"`none yet`") : L"\n" + ReactLines(x.kinds))};
    p.rows = Row(Opens("rs", "channel", "Channel", open) + "," + Opens("rs", "roles", "Roles", open, ids.empty()) + "," + Button(2, "Text and emojis", "rs write")) + "," + Row(Ready("Post it", "rs post", !ids.empty()) + "," + Button(4, "Cancel", "rs cancel"));
    const std::string menu = open == "channel" ? Menu(8, "rs set channel", "Where the message goes", 1, 1, {x.channel}) : open == "roles" ? Menu(6, "rs set roles", "Pick up to 10 roles", 1, 10, ids) : "";
    if (!menu.empty()) p.rows += "," + menu;
    p.foot = L"`?` Whoever reacts gets the role, and loses it by taking the reaction back.";
    return PanelMsg(b, p);
}
bool ReactMake(Bot& b, const J& d, const DeskDraft& x, const Place& p, std::wstring* said) {   // said: what to tell them
    const std::string at = "/channels/" + x.channel; std::string out; auto no = [&](const std::wstring& t) { *said = t; return false; };
    if (b.Rest("GET", at, "", &out) != 200 || ParseJson(out)["guild_id"].s != p.id) return no(L"The bot can't see that channel. Let it in there, then try again.");
    Panel q; q.title = x.title; q.parts = {x.text, ReactLines(x.kinds)}; q.foot = W(p.g["name"].s);
    int code = b.Rest("POST", at + "/messages", PanelMsg(b, q) + "}", &out); if (code != 200) return no(Why(b, d, code));
    const std::string id = ParseJson(out)["id"].s, key = "rx:" + id + ":";
    for (auto& k : x.kinds) SetConf(p.id, key + EmojiKey(k.first), k.second + L" " + W(x.channel) + L" " + k.first);   // before the reactions: someone may be quick
    for (auto& k : x.kinds) if ((code = b.Patient("PUT", at + "/messages/" + id + "/reactions/" + EmojiPath(k.first) + "/@me")) / 100 != 2) {   // all or nothing
        for (auto& y : Under(p.id, key)) SetConf(p.id, key + y.first, L"");
        b.Patient("DELETE", at + "/messages/" + id); return no(code == 400 ? L"The bot can't use " + k.first + L". It has to be a normal emoji, or one from a server it's in." : Why(b, d, code));
    }
    *said = L"It's up in <#" + W(x.channel) + L">. `,reactionrole list` shows every reaction role."; return true;
}
void ReactPress(Bot& b, const J& d, const std::vector<std::string>& w, const Place& p) {   // w: rs, then write, text, post, cancel, or menu / set and which one
    const std::string id = d["message"]["id"].s, &what = w[1], menu = w.size() > 2 ? w[2] : "", set = what == "set" ? menu : ""; DeskDraft x; std::wstring no;
    if (!Take(&Store::react_drafts, id, &x)) return Whisper(b, d, kRunOut);
    if (what == "write") {   // only a pop-up can take text
        std::wstring roles; for (auto& k : x.kinds) roles += (roles.empty() ? L"" : L"\n") + k.first + L" " + W(RoleById(p, U8(k.second))["name"].s);
        Draft(&Store::react_drafts, id, x);
        return Prompt(b, d, "rs text", "Reaction roles", {Ask("Title", "", TextBox("title", false, 200, true, U8(x.title))), Ask("Message", "Shown above the roles. Can be empty", TextBox("text", true, 2000, false, U8(x.text))),
                                                          Ask("Roles, one per line (up to 10)", "The emoji, a space, then the role's name", TextBox("roles", true, 2000, false, U8(roles.substr(0, 2000))))});
    }
    Back(b, d, 6);   // what comes now can take longer than the 3 seconds Discord waits
    if (what == "cancel") return Gone(b, d);
    if (what == "post" && !x.kinds.empty()) { if (ReactMake(b, d, x, p, &no)) Gone(b, d); else Draft(&Store::react_drafts, id, x); return Whisper2(b, d, no); }
    if (set == "channel" && !First(d).empty()) x.channel = First(d);
    if (set == "roles" || what == "text") {
        Kinds v; const Kinds& old = x.kinds; auto had = [&](const std::wstring& r) { return std::any_of(old.begin(), old.end(), [&](auto& k) { return k.second == r; }); }; auto used = [&](const std::wstring& e) { return std::any_of(v.begin(), v.end(), [&](auto& k) { return EmojiKey(k.first) == EmojiKey(e); }); };
        if (what == "text") {
            x.title = Trim(W(Filled(d, "title")["value"].s)); x.text = Trim(W(Filled(d, "text")["value"].s)); if (x.title.empty()) x.title = L"Reaction roles";
            for (auto& l : Split(W(Filled(d, "roles")["value"].s), L'\n')) {
                std::wstring name = l, r; const std::wstring e = TakeEmoji(name); if (name.rfind(L"@", 0) == 0) name.erase(0, 1);
                if (EmojiKey(e).empty() || name.empty()) { no = L"`" + Md(l.substr(0, 100)) + L"` isn't an emoji and then a role."; break; }
                for (auto& k : old) if (r.empty() && W(RoleById(p, U8(k.second))["name"].s) == name) r = k.second;   // that one, also when another role has the same name
                if (r.empty()) r = W(FindRole(p, name, &no)); if (no.empty() && r.empty()) no = L"There's no role called `" + Md(name.substr(0, 100)) + L"` here.";
                if (no.empty() && (used(e) || std::any_of(v.begin(), v.end(), [&](auto& k) { return k.second == r; }))) no = L"Each emoji and each role can be there only once."; if (!no.empty()) break;
                v.push_back({e, r});
            }
        } else {
            const auto want = Strs(d["data"]["values"]); for (auto& k : old) if (Has(want, U8(k.second))) v.push_back(k);   // these keep their emoji
            for (auto& r : want) if (!had(W(r)) && v.size() < 10) for (auto e : kDigits) if (!used(e)) { v.push_back({e, W(r)}); break; }
        }
        if (no.empty() && v.size() > 10) no = L"10 roles at most.";
        for (auto& k : v) if (no.empty() && !had(k.second)) { const J& r = RoleById(p, U8(k.second)); no = RoleNo(b, p, r); if (no.empty() && strtoull(r["permissions"].s.c_str(), nullptr, 10) & kModRights) no = L"It has mod rights, so nobody should get it by themselves."; if (!no.empty()) no = L"**" + Md(W(r["name"].s)) + L"**: " + no; }
        if (no.empty()) x.kinds = v; else no += L"\nThe roles from before are still there.";
    }
    Draft(&Store::react_drafts, id, x); Show(b, d, ReactPanel(b, x, what == "menu" ? menu : "")); if (!no.empty()) Whisper2(b, d, no);
}
void ReactionRole(Ctx& x) {   // rx:<message>:<emoji> = "role channel"
    if (TrySet(x)) return;
    if (x.is("setup")) { DeskDraft y; y.channel = x.d["channel_id"].s; y.title = L"Pick your roles"; y.text = L"React to get a role. Take your reaction back to lose it."; return Draft(&Store::react_drafts, Show(x.b, x.d, ReactPanel(x.b, y)), y); }
    if (x.is("list")) return x.list("rx:", L"There are no reaction roles.", [&](auto& k, std::wstring v) { const std::wstring role = Word(v), ch = Word(v); return v + L" gives <@&" + role + L"> on https://discord.com/channels/" + W(x.g) + L"/" + ch + L"/" + W(k.substr(0, k.find(':'))); });
    if (x.is("reset")) return x.clear("rx:", L"No more reaction roles.");
    std::string at; const std::string id = x.msg(&at); if (id.empty()) return x.bad();
    if (x.is("removeall")) return x.clear("rx:" + id + ":", L"No more reaction roles on that message.");
    if (x.line.empty()) return x.bad(); const std::wstring e = TakeEmoji(x.line); const std::string key = "rx:" + id + ":" + EmojiKey(e); if (EmojiKey(e).empty()) return x.bad();
    if (x.is("remove")) { const bool had = !x.conf(key).empty(); x.set(key, L""); x.chanrest("DELETE", at + "/messages/" + id + "/reactions/" + EmojiPath(e) + "/@me"); return x.say(had ? L"Removed." : L"That reaction gives no role there."); }
    const std::string r = x.role(); if (r.empty()) return x.bad(); if (!SafeRole(x, r)) return;
    const int code = x.chanrest("PUT", at + "/messages/" + id + "/reactions/" + EmojiPath(e) + "/@me"); if (code / 100 != 2) return x.say(code == 400 ? L"The bot can't use that emoji. It has to be from a server it's in." : Why(x.b, x.d, code));
    x.set(key, W(r) + L" " + W(at) + L" " + e); x.say(L"Whoever reacts with " + e + L" gets <@&" + W(r) + L">.");
}

// ---------------------------------------------------------------- pictures, emojis, stickers, sounds
std::string Base64(const std::string& raw) {
    DWORD n = 0; CryptBinaryToStringA((const BYTE*)raw.data(), (DWORD)raw.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &n);
    std::string text(n, '\0'); CryptBinaryToStringA((const BYTE*)raw.data(), (DWORD)raw.size(), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, text.data(), &n); text.resize(n); return text;
}
const char* KindOf(const std::string& raw) { return raw.rfind("\x89PNG", 0) == 0 ? "png" : raw.rfind("GIF8", 0) == 0 ? "gif" : raw.rfind("\xFF\xD8", 0) == 0 ? "jpeg" : raw.size() > 12 && !raw.compare(8, 4, "WEBP") ? "webp" : ""; }
std::string RawPicture(Bot& b, const std::string& from, size_t most, std::wstring* no) {   // only from Discord: a message can't send this PC to other addresses
    std::string raw; if (from.empty() || !OnDiscord(from)) { *no = L"Attach a picture to it. A link works only when it's from Discord."; return ""; }
    if (b.Web(from, &raw) != 200) { *no = L"Couldn't get the picture from Discord. Try again."; return ""; }
    if (!*KindOf(raw) || raw.size() > most) { *no = !*KindOf(raw) ? L"That isn't a PNG, JPG, GIF or WebP." : L"That's too big: " + N(most / 1024.0) + L" KB at most."; return ""; }
    return raw;
}
std::string Picture(Bot& b, const std::string& from, size_t most, std::wstring* no) { const std::string raw = RawPicture(b, from, most, no); return raw.empty() ? "" : "data:image/" + std::string(KindOf(raw)) + ";base64," + Base64(raw); }   // as the data: text Discord takes
struct Face { std::string id; std::wstring name; bool moves = false; std::string url() const { return "https://cdn.discordapp.com/emojis/" + id + (moves ? ".gif" : ".png"); } };
std::vector<Face> Faces(std::wstring& s) {   // every <:name:123> in s, which loses them
    std::vector<Face> v;
    for (size_t a = 0; (a = s.find(L'<', a)) != std::wstring::npos;) {
        const size_t e = s.find(L'>', a), one = s.find(L':', a), two = e == std::wstring::npos ? e : s.rfind(L':', e); const std::string id = two == std::wstring::npos || one >= two || e < two ? "" : U8(s.substr(two + 1, e - two - 1));
        if (!IsId(id) || one > a + 2) { a++; continue; } v.push_back({id, s.substr(one + 1, two - one - 1), s[a + 1] == L'a'}); s.erase(a, e - a + 1);
    }
    s = Trim(s); return v;
}
std::wstring PlainName(const std::wstring& t) { std::wstring o; for (wchar_t c : t) if (iswalnum(c) && c < 128) o += c; else if (c == L'_' || c == L' ' || c == L'-') o += L'_'; return o.substr(0, 32); }
std::string Zip(const std::vector<std::pair<std::string, std::string>>& files) {   // names and bytes, not made smaller: pictures are already
    auto le = [](uint32_t v, int n) { std::string s; for (int i = 0; i < n; i++) s += (char)(v >> (8 * i)); return s; }; static const auto table = [] { std::vector<uint32_t> t(256); for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; } return t; }();
    std::string o, dir; for (auto& f : files) { uint32_t c = ~0u; for (unsigned char ch : f.second) c = table[(c ^ ch) & 255] ^ (c >> 8); c = ~c; const uint32_t at = (uint32_t)o.size(), n = (uint32_t)f.second.size(); const std::string head = le(20, 2) + le(0x800, 2) + le(0, 2) + le(0, 2) + le(0x21, 2) + le(c, 4) + le(n, 4) + le(n, 4) + le((uint32_t)f.first.size(), 2) + le(0, 2); o += "PK\3\4" + head + f.first + f.second; dir += "PK\1\2" + le(20, 2) + head + le(0, 2) + le(0, 2) + le(0, 2) + le(0, 4) + le(at, 4) + f.first; }
    return o + dir + "PK\5\6" + le(0, 4) + le((uint32_t)files.size(), 2) + le((uint32_t)files.size(), 2) + le((uint32_t)dir.size(), 4) + le((uint32_t)o.size(), 4) + le(0, 2);
}
void Extract(Ctx& x, const char* what) {
    std::string out; x.rest("GET", std::string("/") + what, "", &out); std::vector<std::pair<std::string, std::string>> files; size_t all = 0; const bool st = what[0] == 's';
    for (auto& e : ParseJson(out).a) { const int f = (int)e["format_type"].n; if (st && f == 3) continue; std::string raw; const std::string ext = st ? f == 4 ? ".gif" : ".png" : e["animated"].b ? ".gif" : ".png"; if (x.b.Web(st ? "https://" + std::string(f == 4 ? "media.discordapp.net" : "cdn.discordapp.com") + "/stickers/" + e["id"].s + ext : "https://cdn.discordapp.com/emojis/" + e["id"].s + ext, &raw) != 200) continue; if ((all += raw.size()) > (9u << 20)) break; files.push_back({U8(PlainName(W(e["name"].s))) + "-" + std::to_string(files.size() + 1) + ext, raw}); }
    if (files.empty()) return x.say(L"This server has none."); SendText(x.b, x.d["channel_id"].s, std::string(what) + ".zip", Zip(files), N((double)files.size()) + L" " + W(what), "application/zip"); if (Slash(x.d)) x.say(L"Here they are.");
}
void Emoji(Ctx& x) {
    const std::string& s = x.sub; std::string out; if (s == "extract") return x.may('E') ? Extract(x, "emojis") : void();
    if (s == "list") { x.rest("GET", "/emojis", "", &out); std::wstring t; int n = 0; for (auto& e : ParseJson(out).a) { n++; if (t.size() < 3500) t += (e["animated"].b ? L"<a:" : L"<:") + W(e["name"].s) + L":" + W(e["id"].s) + L"> "; } return x.say(N(n) + L" emojis\n" + t); }
    if (s == "stats") { std::vector<std::pair<int, std::wstring>> v; for (auto& y : x.under("emo:")) { std::wstring t = y.second; const int n = _wtoi(Word(t).c_str()); v.push_back({n, t}); } std::sort(v.rbegin(), v.rend()); std::vector<std::wstring> o; for (size_t i = 0; i < v.size() && i < 10; i++) o.push_back(v[i].second + L" " + N(v[i].first)); return x.say(o.empty() ? L"No emoji was used since the bot counts them." : Lines(o)); }
    std::vector<Face> f = Faces(x.line); std::string at; if (x.line.rfind(L"|", 0) == 0) x.line = Trim(x.line.substr(1)); std::erase(x.line, L'|');
    if (s == "info" || s == "steal" || (s == "big" && f.empty())) {   // from a message: the one given, or the newest with one in it
        if (f.empty()) { std::string id = x.line.find(L'/') == std::wstring::npos && !IsId(U8(x.line)) && x.d["message_reference"]["message_id"].s.empty() ? "" : x.msg(&at); const std::string ch = at.empty() ? x.d["channel_id"].s : at; x.no.clear(); if (x.b.Rest("GET", "/channels/" + ch + "/messages" + (id.empty() ? "?limit=50" : "/" + id), "", &out) == 200) { const J j = ParseJson(out); if (!id.empty()) { std::wstring t = W(j["content"].s); f = Faces(t); } for (auto& m : j.a) if (f.empty() && m["id"].s != x.d["id"].s) { std::wstring t = W(m["content"].s); f = Faces(t); } } }
        if (f.empty()) return x.say(L"There's no emoji of a server in the newest messages here."); if (s != "steal") { std::vector<std::wstring> v; for (auto& e : f) v.push_back(L"**:" + e.name + L":** `" + W(e.id) + L"` made " + Ago(MadeAt(e.id)) + L"\n" + W(e.url()) + L"?size=256"); return x.say(Lines(v, 5)); }
    }
    if (s == "big") return Speak(x.b, x.d["channel_id"].s, W(f[0].url()) + L"?size=256", ""), Slash(x.d) ? x.say(L"There.") : void();
    if (!x.may('E')) return;
    if (s == "removeduplicates") { x.rest("GET", "/emojis", "", &out); std::set<std::string> seen; int n = 0; for (auto& e : ParseJson(out).a) { std::string raw; if (x.b.Web("https://cdn.discordapp.com/emojis/" + e["id"].s + ".png", &raw) == 200 && !seen.insert(std::to_string(std::hash<std::string>()(raw)) + "-" + std::to_string(raw.size())).second && x.rest("DELETE", "/emojis/" + e["id"].s) == 204) n++; } return x.say(n ? L"Removed " + N(n) + L" that were there twice." : L"No emoji is there twice."); }
    if (s == "add" || s == "addmany" || s == "steal") {
        std::wstring name = PlainName(x.line); if (f.empty()) f.push_back({"", L"", false}); if (f.size() == 1 && name.size() > 1) f[0].name = name; int n = 0, code = 0; std::wstring done;
        for (auto& e : f) { if (e.name.size() < 2) return x.bad(); const std::string pic = Picture(x.b, e.id.empty() ? x.file() : e.url(), 256 << 10, &x.no); if (pic.empty()) { if (f.size() == 1) return x.bad(); continue; } if ((code = x.rest("POST", "/emojis", Ob({{"name", Jw(e.name)}, {"image", Js(pic)}}), &out)) / 100 != 2) break; n++; done += (e.moves ? L"<a:" : L"<:") + e.name + L":" + W(ParseJson(out)["id"].s) + L"> "; }
        return x.say(n ? L"Added " + done + (n < (int)f.size() ? L"\nNot all of them: there's no room, or a picture is too big." : L"") : code == 400 ? L"Discord didn't take it: the picture is too big, or there's no room for more emojis." : Why(x.b, x.d, code));
    }
    if (f.empty()) return x.bad(); int n = 0, code = 404;
    if (s == "rename") { const std::wstring name = PlainName(x.line); if (name.size() < 2) return x.bad(); code = x.rest("PATCH", "/emojis/" + f[0].id, "{\"name\":" + Jw(name) + "}"); return x.say(code / 100 == 2 ? L"It's called `:" + name + L":` now." : code == 404 ? L"That emoji isn't from this server." : Why(x.b, x.d, code)); }
    for (auto& e : f) n += (code = x.rest("DELETE", "/emojis/" + e.id)) / 100 == 2; x.say(n ? L"Removed " + N(n) + (n == 1 ? L" emoji." : L" emojis.") : code == 404 ? L"That emoji isn't from this server." : Why(x.b, x.d, code));
}
void Sticker(Ctx& x) {   // ,sticker and ,soundboard
    const std::string& s = x.sub; std::string out; const bool sound = x.c.name == L"soundboard"; const std::string path = sound ? "/soundboard-sounds" : "/stickers"; if (s == "extract") return Extract(x, "stickers");
    x.rest("GET", path, "", &out); const J got = ParseJson(out); const auto& all = sound ? got["items"].a : got.a; auto find = [&](const std::wstring& n) { for (auto& y : all) if (Low(W(y["name"].s)) == Low(n)) return y[sound ? "sound_id" : "id"].s; return std::string(); };
    if (s == "list") { std::vector<std::wstring> v; for (auto& y : all) v.push_back(Md(W(y["name"].s))); return x.say(v.empty() ? L"This server has none." : Join(v, L" \u00b7 ")); }
    if (s == "cleanup" || s == "tag") { int n = 0; const std::wstring tag = L" /" + W(x.p.g["vanity_url_code"].s); if (s == "tag" && tag.size() < 3) return x.say(L"This server has no link of its own (discord.gg/name)."); for (auto& y : all) { const std::wstring old = W(y["name"].s); std::wstring now = s == "tag" ? old.find(tag) == std::wstring::npos ? old.substr(0, 30 - tag.size()) + tag : old : [&] { std::wstring c; for (wchar_t ch : old) if (iswalnum(ch) || ch == L' ' || ch == L'_') c += ch; return Trim(c); }(); if (now != old && now.size() > 1) n += x.rest("PATCH", path + "/" + y["id"].s, "{\"name\":" + Jw(now) + "}") / 100 == 2; } return x.say(L"Changed " + N(n) + L" names."); }
    if (s == "remove") { const std::string id = find(x.line); return id.empty() ? x.say(L"There's none with that name.") : x.done(x.rest("DELETE", path + "/" + id), L"Removed."); }
    if (s == "rename") { const std::wstring to = AfterBar(x.line); const std::string id = find(x.line); if (to.size() < 2) return x.bad(); return id.empty() ? x.say(L"There's none with that name.") : x.done(x.rest("PATCH", path + "/" + id, "{\"name\":" + Jw(to.substr(0, 30)) + "}"), L"Renamed."); }
    std::string from = x.file(), raw; std::wstring name = x.line; if (const size_t h = name.find(L"http"); h != std::wstring::npos) { if (from.empty()) from = U8(name.substr(h, name.find(L' ', h) - h)); name = Trim(name.substr(0, h)); } if (name.size() < 2) return x.bad();
    if (sound) {
        if (from.empty() || !OnDiscord(from)) return x.say(L"Attach an MP3 or OGG to it."); if (x.b.Web(from, &raw) != 200) return x.say(L"Couldn't get the file. Try again."); const bool ogg = raw.rfind("OggS", 0) == 0; if (raw.size() > (512 << 10) || (!ogg && raw.rfind("ID3", 0) != 0 && (raw.size() < 2 || (unsigned char)raw[0] != 0xFF))) return x.say(L"That's an MP3 or OGG of up to 512 KB and 5 seconds.");
        const int code = x.rest("POST", path, Ob({{"name", Jw(name.substr(0, 32))}, {"sound", Js("data:audio/" + std::string(ogg ? "ogg" : "mpeg") + ";base64," + Base64(raw))}})); return x.say(code / 100 == 2 ? L"Added it to the soundboard." : code == 400 ? L"Discord didn't take it: longer than 5 seconds, or there's no room." : Why(x.b, x.d, code));
    }
    if (from.empty()) if (const std::string id = x.d["message_reference"]["message_id"].s; !id.empty() && x.b.Rest("GET", "/channels/" + x.d["channel_id"].s + "/messages/" + id, "", &out) == 200) { const J m = ParseJson(out); for (auto& y : m["sticker_items"].a) from = "https://cdn.discordapp.com/stickers/" + y["id"].s + (y["format_type"].n == 4 ? ".gif" : ".png"); for (auto& y : m["attachments"].a) if (from.empty()) from = y["url"].s; }
    if ((raw = RawPicture(x.b, from, 512 << 10, &x.no)).empty()) return x.bad(); const std::string kind = KindOf(raw); if (kind != "png" && kind != "gif") return x.say(L"A sticker is a PNG or GIF, 320 by 320."); const std::string edge = std::string("--") + kBoundary + "\r\nContent-Disposition: form-data; name=\"";
    const int code = x.rest("POST", path, edge + "name\"\r\n\r\n" + U8(name.substr(0, 30)) + "\r\n" + edge + "description\"\r\n\r\n\r\n" + edge + "tags\"\r\n\r\nsmile\r\n" + edge + "file\"; filename=\"sticker." + kind + "\"\r\nContent-Type: image/" + kind + "\r\n\r\n" + raw + "\r\n--" + kBoundary + "--\r\n"); x.say(code / 100 == 2 ? L"Added the sticker **" + Md(name.substr(0, 30)) + L"**." : code == 400 ? L"Discord didn't take it: it has to be 320 by 320 and there has to be room." : Why(x.b, x.d, code));
}
void Look(Ctx& x) {   // ,server: its icon, banner, splash and name. ,customize: the bot, in this server only
    const bool bot = x.c.name == L"customize"; std::string field = x.sub, value; const std::string& s = x.sub;
    if (s == "clearinvites") return Sure(x.b, x.d, L"This deletes **every** invite link of this server, also ones that are on websites. New ones have to be made after that.", "Yes, delete them", "mg invites"); if (s == "clearnames") return x.clear("gname:", L"The list of this server's old names is empty.");
    if (TrySet(x)) return; if (bot && ConfOn(x.g, "customize.admins") && !x.may('A')) return;
    if (x.in("theme")) {
        if (s == "theme reset") { x.set("theme.color", L""); x.set("theme.emoji", L""); return x.say(L"Answers look as they did at the start."); } if (s == "theme view") return x.say(L"**Colour** " + (x.conf("theme.color").empty() ? L"none" : x.conf("theme.color")) + L"\n**Emoji** " + (x.conf("theme.emoji").empty() ? L"none" : x.conf("theme.emoji")));
        const bool off = Low(x.line) == L"off" || Low(x.line) == L"none"; if (s == "theme color" ? !off && Colour(x.line) < 0 : !off && EmojiKey(x.line).empty()) return x.bad(); x.set(s == "theme color" ? "theme.color" : "theme.emoji", off ? L"" : x.line); return x.say(L"The bot's short answers here look like this now.");
    }
    if (s == "reset") return x.done(x.rest("PATCH", "/members/@me", "{\"nick\":null,\"avatar\":null,\"banner\":null,\"bio\":null}"), L"The bot looks as it does everywhere.");
    if (s == "icon" || s == "banner" || s == "avatar" || s == "splash") { if (Low(x.line) == L"off") value = "null"; else { std::string from = x.file(); if (from.empty() && x.line.rfind(L"http", 0) == 0) from = U8(x.word()); value = Picture(x.b, from, 8 << 20, &x.no); if (value.empty()) return x.bad(); value = Js(value); } }
    else { if (x.line.empty() && !bot) return x.bad(); value = x.line.empty() || Low(x.line) == L"off" ? "null" : Jw(x.line.substr(0, s == "bio" ? 190 : bot ? 32 : 100)); if (bot && s == "name") field = "nick"; }
    const int code = x.rest("PATCH", bot ? "/members/@me" : "", "{\"" + field + "\":" + value + "}"); x.say(code / 100 == 2 ? L"Done." : code == 400 ? !bot && s != "icon" ? L"Discord didn't take it. A server banner needs boost level 2, a splash level 1." : L"Discord didn't take it. It may be too soon after the last change." : Why(x.b, x.d, code));
}

// ---------------------------------------------------------------- ,embed and its pages, ,webhook
void Embeds(Ctx& x) {
    const std::string& s = x.sub; std::string at, id, out; std::wstring no; if (s == "variables" || s == "code") return x.say(kVars);
    auto own = [&](J* m) { if (x.b.Rest("GET", "/channels/" + at + "/messages/" + id, "", &out) != 200) { x.no = L"That message isn't there."; return false; } *m = ParseJson(out); return true; }; auto asjson = [](const J& m) { std::string o; for (const char* k : {"content", "embeds", "components", "flags"}) if (m[k].t != J::Null && !(m[k].t == J::Arr && m[k].a.empty()) && !(m[k].t == J::Str && m[k].s.empty()) && !(m[k].t == J::Num && !((int)m[k].n & 32768))) o += (o.empty() ? "" : ",") + Js(k) + ":" + Dump(m[k]); return "{" + o + "}"; };
    if (x.in("pages")) {
        if (s == "pages list") return x.list("paged:", L"No embed has pages.", [&](auto& k, std::wstring v) { const std::wstring ch = Word(v); return L"https://discord.com/channels/" + W(x.g) + L"/" + ch + L"/" + W(k) + L" " + N((double)Under(x.g, "page:" + k + ":").size()) + L" pages"; });
        if (s == "pages reset") { for (auto& y : x.under("page:")) x.set("page:" + y.first, L"", true); return x.clear("paged:", L"No embed has pages any more."); }
        if ((id = x.msg(&at)).empty()) return x.bad(); auto pages = x.under("page:" + id + ":"); auto put = [&](size_t n, const std::wstring& t) { char k[8]; snprintf(k, 8, "%03d", (int)n); x.set("page:" + id + ":" + k, t); }; J m;
        const std::string arrows = Buttons(Button(2, "\xE2\x97\x80", "pn prev") + "," + Button(2, "\xE2\x96\xB6", "pn next"));
        if (s == "pages set" || s == "pages refresh") { if (!own(&m)) return x.bad(); if (m["author"]["id"].s != x.b.id) return x.say(L"Only an embed that the bot posted can have pages. `,embed post` makes one."); if (s == "pages set" || pages.empty()) { for (auto& y : pages) x.set("page:" + id + ":" + y.first, L"", true); J only = m; std::erase_if(only.o, [](auto& kv) { return kv.first == "components"; }); put(1, W(asjson(only))); } x.set("paged:" + id, W(at) + L" 1"); return x.done(x.chanrest("PATCH", at + "/messages/" + id, "{\"components\":" + arrows + "}"), L"It has arrows now. `,pagination add` adds pages."); }
        if (pages.empty()) return x.say(L"That message has no pages yet: `,pagination set` first.");
        if (s == "pages delete") { for (auto& y : pages) x.set("page:" + id + ":" + y.first, L"", true); x.set("paged:" + id, L""); return x.done(x.chanrest("PATCH", at + "/messages/" + id, "{\"components\":[]}"), L"It's a normal embed again."); }
        if (s == "pages add") { if (x.line.empty()) return x.bad(); Body(x.line, "", &no); if (!no.empty()) return x.say(no); if (pages.size() > 24) return x.say(L"25 pages at most."); put(pages.size() + 1, x.line); return x.say(L"That's page " + N((double)pages.size() + 1) + L"."); }
        const int64_t n = x.number(1, 25); if (n < 0) return x.bad(); if (n > (int64_t)pages.size()) return x.say(L"It has only " + N((double)pages.size()) + L" pages."); if (x.line.rfind(L"|", 0) == 0) x.line = Trim(x.line.substr(1));
        if (s == "pages update") { if (x.line.empty()) return x.bad(); Body(x.line, "", &no); if (!no.empty()) return x.say(no); put((size_t)n, x.line); return x.say(L"Changed page " + N((double)n) + L"."); }
        if (pages.size() == 1) return x.say(L"That's its only page. `,pagination delete` takes the arrows away."); pages.erase(pages.begin() + (n - 1)); for (auto& y : x.under("page:" + id + ":")) x.set("page:" + id + ":" + y.first, L"", true); for (size_t i = 0; i < pages.size(); i++) put(i + 1, pages[i].second); return x.say(L"Removed page " + N((double)n) + L".");
    }
    if (s == "list") return x.list("embed:", L"No embed is saved yet.", [](auto& k, auto& v) { return L"`" + W(k) + L"` " + v.substr(0, 80); });
    if (s == "copy") { J m; if ((id = x.msg(&at)).empty() || !own(&m)) return x.bad(); SendText(x.b, x.d["channel_id"].s, "embed.txt", asjson(m), L"`,embed post` takes this text."); return Slash(x.d) ? x.say(L"Here it is.") : void(); }
    if (s == "edit") { if ((id = x.msg(&at)).empty()) return x.bad(); if (x.line.empty()) return x.bad(); const std::string body = Body(Words(x.b, x.g, x.line, Asker(x.d)), "", &no); if (!no.empty()) return x.say(no); const int code = x.chanrest("PATCH", at + "/messages/" + id, body + "}"); return x.say(code == 200 ? L"Changed." : code == 403 ? L"The bot can only change messages it wrote itself." : code == 400 ? L"Discord didn't take that." : Why(x.b, x.d, code)); }
    if (s == "post") { const std::string ch = x.chan(); if (ch.empty() || x.line.empty()) return x.bad(); Body(x.line, "", &no); if (!no.empty()) return x.say(no); const int code = Speak(x.b, ch, Words(x.b, x.g, x.line, Asker(x.d)), ""); return x.say(code == 200 ? L"It's in <#" + W(ch) + L">." : code == 400 ? L"Discord didn't take that." : Why(x.b, x.d, code)); }
    const std::wstring name = x.word(); const std::string key = "embed:" + U8(name); if (name.empty()) return x.bad(); if (x.line.rfind(L"|", 0) == 0) x.line = Trim(x.line.substr(1));
    if (s == "create") { if (x.line.empty()) { x.no = L"The name, then what it says.\n" + std::wstring(kVars); return x.bad(); } Body(x.line, "", &no); if (!no.empty()) return x.say(no); if (x.under("embed:").size() >= 100) return x.say(L"100 of them at most."); x.set(key, x.line.substr(0, 3900)); return x.say(L"Saved. `,embed send " + name + L"` posts it."); }
    const std::wstring now = x.conf(key); if (now.empty()) return x.say(L"There's no embed called `" + Md(name) + L"`."); if (s == "delete") { x.set(key, L""); return x.say(L"Deleted."); }
    const std::string ch = x.chan(); if (ch.empty()) return x.bad(); x.done(Speak(x.b, ch, Words(x.b, x.g, now, Asker(x.d)), ""), L"It's in <#" + W(ch) + L">.");
}
void Webhooks(Ctx& x) {
    const std::string& s = x.sub; std::string out; int code = x.rest("GET", "/webhooks", "", &out); if (code != 200) return x.say(Why(x.b, x.d, code)); const J all = ParseJson(out);
    if (s == "list") { std::vector<std::wstring> v; for (auto& w : all.a) v.push_back(L"`" + W(w["id"].s) + L"` **" + Md(W(w["name"].s)) + L"** in <#" + W(w["channel_id"].s) + L">" + (x.conf("hook:" + w["id"].s).empty() ? L"" : L" \u00b7 locked by " + At(ConfId(x.g, "hook:" + w["id"].s)))); return x.say(v.empty() ? L"There are no webhooks." : Lines(v)); }
    if (s == "create") { const std::string ch = x.d["channel_id"].s; if (x.line.empty()) return x.bad(); code = x.chanrest("POST", ch + "/webhooks", "{\"name\":" + Jw(x.line.substr(0, 80)) + "}", &out); return x.done(code, L"Made it. Its ID is `" + W(ParseJson(out)["id"].s) + L"`: `,webhook send` takes that."); }   // its address is a secret: only the ID is shown
    std::string at, msg; if (s == "edit") { if ((msg = x.msg(&at)).empty() || x.line.empty()) return x.bad(); } const std::string id = s == "edit" ? "" : U8(x.word()); const J* hook = nullptr; if (x.line.rfind(L"|", 0) == 0) x.line = Trim(x.line.substr(1));
    if (s == "edit" && x.b.Rest("GET", "/channels/" + at + "/messages/" + msg, "", &out) == 200) { const std::string from = ParseJson(out)["webhook_id"].s; for (auto& w : all.a) if (w["id"].s == from) hook = &w; } else for (auto& w : all.a) if (w["id"].s == id) hook = &w;
    if (!hook) return x.say(s == "edit" ? L"That message isn't from one of this server's webhooks." : L"There's no webhook with that ID here. `,webhook list` shows them."); const std::string hid = (*hook)["id"].s, by = ConfId(x.g, "hook:" + hid); if (!by.empty() && by != x.p.user && !x.p.boss) return x.say(L"That webhook is locked by " + At(by) + L".");
    if (s == "lock" || s == "unlock") { x.set("hook:" + hid, s == "lock" ? W(x.p.user) : L""); return x.say(s == "lock" ? L"Only you and the owner can use it with the bot now." : L"Every mod can use it again."); } if (s == "delete") { x.set("hook:" + hid, L""); return x.done(x.b.Rest("DELETE", "/webhooks/" + hid, ""), L"Deleted."); }
    if ((*hook)["token"].s.empty()) return x.say(L"Discord lets the bot write only with webhooks it made itself."); if (x.line.empty()) return x.bad(); std::wstring no; const std::string body = Body(Words(x.b, x.g, x.line, Asker(x.d)), "", &no); if (!no.empty()) return x.say(no);
    code = x.b.Rest(s == "edit" ? "PATCH" : "POST", "/webhooks/" + hid + "/" + (*hook)["token"].s + (s == "edit" ? "/messages/" + msg : ""), body + "}"); x.done(code, s == "edit" ? L"Changed." : L"Sent.");
}

// ---------------------------------------------------------------- who may use what where: ,access, ,ignore
const wchar_t kEvents[] = L"welcome,goodbye,boosts,logs,levels,autoresponder,starboard,filter,reaction,streaks,counting,swear,highlight,repost,quote";
bool EventOff(const std::string& g, const std::string& ch, const char* what) { return !Conf(g, std::string("noev:all:") + what).empty() || !Conf(g, "noev:" + ch + ":" + what).empty(); }
std::string Named(std::wstring& line, const Extra** more = nullptr) {   // the command at the start of a line: "ban", "case notes add". "": there's no such one
    if (line.rfind(L",", 0) == 0) line.erase(0, 1); std::wstring t = Canon(line); const std::wstring w = Assume(Word(t)); if (w.empty()) return ""; const Extra* x = More(w); if (more) *more = x; std::string sub;
    if (x && !t.empty()) { std::wstring rest = t; sub = Route(*x, rest); if (sub[0] == '?' || rest.size() == t.size()) sub.clear(); else t = rest; }
    if (const std::wstring typed = Low(line); Canon(typed.substr(0, typed.find(L' '))) == typed.substr(0, typed.find(L' '))) {} line = t; return U8(w) + (sub.empty() ? "" : " " + sub);
}
std::wstring Blocked(Bot& b, const J& d, const std::wstring& name, const std::string& sub = "") {   // why it's off here, or ""
    const std::string &g = d["guild_id"].s, n = U8(name), ch = d["channel_id"].s, me = UserOf(d); if (g.empty() || name == L"access") return L""; const auto mine = Strs(d["member"]["roles"]);
    std::vector<std::string> names{n}; if (!sub.empty() && sub[0] != '?') names.push_back(n + " " + sub); std::string module; for (auto& m : Under(g, "nomod:")) if (const size_t s = m.first.find(':'); m.first.substr(0, s) == "all" || m.first.substr(0, s) == ch) if (const Extra* x = More(name); x && Low(x->module) == W(m.first.substr(s + 1))) return L"Everything from " + std::wstring(x->module) + L" is turned off here.";
    for (auto& x : names) {
        const std::wstring shown = L"`," + W(x) + L"`"; if (!Conf(g, "pass:" + x + ":" + me).empty()) continue;
        if (!Conf(g, "off:all:" + x).empty() || !Conf(g, "off:" + ch + ":" + x).empty() || !Conf(g, "off:" + me + ":" + x).empty()) return shown + L" is turned off here.";
        for (auto& r : mine) if (!Conf(g, "off:" + r + ":" + x).empty()) return shown + L" is turned off for one of your roles.";
        std::vector<std::string> only; for (auto& y : Under(g, "only:" + x + ":")) only.push_back(y.first);
        if (!only.empty() && std::none_of(only.begin(), only.end(), [&](auto& r) { return Has(mine, r); }) && !(Where(b, d).can & kServerRight)) return L"Only <@&" + W(only[0]) + L"> can use " + shown + L" here.";
    }
    return L"";
}
unsigned long long Faked(const std::string& g, const std::vector<std::string>& roles) { unsigned long long can = 0; for (auto& x : Under(g, "fake:")) if (Has(roles, x.first)) for (auto& n : Split(x.second, L',')) for (auto& r : kRights) if (r.bit && r.bit != kAdmin && n == r.name) can |= r.bit; return can; }   // rights a role has only with the bot
void Access(Ctx& x) {
    const std::string& s = x.sub; const std::vector<std::wstring> modules = {L"clips", L"server", L"moderation", L"roles", L"setup", L"protection", L"community", L"other"};
    if (s == "list" || s == "whitelist list" || s == "module list" || s == "event list") {
        std::vector<std::wstring> v; auto where = [&](const std::string& at) { return at == "all" ? std::wstring(L"everywhere") : RoleById(x.p, at).t == J::Obj ? L"for <@&" + W(at) + L">" : VoiceOf(x.g, at).empty() && x.conf("offwho:" + at).empty() ? L"in <#" + W(at) + L">" : L"for " + At(at); };
        if (s == "list") { for (auto& y : x.under("off:")) { const size_t c = y.first.find(':'); v.push_back(L"`," + W(y.first.substr(c + 1)) + L"` is off " + where(y.first.substr(0, c))); } for (auto& y : x.under("only:")) { const size_t c = y.first.rfind(':'); v.push_back(L"`," + W(y.first.substr(0, c)) + L"` is only for <@&" + W(y.first.substr(c + 1)) + L">"); } }
        if (s == "whitelist list") for (auto& y : x.under("pass:")) { const size_t c = y.first.rfind(':'); v.push_back(At(y.first.substr(c + 1)) + L" may use `," + W(y.first.substr(0, c)) + L"` also where it's off"); }
        if (s == "list" || s == "module list") for (auto& y : x.under("nomod:")) { const size_t c = y.first.find(':'); v.push_back(L"Everything from **" + W(y.first.substr(c + 1)) + L"** is off " + where(y.first.substr(0, c))); }
        if (s == "list" || s == "event list") for (auto& y : x.under("noev:")) { const size_t c = y.first.find(':'); v.push_back(L"**" + W(y.first.substr(c + 1)) + L"** does nothing " + where(y.first.substr(0, c))); }
        return x.say(v.empty() ? L"Nothing is turned off." : Lines(v, 60));
    }
    if (x.in("fake")) {
        if (s == "fake list") return x.list("fake:", L"No role has rights only with the bot.", [](auto& k, auto& v) { return L"<@&" + W(k) + L"> " + v; }); if (!x.p.boss) return x.say(L"Only the owner of this server can change that: it lets people do things with the bot that Discord wouldn't let them do."); if (s == "fake reset") return x.clear("fake:", L"No role has rights only with the bot any more.");
        const std::string id = x.role(false); if (id.empty()) return x.bad(); std::vector<std::wstring> now = Split(x.conf("fake:" + id), L','); const std::wstring want = Low(x.line); bool hit = want.empty() && s == "fake remove"; if (hit) now.clear();
        for (auto& r : kRights) { std::wstring n = Low(r.name), under = n; std::replace(under.begin(), under.end(), L' ', L'_'); if (!r.bit || r.bit == kAdmin || want.empty() || (want.find(n) == std::wstring::npos && want.find(under) == std::wstring::npos)) continue; hit = true; std::erase(now, std::wstring(r.name)); if (s == "fake add") now.push_back(r.name); }
        if (!hit) { std::wstring all; for (auto& r : kRights) if (r.bit && r.bit != kAdmin) all += (all.empty() ? L"" : L", ") + std::wstring(r.name); x.no = L"That's one or more of: " + all; return x.bad(); } x.set("fake:" + id, Join(now, L",")); return x.say(L"<@&" + W(id) + L"> has with the bot: " + (now.empty() ? L"nothing extra" : Join(now, L", ")));
    }
    if (s == "copy") { const std::string from = x.chan(nullptr, false); if (from.empty()) return x.bad(); const std::string to = x.chan(nullptr, false); if (to.empty()) return x.bad(); int n = 0; for (auto k : {"off:", "nomod:", "noev:"}) for (auto& y : x.under(k + from + ":")) { x.set(k + to + ":" + y.first, L"1", true); n++; } { Kept k; k->Save(); } return x.say(L"What's off in <#" + W(from) + L"> is off in <#" + W(to) + L"> too (" + N(n) + L")."); }
    if (s == "onlyreset" && x.line.empty()) return x.clear("only:", L"Every command is for everyone who has the right for it again.");
    std::wstring shown; std::string at = TakeChan(x.line); if (at.empty() && x.line.rfind(L"<@", 0) == 0) at = x.target(&shown);   // "#channel command" as well as "command #channel"
    if (x.in("module") || x.in("event")) {
        const bool mod = x.in("module"), off = s.ends_with("off"); std::wstring w = x.word(); if (at.empty()) at = TakeChan(x.line); const auto all = mod ? modules : Split(kEvents, L','); if (std::find(all.begin(), all.end(), w) == all.end()) { x.no = L"That's one of: " + Join(all, L", "); return x.bad(); }
        x.set((mod ? "nomod:" : "noev:") + (at.empty() ? "all" : at) + ":" + U8(w), off ? L"1" : L""); return x.say(L"**" + w + L"** is " + (off ? L"off" : L"on") + (at.empty() ? L" in every channel." : L" in <#" + W(at) + L">."));
    }
    const std::string name = Named(x.line); if (name.empty() || name == "access") return x.say(L"There's no such command, or it can't be turned off."); if (at.empty() && !x.line.empty() && Low(x.line) != L"all") { at = x.target(&shown, true); if (at.empty()) return x.bad(); } const std::wstring n = L"`," + W(name) + L"`";
    if (s == "only" || s == "deny" || s == "onlyremove" || x.in("whitelist")) {
        if (at.empty() || (x.in("whitelist") ? RoleById(x.p, at).t == J::Obj : RoleById(x.p, at).t != J::Obj)) return x.bad();
        if (x.in("whitelist")) { x.set("pass:" + name + ":" + at, s == "whitelist add" ? L"1" : L""); return x.say(At(at) + (s == "whitelist add" ? L" may use " + n + L" also where it's off." : L" has no exception for " + n + L" any more.")); }
        if (s == "deny") { x.set("off:" + at + ":" + name, L"1"); return x.say(L"<@&" + W(at) + L"> can't use " + n + L" any more."); } x.set("only:" + name + ":" + at, s == "only" ? L"1" : L""); if (s == "onlyremove") x.set("off:" + at + ":" + name, L"");
        return x.say(s == "only" ? L"Only <@&" + W(at) + L"> can use " + n + L" now (and whoever has Manage Server). The same with another role adds that one." : L"<@&" + W(at) + L"> isn't in the rules for " + n + L" any more.");
    }
    if (s == "onlyreset") { for (auto& y : x.under("only:" + name + ":")) x.set("only:" + name + ":" + y.first, L""); return x.say(n + L" is for everyone who has the right for it again."); }
    const bool off = s == "off"; const std::string key = ":" + name; if (off) { x.set("off:" + (at.empty() ? "all" : at) + key, L"1"); if (shown.rfind(L"<@", 0) == 0 && shown[2] != L'&') x.set("offwho:" + at, L"1"); } else if (at.empty()) { for (auto& y : x.under("off:")) if (y.first.ends_with(key)) x.set("off:" + y.first, L"", true); { Kept k; k->Save(); } } else x.set("off:" + at + key, L"");
    x.say(n + (off ? L" is off" : L" is on") + (at.empty() ? L" in this server." : shown.empty() || shown[1] == L'#' ? L" in <#" + W(at) + L">." : L" for " + shown + L"."));
}
void Ignore(Ctx& x) {
    if (x.is("list")) return x.list("ignore:", L"The bot listens to everyone, everywhere.", [](auto&, auto& v) { return v; });
    std::wstring shown; const std::string id = x.target(&shown, true); if (id.empty()) return x.bad(); if (id == x.p.user || id == x.p.g["owner_id"].s) return x.say(L"Not you, and not the owner."); if (shown.rfind(L"<@&", 0) == 0) return x.say(L"That works for a person or a channel. For a role: `,restrict deny command @role`.");
    const bool on = x.is("add"); x.set("ignore:" + id, on ? shown : L""); x.say(on ? L"What's typed " + std::wstring(shown[1] == L'#' ? L"in " : L"by ") + shown + L" is ignored now. `,ignore remove` ends it." : shown + L" isn't ignored any more.");
}

// ---------------------------------------------------------------- ,filter: what AutoMod can't do, or not per channel. f:<what>:<channel or all> = "do limit"
const wchar_t kFilters[] = L"invites,links,spam,words,massmention,emoji,spoilers,caps,musicfiles";
bool Exempt(const std::string& g, const std::vector<std::string>& roles, const std::string& what) { if (Has(roles, ConfId(g, "filter.exempt"))) return true; for (auto& r : roles) if (!Conf(g, "free:all:" + r).empty() || !Conf(g, "free:" + what + ":" + r).empty() || !Conf(g, "staff:" + r).empty()) return true; return false; }
void Filter(Ctx& x) {
    const std::string s = x.sub == "points view" ? "points" : x.sub == "points clear" ? "clearpoints" : x.in("word") && x.sub != "word set" ? x.sub.substr(5) : x.sub; const auto kinds = Split(kFilters, L','); auto kind = [&](const std::wstring& w) { return std::find(kinds.begin(), kinds.end(), w) != kinds.end(); };
    if (s == "list") { const auto v = Split(x.conf("filter.words"), L','); std::vector<std::wstring> r; for (auto& y : x.under("regex:")) r.push_back(L"`" + W(y.first) + L"`"); return x.say((v.empty() ? L"No word is blocked." : L"**" + N((double)v.size()) + L" words** ||" + Join(v, L", ").substr(0, 2500) + L"||") + (r.empty() ? L"" : L"\n**Patterns** " + Join(r, L" ")) + (x.under("fine:").empty() ? L"" : L"\n**Always fine** " + N((double)x.under("fine:").size()))); }
    if (s == "add" || s == "remove") {
        if (x.line.empty()) return x.bad(); auto v = Split(x.conf("filter.words"), L','); std::erase_if(v, [&](auto& y) { return Low(y) == Low(x.line); }); if (s == "add") for (auto& y : Split(x.line, L',')) v.push_back(y);
        const std::wstring no = SetField(x.b, x.d, x.p, *FieldOf("filter.words"), Join(v, L", ")); return x.say(no.empty() ? s == "add" ? L"Blocked. The list has " + N((double)v.size()) + L" now." : L"It's off the list." : no);
    }
    if (s == "reset") { const std::wstring no = SetField(x.b, x.d, x.p, *FieldOf("filter.words"), L"off"); return x.say(no.empty() ? L"No word is blocked any more." : no); }
    if (s == "regex" || s == "whitelist" || s == "allow") {   // each turns one on, or off again
        if (x.line.empty()) return x.bad(); std::wstring t = s == "regex" ? x.line : Low(x.line); if (s == "allow") { if (const size_t a = t.find(L"://"); a != std::wstring::npos) t = t.substr(a + 3); } const std::string key = (s == "regex" ? "regex:" : s == "allow" ? "site:" : "fine:") + U8(t.substr(0, s == "regex" ? 260 : 60)); const bool on = x.conf(key).empty(); if (s == "regex" && on && x.under("regex:").size() >= 10) return x.say(L"Discord takes 10 patterns at most.");
        x.set(key, on ? L"1" : L""); const std::wstring no = SyncFilters(x.b, x.d, x.g); if (!no.empty()) { x.set(key, on ? L"" : L"1"); return x.say(no); } return x.say(L"`" + t.substr(0, 260) + L"` " + (s == "regex" ? on ? L"is blocked." : L"isn't blocked any more." : on ? L"is always fine." : L"isn't an exception any more."));
    }
    if (s == "exemptlist") return x.list("free:", L"Only mods are exempt.", [](auto& k, auto&) { const size_t c = k.find(':'); return L"<@&" + W(k.substr(c + 1)) + L"> " + (k.substr(0, c) == "all" ? L"from everything" : L"from " + W(k.substr(0, c))); });
    if (s == "exempt") { std::wstring what = L"all"; { std::wstring t = x.line; const std::wstring w = Word(t); if (kind(w)) { what = w; x.line = t; } } const std::string id = TakeId(x.line, true).empty() ? x.role(false) : ""; std::string role = id; if (role.empty()) { std::wstring t = x.c.arg; const size_t a = t.find(L"<@&"); if (a != std::wstring::npos) { t = t.substr(a); role = TakeId(t, true); x.no.clear(); x.line = t; } } if (role.empty()) return x.bad(); if (kind(Low(x.line))) what = Low(x.line); const std::string key = "free:" + U8(what) + ":" + role; const bool on = x.conf(key).empty(); x.set(key, on ? L"1" : L""); SyncFilters(x.b, x.d, x.g); return x.say(L"<@&" + W(role) + L"> " + (on ? L"is exempt from " : L"isn't exempt any more from ") + (what == L"all" ? L"every filter." : L"the " + what + L" filter.")); }
    if (s == "clear" || s == "set") {   // "links on #channel ban 3", in any order after the first
        const std::wstring what = x.word(); if (!kind(what)) { x.no = L"That's one of: " + std::wstring(kFilters); return x.bad(); } std::string ch; std::wstring todo = L"delete", state = L"on"; int limit = 0;
        for (std::wstring w; !x.line.empty();) { if (ch.empty() && !(ch = TakeChan(x.line)).empty()) continue; w = x.word(); if (w.rfind(L"--", 0) == 0) continue; if (w == L"on" || w == L"off") state = w; else if (w == L"all") continue; else if (iswdigit(w[0])) limit = _wtoi(w.c_str()); else if (w == L"delete" || w == L"warn" || w == L"timeout" || w == L"mute" || w == L"jail" || w == L"kick" || w == L"ban" || w == L"softban") todo = w; else return x.bad(); }
        if (!ch.empty()) { x.line = L"<#" + W(ch) + L">"; if (x.chan(nullptr, false).empty()) return x.bad(); } const std::string key = "f:" + U8(what) + ":" + (ch.empty() ? "all" : ch); const bool off = s == "clear" || state == L"off"; x.set(key, off ? s == "set" && !ch.empty() ? L"off" : L"" : todo + L" " + N(limit)); return x.say(L"**" + what + L"** " + (off ? L"is off" : L"is on, and the message goes" + (todo == L"delete" ? L"" : L" and it's a " + todo)) + (ch.empty() ? L" in every channel." : L" in <#" + W(ch) + L">."));
    }
    if (s == "config") { std::wstring t = Settings(x.g, x.c.name); for (auto& y : x.under("f:")) { const size_t c = y.first.find(':'); t += L"\n**" + W(y.first.substr(0, c)) + L"** " + (y.first.substr(c + 1) == "all" ? L"everywhere" : L"in <#" + W(y.first.substr(c + 1)) + L">") + L": " + y.second; } return x.say(t); }
    if (s == "points" || s == "clearpoints") { const std::string id = x.who(true); if (id.empty()) return x.bad(); if (s == "clearpoints") { x.set("pts:" + id, L""); return x.say(At(id) + L" has no points any more."); } return x.say(At(id) + L" has **" + N(ConfNum(x.g, "pts:" + id)) + L"** points: one for each message a filter took."); }
    if (s == "cleanup") { const auto words = Split(Low(x.conf("filter.words")), L','); int n = 0; for (auto& m : Members(x.b, x.g)) { const std::wstring nick = Low(W(m["nick"].s)); if (!nick.empty() && std::any_of(words.begin(), words.end(), [&](std::wstring w) { std::erase(w, L'*'); return nick.find(w) != std::wstring::npos; })) n += x.rest("PATCH", "/members/" + m["user"]["id"].s, "{\"nick\":null}") / 100 == 2; } return x.say(L"Took away " + N(n) + L" nicknames with blocked words."); }
    if (s == "migrate") { const std::wstring no = SyncFilters(x.b, x.d, x.g); return x.say(no.empty() ? L"The blocked words are Discord's own AutoMod rules here, always. They match now." : no); }
    if (s == "automod") { const std::wstring w = Low(x.line); if (w != L"off" && w != L"warn" && w != L"timeout" && w != L"jail" && w != L"mute" && w != L"kick" && w != L"ban") return x.bad(); x.set("automod.do", w == L"off" ? L"" : w); return x.say(w == L"off" ? L"AutoMod only blocks messages." : L"When Discord's AutoMod blocks a message, it's also a " + w + L"."); }
    if (const std::wstring rest = x.line; x.c.arg.find(L"<#") != std::wstring::npos || rest.find(L"--") != std::wstring::npos || rest.find(L' ') != std::wstring::npos) if (kind(W(s)) && s != "words") { x.line = W(s) + L" " + rest; x.sub = "set"; return Filter(x); }   // ",filter links on #channel --do ban"
    Config(x);
}

// ---------------------------------------------------------------- ,antinuke, ,antiraid, ,honeypot
void AntiNuke(Ctx& x) {
    const std::string& s = x.sub; if (s == "admins") return x.list("admin:", L"Only the owner can change antinuke.", [](auto& k, auto&) { return At(k); });
    if (s == "list") { std::vector<std::wstring> v; for (auto& y : x.under("trust:")) v.push_back(At(y.first) + L" is trusted"); return x.say(Settings(x.g, x.c.name) + L"\n" + (v.empty() ? L"Nobody is trusted but the owner." : Lines(v))); }
    if (s == "trust" || s == "untrust" || x.in("admin")) {
        const bool admin = x.in("admin"); if (!x.p.boss && (admin || x.conf("admin:" + x.p.user).empty())) return x.say(L"Only the owner of this server can change that."); const std::string id = x.who(); if (id.empty()) return x.bad(); const std::string key = (admin ? "admin:" : "trust:") + id; const bool on = s == "trust" ? x.conf(key).empty() : s == "admin add"; x.set(key, on ? L"1" : L"");
        return x.say(At(id) + (admin ? on ? L" can change antinuke now." : L" can't change antinuke any more." : on ? L" is trusted: antinuke leaves them alone, and they may add bots." : L" isn't trusted any more."));
    }
    if (s == "reset" && !x.p.boss) return x.say(L"Only the owner of this server can change that.");
    Config(x);
}
struct Rush { std::mutex m; std::map<std::string, std::pair<std::deque<int64_t>, int64_t>> all; };   // server -> who joined just now, and until when it's a raid
Rush& Raids() { static Rush* r = new Rush; return *r; }
void AntiRaid(Ctx& x) {
    const std::string& s = x.sub; if (s == "whitelist list") return x.list("letin:", L"Nobody is let in without a check.", [](auto& k, auto&) { return At(k); });
    if (x.in("whitelist")) { const std::string id = x.who(); if (id.empty()) return x.bad(); x.set("letin:" + id, s == "whitelist add" ? L"1" : L""); return x.say(At(id) + (s == "whitelist add" ? L" can join once without a check." : L" is checked like everyone.")); }
    if (s == "state") { std::lock_guard<std::mutex> l(Raids().m); const bool on = Raids().all[x.g].second > UnixNow(); Raids().all[x.g] = {}; return x.say(on ? L"The raid is over: people can join again." : L"There's no raid right now."); }
    if (s == "raid") {   // everyone who joined in the last while: asks first
        const double secs = TakeTime(x.line); const std::wstring what = x.word(); if (secs <= 0 || secs > 7 * 86400 || (what != L"kick" && what != L"ban")) { x.no = Usage(x.c.name, L",", s) + L" (a week at most)"; return x.bad(); } if (!x.may(what == L"ban" ? 'B' : 'K')) return;
        const int64_t from = UnixNow() - (int64_t)secs; const std::string since = Iso(from).substr(0, 19); int n = 0; for (auto& m : Members(x.b, x.g)) n += m["joined_at"].s.substr(0, 19) >= since && !m["user"]["bot"].b; if (!n) return x.say(L"Nobody joined in the last " + Span(secs) + L".");
        return Sure(x.b, x.d, L"**" + N(n) + (n == 1 ? L"** person" : L"** people") + L" joined in the last " + Span(secs) + L". " + (what == L"ban" ? L"Ban" : L"Kick") + L" all of them?", what == L"ban" ? "Yes, ban them" : "Yes, kick them", "mg raid " + std::to_string(from) + " " + U8(what));
    }
    if (!x.may('S')) return; Config(x);
}
void Honeypot(Ctx& x) {
    if (x.is("list")) return x.list("bait:", L"There's no bait channel.", [](auto& k, auto& v) { return L"<#" + W(k) + L"> " + v; }); if (x.is("reset")) return x.clear("bait:", L"No channel is bait any more.");
    if (Low(x.line) == L"off") { x.sub = "reset"; return Honeypot(x); } const std::string id = x.chan(nullptr, false); if (id.empty()) return x.bad(); std::wstring what = Low(x.line); if (what.empty()) what = L"softban";
    if (x.is("add") && what != L"softban" && what != L"kick" && what != L"ban" && what != L"timeout" && what != L"jail") return x.bad(); x.set("bait:" + id, x.is("add") ? what : L""); x.say(x.is("add") ? L"Whoever writes in <#" + W(id) + L"> gets a " + what + L". Mods don't. Put a warning in it, so people know." : L"<#" + W(id) + L"> is a normal channel again.");
}
void Invoke(Ctx& x) {   // a server's own words for punishments
    static const wchar_t* all[] = {L"warn", L"timeout", L"untimeout", L"mute", L"unmute", L"imute", L"iunmute", L"rmute", L"runmute", L"jail", L"unjail", L"kick", L"ban", L"unban", L"softban", L"tempban", L"hardban"}; std::string s = x.sub;
    if (s == "variables") return x.say(L"`{user}` `{name}` `{server}` and the rest of `,welcome variables`, and `{moderator}` `{reason}` `{duration}`"); if (s == "list") return x.list("say:", L"Every punishment has the bot's own words.", [](auto& k, auto& v) { return L"`" + W(k) + L"` " + v.substr(0, 100); });
    const std::wstring what = x.word(); if (std::none_of(std::begin(all), std::end(all), [&](auto a) { return what == a; })) return x.bad();
    if (s == "channel") { const std::string id = Low(x.line) == L"off" || x.line.empty() ? "" : x.chan(nullptr, false); if (!x.no.empty()) return x.bad(); x.set("saych:" + U8(what), W(id)); return x.say(id.empty() ? L"The message goes where the command was typed." : L"The message goes to <#" + W(id) + L">."); }
    if (s == "reset") { for (auto w : {"dm", "message"}) x.set("say:" + U8(what) + ":" + w, L""); x.set("saych:" + U8(what), L""); return x.say(L"`," + what + L"` has the bot's own words again."); }
    std::wstring where = x.word(); if (where != L"dm" && where != L"message") { if (s == "view" && where.empty()) where = L"message"; else return x.bad(); } if (x.line.rfind(L"|", 0) == 0) x.line = Trim(x.line.substr(1)); const std::string key = "say:" + U8(what) + ":" + U8(where); const std::wstring w = Low(x.line);
    if (s == "view" || w == L"view" || (s == "set" && w.empty())) return x.say(x.conf(key).empty() ? L"That one has the bot's own words." : L"```\n" + x.conf(key) + L"\n```"); const bool off = s == "remove" || w == L"off" || w == L"none"; std::wstring no; if (!off) Body(x.line, "", &no); if (!no.empty()) return x.say(no); x.set(key, off ? L"" : x.line.substr(0, 1500)); x.say(off ? L"The bot's own words again." : L"Saved. `{reason}` and `{duration}` are filled in.");
}

// ---------------------------------------------------------------- who invited whom, tags, vanity, boosters
struct Links { std::mutex m; std::map<std::string, std::map<std::string, std::pair<int, std::string>>> all; };   // server -> invite -> uses and whose it is
Links& Doors() { static Links* l = new Links; return *l; }
std::map<std::string, std::pair<int, std::string>> ReadInvites(Bot& b, const std::string& g) { std::string out; std::map<std::string, std::pair<int, std::string>> v; if (b.Rest("GET", "/guilds/" + g + "/invites", "", &out) == 200) for (auto& i : ParseJson(out).a) v[i["code"].s] = {(int)i["uses"].n, i["inviter"]["id"].s}; return v; }
struct Invited { int good = 0, left = 0, fake = 0, bonus = 0; int all(bool deduct) const { return good + (deduct ? 0 : left) + bonus; } };
Invited InvitesOf(const std::string& g, const std::string& user) { Invited n; n.bonus = ConfNum(g, "invplus:" + user); for (auto& x : Under(g, "inv:")) { std::wstring t = x.second; if (U8(Word(t)) != user) continue; Word(t); if (t == L"left") n.left++; else if (t == L"fake") n.fake++; else n.good++; } return n; }
void Inviter(Bot& b, const J& d, bool fake) {   // someone joined: the invite whose number went up
    const std::string &g = d["guild_id"].s, &user = d["user"]["id"].s; auto now = ReadInvites(b, g); std::string code, by; { std::lock_guard<std::mutex> l(Doors().m); auto& was = Doors().all[g]; for (auto& x : now) if (auto it = was.find(x.first); x.second.first > (it == was.end() ? 0 : it->second.first)) { code = x.first; by = x.second.second; } if (code.empty()) for (auto& x : was) if (!now.count(x.first)) { code = x.first; by = x.second.second; } was = now; }   // one that was for one person is gone after that
    if (by.empty()) return; SetConf(g, "inv:" + user, W(by) + L" " + W(code) + L" " + (fake ? L"fake" : L"ok"), true); const std::string ch = ConfId(g, "invites.channel"); std::string out; if (ch.empty()) return; b.Rest("GET", "/users/" + by, "", &out);
    Speak(b, ch, Words(b, g, Conf(g, "invites.text"), d["user"], {{L"{inviter}", Md(W(ParseJson(out)["username"].s))}, {L"{invites}", N(InvitesOf(g, by).all(ConfOn(g, "invites.deduct")))}, {L"{code}", W(code)}}), "");
}
void Invites(Ctx& x) {
    const std::string& s = x.sub; std::string out; const bool deduct = ConfOn(x.g, "invites.deduct"); if (TrySet(x)) return; if (s == "variables") return x.say(L"`{user}` `{name}` and the rest of `,welcome variables`, and `{inviter}` `{invites}` `{code}`. `{inviter}` and `{invites}` work in the welcome message too.");
    if (s == "config") return x.say(Settings(x.g, x.c.name) + L"\n" + Usage(x.c.name)); const bool on = ConfOn(x.g, "invites");
    if (s == "links") { const int code = x.rest("GET", "/invites", "", &out); std::vector<std::wstring> v; if (code != 200) return x.say(Why(x.b, x.d, code)); J all = ParseJson(out); std::stable_sort(all.a.begin(), all.a.end(), [](auto& a, auto& c) { return a["uses"].n > c["uses"].n; }); for (auto& y : all.a) v.push_back(L"`" + W(y["code"].s) + L"` " + N(y["uses"].n) + L" used, by " + At(y["inviter"]["id"].s) + L", <#" + W(y["channel"]["id"].s) + L">"); return x.say(v.empty() ? L"There are no invites." : Lines(v, 25)); }
    if (s == "leaderboard") { std::set<std::string> who; for (auto& y : x.under("inv:")) { std::wstring t = y.second; who.insert(U8(Word(t))); } for (auto& y : x.under("invplus:")) who.insert(y.first); std::vector<std::pair<int, std::string>> v; for (auto& w : who) v.push_back({InvitesOf(x.g, w).all(deduct), w}); std::sort(v.rbegin(), v.rend()); std::vector<std::wstring> o; for (size_t i = 0; i < v.size() && i < 15; i++) o.push_back(L"**" + N((double)i + 1) + L".** " + At(v[i].second) + L" " + N(v[i].first)); return x.say(!on ? L"Invite tracking is off here. `,invites on` turns it on." : o.empty() ? L"Nobody invited anyone since it's on." : Lines(o)); }
    if (s == "reset") { if (!x.may('S')) return; const std::string id = x.line.empty() ? "" : x.who(); if (id.empty() && !x.line.empty()) return x.bad(); if (id.empty()) { for (auto& y : x.under("invplus:")) x.set("invplus:" + y.first, L"", true); return x.clear("inv:", L"Everyone starts from zero."); } for (auto& y : x.under("inv:")) { std::wstring t = y.second; if (U8(Word(t)) == id) x.set("inv:" + y.first, L"", true); } x.set("invplus:" + id, L""); return x.say(At(id) + L" starts from zero."); }
    const std::string id = x.line.empty() && !x.in("bonus") && s != "who" ? x.p.user : x.who(true, x.in("bonus")); if (id.empty()) return x.bad();
    if (x.in("bonus")) { if (!x.may('S')) return; const int64_t n = x.number(1, 100000); if (n < 0) return x.bad(); const int now = ConfNum(x.g, "invplus:" + id) + (int)(s == "bonus add" ? n : -n); x.set("invplus:" + id, now ? N(now) : L""); return x.say(At(id) + L" has " + N(InvitesOf(x.g, id).all(deduct)) + L" invites now."); }
    if (s == "who") { std::wstring t = x.conf("inv:" + id); if (t.empty()) return x.say(L"The bot doesn't know who invited " + At(id) + L"."); const std::wstring by = Word(t), code = Word(t); return x.say(At(id) + L" was invited by " + At(U8(by)) + L" with `" + code + L"`."); }
    if (s == "codes") { std::map<std::wstring, int> by; for (auto& y : x.under("inv:")) { std::wstring t = y.second; if (U8(Word(t)) == id) { const size_t e = t.find(L' '); by[t.substr(0, e)]++; } } std::vector<std::wstring> v; for (auto& y : by) v.push_back(L"`" + y.first + L"` " + N(y.second)); return x.say(v.empty() ? At(id) + L" invited nobody since it's on." : Lines(v)); }
    const Invited n = InvitesOf(x.g, id); x.say(!on ? L"Invite tracking is off here. `,invites on` turns it on." : At(id) + L" has **" + N(n.all(deduct)) + L"** invites: " + N(n.good) + L" still here, " + N(n.left) + L" left, " + N(n.fake) + L" fake, " + N(n.bonus) + L" bonus");
}
void Rewards(Ctx& x) {   // ,badge: people who wear the server's tag. ,vanity: people with a text in their status
    const bool badge = x.c.name == L"badge"; const std::string start = badge ? "brole:" : "vrole:";
    if (x.in("role")) { if (x.is("role list")) return x.list(start, L"It gives no role yet.", [](auto& k, auto&) { return L"<@&" + W(k) + L">"; }); const std::string id = x.role(); if (id.empty()) return x.bad(); if (x.is("role add") && !SafeRole(x, id)) return; x.set(start + id, x.is("role add") ? L"1" : L""); return x.say(L"<@&" + W(id) + (x.is("role add") ? L"> is given for it now." : L"> isn't given for it any more.")); }
    if (x.is("sync")) { int give = 0, take = 0; for (auto& m : Members(x.b, x.g)) { const J& t = m["user"]["primary_guild"]; const bool has = t["identity_enabled"].b && t["identity_guild_id"].s == x.g; const auto mine = Strs(m["roles"]); for (auto& r : x.under(start)) if (has != Has(mine, r.first)) (has ? give : take) += x.rest(has ? "PUT" : "DELETE", "/members/" + m["user"]["id"].s + "/roles/" + r.first) / 100 == 2; } return x.say(L"Gave " + N(give) + L" and took " + N(take) + L" roles."); }
    if (x.is("reset")) for (auto& y : x.under(start)) x.set(start + y.first, L"", true); Config(x);
}
void Reward(Bot& b, const std::string& g, const J& u, bool has, bool badge) {   // someone put the tag or text on, or took it off
    const std::string key = (badge ? "tagged:" : "van:") + u["id"].s, start = badge ? "brole:" : "vrole:", ch = ConfId(g, badge ? "badge.channel" : "vanity.channel"); if (Conf(g, key).empty() != has) return;
    SetConf(g, key, has ? L"1" : L""); for (auto& r : Under(g, start)) b.Rest(has ? "PUT" : "DELETE", "/guilds/" + g + "/members/" + u["id"].s + "/roles/" + r.first, ""); std::string out; J who = u; if (has && !ch.empty() && u["username"].s.empty() && b.Rest("GET", "/users/" + u["id"].s, "", &out) == 200) who = ParseJson(out);
    if (has && !ch.empty()) Speak(b, ch, Words(b, g, Conf(g, badge ? "badge.text" : "vanity.message"), who), u["id"].s);
}
UINT32 MainColour(Bot& b, const std::string& url) {   // of a picture: all of it as one dot, the grey ones counting less
    std::string raw; if (b.Web(url, &raw) != 200) return 0; double r = 0, g = 0, bl = 0, all = 0;
#ifdef __linux__
    if (Bits i; Decode(raw, &i)) { BYTE px[32 * 32 * 4]{}; cairo_surface_t* s = cairo_image_surface_create_for_data(px, CAIRO_FORMAT_ARGB32, 32, 32, 128); cairo_t* c = cairo_create(s); cairo_scale(c, 32.0 / i.w, 32.0 / i.h); cairo_set_source_surface(c, i.s, 0, 0); cairo_pattern_set_filter(cairo_get_source(c), CAIRO_FILTER_GOOD); cairo_paint(c); cairo_destroy(c); cairo_surface_flush(s); cairo_surface_destroy(s);
#else
    UINT w = 0, h = 0; const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    { ComPtr<IWICImagingFactory> wic; ComPtr<IStream> st; ComPtr<IWICBitmapDecoder> dec; ComPtr<IWICBitmapFrameDecode> fr; ComPtr<IWICFormatConverter> cv; ComPtr<IWICBitmapScaler> sc; BYTE px[32 * 32 * 4]{}; st.Attach(SHCreateMemStream((const BYTE*)raw.data(), (UINT)raw.size()));
      if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) && st && SUCCEEDED(wic->CreateDecoderFromStream(st.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &dec)) && SUCCEEDED(dec->GetFrame(0, &fr)) && SUCCEEDED(fr->GetSize(&w, &h)) && SUCCEEDED(wic->CreateBitmapScaler(&sc)) && SUCCEEDED(sc->Initialize(fr.Get(), 32, 32, WICBitmapInterpolationModeFant)) && SUCCEEDED(wic->CreateFormatConverter(&cv)) && SUCCEEDED(cv->Initialize(sc.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeMedianCut)) && SUCCEEDED(cv->CopyPixels(nullptr, 128, sizeof px, px)))
#endif
          for (int i = 0; i < 1024; i++) { const BYTE* p = px + i * 4; const double k = (std::max({p[0], p[1], p[2]}) - std::min({p[0], p[1], p[2]}) + 8.0) * p[3]; bl += p[0] * k; g += p[1] * k; r += p[2] * k; all += k; } }
#ifdef _WIN32
    if (SUCCEEDED(co)) CoUninitialize();
#endif
    return all ? (UINT32)(r / all) << 16 | (UINT32)(g / all) << 8 | (UINT32)(bl / all) : 0;
}
void BoosterRole(Ctx& x) {   // br:<user> = their role. brs:<role>:<user>: shared with
    const std::string& s = x.sub; std::string out, me = x.p.user; if (TrySet(x)) return; static const char* admins[] = {"base", "limit", "cleanup", "award", "awardoff", "include", "sync", "filter add", "filter remove", "shares max"}; if (std::any_of(std::begin(admins), std::end(admins), [&](auto a) { return s == a; }) && !x.may('S')) return;
    if (s == "list") return x.list("br:", L"Nobody has one yet.", [](auto& k, auto& v) { return At(k) + L" <@&" + v + L">"; }); if (s == "filter list") return x.list("brno:", L"Every name is fine.", [](auto& k, auto&) { return L"||" + W(k) + L"||"; }); if (s == "awardview") return x.list("award:", L"Boosting gives no extra role.", [](auto& k, auto&) { return L"<@&" + W(k) + L">"; }); if (s == "awardoff") return x.clear("award:", L"Boosting gives no extra role any more.");
    if (s == "filter add" || s == "filter remove") { if (x.line.empty()) return x.bad(); x.set("brno:" + U8(Low(x.line)), s == "filter add" ? L"1" : L""); return x.say(s == "filter add" ? L"That can't be in a booster role's name." : L"That's fine in a name again."); } if (s == "limit" || s == "shares max" || s == "shares limit") { const int64_t n = x.number(0, 200); if (n < 0 || !x.may('S')) return n < 0 ? x.bad() : void(); x.set(s == "limit" ? "br.limit" : s == "shares max" ? "br.max" : "br.each", n ? N((double)n) : L""); return x.say(n ? N((double)n) + (s == "limit" ? L" booster roles at most." : s == "shares max" ? L" people in one booster role at most." : L" booster roles for one person at most.") : L"No limit."); }
    if (s == "base" || s == "award") { const std::string id = Low(x.line) == L"off" ? "" : x.role(s == "award"); if (id.empty() && Low(x.line) != L"off") return x.bad(); if (s == "award") { if (!SafeRole(x, id)) return; x.set("award:" + id, L"1"); return x.say(L"Everyone who boosts gets <@&" + W(id) + L">."); } x.set("br.base", W(id)); return x.say(id.empty() ? L"Booster roles go to the bottom." : L"Booster roles go right under <@&" + W(id) + L">."); }
    if (s == "include") { const std::string who = x.line.rfind(L"<@&", 0) == 0 ? "" : x.who(false, 1), id = x.role(), w2 = who.empty() ? x.who() : who; if (id.empty() || w2.empty()) return x.bad(); if (!SafeRole(x, id)) return; x.set("br:" + w2, W(id)); return x.done(x.rest("PUT", "/members/" + w2 + "/roles/" + id), L"<@&" + W(id) + L"> is the booster role of " + At(w2) + L" now."); }
    auto boosts = [&](const std::string& u) { return x.rest("GET", "/members/" + u, "", &out) == 200 && !ParseJson(out)["premium_since"].s.empty(); };
    if (s == "cleanup" || s == "sync") { int n = 0; for (auto& y : x.under("br:")) { const std::string r = U8(y.second); const bool gone = RoleById(x.p, r).t != J::Obj; if (gone || !boosts(y.first)) { if (!gone) x.rest("DELETE", "/roles/" + r); x.set("br:" + y.first, L""); for (auto& z : x.under("brs:" + r + ":")) x.set("brs:" + r + ":" + z.first, L""); n++; } } return x.say(L"Removed " + N(n) + L" booster roles of people who don't boost any more."); }
    const std::string mine = ConfId(x.g, "br:" + me); const bool have = RoleById(x.p, mine).t == J::Obj;
    if (s == "shares list") { std::vector<std::wstring> v; for (auto& y : x.under("brs:" + mine + ":")) v.push_back(At(y.first)); return x.say(!have ? L"You have no booster role." : v.empty() ? L"You share it with nobody." : Lines(v)); } if (s == "shares leave") { int n = 0; for (auto& y : x.under("brs:")) if (y.first.ends_with(":" + me)) { x.rest("DELETE", "/members/" + me + "/roles/" + y.first.substr(0, y.first.find(':'))); x.set("brs:" + y.first, L""); n++; } return x.say(n ? L"You left " + N(n) + L" shared roles." : L"Nobody shares a role with you."); }
    if (!ConfOn(x.g, "booster")) return x.say(L"Booster roles are off here. A mod can turn them on with `,boosterrole setup on`."); if (!boosts(me) && !(x.p.can & kServerRight)) return x.say(L"That's for people who boost this server.");
    if (s == "create" || s == "color" || s == "random" || s == "dominant") {
        long c1 = -1, c2 = -1; std::wstring name; if (s == "random") { std::random_device r; c1 = (long)(r() & 0xFFFFFF); } else if (s == "dominant") { const J& u = Asker(x.d); if (u["avatar"].s.empty()) return x.say(L"You have no picture to take it from."); c1 = (long)MainColour(x.b, "https://cdn.discordapp.com/avatars/" + me + "/" + u["avatar"].s + ".png?size=64"); } else { std::wstring t = x.line, w = Word(t); if ((c1 = Colour(w)) >= 0) { x.line = t; w = Word(t); if ((c2 = Colour(w)) >= 0) x.line = t; } name = x.line; if (s == "color" && c1 < 0) { x.no = L"A colour looks like `#ff8800`."; return x.bad(); } }
        for (auto& y : x.under("brno:")) if (Low(name).find(W(y.first)) != std::wstring::npos) return x.say(L"That name isn't allowed here."); if (!have && ConfNum(x.g, "br.limit") && (int)x.under("br:").size() >= ConfNum(x.g, "br.limit")) return x.say(L"There's no room for more booster roles here.");
        const std::string look = (c1 >= 0 ? c2 >= 0 ? "\"colors\":{\"primary_color\":" + std::to_string(c1) + ",\"secondary_color\":" + std::to_string(c2) + "}" : "\"color\":" + std::to_string(c1) : std::string()), nm = name.empty() ? "" : "\"name\":" + Jw(name.substr(0, 100));
        if (have) return look.empty() && nm.empty() ? x.bad() : x.done(x.rest("PATCH", "/roles/" + mine, "{" + look + (look.empty() || nm.empty() ? "" : ",") + nm + "}"), L"<@&" + W(mine) + L"> is changed.");
        const int code = x.rest("POST", "/roles", "{\"permissions\":\"0\"," + (nm.empty() ? "\"name\":" + Jw(W(Asker(x.d)["username"].s)) : nm) + (look.empty() ? "" : "," + look) + "}", &out); if (code / 100 != 2) return x.say(Why(x.b, x.d, code)); const std::string id = ParseJson(out)["id"].s; if (const J& base = RoleById(x.p, ConfId(x.g, "br.base")); base.t == J::Obj) x.rest("PATCH", "/roles", "[{\"id\":" + Js(id) + ",\"position\":" + std::to_string(std::max(1, (int)base["position"].n)) + "}]"); x.set("br:" + me, W(id)); return x.done(x.rest("PUT", "/members/" + me + "/roles/" + id), L"<@&" + W(id) + L"> is yours. `,boosterrole name`, `color`, `icon` and `share` change it.");
    }
    if (!have) return x.say(L"You have no booster role yet: `,boosterrole create #ff8800 a name`"); const std::string at = "/roles/" + mine;
    if (s == "remove") { x.set("br:" + me, L""); for (auto& y : x.under("brs:" + mine + ":")) x.set("brs:" + mine + ":" + y.first, L""); return x.done(x.rest("DELETE", at), L"It's gone."); }
    if (s == "name") { if (x.line.empty()) return x.bad(); for (auto& y : x.under("brno:")) if (Low(x.line).find(W(y.first)) != std::wstring::npos) return x.say(L"That name isn't allowed here."); return x.done(x.rest("PATCH", at, "{\"name\":" + Jw(x.line.substr(0, 100)) + "}"), L"Renamed."); } if (s == "hoist") { const bool on = Low(x.line) == L"on" || (x.line.empty() && !RoleById(x.p, mine)["hoist"].b); return x.done(x.rest("PATCH", at, on ? "{\"hoist\":true}" : "{\"hoist\":false}"), on ? L"It's shown apart in the member list." : L"It isn't shown apart any more."); }
    if (s == "icon") { std::string pic; std::wstring face = x.line; std::string from = x.file(); if (!face.empty() && face[0] == L'<') { from = "https://cdn.discordapp.com/emojis/" + EmojiKey(face) + ".png"; face.clear(); } if (Low(face) == L"off") return x.done(x.rest("PATCH", at, "{\"icon\":null,\"unicode_emoji\":null}"), L"No icon any more."); if (face.empty() || !from.empty() || face.rfind(L"http", 0) == 0) { if (from.empty()) from = U8(face); if ((pic = Picture(x.b, from, 256 << 10, &x.no)).empty()) return x.bad(); } const int code = x.rest("PATCH", at, pic.empty() ? "{\"unicode_emoji\":" + Jw(face) + "}" : "{\"icon\":" + Js(pic) + "}"); return x.say(code / 100 == 2 ? L"It has its icon." : code == 400 || code == 403 ? L"Discord didn't take it. Role icons need boost level 2." : Why(x.b, x.d, code)); }
    const std::string who = x.who(); if (who.empty()) return x.bad(); const std::string key = "brs:" + mine + ":" + who; if (s == "shares remove") { x.set(key, L""); return x.done(x.rest("DELETE", "/members/" + who + "/roles/" + mine), At(who) + L" isn't in it any more."); }
    if (ConfNum(x.g, "br.max") && (int)x.under("brs:" + mine + ":").size() >= ConfNum(x.g, "br.max")) return x.say(L"Your role is full."); if (const int each = ConfNum(x.g, "br.each")) { int n = 0; for (auto& y : x.under("brs:")) n += y.first.ends_with(":" + who); if (n >= each) return x.say(L"They're in as many shared roles as this server allows."); } x.set(key, L"1"); x.done(x.rest("PUT", "/members/" + who + "/roles/" + mine), At(who) + L" shares your role now.");
}

// ---------------------------------------------------------------- ,info
Reply Stats(Bot& b, const J& d);
Reply Bare(Bot& b, Reply r);
void Info(Ctx& x) {
    const std::string& s = x.sub; std::string out; const std::string cdn = "https://cdn.discordapp.com/"; auto show = [&](const std::string& url) { Speak(x.b, x.d["channel_id"].s, W(url), ""); if (Slash(x.d)) x.say(L"There."); }; auto ext = [](const std::string& h) { return h + (h.rfind("a_", 0) == 0 ? ".gif" : ".png") + "?size=1024"; };
    if (s == "server") return x.say(Bare(x.b, Stats(x.b, x.d)).e.plain); if (s == "membercount") { std::wstring t; for (auto k : {L"members", L"humans", L"bots", L"online"}) t += Counted(x.b, x.g, k) + L"\n"; return x.say(t); }
    if (s == "icon" || s == "guildbanner" || s == "splash") { const std::string h = x.p.g[s == "guildbanner" ? "banner" : s.c_str()].s; return h.empty() ? x.say(L"This server has none.") : show(cdn + (s == "icon" ? "icons/" : s == "splash" ? "splashes/" : "banners/") + x.g + "/" + ext(h)); }
    if (s == "bots" || s == "boosters" || s == "new") {
        std::vector<std::pair<std::string, std::wstring>> v; const auto all = Members(x.b, x.g); for (auto& m : all) { const std::string& id = m["user"]["id"].s; if (s == "bots" ? m["user"]["bot"].b : s == "boosters" ? !m["premium_since"].s.empty() : true) v.push_back({m[s == "boosters" ? "premium_since" : "joined_at"].s, At(id) + L" " + Md(W(m["user"]["username"].s)) + (s == "bots" ? L"" : L", " + std::wstring(s == "new" ? L"joined " : L"since ") + W(m[s == "boosters" ? "premium_since" : "joined_at"].s.substr(0, 10)) + (s == "new" ? L", account made " + Ago(MadeAt(id)) : L""))}); }
        std::sort(v.rbegin(), v.rend()); std::vector<std::wstring> o; const size_t most = s == "new" ? (size_t)std::clamp(_wtoi(x.line.c_str()), 0, 50) : 60; for (size_t i = 0; i < v.size() && i < (most ? most : 15); i++) o.push_back(v[i].second); return x.say(all.empty() ? L"This needs **Server Members Intent** (Developer Portal > Bot)." : o.empty() ? L"There are none." : Lines(o, 60));
    }
    if (s == "lostboosters") return x.list("lostboost:", L"Nobody stopped boosting since the bot looks.", [](auto& k, auto& v) { return At(k) + L" " + Ago(_wtoi64(v.c_str())); });
    if (s == "servernames") return x.list("gname:", L"This server had no other name since the bot looks.", [](auto& k, auto& v) { return Md(v) + L" until " + Ago(_atoi64(k.c_str())); }); if (s == "clearnames") { x.set("names:" + x.p.user, L""); return x.say(L"Your old names here are forgotten."); }
    if (s == "timediff") { const std::string a = U8(x.word()), c = U8(x.word()); if (!IsId(a) || !IsId(c)) return x.bad(); const int64_t n = std::abs(MadeAt(a) - MadeAt(c)); return x.say(L"**" + (n ? Span((double)n) : L"Less than a second") + L"** apart"); }
    if (s == "invite") { std::wstring c = x.line.substr(x.line.find_last_of(L'/') + 1); if (c.empty()) return x.bad(); const int code = x.b.Rest("GET", "/invites/" + Url(c) + "?with_counts=true", "", &out); const J i = ParseJson(out); return x.say(code != 200 ? L"That invite doesn't work." : L"**" + Md(W(i["guild"]["name"].s)) + L"**\n" + N(i["approximate_member_count"].n) + L" members, " + N(i["approximate_presence_count"].n) + L" online" + (i["inviter"]["username"].s.empty() ? L"" : L"\n**By** " + Md(W(i["inviter"]["username"].s))) + L"\n**To** #" + Md(W(i["channel"]["name"].s)) + L"\n**Server made** " + Ago(MadeAt(i["guild"]["id"].s))); }
    const std::string id = x.line.empty() || (s == "permissions" && x.line.rfind(L"<#", 0) == 0) ? x.p.user : x.who(true); if (id.empty()) return x.bad(); const bool in = x.rest("GET", "/members/" + id, "", &out) == 200; const J m = ParseJson(out); J u = m["user"];
    if (s == "seen") { const std::wstring t = x.conf("seen:" + id); return x.say(t.empty() ? L"The bot hasn't seen " + At(id) + L" write here." : At(id) + L" last wrote here " + Ago(_wtoi64(t.c_str())) + L"."); } if (s == "names") { std::vector<std::wstring> v; for (auto& y : Split(x.conf("names:" + id), L'\n')) { std::wstring t = y; const int64_t at = _wtoi64(Word(t).c_str()); v.push_back(Md(t) + L" until " + Ago(at)); } std::reverse(v.begin(), v.end()); return x.say(v.empty() ? At(id) + L" had no other name since the bot looks." : At(id) + L"\n" + Lines(v)); }
    if ((!in || s == "banner") && x.b.Rest("GET", "/users/" + id, "", &out) == 200) u = ParseJson(out);
    if (s == "avatar" || s == "serveravatar" || s == "banner" || s == "serverbanner") { const bool srv = s.rfind("server", 0) == 0, ban = s.ends_with("banner"); const std::string h = (srv ? m : u)[ban ? "banner" : "avatar"].s; return h.empty() ? x.say(At(id) + L" has none" + (srv ? L" for this server." : L".")) : show(cdn + (srv ? "guilds/" + x.g + "/users/" + id + (ban ? "/banners/" : "/avatars/") : std::string(ban ? "banners/" : "avatars/") + id + "/") + ext(h)); }
    std::wstring roles, rights; unsigned long long can = id == x.p.g["owner_id"].s ? ~0ull : 0; const auto mine = Strs(m["roles"]);
    for (auto& r : x.p.g["roles"].a) if (Has(mine, r["id"].s) || r["id"].s == x.g) { can |= strtoull(r["permissions"].s.c_str(), nullptr, 10); if (r["id"].s != x.g && roles.size() < 900) roles += L" <@&" + W(r["id"].s) + L">"; } if (can & kAdmin) can = ~0ull;
    if (s == "permissions") {
        std::wstring where; if (const std::string ch = x.line.empty() ? "" : x.chan(nullptr, false); !ch.empty() && x.b.Rest("GET", "/channels/" + ch, "", &out) == 200) { where = L" in <#" + W(ch) + L">"; if (can != ~0ull) { const auto v = ReadOvers(ParseJson(out)); unsigned long long a = 0, dn = 0; for (auto& o : v) if (o.id == x.g) can = (can & ~o.deny) | o.allow; for (auto& o : v) if (Has(mine, o.id)) { a |= o.allow; dn |= o.deny; } can = (can & ~dn) | a; for (auto& o : v) if (o.id == id) can = (can & ~o.deny) | o.allow; } }
        static const std::pair<int, const wchar_t*> all[] = {{3, L"administrator"}, {5, L"manage server"}, {28, L"manage roles"}, {4, L"manage channels"}, {2, L"ban"}, {1, L"kick"}, {40, L"time out"}, {13, L"manage messages"}, {27, L"manage nicknames"}, {29, L"manage webhooks"}, {30, L"manage expressions"}, {7, L"audit log"}, {17, L"ping everyone"}, {10, L"see channels"}, {11, L"write"}, {14, L"links"}, {15, L"files"}, {6, L"react"}, {16, L"history"}, {20, L"join voice"}, {21, L"speak"}, {22, L"mute others"}, {24, L"move others"}, {34, L"manage threads"}, {0, L"make invites"}, {26, L"change own nickname"}}; std::wstring yes, no; for (auto& y : all) (can & (1ull << y.first) ? yes : no) += (can & (1ull << y.first) ? yes : no).empty() ? y.second : L", " + std::wstring(y.second); return x.say(At(id) + where + L"\n**May** " + (yes.empty() ? L"nothing" : yes) + (no.empty() ? L"" : L"\n**May not** " + no));
    }
    for (auto& y : {std::pair{kAdmin, L"administrator"}, std::pair{kServerRight, L"server"}, std::pair{kRoles, L"roles"}, std::pair{kChannels, L"channels"}, std::pair{kBan, L"ban"}, std::pair{kKick, L"kick"}, std::pair{kTimeOut, L"time out"}, std::pair{kMessages, L"messages"}}) if (can & y.first) rights += (rights.empty() ? L"" : L", ") + std::wstring(y.second);
    const std::string& pic = u["avatar"].s; const int cases = (int)CasesOf(x.g, id, false).size();
    x.say(At(id) + L" " + Md(W(u["username"].s)) + L"\n**ID** `" + W(id) + L"`\n**Account made** " + Ago(MadeAt(id)) + (in ? L"\n**Joined** " + W(m["joined_at"].s.substr(0, 10)) + (m["premium_since"].s.empty() ? L"" : L"\n**Boosts since** " + W(m["premium_since"].s.substr(0, 10))) : L"\nNot in this server") + (roles.empty() ? L"" : L"\n**Roles**" + roles) + (rights.empty() ? L"" : L"\n**May** " + rights) + (cases && x.p.can & kTimeOut ? L"\n**Cases** " + N(cases) : L"") + (pic.empty() ? L"" : L"\n[Their picture](" + W(cdn + "avatars/" + id + "/" + ext(pic)) + L")"));
}

// ---------------------------------------------------------------- ,vc for the server: how new channels start. What people do with theirs is VcDo
void Voice(Ctx& x) {
    const std::string& s = x.sub; static const char* theirs[] = {"lock", "unlock", "hide", "reveal", "claim", "limit", "info", "delete", "rename", "permit", "reject", "bitrate", "transfer", "status", "role", "music"};
    if (std::any_of(std::begin(theirs), std::end(theirs), [&](auto t) { return s == t; })) return VcTyped(x.b, x.d, x.c, x.p); if (!x.may('C')) return; if (s == "setup") return VcSetup(x.b, x.d, x.c, x.p); if (TrySet(x)) return;
    Hub hub; { Kept k; if (auto it = k->hubs.find(x.g); it != k->hubs.end()) hub = it->second; } if (s == "config") return x.say(L"**Join to create** " + (hub.channel.empty() ? std::wstring(L"not set up: `,vc setup`") : L"<#" + W(hub.channel) + L">") + L"\n" + Settings(x.g, x.c.name)); if (hub.channel.empty()) return x.say(L"It isn't set up yet: `,vc setup`");
    if (s == "sendinterface") return x.done(x.chanrest("POST", x.d["channel_id"].s + "/messages", VcPanel(x.b, hub.channel) + "}"), L"There it is."); std::vector<std::string> rooms; { Kept k; for (auto& r : k->rooms) if (r.second.guild == x.g) rooms.push_back(r.first); k->hubs.erase(x.g); std::erase_if(k->rooms, [&](auto& r) { return r.second.guild == x.g; }); k->Save(); } int n = 0; rooms.push_back(hub.channel); rooms.push_back(hub.panel); rooms.push_back(hub.category); for (auto& r : rooms) if (!r.empty()) n += x.chanrest("DELETE", r) / 100 == 2; for (auto& f : kFields) if (!strncmp(f.key, "vm.", 3)) x.set(f.key, L"", true); x.say(L"Deleted its " + N(n) + L" channels and settings. `,vc setup` makes it new.");
}

// ---------------------------------------------------------------- ,appeal: a button in the DM about a ban. ap:<user> = "message state time"
void Appeals(Ctx& x) {
    const std::string& s = x.sub; if (TrySet(x)) return; if (s == "variables") return x.say(L"`{user}` `{name}` and the rest of `,welcome variables`"); if (s == "form list") return x.list("apform:", L"One question: Why should you be unbanned?", [](auto& k, auto& v) { return W(k) + L". " + v; });
    if (s == "form add") { if (x.line.empty()) return x.bad(); const auto v = x.under("apform:"); if (v.size() > 4) return x.say(L"5 questions at most."); x.set("apform:" + std::to_string(v.empty() ? 1 : atoi(v.back().first.c_str()) + 1), x.line.substr(0, 45)); return x.say(L"It's asked in every appeal."); } if (s == "form remove") { for (auto& y : x.under("apform:")) if (W(y.first) == x.line || Low(y.second) == Low(x.line)) { x.set("apform:" + y.first, L""); return x.say(L"It isn't asked any more."); } return x.say(L"There's no such question. `,appeal form list` shows them."); }
    if (s == "pending") { std::vector<std::wstring> v; for (auto& y : x.under("ap:")) { std::wstring t = y.second; const std::wstring m = Word(t), st = Word(t); if (st == L"open") v.push_back(At(y.first) + L" " + Ago(_wtoi64(t.c_str())) + L" https://discord.com/channels/" + W(x.g) + L"/" + x.conf("appeal.channel") + L"/" + m); } return x.say(v.empty() ? L"No appeal is waiting." : Lines(v)); }
    if (s == "setup") { const std::string ch = x.chan(); if (ch.empty()) return x.bad(); x.set("appeal", L"1"); x.set("appeal.channel", W(ch)); x.set("punish.dm", L"1"); return x.say(L"Whoever is banned gets a DM with an Appeal button now, and their answers come to <#" + W(ch) + L">. It works only for people who take DMs from this server."); } x.say(Settings(x.g, x.c.name) + L"\n" + Usage(x.c.name));
}
void AppealPress(Bot& b, const J& d, const std::vector<std::string>& w) {   // in a DM: ask, send. In the server: yes, no
    const std::string &what = w[1], g = w.size() > 2 ? w[2] : "", me = UserOf(d); const J& u = d["user"].t == J::Obj ? d["user"] : d["member"]["user"];
    if (what == "ask" || what == "send") {
        if (!IsId(g) || !ConfOn(g, "appeal") || Conf(g, "appeal.channel").empty()) return Whisper(b, d, L"That server doesn't take appeals right now."); if (!Conf(g, "ap:" + me).empty()) return Whisper(b, d, L"You appealed already. They have to decide first."); auto form = Under(g, "apform:"); if (form.empty()) form = {{"1", L"Why should you be unbanned?"}};
        if (what == "ask") { std::vector<std::string> v; for (auto& f : form) v.push_back(Ask(U8(f.second).c_str(), "", TextBox(("q" + f.first).c_str(), true, 1000, true))); return Prompt(b, d, "ap send " + g, "Appeal", v); }
        std::string out; if (b.Rest("GET", "/guilds/" + g + "/bans/" + me, "", &out) != 200) return Whisper(b, d, L"You aren't banned there any more."); Panel q; q.title = L"Ban appeal"; q.parts = {At(me) + L" " + Md(W(u["username"].s)) + L" `" + W(me) + L"`\n**Banned for** " + (ParseJson(out)["reason"].s.empty() ? L"no reason given" : Md(W(ParseJson(out)["reason"].s)))}; for (auto& f : form) q.parts.push_back(L"**" + Md(f.second) + L"**\n" + Md(W(Filled(d, ("q" + f.first).c_str())["value"].s))); q.rows = Row(Button(3, "Accept", "ap yes " + me) + "," + Button(4, "Deny", "ap no " + me));
        if (b.Rest("POST", "/channels/" + ConfId(g, "appeal.channel") + "/messages", PanelMsg(b, q) + "}", &out) != 200) return Whisper(b, d, L"It couldn't be sent. Try again later."); SetConf(g, "ap:" + me, W(ParseJson(out)["id"].s) + L" open " + std::to_wstring(UnixNow())); return Whisper(b, d, L"Your appeal is sent. You get a DM when they decide.");
    }
    const Place p = Where(b, d); if (!p.ok || !(p.can & kBan)) return Whisper(b, d, L"You need the **Ban Members** right in this server for that."); std::wstring t = Conf(p.id, "ap:" + g); const std::wstring msg = Word(t), state = Word(t); if (state != L"open") return Whisper(b, d, L"That one is decided already."); const bool yes = what == "yes"; Swap(b, d, L"The appeal of " + At(g) + L" was " + (yes ? L"accepted" : L"denied") + L" by " + At(me) + L"."); SetConf(p.id, "ap:" + g, msg + (yes ? L" yes " : L" no ") + std::to_wstring(UnixNow()));
    if (yes && ConfOn(p.id, "appeal.unban")) { SetConf(p.id, "ban:" + g, L""); SetConf(p.id, "hard:" + g, L""); if (b.Rest("DELETE", "/guilds/" + p.id + "/bans/" + g, "") / 100 == 2) AddCase(b, d, p.id, L"Unban", g, J(), L"the appeal was accepted"); } const std::wstring inv = Conf(p.id, "appeal.invite"); SpeakTo(b, g, L"Your appeal in **" + Md(W(p.g["name"].s)) + L"** was " + (yes ? L"accepted." + (inv.empty() ? L"" : L" You can come back: " + inv) : std::wstring(L"denied."))); if (const std::string log = ConfId(p.id, "appeal.logs"); !log.empty()) Speak(b, log, L"The appeal of " + At(g) + L" was " + (yes ? L"accepted" : L"denied") + L" by " + At(me) + L".", "");
}

// ---------------------------------------------------------------- ,backup: the roles and channels, on this PC. Loading only adds what is missing: nothing that's there is touched
std::wstring BackupFile(const std::string& g, int n) { return ExeDir() + L"\\backups\\" + W(g) + L"-" + std::to_wstring(n) + L".json"; }
void Backup(Ctx& x) {   // backup:<n> = "time name | description"
    const std::string& s = x.sub; std::string roles, chans; if (!x.p.boss) return x.say(L"Only the owner of this server can do that.");
    if (s == "list") return x.list("backup:", L"Nothing is saved yet. `,backup create` does that.", [](auto& k, std::wstring v) { const int64_t at = _wtoi64(Word(v).c_str()); return L"`" + W(k) + L"` **" + Md(v) + L"** " + Ago(at); });
    if (s == "create") {
        if (x.rest("GET", "/roles", "", &roles) != 200 || x.rest("GET", "/channels", "", &chans) != 200) return x.say(L"Couldn't read the roles and channels. Try again."); const auto all = x.under("backup:"); if (all.size() >= 20) return x.say(L"20 at most. `,backup delete` makes room."); int n = 1; for (auto& y : all) n = std::max(n, atoi(y.first.c_str()) + 1); CreateDirectoryW((ExeDir() + L"\\backups").c_str(), nullptr);
        if (!WriteAll(BackupFile(x.g, n), "{\"at\":" + std::to_string(UnixNow()) + ",\"roles\":" + roles + ",\"channels\":" + chans + "}")) return x.say(L"Couldn't write the file on the bot's PC."); x.set("backup:" + std::to_string(n), std::to_wstring(UnixNow()) + L" " + (x.line.empty() ? L"Backup " + N(n) : x.line.substr(0, 200))); return x.say(L"Saved " + N((double)ParseJson(roles).a.size() - 1) + L" roles and " + N((double)ParseJson(chans).a.size()) + L" channels as number " + N(n) + L". Messages and members aren't in it.");
    }
    int64_t n = 0; if (x.line.empty()) { for (auto& y : x.under("backup:")) n = std::max<int64_t>(n, atoi(y.first.c_str())); if (!n) return x.say(L"Nothing is saved yet. `,backup create` does that."); } else if ((n = x.number(1, 99999)) < 0) return x.bad(); const std::string key = "backup:" + std::to_string(n); std::wstring v = x.conf(key); if (v.empty()) return x.say(L"There's no backup with that number."); const int64_t at = _wtoi64(Word(v).c_str()); if (x.line.rfind(L"|", 0) == 0) x.line = Trim(x.line.substr(1));
    if (s == "delete") { DeleteFileW(BackupFile(x.g, (int)n).c_str()); x.set(key, L""); return x.say(L"Deleted."); } if (s == "rename") { if (x.line.empty()) return x.bad(); x.set(key, std::to_wstring(at) + L" " + x.line.substr(0, 200)); return x.say(L"Renamed."); } const J j = ParseJson(ReadAll(BackupFile(x.g, (int)n))); if (j.t != J::Obj) return x.say(L"Its file is gone from the bot's PC.");
    if (s == "view") { std::wstring r, c; for (auto& y : j["roles"].a) if (r.size() < 1500) r += (r.empty() ? L"" : L", ") + Md(W(y["name"].s)); for (auto& y : j["channels"].a) if (c.size() < 1500) c += (c.empty() ? L"" : L", ") + Md(W(y["name"].s)); return x.say(L"**" + Md(v) + L"** " + Ago(at) + L"\n**Roles** " + r + L"\n**Channels** " + c); }
    Sure(x.b, x.d, L"This makes the roles and channels again that were there " + Ago(at) + L" and are gone now. What is there stays as it is.", "Yes, bring them back", "mg backup " + std::to_string(n));
}
void Restore(Bot& b, const J& d, const Place& p, int which) {
    const J s = ParseJson(ReadAll(BackupFile(p.id, which))); std::string out; std::map<std::string, std::string> now; int roles = 0, chans = 0, bad = 0;   // now: old ID -> the one it has now
    now[p.id] = p.id; J old = s["roles"], ch = s["channels"]; std::stable_sort(old.a.begin(), old.a.end(), [](auto& x, auto& y) { return x["position"].n > y["position"].n; });
    for (auto& r : old.a) {
        if (r["managed"].b || r["id"].s == p.id) continue;
        for (auto& x : p.g["roles"].a) if (x["id"].s == r["id"].s || (x["name"].s == r["name"].s && now[r["id"].s].empty())) now[r["id"].s] = x["id"].s;
        if (!now[r["id"].s].empty()) continue;
        if (b.Rest("POST", "/guilds/" + p.id + "/roles", Ob({{"name", Js(r["name"].s)}, {"permissions", Js(r["permissions"].s)}, {"color", std::to_string((int)r["color"].n)}, {"hoist", r["hoist"].b ? "true" : "false"}, {"mentionable", r["mentionable"].b ? "true" : "false"}}), &out) / 100 == 2) { now[r["id"].s] = ParseJson(out)["id"].s; roles++; } else bad++;
    }
    if (b.Rest("GET", "/guilds/" + p.id + "/channels", "", &out) != 200) return Tell(b, d, L"Couldn't read the channels. Try again."); const J here = ParseJson(out);
    std::stable_sort(ch.a.begin(), ch.a.end(), [](auto& x, auto& y) { return (x["type"].n == 4) != (y["type"].n == 4) ? x["type"].n == 4 : x["position"].n < y["position"].n; });   // categories first
    for (auto& c : ch.a) {
        std::string& id = now[c["id"].s]; for (auto& x : here.a) if (x["id"].s == c["id"].s || (id.empty() && x["name"].s == c["name"].s && x["type"].n == c["type"].n && (c["parent_id"].s.empty() ? x["parent_id"].s.empty() : now[c["parent_id"].s] == x["parent_id"].s))) id = x["id"].s;
        if (!id.empty() || c["name"].s.empty()) continue; std::vector<Over> v; for (auto& o : ReadOvers(c)) { if (o.type == 0) { if (now[o.id].empty()) continue; o.id = now[o.id]; } v.push_back(o); } const int type = (int)c["type"].n;
        if (b.Rest("POST", "/guilds/" + p.id + "/channels", Ob({{"name", Js(c["name"].s)}, {"type", std::to_string(type)}, {"topic", c["topic"].s.empty() ? "" : Js(c["topic"].s)}, {"nsfw", c["nsfw"].b ? "true" : ""}, {"user_limit", type == 2 ? std::to_string((int)c["user_limit"].n) : ""}, {"position", std::to_string((int)c["position"].n)}, {"parent_id", now[c["parent_id"].s].empty() ? "" : Js(now[c["parent_id"].s])}, {"permission_overwrites", Overs(v)}}), &out) / 100 == 2) { now[c["id"].s] = ParseJson(out)["id"].s; chans++; } else bad++;
    }
    Tell(b, d, L"Brought back " + N(roles) + L" roles and " + N(chans) + L" channels." + (bad ? L" Discord refused " + N(bad) + L" (Community channels need Community on, and the bot needs Administrator)." : L""));
}
