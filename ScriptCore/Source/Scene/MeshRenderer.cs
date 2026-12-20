using ByteForge.Interop;

namespace ByteForge;

public enum PrimitiveShape : byte
{
    Cube,
    Sphere,
    Plane
}

public sealed class MeshRenderer : Component
{
    internal MeshRenderer(Entity entity)
    {
        Entity = entity;
    }

    /// <summary>The built-in shape that is shown without a Mesh. Setting it also clears Mesh.</summary>
    public PrimitiveShape Shape
    {
        get => (PrimitiveShape)ScriptAPI.MeshRenderer_GetShape(Entity.ID);
        set => ScriptAPI.MeshRenderer_SetShape(Entity.ID, (int)value);
    }

    /// <summary>The mesh to show, null for the built-in Shape.</summary>
    public Mesh? Mesh
    {
        get => ScriptAPI.MeshRenderer_GetMesh(Entity.ID);
        set => ScriptAPI.MeshRenderer_SetMesh(Entity.ID, value);
    }

    /// <summary>The material of the first part, null for the one from the model or the default.</summary>
    public Material? Material
    {
        get => GetMaterial(0);
        set => SetMaterial(0, value);
    }

    /// <summary>Red, green, blue and alpha from 0 to 1, multiplied with the material's base color.</summary>
    public Vector4 Color
    {
        get => ScriptAPI.MeshRenderer_GetColor(Entity.ID);
        set => ScriptAPI.MeshRenderer_SetColor(Entity.ID, value);
    }

    public bool CastShadows
    {
        get => ScriptAPI.MeshRenderer_GetCastShadows(Entity.ID);
        set => ScriptAPI.MeshRenderer_SetCastShadows(Entity.ID, value);
    }

    public bool ReceiveShadows
    {
        get => ScriptAPI.MeshRenderer_GetReceiveShadows(Entity.ID);
        set => ScriptAPI.MeshRenderer_SetReceiveShadows(Entity.ID, value);
    }

    /// <summary>The material of one part of the mesh.</summary>
    public Material? GetMaterial(int slot) => ScriptAPI.MeshRenderer_GetMaterial(Entity.ID, slot);

    public void SetMaterial(int slot, Material? material) =>
        ScriptAPI.MeshRenderer_SetMaterial(Entity.ID, slot, material);
}
