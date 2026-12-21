using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Reflection.Metadata;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace ByteForge.Interop;

internal static unsafe class ScriptHost
{
    private static readonly Dictionary<string, ScriptClass> s_Classes = new();

    private static readonly Dictionary<ulong, List<ScriptBehaviour>> s_ScriptsByEntity = new();

    private static GameAssemblyContext? s_GameContext;
    private static Assembly? s_GameAssembly;

    internal static int ClassCount => s_Classes.Count;

    internal static void DiscoverClasses(IEnumerable<Assembly> assemblies)
    {
        s_Classes.Clear();

        foreach (Assembly assembly in assemblies)
        {
            foreach (Type type in assembly.GetTypes())
            {
                if (type.IsAbstract || !type.IsSubclassOf(typeof(ScriptBehaviour))) continue;

                if (type.GetConstructor(Type.EmptyTypes) == null)
                {
                    Log.Warning($"Script class '{type.FullName}' has no parameterless constructor and is skipped");
                    continue;
                }

                s_Classes[type.FullName!] = new ScriptClass(type);
            }
        }
    }

    internal static Component? FindScript(ulong entity, Type type)
    {
        if (!s_ScriptsByEntity.TryGetValue(entity, out List<ScriptBehaviour>? scripts))
            return null;

        foreach (ScriptBehaviour script in scripts)
        {
            if (type.IsInstanceOfType(script))
                return script;
        }

        return null;
    }

    internal static IReadOnlyList<T> FindScripts<T>(ulong entity) where T : Component
    {
        var result = new List<T>();
        if (!s_ScriptsByEntity.TryGetValue(entity, out List<ScriptBehaviour>? scripts))
            return result;

        foreach (ScriptBehaviour script in scripts)
        {
            if (script is T match)
                result.Add(match);
        }

        return result;
    }

    /// <summary>The script of exactly this type that was added last.</summary>
    internal static ScriptBehaviour? FindNewestScript(ulong entity, Type type) =>
        s_ScriptsByEntity.TryGetValue(entity, out List<ScriptBehaviour>? scripts)
            ? scripts.FindLast(script => script.GetType() == type) : null;

    internal static void RemoveScript(ScriptBehaviour script) =>
        Native.Api.RemoveScript(script.Entity.ID, script.ScriptID);

    private static void Register(ScriptBehaviour script)
    {
        ulong entity = script.Entity.ID;
        if (!s_ScriptsByEntity.TryGetValue(entity, out List<ScriptBehaviour>? scripts))
            s_ScriptsByEntity[entity] = scripts = new List<ScriptBehaviour>();

        scripts.Add(script);
    }

    private static void Unregister(ScriptBehaviour script)
    {
        ulong entity = script.Entity.ID;
        if (!s_ScriptsByEntity.TryGetValue(entity, out List<ScriptBehaviour>? scripts)) return;

        scripts.Remove(script);
        if (scripts.Count == 0)
            s_ScriptsByEntity.Remove(entity);
    }

    [UnmanagedCallersOnly]
    public static int LoadGameAssembly(byte* path)
    {
        try
        {
            string file = Marshal.PtrToStringUTF8((IntPtr)path) ?? string.Empty;

            using FileStream assembly = File.OpenRead(file);
            string symbolsFile = Path.ChangeExtension(file, ".pdb");
            using FileStream? symbols = File.Exists(symbolsFile) ? File.OpenRead(symbolsFile) : null;

            LoadFromStreams(assembly, symbols);
            return 0;
        } catch (Exception e)
        {
            Native.ReportException(e);
            return 1;
        }
    }

    [UnmanagedCallersOnly]
    public static int LoadGameAssemblyFromMemory(byte* data, long size)
    {
        try
        {
            using var assembly = new UnmanagedMemoryStream(data, size);
            LoadFromStreams(assembly, null);
            return 0;
        } catch (Exception e)
        {
            Native.ReportException(e);
            return 1;
        }
    }

    private static void LoadFromStreams(Stream assembly, Stream? symbols)
    {
        UnloadGameAssembly();

        var context = new GameAssemblyContext();
        s_GameAssembly = context.LoadFromStream(assembly, symbols);
        s_GameContext = context;

        DiscoverClasses([typeof(ScriptBehaviour).Assembly, s_GameAssembly]);
        Log.Trace($"Loaded {s_GameAssembly.GetName().Name} ({ClassCount} script classes)");
    }

    private static void UnloadGameAssembly()
    {
        if (s_GameContext == null) return;

        s_Classes.Clear();
        s_ScriptsByEntity.Clear();
        s_GameAssembly = null;

        s_GameContext.Unload();
        s_GameContext = null;
    }

