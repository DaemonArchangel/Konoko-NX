/*
	FILE:	MS_GC_Method_Env.c

	AUTHOR:	Brent H. Pease

	CREATED: Jan 14, 1998

	PURPOSE:

	Copyright 1997

*/

#include "BFW.h"
#include "BFW_Motoko.h"
#include "BFW_Akira.h"
#include "BFW_BitVector.h"

#include "BFW_Shared_Math.h"

#include "Motoko_Manager.h"
#include "MS_GC_Private.h"
#include "MS_GC_Method_Env.h"
#include "MS_GC_Method_Camera.h"
#include "MS_Geom_Transform.h"
#include "MS_Geom_Clip.h"
#include "MS_GC_Env_Clip.h"

#include "BFW_Shared_Clip.h"

#include "Akira_Private.h"
#ifdef __SWITCH__
#include <math.h>
#include <stdio.h>
#endif

extern UUtUns16		MSgLightMapMode;

UUtError
MSrGeomContext_Method_Env_SetCamera(
	M3tGeomCamera*		inCamera)
{
	UUmAssertReadPtr(inCamera, sizeof(M3tManager_GeomCamera));

	MSgGeomContextPrivate->visCamera = (M3tManager_GeomCamera*)inCamera;

	return UUcError_None;
}

static void M3rDraw_Quad_Nvidia_Cheats(M3tQuadSplit *inQuad)
{
	M3tTriSplit tri;

	tri.baseUVIndices.indices[0] = inQuad->baseUVIndices.indices[0];
	tri.baseUVIndices.indices[1] = inQuad->baseUVIndices.indices[1];
	tri.baseUVIndices.indices[2] = inQuad->baseUVIndices.indices[2];

	tri.vertexIndices.indices[0] = inQuad->vertexIndices.indices[0];
	tri.vertexIndices.indices[1] = inQuad->vertexIndices.indices[1];
	tri.vertexIndices.indices[2] = inQuad->vertexIndices.indices[2];

	tri.shades[0] = inQuad->shades[0];
	tri.shades[1] = inQuad->shades[1];
	tri.shades[2] = inQuad->shades[2];

	M3rDraw_Triangle(&tri);

	tri.baseUVIndices.indices[0] = inQuad->baseUVIndices.indices[0];
	tri.baseUVIndices.indices[1] = inQuad->baseUVIndices.indices[2];
	tri.baseUVIndices.indices[2] = inQuad->baseUVIndices.indices[3];

	tri.vertexIndices.indices[0] = inQuad->vertexIndices.indices[0];
	tri.vertexIndices.indices[1] = inQuad->vertexIndices.indices[2];
	tri.vertexIndices.indices[2] = inQuad->vertexIndices.indices[3];

	tri.shades[0] = inQuad->shades[0];
	tri.shades[1] = inQuad->shades[2];
	tri.shades[2] = inQuad->shades[3];

	M3rDraw_Triangle(&tri);

	return;
}

#ifdef __SWITCH__
/* Opt-in driver/primitive isolation. Same vertex order as GL_TRIANGLE_FAN.
 * Read once from the actual environment draw entry point. */
static UUtBool MSiSwitchExplicitTriangles(void)
{
    static int mode = -1;
    if (mode < 0) {
        FILE *f = fopen("sdmc:/switch/oni/oni_triangles.flag", "rb");
        mode = f != NULL;
        if (f) fclose(f);
        UUrStartupMessage("[Switch submission] environment quads=%s (revision 2)",
            mode ? "explicit triangles" : "triangle fan");
    }
    return mode ? UUcTrue : UUcFalse;
}

/* Clip each convex environment triangle in homogeneous coordinates.
 * Six half-spaces can add at most six vertices to a triangle. Use a bounded
 * local polygon rather than recursive split cases and shared scratch indices.
 * Keep the original vertex order, UVs, shades, and screen projection. */
typedef struct {
    M3tPoint4D p;
    M3tTextureCoord uv;
    UUtUns32 shade;
} MStSwitchClipVertex;

static double MSiSwitchClipDistance(const MStSwitchClipVertex *v, int plane)
{
    switch (plane) {
        case 0: return v->p.z;                    /* near: z >= 0 */
        case 1: return (double)v->p.w - v->p.z;  /* far */
        case 2: return (double)v->p.w + v->p.x;  /* left */
        case 3: return (double)v->p.w - v->p.x;  /* right */
        case 4: return (double)v->p.w + v->p.y;  /* bottom */
        default: return (double)v->p.w - v->p.y; /* top */
    }
}

