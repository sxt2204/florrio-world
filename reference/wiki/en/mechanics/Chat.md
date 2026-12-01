---
title: "Chat"
category: mechanics
source_wiki: en
source_url: "https://official-florrio.fandom.com/wiki/Chat"
page_id: 2118
source_bytes: 26352
last_edited: "2026-11-24T22:24:30Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
The Chat box

The **Chat** is a mechanic in [florr.io](Florr.io), primarily used for communication with nearby players and usage of commands, like access to Guild and Squad options.

## Information

During normal gameplay, the Chat can be accessed from the bottom left corner of the screen and can be activated by clicking on it or pressing [ENTER].

- Opening the Chat presents the user with a list of all recent messages and notifications.
- The player can send messages into the Chat by typing the message into the chat box, and pressing [ENTER].
- Inside the Chat interface, by double-tapping a player's username, players can block that player, send a whisper to them, invite them to their [Squad](Squads), or report an inappropriate message.

The Chat can be disabled at any time in the settings. By pressing [TAB], players can alternate between local, guild and squad chat.

- Alternatively, the commands /local, /guild and /squad can be used on mobile.

### Whispers

*Main article: [Chat/Whispering](Chat/Whispering)*

Whispering is a feature that allows a player to send a direct message to any other online player, regardless if they are in the same server or not.

- The player can use /r or /reply to reply to the latest received whisper.

Whispers can be enabled and disabled at any time in the chat settings.

### Chat Tags

*Main article: [Chat/Tags](Chat/Tags)*

The player can send Chat Tags in the chat, which allow the player to mention [Mobs](Mobs), [Petals](Petals), [Rarities](Rarity), [Talents](Talents), and [Achievements](Achievements) in the Chat that adapt to the viewer's selected language.

- Chat Tags take the format of [[<identifier>:<parameters...>]] .
- The identifier is a single lowercase letter that identifies if it is a **M**ob Tag, **P**etal Tag, **R**arity Tag, **T**alent Tag, or **A**chievement Tag.
- The parameters are specific to each tag. For example, the parameter of 69 in [[a:69]] outputs Skill Issue, because that achievement has an Achievement ID of 69.

## All Chat Messages

|  | Missing Info<br>This section may be missing some information and may not be up to date. Please help out the Florr.io Wiki by adding relevant information. |
| --- | --- |

A list of possible chat messages are below:

