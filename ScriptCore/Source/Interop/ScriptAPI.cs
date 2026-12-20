using System;
using System.Runtime.InteropServices;
using System.Text;

namespace ByteForge.Interop;

internal static unsafe partial class ScriptAPI
{
    private const uint InvalidFunction = uint.MaxValue;

    private static uint s_EntityIsValid;
    private static uint s_EntityGetName;
    private static uint s_EntityCreate;
    private static uint s_EntityInstantiate;
    private static uint s_EntityFindByName;
    private static uint s_EntityDestroy;
    private static uint s_EntitySetActive;
    private static uint s_EntityIsActiveSelf;
    private static uint s_EntityIsActiveInHierarchy;
    private static uint s_EntityGetParent;
    private static uint s_EntitySetParent;
    private static uint s_EntityGetChildCount;
    private static uint s_EntityGetChild;
    private static uint s_EntityAddComponent;
    private static uint s_EntityRemoveComponent;

    private static uint s_TransformGetPosition;
    private static uint s_TransformSetPosition;
    private static uint s_TransformGetRotation;
    private static uint s_TransformSetRotation;
    private static uint s_TransformGetScale;
    private static uint s_TransformSetScale;
    private static uint s_TransformGetLocalPosition;
    private static uint s_TransformSetLocalPosition;
    private static uint s_TransformGetLocalRotation;
    private static uint s_TransformSetLocalRotation;
    private static uint s_TransformGetLocalScale;
    private static uint s_TransformSetLocalScale;
    private static uint s_TransformGetRotation3D;
    private static uint s_TransformSetRotation3D;
    private static uint s_TransformGetScale3D;
    private static uint s_TransformSetScale3D;
    private static uint s_TransformGetLocalRotation3D;
    private static uint s_TransformSetLocalRotation3D;
    private static uint s_TransformGetLocalScale3D;
    private static uint s_TransformSetLocalScale3D;
    private static uint s_TransformGetRenderPosition;
    private static uint s_TransformGetRenderRotation;

    private static uint s_SpriteRendererExists;
    private static uint s_SpriteRendererGetSortingLayer;
    private static uint s_SpriteRendererSetSortingLayer;
    private static uint s_SpriteRendererGetSprite;
    private static uint s_SpriteRendererSetSprite;
    private static uint s_SpriteRendererGetColor;
    private static uint s_SpriteRendererSetColor;
    private static uint s_SpriteRendererGetFlipX;
    private static uint s_SpriteRendererSetFlipX;
    private static uint s_SpriteRendererGetFlipY;
    private static uint s_SpriteRendererSetFlipY;

    private static uint s_MeshRendererExists;
    private static uint s_MeshRendererGetShape;
    private static uint s_MeshRendererSetShape;
    private static uint s_MeshRendererGetMesh;
    private static uint s_MeshRendererSetMesh;
    private static uint s_MeshRendererGetMaterial;
    private static uint s_MeshRendererSetMaterial;
    private static uint s_MeshRendererGetColor;
    private static uint s_MeshRendererSetColor;
    private static uint s_MeshRendererGetCastShadows;
    private static uint s_MeshRendererSetCastShadows;
    private static uint s_MeshRendererGetReceiveShadows;
    private static uint s_MeshRendererSetReceiveShadows;

    private static uint s_TilemapExists;
    private static uint s_TilemapGetTileCount;
    private static uint s_TilemapHasTile;
    private static uint s_TilemapGetTileset;
    private static uint s_TilemapGetTile;
    private static uint s_TilemapSetTile;
    private static uint s_TilemapEraseTile;
    private static uint s_TilemapFillRect;
    private static uint s_TilemapEraseRect;
    private static uint s_TilemapFloodFill;
    private static uint s_TilemapClear;
    private static uint s_TilemapWorldToCell;
    private static uint s_TilemapCellToWorld;
    private static uint s_TilesetGetTileCount;
    private static uint s_TilesetGetTileId;

    private static uint s_TextExists;
    private static uint s_TextGetValue;
    private static uint s_TextSetValue;
    private static uint s_TextGetColor;
    private static uint s_TextSetColor;
    private static uint s_TextGetFontSize;
    private static uint s_TextSetFontSize;

    private static uint s_CameraExists;
    private static uint s_CameraGetPrimary;
    private static uint s_CameraMakePrimary;
    private static uint s_CameraGetSize;
    private static uint s_CameraSetSize;
    private static uint s_CameraGetFieldOfView;
    private static uint s_CameraSetFieldOfView;
    private static uint s_CameraGetBackgroundColor;
    private static uint s_CameraSetBackgroundColor;
    private static uint s_CameraWorldToScreen;
    private static uint s_CameraScreenToWorld;
    private static uint s_CameraGetRayOrigin;
    private static uint s_CameraGetRayDirection;

    private static uint s_Light2DExists;
    private static uint s_Light2DGetColor;
    private static uint s_Light2DSetColor;
    private static uint s_Light2DGetIntensity;
    private static uint s_Light2DSetIntensity;
    private static uint s_Light2DGetRadius;
    private static uint s_Light2DSetRadius;
    private static uint s_Light2DGetInnerRadius;
    private static uint s_Light2DSetInnerRadius;
    private static uint s_Light2DGetInnerAngle;
    private static uint s_Light2DSetInnerAngle;
    private static uint s_Light2DGetOuterAngle;
    private static uint s_Light2DSetOuterAngle;

    private static uint s_Light3DExists;
    private static uint s_Light3DGetColor;
    private static uint s_Light3DSetColor;
    private static uint s_Light3DGetIntensity;
    private static uint s_Light3DSetIntensity;
    private static uint s_Light3DGetRange;
    private static uint s_Light3DSetRange;
    private static uint s_Light3DGetCastShadows;
    private static uint s_Light3DSetCastShadows;
    private static uint s_Light3DGetInnerAngle;
    private static uint s_Light3DSetInnerAngle;
    private static uint s_Light3DGetOuterAngle;
    private static uint s_Light3DSetOuterAngle;

    private static uint s_RectTransformExists;
    private static uint s_RectTransformGetPosition;
    private static uint s_RectTransformSetPosition;
    private static uint s_RectTransformGetSize;
    private static uint s_RectTransformSetSize;
    private static uint s_RectTransformGetAnchorMin;
    private static uint s_RectTransformSetAnchorMin;
    private static uint s_RectTransformGetAnchorMax;
    private static uint s_RectTransformSetAnchorMax;
    private static uint s_RectTransformGetPivot;
    private static uint s_RectTransformSetPivot;
    private static uint s_RectTransformMoveToScreen;

    private static uint s_ButtonExists;
    private static uint s_ButtonIsInteractable;
    private static uint s_ButtonSetInteractable;
    private static uint s_ButtonClick;
    private static uint s_ButtonGetNormalColor;
    private static uint s_ButtonSetNormalColor;
    private static uint s_ButtonGetHoveredColor;
    private static uint s_ButtonSetHoveredColor;
    private static uint s_ButtonGetPressedColor;
    private static uint s_ButtonSetPressedColor;
    private static uint s_ButtonGetDisabledColor;
    private static uint s_ButtonSetDisabledColor;

    private static uint s_ImageExists;
    private static uint s_ImageGetColor;
    private static uint s_ImageSetColor;
    private static uint s_ImageGetSprite;
    private static uint s_ImageSetSprite;

    private static uint s_Rigidbody2DExists;
    private static uint s_Rigidbody2DGetLinearVelocity;
    private static uint s_Rigidbody2DSetLinearVelocity;
    private static uint s_Rigidbody2DApplyForce;
    private static uint s_Rigidbody2DApplyImpulse;
    private static uint s_Rigidbody2DGetBodyType;
    private static uint s_Rigidbody2DSetBodyType;
    private static uint s_Rigidbody2DGetGravityScale;
    private static uint s_Rigidbody2DSetGravityScale;
    private static uint s_Rigidbody2DGetFixedRotation;
    private static uint s_Rigidbody2DSetFixedRotation;

    private static uint s_Rigidbody3DExists;
    private static uint s_Rigidbody3DGetLinearVelocity;
    private static uint s_Rigidbody3DSetLinearVelocity;
    private static uint s_Rigidbody3DGetAngularVelocity;
    private static uint s_Rigidbody3DSetAngularVelocity;
    private static uint s_Rigidbody3DApplyForce;
    private static uint s_Rigidbody3DApplyForceAtPosition;
    private static uint s_Rigidbody3DApplyImpulse;
    private static uint s_Rigidbody3DApplyTorque;
    private static uint s_Rigidbody3DGetBodyType;
    private static uint s_Rigidbody3DSetBodyType;
    private static uint s_Rigidbody3DGetMass;
    private static uint s_Rigidbody3DSetMass;
    private static uint s_Rigidbody3DGetGravityScale;
    private static uint s_Rigidbody3DSetGravityScale;
    private static uint s_Rigidbody3DGetLayer;
    private static uint s_Rigidbody3DSetLayer;
    private static uint s_Rigidbody3DMovePosition;
    private static uint s_Rigidbody3DMoveRotation;

    private static uint s_CharacterController3DExists;
    private static uint s_CharacterController3DMove;
    private static uint s_CharacterController3DIsGrounded;
    private static uint s_CharacterController3DGetGroundNormal;
    private static uint s_CharacterController3DGetVelocity;
    private static uint s_CharacterController3DGetCollisionFlags;
    private static uint s_CharacterController3DGetHitBody;
    private static uint s_CharacterController3DGetHitPoint;
    private static uint s_CharacterController3DGetHitNormal;
    private static uint s_CharacterController3DGetHitMoveDirection;

    private static uint s_PhysicsQueryRaycast2D;
    private static uint s_Physics3DQueryRaycast;
    private static uint s_Physics3DQueryRaycastAll;
    private static uint s_Physics3DQueryShapeCast;
    private static uint s_Physics3DQueryOverlap;
    private static uint s_PhysicsGetHitEntity;
    private static uint s_PhysicsGetHitBody;
    private static uint s_PhysicsGetHitPoint;
    private static uint s_PhysicsGetHitNormal;
    private static uint s_PhysicsGetHitDistance;

    private static uint s_AudioSourceExists;
    private static uint s_AudioSourcePlay;
    private static uint s_AudioSourceStop;
    private static uint s_AudioSourceIsPlaying;
    private static uint s_AudioSourceGetVolume;
    private static uint s_AudioSourceSetVolume;
    private static uint s_AudioSourceGetPitch;
    private static uint s_AudioSourceSetPitch;
    private static uint s_AudioSourceGetLoop;
    private static uint s_AudioSourceSetLoop;
    private static uint s_AudioSourceGetSpatialBlend;
    private static uint s_AudioSourceSetSpatialBlend;
    private static uint s_AudioSourceGetMinDistance;
    private static uint s_AudioSourceSetMinDistance;
    private static uint s_AudioSourceGetMaxDistance;
    private static uint s_AudioSourceSetMaxDistance;
    private static uint s_AudioSourceGetRolloff;
    private static uint s_AudioSourceSetRolloff;
    private static uint s_AudioSourceGetDopplerLevel;
    private static uint s_AudioSourceSetDopplerLevel;
    private static uint s_AudioSourceGetSpread;
    private static uint s_AudioSourceSetSpread;
    private static uint s_AudioSourceGetConeInnerAngle;
    private static uint s_AudioSourceSetConeInnerAngle;
    private static uint s_AudioSourceGetConeOuterAngle;
    private static uint s_AudioSourceSetConeOuterAngle;
    private static uint s_AudioSourceGetConeOuterVolume;
    private static uint s_AudioSourceSetConeOuterVolume;
    private static uint s_AudioPlayOneShot;
    private static uint s_AudioPlayClipAtPoint;

    private static uint s_ParticleEmitterExists;
    private static uint s_ParticleEmitterPlay;
    private static uint s_ParticleEmitterStop;
    private static uint s_ParticleEmitterStopEmitting;
    private static uint s_ParticleEmitterIsPlaying;
    private static uint s_ParticleEmitterIsEmitting;
    private static uint s_ParticleEmitterGetSystem;
    private static uint s_ParticleEmitterSetSystem;

    private static uint s_AnimatorExists;
    private static uint s_AnimatorPlay;
    private static uint s_AnimatorStop;
    private static uint s_AnimatorIsPlaying;
    private static uint s_AnimatorGetState;
    private static uint s_AnimatorGetNormalizedTime;
    private static uint s_AnimatorGetSpeed;
    private static uint s_AnimatorSetSpeed;

    private static uint s_PrefabInstantiate;
    private static uint s_PrefabInstantiateAt;
    private static uint s_PrefabInstantiateAsChild;

    private static uint s_SceneLoad;
    private static uint s_SceneLoadByName;

    private static uint s_InputIsKeyDown;
    private static uint s_InputIsKeyPressed;
    private static uint s_InputIsKeyReleased;
    private static uint s_InputIsMouseButtonDown;
    private static uint s_InputIsMouseButtonPressed;
    private static uint s_InputIsMouseButtonReleased;
    private static uint s_InputGetMousePosition;
    private static uint s_InputGetMouseWorldPosition;
    private static uint s_InputGetMouseDelta;
    private static uint s_InputGetScrollDelta;

    private static uint s_TimeDeltaTime;
    private static uint s_TimeElapsed;
    private static uint s_TimeFrameCount;
    private static uint s_TimeUnscaledDeltaTime;
    private static uint s_TimeUnscaledElapsed;
    private static uint s_TimeGetTimeScale;
    private static uint s_TimeSetTimeScale;

    private static uint s_CursorGetMode;
    private static uint s_CursorSetMode;
    private static uint s_WindowIsFullscreen;
    private static uint s_WindowSetFullscreen;
    private static uint s_ApplicationQuit;

    private static uint s_InputActionExists;
    private static uint s_InputActionIsDown;
    private static uint s_InputActionWasPressed;
    private static uint s_InputActionWasReleased;
    private static uint s_InputActionReadValue;
    private static uint s_InputActionsEnableMap;
    private static uint s_InputActionsDisableMap;
    private static uint s_InputActionsIsMapEnabled;

    private static uint s_GamepadIsConnected;
    private static uint s_GamepadGetName;
    private static uint s_GamepadGetType;
    private static uint s_GamepadIsButtonDown;
    private static uint s_GamepadIsButtonPressed;
    private static uint s_GamepadIsButtonReleased;
    private static uint s_GamepadGetAxis;
    private static uint s_GamepadIsTouchDown;
    private static uint s_GamepadIsTouchPressed;
    private static uint s_GamepadIsTouchReleased;
    private static uint s_GamepadGetTouchPosition;
    private static uint s_GamepadGetTouchDelta;
    private static uint s_GamepadGetTouchPressure;
    private static uint s_GamepadGetAngularVelocity;
    private static uint s_GamepadGetRotationDelta;
    private static uint s_GamepadGetAcceleration;
    private static uint s_GamepadSupportsRumble;
    private static uint s_GamepadSupportsTriggerRumble;
    private static uint s_GamepadSupportsLed;
    private static uint s_GamepadSupportsAdaptiveTriggers;
    private static uint s_GamepadSupportsTouchpad;
    private static uint s_GamepadSupportsGyro;
    private static uint s_GamepadSupportsAccelerometer;
    private static uint s_GamepadRumble;
    private static uint s_GamepadRumbleTriggers;
    private static uint s_GamepadSetLed;
    private static uint s_GamepadSetTriggerOff;
    private static uint s_GamepadSetTriggerFeedback;
    private static uint s_GamepadSetTriggerWeapon;
    private static uint s_GamepadSetTriggerVibration;

