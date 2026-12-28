// The rest of the server commands, part 4: the list of them, other bots' names for them, what happens in a server by itself, and what the dashboard asks.

// ---------------------------------------------------------------- the commands. right: a letter of kRights, for every part that doesn't say its own with ^. The spec: see bot_manage.h
#define KINDS "invites,links,spam,words,massmention,emoji,spoilers,caps,musicfiles"
#define ROLES10 "|role1& |role2&? |role3&? |role4&? |role5&? |role6&? |role7&? |role8&? |role9&? |role10&?"
#define LOGKINDS "mod,messages,members,channels,roles,voice,names"
#define PUNISHMENTS "warn,timeout,untimeout,mute,unmute,imute,iunmute,rmute,runmute,jail,unjail,kick,ban,unban,softban,tempban,hardban"
#define COUNTS "members,humans,bots,online,voice,boosts,boostlevel,channels,text,voicechannels,roles,emojis,stickers"
void AutoPfp(Ctx& x);
const Extra kMore[] = {
    {L"warn", 'T', As<Warn>, L"Moderation", L"warn someone", "user@ reason?"},
    {L"case", 'T', As<Case>, L"Moderation", L"what mods did, and why", "*view=Show a case(number%);reason=Change its reason(number% reason);remove=Remove a case(number%);history=Everything about someone(user@);warnings=Someone's warnings(user@);by=What a mod did(user@);stats=The same in numbers(user@);clear^S=Remove all cases of someone(user@);"
        "notes add=A note only mods see(user@ text);notes list=The notes about someone(user@);notes remove=Remove a note(number%);notes clear=Remove all notes about someone(user@);proof add=A picture or link as proof(number% file+? link?);proof set=Say what the proof is(number% text file+?);proof remove=Remove proof(number% which%?);proof list=Show the proof(number%)"},
    {L"unban", 'B', As<Unban>, L"Moderation", L"unban someone by username or ID (`all`: everyone)", "who reason?"},
    {L"bans", 'B', As<Bans>, L"Moderation", L"other ways to ban", "temp=For a while(user@ time reason?);soft=Kick, and delete their last day of messages(user@ reason?);hard=A ban that comes back when someone lifts it by hand(user@ reason?);hardlist=Who is hardbanned;templist=Bans that end by themselves;recent=The latest bans;new=Ban the newest members (asks first)(count%);all=Unban everyone (asks first);cancel=Stop unbanning"},
    {L"nick", 'N', As<Nick>, L"Moderation", L"nicknames", "*set=Give someone a nickname, or none(user@ name?);force=One they can't change(user@ name);unforce=Let them change it again(user@);list=Whose name is kept"},
    {L"jail", 'T', As<Jail>, L"Moderation", L"take someone's roles and show them only #jail", "*add=Jail someone(user@ time? reason?);remove=Let them out(user@ reason?);list=Who is in jail"},
    {L"mute", 'T', As<Mute>, L"Moderation", L"take away writing, pictures or reactions", "*add=Nothing at all: no writing, no talking(user@ time? reason?);remove=They can write again(user@ reason?);list=Who is muted;image add=No pictures and links(user@ time? reason?);image remove=Pictures again(user@ reason?);image list=Who can't send pictures;reaction add=No reactions(user@ time? reason?);reaction remove=Reactions again(user@ reason?);reaction list=Who can't react;"
        "setup^R=Make the roles for it;timeout=Discord's own time-out(user@ time? reason?);untimeout=End it(user@ reason?);timeouts=Who is timed out"},
    {L"snipe", 'M', As<Snipe>, L"Moderation", L"what was deleted or changed here", "*deleted=The last deleted message(number%?);edited=The last edited one(number%?);reaction=The last reaction someone took back(number%?);history=Reactions taken back on a message(message);clear=Forget them all"},
    {L"lockdown", 'C', As<Lock>, L"Moderation", L"nobody can write", "*channel=Lock a channel(channel#? reason?);unlock=Open it again(channel#? reason?);all=Lock every channel(reason?);unlockall=Open what was locked(reason?);clear=Shut out everyone again, not one role;ignore add=A channel that always stays open(channel#);ignore remove=Lock it with the rest again(channel#);ignore list=Which ones stay open"},
    {L"channel", 'C', As<Channel>, L"Moderation", L"one channel", "hide=Hide it from everyone, or someone(channel#? target!?);unhide=Show it again(channel#? target!?);files=Allow files and previews, or not(state{on,off} channel#?);talk=Let someone write, or not(target! channel#?);slowmode=One message per 10s, 1m, 1h, or off(time channel#?);topic=Its topic(text?);pin^M=Pin a message(message?);unpin^M=Unpin it(message?);firstmessage^_=Its first message(channel#?);info^_=About it(channel#?);"
        "copyperms=Copy its rights to another one(from# to#);naughty=Age-restricted for 30 seconds(channel#?);moveall^V=Move everyone in your voice channel(channel#);drag^V=Move someone to you, or a channel(user@ channel#?);thread lock^H=Lock this thread;thread unlock^H=Open it again;thread rename^H=Give it another name(name);thread add^H=Add someone(user@);thread remove^H=Remove someone(user@);thread watch^H=Keep it from being archived;thread watchlist^H=Which ones are watched;pins archive^M=Move the pins to the archive now;pins config=How the archive is set;pins reset=Turn it off"},
    {L"nuke", 'C', As<Nuke>, L"Moderation", L"empty a channel at once", "*now=This one (asks first);add=Every so often, by itself(time channel#? text?);remove=End that(channel#?);view=How it's set(channel#?);list=All of them"},

    {L"roles", '_', As<Roles>, L"Roles", L"make, change and hand out roles", "*list=Every role;create^R=Make a role. A colour looks like #ff8800(name color?);delete^R=Delete a role(role&);rename^R=Give it another name(role& |name);color^R=Change its colour(role& |color);gradient^R=Two colours(role& |color |second);icon^R=Its icon(role& |emoji? file+?);unset^R=Take something off it(role& |what{icon,color});hoist^R=Show it apart, or not(role&);mention^R=Let everyone ping it, or not(role&);topcolor^R=Colour your highest role(color);"
        "take^R=Take a role from someone(user@ role&);give^R=Give someone a role(user@ role&);restore^R=What they had when they left(user@);strip^R=Take every role with mod rights(user@);has=Who has it(role&);info=About a role(role&);all everyone^R=Give it to everyone(role&);all humans^R=Give it to all people(role&);all nohumans^R=Take it from all people(role&);all bots^R=Give it to all bots(role&);all nobots^R=Take it from all bots(role&);"
        "all hasadd^R=Whoever has one gets another(role& |give&);all hasremove^R=Whoever has one loses another(role& |take&);all clear^R=Take it from everyone(role&);all cancel^R=Stop"},
    {L"temprole", 'R', As<TempRole>, L"Roles", L"a role for a while", "*add=Give it(user@ time role&);remove=Take it before that(user@ role&);list=Who has one"},
    {L"stickyrole", 'R', As<TempRole>, L"Roles", L"a role someone gets again when they rejoin", "*add=Give it(user@ role&);remove=Stop that(user@ role&);list=Who has one"},
    {L"autorole", 'R', As<AutoRoles>, L"Roles", L"roles for everyone who joins", "*menu=Pick one in a menu;add=One more(role& for?{everyone,humans,bots});remove=Not that one(role&);list=Which ones;reset=None"},
    {L"buttonrole", 'R', As<RolePanel>, L"Roles", L"buttons and menus that give a role", "*panel=A new message with a button for each(title " ROLES10 ");add=A button under one of the bot's messages. Look: blue, an emoji, a label(message role& |look?);remove=Remove one button(message number%);removeall=Remove them all(message);list=Every message with some;reset=Remove them everywhere;"
        "dropdown create=A new message with one menu(title " ROLES10 ");dropdown add=Another role in the menu(message role&);dropdown remove=Take one out(message role&);dropdown list=Every menu"},
    {L"reactionrole", 'R', As<ReactionRole>, L"Roles", L"reactions that give a role", "*setup=Pick the roles in a panel, then post it;add=On a message that's there(message emoji role&);remove=Not that one(message emoji);removeall=None on that message(message);list=All of them;reset=None at all"},
    {L"boosterrole", '_', As<BoosterRole>, L"Roles", L"a role of their own for people who boost", "*create=Make yours, or change it(color? second? name?);color=Its colour(color second?);name=Its name(name);icon=Its icon(emoji? file+?);random=Any colour;dominant=The colour of your picture;hoist=Show it apart, or not(state?{on,off});remove=Delete yours;list=Everyone's;share=Share yours(user@);shares list=Who shares yours;shares leave=Leave the ones you're in;shares remove=Take someone out(user@);shares max^S=People in one(number%);shares limit^S=Shared ones for one person(number%);"
        "base^S=Which role they go under(role&? off?{off});limit^S=How many there can be(number%);cleanup^S=Remove those of people who stopped boosting;include^S=Make a role someone's booster role(user@ role&);award^S=An extra role for boosting(role&);awardoff^S=No extra role;awardview=Which extra roles;filter add^S=A word that can't be in a name(word);filter remove^S=Allow it again(word);filter list=Which words"},
    {L"info", '_', As<Info>, L"Roles", L"about people and the server", "*user=Someone's account, roles and rights(user@?);server=This server;membercount=How many people;avatar=Someone's picture(user@?);serveravatar=Their picture here(user@?);banner=Someone's banner(user@?);serverbanner=Their banner here(user@?);icon=The server's icon;guildbanner=The server's banner;splash=The server's splash;bots=Every bot;boosters=Who boosts;lostboosters=Who stopped boosting;new=Who joined last(count%?);seen=When someone last wrote here(user@);"
        "permissions=What someone may do(user@? channel#?);names=Someone's earlier names(user@?);clearnames=Forget yours;servernames=The server's earlier names;invite=About an invite(code);timediff=Time between two IDs(first second)"},

    {L"invites", '_', As<Invites>, L"Roles", L"who invited whom", "*view=How many someone invited(user@?);leaderboard=Who invited most;who=Who invited someone(user@);codes=Someone's, by invite(user@?);links^S=Every invite there is;bonus add^S=Extra ones for someone(user@ number%);bonus remove^S=Take some(user@ number%);reset^S=From zero, for someone or all(user@?);config^S=How it's set;variables=What works in the message"},

    {L"settings", 'S', As<SettingsCmd>, L"Setup", L"general settings", "*show=What's set here;setup=Make the jail, the mute roles and a mod log;reset=Everything back to the start (asks first);resetcases=Remove every case;staff add=A role that is staff(role&);staff remove=Not any more(role&);staff list=Which roles;award add=A role for boosting(role&);award remove=Not any more(role&);award list=Which roles;auditlog view=Who changed what with the bot(user@?);auditlog entry=One change(number%);auditlog revert=Undo what someone changed(user@ hours%?);auditlog alerts=DM the owner about protection changes(state?{on,off});"
        "filtersnipe=What snipe leaves out(what{links,invites,images});me^_=Your own settings;privacy^_=What the bot keeps about you(delete?{delete});snipeprotect^_=Keep your messages out of snipe(state?{on,off})"},
    {L"config", 'S', As<ConfigCmd>, L"Setup", L"where to start, or how one feature is set", "feature?"},
    {L"prefix", '_', As<Prefix>, L"Setup", L"another prefix, next to the comma", "*view=What works here;set^S=For this server(prefix);remove^S=Only the comma;self=Only for you, everywhere(prefix);selfremove=None for you"},
    {L"welcome", 'S', As<Welcome>, L"Setup", L"greet new members", "add=In a channel, with its own message(channel# text?);remove=Not there any more(channel#?);view=What's sent there(channel#?);list=Every channel;test=Send it now, about you;variables=What works in a message;config=How it's set;reset=As at the start;dm test=Send you the DM;dm config=How the DM is set;dm reset=No DM;ping config=How the ping is set"},
    {L"goodbye", 'S', As<Welcome>, L"Setup", L"say who left", "add=In a channel, with its own message(channel# text?);remove=Not there any more(channel#?);view=What's sent there(channel#?);list=Every channel;test=Send it now, about you;variables=What works in a message;config=How it's set;reset=As at the start"},
    {L"boosts", 'S', As<Welcome>, L"Setup", L"thank for boosts", "add=In a channel, with its own message(channel# text?);remove=Not there any more(channel#?);view=What's sent there(channel#?);list=Every channel;test=Send it now, about you;variables=What works in a message;config=How it's set;reset=As at the start"},
    {L"logs", 'S', As<Logs>, L"Setup", L"what happens here, in a channel", "add=Log to a channel(channel#? event?{all," LOGKINDS "});remove=Stop that(channel#? event?{all," LOGKINDS "});ignore=Don't log someone, or a channel(user@? channel#?);unignore=Log them again(user@? channel#?);ignored=Who isn't logged;color=A colour for one kind(event{" LOGKINDS "} color);colors=Which colours;forum=Each kind in its own forum post(channel#);message=The first message of such a post(event{" LOGKINDS "} text);config=How it's set;reset=Log nothing"},
    {L"autoresponder", 'S', As<AutoResponder>, L"Setup", L"answers to words", "add=Answer a word(trigger |reply);update=Another answer(trigger |reply);remove=Stop answering it(trigger);list=All of them;reset=None;variables=What works in an answer;match=What would answer this(text);raw=An answer as it was typed(trigger);role add=A role the word gives(role& |trigger);role remove=A role the word takes(role& |trigger);role list=Which roles(trigger);"
        "exclusive=Only for a role or in a channel(role&? channel#? |trigger);exclusivelist=Who it's for(trigger);restrict add=Only for a role(role& |trigger);restrict remove=Not for that role(role& |trigger);restrict reset=For everyone(trigger)"},
    {L"alias", 'S', As<Aliases>, L"Setup", L"your own word for a command", "add=Make one(word command);remove=Remove one(word);removeall=Every one for a command(command);view=What it does(word);list=All of them;reset=None"},
    {L"custom", 'S', As<Aliases>, L"Setup", L"commands of your own that say something", "add=Make one(name text);remove=Remove one(name);rename=Call it something else(name to);test=Show it here(name);raw=As it was typed(name);list=All of them;reset=None"},
    {L"stickymessage", 'M', As<Sticky>, L"Setup", L"a message that stays at the bottom", "add=In a channel(channel#? text);set=In this channel(text);remove=Remove it(channel#?);off=Not in this channel;view=What it says(channel#?);list=All of them"},
    {L"imgonly", 'C', As<Sticky>, L"Setup", L"a channel for pictures only", "add=Only pictures, videos and links(channel#?);remove=Everything again(channel#?);on=In this channel;off=Not in this channel;list=Which channels"},
    {L"timer", 'S', As<Timer>, L"Setup", L"a message that repeats", "add=Every so often(channel#? time text);remove=End it(channel#?);view=What it says(channel#?);list=All of them"},
    {L"counter", 'C', As<Counter>, L"Setup", L"a channel whose name counts something", "add=Make one(what{" COUNTS "} type?{voice,text,category});set=Use a channel that's there(channel# what{" COUNTS "});remove=Delete one(channel#);list=All of them;options=What it can count"},
    {L"autothread", 'C', As<AutoThread>, L"Setup", L"a thread under each new message", "add=In a channel(channel# mode?{all,media,text});remove=Not there any more(channel#);name=What they're called(channel# template?);archive=How long a quiet one stays: 1h, 1d, 3d, 1w(channel# time);list=Which channels;reset=Nowhere"},
    {L"publisher", 'C', As<AutoThread>, L"Setup", L"announcements that go out by themselves", "add=In an announcement channel(channel#);remove=Not there any more(channel#);list=Which channels"},
    {L"autopfp", 'S', As<AutoPfp>, L"Setup", L"pictures for a profile, every so often", "add=In a channel(channel# kind{anime,cats});remove=Not there any more(channel#);interval=How often: 2m to 1d(channel# time);list=Which channels;test=One now(channel#?)"},
    {L"starboard", 'S', As<Board>, L"Setup", L"a channel for messages people like", "set=Where, and how many it takes(channel# count%?);add=A board for another emoji(channel# emoji count%);remove=Remove a board(emoji);move=Another channel for it(emoji channel#);emoji=Another emoji for the main one(emoji);threshold=How many it takes(emoji? number%);color=Its colour(emoji? color);selfstar=Count people's own ones(emoji? state?{on,off});jumpurl=A link to the message(emoji? state?{on,off});timestamp=When it was written(emoji? state?{on,off});attachments=Show pictures(emoji? state?{on,off});"
        "lock=Nothing new on it(emoji?);unlock=Open it again(emoji?);ignore=Not from someone, or a channel(user@? channel#?);unignore=Show them again(user@? channel#?);ignored=Who is ignored;message=The text over each one(text?);variables=What works in it;list=Every board;config=How they're set;reset=Remove the main one;"
        "clown set=The same with a clown(channel# count%?);clown emoji=Another emoji for it(emoji);clown threshold=How many it takes(number%);clown color=Its colour(color);clown selfstar=Count people's own ones(state?{on,off});clown jumpurl=A link to the message(state?{on,off});clown timestamp=When it was written(state?{on,off});clown attachments=Show pictures(state?{on,off});clown lock=Nothing new on it;clown unlock=Open it again;clown reset=Remove it"},
    {L"reaction", 'S', As<Reactions>, L"Setup", L"reactions by themselves", "*apply^M=Add some to a message(message emojis);add=To a word(emoji word);remove=Not any more(emoji? word);removeall=Every one for a word(word);clear=None at all;list=All of them;owner=Who made it(word);messages set=To every message in a channel(channel# emoji1 emoji2? emoji3?);messages remove=Not there any more(channel#);messages list=Which channels;"
        "previous add=A word that puts one on the message before(emoji word);previous remove=Not any more(emoji? word);previous removeall=Every one for a word(word);previous clear=None at all;previous list=All of them;previous owner=Who made it(word);noself toggle=Nobody reacts to themselves(state?{on,off});noself bypass=Staff may(state?{on,off});noself exempt=Someone, or a channel, may(target!? channel#?);noself exemptlist=Who may;noself emoji=Watch only some emojis(emoji);noself emojis=Which ones;noself punishment=What happens(what{delete,warn,timeout,jail,kick,ban});noself config=How it's set"},
    {L"emoji", '_', As<Emoji>, L"Setup", L"this server's emojis", "*big=Show one big(emoji);add^E=From a picture or another server(emoji? name? file+?);addmany^E=Several at once(emojis);steal^E=The newest one used here(message? name?);remove^E=Remove one(emoji);removemany^E=Remove several(emojis);rename^E=Give it another name(emoji |name);removeduplicates^E=Remove the ones that are there twice;stats=The most used;info=About the ones in a message(message?);list=Every emoji;extract^E=All of them as a zip"},
    {L"sticker", 'E', As<Sticker>, L"Setup", L"this server's stickers", "add=From a PNG or GIF(name file+? link?);remove=Remove one(name);rename=Give it another name(name |to);cleanup=Plain names for all;tag=The server's link in every name;list=Every sticker;extract=All of them as a zip"},
    {L"soundboard", 'E', As<Sticker>, L"Setup", L"this server's sounds", "add=An MP3 or OGG(name sound+);remove=Remove one(name);list=Every sound"},
    {L"server", 'S', As<Look>, L"Setup", L"this server's look", "icon=Its icon(picture+? link?);banner=Its banner(picture+? link?);splash=The picture behind an invite(picture+? link?);name=Its name(name);clearinvites=Delete every invite (asks first);clearnames=Forget its earlier names"},
    {L"customize", 'S', As<Look>, L"Setup", L"how the bot looks here", "name=What it's called here(name?);avatar=Its picture(picture+? link?);banner=Its banner(picture+? link?);bio=Its bio(text?);reset=As everywhere;theme color=The colour of its answers(color);theme emoji=An emoji before them(emoji);theme view=How they look;theme reset=As at the start"},
    {L"embed", 'M', As<Embeds>, L"Setup", L"messages in a frame", "post=Send one(channel#? code);create=Save one(name |code);send=Send a saved one(name channel#?);list=The saved ones;delete=Delete one(name);copy=The code of a message(message);edit=Change one of the bot's messages(message |code);code=How to write one;variables=What works in it;pages set=Give one arrows for more pages(message);pages add=One more page(message |code);pages update=Change a page(message number% |code);pages remove=Remove a page(message number%);pages delete=Take the arrows away(message);pages list=Which ones have pages;pages reset=None;pages refresh=Put the arrows back(message)"},
    {L"webhook", 'W', As<Webhooks>, L"Setup", L"webhooks", "create=Make one here(name);list=Every one;delete=Delete one(id);send=Write with it(id |text);edit=Change what it wrote(message |text);lock=Only you can use it(id);unlock=Everyone can again(id)"},
    {L"access", 'S', As<Access>, L"Setup", L"who can use which command, and where", "off=Turn a command off(command channel#? target!?);on=Turn it on again(command channel#? target!?);only=Only for a role(command role&);onlyremove=Not for that role any more(command role&);onlyreset=For everyone again(command?);deny=Not for a role(command role&);list=What's off;copy=The same in another channel(from# to#);whitelist add=Someone may anyway(command user@);whitelist remove=Not any more(command user@);whitelist list=Who may;module off=A whole group(module{clips,server,moderation,roles,setup,protection,community,other} channel#?);module on=On again(module{clips,server,moderation,roles,setup,protection,community,other} channel#?);module list=Which are off;"
        "event off=Something the bot does by itself(event{welcome,goodbye,boosts,logs,levels,autoresponder,starboard,filter,reaction,streaks,counting,swear,highlight,repost,quote} channel#?);event on=On again(event{welcome,goodbye,boosts,logs,levels,autoresponder,starboard,filter,reaction,streaks,counting,swear,highlight,repost,quote} channel#?);event list=Which are off;fake add=Rights a role has only with the bot(role& rights);fake remove=Take them(role& rights?);fake list=Which roles;fake reset=None"},
    {L"ignore", 'S', As<Ignore>, L"Setup", L"don't listen to someone, or in a channel", "*add=Ignore(user@? channel#?);remove=Listen again(user@? channel#?);list=Who is ignored"},
    {L"badge", 'S', As<Rewards>, L"Setup", L"thank people who wear the server's tag", "role add=A role for it(role&);role remove=Not that one(role&);role list=Which roles;sync=Look at everyone now;config=How it's set;variables=What works in the message;reset=As at the start"},
    {L"vanity", 'S', As<Rewards>, L"Setup", L"thank people with a text in their status", "role add=A role for it(role&);role remove=Not that one(role&);role list=Which roles;config=How it's set;variables=What works in the message;reset=As at the start"},
    {L"bumpreminder", 'S', As<Config>, L"Setup", L"says when Disboard can be bumped again", "config=How it's set;variables=What works in a message;reset=As at the start"},
    {L"reposter", 'S', As<Config>, L"Setup", L"better previews for social links", "config=How it's set;reset=As at the start"},
    {L"backup", 'A', As<Backup>, L"Setup", L"copies of the roles and channels", "create=Save them(name?);list=Which are saved;view=What's in one(number%?);rename=Give it another name(number% |name);delete=Delete one(number%);restore=Bring back what's gone (asks first)(number%?)"},

    {L"filter", 'S', As<Filter>, L"Protection", L"what can't be written here", "word add=Block a word(word);word remove=Allow it again(word);word list=Which words;word reset=None;word regex=A pattern, or not any more(pattern);word whitelist=A word that's always fine, or not(word);word migrate=Bring Discord's AutoMod up to date;allow=A site that's fine, or not(site);exempt=A role that may(role& filter?{all," KINDS "});exemptlist=Which roles;set=For one channel, or with a punishment(filter{" KINDS "} state{on,off} channel#? do?{delete,warn,timeout,mute,jail,softban,kick,ban} limit%?);clear=Without that(filter{" KINDS "} channel#?);config=How it's set;points view=Someone's points(user@);points clear=Take them(user@);cleanup=Blocked words out of nicknames;automod=What else happens when AutoMod blocks(what{off,warn,timeout,mute,jail,kick,ban})"},
    {L"antinuke", 'A', As<AntiNuke>, L"Protection", L"stops mods who wreck the server", "trust=Leave someone alone(user@);untrust=Watch them again(user@);admin add=Someone who can change this(user@);admin remove=Not any more(user@);admins=Who can;list=What's watched, and who is trusted;config=How it's set;reset=As at the start"},
    {L"antiraid", 'S', As<AntiRaid>, L"Protection", L"sends raids and new accounts away", "raid^K=Everyone who joined lately (asks first)(time what{kick,ban});whitelist add=Let someone in once(user@);whitelist remove=Check them(user@);whitelist list=Who is let in;state=The raid is over;config=How it's set;reset=As at the start"},
    {L"honeypot", 'S', As<Honeypot>, L"Protection", L"a bait channel for spam bots", "*add=In a channel(channel# what?{softban,kick,ban,timeout,jail});remove=Not there any more(channel#);list=Which channels;reset=None"},
    {L"invoke", 'S', As<Invoke>, L"Protection", L"your own words for punishments", "*set=What the DM or the answer says(punishment{" PUNISHMENTS "} where{dm,message} text);remove=The bot's own words(punishment{" PUNISHMENTS "} where{dm,message});view=What it says(punishment{" PUNISHMENTS "} where{dm,message});list=All of them;reset=Both for one(punishment{" PUNISHMENTS "});channel=Where the answer goes(punishment{" PUNISHMENTS "} channel#? off?{off});variables=What works in it"},
    {L"appeal", 'S', As<Appeals>, L"Protection", L"banned people can ask to come back", "setup=Turn it on, in a channel(channel#?);pending=Which ones wait;form add=One more question(question);form remove=Not that one(question);form list=The questions;config=How it's set;variables=What works in a message;reset=As at the start"},

    {L"levels", '_', As<Levels>, L"Community", L"levels for chatting", "*rank=Your level, or someone's(user@?);leaderboard=The highest levels(which?{weekly,monthly,voice});messages=Announce yours, or not(state?{on,off});config^S=How it's set;cleanup^S=Forget people who left;role add^S=A role for a level(level% role&);role update^S=The same role for another level(level% role&);role remove^S=No role for it(level%);role list=Which roles;role sync^S=Put everyone's right;xp set^S=Someone's XP(user@ amount%);xp remove^S=Take some(user@ amount%);xp level^S=Someone's level(user@ level%);xp event^S=More XP for a while(times time?);xp ignore^S=None for a role or in a channel(role&? channel#?);xp ignored^S=Where there's none;"
        "reset all^S=Everyone's (asks first);reset user^S=Someone's(user@);board weekly=This week;board monthly=This month;board graph=How many are at each level;board hide=Not you;board unhide=You again;milestone add^S=A special level(level% role&?);milestone remove^S=Not any more(level%);milestone list=Which ones;multiplier add^S=More for a role or in a channel(target!? channel#? times);multiplier remove^S=As usual(target!? channel#?);multiplier list=Which ones;live text^S=A leaderboard that stays up to date(channel#?);live voice^S=The same for voice(channel#?);live remove^S=Stop one(which{text,voice,streaks});live list^S=Which ones;"
        "card background=Behind your rank card(picture+? link?);card color=Your rank card's colour(color?);card theme=A ready colour(theme{blue,rose,mint,gold,violet,mono});card serverbackground^S=Behind everyone's(picture+? link?)"},
    {L"streaks", '_', As<Streaks>, L"Community", L"days in a row that someone writes", "*stats=Yours, or someone's(user@?);leaderboard=The longest ones;claim=Two restores a month;restore=Bring back a lost one;board^S=A list that stays up to date(channel#?);preview^S=How the message looks;variables=What works in it;config^S=How it's set"},
    {L"counting", '_', As<Counting>, L"Community", L"counting up together", "*stats=How someone does(user@?);leaderboard=Who counts most;set^S=The number it's at(number%);reset^S=From 1, for everyone;variables=What works in the message;config^S=How it's set"},
    {L"swear", '_', As<Swears>, L"Community", L"a swear jar", "*profile=How often someone did(user@?);leaderboard=Who does most;reset^S=Empty someone's, or all(user@?);variables=What works in the message;config^S=How it's set"},
    {L"birthday", '_', As<Birthday>, L"Community", L"birthdays", "*view=Yours, or someone's(user@?);set=When yours is(date);list=All of them;celebrate^S=Only people with a role(role&);celebrated^S=Which roles;config^S=How it's set"},
    {L"confessions", '_', As<Confessions>, L"Community", L"messages without a name", "*send=Say something(text);panel^S=Post the button for it;remove^S=No more of them;block^S=Whoever wrote one can't any more(number%);unblock^S=They can again(number%);delete^S=Delete one(number%);author^S=Who wrote it(number%);emojis set^S=Votes on each(up down?);emojis view=Which votes;emojis reset^S=Thumbs;words add^S=A word that can't be in one(word);words remove^S=Allow it again(word);words list^S=Which words;words reset^S=None;category add^S=A word that sends it elsewhere(name channel#);category remove^S=Not any more(name);category list=Which ones;variables=What works in the title;config^S=How it's set;reset^S=As at the start"},
    {L"suggest", '_', As<Suggest>, L"Community", L"suggest something", "*create=Your idea(idea);approve^S=Yes(number% reason?);deny^S=No(number% reason?);consider^S=Maybe(number% reason?);progress^S=It's being done(number% reason?);reset^S=Open again(number%);reply^S=Say something about it(number% text);reactions^S=Which votes(up down);ignore^S=Someone can't, or can again(target!);ignored^S=Who can't;config^S=How it's set"},
    {L"tags", '_', As<Tags>, L"Community", L"saved texts", "*use=Show one(name);add^M=Save one(name |text? file+?);remove=Remove one(name);random=Any of them;search=With a word in it(word);info=Who made it(name);list=All of them"},
    {L"afk", '_', As<Afk>, L"Community", L"say that you're away", "*set=Whoever pings you is told(reason?);off=You're back;mentions=Who pinged you"},
    {L"remind", '_', As<Remind>, L"Community", L"be reminded of something", "*add=In a while(time text);list=Yours;remove=Not that one(number%)"},
    {L"highlight", '_', As<Highlight>, L"Community", L"a DM when someone says a word", "add=Watch a word(word);remove=Not that one(word);list=Yours;reset=None;ignore=Not from someone, or a channel(user@? channel#?);ignored=Who doesn't count"},
    {L"poll", 'M', As<Poll>, L"Community", L"ask people something", "*create=Discord's own poll(time? question |answer1? |answer2? |answer3? |answer4? |answer5?);quick=Thumbs up or down(question)"},
    {L"partner", '_', As<Partner>, L"Community", L"partnerships with other servers", "setup^S=Count them in a channel(channel# log#?);stats=Someone's(user@?);leaderboard=Who made most;history=The latest(user@?);remove^S=Forget one(number%);reset^S=Forget them all;channel add^S=One more channel(channel#);channel remove^S=Not that one(channel#);channel list=Which channels;managers add^S=Who makes them(target!);managers remove^S=Not them(target!);managers list=Who does;roles add^S=A role for a partner level(level% role&);roles remove^S=None for it(level%);roles list=Which roles;variables=What works in the message;config^S=How it's set"},

    {L"giveaway", 'S', As<Gives>, L"Server", L"start a giveaway", "*panel=Pick everything in a panel(prize?);start=In one line(channel#? time winners% prize);end=Draw it now(message?);reroll=Draw other winners(message? winners%?);cancel=Nobody wins(message?);list=What's running;award=What winners get by DM(message? text);blacklist=A role that can't enter, or can again(role&?);setmax=A role that counts more than once(role& times%);dmwinners=DM the winners(state?{on,off});dmcreator=DM the host(state?{on,off});claimtime=How long they have to claim it(time);template=What new ones say(text?);message=What's said when someone wins(text?);variables=What works in it;"
        "preset save=Save how they look(name |text?);preset list=Which are saved;preset remove=Remove one(name);edit prize=Another prize(message? prize);edit winners=How many(message? winners%);edit duration=When it ends(message? time);edit description=A text under the prize(message? text);edit color=Its colour(message? color);edit image=A big picture(message? link? file+?);edit thumbnail=A small picture(message? link? file+?);edit host=Who gives it(message? user@);edit roles=Roles for the winners(message? role&);edit requiredroles=Roles they need(message? role&);edit minlevel=The lowest level(message? level%);edit maxlevel=The highest level(message? level%);edit age=How old the account has to be(message? days%);edit stay=How long they've been here(message? days%)"},
    {L"ticket", '_', As<TicketDo>, L"Server", L"tickets", "setup^S=A panel with up to 5 options;new=Where to open one;claim=Take care of this one;unclaim=Let someone else;close=Close this one(reason?);requestclose=Ask whether it can be closed(time? reason?);reopen=Open it again;delete=Delete it now;move=Into another category(category#);transfer=To another team(option);add=Let someone in(target!);remove=Take them out(target!);transcript=Its messages as a file;reply=Send a saved reply(name);open^S=For someone(user@ reason?);request^S=Ask someone to open one(user@ reason?);list^S=Which are open(which?{all,open,closed,claimed,mine,waiting,quiet});"
        "set name=This channel's name(name);set priority=How urgent(level{low,normal,high,urgent});set subject=What it's about(subject);set reason=Why it's closed(text);set case=One of their cases(number%);notes add=A note only mods see(text);notes list=The notes;panel create^S=A panel with a name(name title?);panel channel^S=Where it's posted(panel channel#);panel category^S=Where its tickets open(panel category#);panel text^S=What it says(panel text);panel send^S=Post it, or bring it up to date(panel);panel delete^S=Delete it(panel);panel list^S=All of them;panel import^S=Take over the one from ,ticket setup(name);panel statusboard^S=Open tickets, always up to date(channel#?);panel statusboardoff^S=Without that;"
        "option add^S=One more button(panel option label? |about?);option remove^S=Not that one(panel option);option list^S=Its buttons(panel);option support^S=Who answers(panel option role1& role2&? role3&?);option category^S=Where they open(panel option category#);option form^S=Questions first, or none(panel option form);option closeonleave^S=Say when the person leaves(panel option state{on,off});form create^S=Questions before a ticket opens(name title?);form delete^S=Delete it(form);form list^S=All of them;form fieldadd^S=One more question(form kind{short,long} question);form fieldremove^S=Not that one(form number%);form fields^S=Its questions(form);"
        "saved add^S=A reply for later(name |text);saved remove^S=Remove one(name);saved list^S=All of them;automation add^S=Something that happens by itself(name when{quiet,open,word} what? |do);automation remove^S=Remove one(name);automation on^S=On again(name);automation off^S=Off for now(name);automation list^S=All of them;staff stats^S=How many, how long(user@?);staff leaderboard^S=Who closes most(days%?);staff analytics^S=The last days in numbers(days%?);staff history^S=Someone's tickets(user@);staff blacklist^S=Someone can't open any, or can again(target!?);staff trainee^S=Sees them, but can't write(target!);staff untrainee^S=Not any more(target!);staff trainees^S=Which ones;staff profile^M=What's said when you claim one(text?);staff profiles^S=Everyone's"},
    {L"vc", '_', As<Voice>, L"Server", L"voice channels that people make themselves", "lock=Only permitted people can join;unlock=Everyone can join again;hide=Only permitted people see it;reveal=Everyone sees it again;limit=How many people fit(people%);rename=Give it another name(name);permit=Let someone or a role in(user!);reject=Keep someone or a role out(user!);bitrate=How good it sounds, 8 to 96(kbps%);transfer=Give it to someone who is in it(user@);claim=Take it over when its owner has left;info=Owner, people, limit;delete=Delete it;status=The line under its name(text?);role=A role for whoever is in it(role&? off?{off});music=Only for listening(state{on,off});setup^C=Make the first channels;sendinterface^C=The panel, here;config^C=How it's set;reset^C=Delete all of it"}};