| Event | Output text path | Message |
| --- | --- | --- |
| **Super and Unique events** |  |  |
| Super mob spawns in the player's biome | Chat/MobSpawnedHere/Text | A Super [mob] has spawned! |
| Super mob spawns | Chat/MobSpawnedSomewhere/Text | A Super [mob] has spawned somewhere! |
| Super mob is summoned with [Blood Sacrifice](Blood Sacrifice) in the player's biome | Chat/MobSpawnedHere/Special/sacrifice | A Super [mob] has been summoned! |
| Super mob is summoned with [Blood Sacrifice](Blood Sacrifice) | Chat/MobSpawnedSomewhere/Special/sacrifice | A Super [mob] has been summoned somewhere! |
| Super mob defeated | Chat/MobDefeatedUnnamed | A Super [mob] has been defeated! |
| Super mob defeated by 1 player | Chat/MobDefeated/1 | A Super [mob] has been defeated by [user]! |
| Super mob defeated by 2 players | Chat/MobDefeated/2 | A Super [mob] has been defeated by [user] and [user]! |
| Super mob defeated by 3 players | Chat/MobDefeated/3 | A Super [mob] has been defeated by [user], [user], and [user]! |
| Super mob defeated by 4 players | Chat/MobDefeated/4 | A Super [mob] has been defeated by [user], [user], [user], and [user]! |
| Super petal crafted | Chat/PetalCraftedNamed/not-unique | A Super [petal] has been crafted by [user]! |
| Super petal crafted | Chat/PetalCraftedUnnamed/not-unique | A Super [petal] has been crafted! |
| Unique petal forged | Chat/PetalCraftedNamed/unique | The Unique [petal] has been forged by [user]! |
| Unique petal forged | Chat/PetalCraftedUnnamed/unique | The Unique [petal] has been forged! |
| Super petal found | Chat/PetalFoundNamed/generic | A Super [petal] has been found by [user]! |
| Super petal found | Chat/PetalFoundUnnamed/generic | A Super [petal] has been found! |
| Unique [Pharaoh's Crown](Pharaoh's Crown) stolen | Chat/PetalFoundNamed/pharaoh_crown | The Pharaoh's Crown has been stolen by [user]! |
| Unique [Pharaoh's Crown](Pharaoh's Crown) stolen | Chat/PetalFoundUnnamed/pharaoh_crown | The Pharaoh's Crown has been stolen! |
| Unique [Champion's Crown](Champion's Crown) taken | Chat/PetalFoundNamed/champion_crown | The Champion's Crown has been taken by [user]! |
| Unique [Champion's Crown](Champion's Crown) taken | Chat/PetalFoundUnnamed/champion_crown | The Champion's Crown has been taken! |
| **Other global events** |  |  |
| Rare [Square](Square) crafted | Chat/PetalCraftedNamed/not-unique | A Rare Square has been crafted by [user]! |
| Rare [Square](Square) crafted | Chat/PetalCraftedUnnamed/not-unique | A Rare Square has been crafted! |
| Epic [Square](Square) crafted | Chat/PetalCraftedNamed/not-unique | An Epic Square has been crafted by [user]! |
| Epic [Square](Square) crafted | Chat/PetalCraftedUnnamed/not-unique | An Epic Square has been crafted! |
| Legendary [Square](Square) crafted | Chat/PetalCraftedNamed/not-unique | A Legendary Square has been crafted by [user]! |
| Legendary [Square](Square) crafted | Chat/PetalCraftedUnnamed/not-unique | A Legendary Square has been crafted! |
| **Rift events** |  |  |
| [Rift](Rift) opens | Chat/Rift/Opened | A mysterious rift has opened! |
| [Rift](Rift) ending soon | Chat/MatchEnding | This match ends in [timeLeft]. |
| [Rift](Rift) ended | Chat/MatchEnded | Match is over. Good-bye. |
| [Rift](Rift) winner declared | Chat/MatchWinner | [user] is the winner of the match. |
| **Server events** |  |  |
| Server closing | Chat/ServerClosing | This server is scheduled to close in [timeLeft]. |
| Server closed | Chat/ServerClosed | Server is closed, time to leave. |
| Server no longer closing | Chat/ServerNoLongerClosing | Server is no longer scheduled to close. |
| **Player events** |  |  |
| [Revived](Yggdrasil) | Chat/Revived | You were revived by [user]. |
| [Marked](Dark Mark) | Chat/Marked | You were marked by [user]. |
| **Social actions** |  |  |
| Reporting an inappropriate message | Chat/PlayerReported | Player reported. |
| Blocking a player | Chat/PlayerBlocked | [user] has been blocked. |
| Clearing a block list | Chat/CommandError/BlockListCleared | Removed [num] players from block list. |
| Whisper target is invalid | Chat/CommandError/InvalidWhisperTarget | Invalid target. |
| Whisper target cannot be found | Chat/CommandError/WhisperTargetNotFound | Target not found. |
| Whisper target is offline or has Whispers disabled | Chat/CommandError/WhisperTargetNotConnected | Target not connected or not accepting whispers. |
| Whisper target is the player themselves | Chat/CommandError/WhisperSelf | You can keep those thoughts in your head. |
| Attempting to Whisper as a Guest | Chat/CommandError/GuestsCannotSendWhispers | Guests cannot send whispers. |
| Whisper target is a Guest | Chat/CommandError/GuestsCannotReceiveWhispers | Guests cannot receive whispers. |
| Attempting to Whisper with Whispers disabled | Chat/CommandError/WhispersDisabled | You cannot send whispers if you have whispers disabled in the settings. |
| **Penalties** |  |  |
| Having been muted in chat | Chat/Muted | You are not allowed to chat now because of past inappropriate messages.<br>You'll be able to chat again in [timeLeft]. |
| Chatting while being muted | Chat/Muted/Message | I have previously said things which I regret. Now I ponder in silence. |
| Banned | Chat/Banned | You're currently banned so you will not be able to play. |
| Spamming in chat | Chat/Spam | You're doing that too much. |
| No one around the player | Chat/Alone | No one is around to hear you. |
| Negative [star balance](Stars) | Chat/NegativeStars | Your payment for stars was reversed, you cannot play while your balance is negative. |
| Guest account trying to chat | Chat/GuestTooChatty | Sorry, guest accounts have limited chat privileges until they're level [level]. |
| **Errors** |  |  |
| Attempting to chat with all chat channels disabled | Chat/CommandError/NoAvailableChannels | All chat channels are disabled. |
| Attempting to send a long message | Chat/CommandError/MessageTooLong | Message too long. |
| Attempting to send an invalid command | Chat/CommandError/Invalid | Invalid command, type /help to list all commands. |
| Attempting to send a command with a space after the / | Chat/CommandError/SpaceError | There can be no space after the /. |
| Attempting to send a message with nothing in it | Chat/CommandError/EmptyMessage | Message cannot be empty. |
| Attempting to send a command with an invalid amount of arguments | Chat/CommandError/InvalidNumArguments | Invalid number of arguments. |
| Attempting to unblock a target player that isn't in the player's block list | Chat/CommandError/BlockedPlayerNotFound | No such player is on your block list. |
| Attempting to unblock all players when no players are blocked | Chat/CommandError/NoBlockedPlayers | No players are currently blocked. |
| Attempting to use squad commands outside of a squad | Chat/CommandError/NotInSquad | Not in a squad. |
| Attempting to print players with no nearby players | Chat/CommandError/NoFlowersClose | No flowers close enough to you. |
| Attempting to send a command with an invalid value | Chat/CommandError/InvalidValue | Invalid value. |
| Attempting to send a command with an invalid boolean value | Chat/CommandError/InvalidBooleanArgument | Boolean argument must be y or n. |
| Attempting to send a command with an invalid numeric value | Chat/CommandError/InvalidNumberArgument | Number argument must be a valid number. |
| Attempting to send a command with an invalid mob type or ID | Chat/CommandError/InvalidMobTypeArgument | Invalid mob type. |
| Attempting to send a command with an invalid petal name or ID | Chat/CommandError/InvalidPetalArgument | Invalid petal id. |
| Attempting to send a command with an invalid rarity | Chat/CommandError/InvalidMobRarityArgument | Invalid mob rarity. |
| Attempting to send a command with an invalid map | Chat/CommandError/InvalidMap | Invalid map. |
| Attempting to send account-related commands without an account | Chat/CommandError/AccountNotLoaded | Account not loaded. |
| Target player is empty | Chat/CommandError/TargetEmpty | Target can't be empty. |
| Target player is the player themselves | Chat/CommandError/TargetSelf | Can't target yourself. |
| Target player disconnected | Chat/CommandError/TargetDisconnected | Target disconnected. |
| Target player is offline or cannot be found | Chat/CommandError/TargetNotFound | Target not found. |
| Internal error | Chat/CommandError/InternalError | Internal error. |
| Attempting to use guild-related commands with no guild | Chat/CommandError/NotInGuild | You're not in a guild. |
| Attempting to join a guild as a Guest | Chat/CommandError/MustHaveNameToJoinGuild | You must have a name to join a guild. |
| Squad is full | Chat/CommandError/SquadFull | Your squad is full. |
| Attempting to create a squad in the [Rift](Rift) | Chat/CommandError/SquadsNotAllowedInThisMode | Squads are not allowed in this mode. |
| Attempting to join a guild while already in a guild | Chat/CommandError/AlreadyInGuild | You're already in a guild. |
| Attempting to create a guild as a Guest | Chat/CommandError/MustHaveNameToCreateGuild | You must have a name to be able to create guilds. |
| Attempting to create a guild at a low level | Chat/CommandError/MustLevelToCreateGuild | You must be at least level [num] to be able to create guilds. |
| Attempting to create a guild with an invalid guild name | Chat/CommandError/InvalidGuildName | Invalid guild name. |
| Attempting to create a guild with an invalid guild tag | Chat/CommandError/InvalidGuildTag | Invalid guild tag. |
| Attempting to create a guild with a guild tag used by another guild | Chat/CommandError/GuildTagAlreadyInUse | Guild tag is already in use. |
| Guild creation failed unexpectedly | Chat/CommandError/GuildCreateFailed | Failed to create guild. |
| Attempting to leave a guild as the guild leader | Chat/CommandError/CannotLeaveGuildAsLeader | You cannot leave your guild if you're the leader, transfer it first. |
| Attempting to use guild leader commands as a regular guild member | Chat/CommandError/MustBeLeaderToDoThat | You must be the leader to do that. |
| Attempting to invite players to a guild as a regular guild member | Chat/CommandError/MustBeLeaderToInvite | You must be the leader to invite others. |
| Guild is full | Chat/CommandError/GuildFull | Guild is full. |
| Target player is already in a guild | Chat/CommandError/PlayerAlreadyInGuild | Player already has a guild. |
| Target player already has a pending guild invite | Chat/CommandError/PlayerHasPendingGuildInvite | This player already has a pending guild invite. |
| Attempting to accept an expired guild invite | Chat/CommandError/GuildInviteExpired | Invite has already expired. |
| Target of guild kick is the player themselves | Chat/CommandError/GuildCannotKickSelf | You can't kick yourself. |
| Attempting to squad invite a player already in a squad | Chat/CommandError/BothInSquadsAlready | You and that player are both in squads already. |
| Attempting to join a full squad | Chat/CommandError/OtherPlayerSquadFull | That player's squad is full. |
| Attempting to join a squad outside of the player's level range | Chat/CommandError/SquadIncompatibleLevels | Your level isn't compatible enough with theirs to squad. |

