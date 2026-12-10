<a id="english"></a>
**English** | [Русский](#russian)

# Day of Defeat client DLL

This document describes the structure of the Day of Defeat 1.3 client library (`client.dll` / `client.so`), how it
talks to the engine, and what differs from [hlsdk-portable](https://github.com/FWGS/hlsdk-portable), the SDK this
code base is built on. It is written for people who want to read, build or modify the client.

The client targets **Xash3D FWGS**. GoldSrc support is kept behind `GOLDSOURCE_SUPPORT` (x86 Windows/Linux/macOS only).

* [Layout](#layout)
* [Build options](#build-options)
* [Fixes of the bugs of the original game](#fixes-of-the-bugs-of-the-original-game)
* [How the engine talks to the client](#how-the-engine-talks-to-the-client)
* [User messages and console commands](#user-messages-and-console-commands)
* [Console variables](#console-variables)
* [Console commands of the client](#console-commands-of-the-client)
* [Mechanics that exist only in Day of Defeat](#mechanics-that-exist-only-in-day-of-defeat)
* [Weapon prediction](#weapon-prediction)
* [VGUI1 instead of VGUI2](#vgui1-instead-of-vgui2)
* [Extras and the main menu](#extras-and-the-main-menu)
* [Differences from hlsdk-portable](#differences-from-hlsdk-portable)

## Layout

| Path | What is there |
|------|---------------|
| `cl_dll/cdll_int.cpp` | The exported functions the engine looks up by name (`Initialize`, `HUD_*`). Owns `gEngfuncs`, `gHUD` and `g_pParticleMan`. |
| `cl_dll/hud.cpp`, `hud.h` | `CHud`, the owner of all HUD elements, the cvars and the user message hooks. |
| `cl_dll/dod_*.cpp`, `mortarhud.cpp`, `scope.cpp`, `weather.cpp`, `ParticleShooter.cpp`, `CClientEnvModel.cpp` | Day of Defeat HUD elements and systems, see below. |
| `cl_dll/ev_dod.cpp`, `ev_common.cpp` | Client side of the events: weapon fire effects, explosions, surface hits, blood, corpses, voices. |
| `cl_dll/dod/` | The glue that lets the server weapon code run inside the client (prediction). |
| `cl_dll/vgui/` | The viewport and all menus, written on freevgui (VGUI1). |
| `cl_dll/StudioModelRenderer.cpp`, `GameStudioModelRenderer.cpp` | Model rendering: bone cache, player animation, bipod and sandbag poses, env_model drawing. |
| `cl_dll/view.cpp`, `input.cpp`, `input_xash3d.cpp`, `in_camera.cpp` | View calculation, input and the third person camera. |
| `dlls/` | Headers shared with the server (`cbase.h`, `player.h`, `weapons.h`, ...), `dod_shared.cpp` (data tables) and `wpn_shared/` (one class per weapon). There is no server code. |
| `pm_shared/` | Player movement, shared with the server: `pm_shared.cpp` (the movement), `pm_math.cpp`, `pm_math.h` (the vector math of the whole client, it takes pointers to floats and a `Vector` converts to them) and `pm_debug.cpp`. It is C++, `vec3_t` is the `Vector` class there as everywhere else. |
| `particleman/` | The particle manager of the original game, compiled into the client. |
| `game_shared/` | Voice and a few helpers shared with the server. |
| `3rdparty/MiniUTL` | Submodule, strings, vectors and maps that the code uses instead of the STL (`CUtlString`, `CUtlVector`, `CUtlHashMap`); its sources are built into the client. |
| `3rdparty/mainui_cpp` | Submodule, the main menu (`menu.dll`) of Xash3D FWGS; a multiplayer-only game does not get the buttons of a singleplayer game. Built by CMake next to the client. |
| `3rdparty/dod13client-extras` | The extras of the game that are packed into `extras.pk3`: the pictures of the menu, the touch controls, `userconfig.d`, the graphs of the bots. |
| `3rdparty/yapb` | Submodule, the bots, [YaPB for Day of Defeat](https://github.com/whamemer/yapb) (branch `dod`): CMake builds them into `dlls/`, their configs go into `extras.pk3`. |

## Build options

`mod_options.txt` in the root of the repository holds the options of the build, one per line: `NAME=VALUE # description`.
Both waf (`wscript`) and CMake read it. `ON` defines the macro `NAME` for the whole client, `OFF` defines nothing, any other
value becomes a variable of the build.

| Option | Value | Meaning |
|--------|-------|---------|
| `GAMEDIR` | `dod` | Directory of the game; the install target puts the client into `<GAMEDIR>/<CLIENT_INSTALL_DIR>`. |
| `CLIENT_INSTALL_DIR` | `cl_dlls` | Where the client library goes (must match `liblist.gam` / `gameinfo.txt`). |
| `FOG_MINIMAP_FIX` | `ON` | A fix of a bug of the original game, see [below](#fixes-of-the-bugs-of-the-original-game). |
| `SCOPE_WIDESCREEN_FIX` | `ON` | A fix of a bug of the original game, see [below](#fixes-of-the-bugs-of-the-original-game). |
| `MINIMAP_SPECTATOR_FIX` | `ON` | A fix of a bug of the original game, see [below](#fixes-of-the-bugs-of-the-original-game). |
| `SPECTATOR_BAR_FIX` | `ON` | A fix of a bug of the original game, see [below](#fixes-of-the-bugs-of-the-original-game). |
| `SPECTATOR_WIDESCREEN_FIX` | `ON` | A fix of a bug of the original game, see [below](#fixes-of-the-bugs-of-the-original-game). |
| `PARTICLE_POOL_FIX` | `ON` | A fix of a bug of the original game, see [below](#fixes-of-the-bugs-of-the-original-game). |
| `CORPSE_ANGLES_FIX` | `ON` | A fix of a bug of the original game, see [below](#fixes-of-the-bugs-of-the-original-game). |
| `SPECTATOR_FOLLOW_FIX` | `ON` | A fix of a bug of the original game, see [below](#fixes-of-the-bugs-of-the-original-game). |

The options of Half-Life (crowbar, gauss, satchel fixes and the like) are removed. The fixes for the bugs of the original
game are added here, each under its own macro, so they can be turned off.

## Fixes of the bugs of the original game

The original client has bugs that this code base reproduces on purpose, because the reverse follows the binary. A fix of such a
bug is **optional**: it sits behind a macro that is switched in `mod_options.txt` (see [Build options](#build-options)), as
the fixes of the Half-Life weapons are in hlsdk-portable. With the option `OFF` the client behaves exactly like the original.
All the fixes below are `ON` by default.

| Option | The bug of the original | The fix |
|--------|-------------------------|---------|
| `FOG_MINIMAP_FIX` | The fog of `cl_fog` is turned off by the map: `RenderDoDFog` forces the level 0 while the small or the large map is shown (`_cl_minimap` 1 or 2), so the fog works only with the map hidden completely (`_cl_minimap 0`). The map is the second view of the frame and the fog that stays on would gray it, the original avoids that by turning the fog off for the whole frame. | The fog follows `cl_fog` in every mode of the map. `SuspendDoDFog` (`dod_fog.cpp`) turns it off only while the map is drawn in `HUD_DrawTransparentTriangles`, and `RenderDoDFog` turns it on again right after, so the next frame is fogged. |
| `SCOPE_WIDESCREEN_FIX` | On a widescreen resolution the frame of the sniper scope (and of the binoculars) does not cover the screen: at 1920x1200 the world is seen in strips of 80 pixels at the left and the right and of 50 pixels at the top and the bottom. The engine renders a widescreen with the vertical FOV of 4:3 and widens the horizontal one, the original sizes the frame with the FOV of the screen itself, so it is about 8% too small. | `AdjustScopeFov` in `scope.cpp` repeats the calculation of the engine (`V_AdjustFov` of `cl_view.c`), so the frame is sized for the FOV that is really rendered. It does nothing at 4:3 and 5:4, and in an engine that has no `r_adjust_fov` cvar. |
| `MINIMAP_SPECTATOR_FIX` | While a player spectates, the map shows the icon of his own position of the Allies whatever the team of the watched player is, and none of the team mates, because a spectator has no team. | `GetMapTeam` in `dod_map.cpp` takes the team of the watched player (`g_iUser2`), the icon of the camera is the Axis, British or Allies one for that team, and the players of that team are drawn. Without a watched player (free roaming) the map behaves as before. A player of the spectator team in free roaming sees the players of both teams and the camera icon of the last watched team, this is not a part of the fix and works with the option `OFF` too. |
| `SPECTATOR_BAR_FIX` | While a player spectates, the minimap, the objective icons, the round timer and the kills are placed for the top bar of 52 of `Spectator.res`, but the spectator GUI draws a bar of 64, so they go under it. | They are placed under the bar that is really drawn, `CHud::GetSpectatorTopBarHeight` (`hud.cpp`, `dod_objectives.cpp`, `death.cpp`). |
| `SPECTATOR_WIDESCREEN_FIX` | On a widescreen resolution the controls of the bottom bar of the spectator GUI keep the positions of 640x480 scaled with the height, so they are pressed to the left edge. | `BarControlX` in `dodspectatorgui.cpp` moves the center of every control by the ratio of the width of the screen to the scaled 640, so they are spread over the width. Nothing changes at 4:3. |
| `PARTICLE_POOL_FIX` | When the pool of the particles is full (a mortar shell in a group of players), `new` of a particle returns `NULL` and the original writes into it, the game crashes. | The effects of `tri.cpp` and the rain of `weather.cpp` check the particle and skip the effect when there is none. |
| `CORPSE_ANGLES_FIX` | At the end of the fall a corpse twitches: it turns by up to 18 degrees and tilts. The server sends the pitch of the entity (`pev->angles.x`), 3 times bigger than the drawn one and with the opposite sign, and `HUD_TempEntUpdate` scales the angles of the temp entity by 0.9 when it lands (a yaw of 178 becomes 160) and zeroes its pitch and roll. | `MsgFunc_ClCorpse` (`dod_icons.cpp`) converts the pitch the way a player is drawn (`-pitch / 3`), and a temp entity with `FTENT_CORPSE` keeps its angles when it lands (`entity.cpp`). |
| `SPECTATOR_FOLLOW_FIX` | A player chosen in the player list of the spectator GUI is not followed: `CHudSpectator::FindPlayer` sends `follow "<name>"`, which the server library of the game does not know (it has `follownext`, `spectateperson` and `specmode`). | `FindPlayer` finds the index of the player by the name and sends `spectateperson <index>`, which the original server takes too. If no player has the name, `follow` is sent as before. |

### Adding a fix

1. Add a line to `mod_options.txt`: `NAME=ON # what the fix does`.
2. Wrap the changed code in `#if NAME` ... `#else` (the original code) ... `#endif`. Use `#if`, not `#ifdef`: a switched off option
   defines nothing.
3. Run `waf configure` again (CMake reads the file at configure time too). The build log lists the option and its state.

## How the engine talks to the client

### Exported functions

The engine finds these by name in `cdll_int.cpp`, `entity.cpp`, `view.cpp`, `input.cpp`, `tri.cpp`, `hud_spectator.cpp`,
`demo.cpp` and `StudioModelRenderer`: `Initialize`, `HUD_Init`, `HUD_VidInit`, `HUD_Redraw`, `HUD_UpdateClientData`,
`HUD_Reset`, `HUD_PlayerMove`, `HUD_PlayerMoveInit`, `HUD_PlayerMoveTexture`, `HUD_PostRunCmd`, `HUD_Frame`, `HUD_Key_Event`,
`HUD_AddEntity`, `HUD_CreateEntities`, `HUD_StudioEvent`, `HUD_TempEntUpdate`, `HUD_DrawNormalTriangles`,
`HUD_DrawTransparentTriangles`, `HUD_GetStudioModelInterface`, `HUD_MobilityInterface`, `V_CalcRefdef`, `CL_CreateMove`, `CL_IsThirdPerson`,
`IN_ActivateMouse`, `IN_Accumulate`, `IN_MouseEvent`, `Demo_ReadBuffer`, `HUD_ChatInputPosition`, `HUD_Shutdown` and others.
Xash3D never calls the legacy GoldSrc `F(void*)` table, so the original `cldll_func_t` hooks are not used.

### Drawing

The calls go through `gEngfuncs`; `cl_util.h` wraps them in macros of the same name as in the original SDK.

* `HSPRITE SPR_Load( char *picname )`: load a sprite, returns a handle.
* `int SPR_Frames( HSPRITE )`, `SPR_Height( HSPRITE, int frame )`, `SPR_Width( HSPRITE, int frame )`: sprite sizes (0 for a bad handle or frame).
* `SPR_Set( HSPRITE, int r, int g, int b )`: select the sprite and its color; required before drawing.
* `SPR_Draw( frame, x, y )`, `SPR_DrawHoles( frame, x, y )` (color index 255 is transparent), `SPR_DrawAdditive( frame, x, y )`.
* `SPR_EnableScissor( x, y, width, height )` / `SPR_DisableScissor()`: clipping rectangle.
* `ScreenWidth` / `ScreenHeight`: macros for the size of the screen in pixels (`gHUD.m_scrinfo`). Use them instead of reaching into `gHUD`.
* `XRES( x )` / `YRES( y )`: convert coordinates given in 640x480 space.

### Sound and communication

* `PlaySound( char *name, int volume )` plays a sound by name; `PlaySound( int index, int volume )` plays a precached one.
* `SendClientCmd( char *cmd )` sends a command to the server as if it was typed in the console.
* `GetPlayerName( int entity_number )` returns the name of a client or NULL.

## User messages and console commands

The server sends user messages, the client binds them to `CHud` members. Four macros from `cl_util.h` do the binding:

```cpp
// in CHud::Init(): hook the message "Health" into the engine
HOOK_MESSAGE( Health );

// once per message: a free function that forwards the message to the HUD element m_Icons
DECLARE_MESSAGE( m_Icons, Health );

// the same for console commands
HOOK_COMMAND( "slot1", Slot1 );
DECLARE_COMMAND( m_Ammo, Slot1 );
```

`DECLARE_MESSAGE( y, x )` expects a member `y` of `CHud` with a method `MsgFunc_x`, and `DECLARE_COMMAND( y, x )` a method
`UserCmd_x`. The methods are declared in the headers with the macros of `hud.h`, which keep the signatures in one place:

```cpp
class CHudDodIcons : public CHudBase
{
public:
	CHudMsgFunc( Health );		// int MsgFunc_Health( const char *pszName, int iSize, void *pbuf )
	CHudMsgFuncV( InitHUD );	// void MsgFunc_InitHUD( const char *pszName, int iSize, void *pbuf )
	CHudUserCmd( Slot1 );		// void UserCmd_Slot1()
};
```

Read the message with `BEGIN_READ( pbuf, iSize )` and `READ_BYTE()`, `READ_SHORT()`, `READ_LONG()`, `READ_COORD()`,
`READ_STRING()`. Return 1 when the message was handled.

### Messages the client hooks

`AllowSpec`, `AmmoPickup`, `AmmoShort`, `AmmoX`, `BloodPuff`, `CameraView`, `CancelProg`, `CapMsg`, `ClCorpse`, `ClanTimer`,
`ClientAreas`, `CurMarker`, `CurWeapon`, `Damage`, `DeathMsg`, `Frags`, `GameRules`, `GameTitle`, `HLTV`, `HandSignal`, `Health`,
`HideWeapon`, `HudText`, `InitHUD`, `InitObj`, `ItemPickup`, `Logo`, `MOTD`, `MapMarker`, `ObjScore`, `Object`, `PClass`, `PShoot`,
`PStatus`, `PTeam`, `PlayersIn`, `ProgUpdate`, `RandomPC`, `ReloadDone`, `ReqState`, `ResetHUD`, `ResetSens`, `RoundState`,
`SayText`, `Scope`, `ScoreInfo`, `ScoreInfoLong`, `ScoreShort`, `ServerName`, `SetFOV`, `SetObj`, `ShowMenu`, `Spectator`,
`StartProg`, `StartProgF`, `StatusIcon`, `StatusValue`, `TeamNames`, `TeamScore`, `TextMsg`, `TimeLeft`, `TimerStatus`, `Train`,
`UseSound`, `VGUIMenu`, `VoiceMask`, `WaveStatus`, `WaveTime`, `WeapPickup`, `WeaponList`, `WideScreen`, `YouDied`.

Several of them (`ScoreInfo`, `ScoreInfoLong`, `ScoreShort`, `Frags`, `ObjScore`, `PStatus`, `PTeam`, `PClass`, `TeamScore`,
`WaveTime`, `WaveStatus`, `CurMarker`, `MapMarker`, `WideScreen`, `ForceCam`, `VGUIMenu`) go through `DoDViewport` in
`cl_dll/vgui/`, see [VGUI1 instead of VGUI2](#vgui1-instead-of-vgui2).

## Console variables

All values are the defaults at registration. `A` = saved to `config.cfg` (`FCVAR_ARCHIVE`), `U` = sent to the server as
userinfo (`FCVAR_USERINFO`).

### HUD

| Cvar | Default | Flags | Effect |
|------|---------|-------|--------|
| `cl_hud_health` | 1 | A | Show the health and stamina icons. |
| `cl_hud_ammo` | 1 | A | Show the ammo counters. |
| `cl_hud_objectives` | 1 | A | Show the objective icons (capture points). |
| `cl_hud_objtimer` | 1 | A | Show the timer of an objective. |
| `cl_hud_reinforcements` | 1 | A | Show the reinforcements counter when the lives are infinite. |
| `cl_hud_msgs` | 2 | A | Chat-style server messages: 0 none, 1 only "has joined/left the game", 2 all. |
| `cl_identiconmode` | 2 | A | Team icon over players: 0 off, 1 over the player you look at, 2 over the whole team. |
| `hud_centerid` | 1 | A | Center the name of the target in the status bar. |
| `hud_deathnotice_time` | 6 | A | Seconds a death notice stays on the screen. |
| `hud_saytext_time` | 5 | | Seconds a chat line stays on the screen. |
| `hud_saytext_internal` | 1 | | Internal state of the `hud_saytext` command: chat on/off. |
| `hud_textmode` | 0 | A | 2 draws HUD strings with the console font. |
| `hud_colored` | 0 | A | 1 colors the text after the color codes `^0`..`^9` in the names and in the chat (HUD and the scoreboard), 0 hides the codes. |
| `hud_fastswitch` | 0 | A | Select a weapon with one keypress. |
| `hud_draw` | 1 | A | Draw the HUD. |
| `hud_allow_hd` | 0 | A | Use the HD sprites of the HUD (the sets of 1280 and 2560) on a screen from 1280 pixels wide; 0 keeps the sprites of 640. |
| `hud_safearea` | -1 | A | Margin of the HUD from every edge of the screen as a part of the height of the screen: -1 is automatic (0.03 on a touch screen, nothing on a monitor), see [Differences from hlsdk-portable](#differences-from-hlsdk-portable). |
| `hud_capturemouse` | 1 | A | The HUD may capture the mouse. |
| `hud_takesshots` | 0 | A | Take a screenshot at the end of every round. |
| `cl_autoreload` | 1 | A, U | Reload automatically when the clip is empty. |
| `cl_hudfont` | 1 | A | Registered as in the original; not read by the client. |
| `dodcredits` | 0 | A | Registered as in the original; the `credits` command shows the credits on the screen. |

### Map and spectator

| Cvar | Default | Flags | Effect |
|------|---------|-------|--------|
| `_cl_minimap` | 2 | A, U | State of the map: 0 hidden, 1 large map in the middle of the screen, 2 small map in the corner. Changed with `+map`. The map is only drawn with a hardware renderer and FOV 90. |
| `_cl_minimapzoom` | 1 | A | Zoom step of the small map (1, 3, 8 times). Changed with `+mapzoom`. |
| `cl_dmsmallmap` | 1 | A | Allow the small map; 0 makes `+map` toggle only the large one. |
| `cl_dmshowmarkers` | 1 | A | Draw map markers (posted by players). |
| `cl_dmshowplayers` | 1 | A | Draw players on the map. |
| `cl_dmshowflags` | 1 | A | Draw the flags on the map. |
| `cl_dmshowobjects` | 1 | A | Draw the objectives on the map. |
| `cl_dmshowgrenades` | 1 | A | Draw grenades, dynamite and the like on the map. |
| `spec_pip` | 1 | | Picture-in-picture of the spectator. `+use` resets it to 0, as in the original. |
| `spec_scoreboard` | 0 | | Show the scoreboard to a spectator. |
| `spec_drawnames_internal`, `spec_drawcone_internal`, `spec_drawstatus_internal`, `spec_autodirector_internal` | 1 | | State of the commands `spec_drawnames`, `spec_drawcone`, `spec_drawstatus`, `spec_autodirector`. |

### Effects and rendering

| Cvar | Default | Flags | Effect |
|------|---------|-------|--------|
| `cl_particlefx` | 2 | A | 0 no particles, 1 particles, 2 also rain, snow and particle shooters of the map. Needs a hardware renderer. |
| `cl_weatherdis` | 1700 | A | Distance in units (the height does not count) up to which the particles of the muzzle flashes, the weapon smoke, the particle shooters of the map and the like are created around you (at least 100). Rain and snow are made around the player and do not use it. |
| `max_rubble` | 240 | | Maximum number of rubble pieces alive at the same time. |
| `cl_numshotrubble` | 5 | A | Maximum number of rubble pieces a bullet hit throws (a random number from 0 to this). |
| `cl_corpsestay` | 10 | A | Seconds a corpse stays after a death. |
| `cl_dynamiclights` | 1 | A | Dynamic lights of muzzle flashes and explosions. |
| `cl_bulletejects` | 1 | A | Eject shells from the weapons. |
| `cl_drawmodels`, `cl_drawplayermodels` | 1 | A | Draw models / player models. |
| `cl_fog` | 1 | A | 0 off, 1 gray linear fog from `cl_fog_start` to `cl_fog_end` (as in the original, the sky shows a bit at the sides of the screen), 2 exponential fog with the color of `cl_fog_red/green/blue` (the sky is fogged all over). |
| `cl_fog_start`, `cl_fog_end` | 10, 3500 | A | Distances of the fog. |
| `cl_fog_red`, `cl_fog_green`, `cl_fog_blue` | 192 | A | Color of the fog for `cl_fog 2`. |
| `cl_fog_density` | 0.0 | A | Density of the fog of `cl_fog 2`; 0 makes it close the view at `cl_fog_end`. |
| `cl_cutscenes` | 1 | A | Registered as in the original; not read by the client. |

The fog is drawn through `TriAPI->Fog`, not with direct OpenGL calls as in the original, so it works with any Xash3D
renderer. It is off under water: the engine fogs the water of the world and a water with a warping (`!`) texture, and the
client fogs a `func_water` with a plain texture (`dod_charlie`, `dod_sturm`), which the engine leaves clear, with the average
color of its texture. The gray sky and the lighter textures are the fog itself: a linear fog from `cl_fog_start`
to `cl_fog_end` (10 and 3500 by default) blends the far surfaces and the sky with the gray. In the original `cl_fog 1` is an
OpenGL fog (gray 0.5, linear) and only it gives a visible fog; here `cl_fog 1` is the same gray fog through `TriAPI->Fog`
and `cl_fog 2` makes an exponential fog of the color `cl_fog_red/green/blue`, which also hides the sky box of Xash3D at the
sides of the screen. The original turns the fog off while
the map is shown, see `FOG_MINIMAP_FIX` in [Fixes of the bugs of the original game](#fixes-of-the-bugs-of-the-original-game).

### Crosshair, view and input

| Cvar | Default | Flags | Effect |
|------|---------|-------|--------|
| `cl_dynamic_xhair` | 1 | A | The crosshair grows with movement and recoil. 0 keeps it fixed. |
| `cl_xhair_style` | 0 | A | 0 draws `sprites/crosshairs.spr`, other values pick a crosshair from `sprites/customXHair.spr`. |
| `cl_vsmoothing` | 0.05 | A | Seconds of view smoothing on trains and lifts. |
| `cl_viewbob` | 1 | A | Registered as in the original; not read by the client. |
| `cl_bob`, `cl_bobcycle`, `cl_bobup` | 0.005, 0.8, 0.5 | A (`cl_bob`) | Weapon and view bob. |
| `cl_chasedist`, `cl_waterdist` | 112, 4 | | Distance of the chase camera, offset of the view under the water line. |
| `zoom_sensitivity_ratio` | 1.2 | A | Mouse sensitivity multiplier while zoomed. |
| `cl_pitchup`, `cl_pitchdown` | 89 | | Limits of the view pitch. |
| `cl_forwardspeed`, `cl_backspeed`, `cl_sidespeed` | 400 | A (first two) | Speeds of the keys. The real speed comes from the stamina (`DoDGetSpeed`). |
| `cl_laddermode` | 2 | A | Xash3D ladder behavior. |
| `sensitivity`, `m_pitch`, `m_yaw`, `m_forward`, `m_side` | 3, 0.022, 0.022, 1, 0.8 | A | Mouse. |

### VGUI

| Cvar | Default | Flags | Effect |
|------|---------|-------|--------|
| `_ah` | 1 | A, U | Registered as in the original (userinfo); the client does not read it. |

The engine cvars `vgui_utf8` and `con_fontscale` / `hud_fontscale` affect the menus; see the VGUI section.

## Console commands of the client

| Command | What it does |
|---------|--------------|
| `+map` / `-map` | Cycle the state of the map (`_cl_minimap`). |
| `+mapzoom` / `-mapzoom` | Change the zoom of the small map. |
| `+special` / `-special` | Registered as in the original; the client only keeps the key state. |
| `+score` `+showscores` / `-score` | Show the scoreboard. |
| `+commandmenu` / `-commandmenu` | Open the command menu (`commandmenu.txt`). |
| `prone` | Go prone (sends `sprone` to the server). |
| `centerview` | Reset the view pitch. |
| `credits` | Show the credits on the screen. |
| `slot1` ... `slot10`, `slot0` (the same as `slot10`), `invnext`, `invprev`, `cancelselect` | Weapon selection. |
| `togglescores` | Show the scoreboard if it is hidden and hide it if it is shown. |
| `hud_saytext` | Turn the chat on or off. |
| `spec_mode`, `spec_decal`, `spec_menu`, `spec_help`, `spec_autodirector`, `spec_drawnames`, `spec_drawcone`, `spec_drawstatus` | Spectator. |
| `thirdperson`, `firstperson`, `+camin`, `+camout`, `+camdistance`, ... | Third person camera. |
| `voice_showbanned` | Voice status of the players. |

## Mechanics that exist only in Day of Defeat

### Entity lump parser (`dod_camera.cpp`)

The game does not send everything a map needs, so the client reads the **entity lump of the BSP file itself**.
`DoD_LoadClientEnts( map )` is called at the end of `CHud::MsgFunc_InitHUD`. It loads the lump, parses it into
key/value pairs (`DoD_ProcessEnts`) and acts on five entity classes:

| Entity | What the client does |
|--------|----------------------|
| `dod_camera`, `path_corner` | Stored in a list; the cinematic camera moves along them (`DoD_FindTarget`, `DoD_ReadCameraSettings`). |
| `particle_shooter` | Registered in `CParticleShooter` (up to `MAX_SHOOTERS`); the flags are in `game_shared/fx_flags.h`. |
| `info_doddetect` | `detect_wind_velocity_x/y` set the global wind of the particles, `detect_weather_type` selects rain (1) or snow (2), `detect_allies_country` tells whether the Allies are British. |
| `env_model` | Static props without a targetname are drawn only by the client, see [Static props](#static-props-cclientenvmodel). |

### Cinematic camera

The `CameraView` message and the `EV_DoDCamera` event switch the view to a `dod_camera` (the FOV of the camera is applied, 90 when it has none) and play
the screen fades (`DoD_ScreenFades`). The `WideScreen` message turns the widescreen state on and off (the original draws no bars).

### The map (`dod_map.cpp`, `view.cpp`, `tri.cpp`)

The map is **not a sprite**. The engine renders the world a second time from above: `V_CalcNormalRefdef` requests a second
view (`nextView`), sets `g_iOnlyClientDraw` and a viewport from `GetMapBounds()`; `HUD_DrawTransparentTriangles` then draws
the objective icons and the entities (`CHudDoDMap::DrawOverview`) instead of the fog and the particles. The engine must
honor `nextView` for the map to appear. The overview data (zoom, origin, height layers) comes from `overviews/<map>.txt`, the same file the spectator map uses.

### Objectives (`dod_objectives.cpp`)

`CObjectiveIcons` draws the capture points over the world and on the HUD: owner, capture progress (`StartProg`,
`ProgUpdate`, `CancelProg`), number of players inside (`PlayersIn`), timers (`TimerStatus`, `WaveTime`). Icons are placed by
projecting the origin of the point onto the screen (`CalcIconLocations`, `ScreenToWorld`).

### Static props (`CClientEnvModel`)

Maps place props (trees, hay, vehicles, flak guns) with `env_model` entities. In Day of Defeat the **static ones are never
sent by the server**: an `env_model` without a `targetname` that is not "initially off" exists only in the entity lump of the
BSP file, and the client draws it by itself (`dod_merderet` has 46 of them). An `env_model` with a `targetname` is an
ordinary server entity and is not touched. The models have no collision, mappers put clip brushes around them.

1. **Parse.** `Parse_env_model` (called from `DoD_ProcessEnts`, see above) reads `model`, `body`, `origin`, `angles`,
   `spawnflags`, `m_iAction_On` (greater than 0 makes the model animated) and `m_iszSequence_On` (the name of the sequence).
2. **Store.** `CClientEnvModel::AddEnvModel` keeps up to `MAX_ENV_MODELS` (192) models: loads the model, finds the sequence by
   its name (`GetSequence`, sequence 0 when the name is unknown). `SF_ENVMODEL_DROPTOFLOOR` (2) traces down from the origin
   to -8000 with hull 2 and puts the model on the floor, `SF_ENVMODEL_ANIMATION` (0x10) makes the sequence loop. The list is
   cleared when a map is loaded.
3. **Draw.** The renderer is asked to draw entities, not a list, so `CClientEnvModel::Think` keeps one **proxy temp entity**
   (`models/p_stick.mdl`, flags `FTENT_PERSIST | FTENT_CLIENTCUSTOM | FTENT_SCALE`, `entityType = 4`). Its callback
   `EV_EnvModelCallback` moves it to the local player (or to the camera of a spectator) every frame, so it is never culled.
   When `CStudioModelRenderer::StudioDrawModel` gets an entity with `entityType & 4` it draws **all the models of the list
   instead**: the box of the sequence (`bbmin`/`bbmax` moved to the origin) is tested with `BoxInPVS`, a visible model is
   drawn with `StudioDrawCurrentEntity`, and the entity is restored at the end.
4. **Xash3D.** The engine frees every temp entity when its `die` time passes (0.75 seconds after the allocation), even with
   `FTENT_PERSIST`, and gives the slot to the next effect. The callback therefore sets `die` one second ahead each frame, and
   `Think` makes a new proxy when the old one is gone or the slot now belongs to another effect (the callback pointer tells).
   Without this the props disappear after about a second.

To add a prop the client draws: place an `env_model` without a `targetname`, set `model` and, for an animated one, the sequence
and `m_iAction_On`.

### Environment

* **Fog**: `dod_fog.cpp`, see the cvars above.
* **Rain and snow**: `HUD_DrawTransparentTriangles` calls `UpdateRain` (every 0.3 seconds, 350 tries within 650 units) or
  `UpdateSnow` (every 0.7 seconds, 150 tries within 400 units) of `tri.cpp` when `cl_particlefx` is 2 and the renderer is a
  hardware one (`g_iWeatherType` comes from `info_doddetect`). A try takes a random point 100 to 300 units over the player, traces
  up to the height 8000 and makes a particle only where the surface that stops the trace is the sky (its texture starts with
  `sky`). `CWeatherManager` of `weather.cpp` holds the sprites (rain, snowflake, splash, ripple) and makes the particles
  (`CreateRainParticle`, `CreateSnowParticle`); a drop that hits the floor makes a splash. The texture is looked for along the whole
  line of the trace, not from its end point: the end point of the trace of the player is 1/32 of a unit before the surface, and
  whether the search of Xash3D finds the surface from there depends on how the floats were rounded.
* **Particles**: `particleman/` is the original particle manager. It is built **into** the client (no separate library) and
  loaded through `CL_LoadParticleMan`. The DoD particle classes are in `tri.cpp` / `tri.h` (`CDoDParticle`, `CDoDRocketTrail`,
  `CDoDDirtExploDust`, `CDoDSnowFlake`, ...).
* **Corpses**: `EV_RoundReset`, `CreateCorpse`, `HitBody`, `RemoveBody` in `ev_dod.cpp` keep the dead bodies
  (`g_DeadPlayerModels[MAX_PLAYERS]`) as temp entities with the flags `FTENT_CORPSE` and `FTENT_BODYSTATIC`.

### Events

The client registers 49 events in `Game_HookEvents` (`cl_dll/dod/dod_events.cpp`), in the order of the original:
`events/weapons/*.sc` for every weapon (colt, luger, garand, thompson, mp44, ..., mortar, melee), and
`events/misc/*.sc` / `events/effects/*.sc` for train, pain, whizz, voices (`usvoice`, `gervoice`), round restart/reset,
camera, smoke, blood, bloodstream, tracers, bubbles, explosion, sparkshower, bodydamage, helmet, overheat, rockettrail and
mortarshell. The handlers are in `ev_dod.cpp`. The surface hit effects (dirt, sand, grass, wood, glass, foliage, snow,
tile, metal, water) pick the material from `pm_shared/pm_materials.h`.

### Stance and deploy state

The server sends the state of the player in `entvars_t::iuser3` (`g_iUser3` on the client) and the first component of
`vuser1` (`g_iVuser1x`). The values have names in `cl_dll/dod_shared.h`:

| Name | Value | Meaning |
|------|-------|---------|
| `STANCE_PRONE` | 1 | Prone. |
| `STANCE_PRONE_DEPLOYED` | 2 | Prone with the bipod deployed. |
| `STANCE_MORTAR` | 3 | The mortar is deployed. |
| `SANDBAG_DEPLOYED` | 2 | The weapon is deployed on a sandbag (`vuser1.x`). |

### Model rendering

DoD does not use the stock HL renderer. `CStudioModelRenderer` keeps a **bone cache** (a hash table by the name of the
bone) so weapons and `MOVETYPE_FOLLOW` models can be attached to a bone of another model. `CGameStudioModelRenderer`
animates the players: the gait (`gaitsequence`), the torso and leg turn, the nine direction pitch blend, and the poses
for the bipod and sandbag (`bipod_*`, `sandbag_*` sequences). The p-model of the weapon in the hands is swapped on the
events 7000 / 7002 (`leftreload`). The first person model is not drawn while the player is zoomed (FOV 89 or less), the
scope sprite is drawn by `CHudScope` instead. `StudioDrawModel` also draws the static `env_model` props of the map, see
[Static props](#static-props-cclientenvmodel).

### Other systems

* **Scope** (`scope.cpp`): the sniper scope is drawn with the Tri API in four quads.
* **Mortar** (`mortarhud.cpp`): the HUD of the mortar with a ballistic trajectory cache. The class never shipped in the
  game; the code is kept as in the original.
* **Crosshair** (`dod_crosshair.cpp`): the crosshair of the weapon, with the accuracy from `P_WpnInfo` (`dlls/dod_shared.cpp`).
* **Icons** (`dod_icons.cpp`): health, stamina, objective and area icons; `ShowHideWeapons`.
* **`CHudDoDCommon`** (`dod_common.cpp`): `GameRules`, `CameraView`, `prone`, and the gun lowering when you fall or leave the screen.
* **Localization** (`vgui/dod_localize.cpp`): reads `resource/dod_english.txt` and `valve_english.txt` and replaces `#Tokens`.
* **Server tables** (`dlls/dod_shared.cpp`): weapon names, class info, voice files, map marker icons.

## Weapon prediction

The server weapon code (`dlls/wpn_shared/*.cpp`) is compiled into the client and runs for the local player. The glue is
in `cl_dll/dod/`:

* `dod_baseentity.cpp`: empty bodies for the server methods the weapon classes link against.
* `dod_weapons.cpp`: the prediction loop (`HUD_InitClientWeapons`, `HUD_WeaponsPostThink`): a static pool of weapon
  objects and one local `CBasePlayer`.
* `dod_events.cpp`: `Game_HookEvents` and the declarations of the `EV_*` handlers.
* `dod_objects.cpp`: client rays and objects (`Game_AddObjects`).

The server-style files include `extdll.h`, which brings `dlls/vector.h`, and must **not** include `hud.h` (it brings
`cl_dll/util_vector.h`, a second `Vector` class). They reach the HUD through the functions declared in `com_weapons.h`
and defined in `com_weapons.cpp`: `HUD_GetRoundState`, `HUD_SetRecoil`, `HUD_SetScope`, `HUD_SendWeaponAnim`, `HUD_PlaySound`
and so on. Add a function there when prediction needs one more piece of the HUD.

A weapon class returns its group from `Classify()`: `CLASS_MELEE`, `CLASS_GRENADE`, `CLASS_GRENADE_EX`, `CLASS_PISTOL`,
`CLASS_RIFLE`, `CLASS_SCOPED_RIFLE`, `CLASS_SMG`, `CLASS_MACHINEGUN` (the weapons with a bipod), `CLASS_ROCKET`
(`dod_shared.h`).

## VGUI1 instead of VGUI2

Day of Defeat 1.3 draws its menus with **VGUI2**: `vgui2::Panel`, layouts in KeyValues `.res` files, `ILocalize`,
`ISurface`, an HTML control and the `IViewPort` of `game_controls`. Xash3D FWGS has no VGUI2 and there are no sources of the
original panels. So everything under `cl_dll/vgui/` is **not a 1:1 reverse** of the original code. It is a replacement of
VGUI2 built on **freevgui**, the VGUI1 compatible library that comes with hlsdk-portable (`vgui.dll` / `libvgui.so`).

What the original gives and this code keeps: the layouts (the game ships the `.res` files and the client reads them), the
flow (which message opens which panel, which command a button sends), the logic seen in IDA (sorting of the scoreboard,
availability of the classes, the three states of the spectator GUI), the colors and the fonts of `ClientScheme.res`,
and the look measured on the screenshots of the original. What it does not keep: any VGUI2 code. Every VGUI2 service the
panels rely on has a small stand-in here.

### What replaces what

| In the original (VGUI2) | Here | Files |
|-------------------------|------|-------|
| `IViewPort` / `IDoDViewPort` of game_controls: the root of all panels and the receiver of user messages | `DoDViewport`, derived from `TeamFortressViewport` of VGUI1, plus the interfaces `IDoDViewPort` and `IDoDViewPortMsgs`. The HUD calls it through `gDoDViewPortInterface`; the order of the methods in `idodviewport.h` is the order of the vtable of the original. | `dodviewport.*`, `idodviewport.h`, `idodviewportmsgs.h`, `dodviewport_interface.cpp` |
| `LoadControlSettings( "Resource/UI/X.res" )` | `CDoDKeyValues` parses the file, `CDoDResPage` creates the controls | `dodkeyvalues.*`, `dodrespage.*` |
| `ImagePanel`, `ProgressBar`, `RichText`, `Label`, `MouseOverPanelButton` | `CDoDImagePanel`, `CDoDProgressBar`, the text control with a scroll bar, `vgui::Label`, `CDoDButton` | `dodrespage.*`, `dodbutton.*` |
| `ScrollBar` and the scroll panel | `CDoDScrollPanel` with the arrow buttons of the original (no slider), mouse wheel | `dodscrollpanel.*` |
| HTML control (a browser behind the MOTD) | `dodhtml`, a small HTML and CSS engine | `dodhtml.*` |
| `SectionedListPanel` of the scoreboard | `ScorePanel` draws the header, the team rows and the player rows itself | `dodclientscoreboard.*` |
| `ClientScheme.res` (fonts, colors) | Constants and a font table | `dodmenu.*` |
| `vgui2::localize()` (`ILocalize`) | `DoD_FindLocalized`, `DoD_ConstructLocalized` | `dod_localize.*` |
| `vgui2::surface()` text drawing in the HUD | `CHudVGUI2Print`, drawn with the console font of the engine | `../hud_vgui2print.cpp` |

### The panels

| Panel | Layout of the game | Notes |
|-------|--------------------|-------|
| Team menu `CDoDTeamMenu` | `Teammenu.res` | Five buttons with the `jointeam` commands, player lists on mouse over, map description with a scroll bar. |
| Class menus `CDoDClassMenu` | `Classmenu_Allies`, `_Allies_Brit`, `_Allies_Para`, `_Axis`, `_Axis_Para` and `Classes/*.res` | Buttons follow the class mask from the server, a full class is dim. The page of a class (picture, five bars, description) opens on mouse over. |
| MOTD `CDoDMOTD` | `MOTD.res` | The page of the server goes through `dodhtml`. |
| Scoreboard `ScorePanel` | `ScoreBoard.res` | Window 444x360, teams and spectators in sections, colors of the teams. |
| Spectator GUI `CDoDSpectatorGUI` | `Spectator.res`, `BottomSpectator.res` | Three states (hidden, name of the player, bottom bar with the lists). Lists: options, camera, players. |
| Text window `CDoDTextWindow` | `TextWindow.res` | The help of the spectator and the description of the map. |
| Hint panel `CHintPanel` | `HintPanel.res` | Messages of `HudText` with the hint flag. |
| Mortar panel `CMortarPanel` | `MortarPanel.res` | The class is not in the game, restored from the binary for completeness. |
| Widescreen | | Deferred: the original draws nothing for it. |

A menu is opened the same way as in the original. The server sends `VGUIMenu` with an id (2 team, 4 briefing, 5 intro,
10..14 the class menus, 15 the mortar), `DoDViewport::ShowVGUIMenu` creates the panel from its layout, and the buttons send
the commands written in the layout (`jointeam`, `cls_*`, `vguicancel`).

### The layout loader

The `.res` files are **read from the game directory at runtime**, the same files VGUI2 reads (`dod/resource/UI/*.res`,
`dod/resource/classes/*.res`). Change a position, a color or a command in a file and the panel follows; the code only
creates the controls. `CDoDResPage` knows `Label`, `ImagePanel`, `ProgressBar`, `RichText`, `Button`, `DoDButton` and
`MouseOverPanelButton`; other controls (`Frame`, `Panel`, `Menu`) only keep their rectangle.

The layouts are in 640x480. They are scaled by the **height** of the screen on both axes (`YRES`), as the original does,
and the panel is centered, so a 16:9 screen gets side margins and no stretching.

### Fonts, colors and text encoding

* The fonts are the ones of `ClientScheme.res` (`ClassMenuDefault`, `ClassMenuTitleFont`, `ClassMenuBoldFont`,
  `ClassMenuBodyFont`, `Default`, `DefaultVerySmall`), created with freevgui at a size scaled with the height of the screen.
  VGUI2 draws text about 12% smaller than the same tall in VGUI1, so the size is multiplied by `DODMENU_FONT_SCALE`
  (0.88; 0.84 for `Default`), measured on screenshots at 1920x1200.
* freevgui has system fonts on Windows only (GDI). `platform/posix/font.cpp` makes none, and every font made by a name becomes its debugging font: boxes with the hex codes of the characters instead of letters (it was seen on Android). `vgui/dod_fontplat.cpp` is the backend for the other platforms, on `stb_truetype` (the header of `3rdparty/mainui_cpp/font`) and the TrueType files of the extras of the engine, `gfx/fonts/tahoma.ttf` for every face and `FiraSans-Regular.ttf` for "Trebuchet MS", which the main menu uses too. Sizes follow `CreateFont`: a positive height is the cell, a negative one is the em (`dodhtml.cpp` asks for the em); the weight from 600 is a smear of one pixel and the italic is a shear, as the files have no such styles; the underline, the strikeout and the rotation are not supported. The file is compiled apart as an object library `dodfont` (the headers of freevgui and the original ones of VGUI cannot meet in one file) and its objects go to the client, which the linker takes before `libvgui.a`, so the stub of freevgui is never pulled; the client gives it the file loader of the engine in `VGui_Startup`. A font of this backend is never null and loads its file with the first use (until then it has the metrics of its size and draws nothing), and freevgui never reuses it (`equals` is always false). Both are needed: with a static freevgui the engine starts it, and freevgui makes the default fonts of its scheme (Arial 20 and 12, FixedSys 18, Marlett 16), before the client runs and can give the loader; a font that is not made there becomes the debugging font of freevgui (boxes with hex codes), and that one is compared by the height only, so every later font with that height takes it (with `hud_scale` 2 the title font of the menus is 20 high). A font that takes an old one also gets no number (-1) and shares the cache of the glyphs of the surface with every other font that did, so after `retry` at a size seen before all the text was drawn with the glyphs of whichever font was drawn first. It works with the static freevgui of CMake (Android and the ARM platforms); a freevgui that is a shared library keeps its stub, and waf does not build it (the symbol `DOD_FONTPLAT` is set by CMake only).
* The colors are the constants `DODCOLOR_*` in `dodmenu.h`. Note that the alpha of VGUI1 is a transparency: 0 is opaque.
* VGUI1 draws a string byte by byte in a one-byte charset. The localization is UTF-8, so a text is converted to
  Latin-1 for the menus (`DoD_CodePointToLatin1`) unless the engine cvar `vgui_utf8` is 1, and then it stays UTF-8.

### Localization

`dod_localize.cpp` is the stand-in for `ILocalize`. It reads the UTF-16LE KeyValues files `resource/valve_english.txt`
(the base game) and then `resource/dod_english.txt` (a token of the later file replaces the same token of the earlier
one), falls back to `titles.txt`, and replaces `%s1` .. `%s4` in a format with the arguments of a message. Both the panels
and the HUD use it: `DoD_FindLocalized( "#Token" )`, `DoD_ConstructLocalized( ... )`.

### HUD text: `CHudVGUI2Print`

`CHudVGUI2Print` is **not an original implementation**. In the original it draws localized text with VGUI2 fonts through
`vgui2::surface()` and `vgui2::localize()`. The HUD code of the game calls it (center messages, chat, text menus, timers), so
the class keeps the **interface of the original** and the callers stay as they were reversed, but the body is new: the text
is drawn with the **console font of the engine** (`pfnDrawConsoleString`).

| Function | What it does here |
|----------|-------------------|
| `DrawVGUI2String( token, x, y, r, g, b )` | Looks the token up (`DoD_FindLocalized`, the token itself when unknown), draws the line, returns the x where it ended. `x == -1` centers it horizontally, `y == -1` vertically. |
| `DrawVGUI2StringReverse( token, x, y, ... )` | The same, but the line ends at `x` (right aligned). Returns the x where it starts. |
| `DrawLocalizedString`, `DrawLocalizedStringReverse` | Draw a line that is already localized (the original takes a `wchar_t` string). |
| `VGUI2HudPrint( token, x, y, r, g, b )` | Shows a token for 4 seconds from `Draw`. Unknown tokens are not shown. |
| `VGUI2HudPrintArgs( token, s1, s2, s3, s4, x, y, r, g, b )` | The same, with `%s1` .. `%s4` filled in. Unknown tokens are shown as they are. |
| `GetHudFontHeight`, `GetStringSize` | Metrics of the console font. |

The text has a one pixel black shadow. It is used by `TextMsg` (`print_center`), the chat lines (`CHudSayText`), the text menus
(`CHudMenu`), the clan match countdown (`#Clan_time_remaining`, `#Clan_match_live`), the current map marker, the clan warm-up label and the
"MG reload" hint. Because it is the console font, the size and the look follow the font settings of the engine (for example
`con_fontscale`), not the fonts of `ClientScheme.res`, and the widths differ from the original. `hud_textmode 2` makes the
older `DrawHudString` use the same font.

To print a new localized message from the HUD, add the token to `dod_english.txt` and call `VGUI2HudPrint` with it.

### What is not restored

* Right click on a row of the scoreboard (spectate this player) and the voice icon next to a name.
* The HLTV banner picture (it is empty until a HLTV server sends `DRC_CMD_BANNER`) and the `inset` window.
* The exact highlight of the entry under the mouse in the spectator lists (the color is taken from the scheme, no screenshot of the original).
* HTML in the MOTD: images, links and scripts. VGUI1 has no browser, `dodhtml` lays out text, headings, lists, tables and `<style>`.

### Notes for mod makers

* To change the look of a menu, edit its `.res` first.
* A new panel: a class in `cl_dll/vgui/` that builds a `CDoDResPage` from its layout, a case in `DoDViewport::ShowVGUIMenu`, and, if the server opens it, a new id in the `VGUIMenu` enum of `dodviewport.h`.
* `vgui/vgui_*.cpp` is the part of freevgui that has to stay inside the client (scheme manager, custom objects, `vgui_int.cpp` that creates the viewport).
* Do not use the STL (`std::string`, `std::vector`, `std::map`) in the client: use `CUtlString`, `CUtlVector` and `CUtlHashMap` of MiniUTL. Not `CUtlMap` and `CUtlOrderedMap`: the comparison functor of `CUtlMap` has only `operator!`, so `Assert( m_LessFunc )` of MiniUTL does not compile with the `assert` of the NDK and glibc while asserts are on (MSVC accepts it), which breaks the Debug builds for Android and Linux; MiniUTL is a foreign submodule and is not patched. `utlhashmap.h` does not include `miniutl.h`, include `utlstring.h` before it. They have no substring or search with a position, `dodhtml.cpp` has small helpers for that. `CUtlString::Append` allocates on every call, a text that is built character by character goes to a `CUtlVector<char>` first.

## Extras and the main menu

The main menu of Xash3D is a separate library, `menu.dll`, that the engine loads from `<gamedir>/cl_dlls/` before its own one.
`BUILD_MAINUI` (CMake, on by default) builds `3rdparty/mainui_cpp` and installs it next to the client. The fonts of the menu are
drawn with stb_truetype outside of Windows, no FreeType is needed. The change against the menu of the engine: for a game with
`type "multiplayer_only"` in `liblist.gam` (Day of Defeat) the main menu does not have New Game, Load Game and Hazard Course, and
the buttons below close the gap, like Half-Life shows them grayed.

The extras (`3rdparty/dod13client-extras`) are the files that the engine looks for in the game directory:

| Path | What it is |
|------|------------|
| `gfx/shell/*.bmp` | The pictures of the main menu in the style of the original game: `btns_main.bmp` (the atlas of the buttons, 3 states of 156x26 for every button), `btn_*.bmp` (the buttons that Xash3D added: touch, gamepad, gyro, favorites), `head_*.bmp` (the banners of the menus), the small controls, `conback.bmp` (the background of the console: the menu picture of Day of Defeat Beta, darkened and squeezed to the part of the image that is visible on a 16:9 screen), `strings.lst` (the texts of the menu; it sets the link of the How to Play button to the Day of Defeat page in Steam). Palette index 0 of `btns_main.bmp` has to be black: the menu fills the free space of the atlas with it. |
| `touch.cfg`, `touch_presets/touch_whamer.cfg`, `touch/gfx/*.png` | The touch controls. `touch_presets/touch_whamer.cfg` is the layout with the commands of Day of Defeat (`prone`, `+speed` for the sprint, `+use`, `slot1..slot5`, `dropammo`, `dropobject`, `+map`, `+commandmenu`, ...); the touch options of the menu list `touch_presets` and copy the applied preset to `touch_profiles`. `touch.cfg` is what the engine reads by default: it holds the default layout of the engine in the format that the engine writes itself and ends with the line that executes the preset, then sets `touch_config_file` back to `touch.cfg`. The preset sets it to its own profile, which does not exist until the player changes something, so without the last line the next start would not find the profile and would use the layout of the engine. The changes of the player are saved to `touch.cfg` of the game directory, which wins over the packed one. The textures of the buttons are in `touch/gfx`. |
| `userconfig.d/userconfig.cfg` | The settings that the client depends on. The engine runs `userconfig.d/*.cfg` after `config.cfg` on every start. |
| `addons/yapb/data/graph/*.graph`, `addons/yapb/conf/ann/*.ann` | The graphs of the bots for the maps of the game and the annotations of the maps (the places to snipe, to crouch, to shoot a breakable from), with the hand edits of the graphs. The bots read them through the file system of the engine, so from the archive. |

CMake packs the whole directory into `extras.pk3` (the custom target `generate_extras`, a zip archive made with `cmake -E tar`) and
installs it to `<GAMEDIR>/`, waf does the same, so the archives of the CI hold `dod/extras.pk3`. The configs of the bots
(`3rdparty/yapb/cfg/addons/yapb`: `yapb.cfg`, the names, the difficulty, the translations) go into the same archive from the
submodule; a file of the extras with the same path takes the place of a config. On Android the directory is added to the assets of
the APK in `android/app/build.gradle`. If the directory is missing, the build goes on without the extras.

## Differences from hlsdk-portable

* The HL weapons, monsters and the VGUI1 TF menus are gone; there is no server code.
* `CHudHealth` is removed; `CHudDodIcons` draws the health, and the `Damage` message goes to `CHud::MsgFunc_Damage` like in the original.
* `CHudBattery`, `CHudFlashlight`, `CHudGeiger`, `CHudAmmoSecondary` and `HistoryResource` are removed.
* `CHudMOTD` and `CHudScoreboard` are removed; the MOTD and the scoreboard are the VGUI panels only, like in the original.
* `pm_shared` is the one of Day of Defeat: prone, bipod, mortar, stamina jump, DoD materials and step sounds. It is built as C++ (in hlsdk-portable it is C): `vec3_t` is the `Vector` class, the parameters that are changed by the function are `Vector &`, and `pm_math.cpp` is the only implementation of the vector math (`Length`, `VectorMA`, `VectorNormalize`, `AngleVectors` and the others), the copies of `util.cpp` are removed.
* There is no STL in the client, MiniUTL is used instead, and CMake builds the project as C++11 (MiniUTL needs `static_assert`).
* The view is the DoD one: lateral bob only, a second view for the map, the death camera, mortar pitch.
* The input has the DoD button checks (`DoDHandleButtons`) and the speed from the stamina (`DoDGetSpeed`).
* `input_xash3d.cpp` limits the view of a deployed weapon to +-45 degrees yaw and +-20 degrees pitch.
* The safe area of the screen (`hud_safearea.cpp`): the cutout, the rounded corners and the bezels of a phone eat the parts of the HUD that sit in the corners. The engine reports the safe part of the window as `WindowInsets` (the parts of the window from the left, top, right and bottom, `gMobileEngfuncs->pfnGetNativeObject`; it is the cutout only, not the corners), and the client adds a margin for the corners: the cvar `hud_safearea` is the margin from every edge as a part of the height of the screen, `-1` (the default) is automatic, 0.03 on a touch screen (`touch_enable`) and nothing on a monitor; the bigger of the cutout and the margin is used for every edge. The drawing functions of `gEngfuncs` (`FillRGBA`, `FillRGBABlend`, `SPR_Draw*`, `SPR_EnableScissor`, `DrawCharacter`, `DrawConsoleString`) are replaced by ones that add the offset of the current anchor to the position, so the code of the elements does not change: `CHud::Redraw` sets the anchor of the element (`CHudBase::m_iSafeAnchor`, the edges `SAFE_LEFT`, `SAFE_RIGHT`, `SAFE_TOP`, `SAFE_BOTTOM`; the elements that sit at an edge are set in `CHud::Init`), and a part of the element that sits at another edge sets its own with `CSafeAnchor` (the markers at the right edge in the middle of the screen, the barrel of the machine gun, the list of the weapons, the timer of the reinforcements). Outside of the HUD the anchor is `SAFE_NONE`, and with no cutout and no margin every offset is 0. An element that sits at an edge and is added later needs its anchor. `_window_insets "left top right bottom"` of the engine (pixels) sets the cutout for a test on a monitor.
* The minimap is a second view of the renderer, and its rectangle is in the pixels of the screen, not of the HUD: with `hud_scale` the HUD has a virtual screen, `ScreenWidth` is smaller than the window. `V_GetMapViewport` in `view.cpp` scales the rectangle of `CHud::GetMapViewBounds` (the minimap moved from the corner by the safe area, the overlays use `GetMapBounds` and are moved by their anchors) by the ratio of the width of the view to `ScreenWidth`. `hud_scale` is a latched cvar of the engine (`FCVAR_LATCH`), a new value is used when the map is loaded again (`retry`). The bounds of the map are not kept from `VidInit`: `GetMapBounds` makes them again whenever the size of the screen of the HUD is not the one they were made for; the bounds made once stayed in the pixels of the old size, and with the scale above they put the minimap out of the screen.
* The stick of the touch screen and of the gamepad (`IN_ClientMoveEvent`) moves with the speed of the game, `DoDGetSpeed()`, as much as it is pushed, like the keys of `CL_CreateMove` (220 walking, 330 with `+speed`, `spd - 45` to the sides with `+speed`, less with the stamina, the prone and the deployed guns), and is clipped to it. It used `cl_forwardspeed` of Half-Life (400), which is more than the server lets walk, so the player always ran, and `V_DriftPitch` (that starts to center the view when `forwardmove` reaches `cl_forwardspeed`) pulled the view to the horizon while the stick was pushed to the end.

---

<a id="russian"></a>
[English](#english) | **Русский**

# Клиентская DLL Day of Defeat

Этот документ описывает устройство клиентской библиотеки Day of Defeat 1.3 (`client.dll` / `client.so`), как она общается с
движком и чем отличается от [hlsdk-portable](https://github.com/FWGS/hlsdk-portable), SDK, на котором построен этот код. Он
написан для тех, кто хочет читать, собирать или изменять клиент.

Клиент рассчитан на **Xash3D FWGS**. Поддержка GoldSrc сохранена за `GOLDSOURCE_SUPPORT` (только x86 Windows/Linux/macOS).

* [Структура](#структура)
* [Параметры сборки](#параметры-сборки)
* [Исправления багов оригинальной игры](#исправления-багов-оригинальной-игры)
* [Как движок общается с клиентом](#как-движок-общается-с-клиентом)
* [Пользовательские сообщения и консольные команды](#пользовательские-сообщения-и-консольные-команды)
* [Консольные переменные](#консольные-переменные)
* [Консольные команды клиента](#консольные-команды-клиента)
* [Механики, которые есть только в Day of Defeat](#механики-которые-есть-только-в-day-of-defeat)
* [Предсказание оружия](#предсказание-оружия)
* [VGUI1 вместо VGUI2](#vgui1-вместо-vgui2)
* [Extras и главное меню](#extras-и-главное-меню)
* [Отличия от hlsdk-portable](#отличия-от-hlsdk-portable)

## Структура

| Путь | Что там |
|------|---------|
| `cl_dll/cdll_int.cpp` | Экспортируемые функции, которые движок ищет по имени (`Initialize`, `HUD_*`). Владеет `gEngfuncs`, `gHUD` и `g_pParticleMan`. |
| `cl_dll/hud.cpp`, `hud.h` | `CHud`, владелец всех элементов HUD, cvar и привязок пользовательских сообщений. |
| `cl_dll/dod_*.cpp`, `mortarhud.cpp`, `scope.cpp`, `weather.cpp`, `ParticleShooter.cpp`, `CClientEnvModel.cpp` | Элементы HUD и системы Day of Defeat, см. ниже. |
| `cl_dll/ev_dod.cpp`, `ev_common.cpp` | Клиентская часть событий: эффекты выстрелов, взрывы, попадания в поверхности, кровь, трупы, голоса. |
| `cl_dll/dod/` | Связующий код, который позволяет серверному коду оружия работать внутри клиента (предсказание). |
| `cl_dll/vgui/` | Viewport и все меню, написанные на freevgui (VGUI1). |
| `cl_dll/StudioModelRenderer.cpp`, `GameStudioModelRenderer.cpp` | Рендер моделей: кэш костей, анимация игроков, позы сошек и мешка с песком, рисование env_model. |
| `cl_dll/view.cpp`, `input.cpp`, `input_xash3d.cpp`, `in_camera.cpp` | Расчёт вида, ввод и камера от третьего лица. |
| `dlls/` | Заголовки, общие с сервером (`cbase.h`, `player.h`, `weapons.h`, ...), `dod_shared.cpp` (таблицы данных) и `wpn_shared/` (один класс на оружие). Серверного кода нет. |
| `pm_shared/` | Движение игрока, общее с сервером: `pm_shared.cpp` (само движение), `pm_math.cpp`, `pm_math.h` (векторная математика всего клиента, она принимает указатели на float, а `Vector` к ним приводится) и `pm_debug.cpp`. Это C++, `vec3_t` там, как и везде, класс `Vector`. |
| `particleman/` | Менеджер частиц оригинальной игры, скомпилированный в клиент. |
| `game_shared/` | Голос и несколько помощников, общих с сервером. |
| `3rdparty/MiniUTL` | Подмодуль: строки, векторы и словари, которые код использует вместо STL (`CUtlString`, `CUtlVector`, `CUtlHashMap`); его исходники собираются в клиент. |
| `3rdparty/mainui_cpp` | Подмодуль: главное меню (`menu.dll`) Xash3D FWGS; у игры только для мультиплеера нет кнопок однопользовательской игры. Собирается CMake рядом с клиентом. |
| `3rdparty/dod13client-extras` | Extras игры, которые упаковываются в `extras.pk3`: картинки меню, сенсорное управление, `userconfig.d`, графы ботов. |
| `3rdparty/yapb` | Подмодуль, боты, [YaPB для Day of Defeat](https://github.com/whamemer/yapb) (ветка `dod`): CMake собирает их в `dlls/`, их конфиги попадают в `extras.pk3`. |

## Параметры сборки

`mod_options.txt` в корне репозитория содержит параметры сборки, по одному в строке: `ИМЯ=ЗНАЧЕНИЕ # описание`.
Его читают и waf (`wscript`), и CMake. `ON` определяет макрос `ИМЯ` для всего клиента, `OFF` ничего не определяет, любое другое
значение становится переменной сборки.

| Параметр | Значение | Смысл |
|----------|----------|-------|
| `GAMEDIR` | `dod` | Каталог игры; цель install кладёт клиент в `<GAMEDIR>/<CLIENT_INSTALL_DIR>`. |
| `CLIENT_INSTALL_DIR` | `cl_dlls` | Куда попадает клиентская библиотека (должен совпадать с `liblist.gam` / `gameinfo.txt`). |
| `FOG_MINIMAP_FIX` | `ON` | Исправление бага оригинальной игры, см. [ниже](#исправления-багов-оригинальной-игры). |
| `SCOPE_WIDESCREEN_FIX` | `ON` | Исправление бага оригинальной игры, см. [ниже](#исправления-багов-оригинальной-игры). |
| `MINIMAP_SPECTATOR_FIX` | `ON` | Исправление бага оригинальной игры, см. [ниже](#исправления-багов-оригинальной-игры). |
| `SPECTATOR_BAR_FIX` | `ON` | Исправление бага оригинальной игры, см. [ниже](#исправления-багов-оригинальной-игры). |
| `SPECTATOR_WIDESCREEN_FIX` | `ON` | Исправление бага оригинальной игры, см. [ниже](#исправления-багов-оригинальной-игры). |
| `PARTICLE_POOL_FIX` | `ON` | Исправление бага оригинальной игры, см. [ниже](#исправления-багов-оригинальной-игры). |
| `CORPSE_ANGLES_FIX` | `ON` | Исправление бага оригинальной игры, см. [ниже](#исправления-багов-оригинальной-игры). |
| `SPECTATOR_FOLLOW_FIX` | `ON` | Исправление бага оригинальной игры, см. [ниже](#исправления-багов-оригинальной-игры). |

Параметры Half-Life (исправления монтировки, гаусс-пушки, подрывного заряда и подобные) удалены. Исправления багов оригинальной
игры добавлены сюда, каждое под своим макросом, чтобы их можно было отключить.

## Исправления багов оригинальной игры

В оригинальном клиенте есть баги, которые эта кодовая база намеренно воспроизводит, потому что реверс следует бинарнику.
Исправление такого бага **необязательно**: оно стоит за макросом, который переключается в `mod_options.txt` (см.
[Параметры сборки](#параметры-сборки)), так же как исправления оружия Half-Life в hlsdk-portable. Если параметр `OFF`, клиент
ведёт себя в точности как оригинал. Все исправления ниже по умолчанию `ON`.

| Параметр | Баг оригинала | Исправление |
|----------|---------------|-------------|
| `FOG_MINIMAP_FIX` | Туман `cl_fog` выключается картой: `RenderDoDFog` принудительно ставит уровень 0, пока показана малая или большая карта (`_cl_minimap` 1 или 2), поэтому туман работает только при полностью скрытой карте (`_cl_minimap 0`). Карта это второй вид кадра, и оставшийся включённым туман её посерел бы; оригинал избегает этого, выключая туман на весь кадр. | Туман следует за `cl_fog` в любом режиме карты. `SuspendDoDFog` (`dod_fog.cpp`) выключает его только пока карта рисуется в `HUD_DrawTransparentTriangles`, а `RenderDoDFog` сразу после включает снова, так что следующий кадр рисуется с туманом. |
| `SCOPE_WIDESCREEN_FIX` | На широкоэкранном разрешении рамка снайперского прицела (и бинокля) не закрывает экран: при 1920x1200 мир виден полосами по 80 пикселей слева и справа и по 50 пикселей сверху и снизу. Движок рендерит широкий экран с вертикальным FOV для 4:3 и расширяет горизонтальный, а оригинал размеряет рамку по FOV самого экрана, поэтому она примерно на 8% меньше. | `AdjustScopeFov` в `scope.cpp` повторяет расчёт движка (`V_AdjustFov` из `cl_view.c`), так что рамка рассчитывается под FOV, который действительно рендерится. При 4:3 и 5:4, а также в движке без cvar `r_adjust_fov` она ничего не делает. |
| `MINIMAP_SPECTATOR_FIX` | Пока игрок наблюдает, карта показывает значок его собственной позиции союзников, какой бы ни была команда наблюдаемого игрока, и никого из его команды, потому что у наблюдателя нет команды. | `GetMapTeam` в `dod_map.cpp` берёт команду наблюдаемого игрока (`g_iUser2`), значок камеры становится значком Axis, British или Allies для этой команды, и рисуются игроки этой команды. Без наблюдаемого игрока (свободный полёт) карта ведёт себя как раньше. Игрок команды наблюдателей в свободном полёте видит игроков обеих команд и значок камеры последней наблюдаемой команды; это не часть исправления, оно работает и при `OFF`. |
| `SPECTATOR_BAR_FIX` | Пока игрок наблюдает, миникарта, значки целей, таймер раунда и убийства расположены под верхней полосой высотой 52 из `Spectator.res`, но GUI наблюдателя рисует полосу высотой 64, и они уходят под неё. | Они располагаются под полосой, которая действительно нарисована, `CHud::GetSpectatorTopBarHeight` (`hud.cpp`, `dod_objectives.cpp`, `death.cpp`). |
| `SPECTATOR_WIDESCREEN_FIX` | На широкоэкранном разрешении элементы нижней полосы GUI наблюдателя сохраняют позиции 640x480, масштабированные по высоте, и прижаты к левому краю. | `BarControlX` в `dodspectatorgui.cpp` сдвигает центр каждого элемента в отношении ширины экрана к масштабированным 640, так что они распределены по ширине. При 4:3 ничего не меняется. |
| `PARTICLE_POOL_FIX` | Когда пул частиц заполнен (снаряд миномёта в группе игроков), `new` частицы возвращает `NULL`, а оригинал пишет в неё, и игра падает. | Эффекты `tri.cpp` и дождь `weather.cpp` проверяют частицу и пропускают эффект, если её нет. |
| `CORPSE_ANGLES_FIX` | В конце падения труп дёргается: поворачивается до 18 градусов и наклоняется. Сервер шлёт тангаж сущности (`pev->angles.x`), который в 3 раза больше нарисованного и с обратным знаком, а `HUD_TempEntUpdate` при приземлении умножает углы временной сущности на 0.9 (рыскание 178 становится 160) и обнуляет тангаж и крен. | `MsgFunc_ClCorpse` (`dod_icons.cpp`) переводит тангаж так, как рисуется игрок (`-pitch / 3`), а временная сущность с `FTENT_CORPSE` сохраняет углы при приземлении (`entity.cpp`). |
| `SPECTATOR_FOLLOW_FIX` | Игрок, выбранный в списке игроков GUI наблюдателя, не становится целью: `CHudSpectator::FindPlayer` шлёт `follow "<имя>"`, которой серверная библиотека игры не знает (у неё есть `follownext`, `spectateperson` и `specmode`). | `FindPlayer` находит номер игрока по имени и шлёт `spectateperson <номер>`, которую понимает и оригинальный сервер. Если игрока с таким именем нет, как раньше шлётся `follow`. |

### Как добавить исправление

1. Добавьте строку в `mod_options.txt`: `ИМЯ=ON # что делает исправление`.
2. Оберните изменённый код в `#if ИМЯ` ... `#else` (код оригинала) ... `#endif`. Используйте `#if`, а не `#ifdef`: выключенный
   параметр ничего не определяет.
3. Снова запустите `waf configure` (CMake тоже читает файл при конфигурации). Журнал сборки перечисляет параметр и его состояние.

## Как движок общается с клиентом

### Экспортируемые функции

Движок находит их по имени в `cdll_int.cpp`, `entity.cpp`, `view.cpp`, `input.cpp`, `tri.cpp`, `hud_spectator.cpp`,
`demo.cpp` и `StudioModelRenderer`: `Initialize`, `HUD_Init`, `HUD_VidInit`, `HUD_Redraw`, `HUD_UpdateClientData`,
`HUD_Reset`, `HUD_PlayerMove`, `HUD_PlayerMoveInit`, `HUD_PlayerMoveTexture`, `HUD_PostRunCmd`, `HUD_Frame`, `HUD_Key_Event`,
`HUD_AddEntity`, `HUD_CreateEntities`, `HUD_StudioEvent`, `HUD_TempEntUpdate`, `HUD_DrawNormalTriangles`,
`HUD_DrawTransparentTriangles`, `HUD_GetStudioModelInterface`, `HUD_MobilityInterface`, `V_CalcRefdef`, `CL_CreateMove`, `CL_IsThirdPerson`,
`IN_ActivateMouse`, `IN_Accumulate`, `IN_MouseEvent`, `Demo_ReadBuffer`, `HUD_ChatInputPosition`, `HUD_Shutdown` и другие.
Xash3D никогда не вызывает устаревшую таблицу GoldSrc `F(void*)`, поэтому оригинальные хуки `cldll_func_t` не используются.

### Отрисовка

Вызовы идут через `gEngfuncs`; `cl_util.h` оборачивает их в макросы с теми же именами, что в оригинальном SDK.

* `HSPRITE SPR_Load( char *picname )`: загрузить спрайт, возвращает дескриптор.
* `int SPR_Frames( HSPRITE )`, `SPR_Height( HSPRITE, int frame )`, `SPR_Width( HSPRITE, int frame )`: размеры спрайта (0 для неверного дескриптора или кадра).
* `SPR_Set( HSPRITE, int r, int g, int b )`: выбрать спрайт и его цвет; обязательно перед рисованием.
* `SPR_Draw( frame, x, y )`, `SPR_DrawHoles( frame, x, y )` (индекс цвета 255 прозрачен), `SPR_DrawAdditive( frame, x, y )`.
* `SPR_EnableScissor( x, y, width, height )` / `SPR_DisableScissor()`: прямоугольник отсечения.
* `ScreenWidth` / `ScreenHeight`: макросы размера экрана в пикселях (`gHUD.m_scrinfo`). Используйте их, не лезьте в `gHUD`.
* `XRES( x )` / `YRES( y )`: перевод координат, заданных в пространстве 640x480.

### Звук и связь с сервером

* `PlaySound( char *name, int volume )` проигрывает звук по имени; `PlaySound( int index, int volume )` проигрывает предзагруженный.
* `SendClientCmd( char *cmd )` отправляет серверу команду, как будто её набрали в консоли.
* `GetPlayerName( int entity_number )` возвращает имя клиента или NULL.

## Пользовательские сообщения и консольные команды

Сервер отправляет пользовательские сообщения, клиент привязывает их к членам `CHud`. Привязку делают четыре макроса из `cl_util.h`:

```cpp
// в CHud::Init(): подцепить сообщение "Health" в движок
HOOK_MESSAGE( Health );

// один раз на сообщение: свободная функция, которая передаёт сообщение элементу HUD m_Icons
DECLARE_MESSAGE( m_Icons, Health );

// то же для консольных команд
HOOK_COMMAND( "slot1", Slot1 );
DECLARE_COMMAND( m_Ammo, Slot1 );
```

`DECLARE_MESSAGE( y, x )` ожидает член `y` класса `CHud` с методом `MsgFunc_x`, а `DECLARE_COMMAND( y, x )` метод
`UserCmd_x`. Методы объявляются в заголовках макросами из `hud.h`, которые держат сигнатуры в одном месте:

```cpp
class CHudDodIcons : public CHudBase
{
public:
	CHudMsgFunc( Health );		// int MsgFunc_Health( const char *pszName, int iSize, void *pbuf )
	CHudMsgFuncV( InitHUD );	// void MsgFunc_InitHUD( const char *pszName, int iSize, void *pbuf )
	CHudUserCmd( Slot1 );		// void UserCmd_Slot1()
};
```

Читайте сообщение через `BEGIN_READ( pbuf, iSize )` и `READ_BYTE()`, `READ_SHORT()`, `READ_LONG()`, `READ_COORD()`,
`READ_STRING()`. Возвращайте 1, если сообщение обработано.

### Сообщения, которые перехватывает клиент

`AllowSpec`, `AmmoPickup`, `AmmoShort`, `AmmoX`, `BloodPuff`, `CameraView`, `CancelProg`, `CapMsg`, `ClCorpse`, `ClanTimer`,
`ClientAreas`, `CurMarker`, `CurWeapon`, `Damage`, `DeathMsg`, `Frags`, `GameRules`, `GameTitle`, `HLTV`, `HandSignal`, `Health`,
`HideWeapon`, `HudText`, `InitHUD`, `InitObj`, `ItemPickup`, `Logo`, `MOTD`, `MapMarker`, `ObjScore`, `Object`, `PClass`, `PShoot`,
`PStatus`, `PTeam`, `PlayersIn`, `ProgUpdate`, `RandomPC`, `ReloadDone`, `ReqState`, `ResetHUD`, `ResetSens`, `RoundState`,
`SayText`, `Scope`, `ScoreInfo`, `ScoreInfoLong`, `ScoreShort`, `ServerName`, `SetFOV`, `SetObj`, `ShowMenu`, `Spectator`,
`StartProg`, `StartProgF`, `StatusIcon`, `StatusValue`, `TeamNames`, `TeamScore`, `TextMsg`, `TimeLeft`, `TimerStatus`, `Train`,
`UseSound`, `VGUIMenu`, `VoiceMask`, `WaveStatus`, `WaveTime`, `WeapPickup`, `WeaponList`, `WideScreen`, `YouDied`.

Несколько из них (`ScoreInfo`, `ScoreInfoLong`, `ScoreShort`, `Frags`, `ObjScore`, `PStatus`, `PTeam`, `PClass`, `TeamScore`,
`WaveTime`, `WaveStatus`, `CurMarker`, `MapMarker`, `WideScreen`, `ForceCam`, `VGUIMenu`) идут через `DoDViewport` в
`cl_dll/vgui/`, см. [VGUI1 вместо VGUI2](#vgui1-вместо-vgui2).

## Консольные переменные

Все значения это умолчания при регистрации. `A` = сохраняется в `config.cfg` (`FCVAR_ARCHIVE`), `U` = отправляется серверу как
userinfo (`FCVAR_USERINFO`).

### Интерфейс (HUD)

| Cvar | Умолчание | Флаги | Действие |
|------|-----------|-------|----------|
| `cl_hud_health` | 1 | A | Показывать значки здоровья и выносливости. |
| `cl_hud_ammo` | 1 | A | Показывать счётчики патронов. |
| `cl_hud_objectives` | 1 | A | Показывать значки объектов (точки захвата). |
| `cl_hud_objtimer` | 1 | A | Показывать таймер объекта. |
| `cl_hud_reinforcements` | 1 | A | Показывать счётчик подкреплений, когда жизни бесконечны. |
| `cl_hud_msgs` | 2 | A | Серверные сообщения в стиле чата: 0 никаких, 1 только «зашёл/вышел из игры», 2 все. |
| `cl_identiconmode` | 2 | A | Значок команды над игроками: 0 выключен, 1 над игроком, на которого вы смотрите, 2 над всей командой. |
| `hud_centerid` | 1 | A | Центрировать имя цели в строке состояния. |
| `hud_deathnotice_time` | 6 | A | Сколько секунд сообщение об убийстве остаётся на экране. |
| `hud_saytext_time` | 5 | | Сколько секунд строка чата остаётся на экране. |
| `hud_saytext_internal` | 1 | | Внутреннее состояние команды `hud_saytext`: чат включён/выключен. |
| `hud_textmode` | 0 | A | 2 рисует строки HUD шрифтом консоли. |
| `hud_colored` | 0 | A | 1 красит текст после цветовых кодов `^0`..`^9` в именах и чате (HUD и таблица счёта), 0 скрывает коды. |
| `hud_fastswitch` | 0 | A | Выбирать оружие одним нажатием клавиши. |
| `hud_draw` | 1 | A | Рисовать HUD. |
| `hud_allow_hd` | 0 | A | Использовать HD-спрайты HUD (наборы 1280 и 2560) на экране шириной от 1280 пикселей; 0 оставляет спрайты 640. |
| `hud_safearea` | -1 | A | Отступ HUD от каждого края экрана в долях высоты экрана: -1 автоматически (0.03 на сенсорном экране, ничего на мониторе), см. [Отличия от hlsdk-portable](#отличия-от-hlsdk-portable). |
| `hud_capturemouse` | 1 | A | HUD может захватывать мышь. |
| `hud_takesshots` | 0 | A | Делать скриншот в конце каждого раунда. |
| `cl_autoreload` | 1 | A, U | Перезаряжать автоматически, когда обойма пуста. |
| `cl_hudfont` | 1 | A | Зарегистрирована, как в оригинале; клиент её не читает. |
| `dodcredits` | 0 | A | Зарегистрирована, как в оригинале; команда `credits` показывает титры на экране. |

### Карта и наблюдатель

| Cvar | Умолчание | Флаги | Действие |
|------|-----------|-------|----------|
| `_cl_minimap` | 2 | A, U | Состояние карты: 0 скрыта, 1 большая карта посередине экрана, 2 малая карта в углу. Меняется командой `+map`. Карта рисуется только аппаратным рендерером и при FOV 90. |
| `_cl_minimapzoom` | 1 | A | Шаг масштаба малой карты (в 1, 3, 8 раз). Меняется командой `+mapzoom`. |
| `cl_dmsmallmap` | 1 | A | Разрешить малую карту; 0 заставляет `+map` переключать только большую. |
| `cl_dmshowmarkers` | 1 | A | Рисовать метки на карте (ставятся игроками). |
| `cl_dmshowplayers` | 1 | A | Рисовать игроков на карте. |
| `cl_dmshowflags` | 1 | A | Рисовать флаги на карте. |
| `cl_dmshowobjects` | 1 | A | Рисовать объекты на карте. |
| `cl_dmshowgrenades` | 1 | A | Рисовать гранаты, динамит и подобное на карте. |
| `spec_pip` | 1 | | «Картинка в картинке» наблюдателя. `+use` сбрасывает её в 0, как в оригинале. |
| `spec_scoreboard` | 0 | | Показывать таблицу счёта наблюдателю. |
| `spec_drawnames_internal`, `spec_drawcone_internal`, `spec_drawstatus_internal`, `spec_autodirector_internal` | 1 | | Состояние команд `spec_drawnames`, `spec_drawcone`, `spec_drawstatus`, `spec_autodirector`. |

### Эффекты и рендер

| Cvar | Умолчание | Флаги | Действие |
|------|-----------|-------|----------|
| `cl_particlefx` | 2 | A | 0 без частиц, 1 частицы, 2 ещё и дождь, снег и генераторы частиц карты. Нужен аппаратный рендерер. |
| `cl_weatherdis` | 1700 | A | Расстояние в юнитах (высота не считается), до которого вокруг вас создаются частицы вспышек выстрелов, дыма оружия, генераторов частиц карты и подобного (не меньше 100). Дождь и снег создаются вокруг игрока и её не используют. |
| `max_rubble` | 240 | | Максимальное число кусков обломков, живущих одновременно. |
| `cl_numshotrubble` | 5 | A | Максимальное число кусков обломков, которые выбивает попадание пули (случайное число от 0 до этого). |
| `cl_corpsestay` | 10 | A | Сколько секунд труп остаётся после смерти. |
| `cl_dynamiclights` | 1 | A | Динамический свет вспышек выстрелов и взрывов. |
| `cl_bulletejects` | 1 | A | Выбрасывать гильзы из оружия. |
| `cl_drawmodels`, `cl_drawplayermodels` | 1 | A | Рисовать модели / модели игроков. |
| `cl_fog` | 1 | A | 0 выключен, 1 серый линейный туман от `cl_fog_start` до `cl_fog_end` (как в оригинале, по краям экрана немного видно небо), 2 экспоненциальный туман цвета `cl_fog_red/green/blue` (небо закрыто целиком). |
| `cl_fog_start`, `cl_fog_end` | 10, 3500 | A | Расстояния тумана. |
| `cl_fog_red`, `cl_fog_green`, `cl_fog_blue` | 192 | A | Цвет тумана для `cl_fog 2`. |
| `cl_fog_density` | 0.0 | A | Плотность тумана `cl_fog 2`; 0 закрывает вид к `cl_fog_end`. |
| `cl_cutscenes` | 1 | A | Зарегистрирована, как в оригинале; клиент её не читает. |

Туман рисуется через `TriAPI->Fog`, а не прямыми вызовами OpenGL, как в оригинале, поэтому работает с любым рендерером Xash3D.
Под водой он выключен: воду мира и воду с волнистой текстурой (`!`) туманит движок, а `func_water` с обычной текстурой
(`dod_charlie`, `dod_sturm`), которую движок оставляет прозрачной, туманит клиент средним цветом её текстуры. Серое небо и более светлые текстуры это и есть туман: линейный туман от `cl_fog_start` до `cl_fog_end`
(по умолчанию 10 и 3500) смешивает дальние поверхности и небо с серым. В оригинале `cl_fog 1` это туман OpenGL (серый 0.5,
линейный), и только он даёт видимый туман; здесь `cl_fog 1` это тот же серый туман через `TriAPI->Fog`, а `cl_fog 2` делает
экспоненциальный туман цвета `cl_fog_red/green/blue`, который закрывает и коробку неба Xash3D по краям экрана. Оригинал выключает туман, пока показана карта, см. `FOG_MINIMAP_FIX`
в разделе [Исправления багов оригинальной игры](#исправления-багов-оригинальной-игры).

### Перекрестие, вид и ввод

| Cvar | Умолчание | Флаги | Действие |
|------|-----------|-------|----------|
| `cl_dynamic_xhair` | 1 | A | Перекрестие растёт при движении и отдаче. 0 оставляет его неизменным. |
| `cl_xhair_style` | 0 | A | 0 рисует `sprites/crosshairs.spr`, другие значения выбирают перекрестие из `sprites/customXHair.spr`. |
| `cl_vsmoothing` | 0.05 | A | Секунды сглаживания вида на поездах и подъёмниках. |
| `cl_viewbob` | 1 | A | Зарегистрирована, как в оригинале; клиент её не читает. |
| `cl_bob`, `cl_bobcycle`, `cl_bobup` | 0.005, 0.8, 0.5 | A (`cl_bob`) | Покачивание оружия и вида. |
| `cl_chasedist`, `cl_waterdist` | 112, 4 | | Расстояние камеры погони, смещение вида под линией воды. |
| `zoom_sensitivity_ratio` | 1.2 | A | Множитель чувствительности мыши при приближении. |
| `cl_pitchup`, `cl_pitchdown` | 89 | | Пределы наклона вида. |
| `cl_forwardspeed`, `cl_backspeed`, `cl_sidespeed` | 400 | A (первые две) | Скорости клавиш. Реальная скорость берётся из выносливости (`DoDGetSpeed`). |
| `cl_laddermode` | 2 | A | Поведение лестниц Xash3D. |
| `sensitivity`, `m_pitch`, `m_yaw`, `m_forward`, `m_side` | 3, 0.022, 0.022, 1, 0.8 | A | Мышь. |

### Меню VGUI

| Cvar | Умолчание | Флаги | Действие |
|------|-----------|-------|----------|
| `_ah` | 1 | A, U | Зарегистрирована, как в оригинале (userinfo); клиент её не читает. |

Cvar движка `vgui_utf8` и `con_fontscale` / `hud_fontscale` влияют на меню; см. раздел про VGUI.

## Консольные команды клиента

| Команда | Что делает |
|---------|------------|
| `+map` / `-map` | Переключает состояние карты по кругу (`_cl_minimap`). |
| `+mapzoom` / `-mapzoom` | Меняет масштаб малой карты. |
| `+special` / `-special` | Зарегистрирована, как в оригинале; клиент только хранит состояние клавиши. |
| `+score` `+showscores` / `-score` | Показывает таблицу счёта. |
| `+commandmenu` / `-commandmenu` | Открывает командное меню (`commandmenu.txt`). |
| `prone` | Лечь (отправляет серверу `sprone`). |
| `centerview` | Сбросить наклон вида. |
| `credits` | Показать титры на экране. |
| `slot1` ... `slot10`, `slot0` (то же, что `slot10`), `invnext`, `invprev`, `cancelselect` | Выбор оружия. |
| `togglescores` | Показывает таблицу счёта, если она скрыта, и скрывает, если показана. |
| `hud_saytext` | Включает или выключает чат. |
| `spec_mode`, `spec_decal`, `spec_menu`, `spec_help`, `spec_autodirector`, `spec_drawnames`, `spec_drawcone`, `spec_drawstatus` | Наблюдатель. |
| `thirdperson`, `firstperson`, `+camin`, `+camout`, `+camdistance`, ... | Камера от третьего лица. |
| `voice_showbanned` | Состояние голоса игроков. |

## Механики, которые есть только в Day of Defeat

### Разбор entity lump (`dod_camera.cpp`)

Игра отправляет не всё, что нужно карте, поэтому клиент **сам читает entity lump файла BSP**. `DoD_LoadClientEnts( map )`
вызывается в конце `CHud::MsgFunc_InitHUD`. Она загружает lump, разбирает его в пары ключ/значение (`DoD_ProcessEnts`) и
обрабатывает пять классов сущностей:

| Сущность | Что делает клиент |
|----------|-------------------|
| `dod_camera`, `path_corner` | Сохраняются в список; по ним движется кинематографическая камера (`DoD_FindTarget`, `DoD_ReadCameraSettings`). |
| `particle_shooter` | Регистрируется в `CParticleShooter` (до `MAX_SHOOTERS`); флаги описаны в `game_shared/fx_flags.h`. |
| `info_doddetect` | `detect_wind_velocity_x/y` задают общий ветер частиц, `detect_weather_type` выбирает дождь (1) или снег (2), `detect_allies_country` говорит, британцы ли союзники. |
| `env_model` | Статические пропсы без targetname рисует только клиент, см. [Статические пропсы](#статические-пропсы-cclientenvmodel). |

### Кинематографическая камера

Сообщение `CameraView` и событие `EV_DoDCamera` переключают вид на `dod_camera` (применяется FOV камеры, 90, если его нет) и
проигрывают затемнения экрана (`DoD_ScreenFades`). Сообщение `WideScreen` включает и выключает широкоэкранное состояние
(оригинал не рисует полос).

### Карта (`dod_map.cpp`, `view.cpp`, `tri.cpp`)

Карта это **не спрайт**. Движок рендерит мир второй раз сверху: `V_CalcNormalRefdef` запрашивает второй вид (`nextView`),
ставит `g_iOnlyClientDraw` и viewport из `GetMapBounds()`; затем `HUD_DrawTransparentTriangles` рисует значки объектов и сущности
(`CHudDoDMap::DrawOverview`) вместо тумана и частиц. Движок должен учитывать `nextView`, иначе карта не появится. Данные
обзора (масштаб, начало координат, слои высот) берутся из `overviews/<карта>.txt`, того же файла, что использует карта
наблюдателя.

### Объекты (`dod_objectives.cpp`)

`CObjectiveIcons` рисует точки захвата над миром и в HUD: владельца, прогресс захвата (`StartProg`, `ProgUpdate`, `CancelProg`),
число игроков внутри (`PlayersIn`), таймеры (`TimerStatus`, `WaveTime`). Значки размещаются проекцией начала координат точки
на экран (`CalcIconLocations`, `ScreenToWorld`).

### Статические пропсы (`CClientEnvModel`)

Карты расставляют пропсы (деревья, сено, машины, зенитки) сущностями `env_model`. В Day of Defeat **статические никогда не
отправляются сервером**: `env_model` без `targetname`, не «изначально выключенный», существует только в entity lump файла BSP,
и клиент рисует его сам (в `dod_merderet` их 46). `env_model` с `targetname` это обычная серверная сущность, её клиент не трогает.
У моделей нет коллизии, мапперы ставят вокруг них clip-браши.

1. **Разбор.** `Parse_env_model` (вызывается из `DoD_ProcessEnts`, см. выше) читает `model`, `body`, `origin`, `angles`,
   `spawnflags`, `m_iAction_On` (больше 0 делает модель анимированной) и `m_iszSequence_On` (имя анимации).
2. **Хранение.** `CClientEnvModel::AddEnvModel` хранит до `MAX_ENV_MODELS` (192) моделей: загружает модель, находит анимацию по
   имени (`GetSequence`, анимация 0, если имя неизвестно). `SF_ENVMODEL_DROPTOFLOOR` (2) трассирует вниз от начала координат до
   -8000 хуллом 2 и ставит модель на пол, `SF_ENVMODEL_ANIMATION` (0x10) зацикливает анимацию. Список очищается при загрузке карты.
3. **Рисование.** Рендереру нужно рисовать сущности, а не список, поэтому `CClientEnvModel::Think` держит одну **временную
   сущность-прокси** (`models/p_stick.mdl`, флаги `FTENT_PERSIST | FTENT_CLIENTCUSTOM | FTENT_SCALE`, `entityType = 4`). Её
   callback `EV_EnvModelCallback` каждый кадр перемещает её к локальному игроку (или к камере наблюдателя), так что она никогда
   не отсекается. Когда `CStudioModelRenderer::StudioDrawModel` получает сущность с `entityType & 4`, он рисует **вместо неё все
   модели списка**: бокс анимации (`bbmin`/`bbmax`, сдвинутые в начало координат) проверяется через `BoxInPVS`, видимая модель
   рисуется `StudioDrawCurrentEntity`, а в конце сущность восстанавливается.
4. **Xash3D.** Движок освобождает каждую временную сущность, когда проходит её время `die` (через 0.75 секунды после
   выделения), даже с `FTENT_PERSIST`, и отдаёт слот следующему эффекту. Поэтому callback каждый кадр ставит `die` на секунду
   вперёд, а `Think` создаёт новый прокси, когда старый пропал или слот теперь принадлежит другому эффекту (это видно по указателю
   callback). Без этого пропсы исчезают примерно через секунду.

Чтобы добавить пропс, который рисует клиент: поставьте `env_model` без `targetname`, задайте `model` и, для анимированного,
анимацию и `m_iAction_On`.

### Окружение

* **Туман**: `dod_fog.cpp`, см. cvar выше.
* **Дождь и снег**: `HUD_DrawTransparentTriangles` вызывает `UpdateRain` (каждые 0.3 секунды, 350 попыток в пределах
  650 юнитов) или `UpdateSnow` (каждые 0.7 секунды, 150 попыток в пределах 400 юнитов) из `tri.cpp`, когда `cl_particlefx` равна 2,
  а рендерер аппаратный (`g_iWeatherType` приходит из `info_doddetect`). Попытка берёт случайную точку на 100–300 юнитов над
  игроком, трассирует вверх до высоты 8000 и создаёт частицу только там, где поверхность, останавливающая трассу, это небо (её
  текстура начинается с `sky`). `CWeatherManager` из `weather.cpp` хранит спрайты (дождь, снежинка, брызги, круги на воде) и
  создаёт частицы (`CreateRainParticle`, `CreateSnowParticle`); капля, упавшая на пол, делает брызги. Текстура ищется вдоль
  всей линии трассы, а не от её конечной точки: конечная точка трассы игрока лежит на 1/32 юнита перед поверхностью, и найдёт
  ли поиск Xash3D поверхность из неё, зависит от округления float.
* **Частицы**: `particleman/` это оригинальный менеджер частиц. Он собирается **внутрь** клиента (отдельной библиотеки нет) и
  загружается через `CL_LoadParticleMan`. Классы частиц DoD находятся в `tri.cpp` / `tri.h` (`CDoDParticle`, `CDoDRocketTrail`,
  `CDoDDirtExploDust`, `CDoDSnowFlake`, ...).
* **Трупы**: `EV_RoundReset`, `CreateCorpse`, `HitBody`, `RemoveBody` в `ev_dod.cpp` хранят мёртвые тела
  (`g_DeadPlayerModels[MAX_PLAYERS]`) как временные сущности с флагами `FTENT_CORPSE` и `FTENT_BODYSTATIC`.

### События

Клиент регистрирует 49 событий в `Game_HookEvents` (`cl_dll/dod/dod_events.cpp`) в порядке оригинала:
`events/weapons/*.sc` для каждого оружия (colt, luger, garand, thompson, mp44, ..., mortar, melee) и
`events/misc/*.sc` / `events/effects/*.sc` для поезда, боли, свиста пуль, голосов (`usvoice`, `gervoice`), перезапуска/сброса
раунда, камеры, дыма, крови, струи крови, трассеров, пузырей, взрыва, дождя искр, bodydamage, каски, перегрева, следа ракеты и
мины миномёта. Обработчики находятся в `ev_dod.cpp`. Эффекты попаданий в поверхности (земля, песок, трава, дерево, стекло,
листва, снег, плитка, металл, вода) выбирают материал из `pm_shared/pm_materials.h`.

### Стойка и состояние развёртывания

Сервер отправляет состояние игрока в `entvars_t::iuser3` (`g_iUser3` на клиенте) и в первой компоненте `vuser1`
(`g_iVuser1x`). У значений есть имена в `cl_dll/dod_shared.h`:

| Имя | Значение | Смысл |
|-----|----------|-------|
| `STANCE_PRONE` | 1 | Лёжа. |
| `STANCE_PRONE_DEPLOYED` | 2 | Лёжа с развёрнутыми сошками. |
| `STANCE_MORTAR` | 3 | Миномёт развёрнут. |
| `SANDBAG_DEPLOYED` | 2 | Оружие развёрнуто на мешке с песком (`vuser1.x`). |

### Рендер моделей

DoD не использует стандартный рендерер HL. `CStudioModelRenderer` держит **кэш костей** (хеш-таблицу по имени кости), чтобы
оружие и модели `MOVETYPE_FOLLOW` можно было прикреплять к кости другой модели. `CGameStudioModelRenderer` анимирует игроков:
походку (`gaitsequence`), поворот торса и ног, смешивание наклона по девяти направлениям и позы для сошек и мешка с песком
(анимации `bipod_*`, `sandbag_*`). P-модель оружия в руках подменяется по событиям 7000 / 7002 (`leftreload`). Модель от
первого лица не рисуется, пока игрок приближает (FOV 89 и меньше), вместо неё `CHudScope` рисует спрайт прицела.
`StudioDrawModel` также рисует статические пропсы `env_model` карты, см. [Статические пропсы](#статические-пропсы-cclientenvmodel).

### Прочие системы

* **Оптический прицел** (`scope.cpp`): снайперский прицел рисуется через Tri API четырьмя четырёхугольниками.
* **Миномёт** (`mortarhud.cpp`): HUD миномёта с кэшем баллистической траектории. Этот класс в игру не вошёл; код сохранён,
  как в оригинале.
* **Перекрестие** (`dod_crosshair.cpp`): перекрестие оружия с точностью из `P_WpnInfo` (`dlls/dod_shared.cpp`).
* **Значки** (`dod_icons.cpp`): здоровье, выносливость, значки объектов и зон; `ShowHideWeapons`.
* **`CHudDoDCommon`** (`dod_common.cpp`): `GameRules`, `CameraView`, `prone` и опускание оружия, когда вы падаете или уходите с экрана.
* **Локализация** (`vgui/dod_localize.cpp`): читает `resource/dod_english.txt` и `valve_english.txt` и заменяет `#Токены`.
* **Серверные таблицы** (`dlls/dod_shared.cpp`): названия оружия, информация о классах, файлы голосов, значки меток карты.

## Предсказание оружия

Серверный код оружия (`dlls/wpn_shared/*.cpp`) компилируется в клиент и выполняется для локального игрока. Связующий код
находится в `cl_dll/dod/`:

* `dod_baseentity.cpp`: пустые тела серверных методов, с которыми линкуются классы оружия.
* `dod_weapons.cpp`: цикл предсказания (`HUD_InitClientWeapons`, `HUD_WeaponsPostThink`): статический пул объектов оружия и
  один локальный `CBasePlayer`.
* `dod_events.cpp`: `Game_HookEvents` и объявления обработчиков `EV_*`.
* `dod_objects.cpp`: клиентские лучи и объекты (`Game_AddObjects`).

Файлы в серверном стиле подключают `extdll.h`, который приносит `dlls/vector.h`, и **не должны** подключать `hud.h` (он
приносит `cl_dll/util_vector.h`, второй класс `Vector`). К HUD они обращаются через функции, объявленные в `com_weapons.h` и
определённые в `com_weapons.cpp`: `HUD_GetRoundState`, `HUD_SetRecoil`, `HUD_SetScope`, `HUD_SendWeaponAnim`, `HUD_PlaySound`
и так далее. Добавьте туда функцию, если предсказанию нужен ещё один кусок HUD.

Класс оружия возвращает свою группу из `Classify()`: `CLASS_MELEE`, `CLASS_GRENADE`, `CLASS_GRENADE_EX`, `CLASS_PISTOL`,
`CLASS_RIFLE`, `CLASS_SCOPED_RIFLE`, `CLASS_SMG`, `CLASS_MACHINEGUN` (оружие с сошками), `CLASS_ROCKET` (`dod_shared.h`).

## VGUI1 вместо VGUI2

Day of Defeat 1.3 рисует меню на **VGUI2**: `vgui2::Panel`, раскладки в файлах KeyValues `.res`, `ILocalize`, `ISurface`,
HTML-элемент и `IViewPort` из `game_controls`. В Xash3D FWGS нет VGUI2, а исходников оригинальных панелей нет. Поэтому всё в
`cl_dll/vgui/` это **не реверс 1:1** оригинального кода. Это замена VGUI2, построенная на **freevgui**, VGUI1-совместимой
библиотеке, которая идёт с hlsdk-portable (`vgui.dll` / `libvgui.so`).

Что даёт оригинал и что этот код сохраняет: раскладки (игра поставляет файлы `.res`, и клиент их читает), логику переходов (какое
сообщение открывает какую панель, какую команду отправляет кнопка), логику, увиденную в IDA (сортировка таблицы счёта,
доступность классов, три состояния GUI наблюдателя), цвета и шрифты `ClientScheme.res` и внешний вид, снятый по скриншотам
оригинала. Чего он не сохраняет: никакого кода VGUI2. Для каждой службы VGUI2, на которую опираются панели, здесь есть небольшая
замена.

### Что чем заменено

| В оригинале (VGUI2) | Здесь | Файлы |
|---------------------|-------|-------|
| `IViewPort` / `IDoDViewPort` из game_controls: корень всех панелей и получатель пользовательских сообщений | `DoDViewport`, наследник `TeamFortressViewport` из VGUI1, плюс интерфейсы `IDoDViewPort` и `IDoDViewPortMsgs`. HUD вызывает его через `gDoDViewPortInterface`; порядок методов в `idodviewport.h` совпадает с порядком vtable оригинала. | `dodviewport.*`, `idodviewport.h`, `idodviewportmsgs.h`, `dodviewport_interface.cpp` |
| `LoadControlSettings( "Resource/UI/X.res" )` | `CDoDKeyValues` разбирает файл, `CDoDResPage` создаёт элементы | `dodkeyvalues.*`, `dodrespage.*` |
| `ImagePanel`, `ProgressBar`, `RichText`, `Label`, `MouseOverPanelButton` | `CDoDImagePanel`, `CDoDProgressBar`, текстовый элемент с полосой прокрутки, `vgui::Label`, `CDoDButton` | `dodrespage.*`, `dodbutton.*` |
| `ScrollBar` и панель прокрутки | `CDoDScrollPanel` с кнопками-стрелками оригинала (без ползунка), колесо мыши | `dodscrollpanel.*` |
| HTML-элемент (браузер за MOTD) | `dodhtml`, небольшой движок HTML и CSS | `dodhtml.*` |
| `SectionedListPanel` таблицы счёта | `ScorePanel` сама рисует заголовок, строки команд и строки игроков | `dodclientscoreboard.*` |
| `ClientScheme.res` (шрифты, цвета) | Константы и таблица шрифтов | `dodmenu.*` |
| `vgui2::localize()` (`ILocalize`) | `DoD_FindLocalized`, `DoD_ConstructLocalized` | `dod_localize.*` |
| Рисование текста `vgui2::surface()` в HUD | `CHudVGUI2Print`, рисует шрифтом консоли движка | `../hud_vgui2print.cpp` |

### Панели

| Панель | Раскладка игры | Примечания |
|--------|----------------|------------|
| Меню команд `CDoDTeamMenu` | `Teammenu.res` | Пять кнопок с командами `jointeam`, списки игроков при наведении мыши, описание карты с полосой прокрутки. |
| Меню классов `CDoDClassMenu` | `Classmenu_Allies`, `_Allies_Brit`, `_Allies_Para`, `_Axis`, `_Axis_Para` и `Classes/*.res` | Кнопки следуют маске классов от сервера, заполненный класс затемнён. Страница класса (картинка, пять полос, описание) открывается при наведении мыши. |
| MOTD `CDoDMOTD` | `MOTD.res` | Страница сервера проходит через `dodhtml`. |
| Таблица счёта `ScorePanel` | `ScoreBoard.res` | Окно 444x360, команды и наблюдатели по секциям, цвета команд. |
| GUI наблюдателя `CDoDSpectatorGUI` | `Spectator.res`, `BottomSpectator.res` | Три состояния (скрыт, имя игрока, нижняя панель со списками). Списки: параметры, камера, игроки. |
| Текстовое окно `CDoDTextWindow` | `TextWindow.res` | Справка наблюдателя и описание карты. |
| Панель подсказок `CHintPanel` | `HintPanel.res` | Сообщения `HudText` с флагом подсказки. |
| Панель миномёта `CMortarPanel` | `MortarPanel.res` | Класса нет в игре, восстановлена из бинарника для полноты. |
| Широкий экран | | Отложено: оригинал для него ничего не рисует. |

Меню открывается так же, как в оригинале. Сервер отправляет `VGUIMenu` с идентификатором (2 команда, 4 брифинг, 5 вступление,
10..14 меню классов, 15 миномёт), `DoDViewport::ShowVGUIMenu` создаёт панель по её раскладке, а кнопки отправляют команды,
записанные в раскладке (`jointeam`, `cls_*`, `vguicancel`).

### Загрузчик раскладок

Файлы `.res` **читаются из каталога игры во время работы**, те же файлы, что читает VGUI2 (`dod/resource/UI/*.res`,
`dod/resource/classes/*.res`). Измените позицию, цвет или команду в файле, и панель последует за ним; код только создаёт
элементы. `CDoDResPage` знает `Label`, `ImagePanel`, `ProgressBar`, `RichText`, `Button`, `DoDButton` и
`MouseOverPanelButton`; остальные элементы (`Frame`, `Panel`, `Menu`) лишь хранят свой прямоугольник.

Раскладки заданы в 640x480. Они масштабируются по **высоте** экрана по обеим осям (`YRES`), как это делает оригинал, а панель
центрируется, так что экран 16:9 получает боковые поля и не растягивается.

### Шрифты, цвета и кодировка текста

* Шрифты те же, что в `ClientScheme.res` (`ClassMenuDefault`, `ClassMenuTitleFont`, `ClassMenuBoldFont`,
  `ClassMenuBodyFont`, `Default`, `DefaultVerySmall`), создаются через freevgui с размером, масштабированным по высоте экрана.
  VGUI2 рисует текст примерно на 12% меньше, чем VGUI1 при той же высоте, поэтому размер умножается на `DODMENU_FONT_SCALE`
  (0.88; 0.84 для `Default`), измеренный по скриншотам 1920x1200.
* Системные шрифты у freevgui есть только в Windows (GDI). `platform/posix/font.cpp` их не делает, и каждый шрифт, созданный
  по имени, превращается в его отладочный шрифт: квадраты с шестнадцатеричными кодами символов вместо букв (это было видно на
  Android). `vgui/dod_fontplat.cpp` это бэкенд для остальных платформ на `stb_truetype` (заголовок из `3rdparty/mainui_cpp/font`) и
  TrueType-файлах из extras движка: `gfx/fonts/tahoma.ttf` для каждой гарнитуры и `FiraSans-Regular.ttf` для «Trebuchet MS»,
  который использует и главное меню. Размеры следуют `CreateFont`: положительная высота это ячейка, отрицательная это em
  (`dodhtml.cpp` просит em); вес от 600 это размытие на один пиксель, а курсив это наклон, так как в файлах таких начертаний
  нет; подчёркивание, зачёркивание и поворот не поддерживаются. Файл компилируется отдельно как объектная библиотека
  `dodfont` (заголовки freevgui и оригинальные заголовки VGUI не могут встретиться в одном файле), а его объекты идут в клиент,
  который линкер берёт раньше `libvgui.a`, так что заглушка freevgui никогда не подтягивается; загрузчик файлов движка клиент
  передаёт ему в `VGui_Startup`. Шрифт этого бэкенда никогда не равен null и загружает свой файл при первом использовании (до
  этого у него метрики его размера, и он ничего не рисует), а freevgui никогда его не переиспользует (`equals` всегда false).
  Нужно и то и другое: при статической freevgui движок запускает её и freevgui создаёт шрифты по умолчанию своей схемы (Arial 20
  и 12, FixedSys 18, Marlett 16) до того, как клиент запустится и сможет передать загрузчик; шрифт, не созданный там,
  становится отладочным шрифтом freevgui (квадраты с шестнадцатеричными кодами), а его сравнивают только по высоте, поэтому
  каждый последующий шрифт с такой высотой берёт именно его (при `hud_scale` 2 шрифт заголовков меню имеет высоту 20). Шрифт,
  занявший старый, к тому же не получает номера (-1) и делит кэш глифов поверхности со всеми другими такими шрифтами, поэтому
  после `retry` при уже виденном размере весь текст рисовался глифами того шрифта, который был нарисован первым. Это работает со
  статической freevgui из CMake (Android и платформы ARM); freevgui как разделяемая библиотека сохраняет свою заглушку, а waf её
  не собирает (символ `DOD_FONTPLAT` задаёт только CMake).
* Цвета это константы `DODCOLOR_*` в `dodmenu.h`. Учтите, что альфа в VGUI1 это прозрачность: 0 означает непрозрачный.
* VGUI1 рисует строку байт за байтом в однобайтовой кодировке. Локализация в UTF-8, поэтому для меню текст преобразуется в
  Latin-1 (`DoD_CodePointToLatin1`), если cvar движка `vgui_utf8` не равна 1, а тогда он остаётся UTF-8.

### Локализация

`dod_localize.cpp` это замена `ILocalize`. Он читает файлы KeyValues в UTF-16LE `resource/valve_english.txt` (базовая игра), а
затем `resource/dod_english.txt` (токен из позднего файла заменяет такой же токен раннего), использует `titles.txt` как запасной
вариант и заменяет `%s1` .. `%s4` в формате аргументами сообщения. Им пользуются и панели, и HUD: `DoD_FindLocalized( "#Токен" )`,
`DoD_ConstructLocalized( ... )`.

### Текст HUD: `CHudVGUI2Print`

`CHudVGUI2Print` **не является оригинальной реализацией**. В оригинале он рисует локализованный текст шрифтами VGUI2 через
`vgui2::surface()` и `vgui2::localize()`. Код HUD игры вызывает его (центральные сообщения, чат, текстовые меню, таймеры), поэтому
класс сохраняет **интерфейс оригинала**, и вызывающий код остаётся таким, каким его восстановили, но тело новое: текст рисуется
**шрифтом консоли движка** (`pfnDrawConsoleString`).

| Функция | Что делает здесь |
|---------|------------------|
| `DrawVGUI2String( token, x, y, r, g, b )` | Ищет токен (`DoD_FindLocalized`, сам токен, если он неизвестен), рисует строку, возвращает x, где она закончилась. `x == -1` центрирует по горизонтали, `y == -1` по вертикали. |
| `DrawVGUI2StringReverse( token, x, y, ... )` | То же, но строка заканчивается в `x` (выравнивание по правому краю). Возвращает x, где она начинается. |
| `DrawLocalizedString`, `DrawLocalizedStringReverse` | Рисуют уже локализованную строку (оригинал принимает строку `wchar_t`). |
| `VGUI2HudPrint( token, x, y, r, g, b )` | Показывает токен 4 секунды из `Draw`. Неизвестные токены не показываются. |
| `VGUI2HudPrintArgs( token, s1, s2, s3, s4, x, y, r, g, b )` | То же, с подставленными `%s1` .. `%s4`. Неизвестные токены показываются как есть. |
| `GetHudFontHeight`, `GetStringSize` | Метрики шрифта консоли. |

У текста есть чёрная тень в один пиксель. Его используют `TextMsg` (`print_center`), строки чата (`CHudSayText`), текстовые меню
(`CHudMenu`), обратный отсчёт клановой игры (`#Clan_time_remaining`, `#Clan_match_live`), текущая метка карты, надпись разминки
клана и подсказка «MG reload». Поскольку это шрифт консоли, размер и вид следуют настройкам шрифта движка (например
`con_fontscale`), а не шрифтам `ClientScheme.res`, и ширины отличаются от оригинала. `hud_textmode 2` заставляет более старую
`DrawHudString` использовать тот же шрифт.

Чтобы вывести из HUD новое локализованное сообщение, добавьте токен в `dod_english.txt` и вызовите `VGUI2HudPrint` с ним.

### Что не восстановлено

* Правый щелчок по строке таблицы счёта (наблюдать за этим игроком) и значок голоса рядом с именем.
* Картинка баннера HLTV (она пуста, пока сервер HLTV не отправит `DRC_CMD_BANNER`) и окно `inset`.
* Точная подсветка записи под мышью в списках наблюдателя (цвет взят из схемы, скриншота оригинала нет).
* HTML в MOTD: картинки, ссылки и скрипты. В VGUI1 нет браузера, `dodhtml` раскладывает текст, заголовки, списки, таблицы и `<style>`.

### Заметки для авторов модов

* Чтобы изменить вид меню, сначала правьте его `.res`.
* Новая панель: класс в `cl_dll/vgui/`, который строит `CDoDResPage` по своей раскладке, ветка в `DoDViewport::ShowVGUIMenu` и, если
  её открывает сервер, новый идентификатор в перечислении `VGUIMenu` из `dodviewport.h`.
* `vgui/vgui_*.cpp` это часть freevgui, которая должна оставаться внутри клиента (менеджер схем, пользовательские объекты,
  `vgui_int.cpp`, создающий viewport).
* Не используйте STL (`std::string`, `std::vector`, `std::map`) в клиенте: пользуйтесь `CUtlString`, `CUtlVector` и `CUtlHashMap`
  из MiniUTL. Не `CUtlMap` и не `CUtlOrderedMap`: у функтора сравнения `CUtlMap` есть только `operator!`, поэтому `Assert( m_LessFunc )`
  из MiniUTL не компилируется с `assert` из NDK и glibc при включённых assert (MSVC его принимает), что ломает Debug-сборки для
  Android и Linux; MiniUTL это чужой подмодуль, и его не патчат. `utlhashmap.h` не подключает `miniutl.h`, подключайте
  `utlstring.h` раньше него. У них нет подстроки или поиска с позиции, для этого в `dodhtml.cpp` есть небольшие помощники.
  `CUtlString::Append` выделяет память при каждом вызове, текст, который строится посимвольно, сначала собирайте в
  `CUtlVector<char>`.

## Extras и главное меню

Главное меню Xash3D это отдельная библиотека `menu.dll`, которую движок загружает из `<gamedir>/cl_dlls/` раньше собственной.
`BUILD_MAINUI` (CMake, включён по умолчанию) собирает `3rdparty/mainui_cpp` и устанавливает его рядом с клиентом. Шрифты меню
вне Windows рисуются через stb_truetype, FreeType не нужен. Отличие от меню движка: для игры с `type "multiplayer_only"` в
`liblist.gam` (Day of Defeat) в главном меню нет New Game, Load Game и Hazard Course, а кнопки ниже закрывают разрыв, тогда как
Half-Life показывает их серыми.

Extras (`3rdparty/dod13client-extras`) это файлы, которые движок ищет в каталоге игры:

| Путь | Что это |
|------|---------|
| `gfx/shell/*.bmp` | Картинки главного меню в стиле оригинальной игры: `btns_main.bmp` (атлас кнопок, 3 состояния по 156x26 на каждую кнопку), `btn_*.bmp` (кнопки, которые добавил Xash3D: сенсорное управление, геймпад, гироскоп, избранное), `head_*.bmp` (баннеры меню), мелкие элементы управления, `conback.bmp` (фон консоли: картинка меню Day of Defeat Beta, затемнённая и сжатая до той части изображения, которая видна на экране 16:9), `strings.lst` (тексты меню; он задаёт ссылку кнопки How to Play на страницу Day of Defeat в Steam). Индекс палитры 0 у `btns_main.bmp` должен быть чёрным: меню заполняет им свободное место атласа. |
| `touch.cfg`, `touch_presets/touch_whamer.cfg`, `touch/gfx/*.png` | Сенсорное управление. `touch_presets/touch_whamer.cfg` это раскладка с командами Day of Defeat (`prone`, `+speed` для спринта, `+use`, `slot1..slot5`, `dropammo`, `dropobject`, `+map`, `+commandmenu`, ...); настройки сенсорного управления в меню перечисляют `touch_presets` и копируют применённый пресет в `touch_profiles`. `touch.cfg` это то, что движок читает по умолчанию: в нём раскладка движка по умолчанию в формате, который движок пишет сам, и в конце строка, выполняющая пресет, а затем возвращающая `touch_config_file` в `touch.cfg`. Пресет ставит его на свой профиль, которого нет, пока игрок ничего не изменил, поэтому без последней строки следующий запуск не нашёл бы профиль и взял бы раскладку движка. Изменения игрока сохраняются в `touch.cfg` каталога игры, который главнее упакованного. Текстуры кнопок лежат в `touch/gfx`. |
| `userconfig.d/userconfig.cfg` | Настройки, от которых зависит клиент. Движок выполняет `userconfig.d/*.cfg` после `config.cfg` при каждом запуске. |
| `addons/yapb/data/graph/*.graph`, `addons/yapb/conf/ann/*.ann` | Графы ботов для карт игры и разметка карт (места для снайпера, для приседания, для стрельбы по разрушаемому объекту), с ручными правками графов. Боты читают их через файловую систему движка, то есть из архива. |

CMake упаковывает весь каталог в `extras.pk3` (пользовательская цель `generate_extras`, zip-архив, сделанный через
`cmake -E tar`) и устанавливает его в `<GAMEDIR>/`, waf делает то же, поэтому архивы CI содержат `dod/extras.pk3`. Конфиги ботов
(`3rdparty/yapb/cfg/addons/yapb`: `yapb.cfg`, имена, сложность, переводы) попадают в тот же архив из подмодуля; файл extras с тем
же путём заменяет конфиг. На Android каталог добавляется в assets APK в `android/app/build.gradle`. Если каталога нет, сборка идёт
дальше без extras.

## Отличия от hlsdk-portable

* Оружие HL, монстры и меню VGUI1 TF удалены; серверного кода нет.
* `CHudHealth` удалён; здоровье рисует `CHudDodIcons`, а сообщение `Damage` идёт в `CHud::MsgFunc_Damage`, как в оригинале.
* `CHudBattery`, `CHudFlashlight`, `CHudGeiger`, `CHudAmmoSecondary` и `HistoryResource` удалены.
* `CHudMOTD` и `CHudScoreboard` удалены; MOTD и таблица счёта есть только в виде панелей VGUI, как в оригинале.
* `pm_shared` это код Day of Defeat: положение лёжа, сошки, миномёт, прыжок на выносливости, материалы и звуки шагов DoD. Он собирается как C++ (в hlsdk-portable это C): `vec3_t` это класс `Vector`, параметры, которые изменяет функция, это `Vector &`, а `pm_math.cpp` это единственная реализация векторной математики (`Length`, `VectorMA`, `VectorNormalize`, `AngleVectors` и другие), копии из `util.cpp` удалены.
* STL в клиенте нет, вместо него MiniUTL, а CMake собирает проект как C++11 (MiniUTL нужен `static_assert`).
* Вид как в DoD: только боковое покачивание, второй вид для карты, камера смерти, наклон миномёта.
* В вводе есть проверки кнопок DoD (`DoDHandleButtons`) и скорость от выносливости (`DoDGetSpeed`).
* `input_xash3d.cpp` ограничивает вид развёрнутого оружия по рысканию до +-45 градусов и по тангажу до +-20 градусов.
* Безопасная область экрана (`hud_safearea.cpp`): вырез, скруглённые углы и рамки телефона съедают части HUD, находящиеся в углах. Движок сообщает безопасную часть окна как `WindowInsets` (части окна слева, сверху, справа и снизу, `gMobileEngfuncs->pfnGetNativeObject`; это только вырез, не углы), а клиент добавляет отступ для углов: cvar `hud_safearea` это отступ от каждого края в долях высоты экрана, `-1` (умолчание) это автоматически, 0.03 на сенсорном экране (`touch_enable`) и ничего на мониторе; для каждого края берётся большее из выреза и отступа. Функции рисования `gEngfuncs` (`FillRGBA`, `FillRGBABlend`, `SPR_Draw*`, `SPR_EnableScissor`, `DrawCharacter`, `DrawConsoleString`) заменены такими, которые прибавляют к позиции смещение текущего якоря, так что код элементов не меняется: `CHud::Redraw` ставит якорь элемента (`CHudBase::m_iSafeAnchor`, края `SAFE_LEFT`, `SAFE_RIGHT`, `SAFE_TOP`, `SAFE_BOTTOM`; элементы, сидящие у края, задаются в `CHud::Init`), а часть элемента, сидящая у другого края, ставит свой якорь через `CSafeAnchor` (метки у правого края в середине экрана, ствол пулемёта, список оружия, таймер подкреплений). Вне HUD якорь равен `SAFE_NONE`, и без выреза и без отступа все смещения равны 0. Элементу, сидящему у края и добавленному позже, нужен свой якорь. `_window_insets "left top right bottom"` движка (в пикселях) задаёт вырез для проверки на мониторе.
* Миникарта это второй вид рендерера, и её прямоугольник задан в пикселях экрана, а не HUD: при `hud_scale` у HUD виртуальный экран, `ScreenWidth` меньше окна. `V_GetMapViewport` в `view.cpp` масштабирует прямоугольник из `CHud::GetMapViewBounds` (миникарта, сдвинутая от угла безопасной областью; наложения используют `GetMapBounds` и сдвигаются своими якорями) в отношении ширины вида к `ScreenWidth`. `hud_scale` это cvar движка с защёлкой (`FCVAR_LATCH`), новое значение применяется при повторной загрузке карты (`retry`). Границы карты не хранятся с `VidInit`: `GetMapBounds` строит их заново всякий раз, когда размер экрана HUD не тот, для которого они были построены; построенные один раз границы оставались в пикселях старого размера, и при масштабе выше они уносили миникарту за экран.
* Стик сенсорного экрана и геймпада (`IN_ClientMoveEvent`) двигает со скоростью игры, `DoDGetSpeed()`, пропорционально отклонению, как клавиши `CL_CreateMove` (220 шагом, 330 с `+speed`, `spd - 45` вбок с `+speed`, меньше при выносливости, лёжа и с развёрнутым оружием), и ограничен ею. Раньше он использовал `cl_forwardspeed` из Half-Life (400), что больше, чем разрешает идти сервер, поэтому игрок всегда бежал, а `V_DriftPitch` (начинает центрировать вид, когда `forwardmove` достигает `cl_forwardspeed`) притягивал вид к горизонту, пока стик был отклонён до упора.