const Extra* More(const std::wstring& name) { for (auto& x : kMore) if (name == x.name) return &x; return nullptr; }
const std::vector<std::wstring>& Names() { static const auto* v = [] { auto* o = new std::vector<std::wstring>(std::begin(kNames), std::end(kNames)); for (auto& x : kMore) if (std::find(o->begin(), o->end(), x.name) == o->end()) o->push_back(x.name); return o; }(); return *v; }

// ---------------------------------------------------------------- what else people type, mostly from bleed and greed: "theirs>ours". The longest one that fits; then again, until nothing fits
const wchar_t kPaths[] = LR"(warn add>warn
warn list>case warnings
warnings>case warnings
history>case history
history view>case view
history remove>case remove
history removeall>case clear
case removeall>case clear
case recentbans>bans recent
case notes menu>case notes list
case proof menu>case proof list
note>case notes add
notes>case notes list
notes add>case notes add
notes remove>case notes remove
notes clear>case notes clear
notes list>case notes list
modstats>case stats
moderationhistory>case by
caselog>case view
reason>case reason
proof>case proof list
proof add>case proof add
proof set>case proof set
proof remove>case proof remove
proof list>case proof list
proof view>case proof list
tempban>bans temp
softban>bans soft
hardban>bans hard
hardban list>bans hardlist
unban user>unban
unban all>bans all
unban cancel>bans cancel
unbanall>bans all
unbanall cancel>bans cancel
ban purge>bans days
ban recent>bans recent
recentban>bans new
raid>antiraid raid
rename>nick set
nickname>nick set
forcenick>nick force
forcenickname>nick force
forcenickname set>nick force
forcenickname remove>nick unforce
forcenickname list>nick list
unjail>jail remove
jaillist>jail list
unmute>mute remove
imute>mute image add
iunmute>mute image remove
rmute>mute reaction add
runmute>mute reaction remove
setupmute>mute setup
timeout>time
timeout add>time
timeout remove>mute untimeout
timeout list>mute timeouts
untimeout>mute untimeout
snipe message>snipe deleted
snipe edit>snipe edited
editsnipe>snipe edited
reactionsnipe>snipe reaction
reactionhistory>snipe history
reaction history>snipe history
clearsnipe>snipe clear
snipeprotect>settings snipeprotect
lock>lockdown channel
lock all>lockdown all
unlock>lockdown unlock
unlock all>lockdown unlockall
hide>channel hide
unhide>channel unhide
files>channel files
revokefiles>channel files
channel revokefiles>channel files
talk>channel talk
slowmode>channel slowmode
topic>channel topic
pin>channel pin
unpin>channel unpin
pins>channel pins
pins set>channel pins on
firstmessage>channel firstmessage
channelinfo>channel info
naughty>channel naughty
moveall>channel moveall
drag>channel drag
thread>channel thread
thread watch list>channel thread watchlist
channel nuke>nuke
channel poll>poll
channel quickpoll>poll quick
purge chat>purge
role add>roles give
role user>role
role remove>roles take
role create>roles create
role delete>roles delete
role edit>roles rename
role icon>roles icon
role clear>roles unset
role mentionable>roles mention
role hoist>roles hoist
role color>roles color
role color set>roles color
role color gradient>roles gradient
role topcolor>roles topcolor
role restore>roles restore
role stripstaff>roles strip
role temproles>temprole list
role cancel>roles all cancel
role humans>roles all humans
role humans add>roles all humans
role humans remove>roles all nohumans
role bots>roles all bots
role bots add>roles all bots
role bots remove>roles all nobots
role has>roles all hasadd
role has add>roles all hasadd
role has remove>roles all hasremove
role everyone>roles all everyone
roles everyone>roles all everyone
roles humans>roles all humans
roles bots>roles all bots
roles clear>roles all clear
roles cancel>roles all cancel
stripstaff>roles strip
dump>roles has
members>roles has
inrole>roles has
roleinfo>roles info
autorole buttonrole>buttonrole
autorole reactionrole>reactionrole
autorole stickyrole>stickyrole
autorole dropdownrole>buttonrole dropdown
dropdownrole>buttonrole dropdown
buttonrole builder>buttonrole panel
buttonrole help>cmds buttonrole
reactionrole builder>reactionrole setup
reactrole>reactionrole
reactrolesetup>reactionrole setup
reactionrole help>cmds reactionrole
boosterrole off>boosterrole setup off
boosterrole sync>boosterrole cleanup
boosterrole award unset>boosterrole awardoff
boosterrole award view>boosterrole awardview
boosterrole clear>boosterrole icon off
boosterrole share set>boosterrole share
boosterrole link>boosterrole include
boosterrole share max>boosterrole shares max
boosterrole share limit>boosterrole shares limit
boosterrole share list>boosterrole shares list
boosterrole share remove>boosterrole shares leave
br>boosterrole
userinfo>info user
serverinfo>info server
membercount>info membercount
avatar>info avatar
av>info avatar
serveravatar>info serveravatar
banner>info banner
serverbanner>info serverbanner
guildicon>info icon
guildbanner>info guildbanner
splash>info splash
bots>info bots
boosters>info boosters
boosters lost>info lostboosters
newmembers>info new
seen>info seen
permissions>info permissions
names>info names
clearnames>info clearnames
gnames>info servernames
cleargnames>server clearnames
inviteinfo>info invite
timediff>info timediff
clearinvites>server clearinvites
invites clear>server clearinvites
invites list>invites links
config invites list>invites links
config invites clear>server clearinvites
settings config>settings show
settings guild>settings show
settings baserole>boosterrole base
settings jail>settings jail channel
settings jail config>settings show
settings jailmsg>settings jail message
settings jailrole>settings jail role
settings jailroles>settings jail roles
settings joinlogs>logs members
settings modlog>logs mod
modlog>logs mod
settings staff menu>settings staff list
autonick>settings autonick
greedlog>settings auditlog
auditlog>settings auditlog
setup>settings setup
start>config
configure>config
config setup>settings setup
config welcome>welcome
config goodbye>goodbye
config boosts>boosts
config reposter>reposter config
config set icon>server icon
config set splash>server splash
config set banner>server banner
config customize>customize
config webhook>webhook
config stickymessage>stickymessage
config imgonly>imgonly
config alias>alias
config embed>embed
config embed preview>embed send
config embed code>embed copy
config component>embed
config component preview>embed send
config component code>embed copy
config clearsnipe>snipe clear
config soundboard>soundboard
seticon>server icon
setbanner>server banner
setsplashbackground>server splash
welcome setup>welcome config
welcome channels>welcome list
welcome channels add>welcome add
welcome channels message>welcome add
welcome channels remove>welcome remove
welcome channels list>welcome list
leave>goodbye
goodbye setup>goodbye config
goodbye channels>goodbye list
goodbye channels add>goodbye add
goodbye channels message>goodbye add
goodbye channels remove>goodbye remove
goodbye channels list>goodbye list
boost>boosts
joindm>welcome dm
pingonjoin>welcome ping
log>logs
logs view>logs config
logs menu>logs config
logs ignore add>logs ignore
logs ignore remove>logs unignore
logs ignore list>logs ignored
logs color list>logs colors
tracking add>logs usernames
tracking list>logs config
tracking remove>logs usernames off
tracking username channel>logs usernames
autoresponder list tickets>ticket automation list
autoresponder role add list>autoresponder role list
autoresponder role remove list>autoresponder role list
autoresponder exclusive list>autoresponder exclusivelist
sticky>stickymessage
automation leaderboard config>levels live list
automation pagination>embed pages
automation pins config>channel pins config
automation publisher>publisher
automation timer>timer
automation counter>counter
counters>counter
timers>timer
pagination>embed pages
pagination restorereactions>embed pages refresh
embed preview>embed send
createembed>embed post
editembed>embed edit
embedcode>embed copy
ce>embed post
clownboard>starboard clown
clownboard ignore>starboard ignore
clownboard ignore list>starboard ignored
clownboard config>starboard config
starboard ignore list>starboard ignored
starboard message reset>starboard message reset
starboard message view>starboard message view
autoreact>reaction
autoreact list>reaction list
autoreact reset>reaction clear
reaction deleteall>reaction removeall
reaction noselfreact>reaction noself config
reaction previousreact>reaction previous
previousreact>reaction previous
previousreact deleteall>reaction previous removeall
noselfreact>reaction noself
noselfreact exempt list>reaction noself exemptlist
noselfreact emoji list>reaction noself emojis
emoji information>emoji info
emotes>emoji list
jumbo>emoji big
addemote>emoji add
extractemotes>emoji extract
extractstickers>sticker extract
fakepermissions>access fake
access fakepermissions>access fake
enablecommand>access on
enablecommand all>access on
disablecommand>access off
disablecommand all>access off
disablecommand list>access list
enableevent>access event on
enableevent all>access event on
disableevent>access event off
disableevent all>access event off
disableevent list>access event list
enablemodule>access module on
enablemodule all>access module on
disablemodule>access module off
disablemodule all>access module off
disablemodule list>access module list
copydisabled>access copy
access command set>access off
access command all>access off
access command list>access list
access module set>access module off
access module all>access module off
access event set>access event off
access event all>access event off
access restrict add>access only
access restrict remove>access onlyremove
access restrict menu>access list
restrictcommand>access only
restrictcommand add>access only
restrictcommand remove>access onlyremove
restrictcommand reset>access onlyreset
restrictcommand list>access list
restrict>access list
restrict allow>access only
restrict deny>access deny
restrict remove>access onlyremove
restrict reset>access onlyreset
restrict list>access list
disable>access off
disable channel>access off
disable list>access list
disable reset>access on
disable role>access deny
disable whitelist>access whitelist
enable>access on
badge message view>badge message
bumpreminder message view>bumpreminder message
bumpreminder thankyou view>bumpreminder thankyou
filter add>filter word add
filter remove>filter word remove
filter list>filter word list
filter reset>filter word reset
filter words>filter word set
filter regex>filter word regex
filter whitelist>filter word whitelist
filter wordmigrate>filter word migrate
filter links whitelist>filter allow
filter snipe>settings filtersnipe
filter exempt list>filter exemptlist
filter invites exempt>filter exempt invites
filter invites exempt list>filter exemptlist
filter massmention exempt>filter exempt massmention
filter massmention exempt list>filter exemptlist
filter spoilers exempt>filter exempt spoilers
filter spoilers exempt list>filter exemptlist
filter links exempt>filter exempt links
filter links exempt list>filter exemptlist
filter emoji exempt>filter exempt emoji
filter emoji exempt list>filter exemptlist
filter musicfiles exempt>filter exempt musicfiles
filter musicfiles exempt list>filter exemptlist
filter spam exempt>filter exempt spam
filter spam exempt list>filter exemptlist
filter caps exempt>filter exempt caps
filter caps exempt list>filter exemptlist
filter points member>filter points view
filter names config>filter names
filter names cleanup>filter cleanup
filter mentions>filter massmention
automod>filter
antinuke whitelist>antinuke trust
antinuke whitelist add>antinuke trust
antinuke whitelist remove>antinuke untrust
antiraid whitelist view>antiraid whitelist list
antiraid joins>antiraid massjoin
invoke clear>invoke remove
backup save>backup create
backup load>backup restore
level>levels
lvl>levels
rank>levels rank
leaderboard>levels leaderboard
lb>levels leaderboard
levels add>levels role add
levels role>levels role add
levels remove>levels role remove
levels update>levels role update
levels roles>levels role list
levels sync>levels role sync
levels lock>levels off
levels unlock>levels on
levels ignore>levels xp ignore
levels list>levels xp ignored
levels set>levels xp level
levels setxp>levels xp set
levels removexp>levels xp remove
levels setlevel>levels xp level
setxp>levels xp set
removexp>levels xp remove
setlevel>levels xp level
levels event>levels xp event
levels reset>levels reset all
levels message view>levels message
levels leaderboard view>levels leaderboard
levels leaderboard rename>levels board title
levels weekly>levels board weekly
levels monthly>levels board monthly
levels graph>levels board graph
levels hide>levels board hide
levels unhide>levels board unhide
levels dm>levels messagemode dm
levels card>levels card on
levels cardbackground>levels card serverbackground
levels cardbranding>levels card branding
rankcard>levels card
live>levels live
streaks edit>streaks config
counting edit>counting config
swear edit>swear config
birthday lock>birthday off
birthday unlock>birthday on
birthday celebrate list>birthday celebrated
confess>confessions send
confessions add>confessions on
confessions mute>confessions block
confessions unmute>confessions unblock
confessions blacklist>confessions words
confessions message reset>confessions message off
confessions message view>confessions message
suggest set>suggest channel
suggestions>suggest channel
suggest lock>suggest off
suggest unlock>suggest on
suggest ignore list>suggest ignored
suggest review channel>suggest reviewchannel
tag>tags
reminders>remind list
reminder>remind
highlight ignore list>highlight ignored
quickpoll>poll quick
giveaways>giveaway
gw>giveaway
giveaway message reset>giveaway message reset
giveaway message view>giveaway message view
tickets>ticket
ticketsetup>ticket setup
ts>ticket setup
ticket closerequest>ticket requestclose
ticket reason>ticket set reason
ticket rename>ticket set name
ticket priority>ticket set priority
ticket subject>ticket set subject
ticket case>ticket set case
ticket note>ticket notes add
ticket deny>ticket remove
ticket allow>ticket add
ticket access>ticket add
ticket all>ticket list all
ticket list claimed>ticket list claimed
ticket list closed>ticket list closed
ticket list mine>ticket list mine
ticket list open>ticket list open
ticket list quiet>ticket list quiet
ticket list user>ticket list user
ticket list waiting>ticket list waiting
ticket menu>ticket panel list
ticket forms>ticket form list
ticket resend>ticket panel send
ticket stats>ticket staff stats
ticket status>ticket staff stats
ticket history>ticket staff history
ticket leaderboard>ticket staff leaderboard
ticket analytics>ticket staff analytics
ticket blacklist>ticket staff blacklist
ticket profile>ticket staff profile
ticket profiles>ticket staff profiles
ticket trainee grant>ticket staff trainee
ticket trainee revoke>ticket staff untrainee
ticket trainee list>ticket staff trainees
ticket savedreply>ticket saved
ticket statusboard post>ticket panel statusboard
ticket statusboard remove>ticket panel statusboardoff
ticket automation toggle>ticket automation on
voicemaster>vc
voice>vc
vcsetup>vc setup
vcs>vc setup
vc ghost>vc hide
vc unghost>vc reveal
vc category private>vc privatecategory
vc configuration>vc info
vc menu>vc config
vc join>vc joinrole
vc join role>vc joinrole
help>cmds)";
std::wstring Canon(const std::wstring& t) {   // the words at the start of a command, without its comma, as ours; the rest stays as it was typed
    static const auto* all = [] { auto* m = new std::map<std::wstring, std::wstring>; for (auto& l : Split(kPaths, L'\n')) { const size_t c = l.find(L'>'); (*m)[l.substr(0, c)] = l.substr(c + 1); } return m; }();
    std::wstring now = t; if (t.empty() || iswspace(t[0])) return t;
    for (int again = 0; again < 4; again++) {
        std::vector<std::wstring> words; std::vector<size_t> ends; for (size_t a = 0; a < now.size() && words.size() < 5;) { const size_t e = std::min(now.find_first_of(L" \t\n", a), now.size()); if (e > a) { words.push_back(Low(now.substr(a, e - a))); ends.push_back(e); } a = e + 1; }
        if (words.empty()) break; size_t least = 0; if (const Extra* x = More(words[0]); x && words.size() > 2) { const std::string two = U8(words[1] + L" " + words[2]); const auto& subs = Subs(*x); least = std::any_of(subs.begin(), subs.end(), [&](auto& s) { return s.name == two; }) ? 3 : 0; }   // ours already: only a longer one of theirs can still be meant
        bool hit = false;
        for (size_t n = words.size(); n > least && !hit; n--) { std::wstring k; for (size_t i = 0; i < n; i++) k += (i ? L" " : L"") + words[i]; auto it = all->find(k); if (it == all->end() || it->second == k) { if (it != all->end()) return now; continue; } now = it->second + now.substr(ends[n - 1]); hit = true; }
        if (!hit) break;
    }
    return now;
}
// The / menu has only what it had before bleed's and greed's commands came in: kNames, /ticketsetup and /vcsetup. Those are typed (the user's wish).
std::string MoreSlash() {
    auto cap = [](std::string s) { if (!s.empty()) s[0] = (char)toupper((unsigned char)s[0]); return s; };
    auto args = [&](const SubSpec& s) {
        std::vector<std::string> v; for (auto& a : s.args) v.push_back(Ob({{"type", std::to_string(a.type)}, {"name", Js(a.name)}, {"description", Js(a.type == 6 || a.type == 9 ? "Who" : cap(a.name))}, {"required", a.must ? "true" : ""}}));
        return Ar(v);
    };
    std::string o;
    for (auto& x : kMore) {
        if (std::none_of(std::begin(kNames), std::end(kNames), [&](auto n) { return !wcscmp(n, x.name); })) continue;
        const bool vc = !wcscmp(x.name, L"vc"); std::vector<std::string> v;   // the others: the part that's meant when none is typed
        if (vc) for (auto& s : Subs(x)) if (strstr(" lock unlock hide reveal limit rename permit transfer claim info delete ", (" " + s.name + " ").c_str())) v.push_back(Ob({{"type", "1"}, {"name", Js(s.name)}, {"description", Js(s.about)}, {"options", args(s)}}));
        o += "," + Ob({{"type", "1"}, {"name", Jw(x.name)}, {"description", Js(cap(U8(x.what)))}, {"integration_types", "[0]"}, {"contexts", "[0]"}, {"default_member_permissions", x.need ? Num64(x.need) : ""}, {"options", vc ? Ar(v) : args(Subs(x)[0])}});
    }
    return o;
}

