#include "WorldEdit.h"
#include "Minecraft.h"
#include "player/LocalPlayer.h"
#include "player/input/IBuildInput.h"
#include "gui/Gui.h"
#include "../locale/I18n.h"
#include "../util/Mth.h"
#include "../world/level/Level.h"
#include "../world/level/tile/Tile.h"
#include "../world/level/tile/FireTile.h"
#include "../world/item/Item.h"
#include "../world/item/ItemInstance.h"
#include "../world/entity/player/Inventory.h"
#include "../platform/time.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>

namespace {

const int WORLD_SIZE = 256;     // x/z range of a Pocket Edition world
const int WORLD_HEIGHT = 128;
inline int minI(int a, int b) { return a < b? a : b; }
inline int maxI(int a, int b) { return a > b? a : b; }

const int MAX_BLOCKS = 262144;  // per operation
const size_t MAX_UNDO = 20;

struct Block { short id; short data; Block() : id(0), data(0) {} Block(int i, int d) : id((short)i), data((short)d) {} };

struct Change {
	int x, y, z;
	short oldId, oldData, newId, newData;
};
typedef std::vector<Change> ChangeList;

struct Vec3i { int x, y, z; Vec3i() : x(0), y(0), z(0) {} Vec3i(int a, int b, int c) : x(a), y(b), z(c) {} };

// ---------------------------------------------------------------- state
bool g_has1 = false, g_has2 = false;
Vec3i g_pos1, g_pos2;

struct Clipboard {
	int w, h, l;       // size
	int ox, oy, oz;    // offset of the min corner relative to the player when copied
	std::vector<Block> blocks;
	Clipboard() : w(0), h(0), l(0), ox(0), oy(0), oz(0) {}
	bool empty() const { return blocks.empty(); }
	Block& at(int x, int y, int z) { return blocks[((size_t)y * l + z) * w + x]; }
};
Clipboard g_clip;
std::vector<ChangeList> g_undo, g_redo;

// ---------------------------------------------------------------- helpers
std::string lower(const std::string& s) {
	std::string r;
	for (size_t i = 0; i < s.size(); ++i) {
		unsigned char c = (unsigned char)s[i];
		r += (c < 128)? (char)tolower(c) : (char)c;
	}
	return r;
}
std::string normalize(const std::string& s) {
	std::string r;
	for (size_t i = 0; i < s.size(); ++i) {
		unsigned char c = (unsigned char)s[i];
		if (c == ' ' || c == '_' || c == '.' || c == '-') continue;
		r += (c < 128)? (char)tolower(c) : (char)c;
	}
	return r;
}
std::string itos(int v) { char b[32]; sprintf(b, "%d", v); return b; }

// Replaces {0}, {1}, ... in the translated text
std::string fmt(const char* key, const std::string& a0 = "", const std::string& a1 = "", const std::string& a2 = "",
				const std::string& a3 = "", const std::string& a4 = "", const std::string& a5 = "", const std::string& a6 = "") {
	std::string s = I18n::get(key);
	const std::string* args[7] = { &a0, &a1, &a2, &a3, &a4, &a5, &a6 };
	for (int i = 0; i < 7; ++i) {
		std::string token = "{" + itos(i) + "}";
		std::string::size_type p;
		while ((p = s.find(token)) != std::string::npos)
			s.replace(p, token.size(), *args[i]);
	}
	return s;
}

void say(Minecraft* mc, const std::string& s) { mc->gui.addMessage(s); }

bool parseInt(const std::string& s, int& out) {
	if (s.empty()) return false;
	char* end = 0;
	long v = strtol(s.c_str(), &end, 10);
	if (*end != 0) return false;
	out = (int)v;
	return true;
}

// a block pattern: "stone", "4", "35:14", "stone,dirt,grass" (random choice)
struct Pattern {
	std::vector<Block> blocks;
	Block pick() const { return blocks.size() == 1? blocks[0] : blocks[rand() % blocks.size()]; }
};

bool parseBlock(const std::string& token, Block& out) {
	std::string t = token;
	int data = 0;
	std::string::size_type colon = t.find(':');
	if (colon != std::string::npos) {
		if (!parseInt(t.substr(colon + 1), data)) return false;
		t = t.substr(0, colon);
	}
	int id;
	if (parseInt(t, id)) {
		if (id < 0 || id >= Tile::NUM_BLOCK_TYPES) return false;
		if (id != 0 && !Tile::tiles[id]) return false;
		out = Block(id, data);
		return true;
	}
	std::string want = normalize(t);
	if (want == "air") { out = Block(0, 0); return true; }
	for (int i = 1; i < Tile::NUM_BLOCK_TYPES; ++i) {
		Tile* tile = Tile::tiles[i];
		if (!tile) continue;
		std::string d = normalize(tile->getDescriptionId());
		if (d.compare(0, 4, "tile") == 0) d = d.substr(4);
		if (d == want || normalize(tile->getName()) == want) {
			out = Block(i, data);
			return true;
		}
	}
	return false;
}

bool parsePattern(Minecraft* mc, const std::string& text, Pattern& out) {
	std::string cur;
	std::vector<std::string> parts;
	for (size_t i = 0; i <= text.size(); ++i) {
		if (i == text.size() || text[i] == ',') { if (!cur.empty()) parts.push_back(cur); cur.clear(); }
		else cur += text[i];
	}
	if (parts.empty()) { say(mc, fmt("we.unknownBlock", text)); return false; }
	for (size_t i = 0; i < parts.size(); ++i) {
		Block b;
		if (!parseBlock(parts[i], b)) { say(mc, fmt("we.unknownBlock", parts[i])); return false; }
		out.blocks.push_back(b);
	}
	return true;
}

// ---------------------------------------------------------------- editor
struct Editor {
	Level* level;
	ChangeList changes;
	explicit Editor(Level* l) : level(l) {}

