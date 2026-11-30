#include "ChatCommands.h"
#include "../../Minecraft.h"
#include "../../WorldEdit.h"
#include "../Gui.h"
#include "../../../locale/I18n.h"
#include "../../../world/level/Level.h"
#include "../../player/LocalPlayer.h"
#include "../../../world/entity/player/Player.h"
#include "../../../world/entity/player/Inventory.h"
#include "../../../world/item/Item.h"
#include "../../../world/item/ItemInstance.h"
#include <vector>
#include <cstdlib>
#include <cstdio>
#include <cctype>

static std::vector<std::string> splitWords(const std::string& s) {
	std::vector<std::string> out;
	std::string cur;
	for (size_t i = 0; i < s.size(); ++i) {
		if (s[i] == ' ' || s[i] == '\t') {
			if (!cur.empty()) { out.push_back(cur); cur.clear(); }
		} else cur += s[i];
	}
	if (!cur.empty()) out.push_back(cur);
	return out;
}

// lower-case ASCII, drop spaces/underscores/dots so "Iron Sword" == "iron_sword"
static std::string normalize(const std::string& s) {
	std::string r;
	for (size_t i = 0; i < s.size(); ++i) {
		unsigned char c = (unsigned char)s[i];
		if (c == ' ' || c == '_' || c == '.' || c == '-') continue;
		if (c < 128) r += (char)tolower(c);
		else r += (char)c;
	}
	return r;
}

static bool parseInt(const std::string& s, int& out) {
	if (s.empty()) return false;
	char* end = 0;
	long v = strtol(s.c_str(), &end, 10);
	if (*end != 0) return false;
	out = (int)v;
	return true;
}

static bool parseCoord(const std::string& s, float current, float& out) {
	if (s.empty()) return false;
	if (s[0] == '~') {
		out = current;
		if (s.size() > 1) {
			char* end = 0;
			double v = strtod(s.c_str() + 1, &end);
			if (*end != 0) return false;
			out += (float)v;
		}
		return true;
	}
	char* end = 0;
	double v = strtod(s.c_str(), &end);
	if (*end != 0) return false;
	out = (float)v;
	return true;
}

static int findItemId(const std::string& arg) {
	int id;
	if (parseInt(arg, id))
		return (id > 0 && id < Item::MAX_ITEMS && Item::items[id])? id : -1;

	const std::string want = normalize(arg);
	for (int i = 1; i < Item::MAX_ITEMS; ++i) {
		Item* item = Item::items[i];
		if (!item) continue;
		ItemInstance inst(i, 1, 0);
		std::string idName = inst.getDescriptionId();
		size_t dot = idName.find('.');
		if (dot != std::string::npos) idName = idName.substr(dot + 1);
		if (normalize(idName) == want) return i;
		if (normalize(I18n::getDescriptionString(inst)) == want) return i;
	}
	return -1;
}

static void say(Minecraft* mc, const std::string& s) { mc->gui.addMessage(s); }

