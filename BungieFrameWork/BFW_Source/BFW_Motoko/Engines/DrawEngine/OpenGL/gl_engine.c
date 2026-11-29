/*
	gl_engine.c
	Thursday Aug. 10, 2000 8:00 pm
	Stefan
*/

#ifdef __ONADA__

/*---------- includes */

#include "gl_engine.h"
#include "BFW_SwitchProfile.h"
#ifdef __SWITCH__
#include <math.h>
#include <stdio.h>
#endif
#include "BFW_MathLib.h"
#include "Oni_Motoko.h" // for graphics quality

/*---------- prototypes */

static UUtError gl_context_private_new(M3tDrawContextDescriptor *in_draw_context_descriptor,
	M3tDrawContextMethods **out_draw_context_funcs, UUtBool in_full_screen, M3tDrawAPI *out_api);
static void gl_context_private_delete(void);

static void gl_texture_reset_all(void);
static UUtError gl_private_state_new(void *in_state_private);
static void gl_private_state_delete(void *in_state_private);
static UUtError gl_change_mode(M3tDisplayMode mode);
static UUtError gl_private_state_update(void *in_state_private,
	UUtUns32 in_state_int_flags, const UUtInt32 *in_state_int,
	UUtInt32 in_state_ptr_flags, void **in_state_ptr);

static UUtError gl_frame_start(UUtUns32 game_ticks_elapsed);
static UUtError gl_frame_end(UUtUns32 *out_texture_bytes_downloaded);
static UUtError gl_frame_sync(void);
static UUtError gl_screen_capture(const UUtRect *in_rect, void *out_buffer);
static UUtBool gl_point_visible(const M3tPointScreen *in_point, float in_tolerance);
static UUtBool gl_single_pass_multitexture_capable(void);
static UUtBool gl_support_depth_reads(void);

static void gl_trisprite(const M3tPointScreen *in_points, const M3tTextureCoord *in_texture_coords);
static void gl_sprite(const M3tPointScreen *in_points, const M3tTextureCoord *in_texture_coords);
static void gl_sprite_array(const M3tPointScreen *in_points, const M3tTextureCoord *in_texture_coords,
	const UUtUns32 *in_colors, const UUtUns32 in_count);
static void gl_point(M3tPointScreen *inv_coord);
static void gl_line(UUtUns16 index0, UUtUns16 index1);
static void gl_triangle(M3tTri *in_tri);
static void gl_quad(M3tQuad *in_quad);
static void gl_pent(M3tPent *in_pent);

/*---------- globals */

const gl_color_4ub gl_color_white = {0xFF, 0xFF, 0xFF, 0xFF};

/*---------- code */

UUtBool gl_draw_engine_initialize(
	void)
{
	UUtBool success;

	if ((success= opengl_available()))
	{
		UUtError error= UUcError_None;

		//gl->mode= NONE;
		//gl->vertex_count= 0;
		//gl->vertex_format_flags= NONE;
		//gl->geom_draw_mode= NONE;

		gl->draw_engine_methods.contextPrivateNew= gl_context_private_new;
		gl->draw_engine_methods.contextPrivateDelete= gl_context_private_delete;
		gl->draw_engine_methods.textureResetAll= gl_texture_reset_all;

		gl->draw_engine_methods.privateStateSize= 0;
		gl->draw_engine_methods.privateStateNew= gl_private_state_new;
		gl->draw_engine_methods.privateStateDelete= gl_private_state_delete;
		gl->draw_engine_methods.privateStateUpdate= gl_private_state_update;

		gl->draw_engine_caps.engineFlags= M3cDrawEngineFlag_3DOnly;
		UUrString_Copy(gl->draw_engine_caps.engineName, M3cDrawEngine_OpenGL, M3cMaxNameLen);
		gl->draw_engine_caps.engineDriver[0] = 0;
		gl->draw_engine_caps.engineVersion= 1;
		gl->draw_engine_caps.numDisplayDevices= 1;

		// enumerate valid display modes
                memset(gl->draw_engine_caps.displayDevices[0].displayModes, 0, sizeof(gl->draw_engine_caps.displayDevices[0].displayModes));
		gl->draw_engine_caps.displayDevices[0].numDisplayModes=
			gl_enumerate_valid_display_modes(gl->draw_engine_caps.displayDevices[0].displayModes);

		error= M3rManager_Register_DrawEngine(&gl->draw_engine_caps,
			&gl->draw_engine_methods);

		if (error != UUcError_None)
		{
			UUrError_Report(UUcError_Generic, "Could not setup engine caps");
			success= FALSE;
		}
	}
	if (!success) // the app doesn't handle failure so we do it here
	{
		AUrMessageBox(AUcMBType_OK, "There is no hardware-accelerated OpenGL present on your system; Oni will now exit.");
		exit(0);
	}

	return success;
}

void gl_draw_engine_terminate(
	void)
{
	extern void gl_unload_opengl_dll(void); // platform-dependant

	gl_context_private_delete();
	if (gl_api)
	{
		UUrMemory_Block_Delete(gl_api);
		gl_api= NULL;
	}
	if (gl)
	{
		if (gl->loaded_texture_array)
		{
			UUrMemory_Block_Delete(gl->loaded_texture_array);
		}
		UUrMemory_Block_Delete(gl);
		gl= NULL;
	}

	UUrStartupMessage("OpenGL disposed properly");

	return;
}

