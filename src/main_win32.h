#ifndef MAIN_WIN32_H__
#define MAIN_WIN32_H__

/*
#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <crtdbg.h>
*/

#include "client/renderer/gles.h"
#include <EGL/egl.h>
#define WIN32_LEAN_AND_MEAN 1
#include <windows.h>
#include <windowsx.h>

#include <WinSock2.h>
#include <process.h>

#include <cstdio>
#include <cstring>
#include <vector>
#include "platform/input/Mouse.h"
#include "platform/input/Multitouch.h"
#include "util/Mth.h"
#include "AppPlatform_win32.h"

static App* g_app = 0;
static volatile bool g_running = true;

// ---------------------------------------------------------------------------
// Cursor capture ("mouse look")
//
// While playing (no menu open) the game asks us to capture the cursor: it is
// hidden, locked inside the window and re-centered after every movement, and
// the movement is reported as relative deltas. While a menu is open the cursor
// is released and visible again. See MouseHandler::grab() / release().
// ---------------------------------------------------------------------------
static HWND g_hwnd = NULL;
static bool g_wantCursorCapture = false; // the game wants mouse look right now
static bool g_cursorCaptured    = false; // capture is currently applied to the OS cursor
static bool g_windowActive      = true;  // window has the focus

// ---------------------------------------------------------------------------
// Window title/icon, fullscreen (F11), quit and small helpers used by the game
// ---------------------------------------------------------------------------
static void clipCursorToWindow(HWND hWnd);
static void centerCursor(HWND hWnd);
static bool g_fullscreen = false;
static WINDOWPLACEMENT g_savedPlacement;
static LONG g_savedStyle = 0;

bool platformIsFullscreen() { return g_fullscreen; }

void platformRequestQuit() {
	if (g_hwnd) PostMessage(g_hwnd, WM_CLOSE, 0, 0);
	else g_running = false;
}

void platformMakeDir(const char* path) { CreateDirectoryA(path, NULL); }