// ---------------------------------------------------------------- buttons: what asked first, roles, pages, suggestions, confessions, tickets, appeals
void MorePress(Bot& b, const J& d, const std::vector<std::string>& w) {
    const std::string &k = w[0], &what = w[1], g = d["guild_id"].s, me = UserOf(d); if (k == "ap") return AppealPress(b, d, w);
    if (k == "cf") { if (what == "open") return Prompt(b, d, "cf send", "Confess", {Ask("What do you want to say?", "It's posted without your name", TextBox("text", true, 3500, true))}); return Whisper(b, d, Confess(b, g, me, W(Filled(d, "text")["value"].s))); }
    if (k == "pn") { const std::string id = d["message"]["id"].s; std::wstring t = Conf(g, "paged:" + id); const std::wstring ch = Word(t); const auto pages = Under(g, "page:" + id + ":"); if (pages.empty()) return Whisper(b, d, L"It has no more pages."); const int n = (int)pages.size(), at = (std::max(1, _wtoi(t.c_str())) - 1 + (what == "next" ? 1 : n - 1)) % n; SetConf(g, "paged:" + id, ch + L" " + N(at + 1), true); std::string m = Body(Words(b, g, pages[(size_t)at].second, Asker(d)), ""); if (m.find("\"embeds\"") == std::string::npos) m += ",\"embeds\":[]"; return Back(b, d, 7, m + "}"); }
    Place p = Where(b, d); if (!p.ok) return Whisper(b, d, Why(b, d, p.code));
    if (k == "rr" || k == "rm") {   // everyone may, so what the role can do is looked at again: it may have got rights since the panel was made
        const auto mine = Strs(d["member"]["roles"]); auto good = [&](const std::string& id) { const J& r = RoleById(p, id); return r.t == J::Obj && !r["managed"].b && !(strtoull(r["permissions"].s.c_str(), nullptr, 10) & kModRights); }; const std::string path = "/guilds/" + g + "/members/" + me + "/roles/";
        if (k == "rr") { const J& r = RoleById(p, what); if (!good(what)) return Whisper(b, d, r.t != J::Obj ? L"That role is gone." : L"That role has mod rights now, so a button can't give it."); const bool has = Has(mine, what); const int code = b.Rest(has ? "DELETE" : "PUT", path + what, ""); return Whisper(b, d, code / 100 != 2 ? Why(b, d, code) : (has ? L"You no longer have **" : L"You have **") + Md(W(r["name"].s)) + (has ? L"**." : L"** now.")); }
        Hush(b, d); const auto want = Strs(d["data"]["values"]); int give = 0, take = 0; std::function<void(const J&)> look = [&](const J& c) { if (c["custom_id"].s == "rm pick") for (auto& o : c["options"].a) { const std::string id = o["value"].s; if (!good(id) || Has(mine, id) == Has(want, id)) continue; (Has(want, id) ? give : take) += b.Rest(Has(want, id) ? "PUT" : "DELETE", path + id, "") / 100 == 2; } for (auto& y : c["components"].a) look(y); }; for (auto& c : d["message"]["components"].a) look(c); b.Rest("PATCH", "/webhooks/" + b.app + "/" + d["token"].s + "/messages/@original", Instead(Msg(Say(L"You got " + N(give) + L" and lost " + N(take) + L" roles.").e)) + "}"); return;
    }
    auto needs = [&](char right) { const Right& r = RightOf(right); if ((p.can & r.bit) == r.bit) return true; Whisper(b, d, L"You need the **" + std::wstring(r.name) + L"** right in this server for that."); return false; };
    if (k == "rs") return needs('R') ? ReactPress(b, d, w, p) : void();
    if (k == "sg") { if (!needs('S') || w.size() < 3) return; const int n = atoi(w[2].c_str()); if (Conf(g, IdeaKey(n)).empty()) return Whisper(b, d, L"That suggestion is too old."); if (what == "show") { const int code = PostIdea(b, g, n); return Swap(b, d, code == 200 ? L"Suggestion #" + N(n) + L" is up, says " + At(me) + L"." : Why(b, d, code)); } if (what == "drop") { SetConf(g, IdeaKey(n), L""); return Swap(b, d, L"Suggestion #" + N(n) + L" was thrown away by " + At(me) + L"."); } Back(b, d, 6); return Judge(b, g, n, what, me, nullptr); }
    if (k == "gc") {   // claim a prize: gc <message of the giveaway>
        const std::string key = "claim:" + (w.size() > 2 ? w[2] : ""); std::wstring t = Conf(g, key); const size_t at = t.find(W(me)); if (at == std::wstring::npos) return Whisper(b, d, t.empty() ? L"It's too late to claim it." : L"You didn't win this one, or you claimed it already."); t.erase(at, me.size()); if (Split(t.substr(t.find(L' ') + 1), L' ').empty()) t.clear(); SetConf(g, key, t); return Whisper(b, d, L"It's yours. Congratulations!"); }
    if (what == "role") {
        if (!needs('R') || w.size() < 3) return; const std::wstring no = RoleNo(b, p, RoleById(p, w[2])); if (!no.empty()) return Whisper(b, d, no);
        Swap(b, d, L"Deleting..."); const int code = b.Rest("DELETE", "/guilds/" + g + "/roles/" + w[2], ""); return Tell(b, d, code / 100 == 2 ? L"The role **" + Md(W(RoleById(p, w[2])["name"].s)) + L"** is gone." : Why(b, d, code));
    }
    if (what == "reset") { if (!needs('S')) return; if (!p.boss) return Whisper(b, d, L"Only the owner of this server can do that."); { Kept s; auto& c = s->conf[g]; std::erase_if(c, [](auto& y) { return Audited(y.first); }); s->autorole.erase(g); s->Save(); } SyncFilters(b, d, g); return Swap(b, d, L"Every setting is back to how it was at the start."); }
    if (what == "xp") { if (!needs('S')) return; { Kept s; auto& c = s->conf[g]; std::erase_if(c, [](auto& y) { for (auto q : {"xp:", "vxp:", "wxp:", "mxp:"}) if (y.first.rfind(q, 0) == 0) return true; return false; }); s->Save(); } return Swap(b, d, L"Everyone starts at level 0."); }
    if (what == "invites" || what == "unban") {
        const bool un = what == "unban"; if (!needs(un ? 'B' : 'S')) return; Swap(b, d, L"Working on it..."); int n = 0; std::string out; if (un) SetConf(g, "unbanning", L"1");
        for (int page = 0; page < 20 && !b.stop; page++) {
            const int code = b.Rest("GET", "/guilds/" + g + (un ? "/bans?limit=1000" : "/invites"), "", &out); if (code != 200) return Tell(b, d, Why(b, d, code)); const J all = ParseJson(out); int done = 0;
            for (auto& x : all.a) { if (b.stop || (un && Conf(g, "unbanning").empty())) break; const std::string id = x["user"]["id"].s; if (un) { SetConf(g, "ban:" + id, L"", true); SetConf(g, "hard:" + id, L"", true); } done += b.Patient("DELETE", un ? "/guilds/" + g + "/bans/" + id : "/invites/" + Url(W(x["code"].s))) / 100 == 2; }
            n += done; if (!done || !un || all.a.size() < 1000 || Conf(g, "unbanning").empty()) break;
        }
        SetConf(g, "unbanning", L""); return Tell(b, d, un ? L"Unbanned " + N(n) + L" people." : L"Deleted " + N(n) + L" invites.");
    }
    if (what == "raid" && w.size() > 3) {
        const bool ban = w[3] == "ban"; if (!needs(ban ? 'B' : 'K')) return; Swap(b, d, L"Working on it..."); const std::string since = Iso(_atoi64(w[2].c_str())).substr(0, 19); int n = 0;
        for (auto& m : Members(b, g)) { const std::string id = m["user"]["id"].s; if (b.stop || m["joined_at"].s.substr(0, 19) < since || m["user"]["bot"].b || id == me || id == p.g["owner_id"].s || (!p.boss && Top(p.g, Strs(m["roles"])) >= p.top)) continue; n += (ban ? b.Patient("PUT", "/guilds/" + g + "/bans/" + id, "{\"delete_message_seconds\":86400}") : b.Patient("DELETE", "/guilds/" + g + "/members/" + id)) / 100 == 2; }
        AddCase(b, d, g, L"Raid", me, J(), (ban ? L"banned " : L"kicked ") + N(n) + L" people who had just joined"); return Tell(b, d, (ban ? L"Banned " : L"Kicked ") + N(n) + L" people.");
    }
    if (what == "backup") { if (!p.boss) return Whisper(b, d, L"Only the owner of this server can do that."); Swap(b, d, L"Bringing them back..."); return Restore(b, d, p, w.size() > 2 ? atoi(w[2].c_str()) : 1); }
}

