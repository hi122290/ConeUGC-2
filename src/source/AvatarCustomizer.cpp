// ---------------------------------------------------------------------------
// Avatar customiser
//
// A plain Win32 window hung off the "File" menu: a live OpenGL preview of the
// character on the left, and on the right a list of body parts plus a colour
// palette. Picking a colour applies it to the selected part straight away,
// both in the preview and on the character in the game.
// ---------------------------------------------------------------------------
#include <G3DAll.h>
#include "AvatarCustomizer.h"
#include "Application.h"
#include "Globals.h"
#include <commdlg.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

// ---- layout ---------------------------------------------------------------
const int PREVIEW_X = 12;
const int PREVIEW_Y = 12;
const int PREVIEW_W = 360;
const int PREVIEW_H = 360;

const int COL_X = 384;					// left edge of the control column
const int COL_W = 236;					// width of the control column
const int CLIENT_W = COL_X + COL_W + 12;	// 632
const int CLIENT_H = 400;

const int IDC_PARTLIST	= 1001;
const int IDC_MORE		= 1002;
const int IDC_RESET		= 1003;
const int IDC_CLOSE		= 1004;
const int IDC_SWATCH	= 1005;
const int IDC_INFO		= 1006;
const int IDC_PALETTE	= 1100;		// .. IDC_PALETTE + PALETTE_COUNT - 1

const int PALETTE_COLS = 8;
const int PALETTE_ROWS = 3;
const int PALETTE_COUNT = PALETTE_COLS * PALETTE_ROWS;
const int SWATCH_W = 27;
const int SWATCH_H = 24;
const int SWATCH_GAP = 2;

const unsigned char kPalette[PALETTE_COUNT][3] = {
	{   0,   0,   0 }, {  64,  64,  64 }, { 128, 128, 128 }, { 192, 192, 192 },
	{ 255, 255, 255 }, { 128,  64,   0 }, { 255, 128,   0 }, { 255, 255,   0 },
	{ 192,   0,   0 }, { 255,   0,   0 }, { 255, 128, 128 }, { 128,   0, 128 },
	{ 255,   0, 255 }, {   0, 128,   0 }, {   0, 200,   0 }, { 128, 255, 128 },
	{   0,   0, 128 }, {   0,   0, 255 }, { 128, 128, 255 }, {   0, 128, 128 },
	{   0, 255, 255 }, { 128,  64,  64 }, {  64,   0,   0 }, { 255, 192, 128 }
};

const char* kPartNames[CHARACTER_PART_COUNT] = {
	"Head", "Torso", "Left Arm", "Right Arm", "Left Leg", "Right Leg"
};

const char* kWindowClass  = "ConeUGC2AvatarWindow";
const char* kPreviewClass = "ConeUGC2AvatarPreview";

// ---- state ----------------------------------------------------------------
HWND s_wnd		= NULL;
HWND s_preview	= NULL;
HWND s_list		= NULL;
HWND s_info		= NULL;
HWND s_swatch	= NULL;

HDC		s_dc	= NULL;
HGLRC	s_rc	= NULL;

bool	s_dragging	= false;
int		s_lastX		= 0;
int		s_lastY		= 0;
float	s_yaw		= 35.0F;
float	s_pitch		= -8.0F;
int		s_selected	= 0;
bool	s_classesRegistered = false;

LRESULT CALLBACK PreviewProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

// ---- helpers --------------------------------------------------------------
void selectedColor(float& r, float& g, float& b)
{
	r = g = b = 1.0F;
	if(g_usableApp != NULL)
		g_usableApp->getCharacterPartColor(s_selected, r, g, b);
}

void updateInfo()
{
	if(s_info == NULL)
		return;
	float r, g, b;
	selectedColor(r, g, b);
	char text[256];
	snprintf(text, sizeof(text), "Coloring: %s\nRGB: %d, %d, %d",
		kPartNames[s_selected],
		(int)(r * 255.0F + 0.5F), (int)(g * 255.0F + 0.5F), (int)(b * 255.0F + 0.5F));
	SetWindowText(s_info, text);
	if(s_swatch != NULL)
		InvalidateRect(s_swatch, NULL, TRUE);
}

