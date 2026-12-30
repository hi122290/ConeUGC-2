#pragma once
#include <G3DAll.h>
#include "PropertyWindow.h"
#include "DataModelV2/TextButtonInstance.h"
#include "DataModelV2/ImageButtonInstance.h"
#include "CameraController.h"
#include "IEBrowser.h"
#include "Mouse.h"
#include "Tool/Tool.h"
#include <vector>

class TextButtonInstance;
class ImageButtonInstance;
class PartInstance;
class CameraController;

// One triangle corner of the character mesh (vertex + normal index).
struct CharacterCorner
{
	int		v;
	int		n;
};

// The character model is split into these colourable parts.
enum CharacterPart
{
	CHARACTER_HEAD = 0,
	CHARACTER_TORSO,
	CHARACTER_ARM_LEFT,
	CHARACTER_ARM_RIGHT,
	CHARACTER_LEG_LEFT,
	CHARACTER_LEG_RIGHT,
	CHARACTER_PART_COUNT
};

class Application { // : public GApp {
	public:
		Application(HWND parentWindow);
		void Boop();
		virtual			~Application() {}
		virtual void	exitApplication();
		virtual void	onInit();
		virtual void	onLogic();
		virtual void	onNetwork();
		virtual void	onSimulation(RealTime rdt, SimTime sdt, SimTime idt);
		virtual void	onGraphics(RenderDevice* rd);
		virtual void	onUserInput(UserInput* ui);
		virtual void	onCleanup();
		void			clearInstances();
		void			navigateToolbox(std::string);
		PartInstance*	makePart();
		void			drawButtons(RenderDevice* rd);
		void			drawOutline(Vector3 from, Vector3 to, RenderDevice* rd, LightingParameters lighting, Vector3 size, Vector3 pos, CoordinateFrame c);
		void		deleteInstance();
		void		run();
		void		QuitApp();
		void		resizeWithParent(HWND parentWindow);
		void		onCreate(HWND parentWindow);
		void		onKeyPressed(int key);
		void		onKeyUp(int key);
		void		onMouseLeftPressed(HWND hwnd,int x, int y);
		void		onMouseLeftUp(RenderDevice* renderDevice, int x, int y);
		void		onMouseRightPressed(int x, int y);
		void		onMouseRightUp(int x, int y);
		void		onMouseMoved(int x, int y);
		void		onMouseWheel(int x, int y, short delta);
		void		setFocus(bool isFocused);
		int			getMode();
		void		unSetMode();

		CameraController	cameraController;
		UserInput*			userInput;
		PropertyWindow*		_propWindow;
		void				generateShadowMap(const CoordinateFrame& lightViewMatrix) const;
		RenderDevice*		getRenderDevice();
		void				selectInstance(Instance* selectedInstance,PropertyWindow* propWindow);
		void				setMode(int mode);
		void				resize3DView(int w, int h);		
		void				createCharacter();
		void				removeCharacter();
		void				updateCharacter(SimTime sdt);
		void				moveCharacter(float dt);
		bool				loadCharacterModel();
		void				renderCharacter(RenderDevice* rd);
		void				drawCharacterPartsImmediate();
		void				setCharacterPartColor(int part, float r, float g, float b);
		void				getCharacterPartColor(int part, float& r, float& g, float& b) const;
		void				resetCharacterPartColors();
		bool				isCharacterActive() const;
		void				updateCharacterCamera();

		// Online places (OnlineGame.cpp)
		bool				isOnline() const;
		std::string			exportMap();
		bool				importMap(const std::string& map);
		bool				onlineJoin(const std::string& id, const std::string& title, const std::string& map, const std::string& name);
		void				onlineLeave();
		void				onlineFrame(float dt);
		void				renderRemotePlayers(RenderDevice* rd);
		void				renderNameTags(RenderDevice* rd);

		Tool * tool;
		void changeTool(Tool *);
		Mouse mouse;
		bool		viewportHasFocus();
	private:
		bool				mouseMoveState;
		RenderDevice*		renderDevice;
		//void				initGUI();
		HWND				_hWndMain;
		bool				quit;
		bool				mouseOnScreen;
		bool				rightButtonHolding;
		void				main();
		GWindow*			_window;
		HWND				_hwndToolbox;
		HWND				_buttonTest;
		HWND				_hwndRenderer;
		DataModelInstance*	_dataModel;
		G3D::TextureRef		shadowMap;
		std::string			_title;
		CoordinateFrame	characterCameraStart;
		Vector3			characterPosition;
		Vector3			characterVelocity;
		Vector3			characterSpawn;
		bool			characterGrounded;
		float			characterFacing;
		float			characterCameraYaw;
		float			characterCameraPitch;
		bool			characterKeyForward;
		bool			characterKeyBackward;
		bool			characterKeyLeft;
		bool			characterKeyRight;
		bool			characterMouseLocked;
		bool			characterMouseIgnoreMove;
		POINT			characterMouseLockCenter;
		bool			ensureCharacterGeometry();
		void			buildCharacterDisplayList();
		void			loadCharacterColors();
		void			saveCharacterColors();
		unsigned int	characterDisplayList;
		bool			characterGeoLoaded;
		std::vector<Vector3>					characterGeoVertices;
		std::vector<Vector3>					characterGeoNormals;
		std::vector< std::vector<CharacterCorner> >	characterGeoFaces;
		std::vector<int>						characterGeoFaceParts;
		float			characterGeoScale;
		float			characterGeoCenterX;
		float			characterGeoCenterZ;
		float			characterGeoMinY;
		float			characterPartColors[CHARACTER_PART_COUNT][3];
		bool			characterActive;
		bool				_dragging;
		int					_mode;
		GAppSettings		_settings;
		double lightProjX, lightProjY, lightProjNear, lightProjFar;
		IEBrowser*		webBrowser;
	protected:
		Stopwatch           m_graphicsWatch;
		Stopwatch           m_logicWatch;
		Stopwatch           m_networkWatch;
		Stopwatch           m_userInputWatch;
		Stopwatch           m_simulationWatch;
		Stopwatch           m_waitWatch;
};