bool Hints(const J& d) { return d["guild_id"].s.empty() || ConfOn(d["guild_id"].s, "hints"); }

// ---------------------------------------------------------------- what people write (the gateway's thread: anything that asks Discord goes to a thread of its own)
std::wstring Typed(const J& d) {   // the message, with a prefix of their own or the server's, or an alias, put as a comma command
    std::wstring t = Trim(W(d["content"].s)); const std::string& g = d["guild_id"].s; if (g.empty() || t.empty()) return t;
    for (const std::wstring& pre : {Conf(g, "prefix"), Conf("users", "prefix:" + d["author"]["id"].s)}) if (!pre.empty() && pre != L"," && t.size() > pre.size() && t.rfind(pre, 0) == 0 && !iswspace(t[pre.size()])) { t = L"," + t.substr(pre.size()); break; }
    if (const std::wstring w = Unknown(t); !w.empty()) if (const std::wstring to = Conf(g, "alias:" + U8(w)); !to.empty()) t = L"," + to + t.substr(1 + w.size()); return t;
}
bool Loud(const std::string& g, const std::wstring& what, const std::wstring& t, const J& d, int limit) {   // does a message break one of the filters
    int up = 0, low = 0, faces = 0, bars = 0; const std::wstring l = Low(t);
    if (what == L"links") { if (l.find(L"http://") == std::wstring::npos && l.find(L"https://") == std::wstring::npos) return false; for (auto& x : Under(g, "site:")) if (l.find(W(x.first)) != std::wstring::npos) return false; return true; } if (what == L"invites") return l.find(L"discord.gg/") != std::wstring::npos || l.find(L"discord.com/invite/") != std::wstring::npos;
    if (what == L"words") { for (auto& w : Split(Low(Conf(g, "filter.words")), L',')) { std::wstring v = w; std::erase(v, L'*'); if (const size_t at = l.find(v); !v.empty() && at != std::wstring::npos && (w.size() != v.size() || ((!at || !iswalnum(l[at - 1])) && (at + v.size() >= l.size() || !iswalnum(l[at + v.size()]))))) return true; } return false; } if (what == L"massmention") return (int)(d["mentions"].a.size() + d["mention_roles"].a.size()) > (limit ? limit : 5);
    if (what == L"musicfiles") { for (auto& a : d["attachments"].a) if (a["content_type"].s.rfind("audio/", 0) == 0) return true; return false; }
    if (what == L"spam") { static std::map<std::string, std::deque<int64_t>> last; auto& v = last[g + d["author"]["id"].s]; const int64_t now = UnixNow(); v.push_back(now); while (!v.empty() && now - v.front() > 5) v.pop_front(); if (last.size() > 5000) std::erase_if(last, [&](auto& x) { return x.second.empty() || now - x.second.back() > 10; }); return (int)v.size() > (limit ? limit : 6); }   // only this thread comes here
    for (size_t i = 0; i < t.size(); i++) { up += iswupper(t[i]) != 0; low += iswlower(t[i]) != 0; bars += t.compare(i, 2, L"||") == 0 ? (i++, 1) : 0; faces += (t[i] >= 0xD83C && t[i] <= 0xD83E) || (t[i] >= 0x2600 && t[i] <= 0x27BF) || t.compare(i, 2, L"<:") == 0 || t.compare(i, 3, L"<a:") == 0; }
    return what == L"emoji" ? faces > (limit ? limit : 10) : what == L"spoilers" ? bars / 2 > (limit ? limit : 3) : what == L"caps" && up >= 12 && up > low * 3;
}
void Caught(Bot& b, const J& d, const std::wstring& what, const std::wstring& todo) {   // a filter took a message
    const std::string &g = d["guild_id"].s, &user = d["author"]["id"].s, &ch = d["channel_id"].s; const Place p = Where(b, d); if (!p.ok || (p.can & kMessages) || Exempt(g, Strs(d["member"]["roles"]), U8(what))) return;
    b.Rest("DELETE", "/channels/" + ch + "/messages/" + d["id"].s, ""); const int n = ConfNum(g, "pts:" + user) + 1, most = ConfNum(g, "filter.points"); SetConf(g, "pts:" + user, N(n), true); if (todo != L"delete" && !todo.empty()) Act(b, g, user, d["author"], todo, L"the " + what + L" filter"); if (most && n % most == 0) Act(b, g, user, d["author"], L"timeout", N(n) + L" filtered messages");
}
std::wstring Reposted(const std::wstring& text) {   // the first social link in it, as one that plays in Discord. "": there's none
    static const std::pair<const wchar_t*, const wchar_t*> all[] = {{L"https://x.com/", L"https://fxtwitter.com/"}, {L"https://twitter.com/", L"https://fxtwitter.com/"}, {L"https://www.tiktok.com/", L"https://www.tnktok.com/"}, {L"https://vm.tiktok.com/", L"https://vm.tnktok.com/"}, {L"https://www.instagram.com/", L"https://www.ddinstagram.com/"}, {L"https://www.reddit.com/", L"https://www.rxddit.com/"}};
    for (auto& x : all) if (const size_t at = text.find(x.first); at != std::wstring::npos) { std::wstring u = text.substr(at, text.find_first_of(L" \n|>", at) - at); if (std::wstring(x.first).find(L"instagram") != std::wstring::npos && u.find(L"/p/") == std::wstring::npos && u.find(L"/reel") == std::wstring::npos) continue; if ((std::wstring(x.first).find(L"x.com") != std::wstring::npos || std::wstring(x.first).find(L"twitter") != std::wstring::npos) && u.find(L"/status/") == std::wstring::npos) continue; const size_t q = u.find(L'?'); return x.second + u.substr(wcslen(x.first), q == std::wstring::npos ? q : q - wcslen(x.first)); } return L"";
}
void Chatted(Bot& b, const J& d) {   // XP, once a minute
    static std::mutex m; static std::map<std::string, int64_t> last; const std::string &g = d["guild_id"].s, &user = d["author"]["id"].s; const int64_t now = UnixNow();
    { std::lock_guard<std::mutex> l(m); int64_t& t = last[g + user]; if (now - t < 60) return; t = now; if (last.size() > 5000) std::erase_if(last, [&](auto& x) { return now - x.second > 60; }); } GiveXp(b, g, d["author"], Strs(d["member"]["roles"]), d["channel_id"].s, 15 + rand() % 11, false);
}
bool Counted1(std::shared_ptr<Bot> b, const J& d, const std::wstring& text) {   // the counting channel. True: that's all there is to it
    const std::string &g = d["guild_id"].s, &ch = d["channel_id"].s, &user = d["author"]["id"].s; if (!ConfOn(g, "counting") || ch != ConfId(g, "counting.channel")) return false; const std::wstring t = Trim(text); size_t e = 0; while (e < t.size() && iswdigit(t[e])) e++; if (!e || e > 9 || (e < t.size() && !iswspace(t[e]))) return false;
    const int n = _wtoi(t.c_str()), now = ConfNum(g, "cnt.now"), most = ConfNum(g, "counting.limit"); std::wstring w = Conf(g, "cnt.who"); const std::string who = U8(Word(w)); const int row = who == user ? _wtoi(w.c_str()) + 1 : 1; const bool good = n == now + 1 && (!most || row <= most); std::wstring s = Conf(g, "cnt:" + user); const int right = _wtoi(Word(s).c_str()), wrong = _wtoi(s.c_str());
    if (!now && !good) return true; SetConf(g, "cnt:" + user, N(right + good) + L" " + N(wrong + !good), true); SetConf(g, "cnt.now", good ? N(n) : L"", true); SetConf(g, "cnt.who", good ? W(user) + L" " + N(row) : L"", true); if (good && n > ConfNum(g, "cnt.high")) SetConf(g, "cnt.high", N(n), true);
    Go(*b, [b, d, g, ch, good, now] { b->Rest("PUT", "/channels/" + ch + "/messages/" + d["id"].s + "/reactions/" + Url(good ? L"\u2705" : L"\u274C") + "/@me", ""); if (!good) Speak(*b, ch, Words(*b, g, Conf(g, "counting.text"), d["author"], {{L"{number}", N(now + 1)}}), ""); }); return true;
}
void Trap(Bot& b, const J& d, const std::wstring& what) { const Place p = Where(b, d); if (p.ok && !(p.can & kMessages)) { Act(b, p.id, p.user, d["author"], what, L"wrote in the bait channel"); if (what != L"softban") b.Rest("DELETE", "/channels/" + d["channel_id"].s + "/messages/" + d["id"].s, ""); } }
void TicketSaid(std::shared_ptr<Bot> b, const std::string& g, const std::string& ch, const J& d, const std::wstring& low) {   // a message in a ticket: when, by whom, and automations that wait for a word
    Ticket t; { Kept k; auto it = k->tickets.find(ch); if (it == k->tickets.end()) return; t = it->second; } const bool user = d["author"]["id"].s == t.user; SetConf(g, "tk:" + ch + ":last", std::to_wstring(UnixNow()), true); SetConf(g, "tk:" + ch + ":from", user ? L"user" : L"mod", true); SetConf(g, "tk:" + ch + ":nudged", L"", true); if (!user) return;
    for (auto& x : Under(g, "tka:")) if (const J j = ParseJson(U8(x.second)); !j["off"].b && j["when"].s == "word" && low.find(Low(W(j["what"].s))) != std::wstring::npos) { Go(*b, [b, g, ch, d, say = W(j["do"].s)] { Speak(*b, ch, Words(*b, g, say, d["author"]), ""); }); break; }
}
// How busy a server is, for the dashboard's charts: how many messages, joins and leaves a day ("day:<day>" = "120 3 1"), for 30 days. Only numbers.
// Counted here, and written down once a minute.
struct Busy { std::mutex m; std::map<std::string, std::array<int, 3>> now; };
Busy& Days() { static Busy* b = new Busy; return *b; }
int64_t DayNow() { const int64_t t = UnixNow(); tm l{}; _localtime64_s(&l, &t); l.tm_hour = l.tm_min = l.tm_sec = 0; l.tm_isdst = 0; return _mkgmtime64(&l) / 86400; }
void Daily(const std::string& g, int which) { if (g.empty()) return; std::lock_guard<std::mutex> l(Days().m); Days().now[g][(size_t)which]++; }
void SaveDays() {
    std::map<std::string, std::array<int, 3>> now; { std::lock_guard<std::mutex> l(Days().m); now.swap(Days().now); } const int64_t day = DayNow();
    for (auto& x : now) {
        Kept k; auto& c = k->conf[x.first]; std::wstring& v = c["day:" + std::to_string(day)], old = v, sum; for (int n : x.second) sum += (sum.empty() ? L"" : L" ") + N(n + _wtoi(Word(old).c_str())); v = sum; k->dirty = true;
        for (auto it = c.lower_bound("day:"); it != c.end() && it->first.rfind("day:", 0) == 0 && _atoi64(it->first.c_str() + 4) < day - 30;) it = c.erase(it);
    }
}
bool Seen(std::shared_ptr<Bot> b, const J& d) {   // every message, before it can be a command. True: that's all there is to it
    const std::string &g = d["guild_id"].s, &ch = d["channel_id"].s, &id = d["id"].s, &user = d["author"]["id"].s; const std::wstring text = W(d["content"].s), low = L" " + Low(text) + L" "; const int type = (int)d["type"].n; const bool bot = d["author"]["bot"].b || !d["webhook_id"].s.empty(); const int64_t now = UnixNow();
    if (g.empty() || user == b->id) return bot; if (!bot) Daily(g, 0); auto on = [&](const char* what) { return !EventOff(g, ch, what); };
    if (user == "302050872383242240" && ConfOn(g, "bump")) for (auto& e : d["embeds"].a) if (e["description"].s.find("Bump done") != std::string::npos) { const std::wstring to = Conf(g, "bump.channel").empty() ? W(ch) : Conf(g, "bump.channel"); SetConf(g, "bumped", std::to_wstring(now + 7200) + L" " + to); Go(*b, [b, g, ch, d] { if (const std::wstring t = Conf(g, "bump.thanks"); !t.empty()) Speak(*b, ch, Words(*b, g, t, d["interaction_metadata"]["user"]), ""); if (ConfOn(g, "bump.lock")) b->Rest("PUT", "/channels/" + ch + "/permissions/" + g, "{\"type\":0,\"allow\":\"0\",\"deny\":" + Num64(kWrite | 1ull << 31) + "}"); }); }   // Disboard
    if (!Conf(g, "sticky:" + ch).empty()) { Kept k; k->sticky_due.insert(g + " " + ch); } if (!Conf(g, "pub:" + ch).empty()) Go(*b, [b, ch, id] { b->Rest("POST", "/channels/" + ch + "/messages/" + id + "/crosspost", ""); });
    if (type == 6 && ConfOn(g, "pins")) Go(*b, [b, g, ch] { std::string out; std::wstring no; if (b->Rest("GET", "/channels/" + ch + "/messages/pins?limit=50", "", &out) == 200 && ParseJson(out)["items"].a.size() >= 50) ArchivePins(*b, g, ch, &no); });   // "someone pinned a message"
    if (ch == ConfId(g, "bump.channel") && ConfOn(g, "bump.clean") && user != "302050872383242240" && type != 20) { Go(*b, [b, d, ch, id] { const Place p = Where(*b, d); if (p.ok && !(p.can & kMessages)) b->Rest("DELETE", "/channels/" + ch + "/messages/" + id, ""); }); }
    if (bot) return true; if (type >= 8 && type <= 11) { if (on("boosts")) Go(*b, [b, d, g] { Greet(*b, g, "boosts", d["author"]); for (auto& r : Under(g, "award:")) b->Rest("PUT", "/guilds/" + g + "/members/" + d["author"]["id"].s + "/roles/" + r.first, ""); }); return true; } if (type != 0 && type != 19) return true;   // "someone joined" and the like
    if (const std::wstring bait = Conf(g, "bait:" + ch); !bait.empty()) { Go(*b, [b, d, bait] { Trap(*b, d, bait); }); return true; } if (!Conf(g, "ignore:" + user).empty() || !Conf(g, "ignore:" + ch).empty()) return true;
    if (ConfOn(g, "snipe") || !Conf(g, "log.messages").empty()) { std::string pic; for (auto& a : d["attachments"].a) if (pic.empty()) pic = a["url"].s; std::lock_guard<std::mutex> l(Ears().m); auto& a = Ears().all; a.push_back({g, ch, id, user, text, L"", W(pic)}); if (a.size() > 3000) a.pop_front(); }
    if (const std::wstring s = Conf(g, "seen:" + user); now - _wtoi64(s.c_str()) > 60) SetConf(g, "seen:" + user, std::to_wstring(now), true); TicketSaid(b, g, ch, d, low); { std::wstring t = text; for (auto& f : Faces(t)) { std::wstring n = Conf(g, "emo:" + f.id); SetConf(g, "emo:" + f.id, N(_wtoi(n.c_str()) + 1) + (f.moves ? L" <a:" : L" <:") + f.name + L":" + W(f.id) + L">", true); } }
    const std::string pager = ConfId(g, "partner").empty() || !ConfOn(g, "partner") ? "" : Conf(g, "pchan:" + ch).empty() ? "" : "1";
    if (!pager.empty()) { bool manager = !Conf(g, "pman:" + user).empty(); for (auto& r : Strs(d["member"]["roles"])) manager = manager || !Conf(g, "pman:" + r).empty(); const size_t at = low.find(L"discord.gg/"), at2 = low.find(L"discord.com/invite/"), from = at != std::wstring::npos ? at + 11 : at2 != std::wstring::npos ? at2 + 19 : std::wstring::npos; if (from != std::wstring::npos && manager) { std::string code; for (size_t i = from - 1; i < text.size() && (iswalnum(text[i]) || text[i] == L'-'); i++) code += (char)text[i]; Go(*b, [b, d, code] { Partnered(*b, d, code); }); } else if (from == std::wstring::npos && !manager && ConfOn(g, "partner.cleanup")) { Go(*b, [b, d, ch, id] { const Place p = Where(*b, d); if (p.ok && !(p.can & kMessages)) b->Rest("DELETE", "/channels/" + ch + "/messages/" + id, ""); }); return true; } }
    const bool words = !Conf(g, "img:" + ch).empty() && d["attachments"].a.empty() && text.find(L"https://") == std::wstring::npos; if (words) { Go(*b, [b, d, ch, id] { const Place p = Where(*b, d); if (p.ok && !(p.can & kMessages) && !Exempt(p.id, Strs(d["member"]["roles"]), "img")) b->Rest("DELETE", "/channels/" + ch + "/messages/" + id, ""); }); return text.rfind(L",", 0) != 0; }
    if (on("filter")) for (auto& what : Split(kFilters, L',')) {   // the server-wide ones that AutoMod can't do, and the ones for a channel or with a punishment
        const std::string w = U8(what); std::wstring own = Conf(g, "f:" + w + ":" + ch); if (own == L"off") continue; if (own.empty()) own = Conf(g, "f:" + w + ":all"); std::wstring todo = Word(own); int limit = _wtoi(own.c_str()); const char* key = w == "emoji" ? "filter.emoji" : w == "spoilers" ? "filter.spoilers" : w == "caps" ? "filter.caps" : w == "musicfiles" ? "filter.music" : nullptr;
        if (todo.empty() && key && ConfNum(g, key)) { todo = L"delete"; if (w == "emoji" || w == "spoilers") limit = ConfNum(g, key); } if (todo.empty() || !Loud(g, what, text, d, limit)) continue; Go(*b, [b, d, what, todo] { Caught(*b, d, what, todo); }); return false; }
    if (Counted1(b, d, text)) return true; if (ConfOn(g, "levels") && ConfOn(g, "levels.chat") && on("levels")) Go(*b, [b, d] { Chatted(*b, d); });
    if (ConfOn(g, "streaks") && on("streaks")) { Streak s = StreakOf(g, user); const int64_t day = now / 86400; if (s.last != day) { if (day - s.last > 1 && s.days > 1) s.lost = s.days; s.days = day - s.last == 1 ? s.days + 1 : 1; s.last = day; s.best = std::max(s.best, s.days); KeepStreak(g, user, s); if (const std::string to = ConfId(g, "streaks.channel"); s.days % 7 == 0 && !to.empty()) Go(*b, [b, g, d, to, n = s.days] { Speak(*b, to, Words(*b, g, Conf(g, "streaks.text"), d["author"], {{L"{days}", N(n)}}), ""); }); } }
    if (ConfOn(g, "swear") && on("swear")) { int n = 0; for (auto& w : Split(Low(Conf(g, "swear.words")), L',')) for (size_t at = low.find(w); at != std::wstring::npos && !w.empty(); at = low.find(w, at + w.size())) n++; if (n) { const int all = ConfNum(g, "jar:" + user) + n; SetConf(g, "jar:" + user, N(all), true); if (const std::wstring t = Conf(g, "swear.text"); !t.empty()) Go(*b, [b, g, ch, d, t, all] { Speak(*b, ch, Words(*b, g, t, d["author"], {{L"{number}", N(all)}}), ""); }); } }
    if (!Conf(g, "afk:" + user).empty() && low.rfind(L" ,afk", 0) != 0) { SetConf(g, "afk:" + user, L""); Go(*b, [b, d, g, user] { Brief(*b, d, L"Welcome back, " + At(user) + L". You aren't away any more." + (Conf(g, "afkm:" + user).empty() ? L"" : L" `,afk mentions` shows who pinged you."), 8000); }); }
    for (auto& m : d["mentions"].a) if (std::wstring t = Conf(g, "afk:" + m["id"].s); !t.empty()) { const int64_t since = _wtoi64(Word(t).c_str()); auto old = Split(Conf(g, "afkm:" + m["id"].s), L'\n'); old.push_back(At(user) + L" " + Ago(now) + L" https://discord.com/channels/" + W(g + "/" + ch + "/" + id)); if (old.size() > 10) old.erase(old.begin()); SetConf(g, "afkm:" + m["id"].s, Join(old, L"\n"), true); Go(*b, [b, d, who = m["id"].s, t, since] { Brief(*b, d, At(who) + L" is away since " + Ago(since) + L": " + Md(t), 10000); }); }
    for (auto& x : Under(g, "reactch:" + ch)) if (on("reaction")) Go(*b, [b, ch, id, all = x.second] { std::wstring t = all; while (!t.empty()) b->Rest("PUT", "/channels/" + ch + "/messages/" + id + "/reactions/" + EmojiPath(TakeEmoji(t)) + "/@me", ""); });
    const bool cmd = text.rfind(L",", 0) == 0; auto whole = [&](const std::wstring& w) { const size_t at = low.find(w); return at != std::wstring::npos && at && !iswalnum(low[at - 1]) && !iswalnum(low[at + w.size()]); };   // whole words
    if (!cmd && on("reaction")) for (bool prev : {false, true}) for (auto& x : Under(g, prev ? "prev:" : "react:")) if (whole(W(x.first))) Go(*b, [b, ch, id, prev, all = x.second] { std::string at = id, out; if (prev) { if (b->Rest("GET", "/channels/" + ch + "/messages?limit=1&before=" + id, "", &out) != 200 || ParseJson(out).a.empty()) return; at = ParseJson(out).a[0]["id"].s; } std::wstring t = all; while (!t.empty()) b->Rest("PUT", "/channels/" + ch + "/messages/" + at + "/reactions/" + EmojiPath(TakeEmoji(t)) + "/@me", ""); });
    if (!cmd && on("highlight")) for (auto& x : Under(g, "hl:")) { const size_t c = x.first.find(':'); const std::string who = x.first.substr(0, c); static std::map<std::string, int64_t> told; int64_t& t = told[who + ch]; if (who == user || !whole(W(x.first.substr(c + 1))) || now - t < 300 || !Conf(g, "hlno:" + who + ":" + user).empty() || !Conf(g, "hlno:" + who + ":" + ch).empty()) continue; t = now; Go(*b, [b, g, ch, id, who, user, text, w = x.first.substr(c + 1)] { if (CanSee(*b, g, ch, who)) SpeakTo(*b, who, L"**" + Md(W(w)) + L"** was said in <#" + W(ch) + L"> by " + At(user) + L"\n> " + text.substr(0, 1000) + L"\nhttps://discord.com/channels/" + W(g + "/" + ch + "/" + id)); }); }
    if (const std::wstring mode = Conf(g, "athread:" + ch); !mode.empty() && (mode == L"all" || (mode == L"media") == !d["attachments"].a.empty())) Go(*b, [b, g, ch, id, d, text] { std::wstring n = Conf(g, "athreadn:" + ch); if (n.empty()) n = Trim(text.substr(0, 60)); if (const size_t at = n.find(L"{name}"); at != std::wstring::npos) n.replace(at, 6, W(d["author"]["username"].s)); if (n.empty()) n = W(d["author"]["username"].s); const int mins = ConfNum(g, "athreada:" + ch); b->Rest("POST", "/channels/" + ch + "/messages/" + id + "/threads", "{\"name\":" + Jw(n.substr(0, 100)) + ",\"auto_archive_duration\":" + std::to_string(mins ? mins : 1440) + "}"); });
    if (ConfOn(g, "repost") && on("repost")) if (const std::wstring link = Reposted(text); !link.empty() && (!ConfOn(g, "repost.strict") || Trim(text).find(L' ') == std::wstring::npos) && (!ConfOn(g, "repost.prefix") || low.rfind(L" paint ", 0) == 0)) Go(*b, [b, g, ch, id, user, link] { if (Speak(*b, ch, link + (ConfOn(g, "repost.embed") ? L"\n-# from " + At(user) : L""), "") != 200) return; if (ConfOn(g, "repost.delete")) b->Rest("DELETE", "/channels/" + ch + "/messages/" + id, ""); else if (ConfOn(g, "repost.suppress")) b->Rest("PATCH", "/channels/" + ch + "/messages/" + id, "{\"flags\":4}"); });
    if (const size_t at = text.find(L"discord.com/channels/" + W(g) + L"/"); at != std::wstring::npos && ConfOn(g, "quote") && on("quote")) { const auto part = Split(text.substr(at + 22 + g.size(), 45), L'/'); if (part.size() > 1) Go(*b, [b, g, ch, user, from = U8(part[0]), msg = U8(part[1].substr(0, part[1].find_first_not_of(L"0123456789")))] { std::string out; if (!IsId(from) || !IsId(msg) || !CanSee(*b, g, from, user) || b->Rest("GET", "/channels/" + from, "", &out) != 200 || ParseJson(out)["guild_id"].s != g) return; for (auto& o : ReadOvers(ParseJson(out))) if (o.id == g && o.deny & kSee && from != ch) return; if (b->Rest("GET", "/channels/" + from + "/messages/" + msg, "", &out) != 200) return; const J m = ParseJson(out); Embed e; e.author = W(m["author"]["username"].s); e.desc = W(m["content"].s).substr(0, 3500) + L"\n\n[Go to the message](https://discord.com/channels/" + W(g + "/" + from + "/" + msg) + L")"; for (auto& a : m["attachments"].a) if (e.image.empty() && a["content_type"].s.rfind("image/", 0) == 0) e.image = W(a["url"].s); const std::string to = ConfId(g, "quote.channel"); b->Rest("POST", "/channels/" + (to.empty() ? ch : to) + "/messages", "{\"embeds\":[" + EmbedJson(e) + "],\"allowed_mentions\":{\"parse\":[]}}"); }); }
    if (!cmd && on("autoresponder")) for (auto& x : Under(g, "auto:")) {
        if (!whole(W(x.first))) continue; const std::wstring only = Conf(g, "autoonly:" + x.first); if (!only.empty()) { bool ok = only.find(W(ch)) != std::wstring::npos; for (auto& r : Strs(d["member"]["roles"])) ok = ok || only.find(W(r)) != std::wstring::npos; if (!ok) continue; }
        static std::map<std::string, int64_t> last; int64_t& t = last[ch + x.first]; if (now - t < 5) break;   // only this thread comes here
        t = now; Go(*b, [b, d, g, ch, user, word = x.first, say = x.second] { Speak(*b, ch, Words(*b, g, say, d["author"]), user); for (bool take : {false, true}) { std::wstring all = Conf(g, (take ? "autotake:" : "autogive:") + word); for (std::string r; !(r = TakeId(all, true)).empty();) b->Rest(take ? "DELETE" : "PUT", "/guilds/" + g + "/members/" + user + "/roles/" + r, ""); } }); break;
    }
    if (cmd) if (const std::wstring w = Unknown(text); !w.empty()) if (const std::wstring say = Conf(g, "custom:" + U8(w)); !say.empty()) { Go(*b, [b, d, g, ch, say] { Speak(*b, ch, Words(*b, g, say, d["author"]), ""); }); return true; }
    return false;
}