	static bool inWorld(int x, int y, int z) {
		return x >= 0 && z >= 0 && x < WORLD_SIZE && z < WORLD_SIZE && y >= 0 && y < WORLD_HEIGHT;
	}
	Block get(int x, int y, int z) {
		if (!inWorld(x, y, z)) return Block(0, 0);
		return Block(level->getTile(x, y, z), level->getData(x, y, z));
	}
	bool set(int x, int y, int z, const Block& b) {
		if (!inWorld(x, y, z)) return false;
		int oid = level->getTile(x, y, z), od = level->getData(x, y, z);
		if (oid == b.id && od == b.data) return false;
		Change c;
		c.x = x; c.y = y; c.z = z;
		c.oldId = (short)oid; c.oldData = (short)od; c.newId = b.id; c.newData = b.data;
		changes.push_back(c);
		level->setTileAndData(x, y, z, b.id, b.data);
		return true;
	}
	int commit() {
		int n = (int)changes.size();
		if (n > 0) {
			g_undo.push_back(changes);
			if (g_undo.size() > MAX_UNDO) g_undo.erase(g_undo.begin());
			g_redo.clear();
		}
		return n;
	}
};

struct Region {
	int x0, y0, z0, x1, y1, z1;
	int w() const { return x1 - x0 + 1; }
	int h() const { return y1 - y0 + 1; }
	int l() const { return z1 - z0 + 1; }
	long volume() const { return (long)w() * h() * l(); }
};

bool getRegion(Minecraft* mc, Region& r) {
	if (!g_has1 || !g_has2) { say(mc, I18n::get("we.noSelection")); return false; }
	r.x0 = minI(g_pos1.x, g_pos2.x); r.x1 = maxI(g_pos1.x, g_pos2.x);
	r.y0 = minI(g_pos1.y, g_pos2.y); r.y1 = maxI(g_pos1.y, g_pos2.y);
	r.z0 = minI(g_pos1.z, g_pos2.z); r.z1 = maxI(g_pos1.z, g_pos2.z);
	if (r.volume() > MAX_BLOCKS * 4L) { say(mc, fmt("we.tooLarge", itos(MAX_BLOCKS * 4))); return false; }
	return true;
}

void playerBlock(LocalPlayer* p, int& x, int& y, int& z) {
	x = Mth::floor(p->x);
	y = Mth::floor(p->y - p->heightOffset + 0.001f);
	z = Mth::floor(p->z);
}

// 0 south(+z) 1 west(-x) 2 north(-z) 3 east(+x)
int facing(LocalPlayer* p) { return (int)Mth::floor(p->yRot * 4.0f / 360.0f + 0.5f) & 3; }

bool parseDirection(LocalPlayer* p, const std::string& s, Vec3i& d) {
	std::string t = normalize(s);
	if (t.empty() || t == "me" || t == "forward" || t == "f") {
		static const int dx[4] = { 0, -1, 0, 1 }, dz[4] = { 1, 0, -1, 0 };
		int f = facing(p);
		d = Vec3i(dx[f], 0, dz[f]);
		return true;
	}
	if (t == "up" || t == "u") { d = Vec3i(0, 1, 0); return true; }
	if (t == "down" || t == "d") { d = Vec3i(0, -1, 0); return true; }
	if (t == "north" || t == "n") { d = Vec3i(0, 0, -1); return true; }
	if (t == "south" || t == "s") { d = Vec3i(0, 0, 1); return true; }
	if (t == "east" || t == "e") { d = Vec3i(1, 0, 0); return true; }
	if (t == "west" || t == "w") { d = Vec3i(-1, 0, 0); return true; }
	return false;
}

bool needLevel(Minecraft* mc) {
	if (!mc->level || !mc->player) return false;
	if (mc->level->isClientSide) { say(mc, I18n::get("we.needSinglePlayer")); return false; }
	return true;
}

void done(Minecraft* mc, Editor& ed) {
	int n = ed.commit();
	say(mc, fmt("we.changed", itos(n)));
}

bool tooMany(Minecraft* mc, long n) {
	if (n > MAX_BLOCKS) { say(mc, fmt("we.tooLarge", itos(MAX_BLOCKS))); return true; }
	return false;
}

// ---------------------------------------------------------------- shapes
void makeShape(Minecraft* mc, LocalPlayer* p, const Pattern& pat, int radius, int height, bool hollow, bool sphere) {
	int cx, cy, cz;
	playerBlock(p, cx, cy, cz);
	if (radius < 1) radius = 1;
	if (height < 1) height = 1;
	if (tooMany(mc, (long)(2 * radius + 1) * (2 * radius + 1) * (sphere? (2 * radius + 1) : height))) return;
	const float r2 = (radius + 0.5f) * (radius + 0.5f);
	Editor ed(mc->level);

	if (sphere) {
		const int cyy = cy + radius; // sphere sits on the ground
		for (int dx = -radius; dx <= radius; ++dx)
		for (int dy = -radius; dy <= radius; ++dy)
		for (int dz = -radius; dz <= radius; ++dz) {
			if (dx * dx + dy * dy + dz * dz > r2) continue;
			if (hollow) {
				bool inner = true;
				static const int n[6][3] = { {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1} };
				for (int k = 0; k < 6 && inner; ++k) {
					int ax = dx + n[k][0], ay = dy + n[k][1], az = dz + n[k][2];
					if (ax * ax + ay * ay + az * az > r2) inner = false;
				}
				if (inner) continue;
			}
			ed.set(cx + dx, cyy + dy, cz + dz, pat.pick());
		}
	} else {
		for (int dy = 0; dy < height; ++dy)
		for (int dx = -radius; dx <= radius; ++dx)
		for (int dz = -radius; dz <= radius; ++dz) {
			if (dx * dx + dz * dz > r2) continue;
			if (hollow && (dx*dx + dz*dz) <= (radius - 0.5f) * (radius - 0.5f)) {
				// keep only the rim (top/bottom caps are open, like WorldEdit's /hcyl)
				continue;
			}
			ed.set(cx + dx, cy + dy, cz + dz, pat.pick());
		}
	}
	done(mc, ed);
}

// ---------------------------------------------------------------- clipboard
void copyRegion(Minecraft* mc, LocalPlayer* p, const Region& r, bool cut) {
	if (tooMany(mc, r.volume())) return;
	Editor ed(mc->level);
	g_clip = Clipboard();
	g_clip.w = r.w(); g_clip.h = r.h(); g_clip.l = r.l();
	g_clip.blocks.resize((size_t)g_clip.w * g_clip.h * g_clip.l);
	int px, py, pz;
	playerBlock(p, px, py, pz);
	g_clip.ox = r.x0 - px; g_clip.oy = r.y0 - py; g_clip.oz = r.z0 - pz;
	for (int y = 0; y < g_clip.h; ++y)
	for (int z = 0; z < g_clip.l; ++z)
	for (int x = 0; x < g_clip.w; ++x)
		g_clip.at(x, y, z) = ed.get(r.x0 + x, r.y0 + y, r.z0 + z);
	if (cut) {
		for (int y = r.y0; y <= r.y1; ++y)
		for (int z = r.z0; z <= r.z1; ++z)
		for (int x = r.x0; x <= r.x1; ++x)
			ed.set(x, y, z, Block(0, 0));
		ed.commit();
		say(mc, fmt("we.cut", itos((int)g_clip.blocks.size())));
	} else {
		say(mc, fmt("we.copied", itos((int)g_clip.blocks.size())));
	}
}

void pasteClip(Minecraft* mc, LocalPlayer* p, bool skipAir) {
	if (g_clip.empty()) { say(mc, I18n::get("we.clipEmpty")); return; }
	int px, py, pz;
	playerBlock(p, px, py, pz);
	Editor ed(mc->level);
	for (int y = 0; y < g_clip.h; ++y)
	for (int z = 0; z < g_clip.l; ++z)
	for (int x = 0; x < g_clip.w; ++x) {
		Block b = g_clip.at(x, y, z);
		if (skipAir && b.id == 0) continue;
		ed.set(px + g_clip.ox + x, py + g_clip.oy + y, pz + g_clip.oz + z, b);
	}
	done(mc, ed);
}

void rotateClip(Minecraft* mc, int degrees) {
	if (g_clip.empty()) { say(mc, I18n::get("we.clipEmpty")); return; }
	degrees = ((degrees % 360) + 360) % 360;
	if (degrees % 90 != 0) { say(mc, I18n::get("we.badArgument")); return; }
	int turns = degrees / 90;
	for (int t = 0; t < turns; ++t) {
		Clipboard n;
		n.w = g_clip.l; n.h = g_clip.h; n.l = g_clip.w;
		n.blocks.resize(g_clip.blocks.size());
		for (int y = 0; y < g_clip.h; ++y)
		for (int z = 0; z < g_clip.l; ++z)
		for (int x = 0; x < g_clip.w; ++x)
			n.at(g_clip.l - 1 - z, y, x) = g_clip.at(x, y, z);
		// the copy offset rotates with the data (x,z) -> (-z, x), keeping the min corner
		n.ox = -(g_clip.oz + g_clip.l - 1);
		n.oy = g_clip.oy;
		n.oz = g_clip.ox;
		g_clip = n;
	}
	say(mc, fmt("we.rotated", itos(degrees)));
}

void flipClip(Minecraft* mc, const std::string& axis) {
	if (g_clip.empty()) { say(mc, I18n::get("we.clipEmpty")); return; }
	std::string a = normalize(axis);
	Clipboard n = g_clip;
	for (int y = 0; y < g_clip.h; ++y)
	for (int z = 0; z < g_clip.l; ++z)
	for (int x = 0; x < g_clip.w; ++x) {
		if (a == "y" || a == "up" || a == "down")
			n.at(x, g_clip.h - 1 - y, z) = g_clip.at(x, y, z);
		else if (a == "z" || a == "north" || a == "south")
			n.at(x, y, g_clip.l - 1 - z) = g_clip.at(x, y, z);
		else
			n.at(g_clip.w - 1 - x, y, z) = g_clip.at(x, y, z);
	}
	g_clip = n;
	say(mc, I18n::get("we.flipped"));
}

// ---------------------------------------------------------------- undo
bool applyChanges(Minecraft* mc, ChangeList& list, bool undo) {
	Editor ed(mc->level);
	if (undo) {
		for (size_t i = list.size(); i-- > 0; ) {
			const Change& c = list[i];
			if (Editor::inWorld(c.x, c.y, c.z))
				mc->level->setTileAndData(c.x, c.y, c.z, c.oldId, c.oldData);
		}
	} else {
		for (size_t i = 0; i < list.size(); ++i) {
			const Change& c = list[i];
			if (Editor::inWorld(c.x, c.y, c.z))
				mc->level->setTileAndData(c.x, c.y, c.z, c.newId, c.newData);
		}
	}
	return true;
}

struct CommandInfo { const char* name; const char* usage; };
const CommandInfo COMMANDS[] = {
	{ "wand",        "/wand" },
	{ "pos1",        "/pos1" },
	{ "pos2",        "/pos2" },
	{ "sel",         "/sel" },
	{ "desel",       "/desel" },
	{ "size",        "/size" },
	{ "set",         "/set <block[,block..]>" },
	{ "replace",     "/replace <from[,..]> <to[,..]>" },
	{ "walls",       "/walls <block>" },
	{ "faces",       "/faces <block>" },
	{ "hollow",      "/hollow [block]" },
	{ "overlay",     "/overlay <block>" },
	{ "cyl",         "/cyl <block> <radius> [height]" },
	{ "hcyl",        "/hcyl <block> <radius> [height]" },
	{ "sphere",      "/sphere <block> <radius>" },
	{ "hsphere",     "/hsphere <block> <radius>" },
	{ "pyramid",     "/pyramid <block> <size>" },
	{ "copy",        "/copy" },
	{ "cut",         "/cut" },
	{ "paste",       "/paste [-a]" },
	{ "rotate",      "/rotate <90|180|270>" },
	{ "flip",        "/flip [x|y|z]" },
	{ "stack",       "/stack <count> [direction]" },
	{ "move",        "/move <count> [direction]" },
	{ "undo",        "/undo" },
	{ "redo",        "/redo" },
	{ "count",       "/count <block>" },
	{ "up",          "/up <blocks>" },
	{ "drain",       "/drain <radius>" },
	{ "ext",         "/ext <radius>" },
	{ "removeabove", "/removeabove [size] [height]" },
	{ "removebelow", "/removebelow [size] [depth]" },
	{ "fill",        "/fill <block>" }
};
const int NUM_COMMANDS = sizeof(COMMANDS) / sizeof(COMMANDS[0]);

void showUsage(Minecraft* mc, const std::string& name) {
	for (int i = 0; i < NUM_COMMANDS; ++i)
		if (name == COMMANDS[i].name) { say(mc, fmt("we.usage", COMMANDS[i].usage)); return; }
}

} // namespace