static UUtError gl_context_private_new(
	M3tDrawContextDescriptor *in_draw_context_descriptor,
	M3tDrawContextMethods **out_draw_context_funcs,
	UUtBool in_full_screen,
	M3tDrawAPI *out_api)
{
	UUtError error= UUcError_None;
	word active_draw_engine;
	word active_device;
	word active_mode;
	M3tDrawEngineCaps *active_draw_engine_caps;

	UUrStartupMessage("creating new OpenGL context");
	*out_api= M3cDrawAPI_OpenGL;

	// get the active draw engine info
	M3rManager_GetActiveDrawEngine(&active_draw_engine, &active_device, &active_mode);
	active_draw_engine_caps= M3rDrawEngine_GetCaps(active_draw_engine);

	// initialize draw context methods
	gl->draw_context_methods.frameStart= gl_frame_start;
	gl->draw_context_methods.frameEnd= gl_frame_end;
	gl->draw_context_methods.frameSync= gl_frame_sync;
	gl->draw_context_methods.triangle= (M3tDrawContextMethod_Triangle)gl_triangle;
	gl->draw_context_methods.quad= (M3tDrawContextMethod_Quad)gl_quad;
	gl->draw_context_methods.pent= (M3tDrawContextMethod_Pent)gl_pent;
	gl->draw_context_methods.line= (M3tDrawContextMethod_Line)gl_line;
	gl->draw_context_methods.point= (M3tDrawContextMethod_Point)gl_point;
	gl->draw_context_methods.triSprite= (M3tDrawContextMethod_TriSprite)gl_trisprite;
	gl->draw_context_methods.sprite= (M3tDrawContextMethod_Sprite)gl_sprite;
	gl->draw_context_methods.spriteArray= (M3tDrawContextMethod_SpriteArray)gl_sprite_array;
	gl->draw_context_methods.screenCapture= gl_screen_capture;
	gl->draw_context_methods.pointVisible= gl_point_visible;
	gl->draw_context_methods.textureFormatAvailable= gl_texture_map_format_available;
	gl->draw_context_methods.changeMode= gl_change_mode;
	gl->draw_context_methods.resetFog= gl_reset_fog_parameters;
	{
		extern float gl_calculate_fog_factor(M3tPoint3D *point); // gl_utility.c:2191
		gl->draw_context_methods.fogFactor= gl_calculate_fog_factor;
	}
	gl->draw_context_methods.loadTexture= gl_texture_map_create;
	gl->draw_context_methods.unloadTexture= gl_texture_map_delete;
	gl->draw_context_methods.supportSinglePassMultitexture= gl_single_pass_multitexture_capable;
	gl->draw_context_methods.supportPointVisible= gl_support_depth_reads;

	*out_draw_context_funcs= &gl->draw_context_methods;

	gl->context_type= in_draw_context_descriptor->type;
	gl->display_mode= active_draw_engine_caps->displayDevices[active_device].displayModes[active_mode];

	if (!initialize_opengl())
	{
		error= _error_no_opengl;
	}
	else
	{
		gl->engine_initialized= TRUE;
	}

	if (error == _error_none)
	{
		if (gl->converted_data_buffer == NULL)
		{
			// retail-era default; grown on demand for HD-sized textures by
			// gl_converted_buffer_ensure (gl_utility.c, #45)
			gl->converted_data_buffer= UUrMemory_Block_New(256*256*sizeof(long));
			gl->converted_data_buffer_size= (UUtUns32)(256*256*sizeof(long));
		}
		if (gl->converted_data_buffer == NULL)
		{
			gl->converted_data_buffer_size= 0;
			error= _error_out_of_memory;
		}

		// force update of the camera
		gl->camera_mode= _camera_mode_3d;
		gl_camera_update(_camera_mode_2d);

		// create the texture private array
		if (gl->texture_private_data == NULL)
		{
			error= TMrTemplate_PrivateData_New(M3cTemplate_TextureMap,
				0, gl_texture_map_proc_handler, &gl->texture_private_data);
		}
	}

	return error;
}

static void gl_context_private_delete(
	void)
{
	if (gl != NULL)
	{
		if (gl->converted_data_buffer)
		{
			UUrMemory_Block_Delete(gl->converted_data_buffer);
			gl->converted_data_buffer= NULL;
			gl->converted_data_buffer_size= 0;
		}

		if (gl->texture_private_data)
		{
			TMrTemplate_PrivateData_Delete(gl->texture_private_data);
			gl->texture_private_data= NULL;
		}

		if (gl->loaded_texture_array)
		{
			UUrMemory_Block_Delete(gl->loaded_texture_array);
			gl->loaded_texture_array= NULL;
		}

		if (gl->engine_initialized)
		{
			gl_sync_to_vtrace(FALSE);
			gl_platform_dispose();
			gl->engine_initialized= FALSE;
		}

		memset(gl, 0, sizeof(struct gl_state_global));
	}

	return;
}

static void gl_texture_reset_all(
	void)
{
	return;
}

static UUtError gl_private_state_new(
	void *in_state_private)
{
	return UUcError_None;
}

static void gl_private_state_delete(
	void *in_state_private)
{
	return;
}