    internal static bool Bind()
    {
        bool complete = true;

        s_EntityIsValid                            = Resolve("Entity.IsValid",                            "(Entity)->Bool",                                                   ref complete);
        s_EntityGetName                            = Resolve("Entity.GetName",                            "(Entity)->String",                                                 ref complete);
        s_EntityCreate                             = Resolve("Entity.Create",                             "(String)->Entity",                                                 ref complete);
        s_EntityInstantiate                        = Resolve("Entity.Instantiate",                        "(Entity)->Entity",                                                 ref complete);
        s_EntityFindByName                         = Resolve("Entity.FindByName",                         "(String)->Entity",                                                 ref complete);
        s_EntityDestroy                            = Resolve("Entity.Destroy",                            "(Entity)->Void",                                                   ref complete);
        s_EntitySetActive                          = Resolve("Entity.SetActive",                          "(Entity,Bool)->Void",                                              ref complete);
        s_EntityIsActiveSelf                       = Resolve("Entity.IsActiveSelf",                       "(Entity)->Bool",                                                   ref complete);
        s_EntityIsActiveInHierarchy                = Resolve("Entity.IsActiveInHierarchy",                "(Entity)->Bool",                                                   ref complete);
        s_EntityGetParent                          = Resolve("Entity.GetParent",                          "(Entity)->Entity",                                                 ref complete);
        s_EntitySetParent                          = Resolve("Entity.SetParent",                          "(Entity,Entity,Bool)->Void",                                       ref complete);
        s_EntityGetChildCount                      = Resolve("Entity.GetChildCount",                      "(Entity)->Int",                                                    ref complete);
        s_EntityGetChild                           = Resolve("Entity.GetChild",                           "(Entity,Int)->Entity",                                             ref complete);
        s_EntityAddComponent                       = Resolve("Entity.AddComponent",                       "(Entity,String)->Void",                                            ref complete);
        s_EntityRemoveComponent                    = Resolve("Entity.RemoveComponent",                    "(Entity,String)->Void",                                            ref complete);
          
        s_TransformGetPosition                     = Resolve("Transform.GetPosition",                     "(Entity)->Vector3",                                                ref complete);
        s_TransformSetPosition                     = Resolve("Transform.SetPosition",                     "(Entity,Vector3)->Void",                                           ref complete);
        s_TransformGetRotation                     = Resolve("Transform.GetRotation",                     "(Entity)->Float",                                                  ref complete);
        s_TransformSetRotation                     = Resolve("Transform.SetRotation",                     "(Entity,Float)->Void",                                             ref complete);
        s_TransformGetScale                        = Resolve("Transform.GetScale",                        "(Entity)->Vector2",                                                ref complete);
        s_TransformSetScale                        = Resolve("Transform.SetScale",                        "(Entity,Vector2)->Void",                                           ref complete);
        s_TransformGetLocalPosition                = Resolve("Transform.GetLocalPosition",                "(Entity)->Vector3",                                                ref complete);
        s_TransformSetLocalPosition                = Resolve("Transform.SetLocalPosition",                "(Entity,Vector3)->Void",                                           ref complete);
        s_TransformGetLocalRotation                = Resolve("Transform.GetLocalRotation",                "(Entity)->Float",                                                  ref complete);
        s_TransformSetLocalRotation                = Resolve("Transform.SetLocalRotation",                "(Entity,Float)->Void",                                             ref complete);
        s_TransformGetLocalScale                   = Resolve("Transform.GetLocalScale",                   "(Entity)->Vector2",                                                ref complete);
        s_TransformSetLocalScale                   = Resolve("Transform.SetLocalScale",                   "(Entity,Vector2)->Void",                                           ref complete);
        s_TransformGetRotation3D                   = Resolve("Transform.GetRotation3D",                   "(Entity)->Vector4",                                                ref complete);
        s_TransformSetRotation3D                   = Resolve("Transform.SetRotation3D",                   "(Entity,Vector4)->Void",                                           ref complete);
        s_TransformGetScale3D                      = Resolve("Transform.GetScale3D",                      "(Entity)->Vector3",                                                ref complete);
        s_TransformSetScale3D                      = Resolve("Transform.SetScale3D",                      "(Entity,Vector3)->Void",                                           ref complete);
        s_TransformGetLocalRotation3D              = Resolve("Transform.GetLocalRotation3D",              "(Entity)->Vector4",                                                ref complete);
        s_TransformSetLocalRotation3D              = Resolve("Transform.SetLocalRotation3D",              "(Entity,Vector4)->Void",                                           ref complete);
        s_TransformGetLocalScale3D                 = Resolve("Transform.GetLocalScale3D",                 "(Entity)->Vector3",                                                ref complete);
        s_TransformSetLocalScale3D                 = Resolve("Transform.SetLocalScale3D",                 "(Entity,Vector3)->Void",                                           ref complete);
        s_TransformGetRenderPosition               = Resolve("Transform.GetRenderPosition",               "(Entity)->Vector3",                                                ref complete);
        s_TransformGetRenderRotation               = Resolve("Transform.GetRenderRotation",               "(Entity)->Vector4",                                                ref complete);
          
        s_SpriteRendererExists                     = Resolve("SpriteRenderer.Exists",                     "(Entity)->Bool",                                                   ref complete);
        s_SpriteRendererGetSortingLayer            = Resolve("SpriteRenderer.GetSortingLayer",            "(Entity)->Int",                                                    ref complete);
        s_SpriteRendererSetSortingLayer            = Resolve("SpriteRenderer.SetSortingLayer",            "(Entity,Int)->Void",                                               ref complete);
        s_SpriteRendererGetSprite                  = Resolve("SpriteRenderer.GetSprite",                  "(Entity)->Asset:Sprite",                                           ref complete);
        s_SpriteRendererSetSprite                  = Resolve("SpriteRenderer.SetSprite",                  "(Entity,Asset:Sprite)->Void",                                      ref complete);
        s_SpriteRendererGetColor                   = Resolve("SpriteRenderer.GetColor",                   "(Entity)->Vector4",                                                ref complete);
        s_SpriteRendererSetColor                   = Resolve("SpriteRenderer.SetColor",                   "(Entity,Vector4)->Void",                                           ref complete);
        s_SpriteRendererGetFlipX                   = Resolve("SpriteRenderer.GetFlipX",                   "(Entity)->Bool",                                                   ref complete);
        s_SpriteRendererSetFlipX                   = Resolve("SpriteRenderer.SetFlipX",                   "(Entity,Bool)->Void",                                              ref complete);
        s_SpriteRendererGetFlipY                   = Resolve("SpriteRenderer.GetFlipY",                   "(Entity)->Bool",                                                   ref complete);
        s_SpriteRendererSetFlipY                   = Resolve("SpriteRenderer.SetFlipY",                   "(Entity,Bool)->Void",                                              ref complete);

        s_MeshRendererExists                       = Resolve("MeshRenderer.Exists",                       "(Entity)->Bool",                                                   ref complete);
        s_MeshRendererGetShape                     = Resolve("MeshRenderer.GetShape",                     "(Entity)->Int",                                                    ref complete);
        s_MeshRendererSetShape                     = Resolve("MeshRenderer.SetShape",                     "(Entity,Int)->Void",                                               ref complete);
        s_MeshRendererGetMesh                      = Resolve("MeshRenderer.GetMesh",                      "(Entity)->Asset:Mesh",                                             ref complete);
        s_MeshRendererSetMesh                      = Resolve("MeshRenderer.SetMesh",                      "(Entity,Asset:Mesh)->Void",                                        ref complete);
        s_MeshRendererGetMaterial                  = Resolve("MeshRenderer.GetMaterial",                  "(Entity,Int)->Asset:Material",                                     ref complete);
        s_MeshRendererSetMaterial                  = Resolve("MeshRenderer.SetMaterial",                  "(Entity,Int,Asset:Material)->Void",                                ref complete);
        s_MeshRendererGetColor                     = Resolve("MeshRenderer.GetColor",                     "(Entity)->Vector4",                                                ref complete);
        s_MeshRendererSetColor                     = Resolve("MeshRenderer.SetColor",                     "(Entity,Vector4)->Void",                                           ref complete);
        s_MeshRendererGetCastShadows               = Resolve("MeshRenderer.GetCastShadows",               "(Entity)->Bool",                                                   ref complete);
        s_MeshRendererSetCastShadows               = Resolve("MeshRenderer.SetCastShadows",               "(Entity,Bool)->Void",                                              ref complete);
        s_MeshRendererGetReceiveShadows            = Resolve("MeshRenderer.GetReceiveShadows",            "(Entity)->Bool",                                                   ref complete);
        s_MeshRendererSetReceiveShadows            = Resolve("MeshRenderer.SetReceiveShadows",            "(Entity,Bool)->Void",                                              ref complete);
          
        s_TilemapExists                            = Resolve("Tilemap.Exists",                            "(Entity)->Bool",                                                   ref complete);
        s_TilemapGetTileCount                      = Resolve("Tilemap.GetTileCount",                      "(Entity)->Int",                                                    ref complete);
        s_TilemapHasTile                           = Resolve("Tilemap.HasTile",                           "(Entity,Int,Int)->Bool",                                           ref complete);
        s_TilemapGetTileset                        = Resolve("Tilemap.GetTileset",                        "(Entity,Int,Int)->Asset:Tileset",                                  ref complete);
        s_TilemapGetTile                           = Resolve("Tilemap.GetTile",                           "(Entity,Int,Int)->Int",                                            ref complete);
        s_TilemapSetTile                           = Resolve("Tilemap.SetTile",                           "(Entity,Int,Int,Asset:Tileset,Int)->Void",                         ref complete);
        s_TilemapEraseTile                         = Resolve("Tilemap.EraseTile",                         "(Entity,Int,Int)->Void",                                           ref complete);
        s_TilemapFillRect                          = Resolve("Tilemap.FillRect",                          "(Entity,Int,Int,Int,Int,Asset:Tileset,Int)->Void",                 ref complete);
        s_TilemapEraseRect                         = Resolve("Tilemap.EraseRect",                         "(Entity,Int,Int,Int,Int)->Void",                                   ref complete);
        s_TilemapFloodFill                         = Resolve("Tilemap.FloodFill",                         "(Entity,Int,Int,Asset:Tileset,Int)->Bool",                         ref complete);
        s_TilemapClear                             = Resolve("Tilemap.Clear",                             "(Entity)->Void",                                                   ref complete);
        s_TilemapWorldToCell                       = Resolve("Tilemap.WorldToCell",                       "(Entity,Vector2)->Vector2",                                        ref complete);
        s_TilemapCellToWorld                       = Resolve("Tilemap.CellToWorld",                       "(Entity,Int,Int)->Vector2",                                        ref complete);
        s_TilesetGetTileCount                      = Resolve("Tileset.GetTileCount",                      "(Asset:Tileset)->Int",                                             ref complete);
        s_TilesetGetTileId                         = Resolve("Tileset.GetTileId",                         "(Asset:Tileset,Int)->Int",                                         ref complete);
          
        s_TextExists                               = Resolve("Text.Exists",                               "(Entity)->Bool",                                                   ref complete);
        s_TextGetValue                             = Resolve("Text.GetValue",                             "(Entity)->String",                                                 ref complete);
        s_TextSetValue                             = Resolve("Text.SetValue",                             "(Entity,String)->Void",                                            ref complete);
        s_TextGetColor                             = Resolve("Text.GetColor",                             "(Entity)->Vector4",                                                ref complete);
        s_TextSetColor                             = Resolve("Text.SetColor",                             "(Entity,Vector4)->Void",                                           ref complete);
        s_TextGetFontSize                          = Resolve("Text.GetFontSize",                          "(Entity)->Float",                                                  ref complete);
        s_TextSetFontSize                          = Resolve("Text.SetFontSize",                          "(Entity,Float)->Void",                                             ref complete);

        s_CameraExists                             = Resolve("Camera.Exists",                             "(Entity)->Bool",                                                   ref complete);
        s_CameraGetPrimary                         = Resolve("Camera.GetPrimary",                         "()->Entity",                                                       ref complete);
        s_CameraMakePrimary                        = Resolve("Camera.MakePrimary",                        "(Entity)->Void",                                                   ref complete);
        s_CameraGetSize                            = Resolve("Camera.GetSize",                            "(Entity)->Float",                                                  ref complete);
        s_CameraSetSize                            = Resolve("Camera.SetSize",                            "(Entity,Float)->Void",                                             ref complete);
        s_CameraGetFieldOfView                     = Resolve("Camera.GetFieldOfView",                     "(Entity)->Float",                                                  ref complete);
        s_CameraSetFieldOfView                     = Resolve("Camera.SetFieldOfView",                     "(Entity,Float)->Void",                                             ref complete);
        s_CameraGetBackgroundColor                 = Resolve("Camera.GetBackgroundColor",                 "(Entity)->Vector4",                                                ref complete);
        s_CameraSetBackgroundColor                 = Resolve("Camera.SetBackgroundColor",                 "(Entity,Vector4)->Void",                                           ref complete);
        s_CameraWorldToScreen                      = Resolve("Camera.WorldToScreen",                      "(Entity,Vector3)->Vector3",                                        ref complete);
        s_CameraScreenToWorld                      = Resolve("Camera.ScreenToWorld",                      "(Entity,Vector2,Float)->Vector2",                                  ref complete);
        s_CameraGetRayOrigin                       = Resolve("Camera.GetRayOrigin",                       "(Entity,Vector2)->Vector3",                                        ref complete);
        s_CameraGetRayDirection                    = Resolve("Camera.GetRayDirection",                    "(Entity,Vector2)->Vector3",                                        ref complete);

        s_Light2DExists                            = Resolve("Light2D.Exists",                            "(Entity)->Bool",                                                   ref complete);
        s_Light2DGetColor                          = Resolve("Light2D.GetColor",                          "(Entity)->Vector3",                                                ref complete);
        s_Light2DSetColor                          = Resolve("Light2D.SetColor",                          "(Entity,Vector3)->Void",                                           ref complete);
        s_Light2DGetIntensity                      = Resolve("Light2D.GetIntensity",                      "(Entity)->Float",                                                  ref complete);
        s_Light2DSetIntensity                      = Resolve("Light2D.SetIntensity",                      "(Entity,Float)->Void",                                             ref complete);
        s_Light2DGetRadius                         = Resolve("Light2D.GetRadius",                         "(Entity)->Float",                                                  ref complete);
        s_Light2DSetRadius                         = Resolve("Light2D.SetRadius",                         "(Entity,Float)->Void",                                             ref complete);
        s_Light2DGetInnerRadius                    = Resolve("Light2D.GetInnerRadius",                    "(Entity)->Float",                                                  ref complete);
        s_Light2DSetInnerRadius                    = Resolve("Light2D.SetInnerRadius",                    "(Entity,Float)->Void",                                             ref complete);
        s_Light2DGetInnerAngle                     = Resolve("Light2D.GetInnerAngle",                     "(Entity)->Float",                                                  ref complete);
        s_Light2DSetInnerAngle                     = Resolve("Light2D.SetInnerAngle",                     "(Entity,Float)->Void",                                             ref complete);
        s_Light2DGetOuterAngle                     = Resolve("Light2D.GetOuterAngle",                     "(Entity)->Float",                                                  ref complete);
        s_Light2DSetOuterAngle                     = Resolve("Light2D.SetOuterAngle",                     "(Entity,Float)->Void",                                             ref complete);

        s_Light3DExists                            = Resolve("Light3D.Exists",                            "(Entity)->Bool",                                                   ref complete);
        s_Light3DGetColor                          = Resolve("Light3D.GetColor",                          "(Entity)->Vector3",                                                ref complete);
        s_Light3DSetColor                          = Resolve("Light3D.SetColor",                          "(Entity,Vector3)->Void",                                           ref complete);
        s_Light3DGetIntensity                      = Resolve("Light3D.GetIntensity",                      "(Entity)->Float",                                                  ref complete);
        s_Light3DSetIntensity                      = Resolve("Light3D.SetIntensity",                      "(Entity,Float)->Void",                                             ref complete);
        s_Light3DGetRange                          = Resolve("Light3D.GetRange",                          "(Entity)->Float",                                                  ref complete);
        s_Light3DSetRange                          = Resolve("Light3D.SetRange",                          "(Entity,Float)->Void",                                             ref complete);
        s_Light3DGetCastShadows                    = Resolve("Light3D.GetCastShadows",                    "(Entity)->Bool",                                                   ref complete);
        s_Light3DSetCastShadows                    = Resolve("Light3D.SetCastShadows",                    "(Entity,Bool)->Void",                                              ref complete);
        s_Light3DGetInnerAngle                     = Resolve("Light3D.GetInnerAngle",                     "(Entity)->Float",                                                  ref complete);
        s_Light3DSetInnerAngle                     = Resolve("Light3D.SetInnerAngle",                     "(Entity,Float)->Void",                                             ref complete);
        s_Light3DGetOuterAngle                     = Resolve("Light3D.GetOuterAngle",                     "(Entity)->Float",                                                  ref complete);
        s_Light3DSetOuterAngle                     = Resolve("Light3D.SetOuterAngle",                     "(Entity,Float)->Void",                                             ref complete);

        s_RectTransformExists                      = Resolve("RectTransform.Exists",                      "(Entity)->Bool",                                                   ref complete);
        s_RectTransformGetPosition                 = Resolve("RectTransform.GetPosition",                 "(Entity)->Vector2",                                                ref complete);
        s_RectTransformSetPosition                 = Resolve("RectTransform.SetPosition",                 "(Entity,Vector2)->Void",                                           ref complete);
        s_RectTransformGetSize                     = Resolve("RectTransform.GetSize",                     "(Entity)->Vector2",                                                ref complete);
        s_RectTransformSetSize                     = Resolve("RectTransform.SetSize",                     "(Entity,Vector2)->Void",                                           ref complete);
        s_RectTransformGetAnchorMin                = Resolve("RectTransform.GetAnchorMin",                "(Entity)->Vector2",                                                ref complete);
        s_RectTransformSetAnchorMin                = Resolve("RectTransform.SetAnchorMin",                "(Entity,Vector2)->Void",                                           ref complete);
        s_RectTransformGetAnchorMax                = Resolve("RectTransform.GetAnchorMax",                "(Entity)->Vector2",                                                ref complete);
        s_RectTransformSetAnchorMax                = Resolve("RectTransform.SetAnchorMax",                "(Entity,Vector2)->Void",                                           ref complete);
        s_RectTransformGetPivot                    = Resolve("RectTransform.GetPivot",                    "(Entity)->Vector2",                                                ref complete);
        s_RectTransformSetPivot                    = Resolve("RectTransform.SetPivot",                    "(Entity,Vector2)->Void",                                           ref complete);
        s_RectTransformMoveToScreen                = Resolve("RectTransform.MoveToScreen",                "(Entity,Vector2)->Void",                                           ref complete);

        s_ButtonExists                             = Resolve("Button.Exists",                             "(Entity)->Bool",                                                   ref complete);
        s_ButtonIsInteractable                     = Resolve("Button.IsInteractable",                     "(Entity)->Bool",                                                   ref complete);
        s_ButtonSetInteractable                    = Resolve("Button.SetInteractable",                    "(Entity,Bool)->Void",                                              ref complete);
        s_ButtonClick                              = Resolve("Button.Click",                              "(Entity)->Void",                                                   ref complete);
        s_ButtonGetNormalColor                     = Resolve("Button.GetNormalColor",                     "(Entity)->Vector4",                                                ref complete);
        s_ButtonSetNormalColor                     = Resolve("Button.SetNormalColor",                     "(Entity,Vector4)->Void",                                           ref complete);
        s_ButtonGetHoveredColor                    = Resolve("Button.GetHoveredColor",                    "(Entity)->Vector4",                                                ref complete);
        s_ButtonSetHoveredColor                    = Resolve("Button.SetHoveredColor",                    "(Entity,Vector4)->Void",                                           ref complete);
        s_ButtonGetPressedColor                    = Resolve("Button.GetPressedColor",                    "(Entity)->Vector4",                                                ref complete);
        s_ButtonSetPressedColor                    = Resolve("Button.SetPressedColor",                    "(Entity,Vector4)->Void",                                           ref complete);
        s_ButtonGetDisabledColor                   = Resolve("Button.GetDisabledColor",                   "(Entity)->Vector4",                                                ref complete);
        s_ButtonSetDisabledColor                   = Resolve("Button.SetDisabledColor",                   "(Entity,Vector4)->Void",                                           ref complete);

        s_ImageExists                              = Resolve("Image.Exists",                              "(Entity)->Bool",                                                   ref complete);
        s_ImageGetColor                            = Resolve("Image.GetColor",                            "(Entity)->Vector4",                                                ref complete);
        s_ImageSetColor                            = Resolve("Image.SetColor",                            "(Entity,Vector4)->Void",                                           ref complete);
        s_ImageGetSprite                           = Resolve("Image.GetSprite",                           "(Entity)->Asset:Sprite",                                           ref complete);
        s_ImageSetSprite                           = Resolve("Image.SetSprite",                           "(Entity,Asset:Sprite)->Void",                                      ref complete);
          
        s_Rigidbody2DExists                        = Resolve("Rigidbody2D.Exists",                        "(Entity)->Bool",                                                   ref complete);
        s_Rigidbody2DGetLinearVelocity             = Resolve("Rigidbody2D.GetLinearVelocity",             "(Entity)->Vector2",                                                ref complete);
        s_Rigidbody2DSetLinearVelocity             = Resolve("Rigidbody2D.SetLinearVelocity",             "(Entity,Vector2)->Void",                                           ref complete);
        s_Rigidbody2DApplyForce                    = Resolve("Rigidbody2D.ApplyForce",                    "(Entity,Vector2)->Void",                                           ref complete);
        s_Rigidbody2DApplyImpulse                  = Resolve("Rigidbody2D.ApplyImpulse",                  "(Entity,Vector2)->Void",                                           ref complete);
        s_Rigidbody2DGetBodyType                   = Resolve("Rigidbody2D.GetBodyType",                   "(Entity)->Int",                                                    ref complete);
        s_Rigidbody2DSetBodyType                   = Resolve("Rigidbody2D.SetBodyType",                   "(Entity,Int)->Void",                                               ref complete);
        s_Rigidbody2DGetGravityScale               = Resolve("Rigidbody2D.GetGravityScale",               "(Entity)->Float",                                                  ref complete);
        s_Rigidbody2DSetGravityScale               = Resolve("Rigidbody2D.SetGravityScale",               "(Entity,Float)->Void",                                             ref complete);
        s_Rigidbody2DGetFixedRotation              = Resolve("Rigidbody2D.GetFixedRotation",              "(Entity)->Bool",                                                   ref complete);
        s_Rigidbody2DSetFixedRotation              = Resolve("Rigidbody2D.SetFixedRotation",              "(Entity,Bool)->Void",                                              ref complete);
          
        s_Rigidbody3DExists                        = Resolve("Rigidbody3D.Exists",                        "(Entity)->Bool",                                                   ref complete);
        s_Rigidbody3DGetLinearVelocity             = Resolve("Rigidbody3D.GetLinearVelocity",             "(Entity)->Vector3",                                                ref complete);
        s_Rigidbody3DSetLinearVelocity             = Resolve("Rigidbody3D.SetLinearVelocity",             "(Entity,Vector3)->Void",                                           ref complete);
        s_Rigidbody3DGetAngularVelocity            = Resolve("Rigidbody3D.GetAngularVelocity",            "(Entity)->Vector3",                                                ref complete);
        s_Rigidbody3DSetAngularVelocity            = Resolve("Rigidbody3D.SetAngularVelocity",            "(Entity,Vector3)->Void",                                           ref complete);
        s_Rigidbody3DApplyForce                    = Resolve("Rigidbody3D.ApplyForce",                    "(Entity,Vector3)->Void",                                           ref complete);
        s_Rigidbody3DApplyForceAtPosition          = Resolve("Rigidbody3D.ApplyForceAtPosition",          "(Entity,Vector3,Vector3)->Void",                                   ref complete);
        s_Rigidbody3DApplyImpulse                  = Resolve("Rigidbody3D.ApplyImpulse",                  "(Entity,Vector3)->Void",                                           ref complete);
        s_Rigidbody3DApplyTorque                   = Resolve("Rigidbody3D.ApplyTorque",                   "(Entity,Vector3)->Void",                                           ref complete);
        s_Rigidbody3DGetBodyType                   = Resolve("Rigidbody3D.GetBodyType",                   "(Entity)->Int",                                                    ref complete);
        s_Rigidbody3DSetBodyType                   = Resolve("Rigidbody3D.SetBodyType",                   "(Entity,Int)->Void",                                               ref complete);
        s_Rigidbody3DGetMass                       = Resolve("Rigidbody3D.GetMass",                       "(Entity)->Float",                                                  ref complete);
        s_Rigidbody3DSetMass                       = Resolve("Rigidbody3D.SetMass",                       "(Entity,Float)->Void",                                             ref complete);
        s_Rigidbody3DGetGravityScale               = Resolve("Rigidbody3D.GetGravityScale",               "(Entity)->Float",                                                  ref complete);
        s_Rigidbody3DSetGravityScale               = Resolve("Rigidbody3D.SetGravityScale",               "(Entity,Float)->Void",                                             ref complete);
        s_Rigidbody3DGetLayer                      = Resolve("Rigidbody3D.GetLayer",                      "(Entity)->Int",                                                    ref complete);
        s_Rigidbody3DSetLayer                      = Resolve("Rigidbody3D.SetLayer",                      "(Entity,Int)->Void",                                               ref complete);
        s_Rigidbody3DMovePosition                  = Resolve("Rigidbody3D.MovePosition",                  "(Entity,Vector3)->Void",                                           ref complete);
        s_Rigidbody3DMoveRotation                  = Resolve("Rigidbody3D.MoveRotation",                  "(Entity,Vector4)->Void",                                           ref complete);

        s_CharacterController3DExists              = Resolve("CharacterController3D.Exists",              "(Entity)->Bool",                                                   ref complete);
        s_CharacterController3DMove                = Resolve("CharacterController3D.Move",                "(Entity,Vector3)->Void",                                           ref complete);
        s_CharacterController3DIsGrounded          = Resolve("CharacterController3D.IsGrounded",          "(Entity)->Bool",                                                   ref complete);
        s_CharacterController3DGetGroundNormal     = Resolve("CharacterController3D.GetGroundNormal",     "(Entity)->Vector3",                                                ref complete);
        s_CharacterController3DGetVelocity         = Resolve("CharacterController3D.GetVelocity",         "(Entity)->Vector3",                                                ref complete);
        s_CharacterController3DGetCollisionFlags   = Resolve("CharacterController3D.GetCollisionFlags",   "(Entity)->Int",                                                    ref complete);
        s_CharacterController3DGetHitBody          = Resolve("CharacterController3D.GetHitBody",          "(Entity)->Entity",                                                 ref complete);
        s_CharacterController3DGetHitPoint         = Resolve("CharacterController3D.GetHitPoint",         "(Entity)->Vector3",                                                ref complete);
        s_CharacterController3DGetHitNormal        = Resolve("CharacterController3D.GetHitNormal",        "(Entity)->Vector3",                                                ref complete);
        s_CharacterController3DGetHitMoveDirection = Resolve("CharacterController3D.GetHitMoveDirection", "(Entity)->Vector3",                                                ref complete);

        s_PhysicsQueryRaycast2D                    = Resolve("Physics.QueryRaycast2D",                    "(Vector2,Vector2,Float,Int)->Int",                                 ref complete);
        s_Physics3DQueryRaycast                    = Resolve("Physics3D.QueryRaycast",                    "(Vector3,Vector3,Float,Int,Entity,Bool)->Int",                     ref complete);
        s_Physics3DQueryRaycastAll                 = Resolve("Physics3D.QueryRaycastAll",                 "(Vector3,Vector3,Float,Int,Entity,Bool)->Int",                     ref complete);
        s_Physics3DQueryShapeCast                  = Resolve("Physics3D.QueryShapeCast",                  "(Int,Vector3,Vector4,Vector3,Vector3,Float,Int,Entity,Bool)->Int", ref complete);
        s_Physics3DQueryOverlap                    = Resolve("Physics3D.QueryOverlap",                    "(Int,Vector3,Vector4,Vector3,Int,Entity,Bool)->Int",               ref complete);
        s_PhysicsGetHitEntity                      = Resolve("Physics.GetHitEntity",                      "(Int)->Entity",                                                    ref complete);
        s_PhysicsGetHitBody                        = Resolve("Physics.GetHitBody",                        "(Int)->Entity",                                                    ref complete);
        s_PhysicsGetHitPoint                       = Resolve("Physics.GetHitPoint",                       "(Int)->Vector3",                                                   ref complete);
        s_PhysicsGetHitNormal                      = Resolve("Physics.GetHitNormal",                      "(Int)->Vector3",                                                   ref complete);
        s_PhysicsGetHitDistance                    = Resolve("Physics.GetHitDistance",                    "(Int)->Float",                                                     ref complete);
          
        s_AudioSourceExists                        = Resolve("AudioSource.Exists",                        "(Entity)->Bool",                                                   ref complete);
        s_AudioSourcePlay                          = Resolve("AudioSource.Play",                          "(Entity)->Void",                                                   ref complete);
        s_AudioSourceStop                          = Resolve("AudioSource.Stop",                          "(Entity)->Void",                                                   ref complete);
        s_AudioSourceIsPlaying                     = Resolve("AudioSource.IsPlaying",                     "(Entity)->Bool",                                                   ref complete);
        s_AudioSourceGetVolume                     = Resolve("AudioSource.GetVolume",                     "(Entity)->Float",                                                  ref complete);
        s_AudioSourceSetVolume                     = Resolve("AudioSource.SetVolume",                     "(Entity,Float)->Void",                                             ref complete);
        s_AudioSourceGetPitch                      = Resolve("AudioSource.GetPitch",                      "(Entity)->Float",                                                  ref complete);
        s_AudioSourceSetPitch                      = Resolve("AudioSource.SetPitch",                      "(Entity,Float)->Void",                                             ref complete);
        s_AudioSourceGetLoop                       = Resolve("AudioSource.GetLoop",                       "(Entity)->Bool",                                                   ref complete);
        s_AudioSourceSetLoop                       = Resolve("AudioSource.SetLoop",                       "(Entity,Bool)->Void",                                              ref complete);
        s_AudioSourceGetSpatialBlend               = Resolve("AudioSource.GetSpatialBlend",               "(Entity)->Float",                                                  ref complete);
        s_AudioSourceSetSpatialBlend               = Resolve("AudioSource.SetSpatialBlend",               "(Entity,Float)->Void",                                             ref complete);
        s_AudioSourceGetMinDistance                = Resolve("AudioSource.GetMinDistance",                "(Entity)->Float",                                                  ref complete);
        s_AudioSourceSetMinDistance                = Resolve("AudioSource.SetMinDistance",                "(Entity,Float)->Void",                                             ref complete);
        s_AudioSourceGetMaxDistance                = Resolve("AudioSource.GetMaxDistance",                "(Entity)->Float",                                                  ref complete);
        s_AudioSourceSetMaxDistance                = Resolve("AudioSource.SetMaxDistance",                "(Entity,Float)->Void",                                             ref complete);
        s_AudioSourceGetRolloff                    = Resolve("AudioSource.GetRolloff",                    "(Entity)->Int",                                                    ref complete);
        s_AudioSourceSetRolloff                    = Resolve("AudioSource.SetRolloff",                    "(Entity,Int)->Void",                                               ref complete);
        s_AudioSourceGetDopplerLevel               = Resolve("AudioSource.GetDopplerLevel",               "(Entity)->Float",                                                  ref complete);
        s_AudioSourceSetDopplerLevel               = Resolve("AudioSource.SetDopplerLevel",               "(Entity,Float)->Void",                                             ref complete);
        s_AudioSourceGetSpread                     = Resolve("AudioSource.GetSpread",                     "(Entity)->Float",                                                  ref complete);
        s_AudioSourceSetSpread                     = Resolve("AudioSource.SetSpread",                     "(Entity,Float)->Void",                                             ref complete);
        s_AudioSourceGetConeInnerAngle             = Resolve("AudioSource.GetConeInnerAngle",             "(Entity)->Float",                                                  ref complete);
        s_AudioSourceSetConeInnerAngle             = Resolve("AudioSource.SetConeInnerAngle",             "(Entity,Float)->Void",                                             ref complete);
        s_AudioSourceGetConeOuterAngle             = Resolve("AudioSource.GetConeOuterAngle",             "(Entity)->Float",                                                  ref complete);
        s_AudioSourceSetConeOuterAngle             = Resolve("AudioSource.SetConeOuterAngle",             "(Entity,Float)->Void",                                             ref complete);
        s_AudioSourceGetConeOuterVolume            = Resolve("AudioSource.GetConeOuterVolume",            "(Entity)->Float",                                                  ref complete);
        s_AudioSourceSetConeOuterVolume            = Resolve("AudioSource.SetConeOuterVolume",            "(Entity,Float)->Void",                                             ref complete);
        s_AudioPlayOneShot                         = Resolve("Audio.PlayOneShot",                         "(Asset:AudioClip)->Void",                                          ref complete);
        s_AudioPlayClipAtPoint                     = Resolve("Audio.PlayClipAtPoint",                     "(Asset:AudioClip,Vector3,Float)->Void",                            ref complete);

        s_ParticleEmitterExists                    = Resolve("ParticleEmitter.Exists",                    "(Entity)->Bool",                                                   ref complete);
        s_ParticleEmitterPlay                      = Resolve("ParticleEmitter.Play",                      "(Entity)->Void",                                                   ref complete);
        s_ParticleEmitterStop                      = Resolve("ParticleEmitter.Stop",                      "(Entity)->Void",                                                   ref complete);
        s_ParticleEmitterStopEmitting              = Resolve("ParticleEmitter.StopEmitting",              "(Entity)->Void",                                                   ref complete);
        s_ParticleEmitterIsPlaying                 = Resolve("ParticleEmitter.IsPlaying",                 "(Entity)->Bool",                                                   ref complete);
        s_ParticleEmitterIsEmitting                = Resolve("ParticleEmitter.IsEmitting",                "(Entity)->Bool",                                                   ref complete);
        s_ParticleEmitterGetSystem                 = Resolve("ParticleEmitter.GetSystem",                 "(Entity)->Asset:ParticleSystem",                                   ref complete);
        s_ParticleEmitterSetSystem                 = Resolve("ParticleEmitter.SetSystem",                 "(Entity,Asset:ParticleSystem)->Void",                              ref complete);
          
        s_AnimatorExists                           = Resolve("Animator.Exists",                           "(Entity)->Bool",                                                   ref complete);
        s_AnimatorPlay                             = Resolve("Animator.Play",                             "(Entity,String,Bool)->Void",                                       ref complete);
        s_AnimatorStop                             = Resolve("Animator.Stop",                             "(Entity)->Void",                                                   ref complete);
        s_AnimatorIsPlaying                        = Resolve("Animator.IsPlaying",                        "(Entity)->Bool",                                                   ref complete);
        s_AnimatorGetState                         = Resolve("Animator.GetState",                         "(Entity)->String",                                                 ref complete);
        s_AnimatorGetNormalizedTime                = Resolve("Animator.GetNormalizedTime",                "(Entity)->Float",                                                  ref complete);
        s_AnimatorGetSpeed                         = Resolve("Animator.GetSpeed",                         "(Entity)->Float",                                                  ref complete);
        s_AnimatorSetSpeed                         = Resolve("Animator.SetSpeed",                         "(Entity,Float)->Void",                                             ref complete);
          
        s_PrefabInstantiate                        = Resolve("Prefab.Instantiate",                        "(Asset:Prefab)->Entity",                                           ref complete);
        s_PrefabInstantiateAt                      = Resolve("Prefab.InstantiateAt",                      "(Asset:Prefab,Vector2)->Entity",                                   ref complete);
        s_PrefabInstantiateAsChild                 = Resolve("Prefab.InstantiateAsChild",                 "(Asset:Prefab,Entity)->Entity",                                    ref complete);
          
        s_SceneLoad                                = Resolve("Scene.Load",                                "(Asset:Scene)->Void",                                              ref complete);
        s_SceneLoadByName                          = Resolve("Scene.LoadByName",                          "(String)->Void",                                                   ref complete);
          
        s_InputIsKeyDown                           = Resolve("Input.IsKeyDown",                           "(Int)->Bool",                                                      ref complete);
        s_InputIsKeyPressed                        = Resolve("Input.IsKeyPressed",                        "(Int)->Bool",                                                      ref complete);
        s_InputIsKeyReleased                       = Resolve("Input.IsKeyReleased",                       "(Int)->Bool",                                                      ref complete);
        s_InputIsMouseButtonDown                   = Resolve("Input.IsMouseButtonDown",                   "(Int)->Bool",                                                      ref complete);
        s_InputIsMouseButtonPressed                = Resolve("Input.IsMouseButtonPressed",                "(Int)->Bool",                                                      ref complete);
        s_InputIsMouseButtonReleased               = Resolve("Input.IsMouseButtonReleased",               "(Int)->Bool",                                                      ref complete);
        s_InputGetMousePosition                    = Resolve("Input.GetMousePosition",                    "()->Vector2",                                                      ref complete);
        s_InputGetMouseWorldPosition               = Resolve("Input.GetMouseWorldPosition",               "()->Vector2",                                                      ref complete);
        s_InputGetMouseDelta                       = Resolve("Input.GetMouseDelta",                       "()->Vector2",                                                      ref complete);
        s_InputGetScrollDelta                      = Resolve("Input.GetScrollDelta",                      "()->Vector2",                                                      ref complete);

        s_TimeDeltaTime                            = Resolve("Time.DeltaTime",                            "()->Float",                                                        ref complete);
        s_TimeElapsed                              = Resolve("Time.Elapsed",                              "()->Float",                                                        ref complete);
        s_TimeFrameCount                           = Resolve("Time.FrameCount",                           "()->Int",                                                          ref complete);
        s_TimeUnscaledDeltaTime                    = Resolve("Time.UnscaledDeltaTime",                    "()->Float",                                                        ref complete);
        s_TimeUnscaledElapsed                      = Resolve("Time.UnscaledElapsed",                      "()->Float",                                                        ref complete);
        s_TimeGetTimeScale                         = Resolve("Time.GetTimeScale",                         "()->Float",                                                        ref complete);
        s_TimeSetTimeScale                         = Resolve("Time.SetTimeScale",                         "(Float)->Void",                                                    ref complete);

        s_CursorGetMode                            = Resolve("Cursor.GetMode",                            "()->Int",                                                          ref complete);
        s_CursorSetMode                            = Resolve("Cursor.SetMode",                            "(Int)->Void",                                                      ref complete);
        s_WindowIsFullscreen                       = Resolve("Window.IsFullscreen",                       "()->Bool",                                                         ref complete);
        s_WindowSetFullscreen                      = Resolve("Window.SetFullscreen",                      "(Bool)->Void",                                                     ref complete);
        s_ApplicationQuit                          = Resolve("Application.Quit",                          "()->Void",                                                         ref complete);
          
        s_InputActionExists                        = Resolve("InputAction.Exists",                        "(String)->Bool",                                                   ref complete);
        s_InputActionIsDown                        = Resolve("InputAction.IsDown",                        "(String)->Bool",                                                   ref complete);
        s_InputActionWasPressed                    = Resolve("InputAction.WasPressed",                    "(String)->Bool",                                                   ref complete);
        s_InputActionWasReleased                   = Resolve("InputAction.WasReleased",                   "(String)->Bool",                                                   ref complete);
        s_InputActionReadValue                     = Resolve("InputAction.ReadValue",                     "(String)->Vector2",                                                ref complete);
        s_InputActionsEnableMap                    = Resolve("InputActions.EnableMap",                    "(String)->Void",                                                   ref complete);
        s_InputActionsDisableMap                   = Resolve("InputActions.DisableMap",                   "(String)->Void",                                                   ref complete);
        s_InputActionsIsMapEnabled                 = Resolve("InputActions.IsMapEnabled",                 "(String)->Bool",                                                   ref complete);
          
        s_GamepadIsConnected                       = Resolve("Gamepad.IsConnected",                       "(Int)->Bool",                                                      ref complete);
        s_GamepadGetName                           = Resolve("Gamepad.GetName",                           "(Int)->String",                                                    ref complete);
        s_GamepadGetType                           = Resolve("Gamepad.GetType",                           "(Int)->Int",                                                       ref complete);
        s_GamepadIsButtonDown                      = Resolve("Gamepad.IsButtonDown",                      "(Int,Int)->Bool",                                                  ref complete);
        s_GamepadIsButtonPressed                   = Resolve("Gamepad.IsButtonPressed",                   "(Int,Int)->Bool",                                                  ref complete);
        s_GamepadIsButtonReleased                  = Resolve("Gamepad.IsButtonReleased",                  "(Int,Int)->Bool",                                                  ref complete);
        s_GamepadGetAxis                           = Resolve("Gamepad.GetAxis",                           "(Int,Int)->Float",                                                 ref complete);
        s_GamepadIsTouchDown                       = Resolve("Gamepad.IsTouchDown",                       "(Int,Int)->Bool",                                                  ref complete);
        s_GamepadIsTouchPressed                    = Resolve("Gamepad.IsTouchPressed",                    "(Int,Int)->Bool",                                                  ref complete);
        s_GamepadIsTouchReleased                   = Resolve("Gamepad.IsTouchReleased",                   "(Int,Int)->Bool",                                                  ref complete);
        s_GamepadGetTouchPosition                  = Resolve("Gamepad.GetTouchPosition",                  "(Int,Int)->Vector2",                                               ref complete);
        s_GamepadGetTouchDelta                     = Resolve("Gamepad.GetTouchDelta",                     "(Int,Int)->Vector2",                                               ref complete);
        s_GamepadGetTouchPressure                  = Resolve("Gamepad.GetTouchPressure",                  "(Int,Int)->Float",                                                 ref complete);
        s_GamepadGetAngularVelocity                = Resolve("Gamepad.GetAngularVelocity",                "(Int)->Vector3",                                                   ref complete);
        s_GamepadGetRotationDelta                  = Resolve("Gamepad.GetRotationDelta",                  "(Int)->Vector3",                                                   ref complete);
        s_GamepadGetAcceleration                   = Resolve("Gamepad.GetAcceleration",                   "(Int)->Vector3",                                                   ref complete);
        s_GamepadSupportsRumble                    = Resolve("Gamepad.SupportsRumble",                    "(Int)->Bool",                                                      ref complete);
        s_GamepadSupportsTriggerRumble             = Resolve("Gamepad.SupportsTriggerRumble",             "(Int)->Bool",                                                      ref complete);
        s_GamepadSupportsLed                       = Resolve("Gamepad.SupportsLed",                       "(Int)->Bool",                                                      ref complete);
        s_GamepadSupportsAdaptiveTriggers          = Resolve("Gamepad.SupportsAdaptiveTriggers",          "(Int)->Bool",                                                      ref complete);
        s_GamepadSupportsTouchpad                  = Resolve("Gamepad.SupportsTouchpad",                  "(Int)->Bool",                                                      ref complete);
        s_GamepadSupportsGyro                      = Resolve("Gamepad.SupportsGyro",                      "(Int)->Bool",                                                      ref complete);
        s_GamepadSupportsAccelerometer             = Resolve("Gamepad.SupportsAccelerometer",             "(Int)->Bool",                                                      ref complete);
        s_GamepadRumble                            = Resolve("Gamepad.Rumble",                            "(Int,Float,Float,Float)->Bool",                                    ref complete);
        s_GamepadRumbleTriggers                    = Resolve("Gamepad.RumbleTriggers",                    "(Int,Float,Float,Float)->Bool",                                    ref complete);
        s_GamepadSetLed                            = Resolve("Gamepad.SetLed",                            "(Int,Vector3)->Bool",                                              ref complete);
        s_GamepadSetTriggerOff                     = Resolve("Gamepad.SetTriggerOff",                     "(Int,Int)->Bool",                                                  ref complete);
        s_GamepadSetTriggerFeedback                = Resolve("Gamepad.SetTriggerFeedback",                "(Int,Int,Int,Int)->Bool",                                          ref complete);
        s_GamepadSetTriggerWeapon                  = Resolve("Gamepad.SetTriggerWeapon",                  "(Int,Int,Int,Int,Int)->Bool",                                      ref complete);
        s_GamepadSetTriggerVibration               = Resolve("Gamepad.SetTriggerVibration",               "(Int,Int,Int,Int,Int)->Bool",                                      ref complete);

        BindColliders(ref complete);

        return complete;
    }