void applyColor(unsigned char r, unsigned char g, unsigned char b)
{
	if(g_usableApp == NULL)
		return;
	g_usableApp->setCharacterPartColor(s_selected, r / 255.0F, g / 255.0F, b / 255.0F);
	updateInfo();
	if(s_preview != NULL)
		InvalidateRect(s_preview, NULL, FALSE);
}

void paintSwatch(DRAWITEMSTRUCT* dis, COLORREF colour)
{
	HBRUSH brush = CreateSolidBrush(colour);
	FillRect(dis->hDC, &dis->rcItem, brush);
	DeleteObject(brush);

	HPEN pen = CreatePen(PS_SOLID, 1, RGB(0, 0, 0));
	HGDIOBJ oldPen = SelectObject(dis->hDC, pen);
	HGDIOBJ oldBrush = SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
	Rectangle(dis->hDC, dis->rcItem.left, dis->rcItem.top,
		dis->rcItem.right, dis->rcItem.bottom);
	SelectObject(dis->hDC, oldPen);
	SelectObject(dis->hDC, oldBrush);
	DeleteObject(pen);

	if(dis->itemState & ODS_FOCUS)
	{
		RECT focus = dis->rcItem;
		InflateRect(&focus, -2, -2);
		DrawFocusRect(dis->hDC, &focus);
	}
}

// ---- the 3D preview -------------------------------------------------------
bool previewCreateContext(HWND hwnd)
{
	s_dc = GetDC(hwnd);
	if(s_dc == NULL)
		return false;

	PIXELFORMATDESCRIPTOR pfd;
	memset(&pfd, 0, sizeof(pfd));
	pfd.nSize = sizeof(pfd);
	pfd.nVersion = 1;
	pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
	pfd.iPixelType = PFD_TYPE_RGBA;
	pfd.cColorBits = 24;
	pfd.cDepthBits = 24;
	pfd.iLayerType = PFD_MAIN_PLANE;

	int format = ChoosePixelFormat(s_dc, &pfd);
	if(format == 0 || !SetPixelFormat(s_dc, format, &pfd))
	{
		ReleaseDC(hwnd, s_dc);
		s_dc = NULL;
		return false;
	}

	s_rc = wglCreateContext(s_dc);
	if(s_rc == NULL)
	{
		ReleaseDC(hwnd, s_dc);
		s_dc = NULL;
		return false;
	}

	// The game already has a context current on this thread - remember it so
	// it can be put back when we are done.
	HGLRC prevRc = wglGetCurrentContext();
	HDC prevDc = wglGetCurrentDC();
	wglMakeCurrent(s_dc, s_rc);

	glClearColor(0.70F, 0.73F, 0.78F, 1.0F);
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_CULL_FACE);
	glEnable(GL_LIGHTING);
	glEnable(GL_LIGHT0);
	glEnable(GL_COLOR_MATERIAL);
	glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
	glShadeModel(GL_SMOOTH);

	wglMakeCurrent(prevDc, prevRc);
	return true;
}

