#ifndef NET_MINECRAFT_CLIENT__WorldEdit_H__
#define NET_MINECRAFT_CLIENT__WorldEdit_H__

#include <string>
#include <vector>

class Minecraft;
class BuildActionIntention;
class LevelRenderer;

/**
 * Small single player "WorldEdit": selection (pos1/pos2), fill/replace/shapes,
 * copy/paste, undo ... plus the "debug axe" (/wand) used to pick the two corners.
 * Not available in the demo build (DEMO_MODE) and can be switched off in the options.
 */
class WorldEdit
{
public:
	// true when the WorldEdit commands may be used right now
	static bool isAvailable(Minecraft* mc);
	// true when the demo restriction is compiled in
	static bool isDemoBuild();

	// is "name" (lower case, without slashes) one of the WorldEdit commands?
	static bool isCommand(const std::string& name);

	// Runs a command. Must only be called when isCommand(name) is true.
	static void execute(Minecraft* mc, const std::string& name, const std::vector<std::string>& args);

	// Left/right click with the debug axe. Returns true if the click was consumed.
	static bool handleWand(Minecraft* mc, BuildActionIntention* action);
	static bool isHoldingWand(Minecraft* mc);

	// Selection box (for the in-world outline)
	static bool getSelection(int& x1, int& y1, int& z1, int& x2, int& y2, int& z2, bool& has1, bool& has2);

	static void help(Minecraft* mc);
};

#endif
