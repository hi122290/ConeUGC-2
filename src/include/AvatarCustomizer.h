#pragma once
#ifndef AVATAR_CUSTOMIZER_H
#define AVATAR_CUSTOMIZER_H

#include <windows.h>

// Opens (or brings to the front) the avatar customisation window: a live 3D
// preview of the character next to a colour palette, used to colour the head,
// torso, arms and legs. Safe to call repeatedly - only one copy is ever open.
void ShowAvatarCustomizer(HWND owner);

#endif