    [UnmanagedCallersOnly]
    public static void GetClassNames(delegate* unmanaged<byte*, void*, void> sink, void* userData)
    {
        try
        {
            foreach (string name in s_Classes.Keys)
            {
                using var text = new Utf8String(name);
                sink(text.Pointer, userData);
            }
        } catch (Exception e)
        {
            Log.Error($"Could not list script classes: {e}");
        }
    }

    [UnmanagedCallersOnly]
    public static void GetClassFields(byte* className, delegate* unmanaged<byte*, int, void*, void*, void> sink, void* userData)
    {
        try
        {
            string name = Marshal.PtrToStringUTF8((IntPtr)className) ?? string.Empty;
            if (!s_Classes.TryGetValue(name, out ScriptClass? scriptClass) || scriptClass.Fields.Count == 0) return;

            object? defaults = scriptClass.CreateDefaults();
            foreach (ScriptField field in scriptClass.Fields)
                field.Emit(defaults, sink, userData);
        } catch (Exception e)
        {
            Log.Error($"Could not list script fields: {e}");
        }
    }

    [UnmanagedCallersOnly]
    public static void GetClassFunctions(byte* className, delegate* unmanaged<byte*, void*, void> sink, void* userData)
    {
        try
        {
            string name = Marshal.PtrToStringUTF8((IntPtr)className) ?? string.Empty;
            if (!s_Classes.TryGetValue(name, out ScriptClass? scriptClass)) return;

            foreach (MethodInfo function in scriptClass.Functions)
            {
                using var text = new Utf8String(function.Name);
                sink(text.Pointer, userData);
            }
        } catch (Exception e)
        {
            Log.Error($"Could not list script functions: {e}");
        }
    }

    [UnmanagedCallersOnly]
    public static void GetClassEvents(byte* className, delegate* unmanaged<byte*, void*, void> sink, void* userData)
    {
        try
        {
            string name = Marshal.PtrToStringUTF8((IntPtr)className) ?? string.Empty;
            if (!s_Classes.TryGetValue(name, out ScriptClass? scriptClass)) return;

            foreach (FieldInfo field in scriptClass.Events)
            {
                using var text = new Utf8String(field.Name);
                sink(text.Pointer, userData);
            }
        } catch (Exception e)
        {
            Log.Error($"Could not list script events: {e}");
        }
    }

    /// <summary>Connects the event fields of a script with the calls from the inspector.</summary>
    [UnmanagedCallersOnly]
    public static int BindEvents(IntPtr instance, ulong scriptId)
    {
        try
        {
            ScriptBehaviour script = GetScript(instance);
            script.ScriptID = scriptId;
            if (!s_Classes.TryGetValue(script.GetType().FullName!, out ScriptClass? scriptClass))
                return 0;

            foreach (FieldInfo field in scriptClass.Events)
            {
                if (field.GetValue(script) is not ScriptEvent scriptEvent)
                {
                    scriptEvent = new ScriptEvent();
                    field.SetValue(script, scriptEvent);
                }

                ulong entity = script.Entity.ID;
                string name = field.Name;
                ScriptEvent bound = scriptEvent;
                bound.Bind(() =>
                {
                    InvokeNativeEvent(entity, scriptId, name);
                    bound.Raise();
                });
            }
            return 0;
        } catch (Exception e)
        {
            Native.ReportException(e);
            return 1;
        }
    }

    private static void InvokeNativeEvent(ulong entity, ulong scriptId, string name)
    {
        using var text = new Utf8String(name);
        Native.Api.InvokeEvent(entity, scriptId, text.Pointer);
    }

    [UnmanagedCallersOnly]
    public static IntPtr CreateInstance(byte* className, ulong entity)
    {
        try
        {
            string name = Marshal.PtrToStringUTF8((IntPtr)className) ?? string.Empty;
            if (!s_Classes.TryGetValue(name, out ScriptClass? scriptClass))
                throw new InvalidOperationException($"C# script class '{name}' does not exist");

            var script = (ScriptBehaviour)Activator.CreateInstance(scriptClass.Type)!;
            script.Entity = new Entity(entity);

            Register(script);

            return GCHandle.ToIntPtr(GCHandle.Alloc(script));
        } catch (Exception e)
        {
            Native.ReportException(e);
            return IntPtr.Zero;
        }
    }

    [UnmanagedCallersOnly]
    public static void DestroyInstance(IntPtr instance)
    {
        try
        {
            GCHandle handle = GCHandle.FromIntPtr(instance);

            if (handle.Target is ScriptBehaviour script)
                Unregister(script);

            handle.Free();
        } catch (Exception e)
        {
            Log.Error($"Could not release a script instance: {e}");
        }
    }

