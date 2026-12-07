// Gunsmith3D - the player's own textures: pictures in user/textures, for gun parts and map blocks.
#pragma once
#include "raylib.h"
#include <string>
#include <vector>

void scanUserTextures();                              // find the pictures in user/textures (and make them map materials)
const std::vector<std::string>& userTextureFiles();   // file names, sorted
Texture2D userTexture(const std::string& file);
// (0.9.30) a part's surface worn by rust and grime (wear 0..1), its colour (and picture, if any) baked in; draw it with
// WEAR_TINT. kind: wearKind() of its material. Made once per look and kept.
Texture2D wornTexture(const std::string& picture, Color base, int kind, double wear, const std::string& seed);
extern const Color WEAR_TINT;
// (0.10.13) a finish's height picture (white = the top, black = the deepest) for relief and parallax depth; relief = how
// deep the whole range is as a share of one picture's width (at the Relief slider's middle); texel = 1 / its width.
// The game's own finishes have a drawn height; any other picture's is worked out from its brightness.
struct HeightTex { Texture2D tex{}; float relief = 0, texel = 0; };
HeightTex heightTexture(const std::string& picture);
HeightTex wornHeight(const std::string& picture, Color base, int kind, double wear, const std::string& seed);   // with wornTexture's look       // loaded once; a checkerboard if the file is missing or unreadable
// The game's own textures (real gun finishes), always there: saved in blueprints as "builtin:<id>"; userTexture loads them.
struct BuiltinTexture { std::string file, name; double scale; std::string group; };   // file: "builtin:<id>"; scale: a natural repeat (mm); group: Metal, Wood, Polymer, Rubber
const std::vector<BuiltinTexture>& builtinTextures();
std::string textureName(const std::string& file);      // what to call it in the game: its name, or the file name
bool isImageFile(const std::string& path);
std::string importTexture(const std::string& path);   // copy a picture into user/textures; returns its file name, "" on failure
void handleDroppedFiles();                            // pictures dropped on the window are imported
bool pickImageFile(std::string& out);                 // the system's open-file box (Windows; Linux: zenity or kdialog); false if cancelled or not available
void openTexturesFolder();
void installCrashHandler();                           // a crash leaves a report in the Crashes folder (Windows and Linux)
void openFolder(const std::string& path);
void openWebPage(const std::string& url);              // (0.10.15) in the player's browser (url already percent-encoded)                // in the system's file browser