void ChatCommands::execute(Minecraft* mc, const std::string& line)
{
	if (line.empty() || !mc->player) return;

	if (line[0] != '/') {
		say(mc, "<" + mc->options.username + "> " + line);
		return;
	}

	// "//pos1" (WorldEdit style) is the same as "/pos1"
	std::string body = line.substr(1);
	if (!body.empty() && body[0] == '/') body = body.substr(1);
	std::vector<std::string> w = splitWords(body);
	if (w.empty()) { say(mc, I18n::get("chat.unknown")); return; }
	std::string cmd = normalize(w[0]);
	LocalPlayer* p = mc->player;

	if (WorldEdit::isCommand(cmd)) {
		std::vector<std::string> args(w.begin() + 1, w.end());
		WorldEdit::execute(mc, cmd, args);
	}
	else if ((cmd == "help" || cmd == "?") && w.size() > 1 && (normalize(w[1]) == "we" || normalize(w[1]) == "worldedit")) {
		if (WorldEdit::isDemoBuild()) say(mc, I18n::get("we.demo"));
		else if (!mc->options.worldEditEnabled) say(mc, I18n::get("we.disabled"));
		else WorldEdit::help(mc);
	}
	else if (cmd == "we" || cmd == "worldedit") {
		if (WorldEdit::isDemoBuild()) say(mc, I18n::get("we.demo"));
		else if (!mc->options.worldEditEnabled) say(mc, I18n::get("we.disabled"));
		else WorldEdit::help(mc);
	}
	else if (cmd == "help" || cmd == "?") {
		say(mc, I18n::get("chat.help.title"));
		say(mc, "/gamemode <survival|creative>");
		say(mc, "/give <item|id> [count] [data]");
		say(mc, "/time set <day|noon|night|midnight|ticks>");
		say(mc, "/time add <ticks>   (/timeset <value>)");
		say(mc, "/tp <x> <y> <z>   (/spawn)");
		say(mc, "/heal   /kill   /clear   /pos   /say <text>");
		say(mc, "/difficulty <peaceful|easy|normal|hard>");
		say(mc, I18n::get("chat.help.we"));
	}
	else if (cmd == "gamemode" || cmd == "gm") {
		if (w.size() < 2) { say(mc, "/gamemode <survival|creative>"); return; }
		std::string m = normalize(w[1]);
		if (m == "survival" || m == "s" || m == "0") { mc->setIsCreativeMode(false); say(mc, I18n::get("chat.gamemode.survival")); }
		else if (m == "creative" || m == "c" || m == "1") { mc->setIsCreativeMode(true); say(mc, I18n::get("chat.gamemode.creative")); }
		else say(mc, I18n::get("chat.badArgument"));
	}
	else if (cmd == "give" || cmd == "item" || cmd == "i") {
		if (w.size() < 2) { say(mc, "/give <item|id> [count] [data]"); return; }
		int id = findItemId(w[1]);
		if (id < 0) { say(mc, I18n::get("chat.give.unknown") + " " + w[1]); return; }
		int count = 1, data = 0;
		if (w.size() >= 3 && !parseInt(w[2], count)) { say(mc, I18n::get("chat.badArgument")); return; }
		if (w.size() >= 4 && !parseInt(w[3], data)) { say(mc, I18n::get("chat.badArgument")); return; }
		if (count < 1) count = 1;
		if (count > 64 * 36) count = 64 * 36;
		int given = 0;
		int maxStack = Item::items[id]->getMaxStackSize();
		if (maxStack < 1) maxStack = 1;
		while (given < count) {
			int n = (count - given < maxStack)? (count - given) : maxStack;
			ItemInstance* inst = new ItemInstance(id, n, data);
			if (!p->inventory->add(inst)) { delete inst; break; }
			given += n;
		}
		char buf[200];
		sprintf(buf, "%s: %d x %s", I18n::get("chat.give.done").c_str(), given, I18n::getDescriptionString(ItemInstance(id, 1, data)).c_str());
		say(mc, buf);
		if (given < count) say(mc, I18n::get("chat.give.full"));
	}
	else if (cmd == "time" || cmd == "timeset") {
		size_t arg = 1;
		std::string sub = "set";
		if (cmd == "time") {
			if (w.size() < 2) { say(mc, "/time set <day|noon|night|midnight|ticks>"); return; }
			sub = normalize(w[1]);
			arg = 2;
		}
		if (sub != "set" && sub != "add") { say(mc, I18n::get("chat.badArgument")); return; }
		if (w.size() <= arg) { say(mc, I18n::get("chat.badArgument")); return; }
		std::string v = normalize(w[arg]);
		int t = 0;
		if (v == "day") t = 0;
		else if (v == "noon") t = 6000;
		else if (v == "night") t = 14000;
		else if (v == "midnight") t = 18000;
		else if (!parseInt(w[arg], t)) { say(mc, I18n::get("chat.badArgument")); return; }
		long newTime = (sub == "add")? mc->level->getTime() + t : t;
		mc->level->setTime(newTime);
		char buf[100];
		sprintf(buf, "%s %ld", I18n::get("chat.time.set").c_str(), newTime);
		say(mc, buf);
	}
	else if (cmd == "tp" || cmd == "teleport") {
		if (w.size() < 4) { say(mc, "/tp <x> <y> <z>"); return; }
		float x, y, z;
		float feetY = p->y - p->heightOffset;
		if (!parseCoord(w[1], p->x, x) || !parseCoord(w[2], feetY, y) || !parseCoord(w[3], p->z, z)) {
			say(mc, I18n::get("chat.badArgument")); return;
		}
		p->moveTo(x, y + p->heightOffset, z, p->yRot, p->xRot);
		char buf[100];
		sprintf(buf, "%s %.1f %.1f %.1f", I18n::get("chat.tp.done").c_str(), x, y, z);
		say(mc, buf);
	}
	else if (cmd == "spawn") {
		p->resetPos(false);
		say(mc, I18n::get("chat.tp.spawn"));
	}
	else if (cmd == "heal") {
		p->heal(100);
		say(mc, I18n::get("chat.heal"));
	}
	else if (cmd == "kill") {
		p->hurtTo(0);
	}
	else if (cmd == "clear") {
		p->inventory->clearInventoryWithDefault();
		say(mc, I18n::get("chat.clear"));
	}
	else if (cmd == "pos") {
		char buf[100];
		sprintf(buf, "XYZ: %.1f %.1f %.1f", p->x, p->y - p->heightOffset, p->z);
		say(mc, buf);
	}
	else if (cmd == "say" || cmd == "me") {
		std::string text;
		for (size_t i = 1; i < w.size(); ++i) text += (i > 1? " " : "") + w[i];
		say(mc, (cmd == "me"? "* " + mc->options.username + " " : "[" + mc->options.username + "] ") + text);
	}
	else if (cmd == "difficulty") {
		if (w.size() < 2) { say(mc, "/difficulty <peaceful|easy|normal|hard>"); return; }
		std::string d = normalize(w[1]);
		int v = -1;
		if (d == "peaceful" || d == "0") v = 0;
		else if (d == "easy" || d == "1") v = 1;
		else if (d == "normal" || d == "2") v = 2;
		else if (d == "hard" || d == "3") v = 3;
		if (v < 0) { say(mc, I18n::get("chat.badArgument")); return; }
		mc->options.difficulty = v;
		say(mc, I18n::get("chat.difficulty"));
	}
	else {
		say(mc, I18n::get("chat.unknown"));
	}
}