static UUtError gl_change_mode(
        M3tDisplayMode mode)
{
	UUtError error= UUcError_None;
    M3tDisplayMode oldMode= gl->display_mode;

	gl->display_mode= mode;

	// this relies on gl_platform_initialize() doing the resolution
	// switch for us without messing up anything else!!
	if (gl_platform_initialize() == FALSE)
	{
		gl->display_mode= oldMode;
		error= (gl_platform_initialize() == TRUE ? UUcError_None : UUcError_Generic);
	}
	else
	{
		{
			extern int GLgViewportWidth, GLgViewportHeight;
			GL_FXN(glViewport)(0, 0, GLgViewportWidth, GLgViewportHeight);
		}
		// force an update of the view
		gl->camera_mode= _camera_mode_3d;
		gl_camera_update(_camera_mode_2d);
	}


	UUmAssert(gl_GetError() == GL_NO_ERROR);

	return error;
}

static int gl_save_geom_draw_mode= NONE;
static UUtError gl_private_state_update(
	void *in_state_private,
	UUtUns32 in_state_int_flags,
	const UUtInt32 *in_state_int,
	UUtInt32 in_state_ptr_flags,
	void **in_state_ptr)
{
	GLenum gl_fill_mode;
	boolean constant_color_changed= FALSE;

	SP_CALL(ONSPState());
	gl->state_int= (UUtInt32 *)in_state_int;
	gl->state_ptr= in_state_ptr;

#ifdef ENABLE_GL_FOG
	// update fogging
	if (in_state_int_flags & (1<<M3cDrawStateIntType_Fog))
	{
		if ((in_state_int[M3cDrawStateIntType_Fog] == M3cDrawStateFogDisable) &&
			gl->fog_enabled)
		{
			// disable fog
			GL_FXN(glDisable)(GL_FOG);
			gl->fog_enabled= FALSE;
		}
		else if ((in_state_int[M3cDrawStateIntType_Fog] == M3cDrawStateFogEnable) &&
			!gl->fog_enabled && !gl->fog_disabled_3Dfx)
		{
			GL_FXN(glEnable)(GL_FOG);
			gl->fog_enabled= TRUE;
		}
	}
#endif

#ifdef GL_ENABLE_ALPHA_FADE_CODE
	// special frame buffer blend mode (for the invisibility powerup)
	if (in_state_int_flags & (1<<M3cDrawStateIntType_FrameBufferBlendWithConstantAlpha))
	{
		if (in_state_int[M3cDrawStateIntType_FrameBufferBlendWithConstantAlpha])
		{
			gl->blend_to_frame_buffer_with_constant_alpha= TRUE;
		}
		else
		{
			gl->blend_to_frame_buffer_with_constant_alpha= FALSE;
		}
	}
#endif

	// set depth bias if required
	/* nothing uses this - disabling 10/26/2000 S.S.
	if ((in_state_int_flags & (1<<M3cDrawStateIntType_ZBias)) &&
		(in_state_int[M3cDrawStateIntType_ZBias] != 0))
	{
		gl_depth_bias_set((float)in_state_int[M3cDrawStateIntType_ZBias]);
	}
	else if (gl->depth_bias != 0.f)
	{
		gl_depth_bias_set(0.f);
	}*/

	// set depth mode if required
	if ((in_state_int_flags & (1<<M3cDrawStateIntType_ZCompare)) ||
		(in_state_int_flags & (1<<M3cDrawStateIntType_ZWrite)))
	{
		gl_depth_mode_set(
			((UUtBool)(in_state_int[M3cDrawStateIntType_ZCompare]) == M3cDrawState_ZCompare_On),
			((UUtBool)(in_state_int[M3cDrawStateIntType_ZWrite]) == M3cDrawState_ZWrite_On));
	}

	// setup texture maps
#ifdef __SWITCH__
    /* The manager passes a full state snapshot, with separate dirty flags.
     * Recompute the texture from the snapshot even when only another state
     * changed. Otherwise resetting texture0 below silently loses the map. */
    static UUtBool reported_retained_texture = UUcFalse;
    if (!reported_retained_texture &&
        !(in_state_ptr_flags & (1 << M3cDrawStatePtrType_BaseTextureMap)) &&
        in_state_ptr[M3cDrawStatePtrType_BaseTextureMap] != NULL &&
        in_state_int[M3cDrawStateIntType_Appearence] != M3cDrawState_Appearence_Gouraud &&
        in_state_int[M3cDrawStateIntType_Fill] == M3cDrawState_Fill_Solid) {
        UUrStartupMessage("[Switch texture] retained unchanged base map across state update");
        reported_retained_texture = UUcTrue;
    }
#endif
	gl->texture0= gl->texture1= NULL;

	// set base texture map
	if ((in_state_int[M3cDrawStateIntType_Appearence] != M3cDrawState_Appearence_Gouraud) &&
		(in_state_int[M3cDrawStateIntType_Fill] == M3cDrawState_Fill_Solid)
#ifndef __SWITCH__
		&& (in_state_ptr_flags & (1 << M3cDrawStatePtrType_BaseTextureMap))
#endif
		)
	{
		// set texture0 to this base map
		gl->texture0= (M3tTextureMap*)in_state_ptr[M3cDrawStatePtrType_BaseTextureMap];
	}
	else
	{
		gl->texture0= NULL;
	}

	if (in_state_int_flags & (1<<M3cDrawStateIntType_Alpha))
	{
		if (gl->constant_color.a != (UUtUns8)in_state_int[M3cDrawStateIntType_Alpha])
		{
			gl->constant_color.a= (UUtUns8)in_state_int[M3cDrawStateIntType_Alpha];
			constant_color_changed= TRUE;
		}
	}

	if (in_state_int_flags & ((1<<M3cDrawStateIntType_ConstantColor)))
	{
		gl->constant_color.r= (byte)((in_state_int[M3cDrawStateIntType_ConstantColor]&0x00FF0000)>>16);
		gl->constant_color.g= (byte)((in_state_int[M3cDrawStateIntType_ConstantColor]&0x0000FF00)>>8);
		gl->constant_color.b= (byte)(in_state_int[M3cDrawStateIntType_ConstantColor]&0x000000FF);
		constant_color_changed= TRUE;
	}

	if (constant_color_changed)
	{
		GL_FXN(glColor4ub)(gl->constant_color.r, gl->constant_color.g, gl->constant_color.b, gl->constant_color.a);
	}

	// what does this mean?
	/*if (in_state_int_flags & ((1<<M3cDrawStateIntType_Appearence) |
		(1<<M3cDrawStateIntType_Interpolation) |
		(1<<M3cDrawStateIntType_Fill)))
	{
	}*/

	// determine the current geometry drawing mode
	switch (in_state_int[M3cDrawStateIntType_Fill])
	{
		case M3cDrawState_Fill_Point:
		case M3cDrawState_Fill_Line:
			gl->geom_draw_mode= _geom_draw_mode_wireframe;
			gl_fill_mode= GL_LINE;
			break;
		case M3cDrawState_Fill_Solid:
		default:
			gl_fill_mode= GL_FILL;
			switch (in_state_int[M3cDrawStateIntType_Appearence])
			{
				case M3cDrawState_Appearence_Gouraud:
					gl->geom_draw_mode= _geom_draw_mode_gourand;
					break;
				case M3cDrawState_Appearence_Texture_Lit:
				case M3cDrawState_Appearence_Texture_Lit_EnvMap:
				case M3cDrawState_Appearence_Texture_Unlit:
					switch (in_state_int[M3cDrawStateIntType_VertexFormat])
					{
						case M3cDrawStateVertex_Unified:
							switch (in_state_int[M3cDrawStateIntType_Interpolation])
							{
								case M3cDrawState_Interpolation_None:
									gl->geom_draw_mode= _geom_draw_mode_flat;
									break;
								case M3cDrawState_Interpolation_Vertex:
									if ((((M3tTextureMap*)in_state_ptr[M3cDrawStatePtrType_EnvTextureMap]) != NULL) &&
										(gl->constant_color.a == 0xFF))
									{
										gl->texture0= (M3tTextureMap*)in_state_ptr[M3cDrawStatePtrType_EnvTextureMap];
										gl->texture1= (M3tTextureMap*)in_state_ptr[M3cDrawStatePtrType_BaseTextureMap];
										UUmAssert(gl->texture1);

										if (gl_save_geom_draw_mode == NONE)
										{
											if (ONrMotoko_GraphicsQuality_SupportReflectionMapping() == FALSE)
											{
												gl->geom_draw_mode= _geom_draw_mode_environment_map_low_quality;
											}
											else // single-pass multitexture (or multipass per-poly, yuck)
											{
												gl->geom_draw_mode= _geom_draw_mode_environment_map;
											}
										}
										else
										{
											boolean blam= TRUE;
										}
									}
									else
									{
										gl->geom_draw_mode= _geom_draw_mode_default;
									}
									break;
							}
							break;
						case M3cDrawStateVertex_Split:
							gl->geom_draw_mode= _geom_draw_mode_split;
							break;
					}
					break;
				default:
					break;
			}
			break;
	}

	// account for fill mode changes
	{
		static GLenum current_fill_mode= GL_FILL;

		if (gl_fill_mode != current_fill_mode)
		{
			GL_FXN(glPolygonMode)(GL_FRONT_AND_BACK, gl_fill_mode);
			UUmAssert(gl_GetError() == GL_NO_ERROR);
			current_fill_mode= gl_fill_mode;
		}
	}

	if ((in_state_int_flags & (1<<M3cDrawStateIntType_BufferClear)) &&
		(gl->buffer_clear= (boolean)in_state_int[M3cDrawStateIntType_BufferClear]))
	{
		gl->clear_color.a= (float)(((in_state_int[M3cDrawStateIntType_ClearColor]&0xFF000000)>>24) * ONE_OVER_255);
		gl->clear_color.r= (float)(((in_state_int[M3cDrawStateIntType_ClearColor]&0x00FF0000)>>16) * ONE_OVER_255);
		gl->clear_color.g= (float)(((in_state_int[M3cDrawStateIntType_ClearColor]&0x0000FF00)>>8) * ONE_OVER_255);
		gl->clear_color.b= (float)((in_state_int[M3cDrawStateIntType_ClearColor]&0x000000FF) * ONE_OVER_255);
		GL_FXN(glClearColor)(gl->clear_color.r, gl->clear_color.g, gl->clear_color.b, gl->clear_color.a);
	}

	if (in_state_int_flags & (1<<M3cDrawStateIntType_DoubleBuffer))
	{
		gl->double_buffer= (boolean)in_state_int[M3cDrawStateIntType_DoubleBuffer];
	}

	UUmAssert(gl_GetError() == GL_NO_ERROR);

	return UUcError_None;
}

