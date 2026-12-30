#include <G3DAll.h>
#include <initguid.h>
#include <iomanip>
#include "resource.h"
#include "DataModelV2/Instance.h"
#include "DataModelV2/PartInstance.h"
#include "DataModelV2/TextButtonInstance.h"
#include "DataModelV2/ImageButtonInstance.h"
#include "DataModelV2/DataModelInstance.h"
#include "DataModelV2/GuiRootInstance.h"
#include "DataModelV2/SoundService.h"
#include "XplicitNgine/XplicitNgine.h"
#include "CameraController.h"
#include "AudioPlayer.h"
#include "Globals.h"
#include "Application.h"
#include "win32Defines.h"
#include "WindowFunctions.h"
#include <limits.h>
#include <math.h>
#include <mshtml.h>
#include <exdisp.h>
#include <vector>
#include <string>
#include "ax.h"
#include <cguid.h>
#include "PropertyWindow.h"
#include <commctrl.h>
#include "StringFunctions.h"
#include <fstream>
#include <sstream>

#include "Listener/GUDButtonListener.h"
#include "Listener/ModeSelectionListener.h"
#include "Listener/DeleteListener.h"
#include "Listener/CameraButtonListener.h"
#include "Listener/RotateButtonListener.h"
#include "Faces.h"
#define LEGACY_LOAD_G3DFUN_LEVEL

static bool mouseMovedBeginMotion = false;
static POINT oldGlobalMouse;
Vector2 oldMouse = Vector2(0,0);
float moveRate = 0.5;
float wasPropShown = 0;

void Application::clearInstances()
{
	removeCharacter();
	delete _dataModel;
}

PartInstance* Application::makePart()
{
	PartInstance* part = new PartInstance();
	return part;
}

void Application::setFocus(bool focus)
{
	if(_propWindow != NULL)
		if(focus)
		{
			//ShowWindow(_propWindow->_hwndProp, SW_SHOW);
			SetWindowPos(_propWindow->_hwndProp, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		}
		else 
		{
			SetWindowPos(_propWindow->_hwndProp, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		}
}

// Default avatar colours: red torso, black legs, dark grey arms and head.
static const float kDefaultCharacterPartColors[CHARACTER_PART_COUNT][3] = {
	{0.25F, 0.25F, 0.25F},	// head		 - dark grey
	{1.00F, 0.00F, 0.00F},	// torso		 - red
	{0.25F, 0.25F, 0.25F},	// left arm	 - dark grey
	{0.25F, 0.25F, 0.25F},	// right arm	 - dark grey
	{0.00F, 0.00F, 0.00F},	// left leg	 - black
	{0.00F, 0.00F, 0.00F}	// right leg	 - black
};

static float clamp01(float v)
{
	if(v < 0.0F) return 0.0F;
	if(v > 1.0F) return 1.0F;
	return v;
}

static std::string characterColorFile()
{
	const char* tempPath = getenv("temp");
	return std::string(tempPath ? tempPath : ".") + "/" + g_appName + "/avatar_colors.txt";
}

Application::Application(HWND parentWindow) : _propWindow(NULL),
	characterPosition(Vector3(0,0.0F,0)), characterVelocity(Vector3(0,0,0)),
	characterSpawn(Vector3(0,0.6F,0)), characterGrounded(false), characterFacing(0),
	characterCameraYaw(0), characterCameraPitch(0.38F),
	characterKeyForward(false), characterKeyBackward(false),
	characterKeyLeft(false), characterKeyRight(false),
	characterMouseLocked(false), characterMouseIgnoreMove(false),
	characterDisplayList(0), characterGeoLoaded(false),
	characterGeoScale(1.0F), characterGeoCenterX(0.0F),
	characterGeoCenterZ(0.0F), characterGeoMinY(0.0F),
	characterActive(false) { //: GApp(settings,window) {

	std::string tempPath = ((std::string)getenv("temp")) + "/"+g_appName;
	CreateDirectory(tempPath.c_str(), NULL);

	for(int part = 0; part < CHARACTER_PART_COUNT; ++part)
		for(int c = 0; c < 3; ++c)
			characterPartColors[part][c] = kDefaultCharacterPartColors[part][c];
	loadCharacterColors();
	
	_hWndMain = parentWindow;

	HMODULE hThisInstance = GetModuleHandle(NULL);

	_hwndToolbox = CreateWindowEx(
		WS_EX_ACCEPTFILES,
		"AX",
		"{8856F961-340A-11D0-A96B-00C04FD705A2}",
		WS_CHILD | WS_VISIBLE,
		0,
		560,
		800,
		60,
		_hWndMain, // parent
		NULL, // menu
		hThisInstance,
		NULL
	);
	
	_hwndRenderer = CreateWindowEx(
		WS_EX_ACCEPTFILES,
		"G3DWindow",
		"3D",
		WS_CHILD,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		1,
		1,
		_hWndMain, // parent
		NULL, // menu
		hThisInstance,
		NULL
	);
	_settings.window.resizable = true;
	_settings.writeLicenseFile = false;
	_settings.logFilename = tempPath + "/g3dlog.txt";
	_settings.window.center = true; 
	
	// Needs to be enabled if "B3DCCService" (still need to finalize that name)
	//_settings.window.fsaaSamples = 8;

	Win32Window* window = Win32Window::create(_settings.window,_hwndRenderer);
	ShowWindow(_hwndRenderer, SW_SHOW);
	ShowWindow(_hWndMain, SW_SHOW);
	
	quit=false;
	rightButtonHolding=false;
	mouseOnScreen=false;
	// GApp replacement
	renderDevice = new RenderDevice();
	if (window != NULL) {
	renderDevice->init(window, NULL);
	}
	else
	{
		MessageBox(NULL,"Window not found!","Error",MB_OK | MB_ICONSTOP);
		return;
	}

	AudioPlayer::init();

    _window = renderDevice->window();
    _window->makeCurrent();
	
	SetWindowLongPtr(_hWndMain,GWL_USERDATA,(LONG)this);
	SetWindowLongPtr(_hwndRenderer,GWL_USERDATA,(LONG)this);
	_propWindow = new PropertyWindow(0, 0, 200, 640, hThisInstance);
	webBrowser = new IEBrowser(_hwndToolbox);
	
	SetProp(_hwndToolbox,"Browser",(HANDLE)webBrowser);
	//navigateToolbox("http://androdome.com/res/ClientToolbox.php");
	navigateToolbox(GetFileInPath("/content/page/surface.html"));
	//navigateToolbox(GetFileInPath("/content/page/controller.html"));

}

bool Application::viewportHasFocus()
{
	return GetActiveWindow() == this->_hWndMain;
}

void Application::navigateToolbox(std::string path)
{
	int len = path.size() + 1;
	wchar_t * nstr = new wchar_t[len];
	MultiByteToWideChar(0, 0, path.c_str(), len, nstr, len);
	webBrowser->navigateSyncURL(nstr);
	delete[] nstr;
}

void Application::deleteInstance()
{
	if(_dataModel->getSelectionService()->getSelection().size() > 0)
	{
		std::vector<Instance *> selection = _dataModel->getSelectionService()->getSelection();
		std::vector<Instance *> toDelete;
		for(size_t i = 0; i < selection.size(); i++) {
			if(selection[i]->canDelete) {
				toDelete.push_back(selection[i]);
			}
		}
		if(toDelete.size() > 0)
		{
			AudioPlayer::playSound(GetFileInPath("/content/sounds/pageturn.wav"));
			for(size_t i = 0; i < toDelete.size(); i++) {
				Instance* selectedInstance = toDelete[i];
				_dataModel->getSelectionService()->removeSelected(selectedInstance);
				selectedInstance->setParent(NULL);
				delete selectedInstance;
				selectedInstance = NULL;
			}
		}
	}
	if(_dataModel->getSelectionService()->getSelection().size() == 0)
		_dataModel->getSelectionService()->addSelected(_dataModel);
}


void Application::onInit()  {
	removeCharacter();
	tool = new Tool();
    // Called before Application::run() beings
	cameraController.setFrame(Vector3(0,2,10));
	_dataModel = new DataModelInstance();
	_dataModel->setParent(NULL);
	_dataModel->setName("ConeUGC 2");
	_dataModel->font = g_fntdominant;
	g_dataModel = _dataModel;

#ifdef LEGACY_LOAD_G3DFUN_LEVEL
	// Anchored this baseplate for XplicitNgine tests
	PartInstance* test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3(0.2F,0.3F,1);
	test->setSize(Vector3(64,1,64));
	test->setPosition(Vector3(0,0,0));
	test->setCFrame(test->getCFrame() * Matrix3::fromEulerAnglesXYZ(0,toRadians(0),toRadians(0)));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);
	test->setAnchored(true);

	test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3(.5F,1,.5F);
	test->setSize(Vector3(4,1,2));
	test->setPosition(Vector3(-10,1,0));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);

	test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3(.5F,1,.5F);
	test->setSize(Vector3(4,1,2));
	test->setPosition(Vector3(10,1,0));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);

	test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3::gray();
	test->setSize(Vector3(4,1,2));
	test->setPosition(Vector3(7,2,0));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);

	test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3::gray();
	test->setSize(Vector3(4,1,2));
	test->setPosition(Vector3(-7,2,0));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);

	test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3::gray();
	test->setSize(Vector3(4,1,2));
	test->setPosition(Vector3(4,3,0));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);

	test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3::gray();
	test->setSize(Vector3(4,1,2));
	test->setPosition(Vector3(-5,3,0));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);

	test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3::gray();
	test->setSize(Vector3(4,1,2));
	test->setPosition(Vector3(1,4,0));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);

	test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3::gray();
	test->setSize(Vector3(4,1,2));
	test->setPosition(Vector3(-3,4,0));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);

	test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3::gray();
	test->setSize(Vector3(4,1,2));
	test->setPosition(Vector3(-2,5,0));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);
	
	test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3::gray();
	test->setSize(Vector3(4,1,2));
	test->setPosition(Vector3(0,6,0));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);

	test = makePart();
	test->setParent(_dataModel->getWorkspace());
	test->color = Color3::gray();
	test->setSize(Vector3(4,1,2));
	test->setPosition(Vector3(2,7,0));
	test->setSurface(TOP, Enum::SurfaceType::Bumps);