    // Entity

    public static bool Entity_IsValid(ulong entity) =>
        Call(s_EntityIsValid, new APIValue { Handle = entity }).Bool != 0;

    public static string Entity_GetName(ulong entity) =>
        Call(s_EntityGetName, new APIValue { Handle = entity }).ReadText();

    public static ulong Entity_Create(string name) =>
        CallWithText(s_EntityCreate, name).Handle;

    public static ulong Entity_Instantiate(ulong source) =>
        Call(s_EntityInstantiate, new APIValue { Handle = source }).Handle;

    public static ulong Entity_FindByName(string name) =>
        CallWithText(s_EntityFindByName, name).Handle;

    public static void Entity_Destroy(ulong entity) =>
        Call(s_EntityDestroy, new APIValue { Handle = entity });

    public static void Entity_SetActive(ulong entity, bool active) =>
        Call(s_EntitySetActive, new APIValue { Handle = entity }, new APIValue { Bool = (byte)(active ? 1 : 0) });

    public static bool Entity_IsActiveSelf(ulong entity) =>
        Call(s_EntityIsActiveSelf, new APIValue { Handle = entity }).Bool != 0;

    public static bool Entity_IsActiveInHierarchy(ulong entity) =>
        Call(s_EntityIsActiveInHierarchy, new APIValue { Handle = entity }).Bool != 0;

