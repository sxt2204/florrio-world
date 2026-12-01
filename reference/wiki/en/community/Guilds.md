---
title: "Guilds"
category: community
source_wiki: en
source_url: "https://official-florrio.fandom.com/wiki/Guilds"
page_id: 2928
source_bytes: 9432
last_edited: "2026-11-24T22:24:30Z"
retrieved: 2026-12-01
license: "CC BY-SA (Fandom community wiki)"
---
**Guilds** mechanic is one of the features from florr.io. It is similar to the original [Squads](Squads).

## Overview

You can create a guild once you have linked your account to Discord or Apple, or as a guest when you reach level 10 for custom name and level 25 for guild creation. A guild needs to have 3 to 13 characters as name, and tag being 2 to 4 characters. This command is /guild-create. Those who are within a guild gain access to special guild features such as a guild chat that works across different servers and realms. Guild tags are shown next to a player's name. Like Squads, there is a limit on how many people there can be in your guild. It is unconfirmed what is the cap on how many players there can be in your guild. If you are the leader of a guild, you can also kick people in your guild. There are also guild messages that can be sent to people in your guild.

| Event | File Path | Message |
| --- | --- | --- |
| A player joined your guild. | Chat/Guild/PlayerJoined | **{0} has joined the guild.** |
| A player left your guild. | Chat/Guild/PlayerLeft | **{0} has left the guild.** |
| Previous leader has transferred leadership to someone else. | Chat/Guild/NewLeader | **{0} is the new guild leader!** |
| A nearby leader invited you to join a guild. | Chat/Guild/Invited | **You've been invited to join the guild "{0}". Open the guild menu to accept.** |
| Created a guild. | Chat/Guild/Created | **Guild created.** |
| Left a guild. | Chat/Guild/Left | **You've left the guild.** |
| Sent a guild invite to someone. | Chat/Guild/InviteSent | **Invite sent.** |
| Transferred the guild leadership to someone. | Chat/Guild/LeadershipTransferred | **Leadership transferred.** |
| Joined a guild. | Chat/Guild/Welcome | **Welcome to the guild.** |
| Kicked a player in your guild. | Chat/Guild/Kicked | **Player kicked.** |
| Updated the guild's Message of the Day. | Chat/Guild/MOTDUpdated | **MOTD updated.** |

For error messages regarding a guild, these are:

| Event | File Path | Message |
| --- | --- | --- |
| Attempting to execute a guild command while you're in a guild. | Chat/CommandError/AlreadyInGuild | **You're already in a guild.** |
| Attempting to create a guild while you have a guest name. | Chat/CommandError/MustHaveNameToCreateGuild | **You must have a name to be able to create guilds.** |
| Attempting to create a guild while you don't meet the level requirements | Chat/CommandError/MustLevelToCreateGuild | **You must be at least level {0} to be able to create guilds.** |
| Executing a command that has an invalid guild name. | Chat/CommandError/InvalidGuildName | **Invalid guild name.** |
| Executing a command that has an invalid guild tag. | Chat/CommandError/InvalidGuildTag | **Invalid guild tag.** |
| Attempting to create a guild with a tag being occupied by other. | Chat/CommandError/GuildTagAlreadyInUse | **Guild tag is already in use.** |
| Generic guild creation failure. | Chat/CommandError/GuildCreateFailed | **Failed to create guild.** |
| Attempting to leave your guild as a leader when there's one or more people in your guild. | Chat/CommandError/CannotLeaveGuildAsLeader | **You cannot leave your guild if you're the leader, transfer it first.** |
| Attempting to execute a guild command that is only for leaders, such as: setting MOTD or transferring leadership but not inviting others as it uses a different error message. | Chat/CommandError/MustBeLeaderToDoThat | **You must be the leader to do that.** |
| Attempting to execute a guild command that invites others. | Chat/CommandError/MustBeLeaderToInvite | **You must be the leader to invite others.** |
| Attempting to join a guild that has the maximum amount of players. | Chat/CommandError/GuildFull | **Guild is full.** |
| Attempting to send an invite to a player that's already in a guild. | Chat/CommandError/PlayerAlreadyInGuild | **Player already has a guild.** |
| Attempting to send an invite to a player that already has a pending different guild invite. | Chat/CommandError/PlayerHasPendingGuildInvite | **This player already has a pending guild invite.** |
| Attempting to join a guild with pending guild invitation being too long (expired). | Chat/CommandError/GuildInviteExpired | **Invite has already expired.** |
| Kicking yourself. | Chat/CommandError/GuildCannotKickSelf | **Can't kick self.** |

