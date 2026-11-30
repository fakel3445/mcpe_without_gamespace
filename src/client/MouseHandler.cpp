#include "MouseHandler.h"
#include "player/input/ITurnInput.h"
#include "../platform/input/Mouse.h"

#ifdef WIN32
// Implemented by the Win32 platform layer (main_win32.h)
void platformSetCursorCaptured(bool captured);
bool platformIsCursorCaptured();
#endif

#ifdef RPI
#include <SDL/SDL.h>
#endif

MouseHandler::MouseHandler( ITurnInput* turnInput )
:	_turnInput(turnInput),
	_rawMouseLook(false)
{}

MouseHandler::MouseHandler()
:	_turnInput(0),
	_rawMouseLook(false)
{}

MouseHandler::~MouseHandler() {
}

void MouseHandler::setTurnInput( ITurnInput* turnInput ) {
	_turnInput = turnInput;
}

void MouseHandler::grab() {
	xd = 0;
	yd = 0;

#if defined(WIN32)
	// Hide the cursor and lock it to the window (mouse look)
	platformSetCursorCaptured(true);
#endif
#if defined(RPI)
	//LOGI("Grabbing input!\n");
	SDL_WM_GrabInput(SDL_GRAB_ON);
	SDL_ShowCursor(0);
#endif
}

void MouseHandler::release() {
#if defined(WIN32)
	// Show the cursor again (menus)
	platformSetCursorCaptured(false);
#endif
#if defined(RPI)
	//LOGI("Releasing input!\n");
	SDL_WM_GrabInput(SDL_GRAB_OFF);
	SDL_ShowCursor(1);
#endif
}

void MouseHandler::poll() {
	if (_turnInput != 0) {
		TurnDelta td = _turnInput->getTurnDelta();
		xd = td.x;
		yd = td.y;
	}
#if defined(WIN32)
	if (_rawMouseLook && platformIsCursorCaptured()) {
		xd += (float)Mouse::getDX();
		yd += (float)Mouse::getDY();
	}
#endif
}

void MouseHandler::setRawMouseLook(bool enabled) {
	_rawMouseLook = enabled;
}