    public static ulong Entity_GetParent(ulong entity) =>
        Call(s_EntityGetParent, new APIValue { Handle = entity }).Handle;

    public static void Entity_SetParent(ulong entity, ulong parent, bool keepWorldTransform) =>
        Call(s_EntitySetParent, new APIValue { Handle = entity }, new APIValue { Handle = parent },
             new APIValue { Bool = (byte)(keepWorldTransform ? 1 : 0) });

    public static int Entity_GetChildCount(ulong entity) =>
        Call(s_EntityGetChildCount, new APIValue { Handle = entity }).Int;

    public static ulong Entity_GetChild(ulong entity, int index) =>
        Call(s_EntityGetChild, new APIValue { Handle = entity }, new APIValue { Int = index }).Handle;

    public static void Entity_AddComponent(ulong entity, string type) =>
        CallWithEntityAndText(s_EntityAddComponent, entity, type);

    public static void Entity_RemoveComponent(ulong entity, string type) =>
        CallWithEntityAndText(s_EntityRemoveComponent, entity, type);

    // Transform

    public static Vector3 Transform_GetPosition(ulong entity) =>
        Call(s_TransformGetPosition, new APIValue { Handle = entity }).Vector3;

    public static void Transform_SetPosition(ulong entity, Vector3 position) =>
        Call(s_TransformSetPosition, new APIValue { Handle = entity }, new APIValue { Vector3 = position });

