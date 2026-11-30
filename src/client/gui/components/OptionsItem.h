#ifndef NET_MINECRAFT_CLIENT_GUI_COMPONENTS__OptionsItem_H__
#define NET_MINECRAFT_CLIENT_GUI_COMPONENTS__OptionsItem_H__

#include <string>
#include <vector>
#include "GuiElementContainer.h"
#include "../../../world/item/ItemInstance.h"
#include "../../../client/Options.h"
class Font; 
class Textures;
class NinePatchLayer;
class ItemPane;

/** A single line text input (e.g. the nickname). Edits the given string directly.
    Only one TextField can have the keyboard focus at a time. */
class TextField: public GuiElement
{
public:
	TextField(std::string* value, int maxLength, int w, int h);
	~TextField();

	virtual void render(Minecraft* minecraft, int xm, int ym);
	virtual void mouseClicked(Minecraft* minecraft, int x, int y, int buttonNum);

	void keyPressed(int key);
	void charTyped(char c);
	// Allow any printable character (world names), not only [A-Za-z0-9_-]
	void setFreeText(bool f) { _free = f; }

	// The field that currently receives keyboard input (or NULL)
	static TextField* getFocused() { return _focused; }
	static void clearFocus() { _focused = 0; }

private:
	std::string* _value;
	int _maxLength;
	bool _free;
	static TextField* _focused;
};

/** Cycles through the available languages (en_US, ru_RU, uk_UA) when clicked */
class LanguageButton: public GuiElement
{
public:
	LanguageButton(int w, int h);
	virtual void render(Minecraft* minecraft, int xm, int ym);
	virtual void mouseClicked(Minecraft* minecraft, int x, int y, int buttonNum);
	// set when the language was changed; the owning screen should rebuild itself
	static bool changed;
};

class OptionsItem: public GuiElementContainer
{
	typedef GuiElementContainer super;
public:
	OptionsItem(std::string label, GuiElement* element);
	virtual void render(Minecraft* minecraft, int xm, int ym);
	void setupPositions();

private:
	std::string label;
};

#endif /*NET_MINECRAFT_CLIENT_GUI_COMPONENTS__OptionsItem_H__*/
