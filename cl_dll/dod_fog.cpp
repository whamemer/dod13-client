/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*
*	This product contains software technology licensed from Id
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc.
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
//
// dod_fog.cpp
//
// the fog of the client, it is drawn in HUD_DrawTransparentTriangles
//

#include <string.h>

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "triangleapi.h"
#include "r_studioint.h"
#include "com_model.h"

#include "tri.h"

extern engine_studio_api_t IEngineStudio;
extern vec3_t v_origin;

extern cvar_t *cl_fog_density;
extern cvar_t *cl_fog_start;
extern cvar_t *cl_fog_end;
extern cvar_t *cl_fog;
extern cvar_t *cl_fog_red;
extern cvar_t *cl_fog_green;
extern cvar_t *cl_fog_blue;

extern int g_iOnlyClientDraw;

// The fog under a water that the engine does not fog. Xash3D FWGS takes the fog under the water only from the warping
// surfaces (the '!' textures, their palette gives the color and the density); a func_water with a plain texture (dod_charlie,
// dod_sturm, purewater of dod_chemille) gets no fog and the view under it is as clear as above it. The client fogs it with
// the average color of the texture of the water and a density like the waters of the engine
namespace
{

const float WATER_FOG_DENSITY = 0.002f;

char s_szWaterLevel[64];
char s_szWaterTexture[16];
float s_flWaterColor[3];

int ReadInt( const byte *p )
{
	int i;

	memcpy( &i, p, sizeof( i ) );

	return i;
}

// The average color of a texture of a WAD3 file, false when the file or the texture is not there
bool TextureColorFromWad( const char *pszWad, const char *pszTexture, float *pflColor )
{
	int iLength = 0;
	byte *pFile = gEngfuncs.COM_LoadFile( pszWad, 5, &iLength );
	bool bFound = false;

	if( !pFile )
		return false;

	if( iLength > 12 && !memcmp( pFile, "WAD3", 4 ) )
	{
		int iLumps = ReadInt( pFile + 4 );
		int iDirectory = ReadInt( pFile + 8 );

		for( int i = 0; i < iLumps && !bFound; i++ )
		{
			const byte *pLump = pFile + iDirectory + i * 32;

			if( iDirectory < 0 || iDirectory + ( i + 1 ) * 32 > iLength )
				break;

			char szName[17];

			memcpy( szName, pLump + 16, 16 );
			szName[16] = '\0';

			if( stricmp( szName, pszTexture ) )
				continue;

			// the miptex: the name, the width, the height and the offsets of the four mips, the palette after the last one
			int iOffset = ReadInt( pLump );

			if( iOffset < 0 || iOffset + 40 > iLength )
				break;

			const byte *pMip = pFile + iOffset;
			int iWide = ReadInt( pMip + 16 );
			int iTall = ReadInt( pMip + 20 );
			int iPixels = ReadInt( pMip + 24 );
			int iPalette = ReadInt( pMip + 36 ) + ( iWide / 8 ) * ( iTall / 8 ) + 2;

			if( iWide <= 0 || iTall <= 0 || iOffset + iPixels + iWide * iTall > iLength || iOffset + iPalette + 768 > iLength )
				break;

			const byte *pPalette = pMip + iPalette;
			double flSum[3] = { 0, 0, 0 };

			for( int p = 0; p < iWide * iTall; p++ )
			{
				const byte *pColor = pPalette + pMip[iPixels + p] * 3;

				flSum[0] += pColor[0];
				flSum[1] += pColor[1];
				flSum[2] += pColor[2];
			}

			for( int c = 0; c < 3; c++ )
				pflColor[c] = (float)( flSum[c] / ( iWide * iTall ) );

			bFound = true;
		}
	}

	gEngfuncs.COM_FreeFile( pFile );

	return bFound;
}

// The average color of a texture of the map: the WADs are the ones of the key "wad" of the worldspawn, by their names
// in the game directory
void GetWaterColor( const char *pszTexture, float *pflColor )
{
	// a dark green water when the texture is not found
	pflColor[0] = 40.0f;
	pflColor[1] = 50.0f;
	pflColor[2] = 40.0f;

	int iLength = 0;
	byte *pBsp = gEngfuncs.COM_LoadFile( gEngfuncs.pfnGetLevelName(), 5, &iLength );

	if( !pBsp )
		return;

	// the entities are the lump 0 of the BSP, the worldspawn is the first one
	int iEntities = iLength >= 12 ? ReadInt( pBsp + 4 ) : -1;
	int iEntitiesLength = iLength >= 12 ? ReadInt( pBsp + 8 ) : 0;

	if( iEntities > 0 && iEntitiesLength > 0 && iEntities + iEntitiesLength <= iLength )
	{
		char *pszEntities = new char[iEntitiesLength + 1];

		memcpy( pszEntities, pBsp + iEntities, iEntitiesLength );
		pszEntities[iEntitiesLength] = '\0';

		char *pszEnd = strchr( pszEntities, '}' );

		if( pszEnd )
			*pszEnd = '\0';

		char *pszKey = strstr( pszEntities, "\"wad\"" );
		char *pszValue = pszKey ? strchr( pszKey + 5, '"' ) : NULL;
		char *pszValueEnd = pszValue ? strchr( pszValue + 1, '"' ) : NULL;

		if( pszValueEnd )
		{
			*pszValueEnd = '\0';

			// "c:\...\dod\dod_charlie.wad;c:\...\valve\halflife.wad;": the file names are looked up in the game directory
			for( char *pszWad = strtok( pszValue + 1, ";" ); pszWad; pszWad = strtok( NULL, ";" ) )
			{
				char *pszName = pszWad;

				for( char *p = pszWad; *p; p++ )
				{
					if( *p == '/' || *p == '\\' )
						pszName = p + 1;
				}

				if( *pszName && TextureColorFromWad( pszName, pszTexture, pflColor ) )
					break;
			}
		}

		delete[] pszEntities;
	}

	gEngfuncs.COM_FreeFile( pBsp );
}

}