// ---------------------------------------------------------------- protection, and the logs
void Punish(Bot& b, const std::string& g, const std::string& user, const std::wstring& why, std::wstring how = L"") {   // antinuke: someone with rights went too far
    std::string out; if (b.Rest("GET", "/guilds/" + g, "", &out) != 200) return; Place p; p.g = ParseJson(out); p.id = g;
    if (user == p.g["owner_id"].s || !Conf(g, "trust:" + user).empty() || b.Rest("GET", "/guilds/" + g + "/members/" + user, "", &out) != 200) return;
    const J m = ParseJson(out); if (how.empty()) how = Conf(g, "antinuke.punish"); const std::string path = "/guilds/" + g + "/members/" + user; int code = 0; if (how == L"strip" && m["user"]["bot"].b) how = L"kick";   // a bot's own role can't be taken
    if (how == L"strip") { for (auto& r : Strs(m["roles"])) if (const J& x = RoleById(p, r); !x["managed"].b && strtoull(x["permissions"].s.c_str(), nullptr, 10) & kModRights) code = b.Rest("DELETE", path + "/roles/" + r, "", nullptr, L"", "", "antinuke"); }
    else code = how == L"ban" ? b.Rest("PUT", "/guilds/" + g + "/bans/" + user, "{}", nullptr, L"", "", "antinuke") : b.Rest("DELETE", path, "", nullptr, L"", "", "antinuke");
    Log("bot: antinuke stepped in: %d", code); AddCase(b, Self(b), g, code / 100 == 2 ? L"Antinuke" : L"Antinuke (Discord refused: the bot's role has to be above theirs)", user, m, why);
}
void Audit(std::shared_ptr<Bot> b, const J& d) {   // an entry of the server's own log: who did what
    static const struct { int act; const char* log; const wchar_t* did; const char* much; } all[] = {
        {10, "channels", L"made the channel", "antinuke.channel"}, {11, "channels", L"changed the channel", nullptr}, {12, "channels", L"deleted the channel", "antinuke.channel"}, {50, "channels", L"made the webhook", "antinuke.webhook"}, {52, "channels", L"deleted the webhook", nullptr}, {30, "roles", L"made the role", "antinuke.role"}, {31, "roles", L"changed the role", nullptr},
        {32, "roles", L"deleted the role", "antinuke.role"}, {20, "mod", L"kicked", "antinuke.kick"}, {22, "mod", L"banned", "antinuke.ban"}, {23, "mod", L"unbanned", nullptr}, {24, "members", L"changed", nullptr}, {25, "members", L"changed the roles of", nullptr}, {28, "mod", L"added the bot", nullptr}, {62, "roles", L"deleted the emoji", "antinuke.emoji"}};
    const std::string &g = d["guild_id"].s, &by = d["user_id"].s, &on = d["target_id"].s; const int act = (int)d["action_type"].n;
    if (act == 143 || act == 144 || act == 145) { if (const std::wstring todo = Conf(g, "automod.do"); act == 143 && !todo.empty() && !by.empty()) Go(*b, [b, g, by, todo] { Act(*b, g, by, J(), todo, L"Discord's AutoMod blocked a message"); }); return; }   // AutoMod: by is who wrote it
    if (by.empty() || by == b->id) return;   // the bot's own work has a case already
    unsigned long long gave = 0; std::string was; bool vanity = false;
    for (auto& a : all) if (a.act == act) {
        std::wstring name, more;
        for (auto& c : d["changes"].a) { const std::string& k = c["key"].s; const J& v = c["new_value"].t == J::Null ? c["old_value"] : c["new_value"]; if (k == "name") name = L"**" + Md(W(v.s)) + L"**"; if (k == "nick") more = L": the nickname is " + (c["new_value"].s.empty() ? std::wstring(L"gone") : L"**" + Md(W(c["new_value"].s)) + L"**"); if (k == "communication_disabled_until") more = c["new_value"].s.empty() ? L": the time-out is off" : L": timed out"; if (k == "$add" || k == "$remove") for (auto& r : c["new_value"].a) more += (k == "$add" ? L" +**" : L" -**") + Md(W(r["name"].s)) + L"**"; if (k == "permissions" && act == 31) { was = c["old_value"].s; gave = strtoull(c["new_value"].s.c_str(), nullptr, 10) & ~strtoull(was.c_str(), nullptr, 10) & kModRights; } }
        if (name.empty()) name = act < 20 ? L"<#" + W(on) + L">" : act >= 30 && act < 40 ? L"<@&" + W(on) + L">" : At(on); const std::wstring t = At(by) + L" " + a.did + L" " + name + more + (d["reason"].s.empty() ? L"" : L" (" + Md(W(d["reason"].s)) + L")");
        if (!EventOff(g, "all", "logs")) Go(*b, [b, g, log = a.log, t, by, on] { LogTo(*b, g, log, t, {by, on}); });
        std::wstring own = a.much ? Conf(g, a.much) : L"off"; if (own != L"off" && ConfOn(g, "antinuke")) {   // only this thread comes here
            const std::wstring first = Word(own); const int limit = first == L"on" ? ConfNum(g, "antinuke.limit") : _wtoi(first.c_str()); static std::map<std::string, std::deque<int64_t>> did; auto& v = did[g + by + a.much]; const int64_t now = UnixNow(); v.push_back(now); while (!v.empty() && now - v.front() > 60) v.pop_front();
            if ((int)v.size() >= limit) { const std::wstring why = a.did + (L" " + N((double)v.size())) + L" times within a minute"; v.clear(); Go(*b, [b, g, by, why, own] { Punish(*b, g, by, why, own); }); }
        }
    }
    if (act == 1) for (auto& c : d["changes"].a) { if (c["key"].s == "vanity_url_code") vanity = true; if (c["key"].s == "name") SetConf(g, "gname:" + std::to_string(UnixNow()), W(c["old_value"].s)); }
    if (ConfOn(g, "antinuke") && vanity && ConfOn(g, "antinuke.vanity")) Go(*b, [b, g, by] { Punish(*b, g, by, L"changed the server's own link"); });
    if (ConfOn(g, "antinuke") && gave && ConfOn(g, "antinuke.rights") && Conf(g, "trust:" + by).empty()) Go(*b, [b, g, by, on, was] { std::string out; if (b->Rest("GET", "/guilds/" + g, "", &out) != 200 || ParseJson(out)["owner_id"].s == by) return; b->Rest("PATCH", "/guilds/" + g + "/roles/" + on, "{\"permissions\":" + Js(was) + "}", nullptr, L"", "", "antinuke"); Punish(*b, g, by, L"gave a role mod rights"); });
    if (act == 28 && ConfOn(g, "antinuke.bots") && on != b->id && Conf(g, "trust:" + by).empty()) Go(*b, [b, g, by, on] {
        std::string out; if (b->Rest("GET", "/guilds/" + g, "", &out) != 200 || ParseJson(out)["owner_id"].s == by) return; const int code = b->Rest("DELETE", "/guilds/" + g + "/members/" + on, "", nullptr, L"", "", "antinuke"); LogTo(*b, g, "mod", L"Antinuke: the bot " + At(on) + L" that " + At(by) + L" added " + (code / 100 == 2 ? L"was kicked." : L"couldn't be kicked."));
    });
}
void Joined(Bot& b, const J& d) {
    const std::string &g = d["guild_id"].s, &user = d["user"]["id"].s, path = "/guilds/" + g + "/members/" + user; const bool bot = d["user"]["bot"].b; const int64_t now = UnixNow(); const int most = ConfNum(g, "raid.joins"), days = ConfNum(g, "raid.age"); std::wstring why; const bool letin = !Conf(g, "letin:" + user).empty(); if (letin) SetConf(g, "letin:" + user, L""); Seen1(g, d, d["user"]);
    if (!bot && most) { std::lock_guard<std::mutex> l(Raids().m); auto& [v, until] = Raids().all[g]; v.push_back(now); while (!v.empty() && now - v.front() > 10) v.pop_front(); if ((int)v.size() >= most || now < until) { until = now + 60; why = L"raid: many people joined at once"; } }
    if (!bot && why.empty() && days && now - MadeAt(user) < days * 86400ll) why = L"the account is newer than " + N(days) + L" days"; if (!bot && why.empty() && ConfOn(g, "raid.avatar") && d["user"]["avatar"].s.empty()) why = L"the account has no picture";
    if (!why.empty() && !letin && Act(b, g, user, d, Conf(g, "raid.action"), why) / 100 == 2) return;
    if (!bot && ConfOn(g, "invites")) { const int fake = ConfNum(g, "invites.fake"); Inviter(b, d, fake && now - MadeAt(user) < fake * 86400ll); }
    if (const std::wstring was = Conf(g, "jail:" + user); !was.empty()) b.Rest("PUT", path + "/roles/" + ConfId(g, "jail.role"), "");   // leaving doesn't get them out
    else { for (auto& x : Under(g, "keep:" + user + ":")) b.Rest("PUT", path + "/roles/" + x.first, ""); for (auto& x : Under(g, "arole:")) if (x.second == L"everyone" || (x.second == L"bots") == bot) b.Rest("PUT", path + "/roles/" + x.first, ""); if (ConfOn(g, "rr.restore")) for (auto& r : Split(Conf(g, "left:" + user), L',')) for (auto& x : Under(g, "rx:")) if (x.second.rfind(r + L" ", 0) == 0) { b.Rest("PUT", path + "/roles/" + U8(r), ""); break; } }
    for (auto& k : kMutes) for (auto& x : Under(g, "temp:" + user + ":" + ConfId(g, k.key))) if (!ConfId(g, k.key).empty() && x.first.empty()) b.Rest("PUT", path + "/roles/" + ConfId(g, k.key), "");
    std::wstring nick = Conf(g, "nick:" + user); if (nick.empty() && !bot) if (const std::wstring t = Conf(g, "autonick"); !t.empty()) { nick = t; const size_t at = nick.find(L"{name}"); if (at != std::wstring::npos) nick.replace(at, 6, W(d["user"]["global_name"].s.empty() ? d["user"]["username"].s : d["user"]["global_name"].s)); } if (!nick.empty()) b.Rest("PATCH", path, "{\"nick\":" + Jw(nick.substr(0, 32)) + "}");
    LogTo(b, g, "members", At(user) + L" (" + Md(W(d["user"]["username"].s)) + L") joined. Account made " + Ago(MadeAt(user)), {user}); if (bot) return;
    std::wstring by = Conf(g, "inv:" + user); const std::string inviter = U8(Word(by)); if (!EventOff(g, "all", "welcome")) Greet(b, g, "welcome", d["user"], {{L"{inviter}", inviter.empty() ? L"someone" : At(inviter)}, {L"{invites}", inviter.empty() ? L"0" : N(InvitesOf(g, inviter).all(ConfOn(g, "invites.deduct")))}});
    if (ConfOn(g, "joindm")) SpeakTo(b, user, Words(b, g, Conf(g, "joindm.text"), d["user"])); if (const std::string ch = ConfId(g, "joinping.channel"); ConfOn(g, "joinping") && !ch.empty()) { std::string out; if (Speak(b, ch, Words(b, g, Conf(g, "joinping.text"), d["user"]), user, &out) == 200) { b.Wait(ConfNum(g, "joinping.secs") * 1000); b.Rest("DELETE", "/channels/" + ch + "/messages/" + ParseJson(out)["id"].s, ""); } }
}
void Left(Bot& b, const J& d) {
    const std::string &g = d["guild_id"].s, &user = d["user"]["id"].s; Person p; { std::lock_guard<std::mutex> l(People().m); auto it = People().all.find(g + " " + user); if (it != People().all.end()) { p = it->second; People().all.erase(it); } } if (!p.roles.empty()) SetConf(g, "left:" + user, W(p.roles)); Keep(g, "left:", 1000);
    LogTo(b, g, "members", At(user) + L" (" + Md(W(d["user"]["username"].s)) + L") left.", {user}); if (std::wstring t = Conf(g, "inv:" + user); !t.empty() && t.ends_with(L" ok")) SetConf(g, "inv:" + user, t.substr(0, t.size() - 2) + L"left"); if (!d["user"]["bot"].b && !EventOff(g, "all", "goodbye")) Greet(b, g, "goodbye", d["user"]);
    std::vector<std::string> mine; { Kept k; for (auto& t : k->tickets) if (t.second.guild == g && t.second.user == user) mine.push_back(t.first); } for (auto& ch : mine) if (Tk(g, ch, "leave") == L"1") Speak(b, ch, At(user) + L" left the server.", "");
}
void Updated(Bot& b, const J& d) {   // someone's name, roles, boost or tag changed
    const std::string &g = d["guild_id"].s, &user = d["user"]["id"].s; bool known; { std::lock_guard<std::mutex> l(People().m); known = People().all.count(g + " " + user) != 0; } const Person was = Seen1(g, d, d["user"]); const std::wstring nick = Conf(g, "nick:" + user), now = W(d["nick"].s);
    if (!nick.empty() && now != nick) b.Rest("PATCH", "/guilds/" + g + "/members/" + user, "{\"nick\":" + Jw(nick) + "}"); if (known) {
        auto old = Split(Conf(g, "names:" + user), L'\n'); const size_t n = old.size(); if (was.user != d["user"]["username"].s && !was.user.empty()) { old.push_back(std::to_wstring(UnixNow()) + L" " + W(was.user)); LogTo(b, g, "names", At(user) + L" was **" + Md(W(was.user)) + L"** and is **" + Md(W(d["user"]["username"].s)) + L"** now, so the old name may be free.", {user}); } if (was.nick != d["nick"].s && !was.nick.empty()) old.push_back(std::to_wstring(UnixNow()) + L" " + W(was.nick)); if (old.size() != n) { if (old.size() > 20) old.erase(old.begin(), old.end() - 20); SetConf(g, "names:" + user, Join(old, L"\n")); }
        if (was.boosts && d["premium_since"].s.empty()) { SetConf(g, "lostboost:" + user, std::to_wstring(UnixNow())); for (auto& r : Under(g, "award:")) b.Rest("DELETE", "/guilds/" + g + "/members/" + user + "/roles/" + r.first, ""); }
    }
    if (ConfOn(g, "filter.names") && !now.empty() && nick.empty()) for (auto& w : Split(Low(Conf(g, "filter.words")), L',')) { std::wstring v = w; std::erase(v, L'*'); if (Low(now).find(v) != std::wstring::npos) { b.Rest("PATCH", "/guilds/" + g + "/members/" + user, "{\"nick\":null}"); break; } }
    if (const J& t = d["user"]["primary_guild"]; ConfOn(g, "badge") && &t != &J::None()) Reward(b, g, d["user"], t["identity_enabled"].b && t["identity_guild_id"].s == g, true);
}
void Reacted(Bot& b, const J& d, bool add) {
    const std::string &g = d["guild_id"].s, &ch = d["channel_id"].s, &id = d["message_id"].s, &user = d["user_id"].s, key = EmojiKey(d["emoji"]); if (user == b.id) return; const std::wstring face = d["emoji"]["id"].s.empty() ? W(d["emoji"]["name"].s) : (d["emoji"]["animated"].b ? L"<a:" : L"<:") + W(d["emoji"]["name"].s) + L":" + W(d["emoji"]["id"].s) + L">"; const auto mine = Strs(d["member"]["roles"]);
    if (!add) { std::lock_guard<std::mutex> l(Ears().m); Ears().gone.push_back({g, ch, id, user, face, UnixNow()}); if (Ears().gone.size() > 1000) Ears().gone.pop_front(); }
    if (std::wstring t = Conf(g, "rx:" + id + ":" + key); !t.empty()) { const std::string role = U8(Word(t)); std::string out; if (b.Rest("GET", "/guilds/" + g, "", &out) == 200) { Place p; p.g = ParseJson(out); const J& r = RoleById(p, role); if (r.t == J::Obj && !(strtoull(r["permissions"].s.c_str(), nullptr, 10) & kModRights)) b.Rest(add ? "PUT" : "DELETE", "/guilds/" + g + "/members/" + user + "/roles/" + role, ""); } }
    if (add && ConfOn(g, "noself.toggle") && d["message_author_id"].s == user && (Under(g, "noselfe:").empty() || !Conf(g, "noselfe:" + key).empty()) && Conf(g, "noselfok:" + user).empty() && Conf(g, "noselfok:" + ch).empty()) { bool ok = false; for (auto& r : mine) ok = ok || !Conf(g, "noselfok:" + r).empty() || (ConfOn(g, "noself.bypass") && !Conf(g, "staff:" + r).empty()); if (!ok) { b.Rest("DELETE", "/channels/" + ch + "/messages/" + id + "/reactions/" + EmojiPath(face) + "/" + user, ""); Act(b, g, user, d["member"], Conf(g, "noself.do"), L"reacted to their own message"); } }
    if (!EventOff(g, ch, "starboard")) Star(b, d);
}
void VoiceRole(Bot& b, const std::string& g, const std::string& user, const std::string& role, bool on) { if (!role.empty()) b.Rest(on ? "PUT" : "DELETE", "/guilds/" + g + "/members/" + user + "/roles/" + role, ""); }
struct Talkers { std::mutex m; std::map<std::string, bool> quiet; };   // "server user" in voice -> muted or deaf
Talkers& Talk() { static Talkers* t = new Talkers; return *t; }
void MoreEvents(std::shared_ptr<Bot> b, const std::string& t, const J& d) {   // called for every event, before OnEvent changes anything
    const std::string& g = d["guild_id"].s;
    if (t == "GUILD_CREATE") { const std::string id = d["id"].s; for (auto& m : d["members"].a) Seen1(id, m, m["user"]); Go(*b, [b, id] { if (ConfOn(id, "invites")) { auto now = ReadInvites(*b, id); std::lock_guard<std::mutex> l(Doors().m); Doors().all[id] = now; }
#ifdef TD_SELFTEST
        if (b->fake) return;
#endif
        if (b->members) for (auto& m : Members(*b, id)) Seen1(id, m, m["user"]); }); return; }
    if (t == "PRESENCE_UPDATE" && !g.empty()) { std::wstring want = Conf(g, "vanity.text"); if (want.empty() || d["status"].s == "offline") return; const bool strict = ConfOn(g, "vanity.strict"); bool has = false; for (auto& a : d["activities"].a) if (a["type"].n == 4) { const std::wstring s = Trim(W(a["state"].s)); has = strict ? s == want : Low(s).find(Low(want)) != std::wstring::npos; } if (Conf(g, "van:" + d["user"]["id"].s).empty() == has) Go(*b, [b, d, g, has] { Reward(*b, g, d["user"], has, false); }); return; }
    if (g.empty()) return;
    if (t == "GUILD_MEMBER_ADD" || t == "GUILD_MEMBER_REMOVE") Daily(d["guild_id"].s, t == "GUILD_MEMBER_ADD" ? 1 : 2);
    if (t == "GUILD_AUDIT_LOG_ENTRY_CREATE") Audit(b, d); else if (t == "GUILD_MEMBER_ADD") Go(*b, [b, d] { Joined(*b, d); }); else if (t == "GUILD_MEMBER_REMOVE") Go(*b, [b, d] { Left(*b, d); }); else if (t == "GUILD_MEMBER_UPDATE") Go(*b, [b, d] { Updated(*b, d); });
    else if (t == "INVITE_CREATE" || t == "INVITE_DELETE") { if (t == "INVITE_CREATE") { std::lock_guard<std::mutex> l(Doors().m); Doors().all[g][d["code"].s] = {(int)d["uses"].n, d["inviter"]["id"].s}; } }   // one that's gone stays known: it may have been used up by the join that comes next
    else if (t == "GUILD_BAN_REMOVE") { const std::string user = d["user"]["id"].s; if (!Conf(g, "hard:" + user).empty()) Go(*b, [b, g, user, d] { if (b->Rest("PUT", "/guilds/" + g + "/bans/" + user, "{}", nullptr, L"", "", "hardban") / 100 == 2) AddCase(*b, Self(*b), g, L"Hardban", user, d, L"someone unbanned them; only ,unban does"); }); }
    else if (t == "MESSAGE_REACTION_ADD" || t == "MESSAGE_REACTION_REMOVE") Go(*b, [b, d, add = t == "MESSAGE_REACTION_ADD"] { Reacted(*b, d, add); });
    else if (t == "THREAD_UPDATE") { if (d["thread_metadata"]["archived"].b && !d["thread_metadata"]["locked"].b && !Conf(g, "watch:" + d["id"].s).empty()) Go(*b, [b, id = d["id"].s] { b->Rest("PATCH", "/channels/" + id, "{\"archived\":false}"); }); }
    else if (t == "CHANNEL_CREATE") { const std::string id = d["id"].s; for (auto& [key, deny] : {std::pair<const char*, unsigned long long>{"jail.role", kSee}, {"mute.role", kMutes[0].deny}, {"mute.image", kMutes[1].deny}, {"mute.react", kMutes[2].deny}}) if (const std::string role = ConfId(g, key); !role.empty()) Go(*b, [b, g, role, id, deny = deny, over = ReadOvers(d)] { if (id != ConfId(g, "jail.channel") && std::none_of(over.begin(), over.end(), [&](auto& o) { return o.id == role; })) b->Rest("PUT", "/channels/" + id + "/permissions/" + role, "{\"type\":0,\"allow\":\"0\",\"deny\":" + Num64(deny) + "}"); }); }
    else if (t == "CHANNEL_DELETE" || t == "THREAD_DELETE") { for (const char* k : {"sticky:", "stuck:", "timer:", "img:", "count:", "countown:", "ignore:", "lock:", "hide:", "files:", "nuke:", "bait:", "athread:", "athreadn:", "athreada:", "pub:", "reactch:", "watch:", "nolock:", "pfp:", "pchan:"}) if (!Conf(g, k + d["id"].s).empty()) SetConf(g, k + d["id"].s, L"", true); for (auto& x : Under(g, "tk:" + d["id"].s + ":")) SetConf(g, "tk:" + d["id"].s + ":" + x.first, L"", true); }
    else if (t == "MESSAGE_DELETE" || t == "MESSAGE_UPDATE") {
        Said x; const bool gone = t == "MESSAGE_DELETE"; const std::wstring now = W(d["content"].s);
        { std::lock_guard<std::mutex> l(Ears().m); for (auto& s : Ears().all) if (s.id == d["id"].s) { if (gone) s.gone = UnixNow(); else if (d["content"].t == J::Str && s.text != now) { s.was = s.text; s.text = now; s.edited = UnixNow(); } else break; x = s; } }
        if (!x.id.empty() && !EventOff(g, x.channel, "logs")) Go(*b, [b, g, x, gone] { LogTo(*b, g, "messages", gone ? L"**Deleted** in <#" + W(x.channel) + L">, by " + At(x.user) + L"\n" + x.text.substr(0, 1800) + (x.pic.empty() ? L"" : L"\n" + x.pic) : L"**Edited** in <#" + W(x.channel) + L">, by " + At(x.user) + L"\n" + x.was.substr(0, 1500) + L"\n**Now**\n" + x.text.substr(0, 1500), {x.user, x.channel}); });
    } else if (t == "MESSAGE_DELETE_BULK") Go(*b, [b, g, d] { LogTo(*b, g, "messages", L"**" + N((double)d["ids"].a.size()) + L" messages deleted** in <#" + W(d["channel_id"].s) + L">", {d["channel_id"].s}); });
    else if (t == "VOICE_STATE_UPDATE") {
        const std::string user = d["user_id"].s, was = VoiceOf(g, user), now = d["channel_id"].s; { std::lock_guard<std::mutex> l(Talk().m); if (now.empty()) Talk().quiet.erase(g + " " + user); else Talk().quiet[g + " " + user] = d["mute"].b || d["deaf"].b || d["self_mute"].b || d["self_deaf"].b; } if (was == now) return;
        std::string rwas, rnow; bool mine_was, mine_now; { Kept k; mine_was = k->rooms.count(was) != 0; mine_now = k->rooms.count(now) != 0; } rwas = ConfId(g, "vrole@" + was); rnow = ConfId(g, "vrole@" + now); const std::string any = ConfId(g, "vc.role"), join = ConfId(g, "vm.join");
        Go(*b, [=] { LogTo(*b, g, "voice", At(user) + (was.empty() ? L" joined <#" + W(now) : now.empty() ? L" left <#" + W(was) : L" went from <#" + W(was) + L"> to <#" + W(now)) + L">", {user, was, now}); if (was.empty() != now.empty()) VoiceRole(*b, g, user, any, was.empty()); if (mine_was != mine_now) VoiceRole(*b, g, user, join, mine_now); if (rwas != rnow) { VoiceRole(*b, g, user, rwas, false); VoiceRole(*b, g, user, rnow, true); } });
    }
}

