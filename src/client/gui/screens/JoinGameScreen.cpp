#include "JoinGameScreen.h"
#include "../../../locale/I18n.h"
#include "StartMenuScreen.h"
#include "ProgressScreen.h"
#include "../Font.h"
#include "../../../network/RakNetInstance.h"

JoinGameScreen::JoinGameScreen()
:	tfAddress(NULL),
	bConnect(4, I18n::get("join.connect")),
	bJoin(  2, I18n::get("menu.joinGame")),
	bBack(  3, I18n::get("gui.back")),
	gamesList(NULL)
{
	bJoin.active = false;
	//gamesList->yInertia = 0.5f;
}

JoinGameScreen::~JoinGameScreen()
{
	TextField::clearFocus();
	delete tfAddress;
	delete gamesList;
}

void JoinGameScreen::buttonClicked(Button* button)
{
	if (button->id == bJoin.id)
	{
		if (isIndexValid(gamesList->selectedItem))
		{
			PingedCompatibleServer selectedServer = gamesList->copiedServerList[gamesList->selectedItem];
			minecraft->joinMultiplayer(selectedServer);
			{
				bJoin.active = false;
				bBack.active = false;
				minecraft->setScreen(new ProgressScreen());
			}
		}
		//minecraft->locateMultiplayer();
		//minecraft->setScreen(new JoinGameScreen());
	}
	if (button->id == bConnect.id)
	{
		TextField::clearFocus();
		if (minecraft->joinMultiplayerByAddress(address))
			minecraft->setScreen(new ProgressScreen());
	}
	if (button->id == bBack.id)
	{
		minecraft->cancelLocateMultiplayer();
		minecraft->screenChooser.setScreen(SCREEN_STARTMENU);
	}
}

void JoinGameScreen::mouseClicked(int x, int y, int buttonNum)
{
	tfAddress->mouseClicked(minecraft, x, y, buttonNum);
	Screen::mouseClicked(x, y, buttonNum);
}

void JoinGameScreen::keyPressed(int eventKey)
{
	if (TextField::getFocused() != NULL) {
		if (eventKey == 13 && TextField::getFocused() == tfAddress) {
			buttonClicked(&bConnect);
			return;
		}
		TextField::getFocused()->keyPressed(eventKey);
		return;
	}
	Screen::keyPressed(eventKey);
}

void JoinGameScreen::keyboardNewChar(char c)
{
	if (TextField::getFocused() != NULL)
		TextField::getFocused()->charTyped(c);
}

bool JoinGameScreen::handleBackEvent(bool isDown)
{
	if (!isDown)
	{
		minecraft->cancelLocateMultiplayer();
		minecraft->screenChooser.setScreen(SCREEN_STARTMENU);
	}
	return true;
}


bool JoinGameScreen::isIndexValid( int index )
{
	return gamesList && index >= 0 && index < gamesList->getNumberOfItems();
}

void JoinGameScreen::tick()
{
	const ServerList& orgServerList = minecraft->raknetInstance->getServerList();
	ServerList serverList;
	for (unsigned int i = 0; i < orgServerList.size(); ++i)
		if (orgServerList[i].name.GetLength() > 0)
			serverList.push_back(orgServerList[i]);

	if (serverList.size() != gamesList->copiedServerList.size())
	{
		// copy the currently selected item
		PingedCompatibleServer selectedServer;
		bool hasSelection = false;
		if (isIndexValid(gamesList->selectedItem))
		{
			selectedServer = gamesList->copiedServerList[gamesList->selectedItem];
			hasSelection = true;
		}

		gamesList->copiedServerList = serverList;
		gamesList->selectItem(-1, false);

		// re-select previous item if it still exists
		if (hasSelection)
		{
			for (unsigned int i = 0; i < gamesList->copiedServerList.size(); i++)
			{
				if (gamesList->copiedServerList[i].address == selectedServer.address)
				{
					gamesList->selectItem(i, false);
					break;
				}
			}
		}
	} else {
		for (int i = (int)gamesList->copiedServerList.size()-1; i >= 0 ; --i) {
			for (int j = 0; j < (int) serverList.size(); ++j)
				if (serverList[j].address == gamesList->copiedServerList[i].address)
					gamesList->copiedServerList[i].name = serverList[j].name;
		}
	}

	bJoin.active = isIndexValid(gamesList->selectedItem);
}

void JoinGameScreen::init()
{
	buttons.push_back(&bJoin);
	buttons.push_back(&bBack);
	buttons.push_back(&bConnect);

	address = minecraft->options.lastServer;
	tfAddress = new TextField(&address, 60, 150, 16);
	tfAddress->setFreeText(true);

	minecraft->raknetInstance->clearServerList();
	gamesList = new AvailableGamesList(minecraft, width, height);

#ifdef ANDROID
	tabButtons.push_back(&bJoin);
	tabButtons.push_back(&bBack);
#endif
}

void JoinGameScreen::setupPositions() {
	int yBase = height - 26;

	//#ifdef ANDROID
	bJoin.y =	yBase;
	bBack.y =   yBase;

	bBack.width = bJoin.width = (width - 12) / 2 < 120? (width - 12) / 2 : 120;
	//#endif

	// Center buttons
	bConnect.width = (width / 3 < 100)? width / 3 : 100;
	tfAddress->width = width - bConnect.width - 16;
	if (tfAddress->width > 200) tfAddress->width = 200;
	tfAddress->x = (width - tfAddress->width - bConnect.width - 4) / 2;
	tfAddress->y = yBase - 26;
	bConnect.x = tfAddress->x + tfAddress->width + 4;
	bConnect.y = yBase - 30;
	bJoin.x = width / 2 - 4 - bJoin.width;
	bBack.x = width / 2 + 4;
}

void JoinGameScreen::render( int xm, int ym, float a )
{
	bool hasNetwork = minecraft->platform()->isNetworkEnabled(true);
#ifdef WIN32
	hasNetwork = hasNetwork && !GetAsyncKeyState(VK_TAB);
#endif

	renderBackground();
	if (hasNetwork) gamesList->render(xm, ym, a);
	Screen::render(xm, ym, a);
	tfAddress->render(minecraft, xm * width / minecraft->width, ym * height / minecraft->height);
	if (address.empty() && TextField::getFocused() != tfAddress
		&& minecraft->font->width(I18n::get("join.hint")) < tfAddress->width - 14)
		drawString(minecraft->font, I18n::get("join.hint"), tfAddress->x + 3, tfAddress->y + 4, 0xff777777);

	if (hasNetwork) {
#ifdef RPI
		std::string s = "Scanning for Local Network Games...";
#else
		std::string s = I18n::get("join.scanning");
#endif
		drawCenteredString(minecraft->font, s, width / 2, 8, 0xffffffff);

		const int textWidth = minecraft->font->width(s);
		const int spinnerX = width/2 + textWidth / 2 + 6;

		static const char* spinnerTexts[] = {"-", "\\", "|", "/"};
		int n = ((int)(5.5f * getTimeS()) % 4);
		drawCenteredString(minecraft->font, spinnerTexts[n], spinnerX, 8, 0xffffffff);
	} else {
		std::string s = I18n::get("join.wifiDisabled");
		const int yy = height / 2 - 8;
		drawCenteredString(minecraft->font, s, width / 2, yy, 0xffffffff);
	}
}

bool JoinGameScreen::isInGameScreen() { return false; }
