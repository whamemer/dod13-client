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

#include <stdlib.h>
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

// the water model of the map that is fogged by the client, found once from the BSP
char s_szWaterLevel[64];
int s_iWaterModel = -1;
bool s_bWaterFog;
float s_flWaterColor[3];

int ReadInt( const byte *p )
{
	int i;

	memcpy( &i, p, sizeof( i ) );

	return i;
}

short ReadShort( const byte *p )
{
	short i;

	memcpy( &i, p, sizeof( i ) );

	return i;
}

// The average color of a miptex at iOffset of a file (a WAD or the BSP): the name, the width, the height and the offsets
// of the four mips, the palette is after the last one; false when the miptex is not in the file
bool MiptexColor( const byte *pFile, int iLength, int iOffset, float *pflColor )
{
	if( iOffset < 0 || iOffset + 40 > iLength )
		return false;

	const byte *pMip = pFile + iOffset;
	int iWide = ReadInt( pMip + 16 );
	int iTall = ReadInt( pMip + 20 );
	int iPixels = ReadInt( pMip + 24 );

	if( iWide <= 0 || iTall <= 0 || iWide > 4096 || iTall > 4096 || iPixels <= 0 )
		return false;

	int iPalette = ReadInt( pMip + 36 ) + ( iWide / 8 ) * ( iTall / 8 ) + 2;

	if( iOffset + iPixels + iWide * iTall > iLength || iPalette <= 0 || iOffset + iPalette + 768 > iLength )
		return false;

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

	return true;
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

			bFound = MiptexColor( pFile, iLength, ReadInt( pLump ), pflColor );
			break;
		}
	}

	gEngfuncs.COM_FreeFile( pFile );

	return bFound;
}

// The lumps of a BSP of version 30 that are read here
enum
{
	BSP_ENTITIES = 0,
	BSP_TEXTURES = 2,
	BSP_TEXINFO = 6,
	BSP_FACES = 7,
	BSP_MODELS = 14,
	BSP_LUMPS = 15
};

// The average color of a texture that is not in the BSP: the WADs are the ones of the key "wad" of the worldspawn, by their
// names in the game directory
void WadTextureColor( const byte *pBsp, int iLength, const char *pszTexture, float *pflColor )
{
	int iEntities = ReadInt( pBsp + 4 + BSP_ENTITIES * 8 );
	int iEntitiesLength = ReadInt( pBsp + 8 + BSP_ENTITIES * 8 );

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
}

// The water model *iModel of the map from the BSP file (the structures of the surfaces of the engine differ between the
// engines, the file is the same): false when the engine fogs it (a warping '!' texture) or the file can't be read, else
// the color is the average color of its texture
bool GetPlainWaterColor( int iModel, float *pflColor )
{
	// a dark green water when the texture is not found
	pflColor[0] = 40.0f;
	pflColor[1] = 50.0f;
	pflColor[2] = 40.0f;

	int iLength = 0;
	byte *pBsp = gEngfuncs.COM_LoadFile( gEngfuncs.pfnGetLevelName(), 5, &iLength );

	if( !pBsp )
		return false;

	bool bPlain = false;

	if( iLength >= 4 + BSP_LUMPS * 8 && ReadInt( pBsp ) == 30 )
	{
		int iModels = ReadInt( pBsp + 4 + BSP_MODELS * 8 ), iModelsLength = ReadInt( pBsp + 8 + BSP_MODELS * 8 );
		int iFaces = ReadInt( pBsp + 4 + BSP_FACES * 8 ), iFacesLength = ReadInt( pBsp + 8 + BSP_FACES * 8 );
		int iTexinfo = ReadInt( pBsp + 4 + BSP_TEXINFO * 8 ), iTexinfoLength = ReadInt( pBsp + 8 + BSP_TEXINFO * 8 );
		int iTextures = ReadInt( pBsp + 4 + BSP_TEXTURES * 8 ), iTexturesLength = ReadInt( pBsp + 8 + BSP_TEXTURES * 8 );

		// dmodel_t is 64 bytes (firstface at 56, numfaces at 60), dface_t 20 (texinfo at 10), texinfo_t 40 (miptex at 32)
		bool bValid = iModels > 0 && iModels + iModelsLength <= iLength && iFaces > 0 && iFaces + iFacesLength <= iLength &&
			iTexinfo > 0 && iTexinfo + iTexinfoLength <= iLength && iTextures > 0 && iTextures + iTexturesLength <= iLength &&
			iModel > 0 && ( iModel + 1 ) * 64 <= iModelsLength && iTexturesLength >= 4;

		if( bValid )
		{
			const byte *pModel = pBsp + iModels + iModel * 64;
			int iFirstFace = ReadInt( pModel + 56 );
			int iNumFaces = ReadInt( pModel + 60 );
			int iNumMiptex = ReadInt( pBsp + iTextures );
			int iMiptex = -1;

			bPlain = iNumFaces > 0;

			for( int i = 0; i < iNumFaces && bPlain; i++ )
			{
				int iFace = iFirstFace + i;

				if( iFace < 0 || ( iFace + 1 ) * 20 > iFacesLength )
				{
					bPlain = false;
					break;
				}

				int iInfo = ReadShort( pBsp + iFaces + iFace * 20 + 10 );

				if( iInfo < 0 || ( iInfo + 1 ) * 40 > iTexinfoLength )
				{
					bPlain = false;
					break;
				}

				int iTexture = ReadInt( pBsp + iTexinfo + iInfo * 40 + 32 );

				if( iTexture < 0 || iTexture >= iNumMiptex || 4 + ( iTexture + 1 ) * 4 > iTexturesLength )
				{
					bPlain = false;
					break;
				}

				int iOffset = ReadInt( pBsp + iTextures + 4 + iTexture * 4 );

				if( iOffset < 0 || iTextures + iOffset + 16 > iLength )
				{
					bPlain = false;
					break;
				}

				// the engine fogs a warping water itself; a water brush can have faces of the sky (dod_sturm), not its color
				if( pBsp[iTextures + iOffset] == '!' )
					bPlain = false;
				else if( iMiptex < 0 && strnicmp( (const char *)pBsp + iTextures + iOffset, "sky", 4 ) )
					iMiptex = iTextures + iOffset;
			}

			if( bPlain && iMiptex >= 0 )
			{
				char szTexture[17];

				memcpy( szTexture, pBsp + iMiptex, 16 );
				szTexture[16] = '\0';

				// a texture of the BSP has its mips there, an outer one is in a WAD
				if( iMiptex + 40 > iLength || !ReadInt( pBsp + iMiptex + 24 ) || !MiptexColor( pBsp, iLength, iMiptex, pflColor ) )
					WadTextureColor( pBsp, iLength, szTexture, pflColor );
			}
		}
	}

	gEngfuncs.COM_FreeFile( pBsp );

	return bPlain;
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

	// only the name of the model is read, the first field of model_t in every engine: "*139" is the model 139 of the BSP
	if( !pWater || !pWater->model || pWater->model->name[0] != '*' )
		return;

	int iModel = atoi( pWater->model->name + 1 );
	const char *pszLevel = gEngfuncs.pfnGetLevelName();

	if( iModel != s_iWaterModel || strcmp( pszLevel, s_szWaterLevel ) )
	{
		strlcpy( s_szWaterLevel, pszLevel, sizeof( s_szWaterLevel ) );
		s_iWaterModel = iModel;

		s_bWaterFog = GetPlainWaterColor( iModel, s_flWaterColor );
	}

	if( !s_bWaterFog )
		return;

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