[M28](M28), the creator and developer of florr.io, can broadcast messages to the entire server. He is capable of sending text with colours, gradients, and different sizes in the chat.

## Commands

There are currently 17 commands. To start a command, simply type the forward slash "/" and it will show the following commands:

| Name | Description | Functionality | Arguments |
| --- | --- | --- | --- |
| **/help** | *List all commands or list help for a specific command* | This command will list all available command options. | cmd |
| **/guild** | *Sends a message only to other guild members* | Send a message that only other players that share a guild with the player can see. | message |
| **/guild-create** | *Creates a new guild. Name must be 3-13 characters. Tag must be 2-4 characters.* | Creates a new guild with the name and tag, between 3-13 chars and 2-4 chars respectively. | name, tag |
| **/guild-invite** | *Invites player to guild. Must be the leader. Player must be near you.* | Allows the player to invite any target player to their respective guild, provided that the player is the owner of the guild and the target player is within range. | name |
| **/guild-transfer-leader** | *Transfer guild ownership to someone else.* | Transfers the ownership of the player's guild to another member in the guild. The player must specify the member they want to transfer ownership to. | N/A |
| **/guild-motd** | *Sets the Guild MOTD.* | Sets the Message of the Day, displayed in a dark blue box beneath the guild name. The player must be the owner of the guild to do this. | text |
| **/squad** | *Sends a message only to other squad members* | Send a message that only other players that share a squad with the player can see. | message |
| **/squad-invite** | *Invite the target player to the squad.* | Allows the player to invite any target player to their respective squad, provided that the target player is within range. | name |
| **/squad-leave** | *Leaves a squad* | Removes the player from the squad they are in, if the player is in one. | N/A |
| **/whisper**<br>**/w** | *Sends a message to a specific player* | Send a message that only the specified target can see. | target, message |
| **/reply**<br>**/r** | *Reply to the latest received whisper* | Reply to the user who last sent the player a whisper. | message |
| **/local** | *Sends a message only to people around you* | Send a message that only other players near the player can see. | message |
| **/unblock** | *Removes someone from your block list* | Removes the specified user from the list of people the player has blocked. | user |
| **/unblock-all** | *Removes everyone from your block list* | Clears the player's block list, so that the player doesn't have any users blocked. | N/A |
| **/rot-speed** | *Sets petal rotation speed, from 0.0 to 1.0* | Sets the player's petal rotation speed based on the inputted value. 0.0 sets it to 30% of the player's rotation speed, and 1.0 sets it to normal. | value |
| **/print-players** | *Lists the account ID of the players near you* | Lists the account IDs of the few players closest to the player. | N/A |