    public static float Transform_GetRotation(ulong entity) =>
        Call(s_TransformGetRotation, new APIValue { Handle = entity }).Float;

    public static void Transform_SetRotation(ulong entity, float rotation) =>
        Call(s_TransformSetRotation, new APIValue { Handle = entity }, new APIValue { Float = rotation });

    public static Vector2 Transform_GetScale(ulong entity) =>
        Call(s_TransformGetScale, new APIValue { Handle = entity }).Vector2;

    public static void Transform_SetScale(ulong entity, Vector2 scale) =>
        Call(s_TransformSetScale, new APIValue { Handle = entity }, new APIValue { Vector2 = scale });

    public static Vector3 Transform_GetLocalPosition(ulong entity) =>
        Call(s_TransformGetLocalPosition, new APIValue { Handle = entity }).Vector3;

    public static void Transform_SetLocalPosition(ulong entity, Vector3 position) =>
        Call(s_TransformSetLocalPosition, new APIValue { Handle = entity }, new APIValue { Vector3 = position });

    public static float Transform_GetLocalRotation(ulong entity) =>
        Call(s_TransformGetLocalRotation, new APIValue { Handle = entity }).Float;

    public static void Transform_SetLocalRotation(ulong entity, float rotation) =>
        Call(s_TransformSetLocalRotation, new APIValue { Handle = entity }, new APIValue { Float = rotation });

    public static Vector2 Transform_GetLocalScale(ulong entity) =>
        Call(s_TransformGetLocalScale, new APIValue { Handle = entity }).Vector2;

    public static void Transform_SetLocalScale(ulong entity, Vector2 scale) =>
        Call(s_TransformSetLocalScale, new APIValue { Handle = entity }, new APIValue { Vector2 = scale });

    public static Quaternion Transform_GetRotation3D(ulong entity) =>
        Call(s_TransformGetRotation3D, new APIValue { Handle = entity }).Quaternion;

    public static void Transform_SetRotation3D(ulong entity, Quaternion rotation) =>
        Call(s_TransformSetRotation3D, new APIValue { Handle = entity }, new APIValue { Quaternion = rotation });

    public static Vector3 Transform_GetScale3D(ulong entity) =>
        Call(s_TransformGetScale3D, new APIValue { Handle = entity }).Vector3;

    public static void Transform_SetScale3D(ulong entity, Vector3 scale) =>
        Call(s_TransformSetScale3D, new APIValue { Handle = entity }, new APIValue { Vector3 = scale });

    public static Quaternion Transform_GetLocalRotation3D(ulong entity) =>
        Call(s_TransformGetLocalRotation3D, new APIValue { Handle = entity }).Quaternion;

    public static void Transform_SetLocalRotation3D(ulong entity, Quaternion rotation) =>
        Call(s_TransformSetLocalRotation3D, new APIValue { Handle = entity }, new APIValue { Quaternion = rotation });

    public static Vector3 Transform_GetLocalScale3D(ulong entity) =>
        Call(s_TransformGetLocalScale3D, new APIValue { Handle = entity }).Vector3;

    public static void Transform_SetLocalScale3D(ulong entity, Vector3 scale) =>
        Call(s_TransformSetLocalScale3D, new APIValue { Handle = entity }, new APIValue { Vector3 = scale });

    public static Vector3 Transform_GetRenderPosition(ulong entity) =>
        Call(s_TransformGetRenderPosition, new APIValue { Handle = entity }).Vector3;

    public static Quaternion Transform_GetRenderRotation(ulong entity) =>
        Call(s_TransformGetRenderRotation, new APIValue { Handle = entity }).Quaternion;

    // Sprite Renderer

    public static bool SpriteRenderer_Exists(ulong entity) =>
        Call(s_SpriteRendererExists, new APIValue { Handle = entity }).Bool != 0;

    public static int SpriteRenderer_GetSortingLayer(ulong entity) =>
        Call(s_SpriteRendererGetSortingLayer, new APIValue { Handle = entity }).Int;

    public static void SpriteRenderer_SetSortingLayer(ulong entity, int layer) =>
        Call(s_SpriteRendererSetSortingLayer, new APIValue { Handle = entity }, new APIValue { Int = layer });

    public static Sprite? SpriteRenderer_GetSprite(ulong entity)
    {
        ulong handle = Call(s_SpriteRendererGetSprite, new APIValue { Handle = entity }).Handle;
        return handle != 0 ? new Sprite(handle) : null;
    }

    public static void SpriteRenderer_SetSprite(ulong entity, Sprite? sprite) =>
        Call(s_SpriteRendererSetSprite, new APIValue { Handle = entity },
             new APIValue { Handle = sprite?.Handle ?? 0, AssetType = (byte)AssetType.Sprite });

    public static Vector4 SpriteRenderer_GetColor(ulong entity) =>
        Call(s_SpriteRendererGetColor, new APIValue { Handle = entity }).Vector4;

    public static void SpriteRenderer_SetColor(ulong entity, Vector4 color) =>
        Call(s_SpriteRendererSetColor, new APIValue { Handle = entity }, new APIValue { Vector4 = color });

    public static bool SpriteRenderer_GetFlipX(ulong entity) =>
        Call(s_SpriteRendererGetFlipX, new APIValue { Handle = entity }).Bool != 0;

    public static void SpriteRenderer_SetFlipX(ulong entity, bool flip) =>
        Call(s_SpriteRendererSetFlipX, new APIValue { Handle = entity }, new APIValue { Bool = (byte)(flip ? 1 : 0) });

    public static bool SpriteRenderer_GetFlipY(ulong entity) =>
        Call(s_SpriteRendererGetFlipY, new APIValue { Handle = entity }).Bool != 0;

    public static void SpriteRenderer_SetFlipY(ulong entity, bool flip) =>
        Call(s_SpriteRendererSetFlipY, new APIValue { Handle = entity }, new APIValue { Bool = (byte)(flip ? 1 : 0) });

    // Mesh Renderer

    public static bool MeshRenderer_Exists(ulong entity) =>
        Call(s_MeshRendererExists, new APIValue { Handle = entity }).Bool != 0;

    public static int MeshRenderer_GetShape(ulong entity) =>
        Call(s_MeshRendererGetShape, new APIValue { Handle = entity }).Int;

    public static void MeshRenderer_SetShape(ulong entity, int shape) =>
        Call(s_MeshRendererSetShape, new APIValue { Handle = entity }, new APIValue { Int = shape });

    public static Mesh? MeshRenderer_GetMesh(ulong entity)
    {
        ulong handle = Call(s_MeshRendererGetMesh, new APIValue { Handle = entity }).Handle;
        return handle != 0 ? new Mesh(handle) : null;
    }

    public static void MeshRenderer_SetMesh(ulong entity, Mesh? mesh) =>
        Call(s_MeshRendererSetMesh, new APIValue { Handle = entity },
             new APIValue { Handle = mesh?.Handle ?? 0, AssetType = (byte)AssetType.Mesh });

    public static Material? MeshRenderer_GetMaterial(ulong entity, int slot)
    {
        ulong handle = Call(s_MeshRendererGetMaterial, new APIValue { Handle = entity },
                            new APIValue { Int = slot }).Handle;
        return handle != 0 ? new Material(handle) : null;
    }

    public static void MeshRenderer_SetMaterial(ulong entity, int slot, Material? material) =>
        Call(s_MeshRendererSetMaterial, new APIValue { Handle = entity }, new APIValue { Int = slot },
             new APIValue { Handle = material?.Handle ?? 0, AssetType = (byte)AssetType.Material });

    public static Vector4 MeshRenderer_GetColor(ulong entity) =>
        Call(s_MeshRendererGetColor, new APIValue { Handle = entity }).Vector4;

    public static void MeshRenderer_SetColor(ulong entity, Vector4 color) =>
        Call(s_MeshRendererSetColor, new APIValue { Handle = entity }, new APIValue { Vector4 = color });

    public static bool MeshRenderer_GetCastShadows(ulong entity) =>
        Call(s_MeshRendererGetCastShadows, new APIValue { Handle = entity }).Bool != 0;

    public static void MeshRenderer_SetCastShadows(ulong entity, bool value) =>
        Call(s_MeshRendererSetCastShadows, new APIValue { Handle = entity },
             new APIValue { Bool = (byte)(value ? 1 : 0) });

    public static bool MeshRenderer_GetReceiveShadows(ulong entity) =>
        Call(s_MeshRendererGetReceiveShadows, new APIValue { Handle = entity }).Bool != 0;

    public static void MeshRenderer_SetReceiveShadows(ulong entity, bool value) =>
        Call(s_MeshRendererSetReceiveShadows, new APIValue { Handle = entity },
             new APIValue { Bool = (byte)(value ? 1 : 0) });

    // Tilemap

    public static bool Tilemap_Exists(ulong entity) =>
        Call(s_TilemapExists, EntityValue(entity)).Bool != 0;

    public static int Tilemap_GetTileCount(ulong entity) =>
        Call(s_TilemapGetTileCount, EntityValue(entity)).Int;

    public static bool Tilemap_HasTile(ulong entity, int x, int y) =>
        Call(s_TilemapHasTile, EntityValue(entity), IntValue(x), IntValue(y)).Bool != 0;

    public static Tileset? Tilemap_GetTileset(ulong entity, int x, int y)
    {
        ulong handle = Call(s_TilemapGetTileset, EntityValue(entity), IntValue(x), IntValue(y)).Handle;
        return handle != 0 ? new Tileset(handle) : null;
    }

    public static int Tilemap_GetTile(ulong entity, int x, int y) =>
        Call(s_TilemapGetTile, EntityValue(entity), IntValue(x), IntValue(y)).Int;

    public static void Tilemap_SetTile(ulong entity, int x, int y, Tileset tileset, int tile) =>
        Call(s_TilemapSetTile, EntityValue(entity), IntValue(x), IntValue(y), TilesetValue(tileset), IntValue(tile));

    public static void Tilemap_EraseTile(ulong entity, int x, int y) =>
        Call(s_TilemapEraseTile, EntityValue(entity), IntValue(x), IntValue(y));

    public static void Tilemap_FillRect(ulong entity, Vector2Int from, Vector2Int to, Tileset tileset, int tile) =>
        Call(s_TilemapFillRect, EntityValue(entity), IntValue(from.X), IntValue(from.Y), IntValue(to.X), IntValue(to.Y),
             TilesetValue(tileset), IntValue(tile));

    public static void Tilemap_EraseRect(ulong entity, Vector2Int from, Vector2Int to) =>
        Call(s_TilemapEraseRect, EntityValue(entity), IntValue(from.X), IntValue(from.Y), IntValue(to.X), IntValue(to.Y));

    public static bool Tilemap_FloodFill(ulong entity, int x, int y, Tileset tileset, int tile) =>
        Call(s_TilemapFloodFill, EntityValue(entity), IntValue(x), IntValue(y), TilesetValue(tileset), IntValue(tile)).Bool != 0;

    public static void Tilemap_Clear(ulong entity) =>
        Call(s_TilemapClear, EntityValue(entity));

    public static Vector2 Tilemap_WorldToCell(ulong entity, Vector2 world) =>
        Call(s_TilemapWorldToCell, EntityValue(entity), new APIValue { Vector2 = world }).Vector2;

    public static Vector2 Tilemap_CellToWorld(ulong entity, int x, int y) =>
        Call(s_TilemapCellToWorld, EntityValue(entity), IntValue(x), IntValue(y)).Vector2;

    // Tileset

    public static int Tileset_GetTileCount(Tileset tileset) =>
        Call(s_TilesetGetTileCount, TilesetValue(tileset)).Int;

    public static int Tileset_GetTileId(Tileset tileset, int index) =>
        Call(s_TilesetGetTileId, TilesetValue(tileset), IntValue(index)).Int;