#else
	_dataModel->debugGetOpen();
#endif
	
	_dataModel->getSelectionService()->clearSelection();
	_dataModel->getSelectionService()->addSelected(_dataModel);
}

void Application::onCleanup() {
    clearInstances();
}

void Application::onLogic() {
	
}

void Application::onNetwork() {
	// Poll net messages here
}

void Application::onSimulation(RealTime rdt, SimTime sdt, SimTime idt) {
	if(_dataModel->isRunning())
	{
		LevelInstance* Level = _dataModel->getLevel();
		Level->Step(sdt);
		if(_dataModel->isRunning() && !characterActive)
			createCharacter();
		if(!_dataModel->isRunning() && characterActive)
			removeCharacter();

		// XplicitNgine Start
		std::vector<PartInstance *> toDelete;
		for(size_t i = 0; i < _dataModel->getWorkspace()->partObjects.size(); i++)
		{
			PartInstance* partInstance = _dataModel->getWorkspace()->partObjects[i];
			if(partInstance->isCharacterPart)
				continue;
			if(partInstance->getPosition().y < -255)
			{
				toDelete.push_back(partInstance);
			}
			else 
				_dataModel->getEngine()->createBody(partInstance);
		}
		while(toDelete.size() > 0)
		{
			PartInstance * p = toDelete.back();
			toDelete.pop_back();
			if(g_dataModel->getSelectionService()->isSelected(p))
				g_dataModel->getSelectionService()->removeSelected(p);
			p->setParent(NULL);
			delete p;
		}
		for(int i = 0; i < 4; i++)
		{
			_dataModel->getEngine()->step(0.03F);
		}
		if(_dataModel->isRunning())
			updateCharacter(sdt);
		onLogic();
		
	}
	else if(characterActive)
		removeCharacter();

	_dataModel->getGuiRoot()->update();

	if(_dataModel->name != _title)
	{
		_title = _dataModel->name;
		std::string text = "Game \"" + _title + "\"";
		SetWindowText(_hWndMain, text.c_str());
		
	}

	cameraController.update(this);

}

// ---- splitting the mesh into colourable parts -------------------------------
// The OBJ is a single object with a single material, so head / torso / arms /
// legs are worked out from where each triangle sits. All of these values are
// in the OBJ's own space (0 .. 1.69 tall, +/- 0.30 wide).
static const float CHARACTER_HEAD_Y = 1.3015F;
static const float CHARACTER_ARM_X  = 0.17F;
static const float CHARACTER_LEG_Y  = 0.71F;