There are also some developer-exclusive commands. They are not accessible by normal players and functionalities are purely speculation.

| Name | Description | Speculated functionality | Arguments |
| --- | --- | --- | --- |
| **/fake-achievements** | *Make some fake achievement notifications* | Creates fake achievement notifications. | n |
| **/fill-chat** | *Fill chat with messages* | Fills the chat with messages. It is unknown what they are. | size, color, etc. |
| **/disable-save** | *Disables saving progress on this account* | Disables progress saving on the current account, preventing any data from being preserved. | N/A |
| **/reset-talents** | *Resets talent tree* | Resets the user's [talent tree](Talents). | N/A |
| **/one-of-everything** | *Gives 1 petal of every kind* | Gives the user one of every single petal at every rarity. | n |
| **/wipe** | *Removes everything from account* | Wipes all progress from the user's account, effectively resetting them back to the equivalent of a guest account. | N/A |
| **/flush** | *Forces an account flush* | Wipes all account data, effectively erasing account from servers. | N/A |
| **/make-enemies** | *Everyone else is an enemy* | Enables PvP outside of Hel. | N/A |
| **/spawn-mob** | *Spawns a mob* | Spawns a mob with the characteristics specified in the arguments. | type, rarity, normal drops? y/n, enemy? y/n, num, global? y/n |
| **/warp** | *Warp to a specific map* | Warps the user to a specific map. | map |
| **/warp-everyone** | *Warp everyone to a specific map* | Warps everyone in the server and map the player is in to a specific area. | map |
| **/kill** | *Kills self* | What it says on the tin. | N/A |
| **/kill-everyone** | *Kills everyone* | What it says on the tin. | N/A |
| **/revive-everyone** | *Revives everyone* | What it says on the tin. | N/A |
| **/kill-mobs** | *Kills every mob* | Kills every mob currently alive in the same server and map the player is in. | drops? y/n |
| **/revive** | *Revives self* | What it says on the tin. | N/A |
| **/set-loadout** | *Set loadout* | Sets the player's current loadout. | N/A |
| **/set-loadout-all** | *Set everyone's loadout* | Sets everyone's current loadout. | N/A |
| **/levelup** | *Level up* | Increases the user's level by 1. | N/A |
| **/isolate** | *Isolate player* | Sets the target to a seperate layer with the caster. | target |
| **/unisolate** | *Unisolates* | Returns the target to their original layer | target |
| **/change-name** | *Changes flower's name temporarily* | Changes a player's name temporarily. | name |
| **/dev-boss** | N/A | N/A | N/A |
| **/afk-check** | *Runs manual AFK check* | Instantly runs a manual [AFK Check](AFK Check). | N/A |
| **/bot-finder** | *Hehehe* | Checks for automated accounts. | start/y/n/print |
| **/wipe-achievements** | *Wipe achievements* | Wipes the user's [Achievements](Achievements). | N/A |
| **/reset-coin-delay** | *Reset coin trade delay* | Resets the 24hr cooldown between [trading](Trader). | N/A |
| **/bring** | *Bring player to me* | Brings a player to the user's server, map, and position | target |
| **/goto** | *Go to player* | Goes to a player's server, map, and position | target |
| **/bring-everyone** | *Bring everyone to me* | Brings everyone in the user's server and map to the user's position. | N/A |
| **/contagious-corruption** | *Start the plague* | Everyone gains the effects of Unique [Corruption](Corruption), turning players around each other into [Gamblers](Gambler) and enabling PvP. | N/A |
| **/purge-contagious-corruption** | *End the plague* | Ends the PvP effect. | N/A |
| **/calculate-next-shop** | *Calculates in how many periods the petal will appear in shop* | Calculates in how many periods a petal will appear in the [Shop](Shop). Resets when a new petal is added. | petal, rarity [min discount level 0~3] |