### Chat commands

| Name | Description | Functionality | Arguments |
| --- | --- | --- | --- |
| **/guild** | *Sends a message only to other guild members* | Send a message that only other players that share a guild with you can see. To revert this, chat "/local" | message |
| **/guild-create** | *Creates a new guild. Name must be 3-13 characters. Tag must be 2-4 characters.* | Creates a new guild with the name and tag, between 3-13 chars and 2-4 chars respectively. | name, tag |
| **/guild-invite** | *Invites player to guild. Must be the leader. Player must be near you.* | Allows you to invite any player to your respective guild, provided that you are the owner of the guild and the player is within range. | name |
| **/guild-transfer-leader** | *Transfer guild ownership to someone else.* | Transfers the ownership of your guild to another member in the guild. You must specify the member you want to transfer ownership to. | N/A |
| **/guild-motd** | *Sets the Guild MOTD.* | Sets the Message of the Day, displayed in a dark blue box beneath the guild name. You must be the leader to do this. | text |

### Interface

To access the Guild menu, you must be in-game and click on the cyan button with a rook icon between Settings and the Shop menu. Once accessed, a cyan blue popup will appear at the top right of the game with an exit button "X" at the top right of the menu. Depending on cases where you have guild or do not, or being invited by the owner, the guild menu changes. If you do not have a guild, it will show a text saying "You don't have a guild yet.", but if you have a guild, it will show the guild's name, the tag, the Message of the Day (if it is set by the leader), number of members in your guild and your members down. If you are being invited by a leader of a guild, it instead shows the text saying: "You've been invited to:", followed by a guild member inviting you and the guild and there's a button saying "Accept". It also says "This invitation will expire soon if not accepted" at the bottom. In the bottom of the menu, the list of members will be shown, which contains information about the player, such as a dot that changes color if the player is online of not. Green dot means the player is online, while the red means that the player is offline. Area name will also show right next to the player's name: if they're online and a tag right next to the area name. Usually, it is blank but leaders will have the "(Leader)" tag. There is also a button at the right of the menu, which is called "Kick". Leaders can kick people that are in the guild, but leaders cannot kick themselves. If you are not a leader, the Kick button will be grayed out. A scrollbar is located in the members list, which is for searching players. A toggle box is located at the bottom left corner, which enables/disables chat, and at the bottom right it is leave. You can leave the guild if you are a member of the guild, but you cannot leave when you're a leader and have one or more members in your guild. Clicking on the leave button will pop up a confirmation, telling you that you're sure to leave the guild. If you leave as a leader with no members in your guild, it will delete the guild. The leader of the guild is always at the top of the list of members. Leaders can transfer their leadership to another if they're planning to leave the guild. Guildmates names now are shown on the mini map of a certain biome that you are at, if you and they are in the same biome and server.

## Gallery

The guild interface. The guild "Caps" is being displayed.

The guild interface with no guild.

A new update. When a flower in your guild or squad dies, they show up.

Message seen when inviting a play to your guild.

Message seen when a player accepts the invite.

The icon symbols either if they're offline, or online, offline as seen here is red.

Same thing as offline, but the color green means online, as seen here.

Guild interface when you're invited to a specific guild.
