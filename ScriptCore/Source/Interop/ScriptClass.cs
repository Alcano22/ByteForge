using System;
using System.Linq;
using System.Collections.Generic;
using System.Reflection;
using System.Text;

namespace ByteForge.Interop;

internal enum ScriptFieldType
{
    Bool,
    Int,
    Float,
    Double,
    Vector2,
    Vector3,
    Vector4,
    Entity,
    Asset,
    String
}

internal sealed unsafe class ScriptField(FieldInfo info, ScriptFieldType type, AssetType assetType = AssetType.None,
                                         Type? componentType = null)
{
    public const int MaxValueSize = 16;
    private const int AssetTypeOffset = sizeof(ulong);
    private const int StringLengthOffset = 8;
    private const int ComponentTypeOffset = 8;

    private static readonly Dictionary<Type, ScriptFieldType> s_FieldTypes = new()
    {
        [typeof(bool)]    = ScriptFieldType.Bool,
        [typeof(int)]     = ScriptFieldType.Int,
        [typeof(float)]   = ScriptFieldType.Float,
        [typeof(double)]  = ScriptFieldType.Double,
        [typeof(Vector2)] = ScriptFieldType.Vector2,
        [typeof(Vector3)] = ScriptFieldType.Vector3,
        [typeof(Vector4)] = ScriptFieldType.Vector4,
        [typeof(Entity)]  = ScriptFieldType.Entity,
        [typeof(string)]  = ScriptFieldType.String
    };

    private static readonly Dictionary<Type, AssetType> s_AssetTypes = new()
    {
        [typeof(SceneAsset)]     = AssetType.Scene,
        [typeof(AudioClip)]      = AssetType.AudioClip,
        [typeof(Prefab)]         = AssetType.Prefab,
        [typeof(Sprite)]         = AssetType.Sprite,
        [typeof(Mesh)]           = AssetType.Mesh,
        [typeof(Material)]       = AssetType.Material,
        [typeof(Tileset)]        = AssetType.Tileset,
        [typeof(ParticleSystem)] = AssetType.ParticleSystem
    };

    private readonly byte[]? _componentTypeName =
        componentType != null ? Encoding.UTF8.GetBytes(componentType.FullName + "\0") : null;

    public FieldInfo Info { get; } = info;
    public ScriptFieldType Type { get; } = type;
    public AssetType AssetType { get; } = assetType;
    public Type? ComponentType { get; } = componentType;
    public string Name => Info.Name;

    public static ScriptField? TryCreate(FieldInfo info)
    {
        if (s_FieldTypes.TryGetValue(info.FieldType, out ScriptFieldType type))
            return new ScriptField(info, type);

        if (s_AssetTypes.TryGetValue(info.FieldType, out AssetType assetType))
            return new ScriptField(info, ScriptFieldType.Asset, assetType);

        if (typeof(Component).IsAssignableFrom(info.FieldType) && !info.FieldType.IsAbstract)
            return new ScriptField(info, ScriptFieldType.Entity, componentType: info.FieldType);

        return null;
    }

    public void Emit(object? target, delegate* unmanaged<byte*, int, void*, void*, void> sink, void* userData)
    {
        byte* value = stackalloc byte[MaxValueSize];
        new Span<byte>(value, MaxValueSize).Clear();

        using var name = new Utf8String(Name);

        if (_componentTypeName != null)
        {
            Read(target, value);

            fixed (byte* typeName = _componentTypeName)
            {
                *(byte**)(value + ComponentTypeOffset) = typeName;
                sink(name.Pointer, (int)Type, value, userData);
            }
            return;
        }

        if (Type != ScriptFieldType.String)
        {
            Read(target, value);
            sink(name.Pointer, (int)Type, value, userData);
            return;
        }

        string text = (target != null ? Info.GetValue(target) as string : null) ?? string.Empty;
        byte[] bytes = Encoding.UTF8.GetBytes(text);

        fixed (byte* data = bytes)
        {
            *(byte**)value = data;
            *(int*)(value + StringLengthOffset) = bytes.Length;
            sink(name.Pointer, (int)Type, value, userData);
        }
    }

    public void Write(object target, void* source)
    {
        object? value = Type switch
        {
            ScriptFieldType.Bool    => *(byte*)source != 0,
            ScriptFieldType.Int     => *(int*)source,
            ScriptFieldType.Float   => *(float*)source,
            ScriptFieldType.Double  => *(double*)source,
            ScriptFieldType.Vector2 => *(Vector2*)source,
            ScriptFieldType.Vector3 => *(Vector3*)source,
            ScriptFieldType.Vector4 => *(Vector4*)source,
            ScriptFieldType.Entity  => ReadEntity(*(ulong*)source),
            ScriptFieldType.Asset   => Asset.Create(AssetType, *(ulong*)source),
            ScriptFieldType.String  => ReadString(source),
            _ => throw new InvalidOperationException($"Unknown field type {Type}")
        };

        Info.SetValue(target, value);
    }

    private object? ReadEntity(ulong id)
    {
        if (id == 0)
            return null;

        var entity = new Entity(id);
        if (ComponentType == null)
            return entity;

        Component? component = entity.GetComponent(ComponentType);
        if (component == null)
            Log.Warning($"Field '{Name}': entity {id} has no {ComponentType.Name}");

        return component;
    }

    private void Read(object? target, void* destination)
    {
        object? value = target != null ? Info.GetValue(target) : null;

        switch (Type)
        {
            case ScriptFieldType.Bool:    *(byte*)destination = value is true ? (byte)1 : (byte)0; break;
            case ScriptFieldType.Int:     *(int*)destination = value is int i ? i : 0; break;
            case ScriptFieldType.Float:   *(float*)destination = value is float f ? f : 0.0f; break;
            case ScriptFieldType.Double:  *(double*)destination = value is double d ? d : 0.0; break;
            case ScriptFieldType.Vector2: *(Vector2*)destination = value is Vector2 v2 ? v2 : default; break;
            case ScriptFieldType.Vector3: *(Vector3*)destination = value is Vector3 v3 ? v3 : default; break;
            case ScriptFieldType.Vector4: *(Vector4*)destination = value is Vector4 v4 ? v4 : default; break;
            case ScriptFieldType.Entity:
                *(ulong*)destination = value switch
                {
                    Component component => component.Entity.ID,
                    Entity entity       => entity.ID,
                    _                   => 0UL
                };
                break;
            case ScriptFieldType.Asset:
                *(ulong*)destination = (value as Asset)?.Handle ?? 0;
                *((byte*)destination + AssetTypeOffset) = (byte)AssetType;
                break;
            default:
                throw new InvalidOperationException($"{Type} fields must be emitted, not read into a buffer");
        }
    }

    private static string ReadString(void* source)
    {
        byte* data = *(byte**)source;
        int length = *(int*)((byte*)source + StringLengthOffset);
        return data == null || length <= 0 ? string.Empty : Encoding.UTF8.GetString(data, length);
    }
}

