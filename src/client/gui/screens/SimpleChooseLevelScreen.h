#ifndef NET_MINECRAFT_CLIENT_GUI_SCREENS__DemoChooseLevelScreen_H__
#define NET_MINECRAFT_CLIENT_GUI_SCREENS__DemoChooseLevelScreen_H__

#include "ChooseLevelScreen.h"
class Button;
class TextField;

class SimpleChooseLevelScreen: public ChooseLevelScreen
{
public:
	SimpleChooseLevelScreen(const std::string& levelName);

	virtual ~SimpleChooseLevelScreen();

	void init();

	void setupPositions();

	void render(int xm, int ym, float a);

	void buttonClicked(Button* button);
	bool handleBackEvent(bool isDown);
	void mouseClicked(int x, int y, int buttonNum);
	void keyPressed(int eventKey);
	void keyboardNewChar(char inputChar);

private:
	Button* bCreative;
	Button* bSurvival;
	Button* bBack;
	bool hasChosen;

	std::string levelName;
	std::string seedText;
	TextField* tfName;
	TextField* tfSeed;
	bool compact;
};

#endif /*NET_MINECRAFT_CLIENT_GUI_SCREENS__DemoChooseLevelScreen_H__*/