    private static APIValue EntityValue(ulong entity) => new() { Handle = entity };
    private static APIValue IntValue(int value) => new() { Int = value };
    private static APIValue TilesetValue(Tileset? tileset) =>
        new() { Handle = tileset?.Handle ?? 0, AssetType = (byte)AssetType.Tileset };

    // Text

    public static bool Text_Exists(ulong entity) =>
        Call(s_TextExists, new APIValue { Handle = entity }).Bool != 0;

    public static string Text_GetValue(ulong entity) =>
        Call(s_TextGetValue, new APIValue { Handle = entity }).ReadText();

    public static void Text_SetValue(ulong entity, string value)
    {
        byte[] bytes = Encoding.UTF8.GetBytes(value);
        fixed (byte* data = bytes)
        {
            Call(s_TextSetValue, new APIValue { Handle = entity }, new APIValue { Text = data, TextLength = bytes.Length });
        }
    }

    public static Vector4 Text_GetColor(ulong entity) =>
        Call(s_TextGetColor, new APIValue { Handle = entity }).Vector4;

    public static void Text_SetColor(ulong entity, Vector4 color) =>
        Call(s_TextSetColor, new APIValue { Handle = entity }, new APIValue { Vector4 = color });

    public static float Text_GetFontSize(ulong entity) =>
        Call(s_TextGetFontSize, new APIValue { Handle = entity }).Float;

    public static void Text_SetFontSize(ulong entity, float size) =>
        Call(s_TextSetFontSize, new APIValue { Handle = entity }, new APIValue { Float = size });

    // Camera

    public static bool Camera_Exists(ulong entity) =>
        Call(s_CameraExists, new APIValue { Handle = entity }).Bool != 0;

    public static ulong Camera_GetPrimary() => Call(s_CameraGetPrimary).Handle;

    public static void Camera_MakePrimary(ulong entity) => Call(s_CameraMakePrimary, new APIValue { Handle = entity });

    public static float Camera_GetSize(ulong entity) =>
        Call(s_CameraGetSize, new APIValue { Handle = entity }).Float;

    public static void Camera_SetSize(ulong entity, float size) =>
        Call(s_CameraSetSize, new APIValue { Handle = entity }, new APIValue { Float = size });

    public static float Camera_GetFieldOfView(ulong entity) =>
        Call(s_CameraGetFieldOfView, new APIValue { Handle = entity }).Float;

    public static void Camera_SetFieldOfView(ulong entity, float degrees) =>
        Call(s_CameraSetFieldOfView, new APIValue { Handle = entity }, new APIValue { Float = degrees });

    public static Vector4 Camera_GetBackgroundColor(ulong entity) =>
        Call(s_CameraGetBackgroundColor, new APIValue { Handle = entity }).Vector4;

    public static void Camera_SetBackgroundColor(ulong entity, Vector4 color) =>
        Call(s_CameraSetBackgroundColor, new APIValue { Handle = entity }, new APIValue { Vector4 = color });

    public static Vector3 Camera_WorldToScreen(ulong entity, Vector3 world) =>
        Call(s_CameraWorldToScreen, new APIValue { Handle = entity }, new APIValue { Vector3 = world }).Vector3;

    public static Vector2 Camera_ScreenToWorld(ulong entity, Vector2 point, float planeZ) =>
        Call(s_CameraScreenToWorld, new APIValue { Handle = entity }, new APIValue { Vector2 = point },
             new APIValue { Float = planeZ }).Vector2;

    public static Vector3 Camera_GetRayOrigin(ulong entity, Vector2 point) =>
        Call(s_CameraGetRayOrigin, new APIValue { Handle = entity }, new APIValue { Vector2 = point }).Vector3;

    public static Vector3 Camera_GetRayDirection(ulong entity, Vector2 point) =>
        Call(s_CameraGetRayDirection, new APIValue { Handle = entity }, new APIValue { Vector2 = point }).Vector3;

    // Light2D

    public static bool Light2D_Exists(ulong entity) =>
        Call(s_Light2DExists, new APIValue { Handle = entity }).Bool != 0;

    public static Vector3 Light2D_GetColor(ulong entity) =>
        Call(s_Light2DGetColor, new APIValue { Handle = entity }).Vector3;

    public static void Light2D_SetColor(ulong entity, Vector3 color) =>
        Call(s_Light2DSetColor, new APIValue { Handle = entity }, new APIValue { Vector3 = color });

    public static float Light2D_GetIntensity(ulong entity) =>
        Call(s_Light2DGetIntensity, new APIValue { Handle = entity }).Float;

    public static void Light2D_SetIntensity(ulong entity, float intensity) =>
        Call(s_Light2DSetIntensity, new APIValue { Handle = entity }, new APIValue { Float = intensity });

    public static float Light2D_GetRadius(ulong entity) =>
        Call(s_Light2DGetRadius, new APIValue { Handle = entity }).Float;

    public static void Light2D_SetRadius(ulong entity, float radius) =>
        Call(s_Light2DSetRadius, new APIValue { Handle = entity }, new APIValue { Float = radius });

    public static float Light2D_GetInnerRadius(ulong entity) =>
        Call(s_Light2DGetInnerRadius, new APIValue { Handle = entity }).Float;

    public static void Light2D_SetInnerRadius(ulong entity, float radius) =>
        Call(s_Light2DSetInnerRadius, new APIValue { Handle = entity }, new APIValue { Float = radius });

    public static float Light2D_GetInnerAngle(ulong entity) =>
        Call(s_Light2DGetInnerAngle, new APIValue { Handle = entity }).Float;

    public static void Light2D_SetInnerAngle(ulong entity, float degrees) =>
        Call(s_Light2DSetInnerAngle, new APIValue { Handle = entity }, new APIValue { Float = degrees });

    public static float Light2D_GetOuterAngle(ulong entity) =>
        Call(s_Light2DGetOuterAngle, new APIValue { Handle = entity }).Float;

    public static void Light2D_SetOuterAngle(ulong entity, float degrees) =>
        Call(s_Light2DSetOuterAngle, new APIValue { Handle = entity }, new APIValue { Float = degrees });

    // Light3D

    public static bool Light3D_Exists(ulong entity) =>
        Call(s_Light3DExists, new APIValue { Handle = entity }).Bool != 0;

    public static Vector3 Light3D_GetColor(ulong entity) =>
        Call(s_Light3DGetColor, new APIValue { Handle = entity }).Vector3;

    public static void Light3D_SetColor(ulong entity, Vector3 color) =>
        Call(s_Light3DSetColor, new APIValue { Handle = entity }, new APIValue { Vector3 = color });

    public static float Light3D_GetIntensity(ulong entity) =>
        Call(s_Light3DGetIntensity, new APIValue { Handle = entity }).Float;

    public static void Light3D_SetIntensity(ulong entity, float intensity) =>
        Call(s_Light3DSetIntensity, new APIValue { Handle = entity }, new APIValue { Float = intensity });

    public static float Light3D_GetRange(ulong entity) =>
        Call(s_Light3DGetRange, new APIValue { Handle = entity }).Float;

    public static void Light3D_SetRange(ulong entity, float range) =>
        Call(s_Light3DSetRange, new APIValue { Handle = entity }, new APIValue { Float = range });

    public static bool Light3D_GetCastShadows(ulong entity) =>
        Call(s_Light3DGetCastShadows, new APIValue { Handle = entity }).Bool != 0;

    public static void Light3D_SetCastShadows(ulong entity, bool castShadows) =>
        Call(s_Light3DSetCastShadows, new APIValue { Handle = entity },
             new APIValue { Bool = (byte)(castShadows ? 1 : 0) });

    public static float Light3D_GetInnerAngle(ulong entity) =>
        Call(s_Light3DGetInnerAngle, new APIValue { Handle = entity }).Float;

    public static void Light3D_SetInnerAngle(ulong entity, float degrees) =>
        Call(s_Light3DSetInnerAngle, new APIValue { Handle = entity }, new APIValue { Float = degrees });

    public static float Light3D_GetOuterAngle(ulong entity) =>
        Call(s_Light3DGetOuterAngle, new APIValue { Handle = entity }).Float;

    public static void Light3D_SetOuterAngle(ulong entity, float degrees) =>
        Call(s_Light3DSetOuterAngle, new APIValue { Handle = entity }, new APIValue { Float = degrees });

    // RectTransform

    public static bool RectTransform_Exists(ulong entity) =>
        Call(s_RectTransformExists, new APIValue { Handle = entity }).Bool != 0;

    public static Vector2 RectTransform_GetPosition(ulong entity) =>
        Call(s_RectTransformGetPosition, new APIValue { Handle = entity }).Vector2;

    public static void RectTransform_SetPosition(ulong entity, Vector2 position) =>
        Call(s_RectTransformSetPosition, new APIValue { Handle = entity }, new APIValue { Vector2 = position });

    public static Vector2 RectTransform_GetSize(ulong entity) =>
        Call(s_RectTransformGetSize, new APIValue { Handle = entity }).Vector2;

    public static void RectTransform_SetSize(ulong entity, Vector2 size) =>
        Call(s_RectTransformSetSize, new APIValue { Handle = entity }, new APIValue { Vector2 = size });

    public static Vector2 RectTransform_GetAnchorMin(ulong entity) =>
        Call(s_RectTransformGetAnchorMin, new APIValue { Handle = entity }).Vector2;

    public static void RectTransform_SetAnchorMin(ulong entity, Vector2 anchor) =>
        Call(s_RectTransformSetAnchorMin, new APIValue { Handle = entity }, new APIValue { Vector2 = anchor });

    public static Vector2 RectTransform_GetAnchorMax(ulong entity) =>
        Call(s_RectTransformGetAnchorMax, new APIValue { Handle = entity }).Vector2;

    public static void RectTransform_SetAnchorMax(ulong entity, Vector2 anchor) =>
        Call(s_RectTransformSetAnchorMax, new APIValue { Handle = entity }, new APIValue { Vector2 = anchor });

    public static Vector2 RectTransform_GetPivot(ulong entity) =>
        Call(s_RectTransformGetPivot, new APIValue { Handle = entity }).Vector2;

    public static void RectTransform_SetPivot(ulong entity, Vector2 pivot) =>
        Call(s_RectTransformSetPivot, new APIValue { Handle = entity }, new APIValue { Vector2 = pivot });

    public static void RectTransform_MoveToScreen(ulong entity, Vector2 point) =>
        Call(s_RectTransformMoveToScreen, new APIValue { Handle = entity }, new APIValue { Vector2 = point });

    // Button

    public static bool Button_Exists(ulong entity) =>
        Call(s_ButtonExists, new APIValue { Handle = entity }).Bool != 0;

    public static bool Button_IsInteractable(ulong entity) =>
        Call(s_ButtonIsInteractable, new APIValue { Handle = entity }).Bool != 0;

    public static void Button_SetInteractable(ulong entity, bool interactable) =>
        Call(s_ButtonSetInteractable, new APIValue { Handle = entity },
             new APIValue { Bool = (byte)(interactable ? 1 : 0) });

    public static void Button_Click(ulong entity) => Call(s_ButtonClick, new APIValue { Handle = entity });

    public static Vector4 Button_GetNormalColor(ulong entity) =>
        Call(s_ButtonGetNormalColor, new APIValue { Handle = entity }).Vector4;

    public static void Button_SetNormalColor(ulong entity, Vector4 color) =>
        Call(s_ButtonSetNormalColor, new APIValue { Handle = entity }, new APIValue { Vector4 = color });

    public static Vector4 Button_GetHoveredColor(ulong entity) =>
        Call(s_ButtonGetHoveredColor, new APIValue { Handle = entity }).Vector4;

    public static void Button_SetHoveredColor(ulong entity, Vector4 color) =>
        Call(s_ButtonSetHoveredColor, new APIValue { Handle = entity }, new APIValue { Vector4 = color });

    public static Vector4 Button_GetPressedColor(ulong entity) =>
        Call(s_ButtonGetPressedColor, new APIValue { Handle = entity }).Vector4;

    public static void Button_SetPressedColor(ulong entity, Vector4 color) =>
        Call(s_ButtonSetPressedColor, new APIValue { Handle = entity }, new APIValue { Vector4 = color });

    public static Vector4 Button_GetDisabledColor(ulong entity) =>
        Call(s_ButtonGetDisabledColor, new APIValue { Handle = entity }).Vector4;

    public static void Button_SetDisabledColor(ulong entity, Vector4 color) =>
        Call(s_ButtonSetDisabledColor, new APIValue { Handle = entity }, new APIValue { Vector4 = color });

    // Image

    public static bool Image_Exists(ulong entity) =>
        Call(s_ImageExists, new APIValue { Handle = entity }).Bool != 0;

    public static Vector4 Image_GetColor(ulong entity) =>
        Call(s_ImageGetColor, new APIValue { Handle = entity }).Vector4;

    public static void Image_SetColor(ulong entity, Vector4 color) =>
        Call(s_ImageSetColor, new APIValue { Handle = entity }, new APIValue { Vector4 = color });

    public static Sprite? Image_GetSprite(ulong entity)
    {
        ulong handle = Call(s_ImageGetSprite, new APIValue { Handle = entity }).Handle;
        return handle != 0 ? new Sprite(handle) : null;
    }

    public static void Image_SetSprite(ulong entity, Sprite? sprite) =>
        Call(s_ImageSetSprite, new APIValue { Handle = entity },
             new APIValue { Handle = sprite?.Handle ?? 0, AssetType = (byte)AssetType.Sprite });

    // Rigidbody2D

    public static bool Rigidbody2D_Exists(ulong entity) =>
        Call(s_Rigidbody2DExists, new APIValue { Handle = entity }).Bool != 0;

    public static Vector2 Rigidbody2D_GetLinearVelocity(ulong entity) =>
        Call(s_Rigidbody2DGetLinearVelocity, new APIValue { Handle = entity }).Vector2;

    public static void Rigidbody2D_SetLinearVelocity(ulong entity, Vector2 velocity) =>
        Call(s_Rigidbody2DSetLinearVelocity, new APIValue { Handle = entity }, new APIValue { Vector2 = velocity });

    public static void Rigidbody2D_ApplyForce(ulong entity, Vector2 force) =>
        Call(s_Rigidbody2DApplyForce, new APIValue { Handle = entity }, new APIValue { Vector2 = force });

    public static void Rigidbody2D_ApplyImpulse(ulong entity, Vector2 impulse) =>
        Call(s_Rigidbody2DApplyImpulse, new APIValue { Handle = entity }, new APIValue { Vector2 = impulse });

    public static int Rigidbody2D_GetBodyType(ulong entity) =>
        Call(s_Rigidbody2DGetBodyType, new APIValue { Handle = entity }).Int;

    public static void Rigidbody2D_SetBodyType(ulong entity, int type) =>
        Call(s_Rigidbody2DSetBodyType, new APIValue { Handle = entity }, new APIValue { Int = type });

    public static float Rigidbody2D_GetGravityScale(ulong entity) =>
        Call(s_Rigidbody2DGetGravityScale, new APIValue { Handle = entity }).Float;

    public static void Rigidbody2D_SetGravityScale(ulong entity, float scale) =>
        Call(s_Rigidbody2DSetGravityScale, new APIValue { Handle = entity }, new APIValue { Float = scale });