// ============================================================================
bool WorldEdit::isDemoBuild() {
#ifdef DEMO_MODE
	return true;
#else
	return false;
#endif
}

bool WorldEdit::isAvailable(Minecraft* mc) {
	return !isDemoBuild() && mc->options.worldEditEnabled;
}

bool WorldEdit::isCommand(const std::string& name) {
	for (int i = 0; i < NUM_COMMANDS; ++i)
		if (name == COMMANDS[i].name) return true;
	return false;
}

bool WorldEdit::isHoldingWand(Minecraft* mc) {
	if (!mc->player || !Item::debugAxe) return false;
	ItemInstance* held = mc->player->inventory->getSelected();
	return held && !held->isNull() && held->id == Item::debugAxe->id;
}

bool WorldEdit::getSelection(int& x1, int& y1, int& z1, int& x2, int& y2, int& z2, bool& has1, bool& has2) {
	has1 = g_has1; has2 = g_has2;
	x1 = g_pos1.x; y1 = g_pos1.y; z1 = g_pos1.z;
	x2 = g_pos2.x; y2 = g_pos2.y; z2 = g_pos2.z;
	return g_has1 || g_has2;
}

bool WorldEdit::handleWand(Minecraft* mc, BuildActionIntention* action) {
	if (!isHoldingWand(mc) || !isAvailable(mc)) return false;
	if (mc->level && mc->level->isClientSide) return false;

	// the axe never breaks blocks or hits mobs
	if (action->isRemove()) {
		// The mouse sends a continuous "remove" while the button is held: accept one click per 350 ms
		static int lastLeft = 0;
		const int now = (int)getTimeMs();
		if (mc->hitResult.type == TILE && (action->isFirstRemove() || now - lastLeft > 350)) {
			lastLeft = now;
			g_pos1 = Vec3i(mc->hitResult.x, mc->hitResult.y, mc->hitResult.z);
			g_has1 = true;
			mc->player->swing();
			say(mc, fmt("we.pos1", itos(g_pos1.x), itos(g_pos1.y), itos(g_pos1.z)));
		}
		return true;
	}
	if (action->isBuild() || action->isInteract()) {
		if (mc->hitResult.type == TILE) {
			g_pos2 = Vec3i(mc->hitResult.x, mc->hitResult.y, mc->hitResult.z);
			g_has2 = true;
			mc->player->swing();
			say(mc, fmt("we.pos2", itos(g_pos2.x), itos(g_pos2.y), itos(g_pos2.z)));
		}
		return true;
	}
	return action->isAttack();
}