void previewRender(HWND hwnd)
{
	if(s_dc == NULL && !previewCreateContext(hwnd))
		return;
	if(s_rc == NULL)
		return;

	RECT rc;
	GetClientRect(hwnd, &rc);
	int w = rc.right - rc.left;
	int h = rc.bottom - rc.top;
	if(w <= 0 || h <= 0)
		return;

	HGLRC prevRc = wglGetCurrentContext();
	HDC prevDc = wglGetCurrentDC();
	if(!wglMakeCurrent(s_dc, s_rc))
		return;

	glViewport(0, 0, w, h);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	const double nearPlane = 0.1;
	const double farPlane = 200.0;
	const double top = nearPlane * tan(22.5 * 3.14159265358979323846 / 180.0);
	const double aspect = (double)w / (double)h;
	glFrustum(-top * aspect, top * aspect, -top, top, nearPlane, farPlane);

	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();

	// Light is fixed relative to the viewer, so the model stays readable
	// while it spins.
	const float lightPos[4]   = { 0.35F, 0.90F, 0.55F, 0.0F };
	const float diffuse[4]    = { 1.00F, 1.00F, 1.00F, 1.0F };
	const float ambient[4]    = { 0.45F, 0.45F, 0.48F, 1.0F };
	const float noSpecular[4] = { 0.00F, 0.00F, 0.00F, 1.0F };
	glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
	glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
	glLightfv(GL_LIGHT0, GL_AMBIENT, ambient);
	glLightfv(GL_LIGHT0, GL_SPECULAR, noSpecular);

	glTranslatef(0.0F, 0.0F, -10.0F);
	glRotatef(s_pitch, 1.0F, 0.0F, 0.0F);
	glRotatef(s_yaw, 0.0F, 1.0F, 0.0F);
	glTranslatef(0.0F, -2.25F, 0.0F);	// the mesh is 4.5 tall, feet at y = 0

	if(g_usableApp != NULL)
		g_usableApp->drawCharacterPartsImmediate();

	SwapBuffers(s_dc);

	wglMakeCurrent(prevDc, prevRc);
}

