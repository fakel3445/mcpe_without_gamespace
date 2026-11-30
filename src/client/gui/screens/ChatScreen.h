#ifndef NET_MINECRAFT_CLIENT_GUI_SCREENS__ChatScreen_H__
#define NET_MINECRAFT_CLIENT_GUI_SCREENS__ChatScreen_H__

#include "../Screen.h"
#include <string>

/** Single player chat / command line (opened with T or /) */
class ChatScreen: public Screen
{
public:
	// initialText: "" for T, "/" for the slash key. opener = the character
	// that opened the screen (its WM_CHAR must not end up in the text box).
	ChatScreen(const std::string& initialText = "", char opener = 0);
	virtual ~ChatScreen();

	void init();
	void render(int xm, int ym, float a);
	void tick();

	void buttonClicked(Button* button) {};
	void keyPressed(int eventKey);
	void keyboardNewChar(char inputChar);
	bool isPauseScreen() { return false; }
	bool handleBackEvent(bool isDown);

	static bool isOpen;

private:
	std::string text;
	char opener;
	int openedAt;
	int historyPos;
	static std::vector<std::string> history;
};

#endif /*NET_MINECRAFT_CLIENT_GUI_SCREENS__ChatScreen_H__*/
