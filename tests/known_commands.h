// Names of server commands that other bots have, for the self-test: each has to work here when it's typed, and be in the / menu (ManageTest in src/bot.cpp).
const char kTheirsA[] = R"(prefix
prefix set
prefix self
prefix remove
boosterrole
boosterrole icon
boosterrole limit
boosterrole base
boosterrole cleanup
boosterrole color
boosterrole random
boosterrole award
boosterrole award unset
boosterrole award view
boosterrole filter
boosterrole filter list
boosterrole remove
boosterrole list
boosterrole link
boosterrole share
boosterrole share max
boosterrole share limit
boosterrole share list
boosterrole share remove
boosterrole dominant
boosterrole rename
settings
settings premiumrole
settings dj
settings resetcases
settings reset
settings jailmsg
settings config
settings autonick
settings baserole
settings jail
settings muted
settings joinlogs
settings jailroles
settings jailrole
settings googlesafetylevel
settings modlog
settings disablecustomfms
settings rmuted
settings imuted
settings staff
settings staff list
settings autoplay
boosts
boosts view
boosts variables
boosts add
boosts list
boosts remove
alias
alias remove
alias reset
alias add
alias list
alias removeall
alias view
stickymessage
stickymessage list
stickymessage remove
stickymessage view
stickymessage add
welcome
welcome view
welcome variables
welcome remove
welcome list
welcome add
goodbye
goodbye variables
goodbye add
goodbye view
goodbye remove
goodbye list
imgonly
imgonly add
imgonly list
imgonly remove
invoke
invoke unmute
invoke unmute dm
invoke unmute dm view
invoke unmute message
invoke unmute message view
invoke kick
invoke kick message
invoke kick message view
invoke kick dm
invoke kick dm view
invoke tempban
invoke tempban dm
invoke tempban dm view
invoke tempban message
invoke tempban message view
invoke unban
invoke unban dm
invoke unban dm view
invoke unban message
invoke unban message view
invoke softban
invoke softban dm
invoke softban dm view
invoke softban message
invoke softban message view
invoke jail
invoke jail message
invoke jail message view
invoke jail dm
invoke jail dm view
invoke untimeout
invoke untimeout message
invoke untimeout message view
invoke untimeout dm
invoke untimeout dm view
invoke iunmute
invoke iunmute message
)"
R"(invoke iunmute message view
invoke mute
invoke mute message
invoke mute message view
invoke mute dm
invoke mute dm view
invoke ban
invoke ban message
invoke ban message view
invoke ban dm
invoke ban dm view
invoke imute
invoke imute message
invoke imute message view
invoke unjail
invoke unjail message
invoke unjail message view
invoke unjail dm
invoke unjail dm view
invoke warn
invoke warn message
invoke warn message view
invoke warn dm
invoke warn dm view
invoke rmute
invoke rmute message
invoke rmute message view
invoke runmute
invoke runmute message
invoke runmute message view
invoke hardban
invoke hardban message
invoke hardban message view
invoke timeout
invoke timeout dm
invoke timeout dm view
invoke timeout message
invoke timeout message view
filter
filter invites
filter invites exempt
filter invites exempt list
filter massmention
filter massmention exempt
filter massmention exempt list
filter spoilers
filter spoilers exempt
filter spoilers exempt list
filter links
filter links exempt
filter links exempt list
filter links whitelist
filter regex
filter emoji
filter emoji exempt
filter emoji exempt list
filter wordmigrate
filter exempt
filter exempt list
filter remove
filter whitelist
filter reset
filter snipe
filter musicfiles
filter musicfiles exempt
filter musicfiles exempt list
filter add
filter spam
filter spam exempt
filter spam exempt list
filter caps
filter caps exempt
filter caps exempt list
filter list
autoresponder
autoresponder list
autoresponder list tickets
autoresponder remove
autoresponder role
autoresponder role add
autoresponder role add list
autoresponder role remove
autoresponder role remove list
autoresponder variables
autoresponder update
autoresponder exclusive
autoresponder exclusive list
autoresponder add
autoresponder reset
pagination
pagination remove
pagination add
pagination list
pagination set
pagination delete
pagination reset
pagination restorereactions
pagination update
enablecommand
enablecommand all
copydisabled
disablecommand
disablecommand list
disablecommand all
enableevent
enableevent all
disableevent
disableevent all
disableevent list
enablemodule
enablemodule all
disablemodule
disablemodule list
disablemodule all
ignore
ignore remove
ignore add
ignore list
seticon
setsplashbackground
)"
R"(setbanner
unpin
pin
firstmessage
pins
pins config
pins set
pins reset
pins archive
pins unpin
pins channel
webhook
webhook edit
webhook lock
webhook delete
webhook unlock
webhook send
webhook create
webhook list
fakepermissions
fakepermissions add
fakepermissions remove
fakepermissions reset
fakepermissions list
extractstickers
extractemotes
reposter
reposter embed
reposter strict
reposter suppress
reposter delete
reposter prefix
suggest
suggest reactions
suggest consider
suggest progress
suggest config
suggest threads
suggest reply
suggest lock
suggest deny
suggest ignore
suggest ignore list
suggest unlock
suggest review
suggest review channel
suggest approve
suggest set
suggest reset
customize
customize banner
customize bio
customize avatar
badge
badge channel
badge role
badge role add
badge role remove
badge role list
badge sync
badge message
badge message view
honeypot
honeypot list
honeypot remove
honeypot add
tempban
remind
remind list
remind remove
reminders
warn
thread
thread rename
thread unlock
thread add
thread lock
thread remove
thread watch
thread watch list
lockdown
lockdown all
lockdown role
lockdown ignore
lockdown ignore remove
lockdown ignore list
lockdown ignore add
moveall
unlock
unlock all
stripstaff
jail
modstats
warnings
moderationhistory
history
history view
history removeall
history remove
jaillist
proof
proof remove
proof list
proof set
proof add
proof view
caselog
reason
timeout
timeout list
untimeout
mute
unmute
imute
iunmute
rmute
runmute
notes
notes add
notes clear
)"
R"(notes remove
hardban
hardban list
clearinvites
drag
unbanall
unbanall cancel
unban
softban
ban
ban purge
ban recent
unjail
temprole
temprole list
role
role delete
role icon
role remove
role humans
role humans remove
role add
role mentionable
role cancel
role edit
role topcolor
role restore
role hoist
role bots
role bots remove
role color
role color gradient
role create
role has
role has remove
purge
purge after
purge webhooks
purge between
purge links
purge humans
purge endswith
purge reactions
purge stickers
purge mentions
purge activity
purge emoji
purge startswith
purge emotes
purge upto
purge embeds
purge files
purge images
purge contains
purge before
purge bots
dump
nuke
nuke remove
nuke list
nuke archive
nuke add
nuke view
newmembers
recentban
talk
unhide
hide
slowmode
slowmode on
slowmode off
revokefiles
revokefiles on
revokefiles off
setup
rename
restrictcommand
restrictcommand reset
restrictcommand list
restrictcommand remove
restrictcommand add
stickyrole
stickyrole remove
stickyrole add
stickyrole list
raid
forcenickname
forcenickname list
topic
naughty
setupmute
permissions
antinuke
antinuke webhook
antinuke channel
antinuke vanity
antinuke config
antinuke admin
antinuke ban
antinuke botadd
antinuke permissions
antinuke emoji
antinuke list
antinuke whitelist
antinuke admins
antinuke role
antinuke kick
antiraid
antiraid newaccounts
antiraid whitelist
antiraid whitelist view
antiraid avatar
antiraid config
antiraid state
antiraid massjoin
counter
counter set
counter list
counter remove
counter add
)"
R"(autorole
autorole add
autorole remove
autorole reset
autorole list
buttonrole
buttonrole remove
buttonrole list
buttonrole removeall
buttonrole reset
buttonrole add
reactionrole
reactionrole restore
reactionrole list
reactionrole add
reactionrole removeall
reactionrole reset
reactionrole remove
starboard
starboard ignore
starboard ignore list
starboard jumpurl
starboard reset
starboard unlock
starboard selfstar
starboard timestamp
starboard color
starboard lock
starboard set
starboard emoji
starboard attachments
starboard threshold
starboard config
clownboard
clownboard ignore
clownboard ignore list
clownboard emoji
clownboard timestamp
clownboard reset
clownboard attachments
clownboard config
clownboard selfstar
clownboard jumpurl
clownboard color
clownboard unlock
clownboard threshold
clownboard lock
clownboard set
bumpreminder
bumpreminder autoclean
bumpreminder channel
bumpreminder autolock
bumpreminder message
bumpreminder message view
bumpreminder thankyou
bumpreminder thankyou view
bumpreminder config
clearsnipe
reactionhistory
reactionsnipe
editsnipe
snipe
timer
timer list
timer remove
timer view
timer add
timer activity
reaction
reaction clear
reaction add
reaction delete
reaction deleteall
reaction list
reaction owner
reaction messages
reaction messages list
previousreact
previousreact list
previousreact delete
previousreact owner
previousreact clear
previousreact add
previousreact deleteall
noselfreact
noselfreact toggle
noselfreact bypass
noselfreact exempt
noselfreact exempt list
noselfreact emoji
noselfreact emoji list
noselfreact punishment
log
log remove
log ignore
log ignore list
log color
log color list
log add
levels
levels cleanup
levels reset
levels update
levels sync
levels stackroles
levels config
levels messagemode
levels setrate
levels lock
levels ignore
levels remove
levels roles
levels messages
levels leaderboard
levels leaderboard rename
levels message
levels message view
levels list
levels add
levels unlock
)"
R"(setxp
removexp
setlevel
giveaways
giveaways end
giveaways list
giveaways reroll
giveaways start
giveaways edit
giveaways edit color
giveaways edit roles
giveaways edit maxlevel
giveaways edit prize
giveaways edit age
giveaways edit host
giveaways edit image
giveaways edit description
giveaways edit winners
giveaways edit stay
giveaways edit requiredroles
giveaways edit thumbnail
giveaways edit minlevel
giveaways edit duration
giveaways cancel
voicemaster
voicemaster category
voicemaster category private
voicemaster default
voicemaster default name
voicemaster default region
voicemaster default interface
voicemaster default role
voicemaster default bitrate
voicemaster sendinterface
voicemaster reset
voicemaster ghost
voicemaster lock
voicemaster claim
voicemaster unlock
voicemaster unghost
voicemaster role
voicemaster music
voicemaster name
voicemaster limit
voicemaster status
voicemaster configuration
voicemaster transfer
voicemaster bitrate
voicemaster join
voicemaster join role
voicemaster permit
voicemaster reject
voicemaster setup
sticker
sticker cleanup
sticker tag
sticker add
sticker remove
sticker rename
emoji
emoji rename
emoji add
emoji stats
emoji removemany
emoji removeduplicates
emoji remove
emoji information
emoji addmany
inviteinfo
boosters
boosters lost
roles
emotes
bots
members
highlight
highlight remove
highlight list
highlight reset
highlight ignore
highlight ignore list
highlight add
seen
membercount
roleinfo
channelinfo
avatar
serveravatar
serverbanner
banner
guildicon
guildbanner
splash
serverinfo
userinfo
birthday
birthday unlock
birthday list
birthday set
birthday celebrate
birthday celebrate list
birthday config
birthday lock
birthday role
birthday channel
embed
embed list
embed copy
embed delete
embed preview
embed create
quickpoll
afk
afk mentions
poll
editembed
createembed
embedcode
addemote
help
)"
R"(invites
gnames
clearnames
cleargnames
names
)";
const char kTheirsB[] = R"(tickets claim
tickets unclaim
tickets close
tickets closerequest
tickets notes
tickets reopen
tickets delete
tickets reason
tickets transcript
tickets rename
tickets move
tickets deny
tickets allow
tickets access
tickets list
tickets stats
tickets menu
tickets forms
tickets resend
tickets blacklist
tickets profile
tickets profiles
confess
confessions config
confessions block
confessions unblock
confessions delete
confessions author
confessions reset
clownboard config
levels leaderboard view
levels rank
levels roles
levels config
levels sync
levels messages
levels cleanup
levels reset
levels setxp
levels setlevel
levels removexp
levels import
starboard config
giveaways start
giveaways end
giveaways cancel
giveaways reroll
giveaways menu
suggest create
suggest reply
suggest consider
suggest reset
suggest progress
suggest deny
suggest approve
suggest config
birthday view
birthday set
birthday list
birthday config
tags use
tags add
tags random
tags search
tags remove
tags menu
bumpreminder config
antinuke whitelist add
antinuke whitelist remove
antinuke admin add
antinuke admin remove
antinuke config
antiraid whitelist add
antiraid whitelist remove
antiraid config
antiraid raid
filter word add
filter word remove
filter word menu
filter word reset
filter word migrate
filter points member
filter points clear
filter names config
filter names cleanup
filter set
filter clear
filter config
filter automod
backup
logs ignore add
logs ignore remove
logs ignore list
logs menu
logs forum
logs message
reaction messages set
reaction messages remove
reaction messages menu
reaction previousreact add
reaction previousreact remove
reaction previousreact menu
reaction apply
reaction add
reaction remove
reaction menu
reaction history
reaction noselfreact
access command set
access command all
access command list
access module set
access module all
access module list
access event set
access event all
access event list
access restrict add
access restrict remove
access restrict menu
)"
R"(access fakepermissions add
access fakepermissions remove
access fakepermissions menu
access copy
settings staff menu
settings jail config
settings reset
settings resetcases
settings snipe
settings config
autoresponder add
autoresponder remove
autoresponder menu
prefix view
prefix set
prefix remove
prefix self
prefix selfremove
config welcome add
config welcome remove
config welcome menu
config goodbye add
config goodbye remove
config goodbye menu
config boosts add
config boosts remove
config boosts menu
config reposter
config set icon
config set splash
config set banner
config customize namestyle
config customize avatar
config customize banner
config customize bio
config webhook create
config webhook delete
config webhook menu
config setup
config stickymessage add
config stickymessage remove
config stickymessage menu
config imgonly add
config imgonly remove
config imgonly menu
config alias add
config alias remove
config alias menu
config embed preview
config embed menu
config embed code
config embed edit
config component preview
config component menu
config component code
config component edit
config invites list
config invites clear
config roleplay
config clearsnipe
config soundboard add
config soundboard remove
config soundboard list
ce
badge config
badge sync
automation leaderboard config
automation pagination set
automation pagination add
automation pagination delete
automation pagination remove
automation pagination menu
automation pins config
automation publisher add
automation publisher remove
automation publisher menu
automation timer add
automation timer remove
automation timer menu
automation counter add
automation counter remove
automation counter menu
emoji add
emoji remove
emoji addmany
emoji removemany
emoji menu
emoji steal
emoji information
sticker add
sticker remove
sticker menu
ignore add
ignore remove
ignore menu
voicemaster setup
voicemaster reset
voicemaster lock
voicemaster unlock
voicemaster ghost
voicemaster unghost
voicemaster name
voicemaster status
voicemaster limit
voicemaster bitrate
voicemaster music
voicemaster role
voicemaster permit
voicemaster reject
voicemaster claim
voicemaster transfer
voicemaster menu
voicemaster config
voicemaster info
role has add
role has remove
role humans add
role humans remove
role bots add
role bots remove
)"
R"(role color set
role color gradient
role user
role clear
role stripstaff
role temproles
role icon
role restore
role cancel
role hoist
role mentionable
role edit
role add
role remove
role delete
role create
role topcolor
boosterrole share set
boosterrole share remove
boosterrole share list
boosterrole filter add
boosterrole filter remove
boosterrole color
boosterrole dominant
boosterrole random
boosterrole remove
boosterrole rename
boosterrole icon
boosterrole clear
boosterrole link
boosterrole menu
autorole reactionrole add
autorole reactionrole remove
autorole reactionrole menu
autorole buttonrole add
autorole buttonrole remove
autorole buttonrole menu
autorole dropdownrole create
autorole dropdownrole add
autorole dropdownrole remove
autorole dropdownrole menu
autorole stickyrole add
autorole stickyrole remove
autorole stickyrole menu
autorole add
autorole remove
autorole menu
snipe message
snipe edit
snipe reaction
kick
warn add
warn list
ban
purge chat
purge reactions
history
timeout add
timeout remove
timeout list
mute image add
mute image remove
mute image list
mute reaction add
mute reaction remove
mute reaction list
mute add
mute remove
mute list
mute setup
jail add
jail remove
jail list
unban user
unban all
unban cancel
lockdown ignore add
lockdown ignore remove
lockdown ignore list
lockdown channel
lockdown unlock
lockdown all
lockdown unlockall
lockdown role
lockdown clear
case notes menu
case notes add
case notes remove
case proof menu
case proof add
case proof remove
case view
case reason
case remove
case removeall
case recentbans
rename
forcenickname set
forcenickname remove
forcenickname list
drag
channel thread add
channel thread remove
channel thread rename
channel thread lock
channel thread unlock
channel thread watch
channel thread watchlist
channel nuke now
channel nuke add
channel nuke archive
channel nuke remove
channel nuke view
channel nuke list
channel info
channel topic
channel slowmode
channel revokefiles
channel hide
channel unhide
)"
R"(channel talk
channel copyperms
channel naughty
channel moveall
channel pin
channel unpin
channel firstmessage
channel poll
channel quickpoll
invoke set
invoke clear
invoke view
)";
const char kTheirsC[] = R"(alias
alias add
alias list
alias remove
alias removeall
alias reset
appeal
appeal channel
appeal form
appeal form add
appeal form list
appeal form remove
appeal idlookup
appeal invite
appeal logs
appeal off
appeal on
appeal pending
appeal retain
appeal setup
appeal slug
appeal unban
appeal variables
autopfp add
autopfp interval
autopfp list
autopfp remove
autopfp test
autoreact
autoreact add
autoreact list
autoreact remove
autoreact reset
autoresponder
autoresponder add
autoresponder list
autoresponder match
autoresponder raw
autoresponder remove
autoresponder reset
autoresponder restrict add
autoresponder restrict remove
autoresponder restrict reset
autoresponder role add
autoresponder role remove
autoresponder update
autorole
autorole add
autorole list
autorole remove
autorole reset
autothread
autothread add
autothread archive
autothread list
autothread name
autothread remove
autothread reset
backup
backup create
backup delete
backup list
backup rename
backup restore
backup view
badge
badge channel
badge config
badge message
badge off
badge on
badge reset
badge role
badge role add
badge role list
badge role remove
badge toggle
badge variables
boost
boost channel
boost message
boost remove
boost test
boost view
boosterrole
boosterrole base
boosterrole color
boosterrole create
boosterrole delete
boosterrole filter add
boosterrole filter list
boosterrole filter remove
boosterrole hoist
boosterrole icon
boosterrole include
boosterrole limit
boosterrole list
boosterrole name
boosterrole off
boosterrole setup
boosterrole share
boosterrole shares leave
boosterrole shares list
boosterrole shares max
boosterrole shares remove
boosterrole sync
bump
buttonrole
buttonrole add
buttonrole builder
buttonrole help
buttonrole list
buttonrole remove
buttonrole removeall
buttonrole reset
chatbot
chatbot avatar
chatbot block
chatbot channel
chatbot chatter
)"
R"(chatbot create
chatbot default
chatbot delete
chatbot knowledge
chatbot length
chatbot memory
chatbot mentions
chatbot note
chatbot off
chatbot on
chatbot personality
chatbot rename
chatbot reset
chatbot rules
chatbot unblock
confess
confessions
confessions add
confessions blacklist add
confessions blacklist list
confessions blacklist remove
confessions blacklist reset
confessions category add
confessions category list
confessions category remove
confessions config
confessions emojis reset
confessions emojis set
confessions emojis view
confessions logs
confessions message
confessions message reset
confessions message view
confessions mute
confessions panel
confessions remove
confessions theme
confessions unmute
confessions variables
confessions weekly
config
config fun birthday
config fun brainrotlock
config fun chatbot
config fun lockstudio
config fun roleplay
config fun swear
config fun uwulock
config leveling leveling
config leveling live
config leveling partner
config leveling streaks
config messages autoreact
config messages autoresponder
config messages autothread
config messages quote
config messages starboard
config messages sticky
config messages tags
config moderation analytics
config moderation approvals
config moderation denyperm
config moderation jail
config moderation lockdown
config moderation logging
config moderation modlog
config moderation muteroles
config moderation protect
config moderation restrict
config moderation warn
config roles autorole
config roles buttonrole
config roles reactionrole
config roles staff
config roles vcrole
config security antinuke
config security antiraid
config security antiselfreact
config security auditlog
config security disable
config security fakepermissions
config security filter
config security honeypot
config security verification
config security verificationgg
config server appeal
config server autopfp
config server backup
config server boost
config server boosterrole
config server churnwatch
config server confess
config server customize
config server discovery
config server invites
config server invoke
config server joindm
config server language
config server leave
config server persona
config server pingonjoin
config server prefix
config server rep
config server replytheme
config server tracking
config server voicemaster
config server welcome
config server wrappedawards
config socials feeds
config utility alias
config utility bumpreminder
config utility counters
config utility counting
config utility custom
config utility giveaway
config utility imageonly
config utility lastfm
config utility linkedaccounts
config utility music
config utility musicpanel
)"
R"(config utility pagination
config utility schedule
config utility sets
config utility tickets
config utility timers
config utility webhook
config utility workflows
configure
counter
counter add
counter list
counter options
counter remove
counting
counting edit
counting leaderboard
counting limit
counting off
counting on
counting reset
counting set
counting stats
counting toggle
counting variables
custom
custom add
custom list
custom raw
custom remove
custom rename
custom reset
custom test
customize
customize admins
customize avatar
customize banner
customize bio
customize name
customize reset
customize style
customize theme
customize theme color
customize theme emoji
customize theme reset
customize theme view
disable
disable channel
disable list
disable reset
disable role
disable whitelist
disable whitelist add
disable whitelist list
disable whitelist remove
discovery
discovery banner
discovery bump
discovery config
discovery description
discovery language
discovery off
discovery on
discovery overview
discovery preview
discovery reminder
discovery stats
discovery tag add
discovery tag list
discovery tag remove
discovery toggle
enable
giveaway
giveaway award
giveaway blacklist
giveaway claimtime
giveaway dmcreator
giveaway dmwinners
giveaway edit description
giveaway edit duration
giveaway edit prize
giveaway edit winners
giveaway end
giveaway list
giveaway message
giveaway message reset
giveaway message view
giveaway preset list
giveaway preset remove
giveaway preset save
giveaway reroll
giveaway setmax
giveaway start
giveaway template
giveaway variables
greedlog
greedlog alerts
greedlog entry
greedlog revert
invites
invites bonus add
invites bonus remove
invites channel
invites codes
invites config
invites deduct
invites fake
invites leaderboard
invites off
invites on
invites reset
invites toggle
invites variables
invites view
invites who
invoke
invoke channel
invoke list
invoke remove
invoke reset
invoke set
)"
R"(invoke variables
invoke view
joindm
joindm config
joindm message
joindm off
joindm on
joindm reset
joindm test
joindm toggle
language
leave
leave autodelete
leave channel
leave channels
leave channels add
leave channels list
leave channels message
leave channels remove
leave config
leave disable
leave enable
leave message
leave reset
leave setup
leave test
leave toggle
level
level add
level antiafk
level card
level cardbackground
level cardbranding
level channel
level coins
level config
level decay
level dm
level event
level graph
level hide
level ignore
level leaderboard
level message
level milestone
level milestone add
level milestone remove
level monthly
level multiplier
level multiplier add
level multiplier remove
level rank
level remove
level removexp
level reset all
level reset user
level roles
level setlevel
level setrate
level setxp
level stackroles
level sync
level text
level unhide
level voice
level weekly
live list
live remove
live text
live voice
logs
logs add
logs color
logs ignore
logs ignore list
logs remove
logs view
pagination
pagination add
pagination list
pagination remove
pagination restorereactions
pagination set
partner
partner channel
partner channel add
partner channel remove
partner cleanup
partner config
partner cooldown
partner history
partner leaderboard
partner log
partner managers
partner managers add
partner managers remove
partner message
partner remove
partner reset
partner roles
partner roles add
partner roles remove
partner setup
partner stats
partner variables
partner xp
persona
pingonjoin
pingonjoin config
pingonjoin message
pingonjoin off
pingonjoin on
prefix
prefix remove
prefix self
prefix set
rankcard
rankcard background
rankcard color
rankcard theme
)"
R"(reactionrole
reactionrole add
reactionrole builder
reactionrole help
reactionrole list
reactionrole remove
reactionrole reset
restrict
restrict allow
restrict deny
restrict list
restrict remove
restrict reset
settings
settings accounts
settings auditlog
settings auditlog alerts
settings auditlog entry
settings auditlog revert
settings auditlog view
settings award
settings award add
settings award list
settings award remove
settings disablecustomfms
settings guild
settings me
settings modlog
settings musicpanel
settings privacy
settings quote
settings quote off
settings quote on
settings quote redirect
settings resetcases
settings staff
settings staff list
settings staff remove
settings suggestions
settings tags
settings vcrole
snipeprotect
starboard
starboard add
starboard attachments
starboard color
starboard ignore
starboard jumpurl
starboard list
starboard message
starboard message reset
starboard message view
starboard move
starboard remove
starboard selfstar
starboard timestamp
starboard unignore
starboard variables
start
stickymessage
stickymessage add
stickymessage list
stickymessage remove
stickymessage view
streaks
streaks board
streaks claim
streaks config
streaks edit
streaks leaderboard
streaks on
streaks preview
streaks restore
streaks stats
streaks toggle
streaks variables
swear
swear edit
swear leaderboard
swear off
swear on
swear profile
swear reset
swear toggle
swear variables
sync
sync everyone
sync me
sync member
ticket add
ticket all
ticket analytics
ticket automation add
ticket automation list
ticket automation off
ticket automation on
ticket automation remove
ticket automation toggle
ticket blacklist
ticket case
ticket claim
ticket close
ticket delete
ticket form
ticket form create
ticket form delete
ticket form fieldadd
ticket form fieldremove
ticket form fields
ticket form list
ticket history
ticket leaderboard
ticket list
ticket list claimed
ticket list closed
ticket list mine
ticket list open
ticket list quiet
ticket list user
ticket list waiting
)"
R"(ticket move
ticket new
ticket note
ticket notes
ticket open
ticket option
ticket option add
ticket option category
ticket option closeonleave
ticket option form
ticket option list
ticket option remove
ticket option support
ticket panel
ticket panel category
ticket panel channel
ticket panel create
ticket panel delete
ticket panel import
ticket panel list
ticket panel logs
ticket panel maxopen
ticket panel send
ticket priority
ticket profile
ticket profiles
ticket reason
ticket remove
ticket rename
ticket reopen
ticket reply
ticket request
ticket requestclose
ticket resolve
ticket savedreply add
ticket savedreply list
ticket savedreply remove
ticket setup
ticket stats
ticket status
ticket statusboard post
ticket statusboard remove
ticket subject
ticket trainee grant
ticket trainee list
ticket trainee revoke
ticket transcript
ticket transfer
ticket unclaim
tracking add
tracking list
tracking remove
tracking username channel
vanity
vanity channel
vanity config
vanity message
vanity reset
vanity role
vanity role add
vanity role list
vanity role remove
vanity set
vanity strict
vanity variables
welcome
welcome autodelete
welcome channel
welcome channels
welcome channels add
welcome channels list
welcome channels message
welcome channels remove
welcome config
welcome disable
welcome enable
welcome message
welcome reset
welcome setup
welcome test
welcome toggle
)";