// ---------------------------------------------------------------- ,autopfp: pictures from two open collections. pfp:<channel> = "secs next kind"
std::wstring NewPfp(Bot& b, const std::wstring& kind) { std::string out; if (kind == L"cats") return b.Web("https://api.thecatapi.com/v1/images/search", &out) == 200 && !ParseJson(out).a.empty() ? W(ParseJson(out).a[0]["url"].s) : L""; static const char* all[] = {"waifu", "husbando", "kitsune", "neko"}; return b.Web(std::string("https://nekos.best/api/v2/") + all[rand() % 4], &out) == 200 && !ParseJson(out)["results"].a.empty() ? W(ParseJson(out)["results"].a[0]["url"].s) : L""; }
void AutoPfp(Ctx& x) {
    if (x.is("list")) return x.list("pfp:", L"No channel gets them.", [](auto& k, std::wstring v) { const double s = _wtof(Word(v).c_str()); Word(v); return L"<#" + W(k) + L"> " + v + L" every " + Span(s); }); const std::string ch = x.chan(nullptr, x.is("test")); if (ch.empty()) return x.bad(); std::wstring now = x.conf("pfp:" + ch); if (x.is("remove")) { x.set("pfp:" + ch, L""); return x.say(L"No more of them in <#" + W(ch) + L">."); }
    if (x.is("add")) { const std::wstring k = Low(x.line); if (k != L"anime" && k != L"cats") return x.bad(); x.set("pfp:" + ch, L"1800 " + std::to_wstring(UnixNow()) + L" " + k); return x.say(L"<#" + W(ch) + L"> gets one every 30 minutes. `,autopfp interval` changes that."); } if (now.empty()) return x.say(L"That channel doesn't get them yet: `,autopfp add #channel anime`"); const std::wstring secs = Word(now), next = Word(now);
    if (x.is("test")) { const std::wstring u = NewPfp(x.b, now); return u.empty() ? x.say(L"The collection isn't answering. Try again later.") : x.done(Speak(x.b, ch, L"{embed}$v{image: " + u + L"}", ""), L"There."); } const double s = TakeTime(x.line); if (s < 120 || s > 86400) { x.no = L"2 minutes to 1 day."; return x.bad(); } x.set("pfp:" + ch, N(s) + L" " + next + L" " + now); x.say(L"<#" + W(ch) + L"> gets one every " + Span(s) + L".");
}