static int classifyCharacterFace(const std::vector<CharacterCorner>& face,
	const std::vector<Vector3>& verts)
{
	if(face.empty())
		return CHARACTER_TORSO;

	float cx = 0.0F;
	float cy = 0.0F;
	for(size_t i = 0; i < face.size(); ++i)
	{
		const Vector3& v = verts[face[i].v];
		cx += v.x;
		cy += v.y;
	}
	cx /= (float)face.size();
	cy /= (float)face.size();

	if(cy >= CHARACTER_HEAD_Y)
		return CHARACTER_HEAD;

	bool allArm = true;
	for(size_t i = 0; i < face.size(); ++i)
	{
		if(fabsf(verts[face[i].v].x) < CHARACTER_ARM_X)
		{
			allArm = false;
			break;
		}
	}
	if(allArm)
		return (cx < 0.0F) ? CHARACTER_ARM_LEFT : CHARACTER_ARM_RIGHT;
	if(cy < CHARACTER_LEG_Y)
		return (cx < 0.0F) ? CHARACTER_LEG_LEFT : CHARACTER_LEG_RIGHT;
	return CHARACTER_TORSO;
}

// Loads the OBJ once and works out which part every triangle belongs to.
bool Application::ensureCharacterGeometry()
{
	if(characterGeoLoaded)
		return !characterGeoVertices.empty() && !characterGeoFaces.empty();

	characterGeoLoaded = true;

	std::vector<Vector3> rawVertices;

	std::ifstream file(GetFileInPath("/content/models/character/White-star-team_unarmed.obj").c_str());
	if(!file)
		return false;

	std::string line;
	while(std::getline(file, line))
	{
		std::istringstream input(line);
		std::string type;
		input >> type;
		if(type == "v")
		{
			float x, y, z;
			if(input >> x >> y >> z)
				rawVertices.push_back(Vector3(x, y, z));
		}
		else if(type == "vn")
		{
			float x, y, z;
			if(input >> x >> y >> z)
				characterGeoNormals.push_back(Vector3(x, y, z));
		}
		else if(type == "f")
		{
			// Texture coordinates are deliberately dropped: the player no
			// longer wears a texture, every face is painted with its part colour.
			std::vector<CharacterCorner> face;
			std::string token;
			while(input >> token)
			{
				CharacterCorner corner;
				corner.v = -1;
				corner.n = -1;
				std::istringstream cornerStream(token);
				std::string field;
				if(getline(cornerStream, field, '/') && !field.empty())
				{
					corner.v = atoi(field.c_str());
					if(corner.v < 0) corner.v = (int)rawVertices.size() + corner.v;
					else corner.v--;
				}
				getline(cornerStream, field, '/');	// texcoord, unused
				getline(cornerStream, field, '/');
				if(!field.empty())
				{
					corner.n = atoi(field.c_str());
					if(corner.n < 0) corner.n = (int)characterGeoNormals.size() + corner.n;
					else corner.n--;
				}
				if(corner.v >= 0 && corner.v < (int)rawVertices.size())
					face.push_back(corner);
			}
			if(face.size() >= 3)
				characterGeoFaces.push_back(face);
		}
	}
	file.close();

	if(rawVertices.empty() || characterGeoFaces.empty())
	{
		characterGeoVertices.clear();
		characterGeoFaces.clear();
		return false;
	}

	float minX = rawVertices[0].x, maxX = rawVertices[0].x;
	float minY = rawVertices[0].y, maxY = rawVertices[0].y;
	float minZ = rawVertices[0].z, maxZ = rawVertices[0].z;
	for(size_t i = 1; i < rawVertices.size(); ++i)
	{
		minX = fminf(minX, rawVertices[i].x); maxX = fmaxf(maxX, rawVertices[i].x);
		minY = fminf(minY, rawVertices[i].y); maxY = fmaxf(maxY, rawVertices[i].y);
		minZ = fminf(minZ, rawVertices[i].z); maxZ = fmaxf(maxZ, rawVertices[i].z);
	}
	characterGeoCenterX = (minX + maxX) * 0.5F;
	characterGeoCenterZ = (minZ + maxZ) * 0.5F;
	characterGeoMinY = minY;
	float modelHeight = maxY - minY;
	characterGeoScale = modelHeight > 0 ? 4.5F / modelHeight : 1.0F;

	characterGeoVertices.swap(rawVertices);

	// Work out which part of the body every triangle belongs to.
	characterGeoFaceParts.clear();
	characterGeoFaceParts.reserve(characterGeoFaces.size());
	for(size_t i = 0; i < characterGeoFaces.size(); ++i)
		characterGeoFaceParts.push_back(
			classifyCharacterFace(characterGeoFaces[i], characterGeoVertices));

	return true;
}

// Rebuilds the renderable display list from the loaded mesh + current colours.
// Called whenever the mesh is first needed or a part colour changes.
void Application::buildCharacterDisplayList()
{
	if(characterDisplayList != 0)
	{
		glDeleteLists(characterDisplayList, 1);
		characterDisplayList = 0;
	}
	if(characterGeoFaces.empty())
		return;

	characterDisplayList = glGenLists(1);
	glNewList(characterDisplayList, GL_COMPILE);
	drawCharacterPartsImmediate();
	glEndList();
}