    public static bool Rigidbody2D_GetFixedRotation(ulong entity) =>
        Call(s_Rigidbody2DGetFixedRotation, new APIValue { Handle = entity }).Bool != 0;

    public static void Rigidbody2D_SetFixedRotation(ulong entity, bool value) =>
        Call(s_Rigidbody2DSetFixedRotation, new APIValue { Handle = entity },
             new APIValue { Bool = (byte)(value ? 1 : 0) });

    // Rigidbody3D

    public static bool Rigidbody3D_Exists(ulong entity) =>
        Call(s_Rigidbody3DExists, new APIValue { Handle = entity }).Bool != 0;

    public static Vector3 Rigidbody3D_GetLinearVelocity(ulong entity) =>
        Call(s_Rigidbody3DGetLinearVelocity, new APIValue { Handle = entity }).Vector3;

    public static void Rigidbody3D_SetLinearVelocity(ulong entity, Vector3 velocity) =>
        Call(s_Rigidbody3DSetLinearVelocity, new APIValue { Handle = entity }, new APIValue { Vector3 = velocity });

    public static Vector3 Rigidbody3D_GetAngularVelocity(ulong entity) =>
        Call(s_Rigidbody3DGetAngularVelocity, new APIValue { Handle = entity }).Vector3;

    public static void Rigidbody3D_SetAngularVelocity(ulong entity, Vector3 velocity) =>
        Call(s_Rigidbody3DSetAngularVelocity, new APIValue { Handle = entity }, new APIValue { Vector3 = velocity });

    public static void Rigidbody3D_ApplyForce(ulong entity, Vector3 force) =>
        Call(s_Rigidbody3DApplyForce, new APIValue { Handle = entity }, new APIValue { Vector3 = force });

    public static void Rigidbody3D_ApplyForceAtPosition(ulong entity, Vector3 force, Vector3 position) =>
        Call(s_Rigidbody3DApplyForceAtPosition, new APIValue { Handle = entity }, new APIValue { Vector3 = force },
             new APIValue { Vector3 = position });

    public static void Rigidbody3D_ApplyImpulse(ulong entity, Vector3 impulse) =>
        Call(s_Rigidbody3DApplyImpulse, new APIValue { Handle = entity }, new APIValue { Vector3 = impulse });

    public static void Rigidbody3D_ApplyTorque(ulong entity, Vector3 torque) =>
        Call(s_Rigidbody3DApplyTorque, new APIValue { Handle = entity }, new APIValue { Vector3 = torque });

    public static int Rigidbody3D_GetBodyType(ulong entity) =>
        Call(s_Rigidbody3DGetBodyType, new APIValue { Handle = entity }).Int;

    public static void Rigidbody3D_SetBodyType(ulong entity, int type) =>
        Call(s_Rigidbody3DSetBodyType, new APIValue { Handle = entity }, new APIValue { Int = type });

    public static float Rigidbody3D_GetMass(ulong entity) =>
        Call(s_Rigidbody3DGetMass, new APIValue { Handle = entity }).Float;

    public static void Rigidbody3D_SetMass(ulong entity, float mass) =>
        Call(s_Rigidbody3DSetMass, new APIValue { Handle = entity }, new APIValue { Float = mass });

    public static float Rigidbody3D_GetGravityScale(ulong entity) =>
        Call(s_Rigidbody3DGetGravityScale, new APIValue { Handle = entity }).Float;

    public static void Rigidbody3D_SetGravityScale(ulong entity, float scale) =>
        Call(s_Rigidbody3DSetGravityScale, new APIValue { Handle = entity }, new APIValue { Float = scale });

    public static int Rigidbody3D_GetLayer(ulong entity) =>
        Call(s_Rigidbody3DGetLayer, new APIValue { Handle = entity }).Int;

    public static void Rigidbody3D_SetLayer(ulong entity, int layer) =>
        Call(s_Rigidbody3DSetLayer, new APIValue { Handle = entity }, new APIValue { Int = layer });

    public static void Rigidbody3D_MovePosition(ulong entity, Vector3 position) =>
        Call(s_Rigidbody3DMovePosition, new APIValue { Handle = entity }, new APIValue { Vector3 = position });

    public static void Rigidbody3D_MoveRotation(ulong entity, Quaternion rotation) =>
        Call(s_Rigidbody3DMoveRotation, new APIValue { Handle = entity }, new APIValue { Quaternion = rotation });

    // Character Controller 3D

    public static bool CharacterController3D_Exists(ulong entity) =>
        Call(s_CharacterController3DExists, new APIValue { Handle = entity }).Bool != 0;

    public static void CharacterController3D_Move(ulong entity, Vector3 displacement) =>
        Call(s_CharacterController3DMove, new APIValue { Handle = entity }, new APIValue { Vector3 = displacement });

    public static bool CharacterController3D_IsGrounded(ulong entity) =>
        Call(s_CharacterController3DIsGrounded, new APIValue { Handle = entity }).Bool != 0;

    public static Vector3 CharacterController3D_GetGroundNormal(ulong entity) =>
        Call(s_CharacterController3DGetGroundNormal, new APIValue { Handle = entity }).Vector3;

    public static Vector3 CharacterController3D_GetVelocity(ulong entity) =>
        Call(s_CharacterController3DGetVelocity, new APIValue { Handle = entity }).Vector3;

    public static int CharacterController3D_GetCollisionFlags(ulong entity) =>
        Call(s_CharacterController3DGetCollisionFlags, new APIValue { Handle = entity }).Int;

    public static ulong CharacterController3D_GetHitBody(ulong entity) =>
        Call(s_CharacterController3DGetHitBody, new APIValue { Handle = entity }).Handle;

    public static Vector3 CharacterController3D_GetHitPoint(ulong entity) =>
        Call(s_CharacterController3DGetHitPoint, new APIValue { Handle = entity }).Vector3;

    public static Vector3 CharacterController3D_GetHitNormal(ulong entity) =>
        Call(s_CharacterController3DGetHitNormal, new APIValue { Handle = entity }).Vector3;

    public static Vector3 CharacterController3D_GetHitMoveDirection(ulong entity) =>
        Call(s_CharacterController3DGetHitMoveDirection, new APIValue { Handle = entity }).Vector3;

    // Physics

    public static int Physics_QueryRaycast2D(Vector2 origin, Vector2 direction, float maxDistance, int layerMask) =>
        Call(s_PhysicsQueryRaycast2D, new APIValue { Vector2 = origin }, new APIValue { Vector2 = direction },
             new APIValue { Float = maxDistance }, new APIValue { Int = layerMask }).Int;

    public static int Physics3D_QueryRaycast(Vector3 origin, Vector3 direction, float maxDistance, int layerMask,
                                             ulong ignore, bool hitTriggers) =>
        Call(s_Physics3DQueryRaycast, new APIValue { Vector3 = origin }, new APIValue { Vector3 = direction },
             new APIValue { Float = maxDistance }, new APIValue { Int = layerMask }, new APIValue { Handle = ignore },
             new APIValue { Bool = (byte)(hitTriggers ? 1 : 0) }).Int;

    public static int Physics3D_QueryRaycastAll(Vector3 origin, Vector3 direction, float maxDistance, int layerMask,
                                                ulong ignore, bool hitTriggers) =>
        Call(s_Physics3DQueryRaycastAll, new APIValue { Vector3 = origin }, new APIValue { Vector3 = direction },
             new APIValue { Float = maxDistance }, new APIValue { Int = layerMask }, new APIValue { Handle = ignore },
             new APIValue { Bool = (byte)(hitTriggers ? 1 : 0) }).Int;

    public static int Physics3D_QueryShapeCast(int shape, Vector3 size, Quaternion rotation, Vector3 origin,
                                               Vector3 direction, float maxDistance, int layerMask, ulong ignore,
                                               bool hitTriggers) =>
        Call(s_Physics3DQueryShapeCast, new APIValue { Int = shape }, new APIValue { Vector3 = size },
             new APIValue { Quaternion = rotation }, new APIValue { Vector3 = origin },
             new APIValue { Vector3 = direction }, new APIValue { Float = maxDistance }, new APIValue { Int = layerMask },
             new APIValue { Handle = ignore }, new APIValue { Bool = (byte)(hitTriggers ? 1 : 0) }).Int;

    public static int Physics3D_QueryOverlap(int shape, Vector3 size, Quaternion rotation, Vector3 position,
                                             int layerMask, ulong ignore, bool hitTriggers) =>
        Call(s_Physics3DQueryOverlap, new APIValue { Int = shape }, new APIValue { Vector3 = size },
             new APIValue { Quaternion = rotation }, new APIValue { Vector3 = position },
             new APIValue { Int = layerMask }, new APIValue { Handle = ignore },
             new APIValue { Bool = (byte)(hitTriggers ? 1 : 0) }).Int;

    public static ulong Physics_GetHitEntity(int index) =>
        Call(s_PhysicsGetHitEntity, new APIValue { Int = index }).Handle;

    public static ulong Physics_GetHitBody(int index) =>
        Call(s_PhysicsGetHitBody, new APIValue { Int = index }).Handle;

    public static Vector3 Physics_GetHitPoint(int index) =>
        Call(s_PhysicsGetHitPoint, new APIValue { Int = index }).Vector3;

    public static Vector3 Physics_GetHitNormal(int index) =>
        Call(s_PhysicsGetHitNormal, new APIValue { Int = index }).Vector3;

    public static float Physics_GetHitDistance(int index) =>
        Call(s_PhysicsGetHitDistance, new APIValue { Int = index }).Float;

    // Audio

    public static bool AudioSource_Exists(ulong entity) =>
        Call(s_AudioSourceExists, new APIValue { Handle = entity }).Bool != 0;

    public static void AudioSource_Play(ulong entity) =>
        Call(s_AudioSourcePlay, new APIValue { Handle = entity });

    public static void AudioSource_Stop(ulong entity) =>
        Call(s_AudioSourceStop, new APIValue { Handle = entity });

    public static bool AudioSource_IsPlaying(ulong entity) =>
        Call(s_AudioSourceIsPlaying, new APIValue { Handle = entity }).Bool != 0;

    public static bool AudioSource_GetLoop(ulong entity) =>
        Call(s_AudioSourceGetLoop, new APIValue { Handle = entity }).Bool != 0;

    public static void AudioSource_SetLoop(ulong entity, bool loop) =>
        Call(s_AudioSourceSetLoop, new APIValue { Handle = entity }, new APIValue { Bool = (byte)(loop ? 1 : 0) });

    public static int AudioSource_GetRolloff(ulong entity) =>
        Call(s_AudioSourceGetRolloff, new APIValue { Handle = entity }).Int;

    public static void AudioSource_SetRolloff(ulong entity, int rolloff) =>
        Call(s_AudioSourceSetRolloff, new APIValue { Handle = entity }, new APIValue { Int = rolloff });

    private static float GetSourceFloat(uint function, ulong entity) =>
        Call(function, new APIValue { Handle = entity }).Float;

    private static void SetSourceFloat(uint function, ulong entity, float value) =>
        Call(function, new APIValue { Handle = entity }, new APIValue { Float = value });

    // Particle Emitter

    public static bool ParticleEmitter_Exists(ulong entity) =>
        Call(s_ParticleEmitterExists, EntityValue(entity)).Bool != 0;

    public static void ParticleEmitter_Play(ulong entity) =>
        Call(s_ParticleEmitterPlay, EntityValue(entity));

    public static void ParticleEmitter_Stop(ulong entity) =>
        Call(s_ParticleEmitterStop, EntityValue(entity));

    public static void ParticleEmitter_StopEmitting(ulong entity) =>
        Call(s_ParticleEmitterStopEmitting, EntityValue(entity));

    public static bool ParticleEmitter_IsPlaying(ulong entity) =>
        Call(s_ParticleEmitterIsPlaying, EntityValue(entity)).Bool != 0;

    public static bool ParticleEmitter_IsEmitting(ulong entity) =>
        Call(s_ParticleEmitterIsEmitting, EntityValue(entity)).Bool != 0;

    public static ParticleSystem? ParticleEmitter_GetSystem(ulong entity)
    {
        ulong handle = Call(s_ParticleEmitterGetSystem, EntityValue(entity)).Handle;
        return handle != 0 ? new ParticleSystem(handle) : null;
    }

    public static void ParticleEmitter_SetSystem(ulong entity, ParticleSystem? system) =>
        Call(s_ParticleEmitterSetSystem, EntityValue(entity),
             new APIValue { Handle = system?.Handle ?? 0, AssetType = (byte)AssetType.ParticleSystem });

    public static float AudioSource_GetVolume(ulong entity) => GetSourceFloat(s_AudioSourceGetVolume, entity);
    public static void AudioSource_SetVolume(ulong entity, float value) => SetSourceFloat(s_AudioSourceSetVolume, entity, value);
    public static float AudioSource_GetPitch(ulong entity) => GetSourceFloat(s_AudioSourceGetPitch, entity);
    public static void AudioSource_SetPitch(ulong entity, float value) => SetSourceFloat(s_AudioSourceSetPitch, entity, value);
    public static float AudioSource_GetSpatialBlend(ulong entity) => GetSourceFloat(s_AudioSourceGetSpatialBlend, entity);
    public static void AudioSource_SetSpatialBlend(ulong entity, float value) => SetSourceFloat(s_AudioSourceSetSpatialBlend, entity, value);
    public static float AudioSource_GetMinDistance(ulong entity) => GetSourceFloat(s_AudioSourceGetMinDistance, entity);
    public static void AudioSource_SetMinDistance(ulong entity, float value) => SetSourceFloat(s_AudioSourceSetMinDistance, entity, value);
    public static float AudioSource_GetMaxDistance(ulong entity) => GetSourceFloat(s_AudioSourceGetMaxDistance, entity);
    public static void AudioSource_SetMaxDistance(ulong entity, float value) => SetSourceFloat(s_AudioSourceSetMaxDistance, entity, value);
    public static float AudioSource_GetDopplerLevel(ulong entity) => GetSourceFloat(s_AudioSourceGetDopplerLevel, entity);
    public static void AudioSource_SetDopplerLevel(ulong entity, float value) => SetSourceFloat(s_AudioSourceSetDopplerLevel, entity, value);
    public static float AudioSource_GetSpread(ulong entity) => GetSourceFloat(s_AudioSourceGetSpread, entity);
    public static void AudioSource_SetSpread(ulong entity, float value) => SetSourceFloat(s_AudioSourceSetSpread, entity, value);
    public static float AudioSource_GetConeInnerAngle(ulong entity) => GetSourceFloat(s_AudioSourceGetConeInnerAngle, entity);
    public static void AudioSource_SetConeInnerAngle(ulong entity, float value) => SetSourceFloat(s_AudioSourceSetConeInnerAngle, entity, value);
    public static float AudioSource_GetConeOuterAngle(ulong entity) => GetSourceFloat(s_AudioSourceGetConeOuterAngle, entity);
    public static void AudioSource_SetConeOuterAngle(ulong entity, float value) => SetSourceFloat(s_AudioSourceSetConeOuterAngle, entity, value);
    public static float AudioSource_GetConeOuterVolume(ulong entity) => GetSourceFloat(s_AudioSourceGetConeOuterVolume, entity);
    public static void AudioSource_SetConeOuterVolume(ulong entity, float value) => SetSourceFloat(s_AudioSourceSetConeOuterVolume, entity, value);

