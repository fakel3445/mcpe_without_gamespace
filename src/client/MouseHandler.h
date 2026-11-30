#ifndef NET_MINECRAFT_CLIENT__MouseHandler_H__
#define NET_MINECRAFT_CLIENT__MouseHandler_H__

//package net.minecraft.client;

class ITurnInput;

class MouseHandler
{
public:
	MouseHandler(ITurnInput* turnInput);
	MouseHandler();
	~MouseHandler();

	void setTurnInput(ITurnInput* turnInput);

    void grab();
    void release();

    void poll();

	/** When enabled, raw mouse movement is added to the turn input (used by the
	    touch-style controls on PC, where the cursor is captured for mouse look) */
	void setRawMouseLook(bool enabled);

    float xd, yd;
private:
	int toSkip;
	ITurnInput* _turnInput;
	bool _rawMouseLook;
};

#endif /*NET_MINECRAFT_CLIENT__MouseHandler_H__*/