// Draws the character with flat per-part colours. Uses immediate mode so it
// works in any OpenGL context (the in-game display list and the avatar
// customiser's 3D preview both go through here).
void Application::drawCharacterPartsImmediate()
{
	if(characterGeoVertices.empty() || characterGeoFaces.empty())
		return;

	glBegin(GL_TRIANGLES);
	for(size_t i = 0; i < characterGeoFaces.size(); ++i)
	{
		const std::vector<CharacterCorner>& face = characterGeoFaces[i];
		int part = (i < characterGeoFaceParts.size()) ? characterGeoFaceParts[i] : CHARACTER_TORSO;
		const float* colour = characterPartColors[part];
		glColor3f(colour[0], colour[1], colour[2]);

		// Fall back to a flat normal for corners without one in the file.
		Vector3 faceNormal(0.0F, 1.0F, 0.0F);
		if(face.size() >= 3 &&
		   face[0].n >= 0 && face[0].n < (int)characterGeoNormals.size())
		{
			faceNormal = characterGeoNormals[face[0].n];
		}
		else if(face.size() >= 3)
		{
			const Vector3& a = characterGeoVertices[face[0].v];
			const Vector3& b = characterGeoVertices[face[1].v];
			const Vector3& c = characterGeoVertices[face[2].v];
			Vector3 normal = (b - a).cross(c - a);
			if(normal.magnitude() > 0.0F)
				faceNormal = normal.unit();
		}

		for(size_t j = 1; j + 1 < face.size(); ++j)
		{
			const CharacterCorner corner[3] = { face[0], face[j], face[j + 1] };
			for(int k = 0; k < 3; ++k)
			{
				const Vector3& n = (corner[k].n >= 0 && corner[k].n < (int)characterGeoNormals.size())
					? characterGeoNormals[corner[k].n] : faceNormal;
				glNormal3f(n.x, n.y, n.z);

				const Vector3& v = characterGeoVertices[corner[k].v];
				glVertex3f((v.x - characterGeoCenterX) * characterGeoScale,
					(v.y - characterGeoMinY) * characterGeoScale,
					(v.z - characterGeoCenterZ) * characterGeoScale);
			}
		}
	}
	glEnd();
}

bool Application::loadCharacterModel()
{
	if(!ensureCharacterGeometry())
	{
		_dataModel->getGuiRoot()->setDebugMessage("Character OBJ not found.", System::time());
		characterDisplayList = 0;
		return false;
	}
	buildCharacterDisplayList();
	return characterDisplayList != 0;
}

void Application::setCharacterPartColor(int part, float r, float g, float b)
{
	if(part < 0 || part >= CHARACTER_PART_COUNT)
		return;
	characterPartColors[part][0] = clamp01(r);
	characterPartColors[part][1] = clamp01(g);
	characterPartColors[part][2] = clamp01(b);
	if(characterDisplayList != 0)
		buildCharacterDisplayList();
	saveCharacterColors();
}

void Application::getCharacterPartColor(int part, float& r, float& g, float& b) const
{
	if(part < 0 || part >= CHARACTER_PART_COUNT)
	{
		r = g = b = 1.0F;
		return;
	}
	r = characterPartColors[part][0];
	g = characterPartColors[part][1];
	b = characterPartColors[part][2];
}

void Application::resetCharacterPartColors()
{
	for(int part = 0; part < CHARACTER_PART_COUNT; ++part)
		for(int c = 0; c < 3; ++c)
			characterPartColors[part][c] = kDefaultCharacterPartColors[part][c];
	if(characterDisplayList != 0)
		buildCharacterDisplayList();
	saveCharacterColors();
}

void Application::loadCharacterColors()
{
	std::ifstream in(characterColorFile().c_str());
	if(!in)
		return;
	for(int part = 0; part < CHARACTER_PART_COUNT; ++part)
	{
		float r, g, b;
		if(!(in >> r >> g >> b))
			break;
		characterPartColors[part][0] = clamp01(r);
		characterPartColors[part][1] = clamp01(g);
		characterPartColors[part][2] = clamp01(b);
	}
}

void Application::saveCharacterColors()
{
	std::ofstream out(characterColorFile().c_str());
	if(!out)
		return;
	for(int part = 0; part < CHARACTER_PART_COUNT; ++part)
		out << characterPartColors[part][0] << " "
		    << characterPartColors[part][1] << " "
		    << characterPartColors[part][2] << "\n";
}

void Application::renderCharacter(RenderDevice* rd)
{
	if(!characterActive || characterDisplayList == 0)
		return;
	// The player texture is gone - every face carries its own flat part colour.
	glDisable(GL_TEXTURE_2D);
	glEnable(GL_CULL_FACE);
	glDisable(GL_BLEND);

	// The scene is lit, so the colour has to reach the material rather than
	// just the vertices.
	GLboolean wasColorMaterial = glIsEnabled(GL_COLOR_MATERIAL);
	glEnable(GL_COLOR_MATERIAL);
	glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
	glColor4f(1.0F, 1.0F, 1.0F, 1.0F);

	rd->pushState();
	rd->setObjectToWorldMatrix(CoordinateFrame(
		Matrix3::fromEulerAnglesXYZ(0, characterFacing, 0), characterPosition));
	glCallList(characterDisplayList);

	// Hand material control back before the state is restored, so the scene
	// material ends up where the renderer expects it.
	if(!wasColorMaterial)
		glDisable(GL_COLOR_MATERIAL);
	glColor4f(1.0F, 1.0F, 1.0F, 1.0F);
	rd->popState();

	glDisable(GL_TEXTURE_2D);
}

void Application::createCharacter()
{
	characterCameraStart = cameraController.getCamera()->getCoordinateFrame();
	// Clear of the stair blocks near the origin.
	characterSpawn = Vector3(0, 0.6F, 16);
	characterPosition = characterSpawn;
	characterVelocity = Vector3(0, 0, 0);
	characterGrounded = false;
	characterFacing = 0;
	characterCameraYaw = 0;
	characterCameraPitch = 0.38F;
	characterKeyForward = false;
	characterKeyBackward = false;
	characterKeyLeft = false;
	characterKeyRight = false;
	characterActive = true;
	loadCharacterModel();
	_dataModel->getGuiRoot()->setDebugMessage("WASD moves, Shift runs, Space jumps.", System::time());
	updateCharacterCamera();
	updateCharacter(0);
}

void Application::removeCharacter()
{
	if(characterActive)
		cameraController.setFrame(characterCameraStart);
	if(characterDisplayList != 0)
		glDeleteLists(characterDisplayList, 1);
	characterDisplayList = 0;
	characterActive = false;
	characterGrounded = false;
	characterVelocity = Vector3(0, 0, 0);
	characterMouseLocked = false;
	characterMouseIgnoreMove = false;
	characterKeyForward = false;
	characterKeyBackward = false;
	characterKeyLeft = false;
	characterKeyRight = false;
}

namespace {
	// Character collider (world units). Feet are at characterPosition.
	const float CHARACTER_HALF_WIDTH = 1.0F;
	const float CHARACTER_HEIGHT     = 4.5F;
	const float CHARACTER_STEP_HEIGHT = 1.05F;
	const float CHARACTER_SKIN       = 0.001F;

