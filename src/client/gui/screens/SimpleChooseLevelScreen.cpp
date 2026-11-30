#include "SimpleChooseLevelScreen.h"
#include "ProgressScreen.h"
#include "ScreenChooser.h"
#include "../components/Button.h"
#include "../../Minecraft.h"
#include "../../../world/level/LevelSettings.h"
#include "../../../platform/time.h"
#include "../../../util/Mth.h"
#include "../../../util/StringUtils.h"
#include "../components/OptionsItem.h"
#include "../../../locale/I18n.h"
#include <cstdio>

SimpleChooseLevelScreen::SimpleChooseLevelScreen(const std::string& levelName)
:	bCreative(0),
	bSurvival(0),
	bBack(0),
	levelName(levelName),
	hasChosen(false),
	tfName(0),
	tfSeed(0),
	compact(false)
{
}

SimpleChooseLevelScreen::~SimpleChooseLevelScreen()
{
	delete bCreative;
	delete bSurvival;
	delete bBack;
	delete tfName;
	delete tfSeed;
}

void SimpleChooseLevelScreen::init()
{
	if (minecraft->useTouchscreen()) {
		bCreative = new Touch::TButton(1, I18n::get("world.creative"));
		bSurvival = new Touch::TButton(2, I18n::get("world.survival"));
		bBack	  = new Touch::TButton(3, I18n::get("gui.back"));
	} else {
		bCreative = new Button(1, I18n::get("world.creative"));
		bSurvival = new Button(2, I18n::get("world.survival"));
		bBack	  = new Button(3, I18n::get("gui.back"));
	}
	TextField::clearFocus();
	tfName = new TextField(&levelName, 24, 140, 16);
	tfName->setFreeText(true);
	tfSeed = new TextField(&seedText, 20, 140, 16);
	tfSeed->setFreeText(true);
	buttons.push_back(bCreative);
	buttons.push_back(bSurvival);
	buttons.push_back(bBack);

	tabButtons.push_back(bCreative);
	tabButtons.push_back(bSurvival);
	tabButtons.push_back(bBack);
}

void SimpleChooseLevelScreen::setupPositions()
{
	const int bh = bCreative->height;
	const int fieldH = tfName->height;
	// full layout needs: 2 labeled fields + 2 stacked buttons with captions + Back
	const int fullNeeded = 2 * (fieldH + 13) + 2 * (bh + 13) + bBack->height + 20;
	compact = height < fullNeeded;

	tfName->width = tfSeed->width = (width - 20 < 140)? (width - 20) : 140;
	tfName->x = tfSeed->x = (width - tfName->width) / 2;

	if (!compact) {
		bCreative->width = bSurvival->width = bBack->width = 120;
		tfName->y = 14;
		tfSeed->y = tfName->y + fieldH + 14;
		bCreative->x = bSurvival->x = bBack->x = (width - bCreative->width) / 2;
		bCreative->y = tfSeed->y + fieldH + 8;
		bSurvival->y = bCreative->y + bh + 13;
		bBack->y = height - bBack->height - 4;
		if (bBack->y < bSurvival->y + bh + 13) bBack->y = bSurvival->y + bh + 13;
	} else {
		// small window: fields on top, the two mode buttons side by side, Back at the bottom
		tfName->y = 11;
		tfSeed->y = tfName->y + fieldH + 12;
		int bw = (width - 12) / 2;
		if (bw > 120) bw = 120;
		bCreative->width = bSurvival->width = bw;
		bCreative->x = width / 2 - bw - 2;
		bSurvival->x = width / 2 + 2;
		bCreative->y = bSurvival->y = tfSeed->y + fieldH + 4;
		bBack->width = bw;
		bBack->x = (width - bw) / 2;
		bBack->y = bCreative->y + bh + 4;
		if (bBack->y + bBack->height > height) bBack->y = height - bBack->height;
	}
}

void SimpleChooseLevelScreen::render( int xm, int ym, float a )
{
	renderDirtBackground(0);
	glEnable2(GL_BLEND);

	drawString(minecraft->font, I18n::get("world.name"), tfName->x, tfName->y - 11, 0xffcccccc);
	drawString(minecraft->font, I18n::get("world.seed"), tfSeed->x, tfSeed->y - 11, 0xffcccccc);
	tfName->render(minecraft, xm * width / minecraft->width, ym * height / minecraft->height);
	tfSeed->render(minecraft, xm * width / minecraft->width, ym * height / minecraft->height);

	if (!compact) {
		drawCenteredString(minecraft->font, I18n::get("world.creative.desc"), width/2, bCreative->y + bCreative->height + 3, 0xffcccccc);
		drawCenteredString(minecraft->font, I18n::get("world.survival.desc"), width/2, bSurvival->y + bSurvival->height + 3, 0xffcccccc);
	}

	Screen::render(xm, ym, a);
	glDisable2(GL_BLEND);
}

void SimpleChooseLevelScreen::mouseClicked(int x, int y, int buttonNum)
{
	tfName->mouseClicked(minecraft, x, y, buttonNum);
	if (TextField::getFocused() == NULL || TextField::getFocused() != tfName)
		tfSeed->mouseClicked(minecraft, x, y, buttonNum);
	Screen::mouseClicked(x, y, buttonNum);
}

void SimpleChooseLevelScreen::keyPressed(int eventKey)
{
	if (TextField::getFocused() != NULL) {
		TextField::getFocused()->keyPressed(eventKey);
		return;
	}
	Screen::keyPressed(eventKey);
}

void SimpleChooseLevelScreen::keyboardNewChar(char c)
{
	if (TextField::getFocused() != NULL)
		TextField::getFocused()->charTyped(c);
}

void SimpleChooseLevelScreen::buttonClicked( Button* button )
{
	if (button == bBack) {
		minecraft->screenChooser.setScreen(SCREEN_STARTMENU);
		return;
	}
	if (hasChosen)
		return;

	int gameType;

	if (button == bCreative)
		gameType = GameType::Creative;

	if (button == bSurvival)
		gameType = GameType::Survival;

	TextField::clearFocus();
	std::string name = Util::stringTrim(levelName);
	if (name.empty()) name = "World";
	std::string id = name;
	static const char bad[] = "/\\:*?\"<>|";
	for (size_t i = 0; i < sizeof(bad) - 1; ++i)
		id = Util::stringReplace(id, std::string(1, bad[i]), "");
	if (id.empty()) id = "no_name";
	std::string levelId = getUniqueLevelName(id);

	int seed = getEpochTimeS();
	std::string seedString = Util::stringTrim(seedText);
	if (!seedString.empty()) {
		int tmp;
		if (sscanf(seedString.c_str(), "%d", &tmp) > 0) seed = tmp;
		else seed = Util::hashCode(seedString);
	}
	LevelSettings settings(seed, gameType);
	minecraft->selectLevel(levelId, name, settings);
	minecraft->hostMultiplayer();
	minecraft->setScreen(new ProgressScreen());
	hasChosen = true;
}

bool SimpleChooseLevelScreen::handleBackEvent(bool isDown) {
	if (!isDown)
		minecraft->screenChooser.setScreen(SCREEN_STARTMENU);
	return true;
}
