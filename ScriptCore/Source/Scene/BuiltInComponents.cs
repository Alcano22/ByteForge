using System;
using System.Collections.Generic;
using ByteForge.Interop;

namespace ByteForge;

internal static class BuiltInComponents
{
    private sealed record Info(Func<ulong, bool> Exists, Func<Entity, Component> Create);

    private static readonly Dictionary<Type, Info> s_Types = new()
    {
        [typeof(Transform)]             = new(static _ => true,                       static entity => new Transform(entity)),
        [typeof(Camera)]                = new(ScriptAPI.Camera_Exists,                static entity => new Camera(entity)),
        [typeof(Light2D)]               = new(ScriptAPI.Light2D_Exists,               static entity => new Light2D(entity)),
        [typeof(Light3D)]               = new(ScriptAPI.Light3D_Exists,               static entity => new Light3D(entity)),
        [typeof(SpriteRenderer)]        = new(ScriptAPI.SpriteRenderer_Exists,        static entity => new SpriteRenderer(entity)),
        [typeof(MeshRenderer)]          = new(ScriptAPI.MeshRenderer_Exists,          static entity => new MeshRenderer(entity)),
        [typeof(Rigidbody2D)]           = new(ScriptAPI.Rigidbody2D_Exists,           static entity => new Rigidbody2D(entity)),
        [typeof(Rigidbody3D)]           = new(ScriptAPI.Rigidbody3D_Exists,           static entity => new Rigidbody3D(entity)),
        [typeof(BoxCollider2D)]         = new(ScriptAPI.BoxCollider2D_Exists,         static entity => new BoxCollider2D(entity)),
        [typeof(CircleCollider2D)]      = new(ScriptAPI.CircleCollider2D_Exists,      static entity => new CircleCollider2D(entity)),
        [typeof(BoxCollider3D)]         = new(ScriptAPI.BoxCollider3D_Exists,         static entity => new BoxCollider3D(entity)),
        [typeof(SphereCollider3D)]      = new(ScriptAPI.SphereCollider3D_Exists,      static entity => new SphereCollider3D(entity)),
        [typeof(CapsuleCollider3D)]     = new(ScriptAPI.CapsuleCollider3D_Exists,     static entity => new CapsuleCollider3D(entity)),
        [typeof(ConvexHullCollider3D)]  = new(ScriptAPI.ConvexHullCollider3D_Exists,  static entity => new ConvexHullCollider3D(entity)),
        [typeof(MeshCollider3D)]        = new(ScriptAPI.MeshCollider3D_Exists,        static entity => new MeshCollider3D(entity)),
        [typeof(CharacterController3D)] = new(ScriptAPI.CharacterController3D_Exists, static entity => new CharacterController3D(entity)),
        [typeof(AudioSource)]           = new(ScriptAPI.AudioSource_Exists,           static entity => new AudioSource(entity)),
        [typeof(Animator)]              = new(ScriptAPI.Animator_Exists,              static entity => new Animator(entity)),
        [typeof(Text)]                  = new(ScriptAPI.Text_Exists,                  static entity => new Text(entity)),
        [typeof(Tilemap)]               = new(ScriptAPI.Tilemap_Exists,               static entity => new Tilemap(entity)),
        [typeof(ParticleEmitter)]       = new(ScriptAPI.ParticleEmitter_Exists,       static entity => new ParticleEmitter(entity)),
        [typeof(RectTransform)]         = new(ScriptAPI.RectTransform_Exists,         static entity => new RectTransform(entity)),
        [typeof(Button)]                = new(ScriptAPI.Button_Exists,                static entity => new Button(entity)),
        [typeof(Image)]                 = new(ScriptAPI.Image_Exists,                 static entity => new Image(entity))
    };

    internal static bool Contains(Type type) => s_Types.ContainsKey(type);

    internal static bool Exists(Type type, ulong entity) => s_Types[type].Exists(entity);

    internal static Component Create(Type type, Entity entity) => s_Types[type].Create(entity);
}