// Under the water: the engine fogs the water of the world and a water with a warping texture, the client fogs the others
static void RenderWaterFog( void )
{
	if( IEngineStudio.IsHardware() != 1 )
		return;

	// a func_water that the camera is in, -1 for the water of the world
	int iWater = gEngfuncs.PM_WaterEntity( v_origin );

	if( iWater <= 0 )
		return;

	cl_entity_t *pWater = gEngfuncs.GetEntityByIndex( iWater );

	if( !pWater || !pWater->model || pWater->model->type != mod_brush )
		return;

	model_t *pModel = pWater->model;
	const char *pszTexture = NULL;

	for( int i = 0; i < pModel->nummodelsurfaces; i++ )
	{
		msurface_t *pSurface = &pModel->surfaces[pModel->firstmodelsurface + i];

		if( !pSurface->texinfo || !pSurface->texinfo->texture )
			continue;

		// the engine fogs a warping water itself
		if( pSurface->texinfo->texture->name[0] == '!' )
			return;

		if( !pszTexture )
			pszTexture = pSurface->texinfo->texture->name;
	}

	if( !pszTexture )
		return;

	const char *pszLevel = gEngfuncs.pfnGetLevelName();

	if( strcmp( pszLevel, s_szWaterLevel ) || strcmp( pszTexture, s_szWaterTexture ) )
	{
		strlcpy( s_szWaterLevel, pszLevel, sizeof( s_szWaterLevel ) );
		strlcpy( s_szWaterTexture, pszTexture, sizeof( s_szWaterTexture ) );

		GetWaterColor( pszTexture, s_flWaterColor );
	}

	// an exponential fog of the density, the range only has to be valid for TriAPI Fog
	gEngfuncs.pTriAPI->FogParams( WATER_FOG_DENSITY, 1 );
	gEngfuncs.pTriAPI->Fog( s_flWaterColor, 0.0f, 1.0f, 1 );
}

void RenderDoDFog( void )
{
	int foglevel;
	float fogColor[3];

	// under the water the fog of the map is off, the water is fogged
	if( gHUD.GetWaterLevel() > 2 )
	{
		RenderWaterFog();
		return;
	}

#if FOG_MINIMAP_FIX
	// the fog is for every mode of the map, SuspendDoDFog turns it off while the map itself is drawn
	foglevel = (int)cl_fog->value;
#else
	// no fog when the map is shown
	if( g_iOnlyClientDraw <= 0 && gHUD.GetMinimapState() )
		foglevel = 0;
	else
		foglevel = (int)cl_fog->value;
#endif

	if( cl_fog_start->value < 0.0f || cl_fog_end->value < 0.0f )
		return;

	fogColor[0] = cl_fog_red->value;
	fogColor[1] = cl_fog_green->value;
	fogColor[2] = cl_fog_blue->value;

	// TriAPI Fog of Xash3D FWGS makes an exponential fog when the density is not 0 and a linear one when it is 0; the density
	// left from the engine (the fog under the water, the previous map) made the fog faint until the player had been in the
	// water once, so it is always set here. The level 1 is linear as in the original (GL_LINEAR): the sky box of Xash3D is
	// nearer than cl_fog_end at the sides of the screen and shows a bit there. The level 2 is exponential: the sky is gray
	// all over, cl_fog_density sets the density, 0 makes the fog close the view at cl_fog_end (exp(-(2.5)^2))
	if( foglevel == 1 )
	{
		gEngfuncs.pTriAPI->FogParams( 0.0f, 1 );
	}
	else if( foglevel == 2 )
	{
		float flDensity = cl_fog_density->value;

		if( flDensity <= 0.0f && cl_fog_end->value > 0.0f )
			flDensity = 2.5f / cl_fog_end->value;

		gEngfuncs.pTriAPI->FogParams( flDensity, 1 );
	}

	if( foglevel == 1 )
	{
		// the original sets the fog of OpenGL here (linear, gray 0.5, hint nicest), but the client has no
		// access to the OpenGL of the renderer in Xash3D (ref_gl, ref_soft, ... are separate modules),
		// TriAPI Fog does the same and the engine tracks its state
		if( IEngineStudio.IsHardware() == 1 )
		{
			float fogGray[3] = { 127.5f, 127.5f, 127.5f };

			gEngfuncs.pTriAPI->Fog( fogGray, cl_fog_start->value, cl_fog_end->value, 1 );
		}
	}
	else if( foglevel == 2 )
	{
		gEngfuncs.pTriAPI->Fog( fogColor, cl_fog_start->value, cl_fog_end->value, 1 );
	}
	else
	{
		gEngfuncs.pTriAPI->Fog( fogColor, cl_fog_start->value, cl_fog_end->value, 0 );
	}
}

#if FOG_MINIMAP_FIX
// The map is the second view of the frame and the fog that the engine keeps would gray it, so the fog is turned off while
// the map is drawn, RenderDoDFog turns it on again for the next frame. The range is empty on purpose: TriAPI Fog with a
// valid range only disables GL_FOG, and the next TriAPI RenderMode of the map turns it on again from the flag of the
// engine (R_AllowFog); an empty range is the one that also clears that flag
void SuspendDoDFog( void )
{
	float fogColor[3] = { 0.0f, 0.0f, 0.0f };

	gEngfuncs.pTriAPI->Fog( fogColor, 0.0f, 0.0f, 0 );
}
#endif
