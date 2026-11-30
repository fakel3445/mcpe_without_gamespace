#ifndef NET_MINECRAFT_CLIENT_GUI_SCREENS__ChatCommands_H__
#define NET_MINECRAFT_CLIENT_GUI_SCREENS__ChatCommands_H__

#include <string>
class Minecraft;

/** Single player chat commands (/help, /gamemode, /give, /time, /tp ...) */
class ChatCommands
{
public:
	// Handles one line typed in the chat. Lines starting with '/' are commands,
	// everything else is shown as a chat message from the player.
	static void execute(Minecraft* mc, const std::string& line);
};

#endif