    [UnmanagedCallersOnly]
    public static int GetField(IntPtr instance, byte* name, delegate* unmanaged<byte*, int, void*, void*, void> sink, void* userData)
    {
        try
        {
            ScriptBehaviour script = GetScript(instance);
            ScriptField? field = FindField(script, name);
            if (field == null)
                return 1;

            field.Emit(script, sink, userData);
            return 0;
        } catch (Exception e)
        {
            Log.Error($"Could not read a script field: {e}");
            return 1;
        }
    }

    [UnmanagedCallersOnly]
    public static int SetField(IntPtr instance, byte* name, int type, void* value)
    {
        try
        {
            ScriptBehaviour script = GetScript(instance);
            ScriptField? field = FindField(script, name);
            if (field == null || (int)field.Type != type)
                return 1;

            field.Write(script, value);
            return 0;
        } catch (Exception e)
        {
            Log.Error($"Could not write a script field: {e}");
            return 1;
        }
    }

    [UnmanagedCallersOnly]
    public static int OnCreate(IntPtr instance) =>
        Invoke(instance, 0, static (script, _) => script.InvokeCreate());

    [UnmanagedCallersOnly]
    public static int OnUpdate(IntPtr instance, float deltaTime) =>
        Invoke(instance, deltaTime, static (script, dt) => script.InvokeUpdate(dt));

    [UnmanagedCallersOnly]
    public static int OnFixedUpdate(IntPtr instance, float deltaTime) =>
        Invoke(instance, deltaTime, static (script, dt) => script.InvokeFixedUpdate(dt));

    [UnmanagedCallersOnly]
    public static int OnLateUpdate(IntPtr instance, float deltaTime) =>
        Invoke(instance, deltaTime, static (script, dt) => script.InvokeLateUpdate(dt));

    [UnmanagedCallersOnly]
    public static int OnEnable(IntPtr instance) =>
        Invoke(instance, 0, static (script, _) => script.InvokeEnable());

    [UnmanagedCallersOnly]
    public static int OnDisable(IntPtr instance) =>
        Invoke(instance, 0, static (script, _) => script.InvokeDisable());

    [UnmanagedCallersOnly]
    public static int OnDestroy(IntPtr instance) =>
        Invoke(instance, 0, static (script, _) => script.InvokeDestroy());

    [UnmanagedCallersOnly]
    public static int OnContact(IntPtr instance, int contact, ulong other) =>
        Invoke(instance, (contact, other), static (script, args) => script.InvokeContact(args.contact, new Entity(args.other)));

    /// <summary>Returns 0 on success, 1 after an exception and 2 if there is no such function.</summary>
    [UnmanagedCallersOnly]
    public static int CallFunction(IntPtr instance, byte* name)
    {
        try
        {
            ScriptBehaviour script = GetScript(instance);
            string functionName = Marshal.PtrToStringUTF8((IntPtr)name) ?? string.Empty;

            MethodInfo? function = s_Classes.TryGetValue(script.GetType().FullName!, out ScriptClass? scriptClass)
                                 ? scriptClass.FindFunction(functionName) : null;
            if (function == null)
                return 2;

            function.Invoke(script, BindingFlags.DoNotWrapExceptions, null, null, null);
            return 0;
        } catch (Exception e)
        {
            Native.ReportException(e);
            return 1;
        }
    }

    [UnmanagedCallersOnly]
    public static void ButtonClicked(ulong entity)
    {
        try
        {
            ButtonEvents.Raise(entity);
        } catch (Exception e)
        {
            Log.Error($"A click handler failed: {e}");
        }
    }

    [UnmanagedCallersOnly]
    public static void RuntimeStopped() => ButtonEvents.Clear();

    private static ScriptBehaviour GetScript(IntPtr instance) =>
        (ScriptBehaviour)GCHandle.FromIntPtr(instance).Target!;

    private static ScriptField? FindField(ScriptBehaviour script, byte* name)
    {
        string fieldName = Marshal.PtrToStringUTF8((IntPtr)name) ?? string.Empty;
        return s_Classes.TryGetValue(script.GetType().FullName!, out ScriptClass? scriptClass)
             ? scriptClass.FindField(fieldName) : null;
    }

    private static int Invoke<TState>(IntPtr instance, TState state, Action<ScriptBehaviour, TState> call)
    {
        try
        {
            call(GetScript(instance), state);
            return 0;
        } catch (Exception e)
        {
            Native.ReportException(e);
            return 1;
        }
    }
}