// ---- window procedures ----------------------------------------------------
LRESULT CALLBACK PreviewProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	switch(msg)
	{
	case WM_PAINT:
		{
			PAINTSTRUCT ps;
			BeginPaint(hwnd, &ps);
			previewRender(hwnd);
			EndPaint(hwnd, &ps);
			return 0;
		}
	case WM_TIMER:
		if(!s_dragging)
		{
			s_yaw += 1.0F;
			InvalidateRect(hwnd, NULL, FALSE);
		}
		return 0;
	case WM_LBUTTONDOWN:
		s_dragging = true;
		s_lastX = (short)LOWORD(lp);
		s_lastY = (short)HIWORD(lp);
		SetCapture(hwnd);
		return 0;
	case WM_MOUSEMOVE:
		if(s_dragging && (wp & MK_LBUTTON))
		{
			int x = (short)LOWORD(lp);
			int y = (short)HIWORD(lp);
			s_yaw += (x - s_lastX) * 0.5F;
			s_pitch += (y - s_lastY) * 0.4F;
			if(s_pitch > 80.0F)  s_pitch = 80.0F;
			if(s_pitch < -80.0F) s_pitch = -80.0F;
			s_lastX = x;
			s_lastY = y;
			InvalidateRect(hwnd, NULL, FALSE);
		}
		return 0;
	case WM_LBUTTONUP:
		s_dragging = false;
		if(GetCapture() == hwnd)
			ReleaseCapture();
		return 0;
	case WM_ERASEBKGND:
		return 1;	// cleared by the GL draw
	case WM_DESTROY:
		KillTimer(hwnd, 1);
		if(s_rc != NULL)
		{
			HGLRC dying = s_rc;
			HGLRC prevRc = wglGetCurrentContext();
			HDC prevDc = wglGetCurrentDC();
			if(prevRc == dying)
				wglMakeCurrent(NULL, NULL);
			wglDeleteContext(dying);
			s_rc = NULL;
			if(prevRc != NULL && prevRc != dying && prevDc != NULL)
				wglMakeCurrent(prevDc, prevRc);
		}
		if(s_dc != NULL)
		{
			ReleaseDC(hwnd, s_dc);
			s_dc = NULL;
		}
		return 0;
	}
	return DefWindowProc(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	switch(msg)
	{
	case WM_CREATE:
		{
			HINSTANCE inst = ((CREATESTRUCT*)lp)->hInstance;

			CreateWindowEx(0, "STATIC", "Part to color:",
				WS_CHILD | WS_VISIBLE,
				COL_X, 12, COL_W, 16, hwnd, NULL, inst, NULL);

			s_list = CreateWindowEx(WS_EX_CLIENTEDGE, "LISTBOX", "",
				WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP |
				LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
				COL_X, 30, COL_W, 108, hwnd,
				(HMENU)(INT_PTR)IDC_PARTLIST, inst, NULL);
			for(int i = 0; i < CHARACTER_PART_COUNT; ++i)
				SendMessage(s_list, LB_ADDSTRING, 0, (LPARAM)kPartNames[i]);
			SendMessage(s_list, LB_SETCURSEL, 0, 0);

			CreateWindowEx(0, "STATIC", "Palette:",
				WS_CHILD | WS_VISIBLE,
				COL_X, 146, COL_W, 16, hwnd, NULL, inst, NULL);

			for(int i = 0; i < PALETTE_COUNT; ++i)
			{
				int x = COL_X + (i % PALETTE_COLS) * (SWATCH_W + SWATCH_GAP);
				int y = 164 + (i / PALETTE_COLS) * (SWATCH_H + SWATCH_GAP);
				CreateWindowEx(0, "BUTTON", "",
					WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
					x, y, SWATCH_W, SWATCH_H, hwnd,
					(HMENU)(INT_PTR)(IDC_PALETTE + i), inst, NULL);
			}

			CreateWindowEx(0, "BUTTON", "More Colors...",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP,
				COL_X, 248, 112, 26, hwnd,
				(HMENU)(INT_PTR)IDC_MORE, inst, NULL);
			CreateWindowEx(0, "BUTTON", "Reset Defaults",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP,
				COL_X + 124, 248, 112, 26, hwnd,
				(HMENU)(INT_PTR)IDC_RESET, inst, NULL);

			s_info = CreateWindowEx(0, "STATIC", "",
				WS_CHILD | WS_VISIBLE | SS_LEFT,
				COL_X, 284, COL_W, 42, hwnd,
				(HMENU)(INT_PTR)IDC_INFO, inst, NULL);

			s_swatch = CreateWindowEx(0, "BUTTON", "",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
				COL_X, 332, 48, 30, hwnd,
				(HMENU)(INT_PTR)IDC_SWATCH, inst, NULL);

			CreateWindowEx(0, "BUTTON", "Close",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
				COL_X + 124, 332, 112, 30, hwnd,
				(HMENU)(INT_PTR)IDC_CLOSE, inst, NULL);

			s_preview = CreateWindowEx(0, kPreviewClass, "",
				WS_CHILD | WS_VISIBLE | WS_TABSTOP,
				PREVIEW_X, PREVIEW_Y, PREVIEW_W, PREVIEW_H,
				hwnd, NULL, inst, NULL);
			SetTimer(s_preview, 1, 33, NULL);

			CreateWindowEx(0, "STATIC", "Drag the preview to rotate the character.",
				WS_CHILD | WS_VISIBLE,
				PREVIEW_X, PREVIEW_Y + PREVIEW_H + 8, PREVIEW_W, 16,
				hwnd, NULL, inst, NULL);

			updateInfo();
			return 0;
		}
	case WM_COMMAND:
		{
			int id = LOWORD(wp);
			int code = HIWORD(wp);

			if(id == IDC_PARTLIST && code == LBN_SELCHANGE)
			{
				int sel = (int)SendMessage(s_list, LB_GETCURSEL, 0, 0);
				if(sel >= 0 && sel < CHARACTER_PART_COUNT)
				{
					s_selected = sel;
					updateInfo();
					if(s_preview != NULL)
						InvalidateRect(s_preview, NULL, FALSE);
				}
				return 0;
			}
			if(id >= IDC_PALETTE && id < IDC_PALETTE + PALETTE_COUNT)
			{
				int i = id - IDC_PALETTE;
				applyColor(kPalette[i][0], kPalette[i][1], kPalette[i][2]);
				return 0;
			}
			if(id == IDC_MORE)
			{
				float r, g, b;
				selectedColor(r, g, b);
				COLORREF custom[16];
				memcpy(custom, g_acrCustClr, sizeof(custom));
				CHOOSECOLOR cc;
				memset(&cc, 0, sizeof(cc));
				cc.lStructSize = sizeof(cc);
				cc.hwndOwner = hwnd;
				cc.lpCustColors = custom;
				cc.rgbResult = RGB((int)(r * 255.0F + 0.5F),
					(int)(g * 255.0F + 0.5F), (int)(b * 255.0F + 0.5F));
				cc.Flags = CC_FULLOPEN | CC_RGBINIT;
				if(ChooseColor(&cc))
				{
					memcpy(g_acrCustClr, custom, sizeof(custom));
					applyColor(GetRValue(cc.rgbResult),
						GetGValue(cc.rgbResult), GetBValue(cc.rgbResult));
				}
				return 0;
			}
			if(id == IDC_RESET)
			{
				if(g_usableApp != NULL)
					g_usableApp->resetCharacterPartColors();
				updateInfo();
				if(s_preview != NULL)
					InvalidateRect(s_preview, NULL, FALSE);
				return 0;
			}
			if(id == IDC_CLOSE)
			{
				DestroyWindow(hwnd);
				return 0;
			}
			return 0;
		}
	case WM_DRAWITEM:
		{
			DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lp;
			if(dis->CtlType != ODT_BUTTON)
				return FALSE;

			COLORREF colour = RGB(255, 255, 255);
			if(dis->CtlID >= IDC_PALETTE && dis->CtlID < IDC_PALETTE + PALETTE_COUNT)
			{
				int i = dis->CtlID - IDC_PALETTE;
				colour = RGB(kPalette[i][0], kPalette[i][1], kPalette[i][2]);
			}
			else if(dis->CtlID == IDC_SWATCH)
			{
				float r, g, b;
				selectedColor(r, g, b);
				colour = RGB((int)(r * 255.0F + 0.5F),
					(int)(g * 255.0F + 0.5F), (int)(b * 255.0F + 0.5F));
			}
			paintSwatch(dis, colour);
			return TRUE;
		}
	case WM_CLOSE:
		DestroyWindow(hwnd);
		return 0;
	case WM_DESTROY:
		s_wnd = NULL;
		s_preview = NULL;
		s_list = NULL;
		s_info = NULL;
		s_swatch = NULL;
		return 0;
	}
	return DefWindowProc(hwnd, msg, wp, lp);
}

