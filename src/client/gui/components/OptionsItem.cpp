#include "OptionsItem.h"
#include "../../Minecraft.h"
#include "../../../util/Mth.h"
#include "../../../platform/input/Keyboard.h"
#include "../../../platform/input/Mouse.h"
#include "../../../platform/time.h"
#include "../Font.h"
#include "../../../locale/I18n.h"
#include "../../../AppPlatform.h"
#include "../../renderer/Textures.h"
#include "../../renderer/gles.h"

//
// TextField
//
TextField* TextField::_focused = 0;

TextField::TextField( std::string* value, int maxLength, int w, int h )
:	GuiElement(true, true, 0, 0, w, h),
	_value(value),
	_maxLength(maxLength),
	_free(false)
{
}

TextField::~TextField() {
	if (_focused == this)
		_focused = 0;
}

void TextField::render( Minecraft* minecraft, int xm, int ym ) {
	const bool hasFocus = (_focused == this);

	// background (dark bar) and, while editing, a light outline
	minecraft->textures->loadAndBindTexture("gui/touchgui.png");
	glColor4f2(1, 1, 1, 1);
	if (hasFocus) {
		blit(x - 1, y - 1, 0, 0, width + 2, height + 2, 66, 26);
		glColor4f2(0.25f, 0.25f, 0.25f, 1);
	}
	blit(x, y, 66, 0, width, height, 66, 26);
	glColor4f2(1, 1, 1, 1);

	std::string shown = _value? *_value : std::string();
	if (hasFocus && ((getTimeMs() / 500) % 2) == 0)
		shown += "_"; // blinking cursor

	// if the text is too long for the box, show its end
	const int maxTextWidth = width - 16;
	while (shown.length() > 1 && minecraft->font->width(shown) > maxTextWidth)
		shown.erase(0, 1);

	minecraft->font->draw(shown, (float)x + 8, (float)y + (height - 8) / 2, 0xffffffff, false);
}

void TextField::mouseClicked( Minecraft* minecraft, int mx, int my, int buttonNum ) {
	if (buttonNum != MouseAction::ACTION_LEFT)
		return;

	if (pointInside(mx, my))
		_focused = this;
	else if (_focused == this)
		_focused = 0;
}

void TextField::keyPressed( int key ) {
	if (!_value) return;

	if (key == Keyboard::KEY_BACKSPACE) {
		if (!_value->empty())
			_value->erase(_value->size() - 1, 1);
	} else if (key == Keyboard::KEY_RETURN || key == Keyboard::KEY_ESCAPE) {
		_focused = 0; // done editing
	}
}

void TextField::charTyped( char c ) {
	if (!_value) return;

	// Names: letters, digits, '_' and '-' only
	const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-';
	const bool printable = ((unsigned char)c >= 32 && c != 127);
	if ((_free? printable : ok) && (int)_value->length() < _maxLength)
		_value->push_back(c);
}

//
// OptionsItem
//
OptionsItem::OptionsItem( std::string label, GuiElement* element )
: GuiElementContainer(false, true, 0, 0, 24, 12),
  label(label) {
	  addChild(element);
}

void OptionsItem::setupPositions() {
	int currentHeight = 0;
	for(std::vector<GuiElement*>::iterator it = children.begin(); it != children.end(); ++it) {
		(*it)->x = x + width - (*it)->width - 15;
		(*it)->y = y + currentHeight;
		currentHeight += (*it)->height;
	}
	height = currentHeight;
}

void OptionsItem::render( Minecraft* minecraft, int xm, int ym ) {
	int yOffset = (height - 8) / 2;
	minecraft->font->draw(label, (float)x, (float)y + yOffset, 0x909090, false);
	super::render(minecraft, xm, ym);
}

//
// LanguageButton
//
bool LanguageButton::changed = false;

static const char* LANG_CODES[3] = { "en_US", "ru_RU", "uk_UA" };
static const char* LANG_NAMES[3] = { "English", "\xD0\xF3\xF1\xF1\xEA\xE8\xE9", "\xD3\xEA\xF0\xE0\xBF\xED\xF1\xFC\xEA\xE0" };

LanguageButton::LanguageButton( int w, int h )
:	GuiElement(true, true, 0, 0, w, h)
{
}

static int currentLanguageIndex(Minecraft* minecraft) {
	for (int i = 0; i < 3; ++i)
		if (minecraft->options.language == LANG_CODES[i]) return i;
	return 0;
}

void LanguageButton::render( Minecraft* minecraft, int xm, int ym ) {
	minecraft->textures->loadAndBindTexture("gui/touchgui.png");
	glColor4f2(1, 1, 1, 1);
	blit(x, y, 66, 0, width, height, 66, 26);
	std::string name = LANG_NAMES[currentLanguageIndex(minecraft)];
	int tw = minecraft->font->width(name);
	minecraft->font->draw(name, (float)(x + (width - tw) / 2), (float)y + (height - 8) / 2, 0xffffffff, false);
}

void LanguageButton::mouseClicked( Minecraft* minecraft, int mx, int my, int buttonNum ) {
	if (buttonNum != MouseAction::ACTION_LEFT || !pointInside(mx, my)) return;
	int next = (currentLanguageIndex(minecraft) + 1) % 3;
	minecraft->options.language = LANG_CODES[next];
	minecraft->options.save();
	I18n::loadLanguage(minecraft->platform(), minecraft->options.language);
	changed = true;
}