	// World-space AABB of a part. Works for rotated parts too.
	void partWorldBounds(PartInstance* part, Vector3& lo, Vector3& hi)
	{
		Vector3 center = part->getPosition();
		Vector3 half = part->getSize() * 0.5F;
		Matrix3 rotation = part->getCFrame().rotation;
		Vector3 extent(
			fabsf(rotation[0][0]) * half.x + fabsf(rotation[0][1]) * half.y + fabsf(rotation[0][2]) * half.z,
			fabsf(rotation[1][0]) * half.x + fabsf(rotation[1][1]) * half.y + fabsf(rotation[1][2]) * half.z,
			fabsf(rotation[2][0]) * half.x + fabsf(rotation[2][1]) * half.y + fabsf(rotation[2][2]) * half.z);
		lo = center - extent;
		hi = center + extent;
	}

	bool boundsOverlap(const Vector3& alo, const Vector3& ahi, const Vector3& blo, const Vector3& bhi)
	{
		return (alo.x < bhi.x) && (ahi.x > blo.x) &&
		       (alo.y < bhi.y) && (ahi.y > blo.y) &&
		       (alo.z < bhi.z) && (ahi.z > blo.z);
	}

	// Overlap ignoring height (footprint on the ground plane).
	bool footprintOverlap(const Vector3& alo, const Vector3& ahi, const Vector3& blo, const Vector3& bhi)
	{
		return (alo.x < bhi.x) && (ahi.x > blo.x) &&
		       (alo.z < bhi.z) && (ahi.z > blo.z);
	}

	void characterBounds(const Vector3& feet, Vector3& lo, Vector3& hi)
	{
		lo = Vector3(feet.x - CHARACTER_HALF_WIDTH, feet.y,       feet.z - CHARACTER_HALF_WIDTH);
		hi = Vector3(feet.x + CHARACTER_HALF_WIDTH, feet.y + CHARACTER_HEIGHT, feet.z + CHARACTER_HALF_WIDTH);
	}
}

void Application::updateCharacter(SimTime sdt)
{
	if(!characterActive)
		return;

	float dt = (float)sdt;
	if(dt <= 0.0F)
	{
		updateCharacterCamera();
		return;
	}
	if(dt > 0.05F)
		dt = 0.05F;

	// -------------------------------------------------------------------
	// Tuning
	// -------------------------------------------------------------------
	const float walkSpeed         = 8.0F;   // units / second
	const float sprintSpeed       = 13.0F;
	const float groundAcceleration = 60.0F; // how fast you reach top speed
	const float groundDeceleration = 50.0F; // how fast you slide to a stop
	const float airAcceleration   = 15.0F;  // limited control in the air
	const float airDeceleration   = 3.0F;   // momentum keeps you drifting
	const float gravity           = 32.0F;
	const float jumpSpeed         = 13.0F;
	const float maxFallSpeed      = -60.0F;

	// -------------------------------------------------------------------
	// 1) Read input
	// -------------------------------------------------------------------
	float inForward = 0.0F;
	float inRight = 0.0F;
	bool hasFocus = viewportHasFocus();
	if(hasFocus)
	{
		if(characterKeyForward)  inForward += 1.0F;
		if(characterKeyBackward) inForward -= 1.0F;
		if(characterKeyLeft)     inRight   -= 1.0F;
		if(characterKeyRight)    inRight   += 1.0F;
	}
	float inputLength = sqrtf(inForward * inForward + inRight * inRight);
	if(inputLength > 1.0F)
	{
		// Diagonals are not faster than straight movement.
		inForward /= inputLength;
		inRight /= inputLength;
	}
	bool pressingMoveKeys = inputLength > 0.01F;
	bool sprinting = hasFocus && (GetHoldKeyState(VK_SHIFT) != 0);
	bool wantsJump = hasFocus && (GetHoldKeyState(VK_SPACE) != 0);

	// -------------------------------------------------------------------
	// 2) Velocity we are aiming for right now.
	//    WASD is relative to the camera yaw: W walks away from the camera,
	//    S walks back towards it, A/D strafe. Only the yaw is used, so
	//    looking up or down never changes your direction or speed, and
	//    turning the camera on its own never moves you.
	// -------------------------------------------------------------------
	float speed = sprinting ? sprintSpeed : walkSpeed;
	Vector3 cameraForward(-sinf(characterCameraYaw), 0.0F, -cosf(characterCameraYaw));
	Vector3 cameraRight(cosf(characterCameraYaw), 0.0F, -sinf(characterCameraYaw));
	Vector3 desiredVelocity = (cameraForward * inForward + cameraRight * inRight) * speed;

	// -------------------------------------------------------------------
	// 3) Accelerate / friction. You never snap instantly to a speed:
	//    you build momentum, slide when you let go, and keep some of it
	//    in the air.
	// -------------------------------------------------------------------
	Vector3 horizontal(characterVelocity.x, 0.0F, characterVelocity.z);
	float rate;
	if(pressingMoveKeys)
		rate = characterGrounded ? groundAcceleration : airAcceleration;
	else
		rate = characterGrounded ? groundDeceleration : airDeceleration;

	Vector3 delta = desiredVelocity - horizontal;
	float deltaLength = delta.magnitude();
	float maxDelta = rate * dt;
	if(deltaLength > maxDelta && deltaLength > 0.0F)
		delta = delta * (maxDelta / deltaLength);
	horizontal = horizontal + delta;
	characterVelocity.x = horizontal.x;
	characterVelocity.z = horizontal.z;

	// -------------------------------------------------------------------
	// 4) Jump and gravity
	// -------------------------------------------------------------------
	if(characterGrounded && characterVelocity.y <= 0.0F)
	{
		if(wantsJump)
		{
			characterVelocity.y = jumpSpeed;
			characterGrounded = false;
		}
		else
		{
			characterVelocity.y = 0.0F;
		}
	}
	characterVelocity.y -= gravity * dt;
	if(characterVelocity.y < maxFallSpeed)
		characterVelocity.y = maxFallSpeed;

	// -------------------------------------------------------------------
	// 5) Move through the world and collide with it
	// -------------------------------------------------------------------
	moveCharacter(dt);

	// -------------------------------------------------------------------
	// 6) Safety: fell into the void or wandered off the map
	// -------------------------------------------------------------------
	if(characterPosition.y < -60.0F ||
	   fabsf(characterPosition.x) > 45.0F || fabsf(characterPosition.z) > 45.0F)
	{
		characterPosition = characterSpawn;
		characterVelocity = Vector3(0, 0, 0);
		characterGrounded = false;
	}

	// -------------------------------------------------------------------
	// 7) The model turns smoothly toward the direction of travel
	// -------------------------------------------------------------------
	float flatSpeedSquared = characterVelocity.x * characterVelocity.x +
	                         characterVelocity.z * characterVelocity.z;
	if(flatSpeedSquared > 0.25F)
	{
		const float PI = 3.14159265358979F;
		float targetFacing = aTan2(-characterVelocity.x, -characterVelocity.z);
		float difference = targetFacing - characterFacing;
		while(difference > PI) difference -= 2.0F * PI;
		while(difference < -PI) difference += 2.0F * PI;
		float maxTurn = 10.0F * dt;
		if(difference > maxTurn) difference = maxTurn;
		if(difference < -maxTurn) difference = -maxTurn;
		characterFacing += difference;
	}

	// -------------------------------------------------------------------
	// 8) Camera follows the character
	// -------------------------------------------------------------------
	updateCharacterCamera();
}