void WorldEdit::help(Minecraft* mc) {
	say(mc, I18n::get("we.help.title"));
	for (int i = 0; i < NUM_COMMANDS; ++i)
		say(mc, COMMANDS[i].usage);
}

void WorldEdit::execute(Minecraft* mc, const std::string& name, const std::vector<std::string>& args) {
	if (isDemoBuild()) { say(mc, I18n::get("we.demo")); return; }
	if (!mc->options.worldEditEnabled) { say(mc, I18n::get("we.disabled")); return; }
	if (!needLevel(mc)) return;

	LocalPlayer* p = mc->player;
	Level* level = mc->level;
	const size_t n = args.size(); // arguments after the command name
	int px, py, pz;
	playerBlock(p, px, py, pz);


	if (name == "wand") {
		ItemInstance* axe = new ItemInstance(Item::debugAxe, 1, 0);
		if (p->inventory->add(axe)) say(mc, I18n::get("we.wand"));
		else { delete axe; say(mc, I18n::get("chat.give.full")); }
	}
	else if (name == "pos1" || name == "pos2") {
		Vec3i v(px, py, pz);
		if (name == "pos1") { g_pos1 = v; g_has1 = true; } else { g_pos2 = v; g_has2 = true; }
		say(mc, fmt(name == "pos1"? "we.pos1" : "we.pos2", itos(px), itos(py), itos(pz)));
	}
	else if (name == "desel") {
		g_has1 = g_has2 = false;
		say(mc, I18n::get("we.desel"));
	}
	else if (name == "sel" || name == "size") {
		Region r;
		if (!g_has1 && !g_has2) { say(mc, I18n::get("we.noSelection")); return; }
		if (!getRegion(mc, r)) return;
		say(mc, fmt("we.selection", itos(r.x0), itos(r.y0), itos(r.z0), itos(r.x1), itos(r.y1), itos(r.z1), itos((int)r.volume())));
	}
	else if (name == "set" || name == "fill") {
		if (n < 1) { showUsage(mc, name); return; }
		Pattern pat; if (!parsePattern(mc, args[0], pat)) return;
		Region r; if (!getRegion(mc, r) || tooMany(mc, r.volume())) return;
		Editor ed(level);
		for (int y = r.y0; y <= r.y1; ++y)
		for (int z = r.z0; z <= r.z1; ++z)
		for (int x = r.x0; x <= r.x1; ++x)
			ed.set(x, y, z, pat.pick());
		done(mc, ed);
	}
	else if (name == "replace") {
		if (n < 2) { showUsage(mc, name); return; }
		Pattern from, to;
		if (!parsePattern(mc, args[0], from) || !parsePattern(mc, args[1], to)) return;
		Region r; if (!getRegion(mc, r) || tooMany(mc, r.volume())) return;
		Editor ed(level);
		for (int y = r.y0; y <= r.y1; ++y)
		for (int z = r.z0; z <= r.z1; ++z)
		for (int x = r.x0; x <= r.x1; ++x) {
			int id = level->getTile(x, y, z);
			int data = level->getData(x, y, z);
			bool match = false;
			for (size_t k = 0; k < from.blocks.size() && !match; ++k) {
				const Block& b = from.blocks[k];
				// "stone" matches every data value, "35:14" only that one
				match = (b.id == id) && (b.data == 0 || b.data == data);
			}
			if (match) ed.set(x, y, z, to.pick());
		}
		done(mc, ed);
	}
	else if (name == "walls" || name == "faces") {
		if (n < 1) { showUsage(mc, name); return; }
		Pattern pat; if (!parsePattern(mc, args[0], pat)) return;
		Region r; if (!getRegion(mc, r) || tooMany(mc, r.volume())) return;
		const bool all = (name == "faces");
		Editor ed(level);
		for (int y = r.y0; y <= r.y1; ++y)
		for (int z = r.z0; z <= r.z1; ++z)
		for (int x = r.x0; x <= r.x1; ++x) {
			bool wall = (x == r.x0 || x == r.x1 || z == r.z0 || z == r.z1);
			if (all) wall = wall || y == r.y0 || y == r.y1;
			if (wall) ed.set(x, y, z, pat.pick());
		}
		done(mc, ed);
	}
	else if (name == "hollow") {
		Pattern pat;
		if (n >= 1) { if (!parsePattern(mc, args[0], pat)) return; } else pat.blocks.push_back(Block(0, 0));
		Region r; if (!getRegion(mc, r) || tooMany(mc, r.volume())) return;
		Editor ed(level);
		// decide first, then write (so that the neighbours we read are the original blocks)
		std::vector<Vec3i> inner;
		for (int y = r.y0 + 1; y < r.y1; ++y)
		for (int z = r.z0 + 1; z < r.z1; ++z)
		for (int x = r.x0 + 1; x < r.x1; ++x)
			inner.push_back(Vec3i(x, y, z));
		std::vector<Vec3i> toClear;
		for (size_t i = 0; i < inner.size(); ++i) {
			const Vec3i& v = inner[i];
			if (level->getTile(v.x, v.y, v.z) == 0) continue;
			bool enclosed = level->getTile(v.x+1,v.y,v.z) != 0 && level->getTile(v.x-1,v.y,v.z) != 0 &&
							level->getTile(v.x,v.y+1,v.z) != 0 && level->getTile(v.x,v.y-1,v.z) != 0 &&
							level->getTile(v.x,v.y,v.z+1) != 0 && level->getTile(v.x,v.y,v.z-1) != 0;
			if (enclosed) toClear.push_back(v);
		}
		for (size_t i = 0; i < toClear.size(); ++i)
			ed.set(toClear[i].x, toClear[i].y, toClear[i].z, pat.pick());
		done(mc, ed);
	}
	else if (name == "overlay") {
		if (n < 1) { showUsage(mc, name); return; }
		Pattern pat; if (!parsePattern(mc, args[0], pat)) return;
		Region r; if (!getRegion(mc, r) || tooMany(mc, (long)r.w() * r.l())) return;
		Editor ed(level);
		for (int z = r.z0; z <= r.z1; ++z)
		for (int x = r.x0; x <= r.x1; ++x)
			for (int y = r.y1; y >= r.y0; --y)
				if (level->getTile(x, y, z) != 0) { ed.set(x, y + 1, z, pat.pick()); break; }
		done(mc, ed);
	}
	else if (name == "cyl" || name == "hcyl" || name == "sphere" || name == "hsphere") {
		if (n < 2) { showUsage(mc, name); return; }
		Pattern pat; if (!parsePattern(mc, args[0], pat)) return;
		int radius = 0, height = 1;
		if (!parseInt(args[1], radius) || radius < 1 || radius > 64) { say(mc, I18n::get("we.badArgument")); return; }
		if (n >= 3 && !parseInt(args[2], height)) { say(mc, I18n::get("we.badArgument")); return; }
		makeShape(mc, p, pat, radius, height, name[0] == 'h', name == "sphere" || name == "hsphere");
	}
	else if (name == "pyramid") {
		if (n < 2) { showUsage(mc, name); return; }
		Pattern pat; if (!parsePattern(mc, args[0], pat)) return;
		int size = 0;
		if (!parseInt(args[1], size) || size < 1 || size > 64) { say(mc, I18n::get("we.badArgument")); return; }
		Editor ed(level);
		for (int i = 0; i < size; ++i) {
			const int half = size - 1 - i;
			for (int dx = -half; dx <= half; ++dx)
			for (int dz = -half; dz <= half; ++dz)
				ed.set(px + dx, py + i, pz + dz, pat.pick());
		}
		done(mc, ed);
	}
	else if (name == "copy" || name == "cut") {
		Region r; if (!getRegion(mc, r)) return;
		copyRegion(mc, p, r, name == "cut");
	}
	else if (name == "paste") {
		pasteClip(mc, p, n >= 1 && lower(args[0]) == "-a");
	}
	else if (name == "rotate") {
		int d = 90;
		if (n >= 1 && !parseInt(args[0], d)) { showUsage(mc, name); return; }
		rotateClip(mc, d);
	}
	else if (name == "flip") {
		flipClip(mc, n >= 1? args[0] : "x");
	}
	else if (name == "stack" || name == "move") {
		int count = 1;
		if (n < 1 || !parseInt(args[0], count) || count < 1) { showUsage(mc, name); return; }
		Vec3i dir;
		if (!parseDirection(p, n >= 2? args[1] : "me", dir)) { say(mc, I18n::get("we.badArgument")); return; }
		Region r; if (!getRegion(mc, r)) return;
		if (name == "stack") {
			if (tooMany(mc, r.volume() * count)) return;
			Editor ed(level);
			std::vector<Block> src;
			src.reserve((size_t)r.volume());
			for (int y = r.y0; y <= r.y1; ++y)
			for (int z = r.z0; z <= r.z1; ++z)
			for (int x = r.x0; x <= r.x1; ++x) src.push_back(ed.get(x, y, z));
			const int sx = dir.x * r.w(), sy = dir.y * r.h(), sz = dir.z * r.l();
			for (int c = 1; c <= count; ++c) {
				size_t i = 0;
				for (int y = r.y0; y <= r.y1; ++y)
				for (int z = r.z0; z <= r.z1; ++z)
				for (int x = r.x0; x <= r.x1; ++x, ++i)
					ed.set(x + sx * c, y + sy * c, z + sz * c, src[i]);
			}
			int changed = ed.commit();
			say(mc, fmt("we.stacked", itos(changed)));
		} else {
			if (tooMany(mc, r.volume())) return;
			Editor ed(level);
			std::vector<Block> src;
			for (int y = r.y0; y <= r.y1; ++y)
			for (int z = r.z0; z <= r.z1; ++z)
			for (int x = r.x0; x <= r.x1; ++x) { src.push_back(ed.get(x, y, z)); ed.set(x, y, z, Block(0, 0)); }
			size_t i = 0;
			for (int y = r.y0; y <= r.y1; ++y)
			for (int z = r.z0; z <= r.z1; ++z)
			for (int x = r.x0; x <= r.x1; ++x, ++i)
				ed.set(x + dir.x * count, y + dir.y * count, z + dir.z * count, src[i]);
			// the selection moves with the blocks
			g_pos1.x += dir.x * count; g_pos1.y += dir.y * count; g_pos1.z += dir.z * count;
			g_pos2.x += dir.x * count; g_pos2.y += dir.y * count; g_pos2.z += dir.z * count;
			int changed = ed.commit();
			say(mc, fmt("we.moved", itos(changed)));
		}
	}
	else if (name == "undo") {
		if (g_undo.empty()) { say(mc, I18n::get("we.nothingToUndo")); return; }
		ChangeList list = g_undo.back(); g_undo.pop_back();
		applyChanges(mc, list, true);
		g_redo.push_back(list);
		say(mc, fmt("we.undone", itos((int)list.size())));
	}
	else if (name == "redo") {
		if (g_redo.empty()) { say(mc, I18n::get("we.nothingToRedo")); return; }
		ChangeList list = g_redo.back(); g_redo.pop_back();
		applyChanges(mc, list, false);
		g_undo.push_back(list);
		say(mc, fmt("we.redone", itos((int)list.size())));
	}
	else if (name == "count") {
		if (n < 1) { showUsage(mc, name); return; }
		Pattern pat; if (!parsePattern(mc, args[0], pat)) return;
		Region r; if (!getRegion(mc, r)) return;
		long count = 0;
		for (int y = r.y0; y <= r.y1; ++y)
		for (int z = r.z0; z <= r.z1; ++z)
		for (int x = r.x0; x <= r.x1; ++x) {
			int id = level->getTile(x, y, z), data = level->getData(x, y, z);
			for (size_t k = 0; k < pat.blocks.size(); ++k)
				if (pat.blocks[k].id == id && (pat.blocks[k].data == 0 || pat.blocks[k].data == data)) { ++count; break; }
		}
		say(mc, fmt("we.count", itos((int)count)));
	}
	else if (name == "up") {
		int up = 0;
		if (n < 1 || !parseInt(args[0], up) || up < 1) { showUsage(mc, name); return; }
		int ny = minI(py + up, WORLD_HEIGHT - 2);
		Editor ed(level);
		if (level->getTile(px, ny - 1, pz) == 0) ed.set(px, ny - 1, pz, Block(Tile::glass->id, 0));
		ed.commit();
		p->moveTo(p->x, (float)ny + p->heightOffset, p->z, p->yRot, p->xRot);
		say(mc, I18n::get("we.up"));
	}
	else if (name == "drain" || name == "ext") {
		int radius = 0;
		if (n < 1 || !parseInt(args[0], radius) || radius < 1 || radius > 64) { showUsage(mc, name); return; }
		const bool drain = (name == "drain");
		Editor ed(level);
		for (int dx = -radius; dx <= radius; ++dx)
		for (int dy = -radius; dy <= radius; ++dy)
		for (int dz = -radius; dz <= radius; ++dz) {
			if (dx*dx + dy*dy + dz*dz > radius * radius) continue;
			int id = ed.get(px + dx, py + dy, pz + dz).id;
			bool kill = drain? (id == Tile::water->id || id == Tile::calmWater->id || id == Tile::lava->id || id == Tile::calmLava->id)
							 : (id == Tile::fire->id);
			if (kill) ed.set(px + dx, py + dy, pz + dz, Block(0, 0));
		}
		done(mc, ed);
	}
	else if (name == "removeabove" || name == "removebelow") {
		int size = 1, extent = WORLD_HEIGHT;
		if (n >= 1 && (!parseInt(args[0], size) || size < 1 || size > 64)) { showUsage(mc, name); return; }
		if (n >= 2 && (!parseInt(args[1], extent) || extent < 1)) { showUsage(mc, name); return; }
		const bool above = (name == "removeabove");
		Editor ed(level);
		const int half = size - 1;
		for (int dx = -half; dx <= half; ++dx)
		for (int dz = -half; dz <= half; ++dz)
		for (int k = 1; k <= extent; ++k) {
			int y = above? (py + k) : (py - k);
			if (y < 0 || y >= WORLD_HEIGHT) break;
			ed.set(px + dx, y, pz + dz, Block(0, 0));
		}
		done(mc, ed);
	}
}