// ---------------------------------------------------------------- every few seconds
void Hourly(Bot& b, const std::string& g, int64_t now) {
    Birthdays(b, g); if (const int k = ConfNum(g, "levels.decay")) for (auto& x : Under(g, "xp:")) { const int64_t seen = _wtoi64(Conf(g, "seen:" + x.first).c_str()), last = _wtoi64(Conf(g, "decayed:" + x.first).c_str()); if (seen && now - seen > 7 * 86400 && now - last > 86400) { SetConf(g, "xp:" + x.first, N(std::floor(_wtof(x.second.c_str()) * (100 - k) / 100)), true); SetConf(g, "decayed:" + x.first, std::to_wstring(now), true); } }
    for (auto& x : Under(g, "ap:")) { std::wstring t = x.second; Word(t); if (Word(t) != L"open" && now - _wtoi64(t.c_str()) > ConfNum(g, "appeal.retain") * 86400ll) SetConf(g, "ap:" + x.first, L"", true); }
    if (ConfOn(g, "confess.weekly") && ConfNum(g, "confess.week") != (int)WeekNow() && !ConfId(g, "confess.channel").empty()) { const bool first = Conf(g, "confess.week").empty(); SetConf(g, "confess.week", N((double)WeekNow())); int best = 0; J top; std::string link; auto all = Under(g, "con:"); if (!first) for (size_t i = all.size(), n = 0; i-- && n < 100; n++) { std::wstring t = all[i].second; Word(t); const std::string ch = U8(Word(t)), id = U8(t); std::string out; if (now - MadeAt(id) > 7 * 86400) break; if (b.Rest("GET", "/channels/" + ch + "/messages/" + id, "", &out) != 200) continue; const J m = ParseJson(out); if (const int v = m["reactions"].a.empty() ? 0 : (int)m["reactions"].a[0]["count"].n; v > best) { best = v; top = m; link = g + "/" + ch + "/" + id; } } if (best > 1) Speak(b, ConfId(g, "confess.channel"), L"{embed}$v{title: Confession of the week}$v{description: " + W(top["embeds"].a.empty() ? "" : top["embeds"].a[0]["description"].s).substr(0, 3000) + L"\n\n[Go to it](https://discord.com/channels/" + W(link) + L")}", ""); }
}
void MoreTick(Bot& b, int64_t now) {
    struct Job { std::string g, key; std::wstring v; }; std::vector<Job> jobs, live; std::set<std::string> sticky; std::vector<std::string> servers;
    static std::atomic<int64_t> soon{0}, ten{0}, hour{0}, minute{0}; const bool five = now >= soon, tens = now >= ten, hourly = now >= hour, minutely = now >= minute; if (five) soon = now + 300; if (tens) ten = now + 600; if (hourly) hour = now + 3600; if (minutely) minute = now + 60;
    {
        Kept k;
        for (auto& s : k->conf) { if (s.first == "users") continue; servers.push_back(s.first); for (const char* start : {"ban:", "temp:", "timer:", "bumped", "free@", "nuke:", "pfp:", "gone:", "claim:", "rem:"}) for (auto it = s.second.lower_bound(start); it != s.second.end() && it->first.rfind(start, 0) == 0; ++it) {
            std::wstring t = it->second; if (!strcmp(start, "timer:") || !strcmp(start, "nuke:") || !strcmp(start, "pfp:")) Word(t);   // "secs next text"
            if ((!strcmp(start, "rem:") ? _atoi64(it->first.c_str() + 4) : _wtoi64(t.c_str())) <= now) jobs.push_back({s.first, it->first, it->second}); }
            if (five) for (auto it = s.second.lower_bound("live:"); it != s.second.end() && it->first.rfind("live:", 0) == 0; ++it) live.push_back({s.first, it->first.substr(5), it->second}); if (minutely) for (auto it = s.second.lower_bound("tk:"); it != s.second.end() && it->first.rfind("tk:", 0) == 0; ++it) if (it->first.ends_with(":until") && _wtoi64(it->second.c_str()) <= now) jobs.push_back({s.first, it->first, it->second}); }
        sticky.swap(k->sticky_due); if (k->dirty) k->Save();
    }
    auto over = [](int code) { return code && code != 429 && code < 500; };   // Discord isn't there: a few seconds later
    for (auto& j : jobs) {
        std::wstring t = j.v; const std::string id = j.key.substr(j.key.find_first_of(":@") + 1), &g = j.g; auto is = [&](const char* s) { return j.key.rfind(s, 0) == 0; };
        if (is("ban:")) { const int code = b.Rest("DELETE", "/guilds/" + g + "/bans/" + id, ""); if (over(code)) { SetConf(g, j.key, L""); if (code == 204) AddCase(b, Self(b), g, L"Unban", id, J(), L"the time is up"); } } else if (is("temp:")) { const size_t s = id.find(':'); if (over(b.Rest("DELETE", "/guilds/" + g + "/members/" + id.substr(0, s) + "/roles/" + id.substr(s + 1), ""))) SetConf(g, j.key, L""); } else if (is("free@")) FreeFromJail(b, g, id); else if (is("gone:")) { const size_t s = id.find(':'); SetConf(g, j.key, L"", true); b.Rest("DELETE", "/channels/" + id.substr(0, s) + "/messages/" + id.substr(s + 1), ""); }
        else if (is("rem:")) { const std::string who = id.substr(id.find(':') + 1); const std::string ch = U8(Word(t)); SetConf(g, j.key, L""); if (SpeakTo(b, who, L"You wanted to be reminded: " + t) != 200) Speak(b, ch, At(who) + L", you wanted to be reminded: " + t, who); }
        else if (is("bumped")) { Word(t); const std::string role = ConfId(g, "bump.role"), ch = U8(t); SetConf(g, j.key, L""); if (!ConfOn(g, "bump")) continue; if (ConfOn(g, "bump.lock")) b.Rest("PUT", "/channels/" + ch + "/permissions/" + g, "{\"type\":0,\"allow\":\"0\",\"deny\":\"0\"}"); std::string m = Body((role.empty() ? L"" : L"<@&" + W(role) + L"> ") + Conf(g, "bump.text"), ""); if (!role.empty()) m.replace(m.find("\"parse\":[]"), 10, "\"parse\":[],\"roles\":[" + Js(role) + "]"); b.Rest("POST", "/channels/" + ch + "/messages", m + "}"); }
        else if (is("tk:")) { const std::string ch = id.substr(0, id.find(':')); SetConf(g, j.key, L""); Ticket k2; { Kept k; auto it = k->tickets.find(ch); if (it == k->tickets.end()) continue; k2 = it->second; } EndTicket(b, g, ch, k2, b.id); if (ConfOn(g, "tickets.keep")) ShutTicket(b, g, ch, k2, true); else DropTicket(b, g, ch); }
        else if (is("claim:")) { SetConf(g, j.key, L""); Word(t); const int n = (int)Split(t, L' ').size(); Kept k; auto it = k->done_gives.find(id); if (it == k->done_gives.end() || !n) continue; Give g2 = it->second; g2.winners = n; g2.ends = now; for (auto& w : Split(t, L' ')) std::erase(g2.in, U8(w)); if (g2.in.empty()) continue; k->gives[id] = g2; k->Save(); }   // they didn't claim it in time: others are drawn
        else { const int64_t every = std::max<int64_t>(120, _wtoi64(Word(t).c_str())); Word(t); const std::wstring next = std::to_wstring(every) + L" " + std::to_wstring(now + every) + L" " + t; int code = 200;
            if (is("timer:")) { if (ConfOn(g, "timer.busy")) { std::string out; if (b.Rest("GET", "/channels/" + id + "/messages?limit=1", "", &out) == 200 && !ParseJson(out).a.empty() && ParseJson(out).a[0]["author"]["id"].s == b.id) { SetConf(g, j.key, next); continue; } } code = Speak(b, id, Words(b, g, t, J()), ""); } else if (is("pfp:")) { if (const std::wstring u = NewPfp(b, t); !u.empty()) code = Speak(b, id, L"{embed}$v{image: " + u + L"}", ""); }
            else { std::wstring no; if (ConfOn(g, "nuke.archive")) ArchivePins(b, g, id, &no); SetConf(g, j.key, L""); std::string fresh; code = Renewed(b, g, id, &fresh); if (code / 100 == 2) { SetConf(g, "nuke:" + fresh, next); if (!t.empty()) Speak(b, fresh, Words(b, g, t, J()), ""); continue; } }
            if (code == 404) SetConf(g, j.key, L""); else SetConf(g, j.key, next); }
    }
    for (auto& x : sticky) { const std::string g = x.substr(0, x.find(' ')), ch = x.substr(x.find(' ') + 1), old = ConfId(g, "stuck:" + ch); const std::wstring t = Conf(g, "sticky:" + ch); std::string out; if (t.empty()) continue; if (!old.empty()) b.Rest("DELETE", "/channels/" + ch + "/messages/" + old, ""); if (Speak(b, ch, Words(b, g, t, J()), "", &out) == 200) SetConf(g, "stuck:" + ch, W(ParseJson(out)["id"].s)); }
    for (auto& j : live) { std::wstring t = j.v; const std::string ch = U8(Word(t)), id = U8(t); const std::wstring body = j.key == "tickets" ? L"{embed}$v{title: Tickets}$v{description: " + TicketBoard(j.g) + L"}$v{timestamp}" : j.key == "streaks" ? L"{embed}$v{title: Streaks}$v{description: " + TopStreaks(j.g) + L"}$v{timestamp}" : L"{embed}$v{title: " + std::wstring(j.key == "voice" ? L"Voice" : L"Chat") + L" leaderboard}$v{description: " + TopText(j.g, j.key == "voice" ? "vxp:" : "xp:") + L"}$v{timestamp}"; if (b.Rest("PATCH", "/channels/" + ch + "/messages/" + id, Body(body, "") + "}") == 404) SetConf(j.g, "live:" + j.key, L""); }
    if (minutely) SaveDays();
    if (minutely) {   // XP in voice, and tickets that are quiet
        std::map<std::string, std::vector<std::string>> rooms; { Kept k; for (auto& v : k->voice) rooms[v.first.substr(0, v.first.find(' ')) + " " + v.second].push_back(v.first.substr(v.first.find(' ') + 1)); }
        for (auto& r : rooms) { const std::string g = r.first.substr(0, r.first.find(' ')), ch = r.first.substr(r.first.find(' ') + 1); if (!ConfOn(g, "levels") || !ConfOn(g, "levels.voice")) continue; const bool awake = ConfOn(g, "levels.awake"); if (awake && r.second.size() < 2) continue; for (auto& u : r.second) { { std::lock_guard<std::mutex> l(Talk().m); if (awake && Talk().quiet[g + " " + u]) continue; } Person p; { std::lock_guard<std::mutex> l(People().m); p = People().all[g + " " + u]; } std::vector<std::string> roles; for (auto& x : Split(W(p.roles), L',')) roles.push_back(U8(x)); GiveXp(b, g, ParseJson(Ob({{"id", Js(u)}, {"username", Js(p.user)}, {"global_name", p.shown.empty() ? "" : Js(p.shown)}})), roles, ch, 5, true); } }
        std::map<std::string, Ticket> tickets; { Kept k; tickets = k->tickets; } for (auto& y : tickets) { const std::string& g = y.second.guild; const int64_t last = _wtoi64(Tk(g, y.first, "last").c_str()); if (!last || !Tk(g, y.first, "shut").empty()) continue; for (auto& x : Under(g, "tka:")) { const J j = ParseJson(U8(x.second)); if (j["off"].b || j["when"].s != "quiet") continue; std::wstring w = W(j["what"].s); const double secs = TakeTime(w); std::wstring done = Tk(g, y.first, "nudged"); if (secs <= 0 || now - last < secs || done.find(W(x.first) + L" ") != std::wstring::npos) continue; SetTk(g, y.first, "nudged", done + W(x.first) + L" "); if (Low(W(j["do"].s)) == L"close") { SetTk(g, y.first, "why", L"nobody wrote for " + Span(secs)); EndTicket(b, g, y.first, y.second, b.id); if (ConfOn(g, "tickets.keep")) ShutTicket(b, g, y.first, y.second, true); else DropTicket(b, g, y.first); break; } Speak(b, y.first, At(y.second.user) + L" " + Words(b, g, W(j["do"].s), ParseJson("{\"id\":" + Js(y.second.user) + "}")), y.second.user); } }
    }
    if (hourly) for (auto& g : servers) Hourly(b, g, now); static std::map<std::string, std::wstring> named; if (!tens) return;   // counters: Discord allows two renames in 10 minutes
    std::vector<Job> counters; { Kept k; for (auto& s : k->conf) for (auto it = s.second.lower_bound("count:"); it != s.second.end() && it->first.rfind("count:", 0) == 0; ++it) counters.push_back({s.first, it->first.substr(6), it->second}); }
    for (auto& j : counters) if (const std::wstring name = Counted(b, j.g, j.v); !name.empty() && named[j.key] != name && b.Rest("PATCH", "/channels/" + j.key, "{\"name\":" + Jw(name) + "}") / 100 == 2) named[j.key] = name;
}