// Integrates the character through the level with axis-separated collision:
// walls stop you, floors catch you, and small steps (stairs) are walked up.
void Application::moveCharacter(float dt)
{
	std::vector<PartInstance*>& parts = _dataModel->getWorkspace()->partObjects;

	std::vector<Vector3> boundsLo;
	std::vector<Vector3> boundsHi;
	boundsLo.reserve(parts.size());
	boundsHi.reserve(parts.size());
	for(size_t i = 0; i < parts.size(); ++i)
	{
		Vector3 lo, hi;
		partWorldBounds(parts[i], lo, hi);
		boundsLo.push_back(lo);
		boundsHi.push_back(hi);
	}

	Vector3 p = characterPosition;
	Vector3 lo, hi;

	// ---- horizontal: X axis ----
	float moveX = characterVelocity.x * dt;
	if(moveX != 0.0F)
	{
		p.x += moveX;
		for(size_t i = 0; i < boundsLo.size(); ++i)
		{
			characterBounds(p, lo, hi);
			if(!boundsOverlap(lo, hi, boundsLo[i], boundsHi[i]))
				continue;

			float top = boundsHi[i].y;
			float rise = top - p.y;
			if(characterVelocity.y <= 0.0F && rise > 0.0F && rise <= CHARACTER_STEP_HEIGHT)
			{
				// Small enough to step onto (stairs, kerbs, ramps).
				Vector3 stepped = p;
				stepped.y = top + CHARACTER_SKIN;
				Vector3 stepLo, stepHi;
				characterBounds(stepped, stepLo, stepHi);
				bool blocked = false;
				for(size_t j = 0; j < boundsLo.size(); ++j)
				{
					if(j == i)
						continue;
					if(boundsOverlap(stepLo, stepHi, boundsLo[j], boundsHi[j]))
					{
						blocked = true;
						break;
					}
				}
				if(!blocked)
				{
					p = stepped;
					continue;
				}
			}

			// Solid wall: stop flush against it.
			if(moveX > 0.0F)
				p.x = boundsLo[i].x - CHARACTER_HALF_WIDTH - CHARACTER_SKIN;
			else
				p.x = boundsHi[i].x + CHARACTER_HALF_WIDTH + CHARACTER_SKIN;
			characterVelocity.x = 0.0F;
		}
	}

	// ---- horizontal: Z axis ----
	float moveZ = characterVelocity.z * dt;
	if(moveZ != 0.0F)
	{
		p.z += moveZ;
		for(size_t i = 0; i < boundsLo.size(); ++i)
		{
			characterBounds(p, lo, hi);
			if(!boundsOverlap(lo, hi, boundsLo[i], boundsHi[i]))
				continue;

			float top = boundsHi[i].y;
			float rise = top - p.y;
			if(characterVelocity.y <= 0.0F && rise > 0.0F && rise <= CHARACTER_STEP_HEIGHT)
			{
				Vector3 stepped = p;
				stepped.y = top + CHARACTER_SKIN;
				Vector3 stepLo, stepHi;
				characterBounds(stepped, stepLo, stepHi);
				bool blocked = false;
				for(size_t j = 0; j < boundsLo.size(); ++j)
				{
					if(j == i)
						continue;
					if(boundsOverlap(stepLo, stepHi, boundsLo[j], boundsHi[j]))
					{
						blocked = true;
						break;
					}
				}
				if(!blocked)
				{
					p = stepped;
					continue;
				}
			}

			if(moveZ > 0.0F)
				p.z = boundsLo[i].z - CHARACTER_HALF_WIDTH - CHARACTER_SKIN;
			else
				p.z = boundsHi[i].z + CHARACTER_HALF_WIDTH + CHARACTER_SKIN;
			characterVelocity.z = 0.0F;
		}
	}

	// ---- vertical: land on floors, bump into ceilings ----
	float prevY = p.y;
	p.y += characterVelocity.y * dt;
	float landTop = -1.0e30F;
	float headBottom = 1.0e30F;
	for(size_t i = 0; i < boundsLo.size(); ++i)
	{
		characterBounds(p, lo, hi);
		if(!boundsOverlap(lo, hi, boundsLo[i], boundsHi[i]))
			continue;

		float top = boundsHi[i].y;
		float bottom = boundsLo[i].y;
		if(characterVelocity.y <= 0.0F)
		{
			// Feet crossed the top of this part while moving down.
			if(prevY >= top - 0.02F && top > landTop)
				landTop = top;
		}
		else
		{
			// Head crossed the bottom of this part while moving up.
			if(prevY + CHARACTER_HEIGHT <= bottom + 0.02F && bottom < headBottom)
				headBottom = bottom;
		}
	}
	if(landTop > -1.0e29F)
	{
		p.y = landTop;
		characterVelocity.y = 0.0F;
	}
	else if(headBottom < 1.0e29F)
	{
		p.y = headBottom - CHARACTER_HEIGHT - CHARACTER_SKIN;
		characterVelocity.y = 0.0F;
	}

	// ---- ground check: what am I standing on? ----
	bool grounded = false;
	if(characterVelocity.y <= 0.0F)
	{
		characterBounds(p, lo, hi);
		float bestTop = -1.0e30F;
		bool found = false;
		for(size_t i = 0; i < boundsLo.size(); ++i)
		{
			if(!footprintOverlap(lo, hi, boundsLo[i], boundsHi[i]))
				continue;
			float top = boundsHi[i].y;
			float difference = top - p.y;
			// Standing on it, slightly sunk into it, or a step we can rise onto.
			if(difference <= CHARACTER_STEP_HEIGHT && difference >= -0.35F && top > bestTop)
			{
				bestTop = top;
				found = true;
			}
		}
		if(found)
		{
			p.y = bestTop;
			characterVelocity.y = 0.0F;
			grounded = true;
		}
	}

	// Escape hatch: if we ended up inside geometry anyway (spawned inside a
	// wall, a moving part landed on us), slide out through the shallowest face.
	characterBounds(p, lo, hi);
	for(size_t i = 0; i < boundsLo.size(); ++i)
	{
		if(!boundsOverlap(lo, hi, boundsLo[i], boundsHi[i]))
			continue;

		float pushRight  = boundsHi[i].x - lo.x;
		float pushLeft   = hi.x - boundsLo[i].x;
		float pushUp     = boundsHi[i].y - lo.y;
		float pushDown   = hi.y - boundsLo[i].y;
		float pushForward = boundsHi[i].z - lo.z;
		float pushBack   = hi.z - boundsLo[i].z;

		float best = pushRight;
		int axis = 0;
		if(pushLeft < best)     { best = pushLeft;     axis = 1; }
		if(pushUp < best)       { best = pushUp;       axis = 2; }
		if(pushDown < best)     { best = pushDown;     axis = 3; }
		if(pushForward < best)  { best = pushForward;  axis = 4; }
		if(pushBack < best)     { best = pushBack;     axis = 5; }

		if(axis == 0)      p.x += best;
		else if(axis == 1) p.x -= best;
		else if(axis == 2) p.y += best;
		else if(axis == 3) p.y -= best;
		else if(axis == 4) p.z += best;
		else               p.z -= best;

		if(axis == 2 || axis == 3)
			characterVelocity.y = 0.0F;
		else if(axis == 0 || axis == 1)
			characterVelocity.x = 0.0F;
		else
			characterVelocity.z = 0.0F;
		break; // one correction per frame is enough
	}

	// Safety floor: never fall forever in places with no geometry.
	if(!grounded && p.y < 0.0F)
	{
		p.y = 0.0F;
		characterVelocity.y = 0.0F;
		grounded = true;
	}

	characterGrounded = grounded;
	characterPosition = p;
}

