using System.Collections.Generic;
using System.Diagnostics.CodeAnalysis;
using ByteForge.Interop;

namespace ByteForge;

/// <summary>
/// Base of everything that lives on an entity: the built-in components and every ScriptBehaviour.
/// </summary>
public abstract class Component
{
    public Entity Entity { get; internal set; } = null!;

    public Transform Transform => Entity.Transform;

    private protected Component() {}

    /// <summary>The first component of type T on the same entity, or null.</summary>
    public T? GetComponent<T>() where T : Component => Entity.GetComponent<T>();

    public bool TryGetComponent<T>([NotNullWhen(true)] out T? component) where T : Component =>
        Entity.TryGetComponent(out component);

    public bool HasComponent<T>() where T : Component => Entity.HasComponent<T>();

    /// <summary>All components of type T on the same entity (several scripts can share a type).</summary>
    public IReadOnlyList<T> GetComponents<T>() where T : Component => Entity.GetComponents<T>();

    /// <summary>Adds a component to the same entity.</summary>
    public T AddComponent<T>() where T : Component => Entity.AddComponent<T>();

    /// <summary>Removes this component from its entity at the end of the frame.</summary>
    public void Remove()
    {
        if (this is ScriptBehaviour script)
            ScriptHost.RemoveScript(script);
        else
            ScriptAPI.Entity_RemoveComponent(Entity.ID, GetType().FullName!);
    }
}