static MStSwitchClipVertex MSiSwitchClipIntersect(
    const MStSwitchClipVertex *a, const MStSwitchClipVertex *b,
    double da, double db, int plane)
{
    double t = da / (da - db);
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    MStSwitchClipVertex v;
#define MIX(field) v.field = (float)((1.0 - t) * a->field + t * b->field)
    MIX(p.x); MIX(p.y); MIX(p.z); MIX(p.w);
    MIX(uv.u); MIX(uv.v);
#undef MIX
    /* Pin the intersection to its clipping plane to avoid drift. */
    switch (plane) {
        case 0: v.p.z = 0; break;
        case 1: v.p.z = v.p.w; break;
        case 2: v.p.x = -v.p.w; break;
        case 3: v.p.x = v.p.w; break;
        case 4: v.p.y = -v.p.w; break;
        case 5: v.p.y = v.p.w; break;
    }
    v.shade = 0;
    for (unsigned shift = 0; shift < 32; shift += 8) {
        unsigned ac = (a->shade >> shift) & 255u;
        unsigned bc = (b->shade >> shift) & 255u;
        v.shade |= ((UUtUns32)((1.0 - t) * ac + t * bc + 0.5)) << shift;
    }
    return v;
}

void MSrSwitchClipSplitTriangle(const M3tTriSplit *tri, UUtUns32 numPoints,
                                  UUtUns32 numUVs)
{
    enum { Capacity = 16 };
    MStSwitchClipVertex poly[Capacity], next[Capacity];
    int count = 3;
    static UUtBool announced = UUcFalse;
    static unsigned rejected = 0;
    if (!announced) {
        UUrStartupMessage("[Switch clip] bounded homogeneous environment clipper active");
        announced = UUcTrue;
    }
    for (int i = 0; i < 3; ++i) {
        UUtUns32 vi = tri->vertexIndices.indices[i];
        UUtUns32 ti = tri->baseUVIndices.indices[i];
        if (vi >= numPoints || ti >= numUVs) goto invalid;
        poly[i].p = MSgGeomContextPrivate->gqVertexData.frustumPoints[vi];
        poly[i].uv = MSgGeomContextPrivate->gqVertexData.textureCoords[ti];
        poly[i].shade = tri->shades[i];
        if (!isfinite(poly[i].p.x) || !isfinite(poly[i].p.y) ||
            !isfinite(poly[i].p.z) || !isfinite(poly[i].p.w) ||
            !isfinite(poly[i].uv.u) || !isfinite(poly[i].uv.v)) goto invalid;
    }
    for (int plane = 0; plane < 6; ++plane) {
        if (count < 3) return;
        int n = 0;
        for (int i = 0; i < count; ++i) {
            const MStSwitchClipVertex *a = &poly[(i + count - 1) % count];
            const MStSwitchClipVertex *b = &poly[i];
            double da = MSiSwitchClipDistance(a, plane);
            double db = MSiSwitchClipDistance(b, plane);
            if ((da < 0.0) != (db < 0.0)) {
                if (n >= Capacity) goto invalid;
                next[n++] = MSiSwitchClipIntersect(a, b, da, db, plane);
            }
            if (db >= 0.0) {
                if (n >= Capacity) goto invalid;
                next[n++] = *b;
            }
        }
        count = n;
        for (int i = 0; i < count; ++i) poly[i] = next[i];
    }
    if (count < 3) return;
    if ((UUtUns32)count > M3cExtraCoords) goto invalid;
    for (int i = 0; i < count; ++i) {
        const MStSwitchClipVertex *v = &poly[i];
        if (!(v->p.w > 0.0f) || !isfinite(v->p.w)) goto invalid;
        float invW = 1.0f / v->p.w;
        if (!isfinite(invW)) goto invalid;
        /* Roundoff at a plane can put a vertex a few ULP outside.
         * Clamp only after clipping, in normalized device coordinates. */
        float x = v->p.x * invW, y = v->p.y * invW, z = v->p.z * invW;
        if (!isfinite(x) || !isfinite(y) || !isfinite(z)) goto invalid;
        x = x < -1.f ? -1.f : x > 1.f ? 1.f : x;
        y = y < -1.f ? -1.f : y > 1.f ? 1.f : y;
        z = z < 0.f ? 0.f : z > 1.f ? 1.f : z;
        M3tPointScreen *out = &MSgGeomContextPrivate->gqVertexData.screenPoints[numPoints + i];
        out->x = (x + 1.f) * MSgGeomContextPrivate->scaleX;
        out->y = (y - 1.f) * MSgGeomContextPrivate->scaleY;
        out->z = z;
        out->invW = invW;
        MSgGeomContextPrivate->gqVertexData.textureCoords[numUVs + i] = v->uv;
    }
    for (int i = 1; i + 1 < count; ++i) {
        M3tTriSplit out;
        int ids[3] = {0, i, i + 1};
        for (int j = 0; j < 3; ++j) {
            out.vertexIndices.indices[j] = numPoints + ids[j];
            out.baseUVIndices.indices[j] = numUVs + ids[j];
            out.shades[j] = poly[ids[j]].shade;
        }
        M3rDraw_Triangle(&out);
    }
    return;
invalid:
    if (rejected++ < 8)
        UUrStartupMessage("[Switch clip] rejected invalid or overflowing environment polygon");
}
#endif