bool Application::isCharacterActive() const
{
	return characterActive;
}

void Application::updateCharacterCamera()
{
	if(!characterActive)
		return;
	const float distance = 12.0F;
	const float targetHeight = 2.25F;
	Vector3 target = characterPosition + Vector3(0, targetHeight, 0);
	float horizontalDistance = distance * cosf(characterCameraPitch);
	float verticalDistance = distance * sinf(characterCameraPitch);
	Vector3 cameraPosition = target + Vector3(
		sinf(characterCameraYaw) * horizontalDistance,
		verticalDistance,
		cosf(characterCameraYaw) * horizontalDistance);
	CoordinateFrame cameraFrame;
	cameraFrame.translation = cameraPosition;
	cameraFrame.lookAt(target);
	cameraController.setFrame(cameraFrame);
}

void Application::onUserInput(UserInput* ui) {
	if(mouseMoveState)
	{
		mouseMoveState = false;
		tool->onMouseMoved(mouse);
	}

	if(GetHoldKeyState(VK_F8))
	{
		_dataModel->getGuiRoot()->setDebugMessage("FOV Set to 10", System::time());	
	}

	mouse.setMouseDown((GetKeyState(VK_LBUTTON) & 0x100) != 0);

	// Camera KB Handling
	if (GetKPBool(VK_OEM_COMMA)) //Left
		g_usableApp->cameraController.panLeft();
	else if (GetKPBool(VK_OEM_PERIOD)) // Right
		g_usableApp->cameraController.panRight();
	else if (GetKPBool(0x49)) // Zoom In (I)
		g_usableApp->cameraController.Zoom(1);
	else if (GetKPBool(0x4F)) // Zoom Out (O)
		g_usableApp->cameraController.Zoom(-1);
}

void Application::changeTool(Tool * newTool)
{
	tool->onDeselect(mouse);
	delete tool;
	if(newTool != NULL)
		tool = newTool;
	else
		tool = new Tool(); //Nulltool
	tool->onSelect(mouse);
	
}

void Application::setMode(int mode)
{
	_mode = mode;
}

void Application::unSetMode()
{
	_mode = NULL;
}

int Application::getMode()
{
	return _mode;
}

void Application::exitApplication()
{
}

void Application::onGraphics(RenderDevice* rd) {
	
	G3D::uint8 num = 0;
	POINT mousepos;
	mouseOnScreen = true;
	if (GetCursorPos(&mousepos))
	{
		POINT pointm = mousepos;
		if (ScreenToClient(_hWndMain, &mousepos))
		{
			if(_hwndRenderer != WindowFromPoint(pointm))
			{
				mouseOnScreen = false;
			}
			else
			{
				mouseOnScreen = true;
			}
			
		}
	}
	
	if(Globals::useMousePoint)
	{
		mousepos = Globals::mousepoint;
		ScreenToClient(_hWndMain, &mousepos);
	}
	
	renderDevice->setProjectionAndCameraMatrix(*cameraController.getCamera());
	
	// Moved a lot of code to lighting
	g_dataModel->getLighting()->update();
	renderCharacter(renderDevice);

	renderDevice->push2D();
		_dataModel->getGuiRoot()->renderGUI(renderDevice, m_graphicsWatch.FPS());
	renderDevice->pop2D();
}

void Application::onKeyPressed(int key)
{
	if(key == 'W') characterKeyForward = true;
	if(key == 'S') characterKeyBackward = true;
	if(key == 'A') characterKeyLeft = true;
	if(key == 'D') characterKeyRight = true;
	if(key==VK_DELETE)
	{
		deleteInstance();
	}
	if ((GetHoldKeyState(VK_LCONTROL) || GetHoldKeyState(VK_RCONTROL)) && key=='O')
	{
			_dataModel->getOpen();
	}
	tool->onKeyDown(key);
}
void Application::onKeyUp(int key)
{
	if(key == 'W') characterKeyForward = false;
	if(key == 'S') characterKeyBackward = false;
	if(key == 'A') characterKeyLeft = false;
	if(key == 'D') characterKeyRight = false;
	tool->onKeyUp(key);
}