    public static void Audio_PlayOneShot(AudioClip? clip) =>
        Call(s_AudioPlayOneShot, new APIValue { Handle = clip?.Handle ?? 0, AssetType = (byte)AssetType.AudioClip });

    public static void Audio_PlayClipAtPoint(AudioClip? clip, Vector3 position, float volume) =>
        Call(s_AudioPlayClipAtPoint, new APIValue { Handle = clip?.Handle ?? 0, AssetType = (byte)AssetType.AudioClip },
             new APIValue { Vector3 = position }, new APIValue { Float = volume });

    // Animator

    public static bool Animator_Exists(ulong entity) =>
        Call(s_AnimatorExists, new APIValue { Handle = entity }).Bool != 0;

    public static void Animator_Play(ulong entity, string state, bool restart)
    {
        byte[] bytes = Encoding.UTF8.GetBytes(state);
        fixed (byte* data = bytes)
        {
            Call(s_AnimatorPlay, new APIValue { Handle = entity },
                 new APIValue { Text = data, TextLength = bytes.Length },
                 new APIValue { Bool = (byte)(restart ? 1 : 0) });
        }
    }

    public static void Animator_Stop(ulong entity) =>
        Call(s_AnimatorStop, new APIValue { Handle = entity });

    public static bool Animator_IsPlaying(ulong entity) =>
        Call(s_AnimatorIsPlaying, new APIValue { Handle = entity }).Bool != 0;

    public static string Animator_GetState(ulong entity) =>
        Call(s_AnimatorGetState, new APIValue { Handle = entity }).ReadText();

    public static float Animator_GetNormalizedTime(ulong entity) =>
        Call(s_AnimatorGetNormalizedTime, new APIValue { Handle = entity }).Float;

    public static float Animator_GetSpeed(ulong entity) =>
        Call(s_AnimatorGetSpeed, new APIValue { Handle = entity }).Float;

    public static void Animator_SetSpeed(ulong entity, float speed) =>
        Call(s_AnimatorSetSpeed, new APIValue { Handle = entity }, new APIValue { Float = speed });

    // Prefab

    public static ulong Prefab_Instantiate(Prefab prefab) =>
        Call(s_PrefabInstantiate, PrefabValue(prefab)).Handle;

    public static ulong Prefab_InstantiateAt(Prefab prefab, Vector2 position) =>
        Call(s_PrefabInstantiateAt, PrefabValue(prefab), new APIValue { Vector2 = position }).Handle;

    public static ulong Prefab_InstantiateAsChild(Prefab prefab, ulong parent) =>
        Call(s_PrefabInstantiateAsChild, PrefabValue(prefab), new APIValue { Handle = parent }).Handle;

    private static APIValue PrefabValue(Prefab prefab) =>
        new() { Handle = prefab.Handle, AssetType = (byte)AssetType.Prefab };

    // Scene

    public static void Scene_Load(SceneAsset scene) =>
        Call(s_SceneLoad, new APIValue { Handle = scene.Handle, AssetType = (byte)AssetType.Scene });

    public static void Scene_LoadByName(string name) =>
        CallWithText(s_SceneLoadByName, name);

    // Input

    public static bool Input_IsKeyDown(int key) =>
        Call(s_InputIsKeyDown, new APIValue { Int = key }).Bool != 0;

    public static bool Input_IsKeyPressed(int key) =>
        Call(s_InputIsKeyPressed, new APIValue { Int = key }).Bool != 0;

    public static bool Input_IsKeyReleased(int key) =>
        Call(s_InputIsKeyReleased, new APIValue { Int = key }).Bool != 0;

    public static bool Input_IsMouseButtonDown(int button) =>
        Call(s_InputIsMouseButtonDown, new APIValue { Int = button }).Bool != 0;

    public static bool Input_IsMouseButtonPressed(int button) =>
        Call(s_InputIsMouseButtonPressed, new APIValue { Int = button }).Bool != 0;

    public static bool Input_IsMouseButtonReleased(int button) =>
        Call(s_InputIsMouseButtonReleased, new APIValue { Int = button }).Bool != 0;

    public static Vector2 Input_GetMousePosition() => Call(s_InputGetMousePosition).Vector2;
    public static Vector2 Input_GetMouseWorldPosition() => Call(s_InputGetMouseWorldPosition).Vector2;
    public static Vector2 Input_GetMouseDelta() => Call(s_InputGetMouseDelta).Vector2;
    public static Vector2 Input_GetScrollDelta() => Call(s_InputGetScrollDelta).Vector2;

    // Time

    public static float Time_DeltaTime() => Call(s_TimeDeltaTime).Float;
    public static float Time_Elapsed() => Call(s_TimeElapsed).Float;
    public static int Time_FrameCount() => Call(s_TimeFrameCount).Int;
    public static float Time_UnscaledDeltaTime() => Call(s_TimeUnscaledDeltaTime).Float;
    public static float Time_UnscaledElapsed() => Call(s_TimeUnscaledElapsed).Float;
    public static float Time_GetTimeScale() => Call(s_TimeGetTimeScale).Float;
    public static void Time_SetTimeScale(float scale) => Call(s_TimeSetTimeScale, new APIValue { Float = scale });

    // Window

    public static int Cursor_GetMode() => Call(s_CursorGetMode).Int;
    public static void Cursor_SetMode(int mode) => Call(s_CursorSetMode, new APIValue { Int = mode });
    public static bool Window_IsFullscreen() => Call(s_WindowIsFullscreen).Bool != 0;

    public static void Window_SetFullscreen(bool fullscreen) =>
        Call(s_WindowSetFullscreen, new APIValue { Bool = (byte)(fullscreen ? 1 : 0) });

    public static void Application_Quit() => Call(s_ApplicationQuit);

    // Input actions

    public static bool InputAction_Exists(string path) =>
        CallWithText(s_InputActionExists, path).Bool != 0;

    public static bool InputAction_IsDown(byte[] path) =>
        CallWithUtf8(s_InputActionIsDown, path).Bool != 0;

    public static bool InputAction_WasPressed(byte[] path) =>
        CallWithUtf8(s_InputActionWasPressed, path).Bool != 0;

    public static bool InputAction_WasReleased(byte[] path) =>
        CallWithUtf8(s_InputActionWasReleased, path).Bool != 0;

    public static Vector2 InputAction_ReadValue(byte[] path) =>
        CallWithUtf8(s_InputActionReadValue, path).Vector2;

    public static void InputActions_EnableMap(string name) =>
        CallWithText(s_InputActionsEnableMap, name);

    public static void InputActions_DisableMap(string name) =>
        CallWithText(s_InputActionsDisableMap, name);

    public static bool InputActions_IsMapEnabled(string name) =>
        CallWithText(s_InputActionsIsMapEnabled, name).Bool != 0;

    // Gamepad

    public static bool Gamepad_IsConnected(int gamepad) =>
        Call(s_GamepadIsConnected, new APIValue { Int = gamepad }).Bool != 0;

    public static string Gamepad_GetName(int gamepad) =>
        Call(s_GamepadGetName, new APIValue { Int = gamepad }).ReadText();

    public static int Gamepad_GetType(int gamepad) =>
        Call(s_GamepadGetType, new APIValue { Int = gamepad }).Int;

    public static bool Gamepad_IsButtonDown(int gamepad, int button) =>
        Call(s_GamepadIsButtonDown, new APIValue { Int = gamepad }, new APIValue { Int = button }).Bool != 0;

    public static bool Gamepad_IsButtonPressed(int gamepad, int button) =>
        Call(s_GamepadIsButtonPressed, new APIValue { Int = gamepad }, new APIValue { Int = button }).Bool != 0;

    public static bool Gamepad_IsButtonReleased(int gamepad, int button) =>
        Call(s_GamepadIsButtonReleased, new APIValue { Int = gamepad }, new APIValue { Int = button }).Bool != 0;

    public static float Gamepad_GetAxis(int gamepad, int axis) =>
        Call(s_GamepadGetAxis, new APIValue { Int = gamepad }, new APIValue { Int = axis }).Float;

    public static bool Gamepad_IsTouchDown(int gamepad, int finger) =>
        Call(s_GamepadIsTouchDown, new APIValue { Int = gamepad }, new APIValue { Int = finger }).Bool != 0;

    public static bool Gamepad_IsTouchPressed(int gamepad, int finger) =>
        Call(s_GamepadIsTouchPressed, new APIValue { Int = gamepad }, new APIValue { Int = finger }).Bool != 0;

    public static bool Gamepad_IsTouchReleased(int gamepad, int finger) =>
        Call(s_GamepadIsTouchReleased, new APIValue { Int = gamepad }, new APIValue { Int = finger }).Bool != 0;

    public static Vector2 Gamepad_GetTouchPosition(int gamepad, int finger) =>
        Call(s_GamepadGetTouchPosition, new APIValue { Int = gamepad }, new APIValue { Int = finger }).Vector2;

    public static Vector2 Gamepad_GetTouchDelta(int gamepad, int finger) =>
        Call(s_GamepadGetTouchDelta, new APIValue { Int = gamepad }, new APIValue { Int = finger }).Vector2;

    public static float Gamepad_GetTouchPressure(int gamepad, int finger) =>
        Call(s_GamepadGetTouchPressure, new APIValue { Int = gamepad }, new APIValue { Int = finger }).Float;

    public static Vector3 Gamepad_GetAngularVelocity(int gamepad) =>
        Call(s_GamepadGetAngularVelocity, new APIValue { Int = gamepad }).Vector3;

    public static Vector3 Gamepad_GetRotationDelta(int gamepad) =>
        Call(s_GamepadGetRotationDelta, new APIValue { Int = gamepad }).Vector3;

    public static Vector3 Gamepad_GetAcceleration(int gamepad) =>
        Call(s_GamepadGetAcceleration, new APIValue { Int = gamepad }).Vector3;

    public static bool Gamepad_SupportsRumble(int gamepad) =>
        Call(s_GamepadSupportsRumble, new APIValue { Int = gamepad }).Bool != 0;

    public static bool Gamepad_SupportsTriggerRumble(int gamepad) =>
        Call(s_GamepadSupportsTriggerRumble, new APIValue { Int = gamepad }).Bool != 0;

    public static bool Gamepad_SupportsLed(int gamepad) =>
        Call(s_GamepadSupportsLed, new APIValue { Int = gamepad }).Bool != 0;

    public static bool Gamepad_SupportsAdaptiveTriggers(int gamepad) =>
        Call(s_GamepadSupportsAdaptiveTriggers, new APIValue { Int = gamepad }).Bool != 0;

    public static bool Gamepad_SupportsTouchpad(int gamepad) =>
        Call(s_GamepadSupportsTouchpad, new APIValue { Int = gamepad }).Bool != 0;

    public static bool Gamepad_SupportsGyro(int gamepad) =>
        Call(s_GamepadSupportsGyro, new APIValue { Int = gamepad }).Bool != 0;

    public static bool Gamepad_SupportsAccelerometer(int gamepad) =>
        Call(s_GamepadSupportsAccelerometer, new APIValue { Int = gamepad }).Bool != 0;

    public static bool Gamepad_Rumble(int gamepad, float lowFrequency, float highFrequency, float duration) =>
        Call(s_GamepadRumble, new APIValue { Int = gamepad }, new APIValue { Float = lowFrequency },
             new APIValue { Float = highFrequency }, new APIValue { Float = duration }).Bool != 0;

    public static bool Gamepad_RumbleTriggers(int gamepad, float left, float right, float duration) =>
        Call(s_GamepadRumbleTriggers, new APIValue { Int = gamepad }, new APIValue { Float = left },
             new APIValue { Float = right }, new APIValue { Float = duration }).Bool != 0;

    public static bool Gamepad_SetLed(int gamepad, Vector3 color) =>
        Call(s_GamepadSetLed, new APIValue { Int = gamepad }, new APIValue { Vector3 = color }).Bool != 0;

    public static bool Gamepad_SetTriggerOff(int gamepad, int trigger) =>
        Call(s_GamepadSetTriggerOff, new APIValue { Int = gamepad }, new APIValue { Int = trigger }).Bool != 0;

    public static bool Gamepad_SetTriggerFeedback(int gamepad, int trigger, int position, int strength) =>
        Call(s_GamepadSetTriggerFeedback, new APIValue { Int = gamepad }, new APIValue { Int = trigger },
             new APIValue { Int = position }, new APIValue { Int = strength }).Bool != 0;

    public static bool Gamepad_SetTriggerWeapon(int gamepad, int trigger, int start, int end, int strength) =>
        Call(s_GamepadSetTriggerWeapon, new APIValue { Int = gamepad }, new APIValue { Int = trigger },
             new APIValue { Int = start }, new APIValue { Int = end }, new APIValue { Int = strength }).Bool != 0;

    public static bool Gamepad_SetTriggerVibration(int gamepad, int trigger, int position, int amplitude, int frequency) =>
        Call(s_GamepadSetTriggerVibration, new APIValue { Int = gamepad }, new APIValue { Int = trigger },
             new APIValue { Int = position }, new APIValue { Int = amplitude }, new APIValue { Int = frequency }).Bool != 0;

    // Plumbing

    private static uint Resolve(string id, string signature, ref bool complete)
    {
        using var idText = new Utf8String(id);
        using var signatureText = new Utf8String(signature);

        uint index = Native.Api.Api_FindFunction(idText.Pointer, signatureText.Pointer);
        if (index == InvalidFunction)
        {
            Log.Error($"Script API function '{id}' {signature} is not provided by the engine");
            complete = false;
        }

        return index;
    }

    private static APIValue Call(uint function, params ReadOnlySpan<APIValue> arguments)
    {
        APIValue result = default;

        fixed (APIValue* data = arguments)
        {
            if (Native.Api.Api_Invoke(function, data, arguments.Length, &result) != 0)
                throw new ScriptException(Marshal.PtrToStringUTF8((IntPtr)Native.Api.Api_GetLastError()) ?? "Unknown engine error");
        }

        return result;
    }

    private static APIValue CallWithText(uint function, string text) =>
        CallWithUtf8(function, Encoding.UTF8.GetBytes(text));

    private static APIValue CallWithUtf8(uint function, byte[] text)
    {
        fixed (byte* data = text)
        {
            return Call(function, new APIValue{ Text = data, TextLength = text.Length });
        }
    }

    private static void CallWithEntityAndText(uint function, ulong entity, string text)
    {
        byte[] bytes = System.Text.Encoding.UTF8.GetBytes(text);
        fixed (byte* data = bytes)
        {
            Call(function, new APIValue { Handle = entity }, new APIValue { Text = data, TextLength = bytes.Length });
        }
    }
}