There are also some developer-exclusive commands that are known to exist, but the commands' names are unknown.

- A command that can hide or show the caster. Likely to be /hide or /invisibility.
- A command that allows M28 to join any guild without an invitation, or it does not exist at all. Likely to be /join-guild or /force-join-guild, both takes an argument.
- Command to send global messages, can contain multiple different colors and sizes, along with rainbow gradient text. Likely to be /global or /map
- Commands to mute/ban someone. Likely to be /mute and /ban

## Gallery

Announcing in the chat that a super mob spawned.

3 examples of chat messages.

Announcing in the chat that a super petal crafted.

The Window that appears when clicking on a player's name. Note that the empty space at the top will contain the user's name.

## Trivia

- The font used for the chat, and additionally the entire game, is **Ubuntu Bold**. M28 has also used it for other games like agar.io, diep.io, and digdig.io. This is also the font this wiki uses since August 17th, 2024.
- Florr.io is M28's first game to feature a chat mechanic.
- Players that sent message while getting banned from chatting would instead return their message as "I have previously said things which I regret. Now I ponder in silence.".
- Previously, squads could be accessed from the main menu before gameplay before their removal in 2023 and re-addition in 2024.
- Previously, there was a chat filter that detected swear words and other words. Attempting to bypass this would resulting an hour ban and higher. However, by sending a message in the chat that is possibly negative, players will sometimes get "chatbanned" with an increasing duration, but 20 hours is the maximum. In some case, where one or many players are very toxic, or even harass a large group of players by sending a lot of messages in chat, which AI could not detect, that constantly annoy them, the developer may ban those people from ever using the chat and chat commands like /squad, /guild, etc, if found. If the players are permanently banned from chatting, all of the player messages, even in guild chat, if they could be sent normally, would instead return back a red text of Chat/Alone: No one is around to hear you. Players might almost have no chance to ever get unbanned once gotten this.