static void platformToggleFullscreen() {
	if (!g_hwnd) return;
	if (!g_fullscreen) {
		MONITORINFO mi;
		mi.cbSize = sizeof(mi);
		g_savedPlacement.length = sizeof(g_savedPlacement);
		GetWindowPlacement(g_hwnd, &g_savedPlacement);
		g_savedStyle = GetWindowLong(g_hwnd, GWL_STYLE);
		if (GetMonitorInfo(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
			SetWindowLong(g_hwnd, GWL_STYLE, (g_savedStyle & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
			SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
				mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
				SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
			g_fullscreen = true;
		}
	} else {
		SetWindowLong(g_hwnd, GWL_STYLE, g_savedStyle);
		SetWindowPlacement(g_hwnd, &g_savedPlacement);
		SetWindowPos(g_hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
		g_fullscreen = false;
	}
	if (g_cursorCaptured) { clipCursorToWindow(g_hwnd); centerCursor(g_hwnd); }
}

// Loads data/icon/<name> and scales it to size x size (box filter). Returns NULL if missing.
static HICON loadIconFromPng(const char* name, int size) {
	AppPlatform_win32 plat;
	TextureData td = plat.loadTexture(win32AssetRoot() + "icon/" + name, false);
	if (!td.data || td.w <= 0 || td.h <= 0) return NULL;
	std::vector<unsigned int> px((size_t)size * size);
	for (int y = 0; y < size; ++y) {
		for (int x = 0; x < size; ++x) {
			int sx0 = x * td.w / size, sx1 = (x + 1) * td.w / size; if (sx1 <= sx0) sx1 = sx0 + 1;
			int sy0 = y * td.h / size, sy1 = (y + 1) * td.h / size; if (sy1 <= sy0) sy1 = sy0 + 1;
			unsigned int r = 0, g = 0, b = 0, a = 0, n = 0;
			for (int sy = sy0; sy < sy1 && sy < td.h; ++sy)
				for (int sx = sx0; sx < sx1 && sx < td.w; ++sx) {
					const unsigned char* p = &td.data[(sy * td.w + sx) * 4];
					r += p[0] * p[3]; g += p[1] * p[3]; b += p[2] * p[3]; a += p[3]; ++n;
				}
			unsigned int A = n? a / n : 0;
			unsigned int R = a? r / a : 0, G = a? g / a : 0, B = a? b / a : 0;
			px[(size_t)y * size + x] = (A << 24) | (R << 16) | (G << 8) | B;
		}
	}
	std::vector<unsigned char> mask((size_t)size * size / 8 + size, 0);
	ICONINFO ii;
	ii.fIcon = TRUE; ii.xHotspot = 0; ii.yHotspot = 0;
	ii.hbmColor = CreateBitmap(size, size, 1, 32, &px[0]);
	ii.hbmMask = CreateBitmap(size, size, 1, 1, &mask[0]);
	HICON icon = CreateIconIndirect(&ii);
	DeleteObject(ii.hbmColor);
	DeleteObject(ii.hbmMask);
	return icon;
}

// Builds a 32x32 "grass block" icon at runtime (no resource file needed)
static HICON createGameIcon() {
	const int N = 32;
	unsigned int pixels[N * N]; // BGRA
	unsigned int seed = 12345;
	for (int y = 0; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			seed = seed * 1103515245u + 12345u;
			int n = (int)((seed >> 16) & 15) - 8;
			int r, g, b;
			if (x < 1 || y < 1 || x >= N - 1 || y >= N - 1) { r = 40; g = 30; b = 20; }
			else if (y < 10 || (y < 14 && ((x * 7 + y * 13) % 5 < 2))) { r = 70 + n; g = 150 + n * 2; b = 50 + n; }
			else { r = 130 + n * 2; g = 90 + n; b = 55 + n; }
			if (r < 0) r = 0; if (g < 0) g = 0; if (b < 0) b = 0;
			pixels[y * N + x] = 0xff000000u | (r << 16) | (g << 8) | b;
		}
	}
	unsigned char mask[N * N / 8];
	memset(mask, 0, sizeof(mask));
	ICONINFO ii;
	ii.fIcon = TRUE; ii.xHotspot = 0; ii.yHotspot = 0;
	ii.hbmColor = CreateBitmap(N, N, 1, 32, pixels);
	ii.hbmMask = CreateBitmap(N, N, 1, 1, mask);
	HICON icon = CreateIconIndirect(&ii);
	DeleteObject(ii.hbmColor);
	DeleteObject(ii.hbmMask);
	return icon;
}

static void getClientCenter(HWND hWnd, int& cx, int& cy) {
	RECT rc;
	GetClientRect(hWnd, &rc);
	cx = (rc.right - rc.left) / 2;
	cy = (rc.bottom - rc.top) / 2;
}

static void centerCursor(HWND hWnd) {
	int cx, cy;
	getClientCenter(hWnd, cx, cy);
	POINT p;
	p.x = cx;
	p.y = cy;
	ClientToScreen(hWnd, &p);
	SetCursorPos(p.x, p.y);
}

static void clipCursorToWindow(HWND hWnd) {
	RECT rc;
	GetClientRect(hWnd, &rc);
	POINT tl, br;
	tl.x = rc.left;  tl.y = rc.top;
	br.x = rc.right; br.y = rc.bottom;
	ClientToScreen(hWnd, &tl);
	ClientToScreen(hWnd, &br);
	RECT clip;
	clip.left = tl.x;  clip.top = tl.y;
	clip.right = br.x; clip.bottom = br.y;
	ClipCursor(&clip);
}

static void applyCursorCapture() {
	const bool shouldCapture = g_wantCursorCapture && g_windowActive && g_hwnd != NULL;
	if (shouldCapture == g_cursorCaptured)
		return;

	g_cursorCaptured = shouldCapture;
	if (shouldCapture) {
		clipCursorToWindow(g_hwnd);
		while (ShowCursor(FALSE) >= 0) {}	// make sure the cursor is hidden
		centerCursor(g_hwnd);
	} else {
		ClipCursor(NULL);
		while (ShowCursor(TRUE) < 0) {}		// make sure the cursor is visible
	}
}

/** Called from MouseHandler (game code) when the mouse is grabbed / released */
void platformSetCursorCaptured(bool captured) {
	g_wantCursorCapture = captured;
	applyCursorCapture();
}

bool platformIsCursorCaptured() {
	return g_cursorCaptured;
}

/** Position to report for a mouse message. While captured the real cursor is
    parked in the middle of the window, so that is where "the pointer" is. */
static void getReportedMousePos(HWND hWnd, LPARAM lParam, int& x, int& y) {
	if (g_cursorCaptured) {
		getClientCenter(hWnd, x, y);
	} else {
		x = GET_X_LPARAM(lParam);
		y = GET_Y_LPARAM(lParam);
	}
}

static int getBits(int bits, int startBitInclusive, int endBitExclusive, int shiftTruncate) {
	int sum = 0;
	for (int i = startBitInclusive; i<endBitExclusive; ++i)
		sum += (bits & (2<<i));
	return shiftTruncate? (sum >> startBitInclusive) : sum;
}

void resizeWindow(HWND hWnd, int nWidth, int nHeight) {
   RECT rcClient, rcWindow;
   POINT ptDiff;
     GetClientRect(hWnd, &rcClient);
     GetWindowRect(hWnd, &rcWindow);
   ptDiff.x = (rcWindow.right - rcWindow.left) - rcClient.right;
   ptDiff.y = (rcWindow.bottom - rcWindow.top) - rcClient.bottom;
   MoveWindow(hWnd,rcWindow.left, rcWindow.top, nWidth + ptDiff.x, nHeight + ptDiff.y, TRUE);
}

void toggleResolutions(HWND hwnd, int direction) {
	static int n = 0;
	static int sizes[][3] = {
		{854, 480, 1},
		{800, 480, 1},
		{480, 320, 1},
		{1024, 768, 1},
		{1280, 800, 1},
		{1024, 580, 1}
	};
	static int count = sizeof(sizes) / sizeof(sizes[0]);
	n = (count + n + direction) % count;
	
	int* size = sizes[n];
	int k = size[2];
	
	resizeWindow(hwnd, k * size[0], k * size[1]);
}

LRESULT WINAPI windowProc ( HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam ) {
	LRESULT retval = 1;
	
	switch (uMsg)
	{
	case WM_KEYDOWN: {
		if (wParam == VK_F11) { if (!(lParam & (1 << 30))) platformToggleFullscreen(); return 0; }
		if (wParam == 33) toggleResolutions(hWnd, -1);
		if (wParam == 34) toggleResolutions(hWnd, +1);
		
		//if (wParam == 'Q') ((Minecraft*)g_app)->leaveGame();
		Keyboard::feed((unsigned char) wParam, 1); //(unsigned char) getBits(lParam, 16, 23, 1)

		//char* lParamConv = (char*) &lParam;
		//int convertResult =  ToUnicode(wParam, lParamConv[1], )

		return 0;
	}
	case WM_KEYUP: {
		if (wParam == VK_F11) return 0;
		Keyboard::feed((unsigned char) wParam, 0); //(unsigned char) getBits(lParam, 16, 23, 1)
		return 0;
	}
	case WM_CHAR: {
		//LOGW("WM_CHAR: %d\n", wParam);
		if(wParam >= 32)
			Keyboard::feedText(wParam);
		return 0;
	}
	case WM_LBUTTONDOWN: {
		int mx, my;
		getReportedMousePos(hWnd, lParam, mx, my);
		Mouse::feed( MouseAction::ACTION_LEFT, 1, mx, my);
		Multitouch::feed(1, 1, mx, my, 0);
		break;
	}
	case WM_LBUTTONUP: {
		int mx, my;
		getReportedMousePos(hWnd, lParam, mx, my);
		Mouse::feed( MouseAction::ACTION_LEFT, 0, mx, my);
		Multitouch::feed(1, 0, mx, my, 0);
		break;
	}
	case WM_RBUTTONDOWN: {
		int mx, my;
		getReportedMousePos(hWnd, lParam, mx, my);
		Mouse::feed( MouseAction::ACTION_RIGHT, 1, mx, my);
		break;
	}
	case WM_RBUTTONUP: {
		int mx, my;
		getReportedMousePos(hWnd, lParam, mx, my);
		Mouse::feed( MouseAction::ACTION_RIGHT, 0, mx, my);
		break;
	}
	case WM_MOUSEMOVE: {
		if (g_cursorCaptured) {
			// Mouse look: report the movement relative to the window center and
			// put the cursor back there. The "recenter" move itself is ignored.
			int cx, cy;
			getClientCenter(hWnd, cx, cy);
			const int dx = GET_X_LPARAM(lParam) - cx;
			const int dy = GET_Y_LPARAM(lParam) - cy;
			if (dx != 0 || dy != 0) {
				Mouse::feed( MouseAction::ACTION_MOVE, 0, cx, cy, dx, dy);
				centerCursor(hWnd);
			}
			return 0;
		}
		Mouse::feed( MouseAction::ACTION_MOVE, 0, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
		Multitouch::feed(0, 0, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 0);
		break;
	}
	case WM_ACTIVATE: {
		// Release the cursor when the window loses the focus (Alt+Tab etc.)
		g_windowActive = (LOWORD(wParam) != WA_INACTIVE);
		applyCursorCapture();
		return DefWindowProc(hWnd, uMsg, wParam, lParam);
	}
	case WM_SETCURSOR: {
		if (g_cursorCaptured && LOWORD(lParam) == HTCLIENT) {
			SetCursor(NULL);
			return TRUE;
		}
		return DefWindowProc(hWnd, uMsg, wParam, lParam);
	}
	default:
		if (uMsg == WM_NCDESTROY) g_running = false;
		else {
			if (uMsg == WM_SIZE) {
				if (g_app) g_app->setSize( GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) );
			}
			if ((uMsg == WM_SIZE || uMsg == WM_MOVE) && g_cursorCaptured) {
				clipCursorToWindow(hWnd);
				centerCursor(hWnd);
			}
		}
		retval = DefWindowProc (hWnd, uMsg, wParam, lParam);
		break;
	}
	return retval;
}

void platform(HWND *result, int width, int height) {
	WNDCLASS wc;
	RECT wRect;
	HWND hwnd;
	HINSTANCE hInstance;

	wRect.left = 0L;
	wRect.right = (long)width;
	wRect.top = 0L;
	wRect.bottom = (long)height;

	hInstance = GetModuleHandle(NULL);

	wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
	wc.lpfnWndProc = (WNDPROC)windowProc;
	wc.cbClsExtra = 0;
	wc.cbWndExtra = 0;
	wc.hInstance = hInstance;
	// data/icon/icon.png (big) and data/icon/icon_small.png (small); generated icon as fallback
	const int bigSize = GetSystemMetrics(SM_CXICON), smallSize = GetSystemMetrics(SM_CXSMICON);
	HICON gameIcon = loadIconFromPng("icon.png", bigSize);
	HICON gameIconSmall = loadIconFromPng("icon_small.png", smallSize);
	if (!gameIcon) gameIcon = loadIconFromPng("icon_small.png", bigSize);
	if (!gameIconSmall) gameIconSmall = loadIconFromPng("icon.png", smallSize);
	if (!gameIcon) gameIcon = createGameIcon();
	if (!gameIconSmall) gameIconSmall = gameIcon;
	wc.hIcon = gameIcon ? gameIcon : LoadIcon(NULL, IDI_WINLOGO);
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = NULL;
	wc.lpszMenuName = NULL;
	wc.lpszClassName = "OGLES";

	RegisterClass(&wc);

	AdjustWindowRectEx(&wRect, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW | WS_EX_WINDOWEDGE);

	hwnd = CreateWindowEx(WS_EX_APPWINDOW | WS_EX_WINDOWEDGE, "OGLES", "Minecraft", WS_OVERLAPPEDWINDOW | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, wRect.right-wRect.left, wRect.bottom-wRect.top, NULL, NULL, hInstance, NULL);
	*result = hwnd;
	g_hwnd = hwnd;
	if (gameIcon) {
		SendMessage(hwnd, WM_SETICON, ICON_BIG, (LPARAM)gameIcon);
		SendMessage(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)gameIconSmall);
		// the console window (this is a console application) gets the icon too
		HWND con = GetConsoleWindow();
		if (con) {
			SendMessage(con, WM_SETICON, ICON_BIG, (LPARAM)gameIcon);
			SendMessage(con, WM_SETICON, ICON_SMALL, (LPARAM)gameIconSmall);
		}
	}
}

/** Thread that reads input data via UDP network datagrams
    and fills Mouse and Keyboard structures accordingly.
	@note: The bound local net address is unfortunately
	       hard coded right now (to prevent wrong Interface) */
void inputNetworkThread(void* userdata)
{
	// set up an UDP socket for listening
	WSADATA wsaData;
	if (WSAStartup(0x101, &wsaData)) {
		printf("Couldn't initialize winsock\n");
		return;
	}

	SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s == INVALID_SOCKET) {
		printf("Couldn't create socket\n");
		return;
	}
	
	sockaddr_in addr;
	addr.sin_family = AF_INET;
	addr.sin_port = htons(9991);
	addr.sin_addr.s_addr = inet_addr("192.168.0.119");

	if (bind(s, (sockaddr*)&addr, sizeof(addr))) {
		printf("Couldn't bind socket to port 9991\n");
		return;
	}
	
	sockaddr fromAddr;
	int fromAddrLen = sizeof(fromAddr);

	char buf[1500];
	int* iptrBuf = (int*)buf;

	printf("input-server listening...\n");

	while (1) {
		int read = recvfrom(s, buf, 1500, 0, &fromAddr, &fromAddrLen);
		if (read < 0)
		{
			printf("recvfrom failed with code: %d\n", WSAGetLastError());
			return;
		}
		// Keyboard
		if (read == 2) {
			Keyboard::feed((unsigned char) buf[0], (int)buf[1]);
		}
		// Mouse
		else if (read == 16) {
			Mouse::feed(iptrBuf[0], iptrBuf[1], iptrBuf[2], iptrBuf[2]);
		}
	}
}

// Installed layout: if a "data" folder lies next to the exe, run from the exe folder so that
// assets, options.txt, worlds and screenshots all live in the one install folder.
static void platformSetupWorkingDirectory() {
	char path[MAX_PATH];
	DWORD len = GetModuleFileNameA(NULL, path, MAX_PATH);
	if (len == 0 || len >= MAX_PATH) return;
	while (len > 0 && path[len - 1] != '\\' && path[len - 1] != '/') --len;
	path[len] = 0;
	std::string dir(path);
	FILE* f = fopen((dir + "data\\images\\terrain.png").c_str(), "rb");
	if (f) { fclose(f); SetCurrentDirectoryA(dir.c_str()); }
}

int main(void) {
	platformSetupWorkingDirectory();
	AppContext appContext;
	MSG sMessage;

#ifndef STANDALONE_SERVER

	EGLint aEGLAttributes[] = {
		EGL_RED_SIZE,		8,
		EGL_GREEN_SIZE,		8,
		EGL_BLUE_SIZE,		8,
		EGL_ALPHA_SIZE,		8,
		EGL_DEPTH_SIZE,		16,
		EGL_RENDERABLE_TYPE, EGL_OPENGL_ES_BIT,
		EGL_NONE
	};
	EGLint aEGLContextAttributes[] = {
		EGL_CONTEXT_CLIENT_VERSION, 1,
		EGL_NONE
	};

	EGLConfig m_eglConfig[1];
	EGLint nConfigs;

	HWND hwnd;
	g_running = true;

	// Platform init.
	appContext.platform = new AppPlatform_win32();
	platform(&hwnd, appContext.platform->getScreenWidth(), appContext.platform->getScreenHeight());
	ShowWindow(hwnd, SW_SHOW);
	SetForegroundWindow(hwnd);
	SetFocus(hwnd);

	// EGL init.
	appContext.display = eglGetDisplay(GetDC(hwnd));
	//m_eglDisplay = eglGetDisplay((EGLNativeDisplayType) EGL_DEFAULT_DISPLAY);

	eglInitialize(appContext.display, NULL, NULL);

	eglChooseConfig(appContext.display, aEGLAttributes, m_eglConfig, 1, &nConfigs);
	printf("EGLConfig = %p\n", m_eglConfig[0]);

	appContext.surface = eglCreateWindowSurface(appContext.display, m_eglConfig[0], (NativeWindowType)hwnd, 0);
	printf("EGLSurface = %p\n", appContext.surface);

	appContext.context = eglCreateContext(appContext.display, m_eglConfig[0], EGL_NO_CONTEXT, NULL);//aEGLContextAttributes);
	printf("EGLContext = %p\n", appContext.context);
	if (!appContext.context) {
		printf("EGL error: %d\n", eglGetError());
	}

	eglMakeCurrent(appContext.display, appContext.surface, appContext.surface, appContext.context);
	
	glInit();

#endif
	App* app = new MAIN_CLASS();

	g_app = app;
	((MAIN_CLASS*)g_app)->externalStoragePath = ".";
	((MAIN_CLASS*)g_app)->externalCacheStoragePath = ".";
	g_app->init(appContext);
	g_app->setSize(appContext.platform->getScreenWidth(), appContext.platform->getScreenHeight());

	//_beginthread(inputNetworkThread, 0, 0);
	
	// Main event loop
	while(g_running && !app->wantToQuit())
	{
		// Do Windows stuff:
		while (PeekMessage (&sMessage, NULL, 0, 0, PM_REMOVE) > 0) {
			if(sMessage.message == WM_QUIT) {
				g_running = false;
				break;
			}
			else {
				TranslateMessage(&sMessage);
				DispatchMessage(&sMessage);
			}
		}
		app->update();
		
		//Sleep(30);
	}

	// Give the cursor back before shutting down
	g_wantCursorCapture = false;
	applyCursorCapture();

	Sleep(50);
	delete app;
	Sleep(50);
	appContext.platform->finish();
	Sleep(50);
	delete appContext.platform;
	Sleep(50);
	//printf("_crtDumpMemoryLeaks: %d\n", _CrtDumpMemoryLeaks());
	
#ifndef STANDALONE_SERVER
	// Exit.
	eglMakeCurrent(appContext.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
	eglDestroyContext(appContext.display, appContext.context);
	eglDestroySurface(appContext.display, appContext.surface);
	eglTerminate(appContext.display);
#endif

	return 0;
}

#endif /*MAIN_WIN32_H__*/