void registerClasses(HINSTANCE inst)
{
	if(s_classesRegistered)
		return;
	s_classesRegistered = true;

	WNDCLASSEX wc;
	memset(&wc, 0, sizeof(wc));
	wc.cbSize = sizeof(wc);
	wc.style = CS_DBLCLKS;
	wc.lpfnWndProc = MainProc;
	wc.hInstance = inst;
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
	wc.lpszClassName = kWindowClass;
	RegisterClassEx(&wc);

	memset(&wc, 0, sizeof(wc));
	wc.cbSize = sizeof(wc);
	wc.style = CS_OWNDC | CS_DBLCLKS;
	wc.lpfnWndProc = PreviewProc;
	wc.hInstance = inst;
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = NULL;
	wc.lpszClassName = kPreviewClass;
	RegisterClassEx(&wc);
}

}	// namespace

void ShowAvatarCustomizer(HWND owner)
{
	HINSTANCE inst = GetModuleHandle(NULL);
	registerClasses(inst);

	if(s_wnd != NULL && IsWindow(s_wnd))
	{
		SetForegroundWindow(s_wnd);
		return;
	}

	DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	RECT rc;
	rc.left = 0;
	rc.top = 0;
	rc.right = CLIENT_W;
	rc.bottom = CLIENT_H;
	AdjustWindowRectEx(&rc, style, FALSE, 0);
	int width = rc.right - rc.left;
	int height = rc.bottom - rc.top;

	int x = CW_USEDEFAULT;
	int y = CW_USEDEFAULT;
	if(owner != NULL && IsWindow(owner))
	{
		RECT ownerRect;
		GetWindowRect(owner, &ownerRect);
		x = ownerRect.left + ((ownerRect.right - ownerRect.left) - width) / 2;
		y = ownerRect.top + ((ownerRect.bottom - ownerRect.top) - height) / 2;
	}

	s_wnd = CreateWindowEx(0, kWindowClass, "Avatar Customizer",
		style, x, y, width, height, owner, NULL, inst, NULL);
	if(s_wnd == NULL)
		return;

	ShowWindow(s_wnd, SW_SHOW);
	UpdateWindow(s_wnd);
	SetForegroundWindow(s_wnd);
}