void gl_prepare_multipass_env_map(
	void)
{
	UUmAssert(gl_save_geom_draw_mode == NONE);
	UUmAssert(gl->multitexture == _gl_multitexture_none); // Use The Force, Luke
	gl_save_geom_draw_mode= gl->geom_draw_mode;
	gl->geom_draw_mode= _geom_draw_mode_environment_map_multipass;

	return;
}

void gl_prepare_multipass_base_map(
	void)
{
	UUmAssert(gl->multitexture == _gl_multitexture_none); // Use The Force, Luke
	gl->geom_draw_mode= _geom_draw_mode_base_map_multipass;

	return;
}

void gl_finish_multipass(
	void)
{
	gl->geom_draw_mode= gl_save_geom_draw_mode;
	gl_save_geom_draw_mode= NONE;

	return;
}

static UUtError gl_frame_start(
	UUtUns32 game_ticks_elapsed)
{
	SP_CALL(ONSPGpuBegin());
	if (gl->double_buffer)
	{
		GL_FXN(glDrawBuffer)(GL_BACK);
	}
	else
	{
		GL_FXN(glDrawBuffer)(GL_FRONT);
	}

	if (gl->buffer_clear)
	{
#ifdef __SWITCH__
        /* glClear respects the depth write mask. UI/translucent passes can
         * leave it disabled, so stale depth from another camera/frame may
         * reject otherwise visible world geometry. Restore the actual prior
         * mask after clearing so the legacy state cache stays consistent. */
        GLint previous_depth_mask = GL_TRUE;
        static UUtBool logged_mask = UUcFalse;
        GL_FXN(glGetIntegerv)(GL_DEPTH_WRITEMASK, &previous_depth_mask);
        if (!previous_depth_mask) {
            GL_FXN(glDepthMask)(GL_TRUE);
            if (!logged_mask) {
                UUrStartupMessage("[Switch depth] corrected masked frame depth clear");
                logged_mask = UUcTrue;
            }
        }
#endif
		GL_FXN(glClearColor)(gl->clear_color.r, gl->clear_color.g, gl->clear_color.b, gl->clear_color.a);
		GL_FXN(glClear)(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
#ifdef __SWITCH__
        if (!previous_depth_mask) GL_FXN(glDepthMask)(GL_FALSE);
#endif
	}

	// update fog if required
#ifdef ENABLE_GL_FOG
	{
		static float fog_start= 0.f;
		static float fog_end= 0.f;
		static gl_color_4f fog_color= {FOG_COLOR_GL, FOG_COLOR_GL, FOG_COLOR_GL, 0.f};
		boolean fog_color_changed= FALSE;
		static boolean fog_was_disabled_3Dfx= FALSE;

		if (game_ticks_elapsed > 0) {
			gl_fog_update(game_ticks_elapsed);
		}

		if (gl->fog_start != fog_start)
		{
		#ifdef Z_SCALE
			GL_FXN(glFogf)(GL_FOG_START, gl->fog_start * Z_SCALE);
		#else
			GL_FXN(glFogf)(GL_FOG_START, gl->fog_start);
		#endif
			fog_start= gl->fog_start;
		}
		if (gl->fog_end != fog_end)
		{
		#ifdef Z_SCALE
			GL_FXN(glFogf)(GL_FOG_END, gl->fog_end * Z_SCALE);
		#else
			GL_FXN(glFogf)(GL_FOG_END, gl->fog_end);
		#endif
			fog_end= gl->fog_end;
		}
		if (gl->fog_color.r != fog_color.r)
		{
			fog_color.r= gl->fog_color.r;
			fog_color_changed= TRUE;
		}
		if (gl->fog_color.g != fog_color.g)
		{
			fog_color.g= gl->fog_color.g;
			fog_color_changed= TRUE;
		}
		if (gl->fog_color.b != fog_color.b)
		{
			fog_color.b= gl->fog_color.b;
			fog_color_changed= TRUE;
		}
		if (fog_color_changed)
		{
			GL_FXN(glFogfv)(GL_FOG_COLOR, (float *)&gl->fog_color);
		}
		// can toggle fog on 3Dfx boards for demonstrative purposes
		if (fog_was_disabled_3Dfx != gl->fog_disabled_3Dfx)
		{
			if (gl->fog_disabled_3Dfx == FALSE)
			{
				if (gl->fog_enabled)
				{
					GL_FXN(glEnable)(GL_FOG);
					gl->fog_enabled= TRUE;
				}
				else
				{
					GL_FXN(glDisable)(GL_FOG);
					gl->fog_enabled= FALSE;
				}
			}
			else
			{
				GL_FXN(glDisable)(GL_FOG);
			}
		}
		fog_was_disabled_3Dfx= gl->fog_disabled_3Dfx;
	}
#endif

	if (++gl->frame_count == MAX_INTERNAL_FRAME_COUNT_VALUE)
	{
		gl->frame_count= 0;
	}

//	COrConsole_Printf_Color(2, 0xFF30FF30, 0xFF307030, "texture memory used= %ld bytes", gl->current_texture_memory);

	UUmAssert(gl_GetError() == GL_NO_ERROR);

	return UUcError_None;
}

static UUtError gl_frame_end(
	UUtUns32 *out_texture_bytes_downloaded)
{
	SP_CALL(ONSPGpuEnd());
	*out_texture_bytes_downloaded = 0;

#ifdef __SWITCH__
    /* Assertions do not report GL errors in release builds. Bound logging
       and drain pending errors outside glBegin/glEnd. */
    static unsigned error_reports = 0;
    GLenum error;
    while ((error = GL_FXN(glGetError)()) != GL_NO_ERROR) {
        if (error_reports < 16) {
            ++error_reports;
            UUrStartupMessage("[Switch GL] frame end error=0x%x", (unsigned)error);
        }
    }
#endif
	if (gl->double_buffer)
	{
		gl->gl_display_back_buffer();
	}
	UUmAssert(gl_GetError() == GL_NO_ERROR);

	return UUcError_None;
}

static UUtError gl_frame_sync(
	void)
{
	return UUcError_None;
}

static UUtError gl_screen_capture(
	const UUtRect *in_rect,
	void *out_buffer)
{
	GLint x= in_rect->left;
	GLint y= in_rect->top;
	GLsizei width= in_rect->right - in_rect->left + 1;
	GLsizei height= in_rect->bottom - in_rect->top + 1;

	// unnecessary gl_camera_update(_camera_mode_2d);

	GL_FXN(glReadBuffer)(GL_FRONT);
	GL_FXN(glReadPixels)(x, y, width, height, GL_RGB, GL_UNSIGNED_BYTE, out_buffer);

	UUmAssert(gl_GetError() == GL_NO_ERROR);

	return UUcError_None;
}

static UUtBool gl_point_visible(
	const M3tPointScreen *in_point,
	float in_tolerance)
{
#ifdef __SWITCH__
    /* Screen y is top-origin, GL pixel y is bottom-origin. The old
       height-y formula reads outside the buffer at y=0. Do not round an
       edge coordinate into the next pixel or use an uninitialized depth. */
    GLfloat depth_val = 0.0f;
    if (!isfinite(in_point->x) || !isfinite(in_point->y) ||
        !isfinite(in_point->z) || in_point->x < 0.0f ||
        in_point->y < 0.0f || in_point->x >= gl->display_mode.width ||
        in_point->y >= gl->display_mode.height ||
        in_point->z < 0.0f || in_point->z > 1.0f)
        return UUcFalse;
    GLint x = (GLint)in_point->x;
    GLint y = gl->display_mode.height - 1 - (GLint)in_point->y;
    GL_FXN(glReadBuffer)(GL_BACK);
    SP_CALL(ONSPRead());
    SP_MEASURE(SP_DEPTH_READ, GL_FXN(glReadPixels)(x, y, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, (void *)&depth_val));
    GLenum error = GL_FXN(glGetError)();
    if (error != GL_NO_ERROR) {
        static unsigned reports = 0;
        if (reports < 8) {
            ++reports;
            UUrStartupMessage("[Switch GL] pending error at depth read=0x%x xy=%d,%d",
                              (unsigned)error, (int)x, (int)y);
        }
        return UUcFalse;
    }
#else
	GLfloat depth_val;
	GLint x= MUrUnsignedSmallFloat_To_Uns_Round(in_point->x);
	GLint y= gl->display_mode.height - MUrUnsignedSmallFloat_To_Uns_Round(in_point->y);

	GL_FXN(glReadBuffer)(GL_BACK);
	GL_FXN(glReadPixels)(x, y, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, (void *)&depth_val);
	UUmAssert(gl_GetError() == GL_NO_ERROR);
#endif

	// visible if the point isn't behind the distance stored in the depth buffer
	return (depth_val > in_point->z);
}

static UUtBool gl_single_pass_multitexture_capable(
	void)
{
	return (gl->multitexture != _gl_multitexture_none);
}

static UUtBool gl_support_depth_reads(
	void)
{
	return (!gl->depth_buffer_reads_disabled);
}

#ifdef __SWITCH__
/* Independent submission experiment: identical screen-space positions,
 * homogeneous texture coordinates and colors, different Mesa frontend.
 * No VBOs, shaders or changed projection. */
typedef struct {
    GLfloat position[3];
    GLfloat texcoord[4];
    GLubyte color[4];
} GLSwitchVertex;

static UUtBool gl_switch_use_arrays(void)
{
    static int enabled = -1;
    if (enabled < 0) {
        /* Hardware-tested workaround is now the default. Keep the old
         * path available only for controlled regression/driver tests. */
        FILE *f = fopen("sdmc:/switch/oni/oni_gl_immediate.flag", "rb");
        enabled = f == NULL;
        if (f) fclose(f);
        UUrStartupMessage("[Switch submission] GL geometry frontend=%s (revision 5)",
                          enabled ? "client arrays" : "immediate mode");
    }
    return enabled ? UUcTrue : UUcFalse;
}

static void gl_switch_array_vertex(GLSwitchVertex *out,
                                  const M3tPointScreen *point,
                                  const M3tTextureCoord *uv,
                                  UUtUns32 shade)
{
    out->position[0] = point->x;
    out->position[1] = point->y;
    out->position[2] = ZCOORD(point->z);
    out->texcoord[0] = uv->u * point->invW;
    out->texcoord[1] = uv->v * point->invW;
    out->texcoord[2] = 0.0f;
    out->texcoord[3] = point->invW;
    out->color[0] = (GLubyte)(shade >> 16);
    out->color[1] = (GLubyte)(shade >> 8);
    out->color[2] = (GLubyte)shade;
    out->color[3] = gl->constant_color.a;
}

static void gl_switch_submit_arrays(GLenum mode, GLSwitchVertex *vertices,
                                  GLsizei count)
{
    static UUtBool reported_draw = UUcFalse;
    if (!reported_draw) {
        UUrStartupMessage("[Switch submission] first client-array polygon drawn");
        reported_draw = UUcTrue;
    }
    SP_CALL(ONSPArray((unsigned)count));
#if defined(ONI_SWITCH_PROFILE)
    uint64_t submit_t = ONSPActive && ONSPDetailedDraw ? ONSPNow() : 0;
#endif
    GL_FXN(glEnableClientState)(GL_VERTEX_ARRAY);
    GL_FXN(glEnableClientState)(GL_COLOR_ARRAY);
    GL_FXN(glEnableClientState)(GL_TEXTURE_COORD_ARRAY);
    GL_FXN(glVertexPointer)(3, GL_FLOAT, sizeof(*vertices), vertices[0].position);
    GL_FXN(glColorPointer)(4, GL_UNSIGNED_BYTE, sizeof(*vertices), vertices[0].color);
    GL_FXN(glTexCoordPointer)(4, GL_FLOAT, sizeof(*vertices), vertices[0].texcoord);
    GL_FXN(glDrawArrays)(mode, 0, count);
    GL_FXN(glDisableClientState)(GL_TEXTURE_COORD_ARRAY);
    GL_FXN(glDisableClientState)(GL_COLOR_ARRAY);
    GL_FXN(glDisableClientState)(GL_VERTEX_ARRAY);
    /* Array draws leave the current attributes unspecified. Restore the
     * values the equivalent immediate-mode draw would have left. */
    const GLSwitchVertex *last = &vertices[count - 1];
    GL_FXN(glColor4ub)(last->color[0], last->color[1], last->color[2], last->color[3]);
    GL_FXN(glTexCoord4f)(last->texcoord[0], last->texcoord[1], last->texcoord[2], last->texcoord[3]);
    SP_ADD(SP_ARRAY_SUBMIT,submit_t);
}

/* Opt-in, bounded batches only inside the two unclipped, vertex-shaded
 * mesh triangle loops. No deferred work survives the scope. No triangle
 * reordering, fan conversion, shader or clipping changes. */
#define GL_SWITCH_MESH_BATCH_VERTICES (256 * 3)
static GLSwitchVertex mesh_batch_vertices[GL_SWITCH_MESH_BATCH_VERTICES];
static unsigned mesh_batch_count;
static UUtBool mesh_batch_active;

static void gl_switch_mesh_batch_flush(void)
{
    if (mesh_batch_count) {
        SP_CALL(ONSPBatch(mesh_batch_count / 3));
        gl_switch_submit_arrays(GL_TRIANGLES, mesh_batch_vertices,
                                (GLsizei)mesh_batch_count);
        mesh_batch_count = 0;
    }
}

void gl_switch_mesh_batch_begin(void)
{
    static int enabled = -1;
    if (enabled < 0) {
        FILE *f = fopen("sdmc:/switch/oni/oni_gl_mesh_batch.flag", "rb");
        enabled = f != NULL;
        if (f) fclose(f);
        UUrStartupMessage("[Switch mesh batch] %s (experimental revision 1)",
                          enabled ? "opt-in requested" : "off");
    }
    /* Scope entry follows state commit, and loop performs triangle
     * submission only. Skip additive textures and non-default modes. */
    mesh_batch_active = enabled && gl && gl_switch_use_arrays() &&
        gl->geom_draw_mode == _geom_draw_mode_default &&
        gl->constant_color.a == 255 && gl->texture0 &&
        !(gl->texture0->flags & M3cTextureFlags_Blend_Additive) &&
        !gl->texture0->opengl_dirty;
}

void gl_switch_mesh_batch_end(void)
{
    gl_switch_mesh_batch_flush();
    mesh_batch_active = UUcFalse;
}

static void gl_switch_draw_arrays(GLenum mode, GLSwitchVertex *vertices,
                                  GLsizei count)
{
    if (mesh_batch_active && mode == GL_TRIANGLES && count == 3) {
        if (mesh_batch_count + 3 > GL_SWITCH_MESH_BATCH_VERTICES)
            gl_switch_mesh_batch_flush();
#if defined(ONI_SWITCH_PROFILE)
        uint64_t copy_t = ONSPActive && ONSPDetailedDraw ? ONSPNow() : 0;
#endif
        mesh_batch_vertices[mesh_batch_count++] = vertices[0];
        mesh_batch_vertices[mesh_batch_count++] = vertices[1];
        mesh_batch_vertices[mesh_batch_count++] = vertices[2];
        SP_ADD(SP_ARRAY_SUBMIT,copy_t);
        return;
    }
    gl_switch_mesh_batch_flush();
    gl_switch_submit_arrays(mode, vertices, count);
}
#endif

// gl_triangle()
#define GEOM_TYPE M3tTri
#define GEOM_SPLIT_TYPE M3tTriSplit
#define NUM_VERTICES 3
#define GEOMETRY_MODE GL_TRIANGLES
#define FUNCTION_NAME gl_triangle
#define COUNTER_NAME triCounter
#include "gl_geometry_draw_method.c"

// gl_quad()
#define GEOM_TYPE M3tQuad
#define GEOM_SPLIT_TYPE M3tQuadSplit
#define NUM_VERTICES 4
#define GEOMETRY_MODE GL_TRIANGLE_FAN //GL_QUADS
#define FUNCTION_NAME gl_quad
#define COUNTER_NAME quadCounter
#include "gl_geometry_draw_method.c"

// gl_pent()
#define GEOM_TYPE M3tPent
#define GEOM_SPLIT_TYPE M3tPentSplit
#define NUM_VERTICES 5
#define GEOMETRY_MODE GL_POLYGON
#define FUNCTION_NAME gl_pent
#define COUNTER_NAME pentCounter
#include "gl_geometry_draw_method.c"

static void gl_trisprite(
	const M3tPointScreen *in_points,
	const M3tTextureCoord *in_texture_coords)
{
	// unneccesary gl_camera_update(_camera_mode_2d);

	gl_set_textures(gl->texture0, NULL, NONE, NONE); // this will flush buffers if needed
	GL_FXN(glBegin)(GL_TRIANGLES);
		GL_FXN(glTexCoord2f)(in_texture_coords[0].u, in_texture_coords[0].v);
		GL_FXN(glVertex3f)(in_points[0].x, in_points[0].y, ZCOORD(in_points[0].z));
		GL_FXN(glTexCoord2f)(in_texture_coords[1].u, in_texture_coords[1].v);
		GL_FXN(glVertex3f)(in_points[1].x, in_points[1].y, ZCOORD(in_points[0].z));
		GL_FXN(glTexCoord2f)(in_texture_coords[2].u, in_texture_coords[2].v);
		GL_FXN(glVertex3f)(in_points[2].x, in_points[2].y, ZCOORD(in_points[0].z));
	GL_FXN(glEnd)();

	UUmAssert(gl_GetError() == GL_NO_ERROR);

	return;
}

static void gl_sprite(
	const M3tPointScreen *in_points,
	const M3tTextureCoord *in_texture_coords)
{
	// unneccesary gl_camera_update(_camera_mode_2d);

	gl_set_textures(gl->texture0, NULL, NONE, NONE); // this will flush buffers if needed
	GL_FXN(glBegin)(GL_QUADS);
		GL_FXN(glTexCoord2f)(in_texture_coords[0].u, in_texture_coords[0].v);
		GL_FXN(glVertex3f)(in_points[0].x, in_points[0].y, ZCOORD(in_points[0].z));
		GL_FXN(glTexCoord2f)(in_texture_coords[1].u, in_texture_coords[1].v);
		GL_FXN(glVertex3f)(in_points[1].x, in_points[0].y, ZCOORD(in_points[0].z));
		GL_FXN(glTexCoord2f)(in_texture_coords[3].u, in_texture_coords[3].v);
		GL_FXN(glVertex3f)(in_points[1].x, in_points[1].y, ZCOORD(in_points[0].z));
		GL_FXN(glTexCoord2f)(in_texture_coords[2].u, in_texture_coords[2].v);
		GL_FXN(glVertex3f)(in_points[0].x, in_points[1].y, ZCOORD(in_points[0].z));
	GL_FXN(glEnd)();

	UUmAssert(gl_GetError() == GL_NO_ERROR);

	return;
}

static void gl_sprite_array(
	const M3tPointScreen *in_points,
	const M3tTextureCoord *in_texture_coords,
	const UUtUns32 *in_colors,
	const UUtUns32 in_count)
{
	unsigned long i;

	// unneccesary gl_camera_update(_camera_mode_2d);

	for (i= 0; i<in_count; i++)
	{
		long i2= i*2, i4= i*4;

		gl_set_textures(gl->texture0, NULL, NONE, NONE); // this will flush buffers if needed
		GL_FXN(glBegin)(GL_QUADS);
			GL_FXN(glTexCoord2f)(in_texture_coords[i4].u, in_texture_coords[i4].v);
			GL_FXN(glVertex3f)(in_points[i2].x, in_points[i2].y, ZCOORD(in_points[0].z));
			GL_FXN(glTexCoord2f)(in_texture_coords[i4+1].u, in_texture_coords[i4+1].v);
			GL_FXN(glVertex3f)(in_points[i2+1].x, in_points[i2].y, ZCOORD(in_points[0].z));
			GL_FXN(glTexCoord2f)(in_texture_coords[i4+3].u, in_texture_coords[i4+3].v);
			GL_FXN(glVertex3f)(in_points[i2+1].x, in_points[i2+1].y, ZCOORD(in_points[0].z));
			GL_FXN(glTexCoord2f)(in_texture_coords[i4+2].u, in_texture_coords[i4+2].v);
			GL_FXN(glVertex3f)(in_points[i2].x, in_points[i2+1].y, ZCOORD(in_points[0].z));
		GL_FXN(glEnd)();
	}

	UUmAssert(gl_GetError() == GL_NO_ERROR);

	return;
}

static void gl_point(
	M3tPointScreen *inv_coord)
{
	// unneccesary gl_camera_update(_camera_mode_2d);

	gl_set_textures(NULL, NULL, GL_ONE, GL_ZERO); // set blend mode

	GL_FXN(glBegin)(GL_POINTS);
		GL_FXN(glVertex3f)(inv_coord->x, inv_coord->y, ZCOORD(inv_coord->z));
	GL_FXN(glEnd)();

	UUmAssert(gl_GetError() == GL_NO_ERROR);

	return;
}

static void gl_line(
	UUtUns16 index0,
	UUtUns16 index1)
{
	const M3tPointScreen *screen_points= gl->state_ptr[M3cDrawStatePtrType_ScreenPointArray];
	const M3tPointScreen *our_screen_points[2];

	// unneccesary gl_camera_update(_camera_mode_2d);

	gl_set_textures(NULL, NULL, GL_ONE, GL_ZERO); // set blend mode

	our_screen_points[0]= screen_points + index0;
	our_screen_points[1]= screen_points + index1;

	GL_FXN(glBegin)(GL_LINES);
		GL_FXN(glVertex3f)(our_screen_points[0]->x, our_screen_points[0]->y, ZCOORD(our_screen_points[0]->z));
		GL_FXN(glVertex3f)(our_screen_points[1]->x, our_screen_points[1]->y, ZCOORD(our_screen_points[1]->z));
	GL_FXN(glEnd)();

	UUmAssert(gl_GetError() == GL_NO_ERROR);

	return;
}

#endif // __ONADA__