UUtError
MSrGeomContext_Method_Env_DrawGQList(
	UUtUns32	inNumGQs,
	UUtUns32*	inGQIndices,
	UUtBool		inTransparentList)
{
	AKtEnvironment_Private*	environmentPrivate = TMrTemplate_PrivateData_GetDataPtr(AKgTemplate_PrivateData, MSgGeomContextPrivate->environment);

	M3tPointScreen*			screenPoints;
	M3tPoint4D*				frustumPoints;
	UUtUns8*				clipCodes;
	M3tPoint3D*				worldPoints;
	UUtUns32*				gqVertexNeededBV;

	UUtUns32				curVertexItr;
	UUtUns32				curVertexIndex;

	UUtUns8					clipCodeOR;
	UUtUns8					clipCodeAND;

	AKtGQ_General*			gqGeneralArray;
	AKtGQ_Render*			gqRenderArray;
	AKtGQ_Collision*		gqCollisionArray;
	AKtGQ_General*			curGQGeneral;
	AKtGQ_Render*			curGQRender;

	UUtUns32				numTextureCoords;
	UUtUns32				numPoints;

//	M3tTextureMap*			texMap;
	M3tTextureMap**			textureMapArray;

	UUtUns32				gqIndexItr;
	UUtUns32				curGQIndex;

	UUtBool					useDebugMaps = UUcFalse;
	UUtBool					drawGhostGQs = UUcFalse;
	UUtUns32				debugState;
	UUtUns16				reflectionPlaneIndex = 700;

	static UUtBool			flash = 0;
#ifdef __SWITCH__
    const UUtBool explicit_triangles = MSiSwitchExplicitTriangles();
#endif

	UUmAssertReadPtr(MSgGeomContextPrivate, sizeof(MSgGeomContextPrivate));

	screenPoints		= MSgGeomContextPrivate->gqVertexData.screenPoints;
	clipCodes			= MSgGeomContextPrivate->gqVertexData.clipCodes;
	frustumPoints		= MSgGeomContextPrivate->gqVertexData.frustumPoints;
	gqVertexNeededBV	= MSgGeomContextPrivate->gqVertexData.bitVector;


	worldPoints			= MSgGeomContextPrivate->environment->pointArray->points;
	gqGeneralArray		= MSgGeomContextPrivate->environment->gqGeneralArray->gqGeneral;
	gqRenderArray		= MSgGeomContextPrivate->environment->gqRenderArray->gqRender;
	gqCollisionArray	= MSgGeomContextPrivate->environment->gqCollisionArray->gqCollision;
	textureMapArray		= MSgGeomContextPrivate->environment->textureMapArray->maps;

	// debugState = MSgGeomContextPrivate->stateInt[M3cGeomStateIntType_DebugMode];
	debugState = 0;

	useDebugMaps = (UUtBool)((debugState & M3cGeomState_DebugMode_UseEnvDbgTexture) != 0);
	drawGhostGQs = (UUtBool)((debugState & M3cGeomState_DebugMode_DrawGhostGQs) != 0);

	M3rDraw_State_Push();


	#if 0

		M3rDraw_State_SetInt(
			M3cDrawStateIntType_Appearence,
			M3cDrawState_Appearence_Gouraud);

		M3rDraw_State_SetInt(
			M3cDrawStateIntType_Interpolation,
			M3cDrawState_Interpolation_None);

		M3rDraw_State_SetInt(
			M3cDrawStateIntType_Fill,
			M3cDrawState_Fill_Line);

	#else

	M3rDraw_State_SetInt(
		M3cDrawStateIntType_Appearence,
		M3cDrawState_Appearence_Texture_Unlit);

	M3rDraw_State_SetInt(
		M3cDrawStateIntType_ConstantColor,
		0xFFFFFFFF);

	M3rDraw_State_SetInt(
		M3cDrawStateIntType_Alpha,
		M3cMaxAlpha);

	M3rDraw_State_SetInt(
		M3cDrawStateIntType_Interpolation,
		M3cDrawState_Interpolation_None);

	#endif

	M3rDraw_State_SetPtr(
		M3cDrawStatePtrType_ScreenPointArray,
		screenPoints);

	/* Use the over-allocated scratch copy installed by
	 * MSrGeomEngine_Method_ContextSetEnvironment, not the env's shared
	 * textureCoordArray. The scratch has the original texture coords in
	 * slots [0..numTextureCoords) plus M3cExtraCoords slots of clipper
	 * headroom — the software clipper writes new clip UVs into that
	 * tail. Pointing the draw engine here keeps reads aligned with the
	 * clipper's writes. See MS_GeomEngine_Method.c
	 * MSrGeomEngine_Method_ContextSetEnvironment for the allocation. */
	M3rDraw_State_SetPtr(
		M3cDrawStatePtrType_TextureCoordArray,
		MSgGeomContextPrivate->gqVertexData.textureCoords);

	MSrTransform_UpdateMatrices();

	numPoints = MSgGeomContextPrivate->environment->pointArray->numPoints;
	numTextureCoords = MSgGeomContextPrivate->environment->textureCoordArray->numTextureCoords;

	MSgGeomContextPrivate->gqVertexData.maxClipVertices = numPoints + M3cExtraCoords;
	MSgGeomContextPrivate->gqVertexData.maxClipTextureCords = numTextureCoords + M3cExtraCoords;

	M3rDraw_State_SetInt(
		M3cDrawStateIntType_NumRealVertices,
		numPoints);

	M3rDraw_State_SetInt(
		M3cDrawStateIntType_VertexFormat,
		M3cDrawStateVertex_Split);

	UUmAssertReadPtr(gqVertexNeededBV, sizeof(UUtUns32));

	UUrBitVector_ClearBitAll(
		gqVertexNeededBV,
		numPoints);

	// Traverse the bit vector
	for(gqIndexItr = 0; gqIndexItr < inNumGQs; gqIndexItr++)
	{
		curGQIndex = inGQIndices[gqIndexItr];

		curGQGeneral = gqGeneralArray + curGQIndex;

		// mark all 4 vertices as needed
		for(curVertexItr = 0; curVertexItr < 4; curVertexItr++)
		{
			curVertexIndex = curGQGeneral->m3Quad.vertexIndices.indices[curVertexItr];

			UUrBitVector_SetBit(gqVertexNeededBV, curVertexIndex);
		}

		//UUmAssert(!(curGQGeneral->flags & AKcGQ_Flag_Transparent));
	}

	// Transform all the vertices into frustum and screen

	MSgGeomContextPrivate->activeFunctions->transformEnvPointListToFrustumScreenActive(
		gqVertexNeededBV,
		frustumPoints,
		screenPoints,
		clipCodes);

	M3rDraw_State_SetPtr(
		M3cDrawStatePtrType_VertexBitVector,
		gqVertexNeededBV);

	M3rDraw_State_Commit();

	for(gqIndexItr = 0; gqIndexItr < inNumGQs; gqIndexItr++)
	{
		curGQIndex = inGQIndices[gqIndexItr];

		curGQRender = gqRenderArray + curGQIndex;
		curGQGeneral = gqGeneralArray + curGQIndex;

		clipCodeOR = 0;
		clipCodeAND = 0xFF;

		for(curVertexItr = 0; curVertexItr < 4; curVertexItr++)
		{
			curVertexIndex = curGQGeneral->m3Quad.vertexIndices.indices[curVertexItr];

			clipCodeOR |= clipCodes[curVertexIndex];
			clipCodeAND &= clipCodes[curVertexIndex];

		}

		// trivial reject
		if(clipCodeAND != 0) continue;

#if TOOL_VERSION
		// CB: flashTexture only exists in the tool version now
		if (gqIndexItr == AKgHighlightGQIndex)
		{
			M3rDraw_State_SetPtr(
				M3cDrawStatePtrType_BaseTextureMap,
				MSgGeomContextPrivate->flashTexture);
		}
		else if ((curGQGeneral->flags & AKcGQ_Flag_Draw_Flash))
		{
			curGQGeneral->flags &= ~AKcGQ_Flag_Draw_Flash;

			if(curGQGeneral->flags & AKcGQ_Flag_Flash_State)
			{
				curGQGeneral->flags &= ~AKcGQ_Flag_Flash_State;
				M3rDraw_State_SetPtr(
					M3cDrawStatePtrType_BaseTextureMap,
					MSgGeomContextPrivate->flashTexture);
			}
			else
			{
				curGQGeneral->flags |= AKcGQ_Flag_Flash_State;
				M3rDraw_State_SetPtr(
					M3cDrawStatePtrType_BaseTextureMap,
					textureMapArray[curGQRender->textureMapIndex]);
			}
		}
		else if (AKgDraw_SoundOccl && (curGQGeneral->flags & AKcGQ_Flag_Furniture))
		{
			// CB: when drawing sound occlusion quads only, make furniture yellow
			// this is because furniture occludes sound subtly differently - october 05, 2000
			M3rDraw_State_SetPtr(
				M3cDrawStatePtrType_BaseTextureMap,
				MSgGeomContextPrivate->flashTexture);
		}
		else
		{
			M3rDraw_State_SetPtr(
				M3cDrawStatePtrType_BaseTextureMap,
				textureMapArray[curGQRender->textureMapIndex]);
		}
#else
		// DIAGNOSTIC (#63 white door): doors/level geometry render through this
		// env-GQ path, not M3rGeometry_Draw, so [tex-diag] never sees them. Log
		// each unique env texture index once per environment (NULL slots draw
		// untextured -> lit vertex colour) so an airport run names the door's map.
		{
			M3tTextureMap *env_gq_tex = textureMapArray[curGQRender->textureMapIndex];
			UUtUns32 env_gq_idx = curGQRender->textureMapIndex;
			static UUtUns32 env_gq_logged[256]; /* 1 bit per textureMapIndex, 8192 max */
			static const void *env_gq_env = NULL;

			if ((const void *) MSgGeomContextPrivate->environment != env_gq_env)
			{
				UUrMemory_Clear(env_gq_logged, sizeof(env_gq_logged));
				env_gq_env = (const void *) MSgGeomContextPrivate->environment;
			}
			if ((env_gq_idx < 8192) && !(env_gq_logged[env_gq_idx >> 5] & (1u << (env_gq_idx & 31))))
			{
				env_gq_logged[env_gq_idx >> 5] |= (1u << (env_gq_idx & 31));
				if (env_gq_tex == NULL)
				{
					UUrStartupMessage("[env-tex-diag] NULL texture at index=%u (draws untextured)",
						(unsigned) env_gq_idx);
				}
				else
				{
					UUrStartupMessage("[env-tex-diag] '%s' %dx%d fmt=%d flags=0x%x env=%s idx=%u",
						env_gq_tex->debugName, env_gq_tex->width, env_gq_tex->height,
						(int) env_gq_tex->texelType, (unsigned) env_gq_tex->flags,
						env_gq_tex->envMap ? env_gq_tex->envMap->debugName : "-",
						(unsigned) env_gq_idx);
				}
			}
		}

		// set the proper base texture map
		M3rDraw_State_SetPtr(
			M3cDrawStatePtrType_BaseTextureMap,
			textureMapArray[curGQRender->textureMapIndex]);
#endif

		if (inTransparentList) {
			M3rDraw_State_SetInt(M3cDrawStateIntType_Alpha, curGQRender->alpha);
		}

		M3rDraw_State_SetInt(
			M3cDrawStateIntType_Clipping,
			clipCodeOR != 0);

		M3rDraw_State_SetInt(
			M3cDrawStateIntType_ConstantColor,
			0xFFFFFFFF);

		M3rDraw_State_Commit();

		if(clipCodeOR != 0)
		{
			M3tTriSplit tri;
			UUtUns8 clip_code[4];

			clip_code[0] = clipCodes[curGQGeneral->m3Quad.vertexIndices.indices[0]];
			clip_code[1] = clipCodes[curGQGeneral->m3Quad.vertexIndices.indices[1]];
			clip_code[2] = clipCodes[curGQGeneral->m3Quad.vertexIndices.indices[2]];
			clip_code[3] = clipCodes[curGQGeneral->m3Quad.vertexIndices.indices[3]];

			// Clip xxx we turn environment quads to triangles so we clip right here
			// S.S. vertices reordered to correspond to geometry type
			// GL_TRIANGLE_FAN; previously used GL_QUAD

			MSgGeomContextPrivate->gqVertexData.newClipTextureIndex = numTextureCoords;
			MSgGeomContextPrivate->gqVertexData.newClipVertexIndex = numPoints;

			tri.shades[0] = curGQGeneral->m3Quad.shades[0/*1*/];
			tri.shades[1] = curGQGeneral->m3Quad.shades[1/*2*/];
			tri.shades[2] = curGQGeneral->m3Quad.shades[2/*3*/];

			tri.baseUVIndices.indices[0] = curGQGeneral->m3Quad.baseUVIndices.indices[0/*1*/];
			tri.baseUVIndices.indices[1] = curGQGeneral->m3Quad.baseUVIndices.indices[1/*2*/];
			tri.baseUVIndices.indices[2] = curGQGeneral->m3Quad.baseUVIndices.indices[2/*3*/];

			tri.vertexIndices.indices[0] = curGQGeneral->m3Quad.vertexIndices.indices[0/*1*/];
			tri.vertexIndices.indices[1] = curGQGeneral->m3Quad.vertexIndices.indices[1/*2*/];
			tri.vertexIndices.indices[2] = curGQGeneral->m3Quad.vertexIndices.indices[2/*3*/];


			if (clip_code[0/*1*/] & clip_code[1/*2*/] & clip_code[2/*3*/]) {
			}
			else if (clip_code[0/*1*/] | clip_code[1/*2*/] | clip_code[2/*3*/]) {
#ifdef __SWITCH__
                MSrSwitchClipSplitTriangle(&tri, numPoints, numTextureCoords);
#else
				MSrEnv_Clip_Tri(
					&tri,
					clip_code[0/*1*/],
					clip_code[1/*2*/],
					clip_code[2/*3*/],
					0);
#endif
			}
			else {
				M3rDraw_Triangle(&tri);
			}

			MSgGeomContextPrivate->gqVertexData.newClipTextureIndex = numTextureCoords;
			MSgGeomContextPrivate->gqVertexData.newClipVertexIndex = numPoints;

			tri.shades[0] = curGQGeneral->m3Quad.shades[0/*3*/];
			tri.shades[1] = curGQGeneral->m3Quad.shades[2/*0*/];
			tri.shades[2] = curGQGeneral->m3Quad.shades[3/*1*/];

			tri.baseUVIndices.indices[0] = curGQGeneral->m3Quad.baseUVIndices.indices[0/*3*/];
			tri.baseUVIndices.indices[1] = curGQGeneral->m3Quad.baseUVIndices.indices[2/*0*/];
			tri.baseUVIndices.indices[2] = curGQGeneral->m3Quad.baseUVIndices.indices[3/*1*/];

			tri.vertexIndices.indices[0] = curGQGeneral->m3Quad.vertexIndices.indices[0/*3*/];
			tri.vertexIndices.indices[1] = curGQGeneral->m3Quad.vertexIndices.indices[2/*0*/];
			tri.vertexIndices.indices[2] = curGQGeneral->m3Quad.vertexIndices.indices[3/*1*/];

			if (clip_code[0/*3*/] & clip_code[2/*0*/] & clip_code[3/*1*/]) {
			}
			else if (clip_code[0/*3*/] | clip_code[2/*0*/] | clip_code[3/*1*/]) {
#ifdef __SWITCH__
                MSrSwitchClipSplitTriangle(&tri, numPoints, numTextureCoords);
#else
				MSrEnv_Clip_Tri(
					&tri,
					clip_code[0/*3*/],
					clip_code[2/*0*/],
					clip_code[3/*1*/],
					0);
#endif
			}
			else {
				M3rDraw_Triangle(&tri);
			}
		}
		else
		{
#ifdef __SWITCH__
            if (explicit_triangles)
                M3rDraw_Quad_Nvidia_Cheats(&curGQGeneral->m3Quad);
            else
#endif
			M3rDraw_Quad(&curGQGeneral->m3Quad);
		}
	}

	M3rDraw_State_Pop();

	return UUcError_None;
}

M3tPointScreen* myScreenPoints;


