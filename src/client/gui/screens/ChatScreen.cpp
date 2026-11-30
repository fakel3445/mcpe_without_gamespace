#include "ChatScreen.h"
#include "ChatCommands.h"
#include "../Gui.h"
#include "../Font.h"
#include "../../Minecraft.h"
#include "../../../platform/time.h"
#include "../../../platform/input/Keyboard.h"
#include "../../../locale/I18n.h"
#include <vector>

bool ChatScreen::isOpen = false;
std::vector<std::string> ChatScreen::history;

ChatScreen::ChatScreen(const std::string& initialText, char opener)
:	text(initialText), opener(opener), openedAt(0), historyPos(-1)
{
}

ChatScreen::~ChatScreen() {
	isOpen = false;
}

void ChatScreen::init() {
	isOpen = true;
	openedAt = (int)getTimeMs();
	historyPos = (int)history.size();
}

void ChatScreen::tick() {
}

bool ChatScreen::handleBackEvent(bool isDown) {
	if (!isDown) minecraft->setScreen(NULL);
	return true;
}

void ChatScreen::keyPressed(int key) {
	if (key == Keyboard::KEY_ESCAPE) {
		minecraft->setScreen(NULL);
	} else if (key == Keyboard::KEY_RETURN) {
		std::string line = text;
		minecraft->setScreen(NULL);
		if (!line.empty()) {
			history.push_back(line);
			if (history.size() > 50) history.erase(history.begin());
			ChatCommands::execute(minecraft, line);
		}
	} else if (key == Keyboard::KEY_BACKSPACE) {
		if (!text.empty()) text.erase(text.size() - 1, 1);
	} else if (key == 38 || key == 40) { // up / down: history
		if (history.empty()) return;
		if (key == 38 && historyPos > 0) historyPos--;
		else if (key == 40 && historyPos < (int)history.size()) historyPos++;
		text = (historyPos < (int)history.size())? history[historyPos] : std::string();
	}
}

void ChatScreen::keyboardNewChar(char c) {
	// the key that opened the chat also produces a text character: drop it
	if (opener && c == opener && (int)getTimeMs() - openedAt < 250) {
		opener = 0;
		return;
	}
	if ((unsigned char)c < 32 || c == 127) return;
	if (text.size() < 100) text += c;
}

void ChatScreen::render(int xm, int ym, float a) {
	fill(2, height - 14, width - 2, height - 2, 0x80000000);
	std::string shown = text;
	if (((getTimeMs() / 400) % 2) == 0) shown += "_";
	while (shown.size() > 1 && minecraft->font->width(shown) > width - 10)
		shown.erase(0, 1);
	drawString(minecraft->font, shown, 4, height - 12, 0xffffffff);
	Screen::render(xm, ym, a);
}