// ---------------------------------------------------------------- the dashboard (dash.cpp) asks, over a pipe only this Windows account can write to
const char* kLists[] = {"auto:", "alias:", "custom:", "sticky:", "timer:", "img:", "count:", "lvl:", "keep:", "nick:", "trust:", "ignore:", "bait:", "react:", "tag:"};   // what it shows with a Remove button
std::string Dash(Bot& b, const J& q) {
    const std::string &what = q["do"].s, &g = q["id"].s, &key = q["key"].s; std::string out; const std::wstring value = W(q["value"].s); auto no = [](const std::wstring& t) { return "{\"error\":" + Jw(t) + "}"; };
    if (what == "servers") {
        const int code = b.Rest("GET", "/users/@me/guilds?with_counts=true", "", &out); if (code != 200) return no(L"Discord isn't answering right now.");
        auto used = [](const std::string& id) { Kept k; auto it = k->conf.find(id); return it != k->conf.end() && std::any_of(it->second.begin(), it->second.end(), [](auto& y) { return y.first.rfind("day:", 0) != 0; }); };   // something is set up there
        std::vector<std::string> v; for (auto& x : ParseJson(out).a) v.push_back(Ob({{"id", Js(x["id"].s)}, {"name", Js(x["name"].s)}, {"icon", x["icon"].s.empty() ? "" : Js(x["icon"].s)}, {"used", used(x["id"].s) ? "true" : ""}, {"members", std::to_string((int)x["approximate_member_count"].n)}, {"online", std::to_string((int)x["approximate_presence_count"].n)}}));
        return Ob({{"servers", Ar(v)}, {"app", Js(b.app)}, {"name", Js(Safe(b, &Bot::me))}});
    }
    if (!IsId(g)) return no(L"Which server?"); const J d = ParseJson("{\"guild_id\":" + Js(g) + "}"); Place p; p.id = g; p.boss = true; p.can = ~0ull; p.top = INT_MAX;   // whoever sits at this PC owns the bot
    const int code = b.Rest("GET", "/guilds/" + g, "", &out); if (code != 200) return no(code == 404 || code == 403 ? L"The bot isn't in that server any more." : L"Discord isn't answering right now."); p.g = ParseJson(out); p.ok = true;
    if (what == "server") {
        std::vector<std::string> roles, chans, cases, lists, cmds; std::string vals; for (auto& r : p.g["roles"].a) if (r["id"].s != g) roles.push_back(Ob({{"id", Js(r["id"].s)}, {"name", Js(r["name"].s)}, {"at", std::to_string((int)r["position"].n)}}));
        if (b.Rest("GET", "/guilds/" + g + "/channels", "", &out) == 200) for (auto& c : ParseJson(out).a) if (c["type"].n == 0 || c["type"].n == 5) chans.push_back(Ob({{"id", Js(c["id"].s)}, {"name", Js(c["name"].s)}, {"at", std::to_string((int)c["position"].n)}})); for (auto& f : kFields) vals += (vals.empty() ? "" : ",") + Js(f.key) + ":" + Jw(FieldNow(g, f));
        auto all = Under(g, "case:"); for (size_t i = all.size(); i-- && cases.size() < 200;) cases.push_back("{\"n\":" + std::to_string(atoi(all[i].first.c_str())) + "," + U8(all[i].second).substr(1)); for (auto start : kLists) for (auto& x : Under(g, start)) lists.push_back(Ob({{"kind", Js(std::string(start, strlen(start) - 1))}, {"at", Js(x.first)}, {"what", Jw(x.second.substr(0, 200))}}));
        for (auto& n : Names()) if (n != L"access" && n != L"remove" && n != L"ping" && n != L"whitelist") cmds.push_back(Ob({{"name", Jw(n)}, {"off", Conf(g, "off:all:" + U8(n)).empty() ? "" : "true"}})); SaveDays();
        std::vector<std::string> days; const int64_t day = DayNow(); for (auto& x : Under(g, "day:")) if (_atoi64(x.first.c_str()) > day - 14) { std::wstring t = x.second; std::string one = "[" + std::to_string(_atoi64(x.first.c_str()) - day); for (int i = 0; i < 3; i++) one += "," + std::to_string(_wtoi(Word(t).c_str())); days.push_back(one + "]"); }   // 0: today, -1: yesterday
        int desks = 0, hub = 0; { Kept k; for (auto& x : k->desks) desks += x.second.guild == g; hub = (int)k->hubs.count(g); }
        return Ob({{"days", Ar(days)}, {"made", Ob({{"Tickets", std::to_string(desks + (int)Under(g, "tp:").size())}, {"Voice", std::to_string(hub)}})}, {"id", Js(g)}, {"roles", Ar(roles)}, {"channels", Ar(chans)}, {"values", "{" + vals + "}"}, {"cases", Ar(cases)}, {"lists", Ar(lists)}, {"commands", Ar(cmds)}});
    }
    if (what == "set") { for (auto& f : kFields) if (key == f.key) { const std::wstring bad = SetField(b, d, p, f, value); return bad.empty() ? "{\"value\":" + Jw(FieldNow(g, f)) + "}" : no(bad); } for (auto& n : Names()) if (key == "off:all:" + U8(n) && n != L"access") { SetConf(g, key, value == L"1" ? L"1" : L""); return "{}"; } }
    if (what == "drop") { bool ok = key.rfind("case:", 0) == 0; for (auto s : kLists) ok = ok || key.rfind(s, 0) == 0; if (ok) { SetConf(g, key.rfind("case:", 0) == 0 ? CaseKey(atoi(key.c_str() + 5)) : key, L""); return "{}"; } } return no(L"The bot doesn't know that. Update it.");
}
