#pragma once
// The "Places" window and the chat window. No G3D in here.
#include <windows.h>
#include <string>

void ShowPlacesWindow(HWND owner);
void ShowChatWindow(HWND owner, const std::string& placeTitle);
void CloseChatWindow();
void FocusChat();
void AddChatLine(const std::string& utf8);
void SetChatCount(int players);

// Implemented by the game (OnlineGame.cpp).
bool GameIsOnline();
bool GameIsTesting();	// Play button pressed in Hangout
std::string GameExportMap();
bool GameJoin(const std::string& id, const std::string& title, const std::string& map, const std::string& name);
void GameLeave();
void GameSendChat(const std::string& utf8);