void Application::onMouseLeftPressed(HWND hwnd,int x,int y)
{
	bool onGUI = _dataModel->getGuiRoot()->mouseInGUI(renderDevice, x, y);
	
	
	if(!onGUI)
	{
		tool->onButton1MouseDown(mouse);
	}
}

G3D::RenderDevice* Application::getRenderDevice()
{
	return renderDevice;
}

void Application::onMouseLeftUp(G3D::RenderDevice* renderDevice, int x, int y)
{
	_dataModel->getGuiRoot()->onMouseLeftUp(renderDevice, x, y);
	_dragging = false;
	tool->onButton1MouseUp(mouse);
}

void Application::onMouseRightPressed(int x,int y)
{
	tool->onButton2MouseDown(mouse);
	if(characterActive)
	{
		characterMouseLocked = true;
		characterMouseIgnoreMove = true;
		RECT clientRect;
		GetClientRect(_hwndRenderer, &clientRect);
		characterMouseLockCenter.x = (clientRect.left + clientRect.right) / 2;
		characterMouseLockCenter.y = (clientRect.top + clientRect.bottom) / 2;
		POINT screenPoint = characterMouseLockCenter;
		ClientToScreen(_hwndRenderer, &screenPoint);
		SetCursorPos(screenPoint.x, screenPoint.y);
		ShowCursor(FALSE);
	}
}
void Application::onMouseRightUp(int x,int y)
{
	tool->onButton2MouseUp(mouse);
	characterMouseLocked = false;
	ShowCursor(TRUE);
}
void Application::onMouseMoved(int x,int y)
{
	oldMouse = Vector2(mouse.x, mouse.y);
	mouse.oldx = mouse.x;
	mouse.oldy = mouse.y;
	mouse.x = x;
	mouse.y = y;
	mouseMoveState = true;
	if(characterActive && characterMouseLocked)
	{
		if(characterMouseIgnoreMove)
		{
			characterMouseIgnoreMove = false;
			return;
		}
		int dx = x - characterMouseLockCenter.x;
		int dy = y - characterMouseLockCenter.y;
		characterCameraYaw -= dx * 0.005F;
		characterCameraPitch += dy * 0.004F;
		if(characterCameraPitch < 0.12F) characterCameraPitch = 0.12F;
		if(characterCameraPitch > 1.25F) characterCameraPitch = 1.25F;
		updateCharacterCamera();
		POINT screenPoint = characterMouseLockCenter;
		ClientToScreen(_hwndRenderer, &screenPoint);
		SetCursorPos(screenPoint.x, screenPoint.y);
	}
}
void Application::onMouseWheel(int x,int y,short delta)
{
	if (mouseOnScreen==true)
	if (cameraController.onMouseWheel(x, y, delta))
	{
		_dataModel->getSoundService()->playSound(_dataModel->getSoundService()->findFirstChild("Step"));
	}
	tool->onMouseScroll(mouse);
}

void Application::run() {
	g_usableApp = this;
	UpdateWindow(_hWndMain);

    // Load objects here
	cameraSound = GetFileInPath("/content/sounds/SWITCH3.wav");
	clickSound = GetFileInPath("/content/sounds/switch.wav");
	dingSound = GetFileInPath("/content/sounds/electronicpingshort.wav");
	RealTime	now=0, lastTime=0;
	double		simTimeRate = 1.0f;
	float		fps=30.0f;

	RealTime	desiredFrameDuration=1.0/fps;
	onInit();
	RealTime    lastWaitTime=0;

	MSG			messages;

	resizeWithParent(_hWndMain);
	glEnable(GL_CULL_FACE);
	while (!quit)
	{
		
		lastTime = now;
		now = System::getTick();
		RealTime timeStep = now - lastTime;
		
		m_userInputWatch.tick();
			onUserInput(userInput);
		m_userInputWatch.tock();
		
		m_simulationWatch.tick();

			double rate = simTimeRate;    
			RealTime rdt = timeStep;
			SimTime  sdt = timeStep * rate;
			SimTime  idt = desiredFrameDuration * rate;
			
			onSimulation(rdt,sdt,idt);
		m_simulationWatch.tock();

		m_waitWatch.tick();
		{
			RealTime now = System::time();
			// Compute accumulated time
			System::sleep(max(0.0, desiredFrameDuration - (now - lastWaitTime)));
			lastWaitTime = System::time();
		}
		m_waitWatch.tock();

		m_graphicsWatch.tick();
			renderDevice->beginFrame();
				renderDevice->pushState();
					onGraphics(renderDevice);
				renderDevice->popState();
				//renderDebugInfo();
			renderDevice->endFrame();
			//debugText.clear();
		m_graphicsWatch.tock();

		while (PeekMessage (&messages, NULL, 0, 0,PM_REMOVE))
		{
			if (IsDialogMessage(_hWndMain, &messages) == 0)
			{
				TranslateMessage(&messages);
				DispatchMessage(&messages);
			}
		}
	}
	onCleanup();
}
void Application::resizeWithParent(HWND parentWindow)
{
	RECT rect;
	GetClientRect(parentWindow,&rect);
	SetWindowPos(_hwndRenderer,NULL,0,0,rect.right,rect.bottom-60,SWP_NOMOVE);
	SetWindowPos(_hwndToolbox,NULL,0,rect.bottom-60,rect.right,60,SWP_NOACTIVATE | SWP_SHOWWINDOW);
	GetClientRect(_hwndRenderer,&rect);
	int viewWidth=rect.right;
	int viewHeight=rect.bottom;
	renderDevice->notifyResize(viewWidth,viewHeight);
	Rect2D viewportRect = Rect2D::xywh(0,0,viewWidth,viewHeight);
	renderDevice->setViewport(viewportRect);

}

void Application::resize3DView(int w, int h)
{
	Rect2D newViewport = Rect2D::xywh(0, 0, w, h);
	renderDevice->notifyResize(w, h);
	renderDevice->setViewport(newViewport);
}

void Application::QuitApp()
{
	PostQuitMessage(0);
	quit=true;
}

void Application::onCreate(HWND parentWindow)
{
}