internal sealed class ScriptClass
{
    public Type Type { get; }
    public IReadOnlyList<ScriptField> Fields { get; }
    public IReadOnlyList<MethodInfo> Functions { get; }
    public IReadOnlyList<FieldInfo> Events { get; }

    private readonly Dictionary<string, ScriptField> _fieldsByName;
    private readonly Dictionary<string, MethodInfo> _functionsByName;

    public ScriptClass(Type type)
    {
        Type = type;

        Fields = type.GetFields(BindingFlags.Public | BindingFlags.Instance)
                     .Where(field => !field.IsInitOnly)
                     .OrderBy(field => field.MetadataToken)
                     .DistinctBy(field => field.Name)
                     .Select(ScriptField.TryCreate)
                     .OfType<ScriptField>()
                     .ToArray();

        _fieldsByName = Fields.ToDictionary(field => field.Name);

        Functions = type.GetMethods(BindingFlags.Public | BindingFlags.Instance)
                        .Where(IsCallable)
                        .DistinctBy(method => method.Name)
                        .OrderBy(method => method.MetadataToken)
                        .ToArray();

        _functionsByName = Functions.ToDictionary(method => method.Name);

        Events = type.GetFields(BindingFlags.Public | BindingFlags.Instance)
                     .Where(field => field.FieldType == typeof(ScriptEvent))
                     .OrderBy(field => field.MetadataToken)
                     .DistinctBy(field => field.Name)
                     .ToArray();
    }

    public ScriptField? FindField(string name) => _fieldsByName.GetValueOrDefault(name);

    public MethodInfo? FindFunction(string name) => _functionsByName.GetValueOrDefault(name);

    public object? CreateDefaults()
    {
        try
        {
            return Activator.CreateInstance(Type);
        } catch (Exception e)
        {
            Log.Warning($"Could not read the field defaults of '{Type.FullName}': {e.InnerException?.Message ?? e.Message}");
            return null;
        }
    }

    private static bool IsCallable(MethodInfo method) =>
        method.ReturnType == typeof(void) &&
        method.GetParameters().Length == 0 &&
        method is { IsSpecialName: false, IsGenericMethodDefinition: false } &&
        method.DeclaringType!.IsSubclassOf(typeof(ScriptBehaviour));
}
